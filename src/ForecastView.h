#pragma once
#include <QWidget>
#include <QDateTime>
#include <vector>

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
    void setLightTheme(bool enabled);
    void followDate(time_t date);
    bool writeFile(const QString &path, bool pdf) const;

signals:
    void dateRequested(time_t date);

private:
    enum Metric { Wind, Direction, Gust, Beaufort, Height, Period, Pressure, Temperature, Rain, Count };
    struct Sample {
        QDateTime utc;
        double values[Count];
    };
    QVector<Sample> samples;
    QStringList labels;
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
    void refresh();
    void editLimits();
    void save(bool pdf);
    QString value(int row, int column) const;
};
