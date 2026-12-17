#include "DwdWind.h"
#include "DownloadCatalog.h"
#include <QDebug>
#include <QtEndian>
#include <libaec.h>
#include <cstring>

#define CHECK(condition) do { if (!(condition)) { qCritical() << __LINE__ << #condition; return 1; } } while (false)

namespace {
constexpr int size = 240*189;
constexpr int mesh = 542040;
void put(QByteArray &a, int i, quint32 value) { qToBigEndian(value,a.data()+i); }

// Put a reversed Netherlands grid in the first part of a synthetic mesh.
// The wind bitmap omits all other points. No network or bundled forecasts.
QByteArray sample(bool coordinate, int parameter)
{
    QByteArray id = QByteArray::fromHex("0000001501004e00ff13010107ea0c110f00000001");
    QByteArray grid = QByteArray::fromHex("00000023030000084558000000650600002f01c6b12daa91ad64045b26c1b6452a2a20");
    QByteArray product = QByteArray::fromHex("000000220400000000020202000b000000000000000067000000000affffffffffff");
    product[9] = coordinate ? char(191) : 2;
    product[10] = char(parameter);
    if (coordinate) {
        product[22]=1;
        put(product,24,0);
    }
    QByteArray pack = QByteArray::fromHex("000000190500080310002a00000000800d000010000e200080");
    const int n = coordinate ? mesh : size;
    put(pack,5,n);
    if (coordinate) put(pack,11,parameter==2 ? 0x40500000 : 0x424d0000); // 3.25 or 51.25
    QByteArray mask = QByteArray::fromHex("0000000606ff");
    if (!coordinate) {
        mask[5]=0;
        mask.append(size/8,char(255));
        mask.append((mesh-size)/8,char(0));
        put(mask,0,mask.size());
    }
    QByteArray raw(2*n,char(255));
    for (int i=0;i<size;++i) {
        const int reverse = size-1-i;
        const int axis = parameter==2 ? reverse%240 : reverse/240;
        const int value = coordinate ? qRound(axis*.02*8192) : parameter+i;
        qToBigEndian(quint16(value),raw.data()+2*i);
    }
    QByteArray packed(5+3*n,0);
    aec_stream stream{};
    stream.bits_per_sample=16;
    stream.flags=AEC_DATA_MSB | AEC_DATA_PREPROCESS;
    stream.block_size=32;
    stream.rsi=128;
    stream.next_in=reinterpret_cast<unsigned char *>(raw.data());
    stream.avail_in=raw.size();
    stream.next_out=reinterpret_cast<unsigned char *>(packed.data()+5);
    stream.avail_out=packed.size()-5;
    if (aec_buffer_encode(&stream)!=AEC_OK) return {};
    packed.resize(5+stream.total_out);
    put(packed,0,packed.size());
    packed[4]=7;
    auto msg = QByteArray("GRIB\xff\xff\0\2",8)+QByteArray(8,0)+id+grid+product+pack+mask+packed+"7777";
    qToBigEndian(quint64(msg.size()),msg.data()+8);
    return msg;
}
}

