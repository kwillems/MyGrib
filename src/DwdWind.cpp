#include "DwdWind.h"
#include "IconGrid.h"
#include "OmCredit.h"
#include "DownloadCatalog.h"
#include <QRegularExpression>
#include <QTimeZone>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#ifdef HAVE_LIBAEC
#include <libaec.h>
#endif

namespace DwdWind {
namespace {
struct Product {
    int field;
    const char *name;
    int category, number, surface, height;
    int kB; // typical compressed DWD transfer per time step
    double minValue, maxValue;
    bool needed(int hour) const { return field!=Gust || hour>0; }
};
constexpr Product products[] = {
    {Wind, "U_10M", 2,2,103,10, 818,-150,150},
    {Wind, "V_10M", 2,3,103,10, 820,-150,150},
    {Gust, "VMAX_10M", 2,22,103,10, 827,0,150},
    {Pressure, "PMSL", 3,1,101,0, 621,70000,120000},
    {Temperature, "T_2M", 0,0,103,2, 781,150,350},
    {Rain, "TOT_PREC", 1,52,1,0, 422,0,3000},
    {Cloud, "CLCT", 6,1,1,0, 596,0,101},
    {DewPoint, "TD_2M", 0,6,103,2, 748,100,350},
    {Humidity, "RELHUM_2M", 1,1,103,2, 857,0,120},
    {Cape, "CAPE_ML", 7,6,192,0, 462,0,30000},
    {Reflectivity, "DBZ_CMAX", 15,1,1,0, 808,-150,120}
};
}

bool Options::valid() const
{
    return fields && !(fields & ~Extended) && (interval==1 || interval==3) &&
           hours>=12 && hours<=48 && hours%12==0;
}

int Options::estimatedMB() const
{
    if (!valid()) return 0;
    int kb = 1172; // longitude and latitude
    for (const auto &p : products)
        if (fields & p.field) kb += p.kB * (hours/interval + int(p.needed(0)));
    return qRound(kb/1000.);
}

QList<QDateTime> runs(const QByteArray &index, const QDateTime &now)
{
    static const QRegularExpression link(
        R"re(href="(\d{4}-\d{2}-\d{2}T\d{2})(?:%3A|:)00/")re");
    const auto html = QString::fromUtf8(index);
    auto matches = link.globalMatch(html);
    QList<QDateTime> result;
    while (matches.hasNext()) {
        const auto stamp = matches.next().captured(1);
        const auto run = QDateTime::fromString(stamp+":00:00Z", Qt::ISODate);
        // Do not substitute a stale run while the latest one is being published.
        if (run.isValid() && run <= now && run >= now.addSecs(-12*3600) && !result.contains(run))
            result.append(run);
    }
    std::sort(result.begin(),result.end(),std::greater<QDateTime>());
    return result;
}

#ifndef HAVE_LIBAEC
bool available() { return false; }
Forecast download(const Fetch &, const QDateTime &, const Options &) { return {}; }
#else
bool available() { return true; }

namespace {
constexpr double spacing = .02;
constexpr int missing = -1;
constexpr Product longitude = {0,"CLON",191,2,1,0,0,-180,180};
constexpr Product latitude = {0,"CLAT",191,1,1,0,0,-90,90};

quint32 u32(QByteArrayView a, int i) { return qFromBigEndian<quint32>(a.data()+i); }
quint16 u16(QByteArrayView a, int i) { return qFromBigEndian<quint16>(a.data()+i); }
void put(QByteArray &a, int i, quint32 value) { qToBigEndian(value,a.data()+i); }

bool matches(QByteArrayView product, const Product &p, const QDateTime &run, int hour)
{
    const bool statistical = p.field==Gust || p.field==Rain;
    if (product.size()!=(statistical ? 58 : 34) || u16(product,7)!=(statistical ? 8 : 0) ||
        quint8(product[9])!=p.category || quint8(product[10])!=p.number ||
        product[17]!=0 || quint8(product[22])!=p.surface || product[23]!=0 ||
        u32(product,24)!=quint32(p.height) || (p.field==Reflectivity && product[28]!=8))
        return false;
    const auto start = u32(product,18);
    if (!statistical) return start==quint32(hour*60);
    // Template 4.8 uses minutes. Gusts cover only the preceding hour, even
    // when sampling every three hours. Rain accumulates from the run start.
    const auto end = run.addSecs(hour*3600);
    const bool gust = p.field==Gust;
    return start==quint32(gust ? (hour-1)*60 : 0) &&
        QDate(u16(product,34),product[36],product[37])==end.date() &&
        QTime(product[38],product[39],product[40])==end.time() &&
        product[41]==1 && u32(product,42)==0 && product[46]==(gust ? 2 : 1) &&
        product[47]==2 && product[48]==0 && u32(product,49)==quint32(gust ? 60 : hour*60);
}

struct Field {
    QByteArrayView section[8];
    QVector<int> samples;
    // Only the DWD ICON-D2 native mesh and 16-bit CCSDS packing are supported.
    bool read(QByteArrayView data, const QDateTime &run, int hour, const Product &p)
    {
        if (data.size()<20 || !data.startsWith("GRIB") || data[6]!=0 || data[7]!=2 ||
            qFromBigEndian<quint64>(data.data()+8)!=quint64(data.size()) || !data.endsWith("7777"))
            return false;
        auto rest = data.sliced(16,data.size()-20);
        for (int i=1; i<=7; ++i) {
            if (rest.size()<5) return false;
            if (i==2 && rest[4]==3) continue;
            const auto length = u32(rest,0);
            if (length<5 || length>rest.size() || rest[4]!=i) return false;
            section[i] = rest.first(length);
            rest = rest.sliced(length);
        }
        const auto &id = section[1], &grid = section[3], &product = section[4];
        const auto &pack = section[5], &bitmap = section[6], &payload = section[7];
        const bool constant = pack.size()==25 && pack[19]==0;
        if (!rest.isEmpty() || id.size()!=21 || u16(id,5)!=78 ||
            QDate(u16(id,12),id[14],id[15])!=run.date() || QTime(id[16],id[17],id[18])!=run.time() ||
            grid.size()!=35 || u32(grid,6)!=points || u16(grid,12)!=101 ||
            grid.sliced(19)!=QByteArray::fromHex("c6b12daa91ad64045b26c1b6452a2a20") ||
            !matches(product,p,run,hour) ||
            pack.size()!=25 || u16(pack,9)!=42 || (!constant && pack[19]!=16) || pack[20]!=0 ||
            quint8(pack[21])!=14 || pack[22]!=32 || u16(pack,23)!=128 ||
            bitmap.size()<6 || (constant ? payload.size()!=5 : payload.size()<=5)) return false;
        const auto n = u32(pack,5);
        const bool mask = bitmap[5]==0;
        if (!n || n>points || (mask ? bitmap.size()!=6+points/8 :
            (quint8(bitmap[5])!=255 || bitmap.size()!=6 || n!=points))) return false;
        if (!p.field && n!=points) return false;
        QByteArray raw(2*n,0);
        if (!constant) {
            aec_stream stream{};
            stream.bits_per_sample = 16;
            stream.block_size = 32;
            stream.rsi = 128;
            stream.flags = AEC_DATA_MSB | AEC_DATA_PREPROCESS;
            stream.next_in = reinterpret_cast<const unsigned char *>(payload.data()+5);
            stream.avail_in = payload.size()-5;
            stream.next_out = reinterpret_cast<unsigned char *>(raw.data());
            stream.avail_out = raw.size();
            if (aec_buffer_decode(&stream)!=AEC_OK || stream.total_out!=size_t(raw.size())) return false;
        }
        samples.resize(points);
        int k = 0;
        for (int i=0; i<points; ++i) {
            if (mask && !(quint8(bitmap[6+i/8]) & (128>>(i%8)))) samples[i]=missing;
            else {
                if (k>=raw.size()) return false;
                samples[i]=u16(raw,k);
                k+=2;
            }
        }
        return k==raw.size();
    }

