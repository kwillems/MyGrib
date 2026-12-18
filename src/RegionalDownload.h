#pragma once
#include "DwdWind.h"
#include <QRectF>

class QNetworkAccessManager;
class QWidget;
namespace Downloads {
struct Package {
    bool icon;
    int region;
    bool wind;
    bool dwd = false;
    DwdWind::Options options;
    bool openMeteo = false;
    QRectF area;
    bool ewam = false;
};
QString download(QWidget *parent, QNetworkAccessManager *network, const Package &package,
                 const QString &directory, bool nl, QString &summary);
}
