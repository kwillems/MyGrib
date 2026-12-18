// SPDX-License-Identifier: GPL-3.0-or-later
#include "OfflineNL.h"
#include "MapTheme.h"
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
QString path() {
    const QString suffix = "data/maps/Nederland.idx";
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
    int width() const { return x.values.size() - 2 * pad; }
    int height() const { return y.values.size() - 2 * pad; }
    int level() const {
        double span = (x.values[pad + width() - 1] - x.values[pad]) * 4312 / (width() * ratio);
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
    size_t blocks = 0, points = 0;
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
        qInfo() << "  Geprojecteerde contourpunten" << points;
    }
};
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
    bool open(const QString &name) {
        if (!index.isEmpty())
            return true;
        QFile f(name);
        constexpr int count = 8309, header = 8 + count * sizeof(Block);
        constexpr qint64 end = 87160912;
        if (!f.open(QIODevice::ReadOnly) || f.size() != end + count * 32)
            return false;
        const auto data = f.read(header);
        if (!f.seek(end))
            return false;
        checksums = f.read(count * 32);
        if (QCryptographicHash::hash(data + checksums, QCryptographicHash::Sha256).toHex() !=
            "6bd6b0e69049b09644691a7d81e261bb6c9afdfb6d17455b8926a0113887d4b0")
            return false;
        filename = name;
        index.resize(count);
        memcpy(index.data(), data.constData() + 8, count * sizeof(Block));
        return true;
    }
    bool reuse(const View &v, QPoint &offset) const {
        if (image.isNull() || old.ratio != v.ratio || old.land != v.land || old.sea != v.sea ||
            old.urban != v.urban || old.buildings != v.buildings || old.level() != v.level())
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
            if (b.level != level || b.right < v.x.values.first() || b.left > v.x.values.last() ||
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
        next.fill(v.land);
        QPainter p(&next);
        labels.clear();
        for (int t = 20; t <= 23; t++)
            for (auto a : layers[t]) {
                auto pt = v.project(a->rings.first().first());
                if (p.viewport().contains(pt.toPoint()))
                    labels[t - 18].append({pt.toPoint(), a->name});
            }
        for (int t : {1, 2, 3, 4, 5, 0, 6, 7, 8, 10}) {
            if (t >= 2 && t <= 5 && !v.buildings)
                continue;
            bool water = t == 1 || t == 0 || t == 6;
            p.setBrush(water ? v.sea : v.urban);
            p.setPen(Qt::NoPen);
            if (t >= 7 || (water && v.level() == 2)) {
                QPen pen(v.edge, t == 10 ? 2 : 1);
                pen.setCosmetic(true);
                p.setPen(pen);
            }
            if (t == 10)
                p.setBrush(Qt::NoBrush);
            for (auto a : layers[t]) {
                const auto box = a->rings.first().boundingRect();
                if (box.right() < v.x.values.first() || box.left() > v.x.values.last() ||
                    -box.top() < v.y.values.first() || -box.bottom() > v.y.values.last())
                    continue;
                auto extent = v.project(box.bottomRight()) - v.project(box.topLeft());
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
                        r << v.project(pt);
                    if (stats) {
                        stats->points += ring.size();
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
        p.end();
        image = std::move(next);
        old = v;
        if (stats)
            stats->prepare =
                clock.nsecsElapsed() - stats->select - stats->load - stats->project - stats->draw;
        return true;
    }
    bool paint(const View &v, const QString &name, QPainter &p, MarineMap &m, bool &hit,
               ZoomTime *stats = nullptr) {
        QMutexLocker guard(&lock);
        if (!open(name))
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
        m.layerCredit = " · Offline NL · 2026-12-18";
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
    v.pad = std::min(w, h) / 8;
    v.ratio = ratio;
    v.land = land;
    v.sea = sea;
    v.urban = MapTheme::dark() ? QColor("#48525d") : QColor("#d5d2c1");
    v.edge = MapTheme::dark() ? QColor("#94afb8") : QColor(24, 58, 64, 145);
    v.buildings = Util::getSetting("marineBuildings", true).toBool();
    double x, y;
    proj->screen2map(w / 2, h / 2, &x, &y);
    if (x < 3 || x > 7.25 || y < 50.7 || y > 53.65)
        return {};
    for (int i = -v.pad; i < w + v.pad; i++) {
        proj->screen2map(i, h / 2, &x, &y);
        v.x.values << x;
    }
    for (int j = -v.pad; j < h + v.pad; j++) {
        proj->screen2map(w / 2, j, &x, &y);
        v.y.values << -north(y);
    }
    if (!v.x.valid() || !v.y.valid() || v.x.values.last() - v.x.values.first() > 16)
        return {};
    const auto name = path();
    if (name.isEmpty())
        return {};
    // Terrain schedules this closure in its background pool after a pan or zoom.
    return [v, name](QPainter &p, MarineMap &m) {
        static Cache cache;
        bool hit = false;
        if (!cache.paint(v, name, p, m, hit))
            m.credit = "Offline NL · Klassiek / Classic";
    };
}

int benchmark() {
    Cache cache;
    const auto name = path();
    QElapsedTimer clock;
    clock.start();
    if (!cache.open(name)) {
        qWarning() << "Nederland.idx missing or invalid" << name;
        return 1;
    }
    qInfo() << "Offline NL 4312 x 2140 | verify + index (ms)" << clock.nsecsElapsed() / 1e6;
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
            if (!cache.paint(v, name, painter, map, hit, zoom ? &stats : nullptr))
                return false;
            painter.end();
            double ms = clock.nsecsElapsed() / 1e6;
            if (zoom) {
                qInfo() << "IJsselmeer zoom" << steps[i + 1] << "ms" << ms << "reuse" << hit
                        << "decoded blocks in memory" << cache.loaded.size();
                stats.report(ms);
                if (hit != (i >= 2) || (hit && (stats.blocks || stats.points)) || (!hit && !stats.points))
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
        if (zoom)
            return hits == 2;
        qInfo().noquote() << area << "| first (ms)" << first << "| pan avg (ms)" << sum / 5 << "| reuse"
                          << hits << "/ 5";
        return hits == 5;
    };
    return run("Nederland", 5.33, 52.17, 10.2) && run("IJsselmeer", 5.4, 52.75, 2.8) &&
                   run("Lelystad", 5.36, 52.51, .32) && run("Rotterdam", 4.25, 51.93, .6) &&
                   run("Zoom", 5.4, 52.75, 2.8, true)
               ? 0
               : 1;
}
} // namespace OfflineNL
