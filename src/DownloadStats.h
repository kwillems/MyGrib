#pragma once
#include <QElapsedTimer>
#include <QLocale>

namespace Downloads {
// Count response bodies read by Qt, including metadata and failed attempts.
// Stop timing before the user chooses the destination file.
struct DownloadStats {
    QElapsedTimer clock;
    qint64 received = 0;
    QString summary(const QString &source,bool nl) const
    {
        const auto locale=nl ? QLocale(QLocale::Dutch) : QLocale::c();
        return source+QString(nl ? " · %1 s · %2 MB ontvangen" : " · %1 s · %2 MB received")
            .arg(locale.toString(clock.isValid() ? clock.elapsed()/1000. : 0.,'f',1),
                 locale.toString(received/1e6,'f',2));
    }
};
}
