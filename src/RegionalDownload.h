#pragma once
#include <QString>

class QNetworkAccessManager;
class QWidget;
namespace Downloads {
struct Package {
    bool icon;
    int region;
    bool wind;
    bool dwd = false;
};
QString download(QWidget *parent, QNetworkAccessManager *network, const Package &package,
                 const QString &directory, bool nl);
}
