#pragma once
#include <QStringList>
#include <QByteArrayView>
#include <cmath>

namespace GribTools {
inline QStringList remember(QStringList paths, const QString &path)
{
    paths.removeAll(path);
    paths.prepend(path);
    return paths.mid(0, 15);
}

inline QString saildocs(double west, double south, double east, double north)
{
    if (!(west >= -180 && west < east && east <= 180 &&
          south >= -90 && south < north && north <= 90) || east-west > 180)
        return {};
    auto coord = [](int degree, bool latitude) {
        return QString::number(std::abs(degree)) +
               (latitude ? (degree < 0 ? "S" : "N") : (degree < 0 ? "W" : "E"));
    };
    return QStringLiteral("send gfs:%1,%2,%3,%4|0.5,0.5|0,3..72|PRESS,WIND")
        .arg(coord(std::floor(south),true), coord(std::ceil(north),true),
             coord(std::floor(west),false), coord(std::ceil(east),false));
}
}

namespace GribTools {
// Euros publishes concatenated GRIB edition 1 messages. Reject HTML,
// incomplete responses and trailing garbage before replacing a local file.
inline bool completeEurosFile(QByteArrayView data)
{
    if (data.isEmpty()) return false;
    while (!data.isEmpty()) {
        if (data.size() < 12 || !data.startsWith("GRIB") || data[7] != 1) return false;
        const auto *p = reinterpret_cast<const unsigned char *>(data.data());
        const int length = (p[4]<<16) | (p[5]<<8) | p[6];
        if (length < 40 || length > data.size() || !data.first(length).endsWith("7777"))
            return false;
        data = data.sliced(length);
    }
    return true;
}
}
