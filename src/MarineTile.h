// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QPainterPath>
#include <QList>
#include <QPointF>
#include <QString>

struct MarineTile {
    QImage raster; // Optional seamarks and bed elevation only.
    bool decoded = false;
    QList<QPainterPath> water, settlements; // Normalized tile coordinates including the MVT buffer.
    void paint(QPainter &base, QPainter &details, const QVector<double> &xs,
               const QVector<double> &ys, int x, int y, QColor sea, QColor shore, QColor urban,
               double detail = 1.0, bool buildings = true) const;
    struct Place { QPointF position; QString name; int level; };
    QList<Place> places;
    QList<QPair<QPointF, QString>> names;
    static MarineTile decode(const QByteArray &bytes);
};
