#pragma once

#include <QColor>
#include "Util.h"

namespace MapTheme {
inline bool dark()
{
    return Util::getSetting("showDarkSkin", false).toBool();
}

// Adjust brightness without changing hue, opacity or the physical scale.
inline QRgb weather(QRgb rgb, bool night)
{
    if (!qAlpha(rgb)) return rgb;
    if (!night) {
        // Lift dim colours most, keeping the hue and avoiding channel clipping.
        const int peak = qMax(qRed(rgb), qMax(qGreen(rgb), qBlue(rgb)));
        if (!peak) return rgb;
        const int target = peak + qMin(peak / 2, ((255 - peak) * 40 + 50) / 100);
        const int base = target / 11;
        auto lift = [=](int channel) {
            const int lifted = base + ((target - base) * channel + peak / 2) / peak;
            // Mix in 45% white so saturated greens and yellows also lighten.
            return (55 * lifted + 45 * 255 + 50) / 100;
        };
        return qRgba(lift(qRed(rgb)), lift(qGreen(rgb)), lift(qBlue(rgb)), qAlpha(rgb));
    }
    auto dim = [](int channel) { return (channel * 72 + 50) / 100; };
    return qRgba(dim(qRed(rgb)), dim(qGreen(rgb)), dim(qBlue(rgb)), qAlpha(rgb));
}
}
