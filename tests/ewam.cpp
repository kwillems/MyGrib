#include "Ewam.h"
#include <QFile>
#include <QtEndian>
#include <bzlib.h>
#include <cstdio>

#define CHECK(x) if (!(x)) { fprintf(stderr,"Failed line %d: %s\n",__LINE__,#x); return 1; }

// Sparse DWD grid with one value before the selection, one at 54N 3E.
static QByteArray sample(int product,int hour)
{
    auto a=QByteArray::fromHex(
        "47524942ffff0a020000000000035d9f0000001501004e000013010107ea0c1200000000020000000502"
        "0000004803000005c96e0000000006ffffffffffffffffffffffffffffff0000020e000002d100000000"
        "ffffffff03ef148014d4f2603001c9c3800280de80000186a00000c35000"
        "000000220400000000000300ffca0000000100000000650000000000ffffffffffff"
        "0000001505000000020000000000000000000208000000b9340600");
    a[124]=product;
    a[135]=hour;
    a.append(QByteArray(47406,0));
    a[175]=char(128);
    const int i=240*526+135;
    a[175+i/8]=128>>(i%8);
    a+=QByteArray::fromHex("000000070709");
    a+=char(product+hour);
    a+="7777";
    qToBigEndian(quint64(a.size()),a.data()+8);
    unsigned n=65536;
    QByteArray result(n,0);
    if (BZ2_bzBuffToBuffCompress(result.data(),&n,a.data(),a.size(),1,0,30)!=BZ_OK) return {};
    return result.left(n);
}

int main(int argc,char **argv)
{
    const auto run=QDateTime::fromString("2026-12-18T00:00:00Z",Qt::ISODate);
    const auto now=run.addSecs(14*3600);
    const auto area=Downloads::bounds(2.9,53.95,3.1,54.05);
    // Optionally replay a directory of saved DWD indexes and compressed fields.
    if (argc==3) {
        auto waves=Ewam::download([&](QUrl url,int,int){
            const auto code=url.path().section('/',-2,-2).toUpper();
            QFile in(QString(argv[1])+"/"+code+(url.fileName().isEmpty() ? ".html" :
                     "_"+url.fileName().section('_',3).left(3)+".bz2"));
            return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
        },run.addSecs(5*3600),Downloads::bounds(-1,51,8,56),12,3);
        QFile out(argv[2]);
        CHECK(waves.run==run && out.open(QIODevice::WriteOnly) && out.write(waves.grib)==waves.grib.size());
        return 0;
    }
    int files=0, interval=3;
    bool partial=false,wrong=false;
    auto fetch=[&](QUrl url,int step,int total)->QByteArray {
        const auto code=url.path().section('/',-2,-2).toUpper();
        if (!step) {
            QByteArray index="";
            if (!url.path().contains("/00/")) return index;
            for (int h=0;h<=(partial && code=="TM10" ? 12 : 24);h+=interval)
                index+=QString("href=\"EWAM_%1_2026121800_%2.grib2.bz2\"").arg(code)
                    .arg(h,3,10,QChar('0')).toLatin1();
            return index;
        }
        ++files;
        if (total!=3*(1+12/interval)) return {};
        return sample(code=="SWH" ? 3 : code=="MWD" ? 14 : 15,
                      url.fileName().section('_',3).left(3).toInt()+int(wrong));
    };
    auto forecast=Ewam::download(fetch,now,area,12,3,run.addSecs(6*3600));
    CHECK(forecast.run==run && files==15 && Downloads::supportedGrib2(forecast.grib));
    const auto &a=forecast.grib;
    CHECK(a[135]==6 && a[175]==8 && a[182]==9 && a[187+135]==9);
    if (argc==2) {
        QFile out(argv[1]);
        CHECK(out.open(QIODevice::WriteOnly) && out.write(a)==a.size());
    }
    CHECK(Ewam::download(fetch,run.addSecs(4*3600),area,12,3).run==run);
    interval=1;
    auto hourly=Ewam::download(fetch,run.addSecs(4*3600),area,12,interval);
    CHECK(hourly.run==run && hourly.grib.size()==39*187 && hourly.grib[187+135]==1);
    interval=3;
    files=0;
    partial=true;
    CHECK(Ewam::download(fetch,now,area,12,3,run.addSecs(6*3600)).grib.isEmpty());
    CHECK(Ewam::download(fetch,now,area,12,3).grib.isEmpty());
    CHECK(Ewam::download(fetch,now,area,12,2).grib.isEmpty());
    CHECK(Ewam::download(fetch,now,Downloads::bounds(-71,41,-70,42),12,3).grib.isEmpty());
    CHECK(files==0);
    partial=false;
    wrong=true;
    CHECK(Ewam::download(fetch,now,area,12,3,run.addSecs(6*3600)).grib.isEmpty());
    CHECK(files==1);
    wrong=false;
    CHECK(Ewam::download(fetch,now,Downloads::iconNL,12,3,run.addSecs(6*3600)).grib.isEmpty());
    return 0;
}
