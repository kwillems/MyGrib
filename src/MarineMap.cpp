// SPDX-License-Identifier: GPL-3.0-or-later
#include "MarineMap.h"
#include "OfflineNL.h"
#include "MapTheme.h"
#include "MarineTile.h"
#include "Projection.h"
#include "Util.h"
#include <QApplication>
#include <QBuffer>
#include <QCache>
#include <QDateTime>
#include <QDir>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace {
constexpr int limit = 4 * 1024 * 1024;
struct Store : QObject {
    QNetworkAccessManager manager;
    QCache<QString, MarineTile> cache{96};
    QSet<QString> pending, stale;
    QHash<QString, qint64> failed;
    QTimer changed;
    QDir dir{QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/marine-v1"};
    QString planet;
    qint64 written = 0;
    bool offline = false;
    // Keep a rolling cache, not a bulk tile archive. Only trim our own files.
    void trim() {
        qint64 total = 0;
        for (auto file :
             dir.entryInfoList({"v*-*-*", "s*-*-*", "d*-*-*"}, QDir::Files | QDir::NoSymLinks, QDir::Time)) {
            total += file.size();
            if (total > 256 * 1024 * 1024)
                QFile::remove(file.filePath());
        }
        written = 0;
    }
    Store() : QObject(qApp) {
        changed.setSingleShot(true);
        if (dir.mkpath("."))
            trim();
    }
    void request(QString key, QString url) {
        if (Util::getSetting("baseMap", "classic").toString() != "marine" || offline || pending.size() >= 6 ||
            pending.contains(key) || failed.value(key) > QDateTime::currentSecsSinceEpoch())
            return;
        pending.insert(key);
        QNetworkRequest req{QUrl(url)};
        req.setRawHeader("User-Agent", "MyGrib/1.0 (https://github.com/kwillems/MyGrib)");
        req.setTransferTimeout(15000);
        auto *reply = manager.get(req);
        connect(reply, &QIODevice::readyRead, reply, [reply] {
            if (reply->bytesAvailable() > limit)
                reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [this, key, reply] {
            pending.remove(key);
            reply->deleteLater();
            bool good = false;
            if (!reply->error() && reply->bytesAvailable() <= limit) {
                auto bytes = reply->readAll();
                if (key == "planet") {
                    auto path = QJsonDocument::fromJson(bytes)["tiles"][0].toString();
                    if (path.startsWith("https://tiles.openfreemap.org/planet/") &&
                        path.endsWith("/{z}/{x}/{y}.pbf")) {
                        planet = path.left(path.indexOf("{z}"));
                        good = true;
                    }
                } else if (decode(key, bytes)) {
                    stale.remove(key);
                    good = true;
                    QSaveFile file(dir.filePath(key));
                    if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() &&
                        file.commit()) {
                        written += bytes.size();
                        if (written >= 8 * 1024 * 1024)
                            trim();
                    }
                }
            }
            if (!good) {
                failed[key] = QDateTime::currentSecsSinceEpoch() + 60;
                if (failed.size() > 512)
                    failed.erase(failed.begin());
            } else
                failed.remove(key);
            if (!changed.isActive())
                changed.start(250);
        });
    }
    bool decode(const QString &key, QByteArray bytes) {
        MarineTile t;
        if (key.startsWith('v'))
            t = MarineTile::decode(bytes);
        else {
            QBuffer buf(&bytes);
            buf.open(QIODevice::ReadOnly);
            QImageReader reader(&buf, "png");
            const int size = key.startsWith('s') ? 256 : 512;
            if (reader.size() != QSize(size, size))
                return false;
            t.raster = reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }
        if (!t.decoded && t.raster.isNull())
            return false;
        cache.insert(key, new MarineTile(std::move(t)));
        return true;
    }
    MarineTile get(char kind, int z, int x, int y) {
        const auto id = QString("%1/%2/%3").arg(z).arg(x).arg(y);
        const auto key = QChar(kind) + QString(id).replace('/', '-');
        if (auto *t = cache.object(key); t && !stale.contains(key))
            return *t;
        QFile file(dir.filePath(key));
        if (!cache.contains(key) && file.open(QIODevice::ReadOnly) && file.size() <= limit &&
            decode(key, file.readAll())) {
            if (file.fileTime(QFileDevice::FileModificationTime).daysTo(QDateTime::currentDateTime()) < 7)
                return *cache.object(key);
            stale.insert(key);
        }
        if (kind == 'v') {
            if (planet.isEmpty())
                request("planet", "https://tiles.openfreemap.org/planet");
            else
                request(key, planet + id + ".pbf");
        } else if (kind == 's')
            request(key, "https://tiles.openseamap.org/seamark/" + id + ".png");
        else {
            const auto m = [z](int v) {
                return QString::number((double(v) / (1 << z) - .5) * 40075016.68558, 'f', 3);
            };
            const auto box = m(x) + "," + m((1 << z) - y - 1) + "," + m(x + 1) + "," + m((1 << z) - y);
            request(
                key,
                "https://geo.rijkswaterstaat.nl/services/ogc/gdr/bodemhoogte_ijsselmeergebied/ows?"
                "service=WMS&version=1.1.1&request=GetMap&layers=bodemhoogte_ijg_2022&styles=&srs=EPSG:3857"
                "&width=512&height=512&format=image/png&transparent=true&bbox=" +
                    box);
        }
        if (auto *t = cache.object(key))
            return *t;
        return {};
    }
};
Store &store() {
    static auto *s = new Store;
    return *s;
}
struct Cell {
    MarineTile base;
    QImage marks, depth;
};
} // namespace
QTimer *MarineMap::updates() { return &store().changed; }

