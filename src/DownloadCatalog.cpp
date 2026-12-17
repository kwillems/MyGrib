#include "DownloadCatalog.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QtEndian>
#include <QTimeZone>

namespace Downloads {
bool valid(const QRectF &r)
{
    return r.isValid() && r.left() >= -180 && r.right() <= 180 &&
           r.top() >= -90 && r.bottom() <= 90;
}

Coverage coverage(const QRectF &area, const QRectF &file)
{
    if (!valid(area) || !area.intersects(file)) return Coverage::None;
    return file.contains(area) ? Coverage::Full : Coverage::Partial;
}

const QList<Region> &eurosRegions()
{
    // Outer grid points in the Euros Zeilen GRIB1 headers, in degrees.
    static const QList<Region> regions = {
        {"IJsselmeer","IJsselmeer","_ijmg",bounds(4.118,52.078,6.003,53.410)},
        {"Waddenzee","Wadden Sea","_wad",bounds(4.205,52.798,7.540,53.878)},
        {"Zeeland","Zeeland","_zld",bounds(2.900,51.052,4.785,52.204)},
        {"Nederland","Netherlands","_nl",bounds(2.900,50.728,7.337,53.878)},
        {"Noordzee","North Sea","_nz",bounds(.377,50.728,4.814,53.878)},
        {"Duitse Bocht","German Bight","_db",bounds(4.292,52.978,9.657,55.606)},
        {"Dover","Dover","_dov",bounds(0,49.324,3.335,51.394)},
        {"Hele modelgebied","Entire model domain","",bounds(0,49,11.281,56.002)}
    };
    return regions;
}

int bestRegion(const QRectF &area)
{
    int best = -1;
    double smallest = 1e9;
    for (int i = 0; i < eurosRegions().size(); ++i) {
        const auto &r = eurosRegions()[i].box;
        const double size = r.width()*r.height();
        if (coverage(area,r) == Coverage::Full && size < smallest) {
            smallest = size;
            best = i;
        }
    }
    return best;
}

QUrl eurosUrl(int index, bool wind)
{
    if (index < 0 || index >= eurosRegions().size()) return {};
    return QUrl("https://www.euroszeilen.utwente.nl/weer/grib/download/harmonie_xy"
                + eurosRegions()[index].suffix + (wind ? "_wind.grb" : ".grb"));
}

// Accept only the fixed Netherlands product. Neither source can redirect
// the download to a different host, directory or model.
static QUrl iconRun(const QString &name, const QDateTime &now, bool &stale)
{
    static const QRegularExpression allowed(
        R"(^Netherlands_ICON-D2_EWAM_([0-9]{8}-[0-9]{2})[.]grb2\z)");
    const auto match = allowed.match(name);
    if (!match.hasMatch()) return {};
    const auto stamp = match.captured(1);
    const QDateTime run(QDate::fromString(stamp.left(8),"yyyyMMdd"),
                        QTime(stamp.right(2).toInt(),0), QTimeZone::utc());
    if (!run.isValid()) return {};
    const auto age = run.secsTo(now);
    if (age > 36*3600 || age < -3600) {
        stale = true;
        return {};
    }
    return iconDirectory.resolved(QUrl(name));
}

QUrl iconUrl(const QByteArray &json, const QDateTime &now, bool &stale)
{
    stale = false;
    const auto value = QJsonDocument::fromJson(json).object().value("url").toString();
    const auto prefix = iconDirectory.toString();
    if (!value.startsWith(prefix)) return {};
    return iconRun(value.mid(prefix.size()),now,stale);
}

QUrl iconFromDirectory(const QByteArray &listing, const QDateTime &now, bool &stale)
{
    static const QRegularExpression link(
        R"re(href\s*=\s*["'](Netherlands_ICON-D2_EWAM_[0-9]{8}-[0-9]{2}[.]grb2)["'])re");
    const auto html = QString::fromUtf8(listing);
    auto matches = link.globalMatch(html);
    QUrl newest;
    stale = false;
    while (matches.hasNext()) {
        const auto candidate = iconRun(matches.next().captured(1),now,stale);
        if (candidate.fileName() > newest.fileName()) newest = candidate;
    }
    if (newest.isValid()) stale = false;
    return newest;
}

bool supportedGrib2(QByteArrayView data)
{
    // Bound every read by the declared message/section length before auto-opening.
    if (data.isEmpty()) return false;
    while (!data.isEmpty()) {
        if (data.size() < 20 || !data.startsWith("GRIB") || data[7] != 2) return false;
        const quint64 length = qFromBigEndian<quint64>(data.data()+8);
        if (length < 20 || length > quint64(data.size()) ||
            !data.first(length).endsWith("7777")) return false;
        auto sections = data.sliced(16, length-20);
        int prev = 0;
        bool grid = false;
        while (!sections.isEmpty()) {
            if (sections.size() < 5) return false;
            const auto n = qFromBigEndian<quint32>(sections.data());
            const int type = sections[4];
            if (n < 5 || n > sections.size() || type < 1 || type > 7) return false;
            if (prev == 7) prev = 1; // repeated fields can reuse the grid
            if (type != prev+1 && !(prev == 1 && type == 3) &&
                !(grid && prev <= 2 && type == 4)) return false;
            if (type == 3) {
                if (n < 14) return false;
                const auto code = qFromBigEndian<quint16>(sections.data()+12);
                if (code != 0 && code != 10 && code != 20 && code != 30) return false;
                grid = true;
            }
            prev = type;
            sections = sections.sliced(n);
        }
        if (!grid || prev != 7) return false;
        data = data.sliced(length);
    }
    return true;
}
}
