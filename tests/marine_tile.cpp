// SPDX-License-Identifier: GPL-3.0-or-later
#include "MapTiming.h"
#include "MarineTile.h"
#include <QPainter>

int main() {
    // One polygon in an extent of 4096, top left quadrant filled with water.
    const QByteArray commands = QByteArray::fromHex("0900001a802000008020ff1f000f");
    const QByteArray feature = QByteArray::fromHex("180322") + char(commands.size()) + commands;
    const QByteArray layer =
        QByteArray("\x0a\x05water\x12") + char(feature.size()) + feature + QByteArray::fromHex("7802");
    const QByteArray data = QByteArray("\x1a") + char(layer.size()) + layer;
    auto tile = MarineTile::decode(data);
    if (!tile.decoded || tile.water.size() != 1 || !tile.raster.isNull())
        return 1;
    // At 2048 px per tile an offset of 1/4096 tile is half a screen pixel.
    QVector<double> axis(1100);
    for (int i = 0; i < axis.size(); ++i)
        axis[i] = (i + 0.5) / 2048;
    QImage base(1100, 1100, QImage::Format_RGB32);
    QImage lines(base.size(), QImage::Format_ARGB32_Premultiplied);
    base.fill(Qt::red);
    lines.fill(Qt::transparent);
    {
        QPainter ground(&base), details(&lines);
        tile.paint(ground, details, axis, axis, 0, 0, Qt::green, Qt::black, Qt::blue);
    }
    if (base.pixel(50, 50) != qRgb(0, 255, 0) || base.pixel(1050, 50) != qRgb(255, 0, 0) ||
        !qGreen(base.pixel(1023, 50)) || !qRed(base.pixel(1023, 50)) ||
        !qAlpha(lines.pixel(1023, 50)) || qAlpha(lines.pixel(0, 50)))
        return 5;
    // Hiding built-up areas leaves the same water and shore pixels.
    QPainterPath town;
    town.addRect(QRectF(.51, .01, .02, .02));
    tile.settlements.append(town);
    for (bool buildings : {true, false}) {
        base.fill(Qt::red);
        lines.fill(Qt::transparent);
        QPainter ground(&base), details(&lines);
        tile.paint(ground, details, axis, axis, 0, 0, Qt::green, Qt::black, Qt::blue, 1., buildings);
        ground.end();
        details.end();
        if (bool(qAlpha(lines.pixel(1060, 40))) != buildings ||
            base.pixel(50, 50) != qRgb(0, 255, 0) || !qAlpha(lines.pixel(1023, 50)))
            return 11;
    }
    // Also cover a settlement crossing the shore on a high-density screen.
    town.addRect(QRectF(.49, .2, .04, .1));
    tile.settlements = {town};
    // Half a logical pixel becomes a whole physical pixel at 2x.
    base = QImage(2200, 2200, QImage::Format_RGB32);
    lines = QImage(base.size(), QImage::Format_ARGB32_Premultiplied);
    base.setDevicePixelRatio(2);
    lines.setDevicePixelRatio(2);
    base.fill(Qt::red);
    lines.fill(Qt::transparent);
    {
        QPainter ground(&base), details(&lines);
        MapTiming timing;
        timing.clock.start();
        MapTiming::active = &timing;
        tile.paint(ground, details, axis, axis, 0, 0, Qt::green, Qt::black, Qt::blue, 0.0);
        MapTiming::active = nullptr;
        if (!timing.times[MapTiming::Water] || !timing.times[MapTiming::Shore] ||
            timing.times[MapTiming::Paths] + timing.times[MapTiming::Urban] + timing.times[MapTiming::Water] +
                timing.times[MapTiming::Shore] != timing.last)
            return 10;
    }
    if (base.pixel(2046, 100) != qRgb(0, 255, 0) || base.pixel(2047, 100) != qRgb(255, 0, 0) ||
        !qAlpha(lines.pixel(2046, 100)) || qAlpha(lines.pixel(2044, 100)))
        return 6;
    if (qAlpha(lines.pixel(2030, 1000)) || !qBlue(lines.pixel(2120, 1000)))
        return 12;
    const auto withBuildings = lines.copy(2044, 850, 3, 320);
    lines.fill(Qt::transparent);
    {
        QPainter ground(&base), details(&lines);
        tile.paint(ground, details, axis, axis, 0, 0, Qt::green, Qt::black, Qt::blue, 0.0, false);
    }
    if (qAlpha(lines.pixel(2120, 1000)) || withBuildings != lines.copy(2044, 850, 3, 320))
        return 13;
    // A subpixel-wide channel still contributes to the Retina water mask.
    MarineTile channel;
    QPainterPath narrow;
    narrow.addRect(QRectF(.25, .1, .2 / 4096, .2));
    channel.water.append(narrow);
    base.fill(Qt::red);
    {
        QPainter ground(&base), details(&lines);
        channel.paint(ground, details, axis, axis, 0, 0, Qt::green, Qt::black, Qt::blue);
    }
    const auto pixel = base.pixel(1023, 800);
    if (!qGreen(pixel) || !qRed(pixel)) return 14;
    for (int n = 0; n < data.size(); ++n)
        if (MarineTile::decode(data.left(n)).decoded)
            return 2;
    if (MarineTile::decode(QByteArray(20, char(0xff))).decoded)
        return 3;
    // A named village in the place layer must not become a water label.
    auto field = [](char tag, QByteArray body) {
        return QByteArray(1, tag) + char(body.size()) + body;
    };
    const auto point = field(18, QByteArray::fromHex("00000101")) + QByteArray::fromHex("1801")
                     + field(34, QByteArray::fromHex("0980208020"));
    const auto village = field(10, "place") + field(18, point) + field(26, "class") + field(26, "name")
                       + field(34, field(10, "village")) + field(34, field(10, "Hem")) + QByteArray::fromHex("7802");
    const auto combined = MarineTile::decode(data + field(26, village));
    if (combined.places.size() != 1 || combined.places.first().level != 4 ||
        combined.places.first().name != "Hem" || combined.places.first().position != QPointF(.5,.5) ||
        !combined.names.isEmpty() || combined.water.size() != 1)
        return 7;
    auto bad = data;
    bad[bad.indexOf(commands)] = char(0x0c);
    return MarineTile::decode(bad).decoded ? 4 : 0;
}
