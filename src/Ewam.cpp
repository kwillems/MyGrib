#include "Ewam.h"
#include <QtEndian>
#include <bzlib.h>
#include <cmath>

namespace Ewam {
namespace {
struct Product { QString name; int number; };
const Product products[] = {{"SWH",3},{"MWD",14},{"TM10",15}};

bool bit(const char *data, int i) { return data[i/8] & (128 >> (i%8)); }
void mark(char *data, int i) { data[i/8] |= 128 >> (i%8); }

// DWD EWAM uses a regular north-first grid, simple packing and a sea bitmap.
// Copy the packed values verbatim so cropping never requantizes directions.
QByteArray crop(QByteArray compressed, const QRectF &area, QDateTime run, int hour, int product)
{
    unsigned size = 2*1024*1024;
    QByteArray raw(size,Qt::Uninitialized);
    if (compressed.isEmpty() || compressed.size()>size ||
        BZ2_bzBuffToBuffDecompress(raw.data(),&size,compressed.data(),compressed.size(),0,0)!=BZ_OK)
        return {};
    raw.resize(size);
    const char *p = raw.constData();
    auto u32 = [p](int i){ return qFromBigEndian<quint32>(p+i); };
    auto u16 = [p](int i){ return qFromBigEndian<quint16>(p+i); };
    // Fixed section starts for this product: identification 16, local 37,
    // grid 42, product 114, packing 148, bitmap 169. Reject format changes.
    constexpr int nx=526, ny=721, mask=175, section7=mask+(nx*ny+7)/8;
    if (size<section7+9 || !Downloads::supportedGrib2(raw) ||
        qFromBigEndian<quint64>(p+8)!=size || p[6]!=10 ||
        u32(16)!=21 || u16(21)!=78 || QDate(u16(28),p[30],p[31])!=run.date() ||
        QTime(p[32],p[33],p[34])!=run.time() || u32(37)!=5 ||
        u32(42)!=72 || u32(48)!=nx*ny || u16(54)!=0 || u32(72)!=nx || u32(76)!=ny ||
        u32(80)!=0 || u32(88)!=66000000 || u32(92)!=349500000 ||
        u32(97)!=30000000 || u32(101)!=42000000 || u32(105)!=100000 || u32(109)!=50000 || p[113] ||
        u32(114)!=34 || u16(121)!=0 || p[123] || p[124]!=product || p[131]!=1 ||
        u32(132)!=quint32(hour) || p[136]!=101 || u32(148)!=21 || u16(157)!=0 ||
        u32(169)!=section7-169 || p[174]!=0 || u32(section7)!=size-section7-4)
        return {};
    const int bits=p[167];
    const auto count=u32(153);
    if (bits<0 || bits>32 || count>nx*ny || u32(section7)!=5+(count*bits+7)/8) return {};

    const int west=std::floor((area.left()+10.5)*10+1e-8);
    const int east=std::ceil((area.right()+10.5)*10-1e-8);
    const int north=std::floor((66-area.bottom())*20+1e-8);
    const int south=std::ceil((66-area.top())*20-1e-8);
    if (west>=east || north>=south || west<0 || north<0 || east>=nx || south>=ny) return {};
    const int width=east-west+1, height=south-north+1, points=width*height;
    const int data=mask+(points+7)/8;
    QByteArray out=raw.left(mask);
    out.append(QByteArray(data-mask+5+(points*bits+7)/8,0));
    char *dst=out.data();
    unsigned read=0, written=0;
    for (int y=0;y<ny;++y) {
        for (int x=0;x<nx;++x) {
            if (!bit(p+mask,y*nx+x)) continue;
            if (read>=count) return {};
            if (y>=north && y<=south && x>=west && x<=east) {
                mark(dst+mask,(y-north)*width+x-west);
                for (int b=0;b<bits;++b)
                    if (bit(p+section7+5,read*bits+b)) mark(dst+data+5,written*bits+b);
                ++written;
            }
            ++read;
        }
    }
    if (!written || read!=count) return {};
    auto put = [dst](int i,quint32 value){ qToBigEndian(value,dst+i); };
    auto longitude = [](int x){ return ((3495+x)%3600)*100000; };
    put(48,points);
    put(72,width);
    put(76,height);
    put(88,66000000-north*50000);
    put(92,longitude(west));
    put(97,66000000-south*50000);
    put(101,longitude(east));
    put(153,written);
    put(169,data-169);
    const int length=5+(written*bits+7)/8;
    put(data,length);
    dst[data+4]=7;
    out.resize(data+length);
    out+="7777";
    qToBigEndian(quint64(out.size()),out.data()+8);
    return out;
}
}

DwdWind::Forecast download(const DwdWind::Fetch &fetch, QDateTime now, QRectF area,
                           int hours, int interval, QDateTime start)
{
    if (!now.isValid() || !DwdWind::Options{DwdWind::Sailing,hours,interval}.valid() ||
        Downloads::coverage(area,domain)!=Downloads::Coverage::Full || start>now) return {};
    auto run=now.toUTC();
    run.setTime(QTime(run.time().hour()/12*12,0));
    for (;run>=now.addSecs(-18*3600);run=run.addSecs(-12*3600)) {
        const auto first=start.isValid() ? start : run;
        const auto seconds=run.secsTo(first);
        if (first<run || seconds%3600 || first.time().msec() || first.addSecs(hours*3600)<=now) continue;
        const int offset=seconds/3600;
        const auto dir=root+run.toString("HH")+"/";
        struct Request { QUrl url; int hour, number; };
        QList<Request> requests;
        bool complete=true;
        for (const auto &product : products) {
            const QString path=dir+product.name.toLower()+"/";
            const auto index=fetch(QUrl(path),0,0);
            if (index.isNull()) return {};
            for (int h=offset;h<=offset+hours;h+=interval) {
                const auto file=QString("EWAM_%1_%2_%3.grib2.bz2").arg(product.name,run.toString("yyyyMMddHH"))
                                    .arg(h,3,10,QChar('0'));
                if (!index.contains("href=\""+file.toLatin1()+"\"")) {
                    complete=false;
                    break;
                }
                requests.append({QUrl(path+file),h,product.number});
            }
            if (!complete) break;
        }
        if (!complete) continue;
        QByteArray result;
        int step=0;
        for (const auto &r : requests) {
            const auto field=crop(fetch(r.url,++step,requests.size()),area,run,r.hour,r.number);
            if (field.isEmpty()) return {};
            result+=field;
        }
        return {run,result};
    }
    return {};
}
}
