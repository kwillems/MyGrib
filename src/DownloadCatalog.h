#pragma once

#include <QDateTime>
#include <QRectF>
#include <QUrl>

namespace Downloads {
// Geographic rectangles increase eastward and northward. QRectF::top() is south.
inline QRectF bounds(double west, double south, double east, double north)
{
    return QRectF(QPointF(west,south), QPointF(east,north));
}
bool valid(const QRectF &area);
enum class Coverage { None, Partial, Full };
Coverage coverage(const QRectF &area, const QRectF &file);
struct Region {
    QString nl, en, suffix;
    QRectF box;
};
const QList<Region> &eurosRegions();
int bestRegion(const QRectF &area);
QUrl eurosUrl(int index, bool wind);
inline const QRectF iconNL = bounds(3.25,51.25,8.03,55.01);
inline const QUrl iconIndex("https://raw.githubusercontent.com/chartcatalogs/gribcatalog/main/Netherlands_ICON-D2_EWAM.json");
inline const QUrl iconDirectory("https://openskiron.org/gribs_icon-d2/");
QUrl iconFromDirectory(const QByteArray &listing, const QDateTime &now, bool &stale);
QUrl iconUrl(const QByteArray &json, const QDateTime &now, bool &stale);
bool supportedGrib2(QByteArrayView data);
}
