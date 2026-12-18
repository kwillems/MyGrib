#pragma once
#include "DwdWind.h"
#include <QRectF>
#include <vector>

namespace OpenMeteo {
bool available();
struct Object {
    qint64 size = 0;
    QByteArray etag;
};
// A suffix read (offset -1) establishes the object size and ETag. Every
// subsequent range must come from this same version of the file.
struct Range {
    Object &object;
    qint64 offset;
    int length;
    double begin = 0, end = 0.05; // part of this variable's progress
};
using Fetch = std::function<QByteArray(const QUrl &, int step, int count, Range *)>;
constexpr int maxBatch = 4;
using Ranges = std::vector<Range>;
using BatchFetch = std::function<QByteArrayList(const QUrl &, int, int, Ranges &)>;
DwdWind::Forecast download(const Fetch &, const QDateTime &, const DwdWind::Options &, QRectF area,
                           const BatchFetch &batch = {});
}
