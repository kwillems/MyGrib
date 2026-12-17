#pragma once
#include <QDateTime>
#include <QUrl>
#include <functional>

namespace DwdWind {
bool available();
QList<QDateTime> runs(const QByteArray &index, const QDateTime &now);
struct Forecast {
    QDateTime run;
    QByteArray grib;
};
// A null response stops the request (cancellation or network failure).
using Fetch = std::function<QByteArray(const QUrl &, int step, int count)>;
Forecast download(const Fetch &fetch, const QDateTime &now);
}
