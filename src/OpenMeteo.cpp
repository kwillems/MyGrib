#include "OpenMeteo.h"
#include "DownloadCatalog.h"
#include "IconGrid.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <QMap>

#ifndef HAVE_OMCORE
bool OpenMeteo::available() { return false; }
DwdWind::Forecast OpenMeteo::download(const Fetch &, const QDateTime &, const DwdWind::Options &, QRectF, const BatchFetch &) { return {}; }
#else
#include <om_file_format.h>

namespace OpenMeteo {
bool available() { return true; }
namespace {
using namespace DwdWind;
const QString root="https://openmeteo.s3.amazonaws.com/data_run/dwd_icon_d2_native/";
struct Variable {
    int field;
    const char *name;
    int firstHour;
    float scale;
};
// Same order as the DWD GRIB products. Native files store all times per point.
constexpr Variable variables[]={
    {Wind,"wind_u_component_10m",0,10}, {Wind,"wind_v_component_10m",0,10},
    {Gust,"wind_gusts_10m",1,10}, {Pressure,"pressure_msl",0,10},
    {Temperature,"temperature_2m",0,20}, {Rain,"precipitation",1,10},
    {Cloud,"cloud_cover",0,1}
};

QDateTime modelRun(const QByteArray &json,const QDateTime &now,const Options &options)
{
    const auto meta=QJsonDocument::fromJson(json).object();
    const auto run=QDateTime::fromString(meta["reference_time"].toString(),Qt::ISODate);
    const auto times=meta["valid_times"].toArray();
    const auto names=meta["variables"].toArray();
    if (!run.isValid() || run.timeSpec()!=Qt::UTC || run.time().minute() || run.time().second() ||
        run>now || run<now.addSecs(-12*3600) || run.addSecs(options.hours*3600)<=now ||
        !meta["crs_wkt"].toString().startsWith("GEOGCRS[\"ICON Native Grid\"") ||
        meta["temporal_resolution_seconds"].toInt()!=3600 || times.size()<=options.hours ||
        times.size()>73) return {};
    for (int i=0;i<times.size();++i)
        if (QDateTime::fromString(times[i].toString(),Qt::ISODate)!=run.addSecs(i*3600)) return {};
    for (const auto &v : variables)
        if ((options.fields & v.field) && !names.contains(QString::fromLatin1(v.name))) return {};
    return run;
}

using Series=QVector<QVector<float>>;
bool readSeries(const Variable &v,const QUrl &url,const Grid &grid,int hours,int times,
                const Fetch &fetch,int step,int count,Series &values,const BatchFetch &batch)
{
    constexpr int suffix=65536;
    Object file;
    Range tail{file,-1,suffix};
    const auto bytes=fetch(url,step,count,&tail);
    if (bytes.size()!=suffix || file.size<suffix || file.size>128*1024*1024 || file.etag.isEmpty()) return false;
    const uint64_t base=file.size-suffix;
    const auto ptr=[&](uint64_t offset) { return bytes.constData()+(offset-base); };
    uint64_t offset=0,size=0;
    if (!om_trailer_read(bytes.constData()+suffix-om_trailer_size(),&offset,&size) ||
        offset<base || offset%8 || offset>=uint64_t(file.size)-om_trailer_size() ||
        size!=uint64_t(file.size)-offset-om_trailer_size() ||
        om_variable_validate(ptr(offset),size)!=ERROR_OK) return false;
    const auto var=om_variable_init(ptr(offset));
    if (om_variable_get_type(var)!=DATA_TYPE_FLOAT_ARRAY || om_variable_get_dimensions_count(var)!=3 ||
        om_variable_get_compression(var)!=COMPRESSION_PFOR_DELTA2D_INT16 ||
        om_variable_get_scale_factor(var)!=v.scale || om_variable_get_add_offset(var)!=0) return false;
    const auto dims=om_variable_get_dimensions(var);
    const auto chunks=om_variable_get_chunks(var);
    const uint64_t span=times-v.firstHour;
    if (dims[0]!=1 || dims[1]!=points || dims[2]!=span || chunks[0]!=1 ||
        chunks[1]<8 || chunks[1]>128 || chunks[2]!=span) return false;
    const int width=int(chunks[1]);
    uint64_t pos=0,length=0,origin=0,n=0;
    if (om_variable_chunk_index_read(var,&pos,&length,&origin,&n)!=ERROR_OK ||
        pos<base || pos>offset || length>offset-pos || origin!=0 || n!=uint64_t((points+width-1)/width+1))
        return false;
    QVector<uint64_t> lut(n);
    if (om_variable_decode_chunk_index(var,ptr(pos),length,lut.data(),n)!=ERROR_OK ||
        lut.last()>pos || !std::is_sorted(lut.cbegin(),lut.cend())) return false;

    // Many output nodes share a triangle. Read its chunk just once. Merge
    // nearby byte ranges to avoid a network round trip for every small gap.
    QMap<int,QList<int>> needed;
    for (int i=0;i<grid.index.size();++i) needed[grid.index[i]/width].append(i);
    const auto ids=needed.keys();
    values.resize(hours+1);
    for (auto &row : values) row.resize(grid.index.size());
    QVector<float> decoded(width*span);
    // Group adjacent requests without changing the order used for decoding.
    Ranges parts;
    QVector<int> ends;
    QByteArrayList blocks;
    for (int i=0, next=0;i<ids.size();) {
        while (next<ids.size() && int(parts.size())<(batch ? maxBatch : 1)) {
            const int begin=next;
            const auto start=lut[ids[begin]];
            ++next;
            while (next<ids.size() && lut[ids[next]]-lut[ids[next-1]+1]<=32000 &&
                   lut[ids[next]+1]-start<=2*1024*1024) ++next;
            const auto len=lut[ids[next-1]+1]-start;
            if (!len || len>2*1024*1024) return false;
            parts.push_back({file,qint64(start),int(len),
                             .05+.95*begin/ids.size(),.05+.95*next/ids.size()});
            ends.append(next);
        }
        blocks=batch ? batch(url,step,count,parts)
                     : QByteArrayList{fetch(url,step,count,&parts.front())};
        if (blocks.size()!=ends.size()) return false;
        for (int part=0;part<ends.size();++part) {
            const auto &data=blocks[part];
            const uint64_t start=parts[part].offset;
            const int end=ends[part];
            if (data.size()!=parts[part].length) return false;
            for (;i<end;++i) {
                const uint64_t id=ids[i], first=id*width;
                const uint64_t from[]={0,first,0}, shape[]={1,std::min<uint64_t>(width,points-first),span}, zero[]={0,0,0};
                OmDecoder_t dec{};
                if (om_decoder_init(&dec,var,3,from,shape,zero,shape,0,0)!=ERROR_OK) return false;
                const auto bufferSize=om_decoder_read_buffer_size(&dec);
                if (!bufferSize || bufferSize>1024*1024) return false;
                QVector<uint64_t> scratch((bufferSize+7)/8);
                OmError_t err=ERROR_OK;
                if (lut[id]==lut[id+1] ||
                    !om_decoder_decode_chunks(&dec,{id,id+1},data.constData()+(lut[id]-start),
                        lut[id+1]-lut[id],decoded.data(),scratch.data(),&err) || err!=ERROR_OK) return false;
                for (int k : needed[id]) {
                    const auto row=decoded.constData()+(grid.index[k]-first)*span;
                    for (int h=v.firstHour;h<=hours;++h) {
                        float value=row[h-v.firstHour];
                        if (!std::isfinite(value)) return false;
                        if (v.field==Pressure) value*=100;
                        if (v.field==Temperature) value+=273.15f;
                        if (v.field==Rain) {
                            if (value<0) return false;
                            // OM gives hourly totals. GRIB stores accumulation from
                            // model start, including hours skipped by a 3h selection.
                            value+=values[h-1][k];
                        }
                        values[h][k]=value;
                    }
                }
            }
        }
        parts.clear();
        ends.clear();
        blocks.clear();
    }
    return true;
}
}

DwdWind::Forecast download(const Fetch &fetch,const QDateTime &now,const DwdWind::Options &options,QRectF area,const BatchFetch &batch)
{
    if (!options.valid() || (options.fields & ~Sailing) || !Downloads::valid(area) ||
        !Downloads::iconNL.contains(area)) return {};
    const auto json=fetch(QUrl(root+"latest.json"),0,0,nullptr);
    const auto run=modelRun(json,now,options);
    if (!run.isValid()) return {};
    const int times=QJsonDocument::fromJson(json).object()["valid_times"].toArray().size();
    const QString path=root+run.toString("yyyy/MM/dd/hhmm'Z/'");
    int count=2;
    for (const auto &v : variables) if (options.fields & v.field) ++count;
    auto coordinate=[&](const QString &field,int step) {
        const QString url="https://opendata.dwd.de/weather/nwp/v1/m/icon-d2/p/"+field+
            "/r/"+run.toString("yyyy-MM-dd'T'hh:mm")+"/s/PT000H00M.grib2";
        return fetch(QUrl(url),step,count,nullptr);
    };
    const auto lon=coordinate("CLON",1);
    if (lon.isEmpty()) return {};
    const auto grid=nativeGrid(lon,coordinate("CLAT",2),run,area);
    if (grid.index.isEmpty()) return {};
    QByteArrayList frames; frames.resize(options.hours+1);
    int step=2;
    for (int product=0;product<int(std::size(variables));++product) {
        const auto &v=variables[product];
        if (!(options.fields & v.field)) continue;
        Series values;
        if (!readSeries(v,QUrl(path+v.name+".om"),grid,options.hours,times,fetch,++step,count,values,batch)) return {};
        for (int h=0;h<=options.hours;h+=options.interval) {
            if (v.field==Gust && h==0) continue;
            const auto message=encode(grid,run,h,product,values[h]);
            if (message.isEmpty()) return {};
            frames[h]+=message;
        }
    }
    return {run,frames.join()};
}
}
#endif
