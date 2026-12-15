#include "ForecastView.h"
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

namespace {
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
        p->setPen(Qt::white);
        auto font = option.font;
        font.setWeight(QFont::DemiBold);
        p->setFont(font);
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
    labels = {"Wind · kn", local("Direction · °","Windrichting · °"), local("Gusts · kn","Windstoten · kn"),
              "Beaufort · Bft", local("Wave height · m","Golfhoogte · m"), local("Wave period · s","Golfperiode · s"),
              local("Pressure · hPa","Luchtdruk · hPa"), local("Temperature · °C","Temperatuur · °C"),
              local("Rain · mm/h","Neerslag · mm/h")};
    for (auto *point : points) {
        Sample s;
        s.utc = QDateTime::fromSecsSinceEpoch(point->date, Qt::UTC);
        std::fill_n(s.values, Count, NAN);
        float speed, direction;
        constexpr double knots = 3600. / 1852.;
        if (point->getWindValues(Altitude(LV_ABOV_GND,10), &speed, &direction) && GribDataIsDef(speed)) {
            s.values[Wind] = speed * knots;
            s.values[Beaufort] = Util::msToBeaufort(speed);
            if (speed > 0 && GribDataIsDef(direction)) s.values[Direction] = direction;
        }
        if (point->hasGUSTsfc()) s.values[Gust] = point->GUSTsfc * knots;
        if (GribDataIsDef(point->wave_sig_ht)) s.values[Height] = point->wave_sig_ht;
        if (GribDataIsDef(point->wave_per)) s.values[Period] = point->wave_per;
        if (point->hasPressureMSL()) s.values[Pressure] = point->pressureMSL / 100.;
        if (point->hasTemp()) s.values[Temperature] = point->temp - 273.15;
        if (point->hasRain()) s.values[Rain] = point->rain;
        samples.append(s);
    }
    setObjectName("forecast");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(R"(
        #forecast, #forecast QWidget {background:transparent;color:#edf5ff;}
        #forecast QPushButton, #forecast QComboBox {background:rgba(255,255,255,12);border:1px solid #8392a5;border-radius:6px;padding:6px 12px;}
        #forecast QPushButton:hover {background:#33557c;}
        #forecast QHeaderView::section {background:rgba(20,33,48,105);color:#e3efff;border:0;padding:6px;}
        #forecast QHeaderView::section:checked {background:#006ee8;}
        #forecast QTableCornerButton::section {background:#142131;border:0;}
        #forecast QTableWidget {selection-background-color:transparent;gridline-color:rgba(203,225,249,75);border:0;}
        #forecast QMenu, #forecast QDialog, #forecast QComboBox QAbstractItemView {background:#172536;}
        #forecast QMenu::item:selected {background:#2467af;}
    )");
    auto *layout = new QVBoxLayout(this);
    auto *bar = new QHBoxLayout;
    layout->addLayout(bar);
    bar->addWidget(new QLabel("UTC"));
    follow = new QCheckBox(local("Follow timeline","Volg tijdlijn"));
    follow->setChecked(true);
    bar->addWidget(follow);
    bar->addStretch();
    series = new QComboBox;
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
    grid->verticalHeader()->setHighlightSections(false);
    grid->verticalHeader()->setSectionsClickable(true);
    grid->verticalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    grid->verticalHeader()->setDefaultSectionSize(34);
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
    chart->setMinimumHeight(120);
    chart->installEventFilter(this);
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
        auto *action = menu->addAction(labels[r]);
        action->setCheckable(true);
        const auto key = QString("forecast/row%1").arg(r);
        action->setChecked(Util::getSetting(key,true).toBool());
        grid->setRowHidden(r,!action->isChecked());
        connect(action,&QAction::toggled,this,[this,r,key,action](bool on){
            if (!on && grid->verticalHeader()->hiddenSectionCount() == Count-1) {
                action->setChecked(true);
                return;
            }
            grid->setRowHidden(r,!on);
            Util::setSetting(key,on);
            chart->update();
        });
        if (r != Direction && r != Gust)
            series->addItem(r == Wind ? "Wind + " + labels[Gust] : labels[r],r);
    }
    for (int c = 0; c < samples.size(); ++c) {
        const auto date = samples[c].utc;
        const QLocale locale;
        grid->setHorizontalHeaderItem(c,new QTableWidgetItem(locale.toString(date,"ddd d MMM\nHH:mm")));
        for (int r = 0; r < Count; ++r) {
            auto *item = new QTableWidgetItem;
            item->setTextAlignment(Qt::AlignCenter);
            grid->setItem(r,c,item);
        }
    }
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
        series->setCurrentIndex(qMax(0,series->findData(r)));
    });
    connect(grid,&QTableWidget::currentCellChanged,this,[this](int,int c){
        if (c < 0) return;
        const auto dt = samples[c].utc;
        timestamp->setText(QLocale().toString(dt,"dd MMM yyyy   HH:mm 'UTC'"));
        chart->update();
        if (follow->isChecked() && !syncing) emit dateRequested(dt.toSecsSinceEpoch());
    });
    connect(follow,&QCheckBox::toggled,this,[this](bool on){
        if (on && grid->currentColumn() >= 0)
            emit dateRequested(samples[grid->currentColumn()].utc.toSecsSinceEpoch());
    });
    refresh();
    if (!samples.empty()) grid->selectColumn(0);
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
    return std::isfinite(v) ? QString::number(v,'f',r == Rain ? 2 : (r == Direction || r == Beaufort ? 0 : 1)) : QString();
}

