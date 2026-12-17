#include "DwdWind.h"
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
        // Only offer 24-hour forecasts with at least twelve hours remaining.
        if (run.isValid() && run <= now && run >= now.addSecs(-12*3600) && !result.contains(run))
            result.append(run);
    }
    std::sort(result.begin(),result.end(),std::greater<QDateTime>());
    return result;
}

#ifndef HAVE_LIBAEC
bool available() { return false; }
Forecast download(const Fetch &, const QDateTime &) { return {}; }
#else
bool available() { return true; }

namespace {
constexpr int points = 542040;
constexpr int nx = 240, ny = 189, count = nx*ny;
constexpr double spacing = .02;
constexpr int missing = -1;
constexpr int lastHour = 24, interval = 3;

quint32 u32(QByteArrayView a, int i) { return qFromBigEndian<quint32>(a.data()+i); }
quint16 u16(QByteArrayView a, int i) { return qFromBigEndian<quint16>(a.data()+i); }
void put(QByteArray &a, int i, quint32 value) { qToBigEndian(value,a.data()+i); }

struct Field {
    QByteArrayView section[8];
    QVector<int> samples;
    // Only the DWD ICON-D2 native mesh and 16-bit CCSDS packing are supported.
    bool read(QByteArrayView data, const QDateTime &run, int hour, int category, int parameter)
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
        const bool wind = category==2;
        if (!rest.isEmpty() || id.size()!=21 || u16(id,5)!=78 ||
            QDate(u16(id,12),id[14],id[15])!=run.date() || QTime(id[16],id[17],id[18])!=run.time() ||
            grid.size()!=35 || u32(grid,6)!=points || u16(grid,12)!=101 ||
            grid.sliced(19)!=QByteArray::fromHex("c6b12daa91ad64045b26c1b6452a2a20") ||
            product.size()!=34 || u16(product,7)!=0 || quint8(product[9])!=category ||
            product[10]!=parameter || product[17]!=0 || u32(product,18)!=quint32(hour*60) ||
            (wind && (product[22]!=103 || product[23]!=0 || u32(product,24)!=10)) ||
            pack.size()!=25 || u16(pack,9)!=42 || pack[19]!=16 || pack[20]!=0 ||
            quint8(pack[21])!=14 || pack[22]!=32 || u16(pack,23)!=128 ||
            bitmap.size()<6 || payload.size()<=5) return false;
        const auto n = u32(pack,5);
        const bool mask = bitmap[5]==0;
        if (!n || n>points || (mask ? bitmap.size()!=6+points/8 :
            (quint8(bitmap[5])!=255 || bitmap.size()!=6 || n!=points))) return false;
        if (!wind && n!=points) return false;
        QByteArray raw(2*n,Qt::Uninitialized);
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
QVector<int> nearest(const Field &lon, const Field &lat)
{
    const auto &box = Downloads::iconNL;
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
QByteArray regular(const Field &field, const QVector<int> &index)
{
    const auto &box = Downloads::iconNL;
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
    QByteArray values(5+2*count,Qt::Uninitialized);
    put(values,0,values.size());
    values[4]=7;
    for (int i=0;i<count;++i) {
        const int sample=field.samples[index[i]];
        if (sample==missing || !(std::abs(field.value(index[i]))<150)) return {};
        qToBigEndian(quint16(sample),values.data()+5+i*2);
    }
    QByteArray out("GRIB\xff\xff\0\2",8);
    out.append(8,'\0');
    out += field.section[1].toByteArray();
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

Forecast download(const Fetch &fetch, const QDateTime &now)
{
    const QString root = "https://opendata.dwd.de/weather/nwp/v1/m/icon-d2/p/";
    auto load = [&](QString parameter, QString path, int step=0) {
        return fetch(QUrl(root+parameter+"/r/"+path),step,2+2*(lastHour/interval+1));
    };
    const auto candidates = runs(load("U_10M",""),now);
    for (const auto &run : candidates) {
        const QString path = run.toString("yyyy-MM-dd'T'hh:mm")+"/s/";
        // A newly published run may only contain the first few forecast hours.
        bool complete = true;
        for (auto component : {"U_10M","V_10M"}) {
            auto listing = load(component,path);
            if (listing.isEmpty()) return {};
            for (int hour=0;hour<=lastHour;hour+=interval)
                if (!listing.contains(("href=\""+stepName(hour)+"\"").toUtf8())) complete=false;
            if (!complete) break;
        }
        if (!complete) continue;
        const auto lon = load("CLON",path+stepName(0),1);
        if (lon.isEmpty()) return {};
        const auto lat = load("CLAT",path+stepName(0),2);
        Field x,y;
        if (!x.read(lon,run,0,191,2) || !y.read(lat,run,0,191,1)) return {};
        const auto index = nearest(x,y);
        if (index.isEmpty()) return {};
        QByteArray data;
        int step = 2;
        for (int hour=0;hour<=lastHour;hour+=interval) {
            for (int parameter : {2,3}) {
                const auto raw = load(parameter==2 ? "U_10M" : "V_10M",path+stepName(hour),++step);
                Field wind;
                if (!wind.read(raw,run,hour,2,parameter)) return {};
                const auto grib = regular(wind,index);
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
