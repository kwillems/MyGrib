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
class QDoubleSpinBox;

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
    void setupDwdOptions(class QGridLayout *params);
    DwdWind::Options dwdOptions() const;
    void updateDetails();
    void updateTheme();
    void search();
    void setAdvanced(bool enabled);
    void editBounds();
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
    QPushButton *theme, *draw, *download, *remove, *use, *fullDomain;
    enum Model { Harmonie, Icon, Waves, ModelCount };
    QPushButton *model[ModelCount], *star[ModelCount];
    QLabel *status, *source, *hint, *estimate, *legend, *regionLabel, *fieldLabel;
    QCheckBox *open, *includeWaves;
    QComboBox *profile, *hours, *interval;
    QList<QWidget *> dwdControls;
    QMap<int,QCheckBox *> variables;
    QPushButton *simple, *advanced;
    QWidget *more, *options, *limits;
    QDoubleSpinBox *edges[4];
    QLabel *duration, *frequency, *durationLabel, *frequencyLabel;
    bool invalidBounds = false;
    Model selectedModel = Harmonie;
};
