#include "DownloadMap.h"
#include "DownloadCatalog.h"
#include <QCoreApplication>
#include <QMouseEvent>
#include <QWheelEvent>

DownloadMap::DownloadMap(const GisReader &cities, QWidget *parent)
    : QWidget(parent), cities(cities),
      coast(GshhsReader::preferredMapPath(Util::pathGshhs(),
          QCoreApplication::applicationDirPath()+"/../Resources/data/maps/gshhs/"),2),
      projection(500,220,0,0,5)
{
    setObjectName("downloadMap");
    setMinimumSize(420,185);
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
}

void DownloadMap::setDark(bool enabled)
{
    dark = enabled;
    base = {};
    update();
}

void DownloadMap::setDrawing(bool enabled)
{
    drawing = enabled;
    dragging = false;
    setCursor(enabled ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

void DownloadMap::showArea(const QRectF &selection, const QRectF &package)
{
    const QRectF frame = selection.intersects(package) ? package : QRectF();
    if (area==selection && file==frame) return;
    area = selection;
    file = frame;
    fitFrame(area);
}

void DownloadMap::resizeEvent(QResizeEvent *)
{
    projection.setScreenSize(width(),height());
    fitFrame(area);
}

void DownloadMap::fit()
{
    fitFrame(area.united(file));
}

void DownloadMap::fitFrame(const QRectF &frame)
{
    if (!frame.isValid()) return;
    // Keep poles finite in the Mercator overview.
    const double s = qBound(-85.,frame.top(),84.99);
    const double n = qBound(-84.99,frame.bottom(),85.);
    projection.setVisibleArea(frame.left(),s,frame.right(),n);
    zoom(qBound(.5,1.-96./height(),.8));
}

void DownloadMap::zoom(double factor)
{
    projection.setScale(qMax(width()/360.,projection.getScale()*factor));
    base = {};
    update();
}

void DownloadMap::wheelEvent(QWheelEvent *e)
{
    if (!dragging && e->angleDelta().y()) zoom(e->angleDelta().y()>0 ? 1.25 : .8);
    e->accept();
}

QPointF DownloadMap::degrees(QPoint pos) const
{
    double x,y;
    projection.screen2map(pos.x(),pos.y(),&x,&y);
    return {qBound(-180.,x,180.),qBound(-90.,y,90.)};
}

QRect DownloadMap::pixels(const QRectF &box) const
{
    int l,r,t,b;
    projection.map2screen(box.left(),box.bottom(),&l,&t);
    projection.map2screen(box.right(),box.top(),&r,&b);
    return QRect(QPoint(l,t),QPoint(r,b)).normalized();
}

void DownloadMap::drawBase(QPainter &p)
{
    const QColor sea(dark ? "#193e59" : "#acdbe9");
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(),sea);
    coast.drawContinents(p,&projection,sea,QColor(dark ? "#384e59" : "#f6f1df"));
    p.setPen(QPen(QColor(dark ? "#7695a6" : "#71949f"),.9));
    coast.drawSeaBorders(p,&projection);

    QFont label = font();
    label.setPixelSize(12);
    p.setFont(label);
    const auto metrics = p.fontMetrics();
    QRegion used;
    for (auto *control : findChildren<QWidget *>(QString(),Qt::FindDirectChildrenOnly))
        if (control->isVisible()) used += control->geometry().adjusted(-3,-3,3,3);
    for (const auto &box : {area,file}) {
        if (!box.isValid()) continue;
        const auto r = pixels(box);
        used += QRegion(r.adjusted(-1,-1,1,1)).subtracted(r.adjusted(1,1,-1,-1));
    }
    QList<const GisCity *> visible;
    const int level = projection.getScale()>70 ? 3 : projection.getScale()>15 ? 2 : 1;
    for (auto *city : cities.cities())
        if (city->level <= level && projection.isPointVisible(city->x,city->y))
            visible.append(city);
    std::sort(visible.begin(),visible.end(),[](auto *a, auto *b){return a->population>b->population;});
    int count = 0;
    for (const auto *city : visible) {
        int x,y;
        projection.map2screen(city->x,city->y,&x,&y);
        QRect text(x+5,y-9,metrics.horizontalAdvance(city->name)+2,18);
        QRect space = text.adjusted(-6,-3,3,3);
        if (!rect().contains(space) || used.intersects(space)) {
            text.moveRight(x-5);
            space = text.adjusted(-3,-3,6,3);
            if (!rect().contains(space) || used.intersects(space)) continue;
        }
        used += space;
        p.setPen(QPen(dark ? QColor("#e6f4ff") : QColor("#103458"),4,Qt::SolidLine,Qt::RoundCap));
        p.drawPoint(x,y);
        p.drawText(text,Qt::AlignVCenter|Qt::AlignLeft,city->name);
        if (++count>=16) break;
    }
}

void DownloadMap::paintEvent(QPaintEvent *)
{
    if (base.isNull() || base.devicePixelRatio()!=devicePixelRatioF()) {
        base = QPixmap(size()*devicePixelRatioF());
        base.setDevicePixelRatio(devicePixelRatioF());
        QPainter background(&base);
        drawBase(background);
    }
    QPainter p(this);
    p.drawPixmap(0,0,base);
    const QColor blue(dark ? "#72c2ff" : "#005bd6");
    p.setPen(QPen(blue,2));
    p.setBrush(QColor(0,110,220,24));
    const QRect box = pixels(area);
    p.drawRect(box);
    if (!drawing) {
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(Qt::white);
        for (auto corner : {box.topLeft(),box.bottomLeft(),box.topRight(),box.bottomRight()})
            p.drawEllipse(corner,4,4);
    }
    p.setBrush(Qt::NoBrush);
    if (file.isValid()) {
        p.setPen(QPen(QColor(dark ? "#68e6cf" : "#007361"),2,Qt::DashLine));
        p.drawRect(pixels(file));
    }
    if (dragging) {
        p.setPen(QPen(blue,2,Qt::DashLine));
        p.drawRect(QRect(start,end).normalized());
    }
}

void DownloadMap::mousePressEvent(QMouseEvent *e)
{
    if (e->button()!=Qt::LeftButton) return;
    press = start = end = e->position().toPoint();
    if (!drawing) {
        const auto box = pixels(area);
        for (auto corner : {box.topLeft(),box.bottomLeft(),box.topRight(),box.bottomRight()}) {
            if ((corner-end).manhattanLength()>10) continue;
            start = box.topLeft()+box.bottomRight()-corner;
            dragging = true;
            return;
        }
        return;
    }
    dragging = true;
}

void DownloadMap::mouseMoveEvent(QMouseEvent *e)
{
    if (!dragging) return;
    end = e->position().toPoint();
    update();
}

void DownloadMap::mouseReleaseEvent(QMouseEvent *e)
{
    if (!dragging || e->button()!=Qt::LeftButton) return;
    dragging = false;
    update();
    if (!drawing && (e->position().toPoint()-press).manhattanLength()<4) return;
    auto r = QRect(start,e->position().toPoint()).normalized();
    if (drawing) r = r.intersected(rect());
    if (r.width()<5 || r.height()<5) return;
    const QRectF selection(degrees(r.bottomLeft()),degrees(r.topRight()));
    if (Downloads::valid(selection) && selected) selected(selection);
}
