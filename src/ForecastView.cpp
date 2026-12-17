#include "MapTheme.h"
#include "ForecastView.h"
#include "OmCredit.h"
#include "WindPalette.h"
#include "ColorScale.h"
#include "Astro.h"
#include "MeteoTableWidget.h"
#include "Util.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QMenu>
#include <QActionGroup>
#include <QSignalBlocker>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPdfWriter>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollBar>
#include <QTableWidget>
#include <QStyledItemDelegate>
#include <cmath>
#include <QToolTip>
#include <QHelpEvent>
#include <QApplication>
#include <QKeyEvent>
#include <QPainterPath>

namespace {
// Fixed physical scales keep colours comparable when personal alerts change.
QColor waveColor(double value)
{
    struct Stop { double metres; QRgb rgb; };
    static constexpr Stop stops[] = {
        {0,0x235397}, {.8,0x007e89}, {1.2,0x008e70},
        {1.8,0x079a4e}, {2,0x76ac17}, {2.1,0xaab400},
        {2.3,0xd3a100}, {2.5,0xe18b00}, {2.7,0xde5000},
        {3.5,0xc53116}, {5,0x902953}
    };
    double previous = 0;
    QColor from(stops[0].rgb);
    for (auto stop : stops) {
        const double next = stop.metres;
        const QColor to(stop.rgb);
        if (value <= next) {
            const double t = next > previous ? (value-previous)/(next-previous) : 0;
            auto mix = [t](int a,int b){ return qRound(a+t*(b-a)); };
            return QColor(mix(from.red(),to.red()),mix(from.green(),to.green()),
                          mix(from.blue(),to.blue()),240);
        }
        from = to;
        previous = next;
    }
    return from;
}

class ForecastCell final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const auto rect = option.rect;
        p->save();
        p->fillRect(rect,index.data(Qt::BackgroundRole).value<QBrush>());
        if (option.state & QStyle::State_Selected) {
            p->fillRect(rect,QColor(0,132,255,60));
            p->setPen(QColor("#36acff"));
            p->drawLine(rect.topLeft(),rect.bottomLeft());
            p->drawLine(rect.topRight(),rect.bottomRight());
        }
        auto font = option.font;
        font.setWeight(QFont::DemiBold);
        p->setFont(font);
        const QColor ink = index.data(Qt::ForegroundRole).value<QBrush>().color();
        if (ink == Qt::white) {
            p->setPen(QColor(0,0,0,155));
            p->drawText(rect.translated(0,1),Qt::AlignCenter,index.data().toString());
        }
        p->setPen(ink);
        p->drawText(rect,Qt::AlignCenter,index.data().toString());
        p->restore();
    }
};

QString local(const char *en, const char *nl)
{
    static const bool dutch = QLocale().language() == QLocale::Dutch;
    return QString::fromUtf8(dutch ? nl : en);
}
}

