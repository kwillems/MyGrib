// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QRegion>
#include <QMap>
#include <QTimer>
class Projection;
class QPainter;

struct MarineMap {
    static QTimer *updates();
    bool render(Projection *, QPainter &, QColor land, QColor sea);
    QRegion overlay(QPainter &, QRegion avoid) const;
    QImage details, symbols, bottom;
    QList<QPair<QPoint, QString>> names;
    // Screen positions grouped by the first menu level that shows them.
    QMap<int, QList<QPair<QPoint, QString>>> places;
    QString credit;
    bool active = false;
};
