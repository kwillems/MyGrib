#pragma once
#include "GshhsReader.h"
#include "GisReader.h"
#include <QWidget>
#include <functional>

class DownloadMap : public QWidget {
public:
    explicit DownloadMap(const GisReader &cities, QWidget *parent);
    void showArea(const QRectF &area, const QRectF &file);
    void fit();
    void zoom(double factor);
    void setDark(bool dark);
    void setDrawing(bool enabled);
    std::function<void(QRectF)> selected;
private:
    void resizeEvent(QResizeEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    QRect pixels(const QRectF &box) const;
    QPointF degrees(QPoint pos) const;
    void fitFrame(const QRectF &frame);
    void drawBase(QPainter &p);

    const GisReader &cities;
    GshhsReader coast;
    Projection_MERCATOR projection;
    QPixmap base;
    QRectF area, file;
    bool dark = false, drawing = false, dragging = false;
    QPoint press, start, end;
};
