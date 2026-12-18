#include "OpenMeteo.h"
#include "DownloadCatalog.h"
#include "OmCredit.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QDebug>
#include <QtEndian>
#include "IconFixture.h"
#include <om_file_format.h>
#include <cstring>

#define CHECK(condition) do { if (!(condition)) { qCritical() << __LINE__ << #condition; return 1; } } while (false)

// One repeated, compressed time series on a synthetic ICON mesh. Use the
// upstream encoder so these tests need neither live services nor GRIB files.
static QByteArray omFile(int steps)
{
    const uint64_t shape[]={1,542040,uint64_t(steps)}, chunk[]={1,20,uint64_t(steps)}, zero[]={0,0,0};
    OmEncoder_t encoder{};
    const auto type=DATA_TYPE_FLOAT_ARRAY;
    const auto mode=COMPRESSION_PFOR_DELTA2D_INT16;
    if (om_encoder_init(&encoder,10,0,mode,type,shape,chunk,3)!=ERROR_OK) return {};
    QVector<float> series(20*steps);
    for (int i=0;i<series.size();++i) series[i]=float(i%steps+1)/10;
    QVector<uint64_t> scratch((om_encoder_chunk_buffer_size(&encoder)+7)/8);
    QByteArray packed(om_encoder_compressed_chunk_buffer_size(&encoder),0);
    const auto n=om_encoder_compress_chunk(&encoder,series.data(),chunk,zero,chunk,0,0,
        reinterpret_cast<uint8_t *>(packed.data()),reinterpret_cast<uint8_t *>(scratch.data()));
    if (!n || n>uint64_t(packed.size())) return {};
    packed.resize(n);
    QByteArray file(om_header_write_size(),0);
    om_header_write(file.data());
    QVector<uint64_t> offsets{uint64_t(file.size())};
    for (uint64_t i=0;i<om_encoder_count_chunks(&encoder);++i) {
        file+=packed;
        offsets.append(file.size());
    }
    const auto start=file.size();
    QByteArray lut(om_encoder_lut_buffer_size(offsets.data(),offsets.size()),0);
    const auto len=om_encoder_compress_lut(offsets.data(),offsets.size(),
        reinterpret_cast<uint8_t *>(lut.data()),lut.size());
    if (!len || len>uint64_t(lut.size())) return {};
    file.append(lut.constData(),len);
    while (file.size()%8) file.append(char(0));
    const auto root=file.size();
    const auto size=om_variable_write_numeric_array_size(0,0,3);
    file.resize(root+size+om_trailer_size());
    om_variable_write_numeric_array(file.data()+root,0,0,nullptr,nullptr,"",type,mode,10,0,3,shape,chunk,len,start);
    om_trailer_write(file.data()+root+size,root,size);
    return file;
}

