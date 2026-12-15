#pragma once

#include <QColor>
#include "Util.h"

namespace MapTheme {
inline bool dark()
{
    const auto mode = Util::getSetting("mapAppearance","auto").toString();
    if (mode == "dark" || mode == "light") return mode == "dark";
    return Util::getSetting("showDarkSkin", false).toBool();
}

// Reduce brightness without changing hue, opacity or the physical scale.
inline QRgb weather(QRgb rgb, bool night)
{
    if (!night) return rgb;
    auto dim = [](int channel) { return (channel * 72 + 50) / 100; };
    return qRgba(dim(qRed(rgb)), dim(qGreen(rgb)), dim(qBlue(rgb)), qAlpha(rgb));
}
}
