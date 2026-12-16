// SPDX-License-Identifier: GPL-3.0-or-later
#include "MarineTile.h"
#include <QDebug>

int main() {
    // One polygon in an extent of 4096, top left quadrant filled with water.
    const QByteArray commands = QByteArray::fromHex("0900001a802000008020ff1f000f");
    const QByteArray feature = QByteArray::fromHex("180322") + char(commands.size()) + commands;
    const QByteArray layer =
        QByteArray("\x0a\x05water\x12") + char(feature.size()) + feature + QByteArray::fromHex("7802");
    const QByteArray data = QByteArray("\x1a") + char(layer.size()) + layer;
    auto tile = MarineTile::decode(data);
    if (tile.mask.size() != QSize(512, 512) || !qGreen(tile.mask.pixel(50, 50)) ||
        !qRed(tile.mask.pixel(400, 400)))
        return 1;
    for (int n = 0; n < data.size(); ++n)
        if (!MarineTile::decode(data.left(n)).mask.isNull())
            return 2;
    if (!MarineTile::decode(QByteArray(20, char(0xff))).mask.isNull())
        return 3;
    auto bad = data;
    bad[bad.indexOf(commands)] = char(0x0c);
    return MarineTile::decode(bad).mask.isNull() ? 0 : 4;
}
