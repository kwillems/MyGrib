// SPDX-License-Identifier: GPL-3.0-or-later
#include "MapTiming.h"
#include "MarineTile.h"
#include <QPainter>
#include <QPainterPath>
#include <zlib.h>
#include <algorithm>

namespace {
// Read only the protobuf fields used by OpenMapTiles water and settlement layers.
// Reject oversized or truncated input before passing coordinates to the rasterizer.
struct Invalid {};
struct Reader {
    QByteArrayView data;
    quint64 number() {
        quint64 result = 0;
        for (int shift = 0; shift <= 63; shift += 7) {
            if (data.isEmpty())
                throw Invalid{};
            const uchar byte = data.front();
            data = data.sliced(1);
            if (shift == 63 && byte > 1)
                throw Invalid{};
            result |= quint64(byte & 127) << shift;
            if (!(byte & 128))
                return result;
        }
        throw Invalid{};
    }
    QByteArrayView take(quint64 n) {
        if (n > quint64(data.size()))
            throw Invalid{};
        auto part = data.first(n);
        data = data.sliced(n);
        return part;
    }
    template <typename Callback> void fields(Callback visit) {
        while (!data.isEmpty()) {
            const auto tag = number();
            if (tag < 8 || tag > UINT32_MAX)
                throw Invalid{};
            switch (tag & 7) {
            case 0:
                visit(tag, number(), QByteArrayView{});
                break;
            case 1:
                take(8);
                break;
            case 2:
                visit(tag, 0, take(number()));
                break;
            case 5:
                take(4);
                break;
            default:
                throw Invalid{};
            }
        }
    }
    int delta() {
        auto n = number();
        if (n > 2000000)
            throw Invalid{};
        return int(n >> 1) ^ -int(n & 1);
    }
};
struct Layer {
    QByteArrayView name;
    QList<QByteArrayView> keys, values, features;
    quint64 extent = 4096;
    explicit Layer(QByteArrayView raw) {
        Reader{raw}.fields([&](int tag, quint64 n, QByteArrayView b) {
            if (tag == 10)
                name = b;
            if (tag == 40)
                extent = n;
            if (tag == 18)
                features.append(b);
            if (tag == 26)
                keys.append(b);
            if (tag == 34) {
                QByteArrayView text;
                Reader{b}.fields([&](int field, quint64, QByteArrayView value) {
                    if (field == 10)
                        text = value;
                });
                values.append(text);
            }
            if (features.size() + keys.size() + values.size() > 100000)
                throw Invalid{};
        });
        if (extent < 256 || extent > 65536)
            throw Invalid{};
    }
    void draw(MarineTile &tile, int &budget) const {
        const bool place = name == "place";
        const bool labels = place || name == "water_name", water = name == "water";
        const auto normalize = QTransform::fromScale(1. / extent, 1. / extent);
        for (auto raw : features) {
            Reader tags{}, geom{};
            quint64 type = 0;
            Reader{raw}.fields([&](int tag, quint64 n, QByteArrayView b) {
                if (tag == 18)
                    tags.data = b;
                if (tag == 24)
                    type = n;
                if (tag == 34)
                    geom.data = b;
            });
            if (place && type != 1) continue;
            if (!labels && type != 3)
                continue;
            QByteArrayView kind, text;
            while (!tags.data.isEmpty()) {
                auto k = tags.number(), v = tags.number();
                if (k >= quint64(keys.size()) || v >= quint64(values.size()))
                    throw Invalid{};
                if (keys[k] == "class")
                    kind = values[v];
                if (keys[k] == "name")
                    text = values[v];
            }
            if (labels && (text.isEmpty() || text.size() > 90 || (place ? tile.places.size() >= 500 : tile.names.size() >= 100)))
                continue;
            if (!labels && !water && kind != "residential" && kind != "industrial" && kind != "commercial")
                continue;
            QPainterPath path;
            int x = 0, y = 0;
            while (!geom.data.isEmpty()) {
                auto cmd = geom.number(), count = cmd >> 3;
                if (!count || count > quint64(budget))
                    throw Invalid{};
                budget -= count;
                if ((cmd & 7) == 7 && count == 1) {
                    path.closeSubpath();
                    continue;
                }
                if ((cmd & 7) != 1 && (cmd & 7) != 2)
                    throw Invalid{};
                for (quint64 j = 0; j < count; ++j) {
                    x += geom.delta();
                    y += geom.delta();
                    if (qAbs(x) > int(extent) * 4 || qAbs(y) > int(extent) * 4)
                        throw Invalid{};
                    if ((cmd & 7) == 1)
                        path.moveTo(x, y);
                    else
                        path.lineTo(x, y);
                }
            }
            if (labels) {
                auto center = path.boundingRect().center() / double(extent);
                if (type == 1)
                    center = QPointF(x, y) / double(extent);
                if (!QRectF(0, 0, 1, 1).contains(center)) continue;
                if (place) {
                    const int level = kind == "city" ? 2 : kind == "town" ? 3 :
                                      kind == "village" ? 4 :
                                      (kind == "hamlet" || kind == "suburb") ? 5 : 0;
                    if (level) tile.places.append({center, QString::fromUtf8(text), level});
                } else
                    tile.names.append({center, QString::fromUtf8(text)});
            } else
                (water ? tile.water : tile.settlements).append(normalize.map(path));
        }
    }
};
} // namespace
MarineTile MarineTile::decode(const QByteArray &bytes) {
    if (bytes.isEmpty() || bytes.size() > 4 * 1024 * 1024)
        return {};
    QByteArray raw = bytes;
    if (bytes.startsWith("\x1f\x8b")) {
        z_stream z{};
        z.next_in = (Bytef *)bytes.constData();
        z.avail_in = bytes.size();
        raw.resize(8 * 1024 * 1024);
        z.next_out = (Bytef *)raw.data();
        z.avail_out = raw.size();
        if (inflateInit2(&z, 31) != Z_OK)
            return {};
        const int result = inflate(&z, Z_FINISH);
        inflateEnd(&z);
        if (result != Z_STREAM_END)
            return {};
        raw.resize(z.total_out);
    }
    try {
        MarineTile tile;
        int budget = 250000;
        bool valid = false;
        for (const auto wanted : {"landuse", "water", "water_name", "place"}) {
            Reader{raw}.fields([&](int tag, quint64, QByteArrayView b) {
                if (tag != 26)
                    return;
                QByteArrayView name;
                Reader{b}.fields([&](int k, quint64, QByteArrayView v) {
                    if (k == 10)
                        name = v;
                });
                valid |= !name.isEmpty();
                if (name == wanted)
                    Layer(b).draw(tile, budget);
            });
        }
        tile.decoded = valid;
        if (valid)
            return tile;
    } catch (Invalid &) {
    }
    return {};
}

