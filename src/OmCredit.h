#pragma once
#include <QFile>

namespace OmCredit {
// Embed attribution in GRIB2 local-use section 2 so renaming keeps it intact.
inline constexpr char text[] =
    "ICON-D2: Deutscher Wetterdienst via https://open-meteo.com/ | "
    "https://creativecommons.org/licenses/by/4.0/ | MyGrib: cropped and regridded to GRIB2";
inline bool present(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && file.read(512).contains(text);
}
inline const char *html =
    "Deutscher Wetterdienst via <a href=\"https://open-meteo.com/\">Open-Meteo</a> · "
    "<a href=\"https://creativecommons.org/licenses/by/4.0/\">CC BY 4.0</a> · MyGrib GRIB2";
}