bool MarineMap::render(Projection *proj, QPainter &p, QColor land, QColor sea) {
    auto paint = prepare(proj, p.device()->devicePixelRatioF(), land, sea);
    if (!paint) return false;
    paint(p, *this);
    return active;
}

// Collect tiles and settings on the GUI thread. Painting only uses snapshots.
MarineMap::Paint MarineMap::prepare(Projection *proj, qreal ratio, QColor land, QColor sea) {
    *this = MarineMap{};
    const auto style = Util::getSetting("baseMap","classic").toString();
    if (QThread::currentThread() == qApp->thread() && (style == "offlineNL" || style == "offlineWorld")) {
        credit = "Offline · Klassiek / Classic";
        return OfflineNL::prepare(proj, ratio, land, sea);
    }
    if (Util::getSetting("baseMap", "classic").toString() != "marine")
        return {};
    if (QThread::currentThread() != qApp->thread())
        return {};
    store().offline = Util::getSetting("marineOffline", false).toBool();
    const bool nl = QLocale().language() == QLocale::Dutch;
    credit = nl ? "Klassiek · zoom verder in" : "Classic · zoom in";
    const int w = proj->getW(), h = proj->getH();
    if (w < 2 || h < 2)
        return {};
    // The supported map projections are cylindrical. Sample each axis separately,
    // preserving the exact GRIB projection instead of stretching Mercator tiles.
    QVector<double> xs(w), ys(h);
    double lon, lat;
    for (int i = 0; i < w; ++i) {
        proj->screen2map(i, h / 2, &lon, &lat);
        if (!std::isfinite(lon) || std::abs(lon) > 1080)
            return {};
        xs[i] = (lon + 180) / 360;
        if (i)
            xs[i] += std::round(xs[i - 1] - xs[i]);
    }
    for (int j = 0; j < h; ++j) {
        proj->screen2map(w / 2, j, &lon, &lat);
        if (!std::isfinite(lat) || std::abs(lat) > 85.0511)
            return {};
        ys[j] = .5 - std::asinh(std::tan(qDegreesToRadians(lat))) / (2 * M_PI);
    }
    const double span = xs.last() - xs.first();
    if (span <= 0 || span >= 1 || !std::is_sorted(xs.begin(), xs.end()) ||
        !std::is_sorted(ys.begin(), ys.end()))
        return {};
    int z = int(qBound(0., std::round(std::log2(w / span / 420)), 14.));
    while (z > 0 && (2 + span * (1 << z)) * (2 + (ys.last() - ys.first()) * (1 << z)) > 30)
        --z;
    // While zooming in, keep a complete cached overview until all finer
    // tiles are ready. Never mix different resolutions within a frame.
    const int desired = z;
    auto cached = [&](int level) -> bool {
        const int count = 1 << level;
        for (int y = int(floor(ys.first() * count)); y <= floor(ys.last() * count); ++y)
            for (int i = int(floor(xs.first() * count)); i <= floor(xs.last() * count); ++i) {
                const int x = (i % count + count) % count;
                if (!store().cache.contains(QString("v%1-%2-%3").arg(level).arg(x).arg(y)))
                    return {};
            }
        return true;
    };
    if (z > 0 && !cached(z) && cached(z - 1)) {
        const int count = 1 << z;
        bool ready = true;
        for (int y = int(floor(ys.first() * count)); y <= floor(ys.last() * count); ++y)
            for (int i = int(floor(xs.first() * count)); i <= floor(xs.last() * count); ++i)
                ready &= store().get('v', z, (i % count + count) % count, y).decoded;
        if (!ready)
            --z;
    }
    const int n = 1 << z;
    const bool marks = Util::getSetting("marineMarks", false).toBool();
    const bool depth = Util::getSetting("marineBottom", false).toBool();
    const int x0 = floor(xs.first() * n), y0 = floor(ys.first() * n);
    const int cols = int(floor(xs.last() * n)) - x0 + 1, rows = int(floor(ys.last() * n)) - y0 + 1;
    QVector<Cell> cells(rows * cols);
    // A missing nautical tile must not look like unmarked or unsurveyed water.
    bool complete = true, hasMarks = marks && z == desired && z >= 8, hasDepth = false, missingDepth = false;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < cols; ++i) {
            Cell &cell = cells[j * cols + i];
            const int x = ((x0 + i) % n + n) % n, y = y0 + j;
            cell.base = store().get('v', z, x, y);
            if (!cell.base.decoded) {
                complete = false;
                continue;
            }
            if (marks && z == desired && z >= 8) {
                cell.marks = store().get('s', z, x, y).raster;
                hasMarks &= !cell.marks.isNull();
            }
            const double west = x * 360. / n - 180;
            auto latitude = [n](int y) {
                return qRadiansToDegrees(std::atan(std::sinh(M_PI * (1 - 2. * y / n))));
            };
            if (depth && z == desired && z >= 9 && west < 6.1 && west + 360. / n > 4.75 && latitude(y) > 52.25 &&
                latitude(y + 1) < 53.12) {
                cell.depth = store().get('d', z, x, y).raster;
                hasDepth = true;
                missingDepth |= cell.depth.isNull();
            }
            for (const auto &place : std::as_const(cell.base.places)) {
                const auto u = (x0 + i + place.position.x()) / n, v = (y + place.position.y()) / n;
                if (u < xs.first() || u > xs.last() || v < ys.first() || v > ys.last())
                    continue;
                const int px = std::lower_bound(xs.cbegin(), xs.cend(), u) - xs.cbegin();
                const int py = std::lower_bound(ys.cbegin(), ys.cend(), v) - ys.cbegin();
                places[place.level].append({QPoint(px, py), place.name});
            }
            for (auto label : cell.base.names) {
                const auto u = (x0 + i + label.first.x()) / n, v = (y + label.first.y()) / n;
                if (u < xs.first() || u > xs.last() || v < ys.first() || v > ys.last())
                    continue;
                const int px = std::lower_bound(xs.begin(), xs.end(), u) - xs.begin();
                const int py = std::lower_bound(ys.begin(), ys.end(), v) - ys.begin();
                names.append({QPoint(px, py), label.second});
            }
        }
    if (!complete) {
        credit = store().pending.isEmpty()
                     ? (nl ? "Klassiek · kaart niet beschikbaar" : "Classic · map unavailable")
                     : (nl ? "Klassiek · Maritiem laden…" : "Classic · loading maritime…");
        return {};
    }
    hasDepth = hasDepth && !missingDepth;
    active = true;
    credit = "OpenFreeMap · © OpenMapTiles.org · © OpenStreetMap contributors · openstreetmap.org/copyright";
    if (z != desired)
        layerCredit += nl ? " · Overzicht" : " · Overview";
    if (hasMarks)
        layerCredit += " · OpenSeaMap";
    if (hasDepth)
        layerCredit += nl ? " · RWS 2022 bodem t.o.v. NAP" : " · RWS 2022 bed vs NAP";
    if (marks && !hasMarks)
        layerCredit += nl ? " · Geen zeetekens" : " · No seamarks";
    if (depth && !hasDepth)
        layerCredit += nl ? " · Geen bodemlaag" : " · No bed layer";
    if (marks || depth)
        layerCredit += nl ? " · Niet voor navigatie" : " · Not for navigation";
    credit += layerCredit;
    const bool dark = MapTheme::dark();
    const bool buildings = Util::getSetting("marineBuildings", true).toBool();
    return [=, cells = std::move(cells), xs = std::move(xs), ys = std::move(ys)]
           (QPainter &p, MarineMap &map) mutable {
        auto &details = map.details;
        auto &symbols = map.symbols;
        auto &bottom = map.bottom;
        details = QImage(qCeil(w * ratio), qCeil(h * ratio), QImage::Format_ARGB32_Premultiplied);
        details.setDevicePixelRatio(ratio);
        if (hasMarks)
            symbols = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
        if (hasDepth)
            bottom = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
        if (details.isNull() || (hasMarks && symbols.isNull()) ||
            (hasDepth && bottom.isNull())) {
            map = MarineMap{};
            return;
        }
        // Continuous display scale, independent of which source zoom is cached.
        const double detail = qBound(0., (std::log2(w / span / 420) - 7.) / 6., 1.);
        const QColor shore = dark ? QColor(186, 218, 228, 135) : QColor(24, 58, 64, 145);
        const QColor urban = dark ? QColor(180, 207, 220, 18 + qRound(20 * detail))
                                  : QColor(65, 73, 82, 22 + qRound(24 * detail));
        p.fillRect(QRect(0, 0, w, h), land);
        details.fill(Qt::transparent);
        for (auto &u : xs) u = u * n - x0;
        for (auto &v : ys) v = v * n - y0;
        {
            QPainter lines(&details);
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i)
                    cells[j * cols + i].base.paint(p, lines, xs, ys, i, j, sea, shore, urban, detail, buildings);
        }
        if (hasMarks || hasDepth) {
            for (int j = 0; j < h; ++j) {
                const int v = int(ys[j] * 512);
                for (int i = 0; i < w; ++i) {
                    const int u = int(xs[i] * 512);
                    const Cell &cell = cells[(v / 512) * cols + u / 512];
                    if (hasMarks)
                        symbols.setPixel(i, j, cell.marks.isNull() ? 0 : cell.marks.pixel(u % 512 / 2, v % 512 / 2));
                    if (hasDepth)
                        bottom.setPixel(i, j, cell.depth.isNull() ? 0 : cell.depth.pixel(u % 512, v % 512));
                }
            }
        }

    };
}