// Invert the sampled cylindrical projection at subpixel precision. Extrapolate
// buffered vertices so clipping happens after projection, not at the viewport.
static double screen(const QVector<double> &axis, double value) {
    const auto it = std::lower_bound(axis.cbegin(), axis.cend(), value);
    const int i = qBound(1, int(it - axis.cbegin()), int(axis.size()) - 1);
    const double step = axis[i] - axis[i - 1];
    return i - 1 + (step > 0 ? (value - axis[i - 1]) / step : 0);
}

void MarineTile::paint(QPainter &base, QPainter &details, const QVector<double> &xs,
                       const QVector<double> &ys, int x, int y, QColor sea, QColor shore,
                       QColor urban, double detail, bool buildings) const {
    auto *timing = MapTiming::active;
    // Adjacent tiles share one integer clip boundary, even at fractional zoom.
    auto boundary = [](const QVector<double> &axis, int edge) {
        return int(std::lower_bound(axis.cbegin(), axis.cend(), edge) - axis.cbegin());
    };
    const int left = boundary(xs, x), top = boundary(ys, y);
    const QRect clip(left, top, boundary(xs, x + 1) - left, boundary(ys, y + 1) - top);
    for (auto *p : {&base, &details}) {
        p->save();
        p->setClipRect(clip);
        p->setRenderHint(QPainter::Antialiasing);
    }
    // Keep Qt on its antialiased hairline path even on Retina displays.
    // Compensate for the thinner stroke without changing the shoreline geometry.
    const qreal pixels = (0.65 + 0.45 * detail) * details.device()->devicePixelRatioF();
    if (pixels > 1)
        shore.setAlpha(qMin(255, qRound(shore.alpha() * pixels)));
    QPen pen(shore, qMin<qreal>(1, pixels), Qt::SolidLine, Qt::SquareCap, Qt::BevelJoin);
    pen.setCosmetic(true);
    for (const auto *paths : {&settlements, &water}) {
        const bool wet = paths == &water;
        if (!wet && !buildings) continue;
        // Rasterize faint settlement fills directly on high-density displays.
        // Stroke shorelines with smoothing regardless of fill mode.
        details.setRenderHint(QPainter::Antialiasing, wet || details.device()->devicePixelRatioF() < 1.5);
        for (const auto &path : *paths) {
            const auto box = path.boundingRect().translated(x, y);
            if (box.right() < xs.first() || box.left() > xs.last() ||
                box.bottom() < ys.first() || box.top() > ys.last())
                continue;
            // Keep narrow channels, suppress only small settlement clutter.
            if (!wet && (screen(xs, box.right()) - screen(xs, box.left())) *
                        (screen(ys, box.bottom()) - screen(ys, box.top())) < 12 * (1 - detail))
                continue;
            QPainterPath fill, outline;
            QPointF previous;
            for (int k = 0; k < path.elementCount(); ++k) {
                const auto e = path.elementAt(k);
                const QPointF point(screen(xs, x + e.x), screen(ys, y + e.y));
                if (e.isMoveTo())
                    fill.moveTo(point);
                else
                    fill.lineTo(point);
                if (wet) {
                    // A ring clipped to the tile perimeter has artificial closing edges.
                    auto border = [](double a, double b) { return a == b && (a == 0 || a == 1); };
                    if (e.isMoveTo() || border(previous.x(), e.x) || border(previous.y(), e.y))
                        outline.moveTo(point);
                    else
                        outline.lineTo(point);
                }
                previous = QPointF(e.x, e.y);
            }
            if (timing) timing->mark(MapTiming::Paths);
            if (!wet) {
                details.fillPath(fill, urban);
                if (timing) timing->mark(MapTiming::Urban);
                continue;
            }
            // Preserve fractional coverage for narrow channels and small ponds.
            const auto bounds = fill.boundingRect();
            const bool smooth = base.device()->devicePixelRatioF() < 1.5 ||
                                qMin(bounds.width(), bounds.height()) < 2;
            base.setRenderHint(QPainter::Antialiasing, smooth);
            details.setRenderHint(QPainter::Antialiasing, smooth);
            base.fillPath(fill, sea);
            details.setCompositionMode(QPainter::CompositionMode_Clear);
            details.fillPath(fill, Qt::black);
            details.setCompositionMode(QPainter::CompositionMode_SourceOver);
            if (timing) timing->mark(MapTiming::Water);
            details.setRenderHint(QPainter::Antialiasing, true);
            details.strokePath(outline, pen);
            if (timing) timing->mark(MapTiming::Shore);
        }
    }
    details.restore();
    base.restore();
}
