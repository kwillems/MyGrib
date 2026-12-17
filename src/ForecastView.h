#pragma once
#include "ColorScale.h"
#include <QWidget>
#include <QDateTime>
#include <vector>
#include <QTimeZone>
#include <QMap>

class DataPointInfo;
class QTableWidget;
class QCheckBox;
class QLabel;
class QComboBox;
class QPainter;

class ForecastView : public QWidget {
    Q_OBJECT
public:
    ForecastView(const std::vector<DataPointInfo *> &points, QString location, QWidget *parent);
    void setOpenMeteo(bool enabled) { openMeteo=enabled; }
    void setLightTheme(bool enabled);
    void refresh();
    void followDate(time_t date);
    bool writeFile(const QString &path, bool pdf) const;

signals:
    void dateRequested(time_t date);

private:
    bool openMeteo = false;
    ColorScale windScale;
    enum Metric { Wind, Direction, Gust, Beaufort, Height, Period, Pressure, Temperature, Rain,
        Current, CurrentDir, Water, WaveDir, MaxHeight, MaxPeriod, MaxDir,
        SeaHeight, SeaPeriod, SeaDir, SwellHeight, SwellPeriod, SwellDir,
        PrimaryPeriod, PrimaryDir, SecondaryPeriod, SecondaryDir, Whitecaps,
        Clouds, Humidity, Dew, Spread, Minimum, Maximum, Freezing, Snow, SnowRisk, IceRisk, Count };
    struct Sample {
        QDateTime utc;
        double raw[Count];
        double values[Count];
        QDateTime shown;
    };
    QVector<Sample> samples;
    QStringList labels, baseLabels;
    QList<QAction *> rowActions;
    QMap<QString,QList<int>> profiles;
    QString profile;
    bool switchingProfile = false;
    void setupProfiles(class QMenu *menu);
    void applyProfile(const QString &id, bool reset = false);
    void saveProfile();
    QList<int> orderedRows(bool visibleOnly) const;
    double latitude = 0, longitude = 0;
    double windFactor = 1, waveFactor = 1;
    QString zoneName;
    QTimeZone zone;
    QMap<QDate,QString> dayInfo;
    QLabel *almanac;
    class QPushButton *preferences;
    void editPreferences();
    void applyPreferences();
    void updateTime(int column);
    QString astronomy(QDate date);
    static bool bearing(int row);
    static bool temperature(int row);
    QString location;
    QTableWidget *grid;
    QWidget *chart;
    QComboBox *series;
    QCheckBox *follow;
    QLabel *limits;
    QLabel *timestamp;
    double gustLimit, waveLimit;
    bool light = false;
    bool syncing = false;
    bool eventFilter(QObject *, QEvent *) override;
    void drawChart(QPainter &p);
    void editLimits();
    void save(bool pdf);
    QString value(int row, int column) const;
};