ForecastView::ForecastView(const std::vector<DataPointInfo *> &points, QString place, QWidget *parent)
    : QWidget(parent), location(place),
      gustLimit(Util::getSetting("forecast/gustKn", 30.).toDouble()),
      waveLimit(Util::getSetting("forecast/waveM", 2.).toDouble())
{
    windScale.readFile(windPalettePath(), 1.852/3.6, 0);
    labels = {"Wind · kn", local("Wind from · °","Windrichting uit · °"), local("Gusts · kn","Windstoten · kn"),
              "Beaufort · Bft", local("Wave height · m","Golfhoogte · m"), local("Wave period · s","Golfperiode · s"),
              local("Pressure · hPa","Luchtdruk · hPa"), local("Temperature · °C","Temperatuur · °C"),
              local("Rain · mm/h","Neerslag · mm/h")};
    labels << local("Current","Stroming") << local("Current to · °","Stroomrichting naar · °")
           << local("Water temperature","Watertemperatuur") << local("Waves from · °","Golfrichting uit · °")
           << local("Maximum wave","Max. golfhoogte") << local("Max. wave period · s","Max. golfperiode · s")
           << local("Max. wave direction · °","Max. golfrichting · °")
           << local("Wind sea height","Windzee hoogte") << local("Wind sea period · s","Windzee periode · s")
           << local("Wind sea direction · °","Windzee richting · °")
           << local("Swell height","Deining hoogte") << local("Swell period · s","Deining periode · s")
           << local("Swell direction · °","Deining richting · °")
           << local("Primary period · s","Primair periode · s") << local("Primary direction · °","Primair richting · °")
           << local("Secondary period · s","Secundair periode · s") << local("Secondary direction · °","Secundair richting · °")
           << local("Whitecap probability · %","Kans op schuimkoppen · %")
           << local("Cloud cover · %","Bewolking · %") << local("Humidity · %","Luchtvochtigheid · %")
           << local("Dew point","Dauwpunt") << local("Dew point spread","Verschil T − dauwpunt")
           << local("Min. temperature","Min. temperatuur") << local("Max. temperature","Max. temperatuur")
           << local("Freezing level","Vorstgrens") << local("Snow depth","Sneeuwdek")
           << local("Snow possible","Sneeuw mogelijk") << local("Freezing rain possible","IJzel mogelijk");
    Q_ASSERT(labels.size() == Count);
    baseLabels = labels;
    if (!points.empty()) {
        latitude = points.front()->y;
        longitude = std::remainder(points.front()->x,360.);
    }
    for (auto *point : points) {
        Sample s;
        s.utc = QDateTime::fromSecsSinceEpoch(point->date,QTimeZone::utc());
        std::fill_n(s.raw, Count, NAN);
        float speed, direction;
        constexpr double knots = 3600. / 1852.;
        if (point->getWindValues(Altitude(LV_ABOV_GND,10), &speed, &direction) && GribDataIsDef(speed)) {
            s.raw[Wind] = speed * knots;
            s.raw[Beaufort] = Util::msToBeaufort(speed);
            if (speed > 0 && GribDataIsDef(direction)) s.raw[Direction] = direction;
        }
        if (point->hasGUSTsfc()) s.raw[Gust] = point->GUSTsfc * knots;
        if (GribDataIsDef(point->wave_sig_ht)) s.raw[Height] = point->wave_sig_ht;
        if (GribDataIsDef(point->wave_per)) s.raw[Period] = point->wave_per;
        if (point->hasPressureMSL()) s.raw[Pressure] = point->pressureMSL / 100.;
        if (point->hasTemp()) s.raw[Temperature] = point->temp - 273.15;
        if (point->hasRain()) s.raw[Rain] = point->rain;
        auto put = [&](Metric row,float v,double factor=1.,double offset=0.){
            if (GribDataIsDef(v) && std::isfinite(v)) s.raw[row] = v*factor + offset;
        };
        put(Current,point->currentSpeed,knots);
        if (s.raw[Current] > 0) put(CurrentDir,point->currentDir);
        put(Water,point->waterTemp,1,-273.15);
        put(WaveDir,point->wave_dir);
        put(MaxHeight,point->wave_max_ht);
        put(MaxPeriod,point->wave_max_per);
        put(MaxDir,point->wave_max_dir);
        put(SeaHeight,point->wave_wnd_ht);
        put(SeaPeriod,point->wave_wnd_per);
        put(SeaDir,point->wave_wnd_dir);
        put(SwellHeight,point->wave_swl_ht);
        put(SwellPeriod,point->wave_swl_per);
        put(SwellDir,point->wave_swl_dir);
        put(PrimaryPeriod,point->wave_pr_per);
        put(PrimaryDir,point->wave_pr_dir);
        put(SecondaryPeriod,point->wave_scdy_per);
        put(SecondaryDir,point->wave_scdy_dir);
        put(Whitecaps,point->wave_wcap_prbl);
        put(Clouds,point->cloudTotal);
        put(Humidity,point->humidRel);
        put(Dew,point->dewPoint,1,-273.15);
        if (point->tempAltitude == Altitude(LV_ABOV_GND,2))
            s.raw[Spread] = s.raw[Temperature]-s.raw[Dew];
        put(Minimum,point->tempMin,1,-273.15);
        put(Maximum,point->tempMax,1,-273.15);
        put(Freezing,point->isotherm0HGT);
        if (point->snowDepth >= 0) put(Snow,point->snowDepth);
        if (GribDataIsDef(point->snowCateg)) s.raw[SnowRisk] = point->snowCateg >= .5;
        if (GribDataIsDef(point->frzRainCateg)) s.raw[IceRisk] = point->frzRainCateg >= .5;
        std::copy_n(s.raw,Count,s.values);
        samples.append(s);
    }
    setObjectName("forecast");
    setAttribute(Qt::WA_StyledBackground);
    auto *layout = new QVBoxLayout(this);
    auto *bar = new QHBoxLayout;
    layout->addLayout(bar);
    preferences = new QPushButton;
    bar->addWidget(preferences);
    connect(preferences,&QPushButton::clicked,this,&ForecastView::editPreferences);
    almanac = new QLabel;
    almanac->setAlignment(Qt::AlignCenter);
    layout->addWidget(almanac);
    follow = new QCheckBox(local("Follow timeline","Volg tijdlijn"));
    follow->setChecked(true);
    bar->addWidget(follow);
    bar->addStretch();
    series = new QComboBox;
    series->setMaxVisibleItems(12);
    auto *caption = new QLabel(local("Chart","Grafiek"));
    caption->setBuddy(series);
    bar->addWidget(caption);
    bar->addWidget(series);
    bar->addSpacing(12);
    auto *rows = new QPushButton(local("Rows","Rijen"));
    auto *menu = new QMenu(rows);
    rows->setMenu(menu);
    bar->addWidget(rows);
    auto *settings = new QPushButton(local("Thresholds","Grenzen"));
    connect(settings,&QPushButton::clicked,this,&ForecastView::editLimits);
    bar->addWidget(settings);
    auto *exportButton = new QPushButton(local("Export","Exporteer"));
    auto *formats = new QMenu(exportButton);
    formats->addAction("CSV",this,[this]{ save(false); });
    formats->addAction("PDF",this,[this]{ save(true); });
    exportButton->setMenu(formats);
    bar->addWidget(exportButton);

    grid = new QTableWidget(Count, samples.size());
    grid->setItemDelegate(new ForecastCell(grid));
    grid->viewport()->setAutoFillBackground(false);
    grid->setVerticalHeaderLabels(labels);
    grid->verticalHeader()->setMinimumWidth(166);
    grid->verticalHeader()->setHighlightSections(false);
    grid->verticalHeader()->setSectionsClickable(true);
    grid->verticalHeader()->setSectionsMovable(true);
    grid->verticalHeader()->setFirstSectionMovable(true);
    grid->verticalHeader()->setToolTip(local("Drag a label to move its row","Sleep een rijnaam om de volgorde te wijzigen"));
    grid->verticalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    grid->verticalHeader()->setDefaultSectionSize(32);
    grid->horizontalHeader()->setDefaultSectionSize(86);
    grid->setSelectionBehavior(QAbstractItemView::SelectColumns);
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    grid->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    grid->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *plot = new QVBoxLayout;
    plot->setSpacing(0);
    layout->addLayout(plot,1);
    plot->addWidget(grid,3);
    grid->setMinimumHeight(155);
    chart = new QWidget;
    chart->setMinimumHeight(176);
    plot->addWidget(chart,1);

    // Keep the table's pixel offset authoritative for keyboard and trackpad scrolling.
    auto *offset = grid->horizontalScrollBar();
    auto *scroll = new QScrollBar(Qt::Horizontal);
    layout->addWidget(scroll);
    scroll->setFixedHeight(0);
    connect(offset,&QScrollBar::rangeChanged,scroll,[scroll,offset](int min,int max){
        scroll->setRange(min,max);
        scroll->setPageStep(offset->pageStep());
        scroll->setSingleStep(offset->singleStep());
        scroll->setFixedHeight(max > min ? scroll->sizeHint().height() : 0);
    });
    connect(scroll,&QScrollBar::valueChanged,offset,&QScrollBar::setValue);
    connect(offset,&QScrollBar::valueChanged,scroll,&QScrollBar::setValue);

    // Give surplus space to the chart, including when rows are hidden.
    auto fitRows = [this]{
        const int height = grid->horizontalHeader()->height() + grid->verticalHeader()->length();
        grid->setMinimumHeight(qMin(155,height));
        grid->setMaximumHeight(height);
        chart->update();
    };
    connect(grid->verticalHeader(),&QHeaderView::geometriesChanged,this,fitRows);
    connect(grid->horizontalHeader(),&QHeaderView::geometriesChanged,this,fitRows);
    connect(grid->verticalHeader(),&QHeaderView::sectionResized,this,fitRows);
    for (int r = 0; r < Count; ++r) {
        if (r == Current) menu = rows->menu()->addMenu(local("Marine","Zee en stroming"));
        if (r == SeaHeight) menu = rows->menu()->addMenu(local("Wave systems","Golfsystemen"));
        if (r == Clouds) menu = rows->menu()->addMenu(local("Weather","Weer"));
        auto *action = menu->addAction(labels[r]);
        rowActions.append(action);
        action->setCheckable(true);
        connect(action,&QAction::toggled,this,[this,r,action](bool on){
            if (!on && grid->verticalHeader()->hiddenSectionCount() == Count-1) {
                QSignalBlocker blocker(action);
                action->setChecked(true);
                return;
            }
            grid->setRowHidden(r,!on);
            saveProfile();
            chart->update();
        });
        if (!bearing(r) && r != Gust && r < SnowRisk)
            series->addItem(r == Wind ? "Wind + " + labels[Gust] : labels[r],r);
    }
    for (int c = 0; c < samples.size(); ++c) {
        grid->setHorizontalHeaderItem(c,new QTableWidgetItem);
        for (int r = 0; r < Count; ++r) {
            auto *item = new QTableWidgetItem;
            item->setTextAlignment(Qt::AlignCenter);
            grid->setItem(r,c,item);
        }
    }
    setupProfiles(rows->menu());
    auto *footer = new QHBoxLayout;
    layout->addLayout(footer);
    limits = new QLabel;
    footer->addWidget(limits);
    footer->addStretch();
    timestamp = new QLabel;
    for (int step : {-1,1}) {
        auto *button = new QPushButton(step < 0 ? "❮" : "❯");
        footer->addWidget(button);
        if (step < 0) footer->addWidget(timestamp);
        connect(button,&QPushButton::clicked,this,[this,step]{
            int c = grid->currentColumn()+step;
            if (c >= 0 && c < samples.size()) grid->selectColumn(c);
        });
    }
    connect(grid->horizontalScrollBar(),&QScrollBar::valueChanged,chart,qOverload<>(&QWidget::update));
    connect(grid->horizontalHeader(),&QHeaderView::sectionResized,chart,qOverload<>(&QWidget::update));
    connect(series,&QComboBox::currentIndexChanged,chart,qOverload<>(&QWidget::update));
    connect(grid->verticalHeader(),&QHeaderView::sectionClicked,this,[this](int r){
        const int index = series->findData(r == Gust || r == Direction ? Wind : r);
        if (index >= 0) series->setCurrentIndex(index);
    });
    connect(grid,&QTableWidget::currentCellChanged,this,[this](int,int c){
        if (c < 0) return;
        const auto dt = samples[c].utc;
        updateTime(c);
        chart->update();
        if (follow->isChecked() && !syncing) emit dateRequested(dt.toSecsSinceEpoch());
    });
    connect(follow,&QCheckBox::toggled,this,[this](bool on){
        if (on && grid->currentColumn() >= 0)
            emit dateRequested(samples[grid->currentColumn()].utc.toSecsSinceEpoch());
    });
    setFocusProxy(grid);
    // Catch arrows before focused controls (including the scroll bar) consume them.
    window()->installEventFilter(this);
    for (auto *widget : findChildren<QWidget *>())
        if (widget->window() == window()) widget->installEventFilter(this);
    applyPreferences();
    if (!samples.empty()) grid->selectColumn(0);
}

