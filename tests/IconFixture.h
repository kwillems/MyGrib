#pragma once
#include <QByteArray>
#include <QtEndian>
#include <libaec.h>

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
