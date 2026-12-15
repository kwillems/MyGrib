#pragma once

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include "Util.h"

inline QString windPalettePath()
{
    const QString configured = Util::pathColors() + "colors_wind_kts.txt";
#ifdef Q_OS_MACOS
    // Older installations can keep using a shared data directory. Upgrade
    // only the original palette, leaving user-edited scales untouched.
    const QString bundled = QCoreApplication::applicationDirPath()
                          + "/../Resources/data/colors/colors_wind_kts.txt";
    QFile palette(configured);
    if (QFileInfo(bundled).isReadable() && QFileInfo(configured) != QFileInfo(bundled)
        && palette.open(QIODevice::ReadOnly)) {
        const auto hash = QCryptographicHash::hash(palette.readAll(), QCryptographicHash::Sha256).toHex();
        if (hash == "7f6da8c33a152bd74256679ca505980e606c79f8654b61b97662163e414dda48"
            || hash == "f72573f5e5998263874d56e22e3639cb90d5366b2975c706240e232e77d33e57")
            return bundled;
    }
#endif
    return configured;
}
