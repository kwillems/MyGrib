// SPDX-License-Identifier: GPL-3.0-or-later
#include "MarineTile.h"
#include <QPainter>
#include <QPainterPath>
#include <zlib.h>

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
    void draw(MarineTile &tile, QPainter &p, int &budget) const {
        const bool labels = name == "water_name", water = name == "water";
        p.setTransform(QTransform::fromScale(512. / extent, 512. / extent));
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
            if (labels && (text.isEmpty() || text.size() > 90 || tile.names.size() >= 100))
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
                if (QRectF(0, 0, 1, 1).contains(center))
                    tile.names.append({center, QString::fromUtf8(text)});
            } else
                p.fillPath(path, water ? Qt::green : Qt::blue);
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
        tile.mask = QImage(512, 512, QImage::Format_RGB32);
        tile.mask.fill(Qt::red);
        QPainter p(&tile.mask);
        int budget = 250000;
        bool valid = false;
        for (const auto wanted : {"landuse", "water", "water_name"}) {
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
                    Layer(b).draw(tile, p, budget);
            });
        }
        p.end();
        if (valid)
            return tile;
    } catch (Invalid &) {
    }
    return {};
}
