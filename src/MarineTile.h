// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QList>
#include <QPointF>
#include <QString>

struct MarineTile {
    // Red = land, green = water, blue = built up.
    QImage mask;
    QList<QPair<QPointF, QString>> names;
    static MarineTile decode(const QByteArray &bytes);
};