int main()
{
    const auto now = QDateTime::fromString("2026-12-17T18:45:00Z",Qt::ISODate);
    const QByteArray index = R"(<a href="2026-12-17T15%3A00/"><a href="2026-12-17T18:00/">
        <a href="2026-12-16T18:00/"><a href="2026-12-17T21:00/">)";
    const auto runs = DwdWind::runs(index,now);
    CHECK(runs.size()==2 && runs.first().time().hour()==18);
    const auto lon=sample(true,2), lat=sample(true,1), u=sample(false,2), v=sample(false,3);
    const DwdWind::Options defaults;
    CHECK(defaults.fields==DwdWind::Sailing && defaults.hours==24 && defaults.interval==1);
    CHECK(defaults.valid() && defaults.estimatedMB()>100);
    CHECK((DwdWind::Options{DwdWind::Compact,24,3}.estimatedMB()<defaults.estimatedMB()));
    CHECK((DwdWind::Options{DwdWind::Extended,48,1}.estimatedMB()>defaults.estimatedMB()));
    CHECK(!(DwdWind::Options{0}.valid()) && !(DwdWind::Options{1024}.valid()));
    CHECK(!(DwdWind::Options{DwdWind::Wind,72,1}.valid()));
    CHECK(!(DwdWind::Options{DwdWind::Wind,12,2}.valid()));
    int fault=0;
    auto load = [&](QUrl url,int step,int) -> QByteArray {
        const auto path=url.path();
        if (path.endsWith("/r/")) return index;
        if (path.contains("T18:00")) return "incomplete";
        if (!path.contains("T15:00")) return {};
        if (path.endsWith("/s/")) {
            QByteArray listing;
            for (int i=path.contains("/VMAX_10M/") ? 1 : 0;i<=24;++i)
                listing += QString("href=\"PT%1H00M.grib2\"").arg(i,3,10,QChar('0')).toUtf8();
            return listing;
        }
        if (path.contains("/CLON/")) return lon;
        if (path.contains("/CLAT/")) return lat;
        QByteArray data = path.contains("/U_10M/") ? u : v;
        if (data.isEmpty()) return {};
        constexpr int p = 16+21+35;
        const int hour = url.fileName().mid(2,3).toInt();
        put(data,p+18,hour*60);
        const bool gust = path.contains("/VMAX_10M/");
        if (gust || path.contains("/TOT_PREC/")) {
            if (gust && !hour) return {};
            data.insert(p+34,QByteArray(24,0));
            put(data,p,58);
            data[p+8]=8;
            data[p+9]=gust ? 2 : 1;
            data[p+10]=gust ? 22 : 52;
            data[p+22]=gust ? 103 : 1;
            put(data,p+24,gust ? 10 : 0);
            put(data,p+18,gust ? (hour-1)*60 : 0);
            const auto end=runs.last().addSecs(hour*3600);
            qToBigEndian(quint16(end.date().year()),data.data()+p+34);
            data[p+36]=end.date().month();
            data[p+37]=end.date().day();
            data[p+38]=end.time().hour();
            data[p+41]=1;
            data[p+46]=gust ? 2 : 1;
            data[p+47]=2;
            put(data,p+49,gust ? 60 : hour*60);
            if (fault==5 && gust) put(data,p+49,180);
            if (fault==6 && !gust) data[p+46]=2;
            if (!hour) { // Constant zero precipitation at run start.
                data[p+58+19]=0;
                const int payload=p+58+25+6+mesh/8;
                data.truncate(payload+5);
                put(data,payload,5);
                data.append("7777");
            }
            qToBigEndian(quint64(data.size()),data.data()+8);
        }
        if (step==4) {
            if (fault==1) data[16+16]=12; // different run
            if (fault==2) data.chop(1);
            if (fault==3) data[16+21+19]=0; // different mesh
            if (fault==4) return {};
        }
        return data;
    };
    auto forecast = DwdWind::download(load,now,{DwdWind::Wind,24,3});
    CHECK(forecast.run==runs.last() && Downloads::supportedGrib2(forecast.grib));
    auto rest = QByteArrayView(forecast.grib);
    for (int i=0;i<18;++i) {
        CHECK(rest.size()>=16);
        const auto length=qFromBigEndian<quint64>(rest.data()+8);
        CHECK(length==16+21+72+34+21+6+5+2*size+4 && length<=quint64(rest.size()));
        CHECK(qFromBigEndian<quint32>(rest.data()+16+21+72+18)==quint32(i/2*180));
        const auto *values=rest.data()+length-4-2*size;
        for (int j=0;j<size;++j)
            CHECK(qFromBigEndian<quint16>(values+2*j)==size-1-j+2+i%2);
        rest=rest.sliced(length);
    }
    CHECK(rest.isEmpty());
    for (fault=1;fault<=4;++fault) CHECK(DwdWind::download(load,now,{DwdWind::Wind,24,3}).grib.isEmpty());
    fault=0;
    for (int interval : {1,3}) {
        const auto timed=DwdWind::download(load,now,{DwdWind::Gust|DwdWind::Rain,12,interval});
        CHECK(Downloads::supportedGrib2(timed.grib));
        auto messages=QByteArrayView(timed.grib);
        for (int h=0;h<=12;h+=interval) {
            for (bool gust : {true,false}) {
                if (gust && !h) continue;
                constexpr int p=16+21+72;
                CHECK(messages.size()>=p+58);
                const auto length=qFromBigEndian<quint64>(messages.data()+8);
                CHECK(length==p+58+21+6+5+2*size+4 && length<=quint64(messages.size()));
                CHECK(messages[p+10]==(gust ? 22 : 52));
                CHECK(qFromBigEndian<quint32>(messages.data()+p+18)==quint32(gust ? (h-1)*60 : 0));
                CHECK(qFromBigEndian<quint32>(messages.data()+p+49)==quint32(gust ? 60 : h*60));
                if (!h) CHECK(messages.sliced(length-4-2*size,2*size)==QByteArray(2*size,0));
                messages=messages.sliced(length);
            }
        }
        CHECK(messages.isEmpty());
    }
    for (fault=5;fault<=6;++fault)
        CHECK(DwdWind::download(load,now,{DwdWind::Gust|DwdWind::Rain,12,3}).grib.isEmpty());
    return 0;
}
