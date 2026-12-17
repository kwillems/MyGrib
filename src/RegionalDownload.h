#pragma once
#include "DwdWind.h"

class QNetworkAccessManager;
class QWidget;
namespace Downloads {
struct Package {
    bool icon;
    int region;
    bool wind;
    bool dwd = false;
    DwdWind::Options options;
};
QString download(QWidget *parent, QNetworkAccessManager *network, const Package &package,
                 const QString &directory, bool nl);
}