void ForecastView::refresh()
{
    limits->setText(QString("▲ %1 ≥ %2 kn     ▲ %3 ≥ %4 m").arg(labels[Gust].section(" ·",0,0))
        .arg(gustLimit).arg(labels[Height].section(" ·",0,0)).arg(waveLimit));
    for (int c=0; c<samples.size(); ++c) {
        for (int r=0; r<Count; ++r) {
            auto *item = grid->item(r,c);
            const auto v = samples[c].values[r];
            QString text = value(r,c);
            QColor color(12,23,36,r%2 ? 35 : 12);
            if (text.isEmpty()) text = "–";
            else if (r == Direction) {
                const QString arrows = "↓↙←↖↑↗→↘";
                text = arrows.mid((qRound(v/45)+8)%8,1) + "  " + text + "°";
            } else if (r == Wind || r == Gust || r == Height) {
                const double ratio = v / (r == Height ? waveLimit : gustLimit);
                color = QColor(ratio >= 1 ? "#bd4908" : ratio >= .8 ? "#996509" :
                               ratio >= .5 ? "#087653" : "#006978");
                color.setAlpha(215);
                if (ratio >= 1 && r != Wind) text.prepend("▲ ");
            }
            item->setText(text);
            item->setBackground(color);
            item->setForeground(Qt::white);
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
        spin->setRange(.1,250.);
        spin->setDecimals(1);
    }
    gust.setValue(gustLimit);
    wave.setValue(waveLimit);
    wave.setSingleStep(.1);
    form.addRow(labels[Gust],&gust);
    form.addRow(labels[Height],&wave);
    QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    form.addRow(&buttons);
    connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (dialog.exec() == QDialog::Accepted) {
        Util::setSetting("forecast/gustKn",gustLimit = gust.value());
        Util::setSetting("forecast/waveM",waveLimit = wave.value());
        refresh();
    }
}

bool ForecastView::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == chart && event->type() == QEvent::Paint) {
        QPainter p(chart);
        drawChart(p);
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
    p.fillRect(chart->rect(),QColor(8,18,30,45));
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
    const int left = grid->viewport()->x(), h = chart->height()-32;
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
        p.setPen(Qt::white);
        p.drawText(chart->rect(),Qt::AlignCenter,local("No data","Geen gegevens"));
        return;
    }
    if (high == low) { high += 1; low -= 1; }
    const auto x = [this,left](int c){ return left + grid->columnViewportPosition(c)+grid->columnWidth(c)/2; };
    for (int i=0; i<=2; ++i) {
        int y = 16+h*i/2;
        p.setPen(QColor("#344459"));
        p.drawLine(left,y,chart->width(),y);
        p.setPen(QColor("#bccce0"));
        p.drawText(left-60,y-10,52,20,Qt::AlignRight|Qt::AlignVCenter,QString::number(high-(high-low)*i/2,'f',1));
    }
    for (int r : rows) {
        p.setPen(QColor(r == Gust ? "#ffcc66" : "#51dbec"));
        p.drawText(8,chart->height()/2+(r==Gust ? 18 : -4),labels[r].section(" ·",0,0));
    }
    p.setClipRect(left,0,grid->viewport()->width(),chart->height());
    for (int r : rows) {
        QColor color(r == Gust ? "#ffcc66" : "#51dbec");
        p.setPen(QPen(color,2.4));
        p.setBrush(color);
        QPointF prev;
        bool connected = false;
        for (int c=0; c<samples.size(); ++c) {
            double v = samples[c].values[r];
            if (!std::isfinite(v)) { connected = false; continue; }
            QPointF pt(x(c),16+h*(high-v)/(high-low));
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
    auto path = QFileDialog::getSaveFileName(this,local("Export","Exporteer"),"XyGrib"+ext,"*"+ext);
    if (path.isEmpty()) return;
    if (!path.endsWith(ext,Qt::CaseInsensitive)) path += ext;
    if (!writeFile(path,pdf)) QMessageBox::warning(this,"XyGrib",local("Export failed","Export mislukt"));
}

bool ForecastView::writeFile(const QString &path, bool pdf) const
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    if (!pdf) {
        QTextStream out(&file);
        out << "UTC";
        for (int r=0; r<Count; ++r)
            if (!grid->isRowHidden(r)) out << ";" << labels[r];
        out << "\n";
        for (int c=0; c<samples.size(); ++c) {
            out << samples[c].utc.toString(Qt::ISODate);
            for (int r=0; r<Count; ++r)
                if (!grid->isRowHidden(r)) out << ";" << value(r,c);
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
        int colWidth = (writer.width()-210)/perPage;
        for (int start=0; start<samples.size(); start+=perPage) {
            if (start && !writer.newPage()) return false;
            p.setFont(QFont("Helvetica",14,QFont::Bold));
            p.drawText(10,38,"XyGrib   ·   "+location+"   ·   UTC");
            p.setFont(QFont("Helvetica",10));
            int y = 64;
            for (int r=-1; r<Count; ++r) {
                if (r>=0 && grid->isRowHidden(r)) continue;
                p.fillRect(0,y,writer.width(),46,QColor(r%2 ? "#e6eef7" : "#f6f9fc"));
                if (r>=0) p.drawText(10,y+28,labels[r]);
                for (int c=start; c<samples.size() && c<start+perPage; ++c) {
                    const QString text = r<0 ? samples[c].utc.toString("dd-MM-yyyy\nHH:mm") : grid->item(r,c)->text();
                    p.drawText(210+(c-start)*colWidth,y,colWidth,46,Qt::AlignCenter,text);
                }
                y += 46;
            }
            p.drawText(10,y+32,limits->text());
        }
        if (!p.end()) return false;
    }
    return file.commit();
}