int main(int argc,char **argv)
{
    const auto now=QDateTime::fromString("2026-12-17T19:30:00Z",Qt::ISODate);
    const auto area=Downloads::bounds(4.52,52.96,6.95,53.62);
    QJsonArray times;
    for (int h=0;h<=48;++h) times.append(now.addSecs(h*3600-5400).toString(Qt::ISODate));
    QJsonObject meta{{"reference_time",times.first()},{"valid_times",times},
        {"temporal_resolution_seconds",3600},{"crs_wkt","GEOGCRS[\"ICON Native Grid\""},
        {"variables",QJsonArray{"wind_u_component_10m","wind_v_component_10m"}}};
    int calls=0;
    auto stop=[&](const QUrl &,int step,int,OpenMeteo::Range *) {
        ++calls;
        return step ? QByteArray() : QJsonDocument(meta).toJson();
    };
    DwdWind::Options opt{DwdWind::Wind,24,1};
    CHECK(OpenMeteo::download(stop,now,opt,area).grib.isEmpty() && calls==2);
    CHECK(OpenMeteo::download(stop,now,{DwdWind::Extended},area).grib.isEmpty() && calls==2);
    CHECK(OpenMeteo::download(stop,now,opt,{}).grib.isEmpty() && calls==2);
    CHECK(OpenMeteo::download(stop,now.addDays(1),opt,area).grib.isEmpty() && calls==3);
    CHECK(OpenMeteo::download(stop,now.addDays(-1),opt,area).grib.isEmpty() && calls==4);
    CHECK(OpenMeteo::download(stop,now,{},area).grib.isEmpty() && calls==5);
    auto incomplete=times;
    incomplete.removeAt(3);
    meta["valid_times"]=incomplete;
    CHECK(OpenMeteo::download(stop,now,opt,area).grib.isEmpty() && calls==6);
    meta["valid_times"]=times;
    meta["variables"]=QJsonArray{"precipitation","wind_gusts_10m"};
    auto lon=sample(true,2),lat=sample(true,1);
    lon[32]=lat[32]=18; // synthetic coordinates were stamped at 15 UTC
    const auto om=omFile(48);
    CHECK(om.size()>65536);
    int fault=0;
    auto synthetic=[&](const QUrl &url,int step,int,OpenMeteo::Range *range) -> QByteArray {
        if (!step) return QJsonDocument(meta).toJson();
        if (!range) return step==1 ? lon : lat;
        if (range->offset<0) {
            range->object={om.size(),"fixture"};
            auto tail=om.right(range->length);
            if (fault==1) tail[tail.size()-1]=127;
            return tail;
        }
        if (fault==2 && url.fileName()=="precipitation.om") return {};
        return om.mid(range->offset,range->length);
    };
    const DwdWind::Options threeHours{DwdWind::Gust|DwdWind::Rain,12,3};
    auto result=OpenMeteo::download(synthetic,now,threeHours,area);
    CHECK(Downloads::supportedGrib2(result.grib));
    int batches=0;
    auto batch=[&](const QUrl &url,int step,int count,OpenMeteo::Ranges &parts) {
        ++batches;
        QByteArrayList blocks;
        for (auto &part : parts) blocks.append(synthetic(url,step,count,&part));
        if (fault==3) blocks.removeLast();
        return blocks;
    };
    CHECK(OpenMeteo::download(synthetic,now,threeHours,area,batch).grib==result.grib && batches>=2);
    fault=3;
    CHECK(OpenMeteo::download(synthetic,now,threeHours,area,batch).grib.isEmpty());
    fault=0;
    QByteArrayView rest(result.grib);
    for (int hour : {0,3,6,9,12}) {
        for (bool gust : {true,false}) {
            if (hour==0 && gust) continue;
            CHECK(rest.size()>=42);
            auto first=rest.data();
            const auto length=qFromBigEndian<quint64>(first+8);
            const auto grid=37+qFromBigEndian<quint32>(first+37);
            CHECK(length<=quint64(rest.size()) && length>=grid+72+58+21);
            CHECK(qFromBigEndian<quint32>(first+grid+30)==123 && qFromBigEndian<quint32>(first+grid+34)==35);
            const auto product=first+grid+72;
            CHECK(product[10]==(gust ? 22 : 52));
            CHECK(qFromBigEndian<quint32>(product+49)==quint32(60*(gust ? 1 : hour)));
            auto bits=qFromBigEndian<quint32>(product+58+11);
            float reference;
            std::memcpy(&reference,&bits,sizeof(bits));
            CHECK(reference==(gust ? hour : hour*(hour+1)/2));
            rest=rest.sliced(length);
        }
    }
    CHECK(rest.isEmpty());
    for (fault=1;fault<=2;++fault)
        CHECK(OpenMeteo::download(synthetic,now,threeHours,area).grib.isEmpty());
    // Optional real run replay. Supply OM directory, coordinate directory and output file.
    if (argc<4) return 0;
    qint64 transferred=0;
    int requests=0;
    auto fetch=[&](const QUrl &url,int step,int,OpenMeteo::Range *range) -> QByteArray {
        const auto name=step==0 ? "meta.json" : range ? url.fileName() : step==1 ? "CLON-0" : "CLAT-0";
        QFile f(QString(range || !step ? argv[1] : argv[2])+"/"+name);
        if (!f.open(QIODevice::ReadOnly)) return {};
        if (!range) return f.readAll();
        auto &r=*range;
        if (r.offset==-1) {
            r.object.size=f.size();
            r.object.etag="test";
        }
        if (!f.seek(r.offset==-1 ? f.size()-r.length : r.offset)) return {};
        ++requests;
        transferred+=r.length;
        return f.read(r.length);
    };
    auto forecast=OpenMeteo::download(fetch,now,{DwdWind::Sailing,48,1},area);
    qInfo()<<requests<<transferred<<forecast.grib.size();
    CHECK(Downloads::supportedGrib2(forecast.grib));
    CHECK(requests<100 && transferred<3000000);
    QFile file(argv[3]);
    CHECK(file.open(QIODevice::WriteOnly) && file.write(forecast.grib)==forecast.grib.size());
    file.close();
    CHECK(OmCredit::present(file.fileName()));
    return 0;
}