void ForecastView::setLightTheme(bool enabled)
{
    light = enabled;
    setStyleSheet(QStringLiteral(R"(
        #forecast, #forecast QWidget {background:transparent;color:#edf5ff;}
        #forecast QPushButton, #forecast QComboBox {background:rgba(255,255,255,12);border:1px solid #8392a5;border-radius:6px;padding:6px 12px;}
        #forecast QPushButton:hover {background:#33557c;}
        #forecast QHeaderView::section {background:rgba(20,33,48,105);color:#e3efff;border:0;padding:6px;}
        #forecast QHeaderView::section:checked {background:#006ee8;color:white;}
        #forecast QTableCornerButton::section {background:#142131;border:0;}
        #forecast QTableWidget {selection-background-color:transparent;gridline-color:rgba(203,225,249,75);border:0;}
        #forecast QMenu, #forecast QDialog, #forecast QComboBox QAbstractItemView {background:#172536;}
        #forecast QMenu::item:selected {background:#2467af;color:white;}
    )") + (light ? QStringLiteral(R"(
        #forecast, #forecast QWidget {color:#10294b;}
        #forecast QPushButton, #forecast QComboBox {background:rgba(255,255,255,150);border-color:#9ab0cb;}
        #forecast QPushButton:hover {background:#d3eaff;}
        #forecast QHeaderView::section, #forecast QTableCornerButton::section {background:#e5effb;color:#112a4b;}
        #forecast QHeaderView::section:checked {background:#0077e8;color:white;}
        #forecast QTableWidget {gridline-color:#becfe5;}
        #forecast QMenu, #forecast QDialog, #forecast QComboBox QAbstractItemView {background:#f4f9ff;}
        #forecast QMenu::item:selected {background:#006ee8;color:white;}
        #forecast QScrollBar {background:#e4edf7;}
        #forecast QScrollBar::handle {background:#8297b0;border-radius:4px;min-width:24px;}
    )") : QString()));
    refresh();
    chart->update();
}

void ForecastView::followDate(time_t date)
{
    if (!follow->isChecked()) return;
    for (int c=0; c<samples.size(); ++c) {
        if (samples[c].utc.toSecsSinceEpoch() == date && c != grid->currentColumn()) {
            syncing = true;
            grid->selectColumn(c);
            grid->scrollToItem(grid->currentItem());
            syncing = false;
            break;
        }
    }
}

QString ForecastView::value(int r, int c) const
{
    double v = samples[c].values[r];
    return std::isfinite(v) ? QString::number(v,'f',r == Rain ? 2 : (bearing(r) || r == Beaufort || r >= SnowRisk ? 0 : 1)) : QString();
}

void ForecastView::refresh()
{
    const bool night = !light;
    limits->setText(QString("▲ %1 ≥ %2 %3     ▲ %4 ≥ %5 %6")
        .arg(labels[Gust].section(" ·",0,0),QLocale().toString(gustLimit*windFactor,'f',1),labels[Gust].section(" ·",1),
             labels[Height].section(" ·",0,0),QLocale().toString(waveLimit*waveFactor,'f',1),labels[Height].section(" ·",1)));
    for (int c=0; c<samples.size(); ++c) {
        for (int r=0; r<Count; ++r) {
            auto *item = grid->item(r,c);
            QColor ink = light ? QColor("#081f3d") : QColor(Qt::white);
            const auto v = samples[c].raw[r];
            QString text = value(r,c);
            QColor color = light ? QColor(255,255,255,r%2 ? 125 : 70) : QColor(12,23,36,r%2 ? 35 : 12);
            if (text.isEmpty()) text = "–";
            else if (r >= SnowRisk) text = v ? local("Yes","Ja") : local("No","Nee");
            else if (bearing(r)) {
                const QString arrows = "↓↙←↖↑↗→↘";
                text = arrows.mid((qRound(v/45)+(r == CurrentDir ? 12 : 8))%8,1) + "  " + text + "°";
            } else if (r == Wind || r == Gust || r == Height || r == SeaHeight || r == SwellHeight || r == MaxHeight) {
                const bool wind = r == Wind || r == Gust;
                if (wind) {
                    color = QColor::fromRgb(MapTheme::weather(windScale.getColor(v * (1.852/3.6), true),night));
                    ink = DataColors::getContrastedColor(color);
                } else color = waveColor(v);
                if (light && !wind) {
                    // Preserve the weather scale while lifting dark colours behind navy text.
                    color = QColor::fromHslF(color.hslHueF(),color.hslSaturationF()*.90,
                                              .66, .94);
                }
                if ((r == Gust && v >= gustLimit) || (r == Height && v >= waveLimit)) text.prepend("▲ ");
            }
            item->setText(text);
            item->setBackground(color);
            item->setForeground(ink);
        }
    }
}

void ForecastView::editLimits()
{
    QDialog dialog(this);
    dialog.setWindowTitle(local("Thresholds","Grenzen"));
    QFormLayout form(&dialog);
    QDoubleSpinBox gust, wave;
    for (auto *spin : {&gust,&wave}) {
        spin->setRange(.01,10000.);
        spin->setDecimals(2);
    }
    gust.setValue(gustLimit*windFactor);
    const double initialGust = gust.value();
    wave.setValue(waveLimit*waveFactor);
    const double initialWave = wave.value();
    wave.setSingleStep(.1);
    form.addRow(labels[Gust],&gust);
    form.addRow(labels[Height],&wave);
    QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    form.addRow(&buttons);
    connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (dialog.exec() == QDialog::Accepted) {
        if (gust.value() != initialGust) Util::setSetting("forecast/gustKn",gustLimit = gust.value()/windFactor);
        if (wave.value() != initialWave) Util::setSetting("forecast/waveM",waveLimit = wave.value()/waveFactor);
        refresh();
    }
}

bool ForecastView::eventFilter(QObject *obj, QEvent *event)
{
    if ((event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)
        && isVisible() && !QApplication::activePopupWidget() && !QApplication::activeModalWidget()) {
        auto *key = static_cast<QKeyEvent *>(event);
        // On macOS Qt also sets KeypadModifier for the dedicated arrow keys.
        if ((key->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier &&
            (key->key() == Qt::Key_Left || key->key() == Qt::Key_Right)) {
            key->accept();
            if (event->type() == QEvent::KeyPress) {
                const int c = grid->currentColumn() + (key->key() == Qt::Key_Left ? -1 : 1);
                if (c >= 0 && c < samples.size()) {
                    grid->selectColumn(c);
                    grid->scrollToItem(grid->currentItem());
                }
            }
            return true;
        }
    }
    if (obj == chart && event->type() == QEvent::Paint) {
        QPainter p(chart);
        drawChart(p);
        return true;
    }
    if (obj == chart && event->type() == QEvent::ToolTip) {
        auto *help = static_cast<QHelpEvent *>(event);
        const int offset = help->pos().x()-grid->viewport()->x();
        const int c = grid->columnAt(offset);
        if (offset < 0 || offset >= grid->viewport()->width() || c < 0) {
            QToolTip::hideText();
            return true;
        }
        QStringList lines{QLocale().toString(samples[c].shown,"ddd d MMM HH:mm t")};
        const int metric = series->currentData().toInt();
        auto add = [&](int row){
            auto v = value(row,c);
            lines << labels[row].section(" ·",0,0)+"  "+(v.isEmpty() ? QString("–") :
                v.replace(".",QLocale().decimalPoint())+" "+labels[row].section(" ·",1));
        };
        add(metric);
        if (metric == Wind) add(Gust);
        QToolTip::showText(help->globalPos(),lines.join("\n"),chart,
            QRect(grid->columnViewportPosition(c)+grid->viewport()->x(),0,grid->columnWidth(c),chart->height()));
        return true;
    }
    if (obj == chart && event->type() == QEvent::MouseButtonPress) {
        int c = grid->columnAt(static_cast<QMouseEvent *>(event)->position().x()-grid->viewport()->x());
        if (c >= 0) grid->selectColumn(c);
    }
    return QWidget::eventFilter(obj,event);
}

void ForecastView::drawChart(QPainter &p)
{
    const QColor ink(light ? "#10294b" : "#ffffff");
    const QColor rules = light ? QColor(70,108,155,72) : QColor(195,215,235,75);
    const auto lineColor = [this](int row){
        if (row == Gust) return QColor(light ? "#d77600" : "#ffaf00");
        return QColor(light ? "#008bb8" : "#00dafa");
    };
    p.fillRect(chart->rect(),light ? QColor(255,255,255,82) : QColor(8,18,30,45));
    p.setRenderHint(QPainter::Antialiasing);
    int metric = series->currentData().toInt();
    QList<int> rows{metric};
    if (metric == Wind) rows.append(Gust);
    double low = INFINITY, high = -INFINITY;
    for (const auto &s : samples)
        for (int r : rows)
            if (std::isfinite(s.values[r])) {
                low = std::min(low,s.values[r]);
                high = std::max(high,s.values[r]);
            }
    const int left = grid->viewport()->x();
    const int right = left + grid->viewport()->width();
    auto font = p.font();
    font.setPixelSize(13);
    p.setFont(font);
    const int top = 27, bottom = chart->height()-25, h = bottom-top;
    if (grid->currentColumn() >= 0) {
        p.save();
        p.setClipRect(left,0,grid->viewport()->width(),chart->height());
        const int c = grid->currentColumn();
        QRect band(left+grid->columnViewportPosition(c),0,grid->columnWidth(c)-1,chart->height());
        p.fillRect(band,QColor(0,132,255,60));
        p.setPen(QColor("#36acff"));
        p.drawLine(band.topLeft(),band.bottomLeft());
        p.drawLine(band.topRight(),band.bottomRight());
        p.restore();
    }
    if (!std::isfinite(low)) {
        p.setPen(ink);
        p.drawText(chart->rect(),Qt::AlignCenter,local("No data","Geen gegevens"));
        return;
    }
    if (!temperature(metric) && metric != Pressure) low = std::min(low,0.);
    if (high == low) {
        high += 1;
        if (temperature(metric) || metric == Pressure) low -= 1;
    }
    const int target = qBound(3,h/17,10);
    const double raw = (high-low)/target;
    const double base = std::pow(10.,std::floor(std::log10(raw)));
    double step = base;
    for (double multiple : {1.,2.,5.,10.}) {
        step = multiple*base;
        if (step >= raw) break;
    }
    step = std::max(step, metric == Beaufort ? 1. : metric == Rain ? .01 : .1);
    low = std::floor(low/step)*step;
    high = std::ceil(high/step)*step;
    const int intervals = qRound((high-low)/step);
    const int decimals = step >= 1 ? 0 : step >= .1 ? 1 : 2;
    const auto x = [this,left](int c){ return left + grid->columnViewportPosition(c)+grid->columnWidth(c)/2; };
    p.setPen(ink);
    p.drawText(left-70,0,62,18,Qt::AlignRight|Qt::AlignVCenter,labels[metric].section(" ·",1));
    for (int i=0; i<=intervals; ++i) {
        int y = bottom-qRound(double(h)*i/intervals);
        p.setPen(rules);
        p.drawLine(left,y,right,y);
        p.setPen(ink);
        p.drawLine(left-5,y,left,y);
        p.drawText(left-70,y-9,60,18,Qt::AlignRight|Qt::AlignVCenter,
                   QLocale().toString(low+i*step,'f',decimals));
    }
    p.drawLine(left,top,left,bottom);
    p.drawLine(left,bottom,right,bottom);
    p.save();
    p.setClipRect(left,0,right-left,chart->height());
    for (int c=0; c<samples.size(); ++c) {
        const int pos = x(c);
        if (pos < left || pos >= right) continue;
        p.setPen(rules);
        p.drawLine(pos,top,pos,bottom);
        p.setPen(ink);
        p.drawLine(pos,bottom,pos,bottom+4);
        if (pos-left >= 20 && right-pos >= 20)
            p.drawText(pos-22,bottom+5,44,19,Qt::AlignCenter,samples[c].shown.toString("HH:mm"));
    }
    p.restore();
    for (int r : rows) {
        p.setPen(lineColor(r));
        p.drawText(8,chart->height()/2+(r==Gust ? 18 : -4),labels[r].section(" ·",0,0));
    }
    p.setClipRect(left,0,grid->viewport()->width(),chart->height());
    // Paint translucent areas first, leaving gaps where samples are missing.
    for (int r : rows) {
        QLinearGradient glass(0,top,0,bottom);
        glass.setColorAt(0,r == Gust ? QColor(255,182,32,115) : QColor(0,224,255,150));
        glass.setColorAt(.55,r == Gust ? QColor(255,174,10,26) : QColor(0,153,222,90));
        glass.setColorAt(1,r == Gust ? QColor(255,168,0,0) : QColor(0,105,182,34));
        QPainterPath area;
        int first = -1;
        for (int c=0; c<=samples.size(); ++c) {
            if (c < samples.size() && std::isfinite(samples[c].values[r])) {
                if (first < 0) {
                    first = c;
                    area.moveTo(x(c),bottom);
                }
                area.lineTo(x(c),top+h*(high-samples[c].values[r])/(high-low));
            } else if (first >= 0) {
                area.lineTo(x(c-1),bottom);
                area.closeSubpath();
                first = -1;
            }
        }
        p.fillPath(area,glass);
    }
    for (int r : rows) {
        const QColor color = lineColor(r);
        p.setPen(QPen(color,2.4));
        p.setBrush(color);
        QPointF prev;
        bool connected = false;
        for (int c=0; c<samples.size(); ++c) {
            double v = samples[c].values[r];
            if (!std::isfinite(v)) { connected = false; continue; }
            QPointF pt(x(c),top+h*(high-v)/(high-low));
            if (connected) p.drawLine(prev,pt);
            p.save();
            p.setPen(QPen(Qt::white,c == grid->currentColumn() ? 2 : .6));
            const double radius = c == grid->currentColumn() ? 5 : 3.5;
            p.drawEllipse(pt,radius,radius);
            p.restore();
            prev = pt;
            connected = true;
        }
    }
}

void ForecastView::save(bool pdf)
{
    QString ext = pdf ? ".pdf" : ".csv";
    auto path = QFileDialog::getSaveFileName(this,local("Export","Exporteer"),"MyGrib"+ext,"*"+ext);
    if (path.isEmpty()) return;
    if (!path.endsWith(ext,Qt::CaseInsensitive)) path += ext;
    if (!writeFile(path,pdf)) QMessageBox::warning(this,"MyGrib",local("Export failed","Export mislukt"));
}

bool ForecastView::writeFile(const QString &path, bool pdf) const
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    const auto visible = orderedRows(true);
    if (!pdf) {
        QTextStream out(&file);
        if (openMeteo) out << "# " << OmCredit::text << "\n";
        out << zoneName;
        for (int r : visible) out << ";" << labels[r];
        out << "\n";
        for (int c=0; c<samples.size(); ++c) {
            out << samples[c].shown.toOffsetFromUtc(samples[c].shown.offsetFromUtc()).toString(Qt::ISODate);
            for (int r : visible) out << ";" << value(r,c);
            out << "\n";
        }
        out.flush();
        if (out.status()!=QTextStream::Ok) return false;
    } else {
        QPdfWriter writer(&file);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setPageOrientation(QPageLayout::Landscape);
        writer.setResolution(96);
        QPainter p(&writer);
        if (!p.isActive()) return false;
        constexpr int perPage = 8;
        const int colWidth = (writer.width()-240)/perPage;
        const int pageRows = qMax(1,(writer.height()-110)/46-1);
        for (int start=0; start<samples.size(); start+=perPage) {
          for (int first=0; first<visible.size(); first+=pageRows) {
            if ((start || first) && !writer.newPage()) return false;
            p.setFont(QFont("Helvetica",14,QFont::Bold));
            p.drawText(10,38,"MyGrib   ·   "+location+"   ·   "+zoneName);
            p.setFont(QFont("Helvetica",10));
            if (openMeteo) p.drawText(10,56,OmCredit::text);
            int y = 64;
            for (int i=-1; i<pageRows && first+i<visible.size(); ++i) {
                int r = i<0 ? -1 : visible[first+i];
                p.fillRect(0,y,writer.width(),46,QColor(r%2 ? "#e6eef7" : "#f6f9fc"));
                if (r>=0) p.drawText(10,y+28,labels[r]);
                for (int c=start; c<samples.size() && c<start+perPage; ++c) {
                    const QString text = r<0 ? samples[c].shown.toString("dd-MM-yyyy\nHH:mm") : grid->item(r,c)->text();
                    p.drawText(240+(c-start)*colWidth,y,colWidth,46,Qt::AlignCenter,text);
                }
                y += 46;
            }
            p.drawText(10,y+32,limits->text());
          }
        }
        if (!p.end()) return false;
    }
    return file.commit();
}

bool ForecastView::bearing(int r)
{
    return r == Direction || r == CurrentDir || r == WaveDir || r == MaxDir ||
           r == SeaDir || r == SwellDir || r == PrimaryDir || r == SecondaryDir;
}

bool ForecastView::temperature(int r)
{
    return r == Temperature || r == Water || r == Dew || r == Minimum || r == Maximum;
}

namespace {
QString preference(const QString &key, const QString &fallback)
{
    const QString selected = Util::getSetting("forecast/"+key,Util::getSetting(key,fallback)).toString();
    return selected.isEmpty() ? fallback : selected;
}

QString speedUnit(const QString &key)
{
    const auto unit = preference(key,"kn");
    return (unit == "m/s" || unit == "km/h" || unit == "m/min") ? unit : "kn";
}

double speedFactor(const QString &unit)
{
    if (unit == "km/h") return 1.852;
    if (unit == "m/s") return 1852./3600.;
    if (unit == "m/min") return 1852./60.;
    return 1.;
}
}

void ForecastView::editPreferences()
{
    QDialog dialog(this);
    dialog.setWindowTitle(local("Forecast time and units","Tijd en eenheden meteotabel"));
    QFormLayout form(&dialog);
    QMap<QString,QComboBox *> choices;
    auto add = [&](QString key, QString title, QStringList options, QString selected){
        auto *box = new QComboBox;
        for (const auto &option : options)
            box->addItem(option == "LOC" ? local("Computer local time","Lokale tijd computer") : option,option);
        box->setCurrentIndex(qMax(0,box->findData(selected)));
        form.addRow(title,box);
        choices.insert(key,box);
    };
    QStringList zones{"UTC","LOC"};
    for (int h=-12; h<=14; ++h)
        if (h) zones << QString(h>0 ? "UTC+%1" : "UTC%1").arg(h);
    add("timeZone",local("Time zone","Tijdzone"),zones,preference("timeZone","UTC"));
    const QStringList speeds{"kn","m/s","km/h","m/min"};
    add("unitsWindSpeed","Wind",speeds,speedUnit("unitsWindSpeed"));
    add("unitsCurrentSpeed",local("Current","Stroming"),speeds,speedUnit("unitsCurrentSpeed"));
    add("unitsTemp",local("Temperature","Temperatuur"),{"°C","°F","°K"},preference("unitsTemp","°C"));
    for (int r : {Height,Freezing,Snow}) {
        const QString key = r == Height ? "waveHeightUnit" : r == Freezing ? "isotherm0Unit" : "snowDepthUnit";
        QStringList units{r == Snow ? "cm" : "m","ft"};
        if (r == Freezing) units << "dam";
        add(key,labels[r].section(" ·",0,0),units,preference(key,"m"));
    }
    QCheckBox show(local("Sun and moon","Zon en maan"));
    show.setChecked(!almanac->isHidden());
    form.addRow(&show);
    QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    form.addRow(&buttons);
    connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return;
    for (auto it=choices.cbegin(); it!=choices.cend(); ++it)
        Util::setSetting("forecast/"+it.key(),it.value()->currentData());
    Util::setSetting("forecast/almanac",show.isChecked());
    applyPreferences();
    refresh();
    chart->update();
}

void ForecastView::applyPreferences()
{
    const auto tz = preference("timeZone","UTC");
    zone = tz == "LOC" ? QTimeZone::systemTimeZone() : QTimeZone(tz.mid(3).toInt()*3600);
    zoneName = tz == "LOC" ? local("Local","Lokaal") : tz;
    preferences->setText(zoneName+" · "+local("Units","Eenheden"));
    dayInfo.clear();
    almanac->setVisible(Util::getSetting("forecast/almanac",
                         Util::getSetting("MTABLE_showSunMoonAlmanac",true)).toBool());
    labels = baseLabels;
    auto convert = [&](int row,QString unit,double factor,double offset=0.){
        labels[row] = baseLabels[row].section(" ·",0,0)+" · "+unit;
        for (auto &s : samples) s.values[row] = s.raw[row]*factor + offset;
    };
    const auto wind = speedUnit("unitsWindSpeed");
    const auto current = speedUnit("unitsCurrentSpeed");
    windFactor = speedFactor(wind);
    convert(Wind,wind,windFactor);
    convert(Gust,wind,windFactor);
    convert(Current,current,speedFactor(current));
    const auto waves = preference("waveHeightUnit","m");
    waveFactor = waves == "ft" ? 1/.3048 : 1;
    for (int r : {Height,MaxHeight,SeaHeight,SwellHeight}) convert(r,waves,waveFactor);
    const auto temp = preference("unitsTemp","°C");
    const double scale = temp == "°F" ? 1.8 : 1;
    for (int r : {Temperature,Water,Dew,Minimum,Maximum})
        convert(r,temp,scale,temp == "°F" ? 32 : temp == "°K" ? 273.15 : 0);
    convert(Spread,temp,scale);
    const auto freezing = preference("isotherm0Unit","m");
    convert(Freezing,freezing,freezing == "ft" ? 1/.3048 : freezing == "dam" ? .1 : 1.);
    const bool feet = preference("snowDepthUnit","m") == "ft";
    convert(Snow,feet ? "ft" : "cm",feet ? 1/.3048 : 100.);
    grid->setVerticalHeaderLabels(labels);
    for (int r=0; r<Count; ++r) {
        rowActions[r]->setText(labels[r]);
        const int i = series->findData(r);
        if (i>=0) series->setItemText(i,r == Wind ? "Wind + " + labels[Gust] : labels[r]);
    }
    for (int c=0; c<samples.size(); ++c) {
        auto &s = samples[c];
        s.shown = s.utc.toTimeZone(zone);
        grid->horizontalHeaderItem(c)->setText(QLocale().toString(s.shown,"ddd d MMM\nHH:mm"));
        grid->horizontalHeaderItem(c)->setToolTip(s.shown.toString(Qt::ISODate));
    }
    if (grid->currentColumn() >= 0) updateTime(grid->currentColumn());
}

void ForecastView::updateTime(int column)
{
    const auto dt = samples[column].shown;
    timestamp->setText(QLocale().toString(dt,"dd MMM yyyy   HH:mm t"));
    if (!almanac->isHidden()) almanac->setText(astronomy(dt.date()));
}

QString ForecastView::astronomy(QDate date)
{
    if (dayInfo.contains(date)) return dayInfo.value(date);
    QString sunrise="–", sunset="–", moonrise="–", moonset="–";
    int disk = 0;
    // A civil day can contain events from either neighbouring UTC date.
    for (int d=-1; d<=1; ++d) {
        const auto t = date.addDays(d).startOfDay(QTimeZone::utc()).toSecsSinceEpoch();
        const auto a = Astro::getSunMoonAlmanac(t,latitude,longitude);
        auto event = [&](time_t seconds,QString &text){
            if (!seconds) return;
            const auto dt = QDateTime::fromSecsSinceEpoch(seconds,zone);
            if (dt.date() == date) text = dt.toString("HH:mm");
        };
        event(a.sunRise,sunrise);
        event(a.sunSet,sunset);
        event(a.moonRise,moonrise);
        event(a.moonSet,moonset);
        if (d == 0) disk = qRound(100*a.moonDisk);
    }
    return dayInfo[date] = QString("%1    ·    %2  ↑ %3   ↓ %4      ·      %5  ↑ %6   ↓ %7    (%8%)")
        .arg(QLocale().toString(date,"ddd d MMM"),local("Sun","Zon"),sunrise,sunset,
             local("Moon","Maan"),moonrise,moonset,QString::number(disk));
}

QList<int> ForecastView::orderedRows(bool visibleOnly) const
{
    QList<int> rows;
    auto *header = grid->verticalHeader();
    for (int i=0; i<Count; ++i) {
        const int row = header->logicalIndex(i);
        if (!visibleOnly || !grid->isRowHidden(row)) rows.append(row);
    }
    return rows;
}

void ForecastView::setupProfiles(QMenu *menu)
{
    profiles["personal"] = {Wind,Direction,Gust,Beaufort,Height,Period,Pressure,Temperature,Rain};
    profiles["sailing"] = {Wind,Direction,Gust,Beaufort,Height,WaveDir,Period,Current,CurrentDir,Pressure,Rain};
    profiles["sea"] = {Height,WaveDir,Period,MaxHeight,SeaHeight,SeaPeriod,SeaDir,
                       SwellHeight,SwellPeriod,SwellDir,Current,CurrentDir,Water};
    profiles["weather"] = {Temperature,Minimum,Maximum,Clouds,Rain,Humidity,Dew,Wind,Direction,Gust,Pressure};

    const auto selected = Util::getSetting("forecast/profile","personal").toString();
    const auto first = menu->actions().first();
    auto *group = new QActionGroup(menu);
    menu->insertSection(first,local("Profile","Profiel"));
    auto add = [&](QString id,QString name){
        auto *action = new QAction(name,group);
        action->setObjectName("profile_"+id);
        action->setCheckable(true);
        action->setChecked(id == (profiles.contains(selected) ? selected : QString("personal")));
        menu->insertAction(first,action);
        connect(action,&QAction::triggered,this,[this,id]{ applyProfile(id); });
    };
    add("personal",local("Personal","Persoonlijk"));
    add("sailing",local("Sailing","Zeilen"));
    add("sea",local("Sea","Zee"));
    add("weather",local("General","Algemeen"));
    auto *reset = new QAction(local("Reset this profile","Dit profiel herstellen"),menu);
    menu->insertAction(first,reset);
    connect(reset,&QAction::triggered,this,[this]{
        if (QMessageBox::question(this,local("Reset profile","Profiel herstellen"),
            local("Restore the default rows and order for this profile?",
                  "De standaardrijen en volgorde van dit profiel herstellen?")) == QMessageBox::Yes)
            applyProfile(profile,true);
    });
    menu->insertSection(first,local("Visible rows","Zichtbare rijen"));
    connect(grid->verticalHeader(),&QHeaderView::sectionMoved,this,[this]{ saveProfile(); });
    applyProfile(profiles.contains(selected) ? selected : QString("personal"));
}

void ForecastView::applyProfile(const QString &id, bool reset)
{
    switchingProfile = true;
    profile = id;
    const auto prefix = "forecast/profiles/"+id+"/";
    QList<int> visible, order;
    auto read = [&](QString key, QList<int> &rows){
        const auto saved = Util::getSetting(prefix+key,QStringList()).toStringList();
        for (const auto &entry : saved) {
            bool ok;
            const int r = entry.toInt(&ok);
            if (ok && r >= 0 && r < Count && !rows.contains(r)) rows.append(r);
        }
    };
    if (!reset) {
        read("visible",visible);
        read("order",order);
        // Import the original visibility choices only on first use.
        if (id == "personal" && visible.isEmpty()) {
            for (int r=0; r<Count; ++r)
                if (Util::getSetting(QString("forecast/row%1").arg(r),r<Current).toBool())
                    visible.append(r);
        }
    }
    if (visible.isEmpty()) visible = profiles.value(id);
    if (order.isEmpty() && id != "personal") order = profiles.value(id);
    for (int r=0; r<Count; ++r)
        if (!order.contains(r)) order.append(r);

    auto *header = grid->verticalHeader();
    grid->setUpdatesEnabled(false);
    for (int i=0; i<Count; ++i) {
        const int r = order[i];
        header->moveSection(header->visualIndex(r),i);
        QSignalBlocker blocker(rowActions[r]);
        rowActions[r]->setChecked(visible.contains(r));
        grid->setRowHidden(r,!visible.contains(r));
    }
    grid->verticalScrollBar()->setValue(0);
    grid->setUpdatesEnabled(true);
    switchingProfile = false;
    Util::setSetting("forecast/profile",id);
    if (reset) saveProfile();
    chart->update();
}

void ForecastView::saveProfile()
{
    if (switchingProfile || profile.isEmpty()) return;
    const auto prefix = "forecast/profiles/"+profile+"/";
    QStringList order,visible;
    for (int r : orderedRows(false)) {
        order.append(QString::number(r));
        if (!grid->isRowHidden(r)) visible.append(QString::number(r));
    }
    Util::setSetting(prefix+"order",order,false);
    Util::setSetting(prefix+"visible",visible);
}
