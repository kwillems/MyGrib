#pragma once
#include "DwdWind.h"
#include <QRectF>

namespace DwdWind {
constexpr int points = 542040;
struct Grid {
    QRectF box;
    int nx, ny;
    QVector<int> index;
};
Grid nativeGrid(const QByteArray &lon, const QByteArray &lat, const QDateTime &run, QRectF area);
QByteArray encode(const Grid &, const QDateTime &, int hour, int product,
                  const QVector<float> &values);
}
