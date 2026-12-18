// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <functional>
#include <QImage>
#include <QRegion>
#include <QMap>
#include <QTimer>
class Projection;
class QPainter;

struct MarineMap {
    static QTimer *updates();
    using Paint = std::function<void(QPainter &, MarineMap &)>;
    Paint prepare(Projection *, qreal ratio, QColor land, QColor sea);
    bool render(Projection *, QPainter &, QColor land, QColor sea);
    QRegion overlay(QPainter &, QRegion avoid, bool interactive=false) const;
    QImage details, symbols, bottom;
    QList<QPair<QPoint, QString>> names;
    // Screen positions grouped by the first menu level that shows them.
    QMap<int, QList<QPair<QPoint, QString>>> places;
    QString credit, layerCredit;
    bool active = false;
};
