// SPDX-License-Identifier: GPL-3.0-or-later
#include "OfflineNL.h"
#include "MapTheme.h"
#include "NetherlandsCoverage.h"
#include "Projection.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QMutex>
#include <QPainter>
#include <QPainterPath>
#include <QThread>
#include <QThreadPool>
#include <QtMath>
#include <algorithm>
#include <array>
#include <atomic>
#include <map>
#include <vector>

namespace OfflineNL {
namespace {
// NLM1 is a fixed, little-endian snapshot. Only decode this exact dataset.
struct Block {
    double left, bottom, right, top;
    qint64 pos;
    int size, level;
};
static_assert(sizeof(Block) == 48);
struct Feature {
    int type, id;
    QString name;
    QVector<QPolygonF> rings;
};
double north(double lat) { return qRadiansToDegrees(std::asinh(std::tan(qDegreesToRadians(lat)))); }
// Keep the trusted index and its footprint together. The world overview
// has different geometry conventions from the regional OSM packages.
struct Package {
    const char *file;
    int count;
    qint64 end;
    const char *digest;
    const char *label;
};
constexpr Package overview{"World.idx", 1387, 10991724,
                           "f35bf4e9a36ea5282b7412c906a8b990c5dd6283b2659bc53f213a4be88fe513", "World"};
constexpr Package nederland{"Nederland.idx", 8309, 87160912,
                            "6bd6b0e69049b09644691a7d81e261bb6c9afdfb6d17455b8926a0113887d4b0",
                            "NL · 2026-12-18"};
QString path(const Package &package) {
    const QString suffix = QStringLiteral("data/maps/") + package.file;
    for (const auto &file :
         QStringList{QCoreApplication::applicationDirPath() + "/../Resources/" + suffix,
                     Util::pathData() + suffix, suffix})
        if (QFile::exists(file))
            return file;
    return {};
}
QVector<Feature> decode(const QByteArray &bytes) {
    QVector<Feature> result;
    const auto *p = reinterpret_cast<const uchar *>(bytes.constData());
    const auto *end = p + bytes.size();
    auto read = [&]() {
        unsigned u = 0, s = 0, c;
        do {
            c = *p++;
            u |= (c & 127) << s;
            s += 7;
        } while (c & 128);
        return int(u >> 1) ^ -int(u & 1);
    };
    while (p < end) {
        Feature a;
        a.type = read();
        a.id = read();
        int sz = read();
        a.name = QString::fromUtf8(reinterpret_cast<const char *>(p), sz);
        p += sz + 4 * sizeof(double);
        int k = read();
        while (k--) {
            int x = 0, y = 0, m = read();
            QPolygonF r;
            r.reserve(m);
            while (m--) {
                x += read();
                y += read();
                r << QPointF(x * 1e-7, north(y * 1e-7));
            }
            a.rings << r;
        }
        result.push_back(std::move(a));
    }
    return result;
}
// Sample the application's cylindrical projection on the GUI thread.
// Both axes are increasing. Y uses negative Mercator northing.
struct Axis {
    QVector<double> values;
    double scale = 0;
    double pixel(double v) const {
        if (scale)
            return (v - values.first()) * scale;
        auto it = std::lower_bound(values.begin(), values.end(), v);
        int i = std::clamp(int(it - values.begin()), 1, int(values.size() - 1));
        return i - 1 + (v - values[i - 1]) / (values[i] - values[i - 1]);
    }
    bool valid() {
        for (int i = 0; i < values.size(); ++i)
            if (!std::isfinite(values[i]) || (i && values[i] <= values[i - 1]))
                return false;
        scale = (values.size() - 1) / (values.last() - values.first());
        for (int i = 1; i < values.size(); ++i)
            if (std::abs((values[i] - values.first()) * scale - i) > .001) {
                scale = 0;
                break;
            }
        return true;
    }
};
struct View {
    Axis x, y;
    int pad = 0;
    qreal ratio = 1;
    QColor land, sea, urban, edge;
    bool buildings = false;
    bool world = false;
    bool simplify = false;
    int width() const { return x.values.size() - 2 * pad; }
    int height() const { return y.values.size() - 2 * pad; }
    int level() const {
        double span = (x.values[pad + width() - 1] - x.values[pad]) * 4312 / (width() * ratio);
        if (world)
            return span > 100 ? 0 : span > 18 ? 1 : 2;
        return span > 9 ? 0 : span > 2.5 ? 1 : 2;
    }
    QPointF project(QPointF p) const { return {x.pixel(p.x()), y.pixel(-p.y())}; }
};
// Block timings overlap across threads. Only the enclosing load interval
// belongs in the elapsed-time breakdown.
struct BlockTime {
    qint64 read = 0, verify = 0, unpack = 0, decode = 0;
};
struct ZoomTime {
    BlockTime workers;
    qint64 select = 0, load = 0, prepare = 0, project = 0, draw = 0, copy = 0;
    size_t blocks = 0, points = 0, original = 0;
    void report(double total) const {
        auto ms = [](qint64 ns) { return QString::number(ns / 1e6, 'f', 2); };
        auto rest = total - (select + load + prepare + project + draw + copy) / 1e6;
        qInfo().noquote() << "  ms | selectie" << ms(select) << "| laden parallel" << ms(load)
                          << "| opbouw en filteren" << ms(prepare) << "| projectie" << ms(project)
                          << "| tekenen" << ms(draw) << "| kopie" << ms(copy) << "| overige"
                          << QString::number(rest, 'f', 2);
        if (blocks)
            qInfo().noquote() << "  Nieuwe blokken" << blocks
                              << "| werktijd opgeteld over threads (ms) | lezen" << ms(workers.read)
                              << "| controle" << ms(workers.verify) << "| uitpakken" << ms(workers.unpack)
                              << "| decoderen incl. Mercator" << ms(workers.decode);
        qInfo() << "  Contourpunten voor/na" << original << "/" << points;
    }
};
// Reduce only subpixel detail. The source rings and the closing point stay intact.
// Radial thinning followed by disjoint short chord tests bounds accumulated error.
void thin(QPolygonF &r, double tolerance) {
    if (r.size() < 6 || tolerance <= 0)
        return;
    const auto n = r.size();
    auto *pts = r.data();
    const double limit = tolerance * tolerance;
    int kept = 1;
    for (int i = 1; i < n - 1; ++i) {
        auto delta = pts[i] - pts[kept - 1];
        if (QPointF::dotProduct(delta, delta) >= limit || kept < 3)
            pts[kept++] = pts[i];
    }
    pts[kept++] = pts[n - 1];
    int out = 1;
    for (int i = 1; i < kept - 1; ++i) {
        if (i + 1 < kept - 1 && out >= 3) {
            auto a = pts[i] - pts[out - 1], b = pts[i + 1] - pts[out - 1];
            double d = QPointF::dotProduct(a, b), len = QPointF::dotProduct(b, b);
            double cross = a.x() * b.y() - a.y() * b.x();
            if (d > 0 && d < len && cross * cross <= limit * len)
                ++i;
        }
        pts[out++] = pts[i];
    }
    pts[out++] = pts[kept - 1];
    r.resize(out);
}
struct Frame {
    View old;
    QImage image;
    QMap<int, QList<QPair<QPoint, QString>>> labels;
};
struct Cache : Frame {
    QMutex lock;
    QString filename;
    QByteArray checksums;
    QVector<Block> index;
    std::map<int, QVector<Feature>> loaded;
    std::array<Frame, 2> history;
    QThreadPool pool;
    Cache() { pool.setMaxThreadCount(qBound(1, QThread::idealThreadCount() - 1, 5)); }
    bool open(const QString &name, const Package &package) {
        if (!index.isEmpty() && filename == name)
            return true;
        index.clear();
        loaded.clear();
        static_cast<Frame &>(*this) = {};
        history = {};
        QFile f(name);
        const int count = package.count, header = 8 + count * sizeof(Block);
        const qint64 end = package.end;
        if (!f.open(QIODevice::ReadOnly) || f.size() != end + count * 32)
            return false;
        const auto data = f.read(header);
        if (!f.seek(end))
            return false;
        checksums = f.read(count * 32);
        if (QCryptographicHash::hash(data + checksums, QCryptographicHash::Sha256).toHex() !=
            package.digest)
            return false;
        filename = name;
        index.resize(count);
        memcpy(index.data(), data.constData() + 8, count * sizeof(Block));
        return true;
    }
    bool reuse(const View &v, QPoint &offset) const {
        if (image.isNull() || old.ratio != v.ratio || old.land != v.land || old.sea != v.sea ||
            old.simplify != v.simplify || old.urban != v.urban || old.buildings != v.buildings ||
            old.level() != v.level())
            return false;
        // Accept translations only. Check both axes to prevent drift on projection changes.
        auto match = [&](const Axis &a, const Axis &b, int length, int &shift) {
            double delta = a.pixel(b.values[v.pad]);
            if (delta < 0 || delta + length > a.values.size())
                return false;
            shift = qRound(delta);
            for (int i = 0; i < length; ++i)
                if (std::abs(a.pixel(b.values[v.pad + i]) - shift - i) * v.ratio > .51)
                    return false;
            return true;
        };
        return match(old.x, v.x, v.width(), offset.rx()) && match(old.y, v.y, v.height(), offset.ry());
    }
    bool build(const View &v, ZoomTime *stats) {
        QElapsedTimer clock;
        if (stats)
            clock.start();
        // Workers only write their own slots. Merge on this thread in dataset order.
        std::vector<int> missing;
        const int level = v.level();
        for (int i = 0; i < index.size(); ++i) {
            const auto &b = index.at(i);
            auto visible = [&](int shift) {
                return b.right + shift >= v.x.values.first() && b.left + shift <= v.x.values.last();
            };
            if (b.level != level || !(visible(0) || (v.world && (visible(-360) || visible(360)))) ||
                -b.bottom < v.y.values.first() || -b.top > v.y.values.last()) {
                loaded.erase(i);
            } else if (!loaded.count(i))
                missing.push_back(i);
        }
        if (stats) {
            stats->select = clock.nsecsElapsed();
            stats->blocks = missing.size();
        }
        if (!missing.empty()) {
            std::vector<BlockTime> times(stats ? missing.size() : 0);
            std::vector<QVector<Feature>> decoded(missing.size());
            std::atomic_size_t cursor{0};
            std::atomic_bool failed{false};
            auto readBlocks = [&] {
                QElapsedTimer timer;
                QFile file(filename);
                if (!file.open(QIODevice::ReadOnly)) {
                    failed = true;
                    return;
                }
                while (!failed) {
                    const size_t slot = cursor++;
                    if (slot >= missing.size())
                        break;
                    const int i = missing[slot];
                    const auto &b = index.at(i);
                    if (stats)
                        timer.start();
                    if (!file.seek(b.pos)) {
                        failed = true;
                        break;
                    }
                    const auto compressed = file.read(b.size);
                    if (stats)
                        times[slot].read = timer.nsecsElapsed();
                    if (QCryptographicHash::hash(compressed, QCryptographicHash::Sha256) !=
                        checksums.mid(i * 32, 32)) {
                        failed = true;
                        break;
                    }
                    if (stats)
                        times[slot].verify = timer.nsecsElapsed() - times[slot].read;
                    const auto bytes = qUncompress(compressed);
                    if (stats)
                        times[slot].unpack = timer.nsecsElapsed() - times[slot].read - times[slot].verify;
                    if (bytes.isEmpty()) {
                        failed = true;
                        break;
                    }
                    decoded[slot] = decode(bytes);
                    if (stats) {
                        auto &t = times[slot];
                        t.decode = timer.nsecsElapsed() - t.read - t.verify - t.unpack;
                    }
                }
            };
            if (missing.size() >= 16)
                for (int i = 0; i < pool.maxThreadCount(); ++i)
                    pool.start(readBlocks);
            readBlocks();
            pool.waitForDone();
            if (stats) {
                stats->load = clock.nsecsElapsed() - stats->select;
                for (const auto &t : times) {
                    stats->workers.read += t.read;
                    stats->workers.verify += t.verify;
                    stats->workers.unpack += t.unpack;
                    stats->workers.decode += t.decode;
                }
            }
            if (failed)
                return false;
            for (size_t i = 0; i < missing.size(); ++i)
                loaded.emplace(missing[i], std::move(decoded[i]));
        }
        QVector<const Feature *> layers[24];
        for (const auto &entry : loaded)
            for (const auto &a : entry.second)
                layers[a.type].append(&a);
        for (auto &l : layers)
            std::sort(l.begin(), l.end(), [](auto a, auto b) { return a->id < b->id; });
        QImage next(qCeil(v.x.values.size() * v.ratio), qCeil(v.y.values.size() * v.ratio),
                    QImage::Format_RGB32);
        if (next.isNull())
            return false;
        next.setDevicePixelRatio(v.ratio);
        next.fill(v.world ? v.sea : v.land);
        QPainter p(&next);
        labels.clear();
        const int west = v.world ? int(std::floor((v.x.values.first() + 180) / 360)) : 0;
        const int east = v.world ? int(std::floor((v.x.values.last() + 180) / 360)) : 0;
        for (int copy = west; copy <= east; ++copy) {
            const double shift = 360. * copy;
            auto project = [&](QPointF pt) {
                pt.rx() += shift;
                return v.project(pt);
            };
            for (int t = 20; t <= 23; t++)
                for (auto a : layers[t]) {
                    auto pt = project(a->rings.first().first());
                    if (p.viewport().contains(pt.toPoint()))
                        labels[t - 18].append({pt.toPoint(), a->name});
                }
            const double degrees =
                (v.x.values.last() - v.x.values.first()) * 4312 / (v.x.values.size() * v.ratio);
            const double tolerance = std::clamp((degrees - .4) * .24, 0., .24) / v.ratio;
            for (int t : {1, 2, 3, 4, 5, 0, 6, 7, 8, 10}) {
                if (t >= 2 && t <= 5 && !v.buildings)
                    continue;
                if (v.world && t >= 7)
                    continue;
                bool water = (!v.world && t == 1) || t == 0 || t == 6;
                p.setBrush(water ? v.sea : t == 1 ? v.land : v.urban);
                p.setPen(Qt::NoPen);
                if (t >= 7 || (!v.world && water && v.level() == 2)) {
                    QPen pen(v.edge, t == 10 ? 2 : 1);
                    pen.setCosmetic(true);
                    p.setPen(pen);
                }
                if (t == 10)
                    p.setBrush(Qt::NoBrush);
                for (auto a : layers[t]) {
                    const auto box = a->rings.first().boundingRect();
                    if (box.right() + shift < v.x.values.first() ||
                        box.left() + shift > v.x.values.last() || -box.top() < v.y.values.first() ||
                        -box.bottom() > v.y.values.last())
                        continue;
                    auto extent = project(box.bottomRight()) - project(box.topLeft());
                    if (std::max(std::abs(extent.x()), std::abs(extent.y())) * v.ratio <
                        (v.level() == 2 ? 1.5 : 6))
                        continue;
                    auto beginShape = stats ? clock.nsecsElapsed() - stats->project : 0;
                    QPainterPath shape;
                    for (const auto &ring : a->rings) {
                        const auto start = stats ? clock.nsecsElapsed() : 0;
                        QPolygonF r;
                        r.reserve(ring.size());
                        for (auto pt : ring)
                            r << project(pt);
                        if (v.simplify && t < 7)
                            thin(r, tolerance);
                        if (stats) {
                            stats->original += ring.size();
                            stats->points += r.size();
                            stats->project += clock.nsecsElapsed() - start;
                        }
                        if (t == 10)
                            p.drawPolyline(r);
                        else if (a->rings.size() == 1)
                            p.drawPolygon(r);
                        else
                            shape.addPolygon(r);
                    }
                    if (!shape.isEmpty())
                        p.drawPath(shape);
                    if (stats)
                        stats->draw += clock.nsecsElapsed() - stats->project - beginShape;
                }
            }
        }
        p.end();
        image = std::move(next);
        old = v;
        if (stats)
            stats->prepare =
                clock.nsecsElapsed() - stats->select - stats->load - stats->project - stats->draw;
        return true;
    }
    bool paint(const View &v, const Package &package, const QString &name, QPainter &p, MarineMap &m,
               bool &hit, ZoomTime *stats = nullptr) {
        QMutexLocker guard(&lock);
        if (!open(name, package))
            return false;
        QPoint offset;
        auto &current = static_cast<Frame &>(*this);
        hit = reuse(v, offset);
        for (auto &previous : history) {
            if (hit)
                break;
            if (previous.image.isNull())
                continue;
            std::swap(current, previous);
            hit = reuse(v, offset);
            if (!hit)
                std::swap(current, previous);
        }
        if (!hit) {
            // Keep the last two scales within a bounded background-image budget.
            if (image.sizeInBytes() <= 64 * 1024 * 1024) {
                history[1] = std::move(history[0]);
                history[0] = std::move(current);
                current = {};
            }
            if (!build(v, stats))
                return false;
            offset = {v.pad, v.pad};
        }
        QElapsedTimer copy;
        if (stats)
            copy.start();
        p.drawImage(-offset, image);
        if (stats)
            stats->copy = copy.nsecsElapsed();
        for (auto it = labels.cbegin(); it != labels.cend(); ++it)
            for (const auto &label : it.value()) {
                auto pt = label.first - offset;
                if (QRect(0, 0, v.width(), v.height()).contains(pt))
                    m.places[it.key()].append({pt, label.second});
            }
        m.active = true;
        m.layerCredit = QStringLiteral(" · Offline ") + package.label;
        m.credit =
            (v.world ? "Natural Earth" : "© OpenStreetMap contributors · openstreetmap.org/copyright") +
            m.layerCredit;
        return true;
    }
};
struct Region {
    const Package *package;
    double maxWidth, maxHeight;
    QPolygonF boundary; // Longitude, latitude. Excludes artificial sea closures.
};
struct Detail {
    const Package *package;
    QString filename;
    QPainterPath clip;
    bool full;
};
QList<Detail> detailsFor(const View &v) {
    static const Region regions[] = {{&nederland, 6., 5., netherlandsCoverage()}};
    // Use the visible geographic extent only, independent of pixel density
    // and the spare margin rendered for panning.
    const auto latitude = [](double y) {
        return qRadiansToDegrees(std::atan(std::sinh(qDegreesToRadians(-y))));
    };
    // Include the far edges of the last pixel, also on very small canvases without a margin.
    const auto farEdge = [&](const Axis &a) {
        return v.pad ? a.values[a.values.size() - v.pad]
                     : 2 * a.values.last() - a.values[a.values.size() - 2];
    };
    const QRectF extent(QPointF(v.x.values[v.pad], latitude(farEdge(v.y))),
                        QPointF(farEdge(v.x), latitude(v.y.values[v.pad])));
    QList<Detail> details;
    for (const auto &region : regions) {
        if (extent.width() > region.maxWidth || extent.height() > region.maxHeight ||
            !region.boundary.boundingRect().intersects(extent))
            continue;
        QPainterPath coverage;
        coverage.addPolygon(region.boundary);
        if (!coverage.intersects(extent))
            continue;
        const auto name = path(*region.package);
        if (name.isEmpty())
            continue;
        Detail d{region.package, name, {}, coverage.contains(extent)};
        if (!d.full) {
            // Clip in geographic space first. At harbour zoom the full
            // footprint can exceed Qt's raster coordinate range.
            QPainterPath window;
            window.addRect(extent);
            for (auto ring : coverage.intersected(window).toSubpathPolygons()) {
                for (auto &point : ring)
                    point = v.project({point.x(), north(point.y())}) - QPointF(v.pad, v.pad);
                d.clip.addPolygon(ring);
            }
            if (d.clip.isEmpty())
                continue;
        }
        details.append(d);
    }
    return details;
}

struct Atlas {
    Cache world, regional;
    bool paint(const View &v, const QString &name, const QList<Detail> &details, bool simplify,
               QPainter &p, MarineMap &m) {
        bool hit = false;
        if (!v.world)
            return regional.paint(v, nederland, name, p, m, hit);
        const auto drawWorld = [&] { return world.paint(v, overview, name, p, m, hit); };
        // Most views need just one image. If a detail block fails verification
        // the overview remains available, including for a fully covered view.
        if (details.isEmpty())
            return drawWorld();
        const bool full = details.size() == 1 && details.first().full;
        if (!full && !drawWorld())
            return false;
        View local = v;
        local.world = false;
        local.simplify = simplify;
        QStringList labels;
        for (const auto &detail : details) {
            MarineMap layer;
            p.save();
            if (!detail.full)
                p.setClipPath(detail.clip, Qt::IntersectClip);
            const bool drawn = regional.paint(local, *detail.package, detail.filename, p, layer, hit);
            p.restore();
            if (!drawn)
                continue;
            // Keep each place name from the same source as its anchor pixel.
            for (auto &group : m.places)
                group.removeIf(
                    [&](const auto &entry) { return detail.full || detail.clip.contains(entry.first); });
            for (auto it = layer.places.cbegin(); it != layer.places.cend(); ++it)
                for (const auto &entry : it.value())
                    if (detail.full || detail.clip.contains(entry.first))
                        m.places[it.key()].append(entry);
            labels.append(detail.package->label);
        }
        if (labels.isEmpty())
            return m.active || drawWorld();
        m.active = true;
        m.layerCredit = " · Offline " + labels.join(" · ") + " · Auto";
        if (!full)
            m.layerCredit += " · Natural Earth";
        m.credit = "© OpenStreetMap contributors · openstreetmap.org/copyright" + m.layerCredit;
        return true;
    }
};
} // namespace
MarineMap::Paint prepare(Projection *proj, qreal ratio, QColor land, QColor sea) {
    const int w = proj->getW(), h = proj->getH();
    if (w < 2 || h < 2 || ratio <= 0)
        return {};
    View v;
    v.world = Util::getSetting("baseMap", "classic").toString() == "offlineWorld";
    const bool simplify = Util::getSetting("offlineSimplify", true).toBool();
    v.simplify = !v.world && simplify;
    v.pad = std::min(w, h) / 8;
    v.ratio = ratio;
    v.land = land;
    v.sea = sea;
    v.urban = MapTheme::dark() ? QColor("#48525d") : QColor("#d5d2c1");
    v.edge = MapTheme::dark() ? QColor("#94afb8") : QColor(24, 58, 64, 145);
    v.buildings = Util::getSetting("marineBuildings", true).toBool();
    double x, y;
    proj->screen2map(w / 2, h / 2, &x, &y);
    if (!v.world && (x < 3 || x > 7.25 || y < 50.7 || y > 53.65))
        return {};
    for (int i = -v.pad; i < w + v.pad; i++) {
        proj->screen2map(i, h / 2, &x, &y);
        if (v.world && !v.x.values.isEmpty())
            x += 360 * std::round((v.x.values.last() - x) / 360);
        v.x.values << x;
    }
    for (int j = -v.pad; j < h + v.pad; j++) {
        proj->screen2map(w / 2, j, &x, &y);
        v.y.values << -north(y);
    }
    // Anchor the unwrapped longitude interval near the prime meridian so
    // adjacent world copies also cover views centred on the date line.
    if (v.world) {
        const auto turn = 360 * std::round(v.x.values[v.pad + w / 2] / 360);
        for (auto &value : v.x.values)
            value -= turn;
    }
    if (!v.x.valid() || !v.y.valid() || v.x.values.last() - v.x.values.first() > (v.world ? 540 : 16))
        return {};
    const auto name = path(v.world ? overview : nederland);
    const auto details = v.world ? detailsFor(v) : QList<Detail>{};
    if (name.isEmpty() && !(details.size() == 1 && details.first().full))
        return {};
    // Terrain schedules this closure in its background pool after a pan or zoom.
    return [v, name, details, simplify](QPainter &p, MarineMap &m) {
        static Atlas atlas;
        if (!atlas.paint(v, name, details, simplify, p, m))
            m.credit = "Offline · Klassiek / Classic";
    };
}

// Exercise the real composer with both pixel densities, including a return
// to the same location after changing scale and leaving the covered area.
bool checkTransitions() {
    Atlas atlas;
    const auto worldFile = path(overview);
    enum Source { World, Mixed, Local };
    const auto check = [&](double lon, double lat, double span, int density, Source expected) {
        const int w = 960, h = 480;
        View v;
        v.pad = h / 8;
        v.world = true;
        v.ratio = density;
        v.land = QColor("#efead5");
        v.sea = QColor("#9dcde1");
        v.urban = QColor("#d5d2c1");
        v.edge = QColor(24, 58, 64, 145);
        v.buildings = true;
        for (int j = -v.pad; j < w + v.pad; ++j)
            v.x.values << lon + (j - w / 2) * span / w;
        for (int j = -v.pad; j < h + v.pad; ++j)
            v.y.values << -north(lat) + (j - h / 2) * span / w;
        if (!v.x.valid() || !v.y.valid())
            return false;
        auto layers = detailsFor(v);
        QImage image(w * density, h * density, QImage::Format_RGB32);
        image.setDevicePixelRatio(density);
        auto draw = [&](const QList<Detail> &sources, MarineMap &map) {
            QPainter p(&image);
            return atlas.paint(v, worldFile, sources, true, p, map) && map.active;
        };
        MarineMap map;
        if (!draw(layers, map))
            return false;
        qInfo() << "Offline auto" << lon << lat << span << density << map.credit;
        if (map.credit.contains("Natural Earth") != (expected != Local) ||
            map.credit.contains("OpenStreetMap") != (expected != World) ||
            map.layerCredit.contains(" · Auto") != (expected != World))
            return false;
        if (expected == World)
            return layers.isEmpty();
        if (layers.size() != 1 || layers.first().full != (expected == Local))
            return false;
        // Compare both sides with the independently rendered source images.
        const QImage combined = image;
        MarineMap base;
        if (!draw({}, base) || !base.credit.contains("Natural Earth") ||
            base.credit.contains("OpenStreetMap"))
            return false;
        const QImage background = image;
        layers.first().filename = worldFile; // A mismatched index must be rejected.
        MarineMap fallback;
        if (!draw(layers, fallback) || image != background || fallback.credit != base.credit ||
            fallback.places != base.places)
            return false;
        View local = v;
        local.world = false;
        local.simplify = true;
        MarineMap detail;
        QPainter p(&image);
        bool hit = false;
        if (!atlas.regional.paint(local, nederland, path(nederland), p, detail, hit))
            return false;
        p.end();
        if (expected == Local)
            return combined == image && combined != background && map.places == detail.places;
        // Mixed case centred on the Dutch–German border. Check samples
        // well away from the seam, including the last row and column.
        const int width = image.width();
        const QRect west(0, 0, width / 4, image.height());
        const QRect east(width * 3 / 4, 0, width / 4, image.height());
        return combined.copy(west) == image.copy(west) && combined.copy(west) != background.copy(west) &&
               combined.copy(east) == background.copy(east) && combined.copy(east) != image.copy(east);
    };
    for (int density : {1, 2}) {
        if (!check(5.4, 52.75, 6.1, density, World) || !check(5.4, 52.75, .8, density, Local) ||
            !check(7.12, 52.96, .83, density, Mixed) || !check(4.4, 51.21, .2, density, World) ||
            !check(-74, 40.7, .8, density, World) || !check(5.4, 52.75, 6.1, density, World))
            return false;
    }
    return true;
}

int benchmark(bool world) {
    Cache cache;
    const Package &package = world ? overview : nederland;
    const auto name = path(package);
    QElapsedTimer clock;
    clock.start();
    if (!cache.open(name, package)) {
        qWarning() << "Offline map missing or invalid" << name;
        return 1;
    }
    if (!world)
        qInfo() << "Vereenvoudiging" << !QCoreApplication::arguments().contains("--original-contours");
    qInfo() << "Offline 4312 x 2140 | verify + index (ms)" << clock.nsecsElapsed() / 1e6;
    const int w = 4312, h = 2140;
    QImage image(w, h, QImage::Format_RGB32);
    auto run = [&](QString area, double lon, double lat, double span, bool zoom = false) {
        if (zoom) {
            // Start the zoom sequence without any rendered frames from the pan tests.
            static_cast<Frame &>(cache) = {};
            cache.history = {};
            cache.loaded.clear();
        }
        double sum = 0, first = 0;
        int hits = 0;
        for (int i = -1; i < (zoom ? 4 : 5); ++i) {
            const int steps[] = {0, 1, 2, 1, 0};
            const double degrees = zoom ? span / std::pow(1.24, steps[i + 1]) : span;
            View v;
            v.world = world;
            v.simplify = !world && !QCoreApplication::arguments().contains("--original-contours");
            v.pad = h / 8;
            v.ratio = 1;
            v.land = QColor("#efead5");
            v.sea = QColor("#9dcde1");
            v.urban = QColor("#d5d2c1");
            v.edge = QColor(24, 58, 64, 145);
            v.buildings = true;
            for (int j = -v.pad; j < w + v.pad; j++)
                v.x.values << lon + (j - w / 2 + (zoom ? 0 : 4 * i)) * degrees / w;
            for (int j = -v.pad; j < h + v.pad; j++)
                v.y.values << -north(lat) + (j - h / 2) * degrees / w;
            if (!v.x.valid() || !v.y.valid())
                return false;
            MarineMap map;
            bool hit = false;
            ZoomTime stats;
            clock.restart();
            QPainter painter(&image);
            if (!cache.paint(v, package, name, painter, map, hit, zoom ? &stats : nullptr))
                return false;
            painter.end();
            double ms = clock.nsecsElapsed() / 1e6;
            if ((zoom || i == 4) && QCoreApplication::arguments().contains("--save-map-samples")) {
                QImage sample = image;
                QPainter footer(&sample);
                QFont font = footer.font();
                font.setPixelSize(28);
                footer.setFont(font);
                const auto caption = area + " · " + map.credit;
                footer.fillRect(0, h - 50, footer.fontMetrics().horizontalAdvance(caption) + 40, 50,
                                Qt::white);
                footer.setPen(Qt::black);
                footer.drawText(16, h - 15, caption);
                footer.end();
                const QString prefix = world ? "world" : v.simplify ? "simplified" : "original";
                QString target = QString("%1-%2-%3.png").arg(prefix, area).arg(i);
                if (QFile::exists(target) || !sample.save(target)) {
                    qWarning() << "Cannot create sample" << target;
                    return false;
                }
            }
            if (zoom) {
                qInfo() << "IJsselmeer zoom" << steps[i + 1] << "ms" << ms << "reuse" << hit
                        << "decoded blocks in memory" << cache.loaded.size();
                stats.report(ms);
                if (stats.points > stats.original ||
                    (i == 0 && v.simplify && stats.points >= stats.original) || hit != (i >= 2) ||
                    (hit && (stats.blocks || stats.points)) || (!hit && !stats.points))
                    return false;
            }
            if (i < 0)
                first = ms;
            else {
                sum += ms;
                hits += hit;
            }
            if (!map.active || map.places.isEmpty())
                return false;
        }
        if (world) {
            // The final pan moves the centre 16 pixels east. Check both sides
            // of the date line (Viti Levu and Savai'i), not just colour counts.
            auto water = [&](double x, double y) {
                const int px = qRound(w / 2 - 16 + (x - lon) * w / span);
                const int py = qRound(h / 2 + (north(lat) - north(y)) * w / span);
                return image.pixel(px, py) == qRgb(157, 205, 225);
            };
            if (area == "Fiji" && (water(178, -17.8) || water(187.55, -13.6) || !water(180, -19)))
                return false;
            if (area == "NewYork" && (water(-74.2, 40.9) || !water(-73.6, 40.35)))
                return false;
            if (area == "World" &&
                (water(-60, -8) || water(20, 21) || water(100, 40) || water(134, -23) || !water(-34, 3)))
                return false;
            // A blank background must not pass.
            int waterPixels = 0, landPixels = 0;
            for (int y = 0; y < h; y += 8)
                for (int x = 0; x < w; x += 8) {
                    auto color = image.pixel(x, y);
                    waterPixels += color == qRgb(157, 205, 225);
                    landPixels += color == qRgb(239, 234, 213);
                }
            if (!waterPixels || !landPixels)
                return false;
        }
        if (zoom)
            return hits == 2;
        qInfo().noquote() << area << "| first (ms)" << first << "| pan avg (ms)" << sum / 5 << "| reuse"
                          << hits << "/ 5";
        return hits == 5;
    };
    if (world)
        return run("World", 0, 0, 350) && run("NewYork", -74, 40.7, 5) && run("Sydney", 151, -34, 8) &&
                       run("CapeTown", 18, -34, 12) && run("Fiji", 180, -17, 30) &&
                       run("Tokyo", 139.7, 35.6, 6) && run("Brazil", -43, -23, 10)
                   ? 0
                   : 1;
    return run("Nederland", 5.33, 52.17, 10.2) && run("IJsselmeer", 5.4, 52.75, 2.8) &&
                   run("Lelystad", 5.36, 52.51, .32) && run("Rotterdam", 4.25, 51.93, .6) &&
                   run("Zoom", 5.4, 52.75, 2.8, true)
               ? 0
               : 1;
}
} // namespace OfflineNL