QRegion MarineMap::overlay(QPainter &p, QRegion avoid, bool interactive) const {
    if (credit.isEmpty())
        return avoid;
    p.save();
    p.drawImage(0, 0, details);
    p.drawImage(0, 0, symbols);
    auto font = p.font();
    font.setPixelSize(12);
    font.setBold(false);
    p.setFont(font);
    const qreal ratio = p.device()->devicePixelRatioF();
    const int w = qRound(p.device()->width()/ratio), h = qRound(p.device()->height()/ratio);
    // Exports have no interactive widget. Keep the complete attribution in the image.
    if (!interactive || !active) {
        QRect box = p.fontMetrics()
                        .boundingRect(QRect(0, 0, qMax(80, w - 36), h), Qt::TextWordWrap, credit)
                        .adjusted(-6, -3, 6, 3);
        box.moveTopLeft(QPoint(12, h - box.height() - 10));
        while (box.top() > 6 && avoid.intersects(box))
            box.translate(0, -6);
        if (box.top() < 6)
            box.moveTop(qMax(0, h - box.height() - 108));
        p.fillRect(box, QColor(11, 35, 52, 215));
        p.setPen(Qt::white);
        p.drawText(box.adjusted(6, 3, -6, -3), Qt::TextWordWrap, credit);
        avoid += box;
    }
    if (active) {
        font.setItalic(true);
        font.setWeight(QFont::DemiBold);
        font.setLetterSpacing(QFont::AbsoluteSpacing, 0.4);
        font.setPixelSize(15);
        p.setFont(font);
        QSet<QString> drawn;
        for (auto label : names) {
            QRect r = p.fontMetrics().boundingRect(label.second).adjusted(-6, -4, 6, 4);
            r.moveCenter(label.first);
            if (!QRect(0, 0, w, h).contains(r) || avoid.intersects(r) || drawn.contains(label.second))
                continue;
            p.setPen(QColor(0, 25, 48, 195));
            for (auto offset : {QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1)})
                p.drawText(r.translated(offset), Qt::AlignCenter, label.second);
            p.setPen(Qt::white);
            p.drawText(r, Qt::AlignCenter, label.second);
            avoid += r.adjusted(-12, -6, 12, 6);
            drawn.insert(label.second);
        }
    }
    p.restore();
    return avoid;
}