    double value(int i) const
    {
        const auto &pack = section[5];
        auto bits = u32(pack,11);
        float ref;
        std::memcpy(&ref,&bits,sizeof(ref));
        const int scale = u16(pack,15);
        if (u16(pack,17)!=0 || (scale & 0x7fff)>30) return std::numeric_limits<double>::quiet_NaN();
        return ref + std::ldexp(double(samples[i]), (scale & 0x8000) ? -(scale & 0x7fff) : scale);
    }
};

// For each output node find the closest triangle centre. Only nearby nodes
// need examination. Use the same index for both components and every time.
QVector<int> nearest(const Field &lon, const Field &lat, const QRectF &box, int nx, int ny)
{
    const int count = nx*ny;
    QVector<int> index(count,missing);
    QVector<double> distance(count, .02*.02);
    for (int i=0; i<points; ++i) {
        const double x=lon.value(i), y=lat.value(i);
        if (!(x>=box.left()-.05 && x<=box.right()+.05 &&
              y>=box.top()-.05 && y<=box.bottom()+.05)) continue;
        const int col = qRound((x-box.left())/spacing);
        const int row = qRound((y-box.top())/spacing);
        for (int r=qMax(0,row-1);r<=qMin(ny-1,row+1);++r) {
            const double latitude = box.top()+r*spacing;
            const double cosLat = std::cos(latitude*0.017453292519943295);
            for (int c=qMax(0,col-2);c<=qMin(nx-1,col+2);++c) {
                const double dx = (x-(box.left()+c*spacing))*cosLat;
                const double dy = y-latitude;
                const double d = dx*dx+dy*dy;
                const int k = r*nx+c;
                if (d<distance[k]) {
                    distance[k]=d;
                    index[k]=i;
                }
            }
        }
    }
    if (index.contains(missing)) return {};
    return index;
}

// Repack the original unsigned integers on GRIB2 template 3.0 with simple
// packing (5.0). Preserve the source reference value and both scale factors.
QByteArray regular(const Field &field, const Grid &target, const Product &p,
                   bool converted=false)
{
    const auto &box = target.box;
    const int nx=target.nx, ny=target.ny, count=nx*ny;
    QByteArray grid(72,0);
    put(grid,0,72);
    grid[4]=3;
    put(grid,6,count);
    grid[14]=6;
    std::memset(grid.data()+15,255,15);
    put(grid,30,nx);
    put(grid,34,ny);
    put(grid,42,0xffffffff);
    put(grid,46,qRound(box.top()*1e6));
    put(grid,50,qRound(box.left()*1e6));
    grid[54]=48;
    put(grid,55,qRound(box.bottom()*1e6));
    put(grid,59,qRound(box.right()*1e6));
    put(grid,63,qRound(spacing*1e6));
    put(grid,67,qRound(spacing*1e6));
    grid[71]=64; // west to east, then south to north
    auto pack = field.section[5].first(21).toByteArray();
    put(pack,0,21);
    put(pack,5,count);
    pack[9]=pack[10]=0;
    pack[19]=16; // Also expand constant fields such as zero rain at run start.
    QByteArray values(5+2*count,Qt::Uninitialized);
    put(values,0,values.size());
    values[4]=7;
    for (int i=0;i<count;++i) {
        const int j = converted ? i : target.index[i];
        const int sample=field.samples[j];
        if (!converted) {
            const auto value=field.value(j);
            if (sample==missing || !(value>=p.minValue && value<=p.maxValue)) return {};
        }
        qToBigEndian(quint16(sample),values.data()+5+i*2);
    }
    QByteArray out("GRIB\xff\xff\0\2",8);
    out.append(8,'\0');
    out += field.section[1].toByteArray();
    if (converted) {
        QByteArray local(5,0);
        local[4]=2;
        local += OmCredit::text;
        put(local,0,local.size());
        out += local;
    }
    out += grid;
    out += field.section[4].toByteArray();
    out += pack;
    out += QByteArray::fromHex("0000000606ff");
    out += values;
    out += "7777";
    qToBigEndian(quint64(out.size()),out.data()+8);
    return out;
}

QString stepName(int hour)
{
    return QString("PT%1H00M.grib2").arg(hour,3,10,QChar('0'));
}
}

Grid nativeGrid(const QByteArray &lon, const QByteArray &lat, const QDateTime &run, QRectF area)
{
    Field x,y;
    const auto &box=Downloads::iconNL;
    if (!Downloads::valid(area) || !box.contains(area) ||
        !x.read(lon,run,0,longitude) || !y.read(lat,run,0,latitude)) return {};
    // Round outwards on the existing Dutch grid, keeping a minimum 2x2 grid.
    const int west=qBound(0,int(std::floor((area.left()-box.left())/spacing+1e-8)),238);
    const int south=qBound(0,int(std::floor((area.top()-box.top())/spacing+1e-8)),187);
    const int east=qBound(west+1,int(std::ceil((area.right()-box.left())/spacing-1e-8)),239);
    const int north=qBound(south+1,int(std::ceil((area.bottom()-box.top())/spacing-1e-8)),188);
    const auto bounds=Downloads::bounds(box.left()+west*spacing,box.top()+south*spacing,
                                        box.left()+east*spacing,box.top()+north*spacing);
    const int nx=east-west+1, ny=north-south+1;
    return {bounds,nx,ny,nearest(x,y,bounds,nx,ny)};
}

// GRIB2 templates 4.0 and 4.8, in the same units and time convention as DWD.
// Values here are already ordered on the cropped grid.
QByteArray encode(const Grid &grid, const QDateTime &run, int hour, int product,
                  const QVector<float> &values)
{
    if (product<0 || product>=7 || values.isEmpty() || values.size()!=grid.index.size()) return {};
    const auto &p=products[product];
    const bool gust=p.field==Gust, stat=gust || p.field==Rain;
    auto stamp=[](QByteArray &a,int i,const QDateTime &t) {
        qToBigEndian(quint16(t.date().year()),a.data()+i);
        a[i+2]=t.date().month();
        a[i+3]=t.date().day();
        a[i+4]=t.time().hour();
    };
    QByteArray id=QByteArray::fromHex("0000001501004e00ff130101000000000000000001");
    stamp(id,12,run);
    QByteArray desc(stat ? 58 : 34,0);
    put(desc,0,desc.size());
    desc[4]=4;
    desc[8]=stat ? 8 : 0;
    desc[9]=p.category;
    desc[10]=p.number;
    desc[11]=2;
    desc[13]=11;
    put(desc,18,60*(gust ? hour-1 : stat ? 0 : hour));
    desc[22]=p.surface;
    put(desc,24,p.height);
    std::memset(desc.data()+28,255,6);
    if (stat) {
        stamp(desc,34,run.addSecs(hour*3600));
        desc[41]=1;
        desc[46]=gust ? 2 : 1;
        desc[47]=2;
        put(desc,49,60*(gust ? 1 : hour));
        desc[53]=char(255);
    }

    // Decimal packing preserves OM tenths (hundredths for temperature).
    int decimals=p.field==Pressure ? 0 : p.field==Temperature ? 2 : 1;
    const int factor=decimals==0 ? 1 : decimals==1 ? 10 : 100;
    Field field;
    field.samples.reserve(values.size());
    int minimum=std::numeric_limits<int>::max();
    for (double v : values) {
        if (!(v>=p.minValue && v<=p.maxValue)) return {};
        const int sample=qRound(v*factor);
        minimum=qMin(minimum,sample);
        field.samples.append(sample);
    }
    for (auto &v : field.samples) {
        v-=minimum;
        if (v>65535) return {};
    }
    QByteArray pack(21,0);
    pack[4]=5;
    float ref=minimum;
    quint32 bits;
    std::memcpy(&bits,&ref,sizeof(bits));
    put(pack,11,bits);
    pack[18]=decimals;
    field.section[1]=id;
    field.section[4]=desc;
    field.section[5]=pack;
    return regular(field,grid,p,true);
}

Forecast download(const Fetch &fetch, const QDateTime &now, const Options &options)
{
    if (!options.valid()) return {};
    QList<Product> selected;
    int countFiles=2;
    for (const auto &p : products) {
        if (!(options.fields & p.field)) continue;
        selected.append(p);
        countFiles+=options.hours/options.interval+int(p.needed(0));
    }
    const QString root = "https://opendata.dwd.de/weather/nwp/v1/m/icon-d2/p/";
    auto load = [&](const Product &p, const QString &path, int step=0) {
        return fetch(QUrl(root+p.name+"/r/"+path),step,countFiles);
    };
    const auto candidates = runs(load(selected.first(),""),now);
    for (const auto &run : candidates) {
        if (run.addSecs(options.hours*3600)<=now) continue;
        const QString path = run.toString("yyyy-MM-dd'T'hh:mm")+"/s/";
        // A newly published run may only contain the first few forecast hours.
        bool complete = true;
        for (const auto &p : selected) {
            const auto listing = load(p,path);
            if (listing.isEmpty()) return {};
            for (int hour=0;hour<=options.hours;hour+=options.interval) {
                if (p.needed(hour) && !listing.contains(("href=\""+stepName(hour)+"\"").toUtf8())) {
                    complete=false;
                    break;
                }
            }
            if (!complete) break;
        }
        if (!complete) continue;
        const auto lon = load(longitude,path+stepName(0),1);
        if (lon.isEmpty()) return {};
        const auto lat = load(latitude,path+stepName(0),2);
        const auto grid = nativeGrid(lon,lat,run,Downloads::iconNL);
        if (grid.index.isEmpty()) return {};
        QByteArray data;
        int step = 2;
        for (int hour=0;hour<=options.hours;hour+=options.interval) {
            for (const auto &p : selected) {
                if (!p.needed(hour)) continue;
                const auto raw = load(p,path+stepName(hour),++step);
                Field field;
                if (!field.read(raw,run,hour,p)) return {};
                const auto grib = regular(field,grid,p);
                if (grib.isEmpty()) return {};
                data += grib;
            }
        }
        return {run,data};
    }
    return {};
}
#endif
}
