#pragma once
#include <QDateTime>
#include <QUrl>
#include <functional>

namespace DwdWind {
enum Variable {
    Wind = 1, Gust = 2, Pressure = 4, Temperature = 8, Rain = 16, Cloud = 32,
    DewPoint = 64, Humidity = 128, Cape = 256, Reflectivity = 512
};
constexpr int Compact = Wind | Gust;
constexpr int Sailing = Compact | Pressure | Temperature | Rain | Cloud;
constexpr int Extended = Sailing | DewPoint | Humidity | Cape | Reflectivity;
struct Options {
    int fields = Sailing;
    int hours = 24;
    int interval = 1;
    bool valid() const;
    int estimatedMB() const;
};

bool available();
QList<QDateTime> runs(const QByteArray &index, const QDateTime &now);
struct Forecast {
    QDateTime run;
    QByteArray grib;
};
// A null response stops the request (cancellation or network failure).
using Fetch = std::function<QByteArray(const QUrl &, int step, int count)>;
Forecast download(const Fetch &fetch, const QDateTime &now, const Options &options);
}
