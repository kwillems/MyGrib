#pragma once
#include "RegionalDownload.h"
#include <QDialog>
#include <QMap>

class GisReader;
class DownloadMap;
class QComboBox;
class QLabel;
class QCheckBox;
class QPushButton;
class QListWidget;

class DownloadDialog : public QDialog {
public:
    DownloadDialog(QWidget *parent, const GisReader &cities, QRectF viewport,
                   QRectF selection, QRectF grib);
    enum Result { OpenGribs = 2, Saildocs };
    QRectF area() const { return current; }
    bool openAfter() const;
    Downloads::Package package() const;
private:
    QString text(const char *dutch, const char *english) const;
    void selectArea(const QString &name, const QRectF &box);
    void updateModels();
    void updateDetails();
    void updateTheme();
    void search();
    void coordinates();
    void bookmark();
    void updateBookmarks(bool store=true);
    void submit();
    const GisReader &cities;
    const bool nl;
    bool dark;
    QRectF current;
    QMap<QString,QRectF> saved;
    DownloadMap *map;
    QComboBox *filter, *areas, *region, *fields, *iconSource;
    QPushButton *theme, *draw, *download, *remove, *use;
    QPushButton *model[2], *star[2];
    QLabel *heading, *status, *source, *hint, *estimate, *legend, *regionLabel, *fieldLabel;
    QCheckBox *open;
    QListWidget *bookmarks;
    bool icon = false;
};
