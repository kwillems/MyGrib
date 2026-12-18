#pragma once
#include "DwdWind.h"
#include "DownloadCatalog.h"

namespace Ewam {
inline const QRectF domain = Downloads::bounds(-10.5,30,42,66);
inline const QString root = "https://opendata.dwd.de/weather/maritime/wave_models/ewam/grib/";
// For combined files start is the weather run, not necessarily the wave run.
DwdWind::Forecast download(const DwdWind::Fetch &fetch, QDateTime now, QRectF area,
                           int hours, int interval, QDateTime start = {});
}
