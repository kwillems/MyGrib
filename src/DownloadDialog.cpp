#include "DownloadDialog.h"
#include "DownloadCatalog.h"
#include "DownloadMap.h"
#include "GribTools.h"
#include "DwdWind.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

using namespace Downloads;

QString DownloadDialog::text(const char *dutch, const char *english) const
{
    return QString::fromUtf8(nl ? dutch : english);
}

DownloadDialog::DownloadDialog(QWidget *parent, const GisReader &cities, QRectF viewport,
                               QRectF selection, QRectF grib)
    : QDialog(parent), cities(cities), nl(QLocale().language()==QLocale::Dutch),
      dark(Util::getSetting("showDarkSkin",false).toBool())
{
    setObjectName("downloads");
    setWindowTitle(text("GRIB-bestanden downloaden","Download GRIB files"));
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0,0,0,0);
    outer->setSpacing(0);
    auto *body = new QHBoxLayout;
    body->setSpacing(0);
    outer->addLayout(body,1);
    auto *side = new QWidget;
    side->setObjectName("catalog");
    side->setFixedWidth(212);
    body->addWidget(side);
    auto *left = new QVBoxLayout(side);
    left->setContentsMargins(12,14,12,14);
    left->setSpacing(7);
    auto *right = new QVBoxLayout;
    right->setContentsMargins(16,14,16,14);
    right->setSpacing(9);
    body->addLayout(right,1);

    filter = new QComboBox;
    filter->setObjectName("modelFilter");
    filter->addItems({text("Alle modellen","All models"),text("Voor dit gebied","For this area"),text("Favorieten","Favorites")});
    left->addWidget(filter);
    auto *regional = new QLabel(text("Regionaal","Regional"));
    regional->setObjectName("section");
    left->addWidget(regional);
    for (int i=0;i<2;++i) {
        auto *row = new QHBoxLayout;
        row->setSpacing(2);
        left->addLayout(row);
        const QString name = i ? "ICON-D2" : "HARMONIE";
        model[i] = new QPushButton(name);
        model[i]->setObjectName(name);
        model[i]->setCheckable(true);
        model[i]->setProperty("model",true);
        row->addWidget(model[i],1);
        star[i] = new QPushButton;
        star[i]->setObjectName("star"+name);
        star[i]->setAccessibleName(text("Favoriet ","Favorite ")+name);
        star[i]->setToolTip(text("Favoriet aan of uit","Toggle favorite"));
        star[i]->setCheckable(true);
        star[i]->setChecked(Util::getSetting("downloads/star"+name,true).toBool());
        star[i]->setFixedWidth(32);
        row->addWidget(star[i]);
        connect(star[i],&QPushButton::clicked,this,[this,name](bool on) {
            Util::setSetting("downloads/star"+name,on);
            updateModels();
        });
        connect(model[i],&QPushButton::clicked,this,[this,i] {
            icon = i==1;
            updateModels();
        });
    }
    auto *other = new QLabel(text("Andere bronnen","Other sources"));
    other->setObjectName("section");
    left->addWidget(other);
    auto *advanced = new QPushButton("OpenGribs…");
    auto *mail = new QPushButton("GFS · Saildocs…");
    advanced->setToolTip(text("Weer- en golfmodellen voor je gebied","Weather and wave models for your area"));
    mail->setToolTip(text("GFS per e-mail aanvragen","Request GFS by email"));
    left->addWidget(advanced);
    left->addWidget(mail);
    connect(advanced,&QPushButton::clicked,this,[this]{ done(OpenGribs); });
    connect(mail,&QPushButton::clicked,this,[this]{
        if (GribTools::saildocs(current.left(),current.top(),current.right(),current.bottom()).isEmpty()) {
            QMessageBox::information(this,"Saildocs",text("Kies een gebied van maximaal 180° breed, binnen de datumgrens.",
                                                          "Choose an area at most 180° wide that does not cross the date line."));
            return;
        }
        done(Saildocs);
    });

    auto *savedHeading = new QLabel(text("Bewaarde gebieden","Saved areas"));
    savedHeading->setObjectName("section");
    left->addWidget(savedHeading);
    bookmarks = new QListWidget;
    bookmarks->setObjectName("savedAreas");
    left->addWidget(bookmarks,1);
    remove = new QPushButton(text("Uit lijst halen","Remove from list"));
    left->addWidget(remove);
    const auto stored = Util::getSetting("downloads/areas",QVariantMap{}).toMap();
    for (auto it=stored.cbegin();it!=stored.cend();++it)
        if (valid(it.value().toRectF())) saved.insert(it.key(),it.value().toRectF());
    updateBookmarks(false);
    connect(bookmarks,&QListWidget::currentTextChanged,this,[this](const QString &name){
        remove->setEnabled(saved.contains(name));
        if (saved.contains(name)) selectArea(name,saved.value(name));
    });
    connect(remove,&QPushButton::clicked,this,[this]{
        if (auto *item = bookmarks->currentItem()) saved.remove(item->text());
        updateBookmarks();
    });

    auto *bar = new QHBoxLayout;
    right->addLayout(bar);
    bar->addWidget(new QLabel(text("Gebied","Area")));
    areas = new QComboBox;
    areas->setObjectName("downloadArea");
    areas->setMinimumContentsLength(12);
    areas->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    if (valid(viewport)) areas->addItem(text("Huidig kaartbeeld","Current view"),viewport);
    if (valid(selection)) areas->addItem(text("Kaartselectie","Map selection"),selection);
    if (valid(grib)) areas->addItem(text("Geopend GRIB-bestand","Open GRIB file"),grib);
    if (!areas->count()) areas->addItem(text("Wereld","World"),bounds(-180,-85,180,85));
    areas->addItem(text("Coördinaten…","Coordinates…"));
    bar->addWidget(areas,1);
    auto *find = new QPushButton(text("Zoek plaats…","Find place…"));
    find->setObjectName("findPlace");
    bar->addWidget(find);
    draw = new QPushButton(text("Teken gebied","Draw area"));
    draw->setObjectName("drawArea");
    draw->setCheckable(true);
    bar->addWidget(draw);
    auto *keep = new QPushButton(text("Bewaar…","Save area…"));
    bar->addWidget(keep);
    theme = new QPushButton;
    theme->setObjectName("downloadTheme");
    theme->setFixedWidth(36);
    bar->addWidget(theme);
    connect(theme,&QPushButton::clicked,this,[this]{ dark=!dark; updateTheme(); });
    connect(find,&QPushButton::clicked,this,&DownloadDialog::search);
    connect(keep,&QPushButton::clicked,this,&DownloadDialog::bookmark);
    connect(areas,&QComboBox::activated,this,[this](int i) {
        if (!areas->itemData(i).isValid()) {
            areas->setCurrentIndex(areas->findData(current));
            coordinates();
        } else selectArea(areas->itemText(i),areas->itemData(i).toRectF());
    });
    map = new DownloadMap(cities,this);
    right->addWidget(map,1);
    map->selected = [this](QRectF r){ selectArea(text("Getekend gebied","Drawn area"),r); };
    connect(draw,&QPushButton::toggled,this,[this](bool on){
        map->setDrawing(on);
        updateDetails();
    });
    auto *tools = new QHBoxLayout;
    right->addLayout(tools);
    for (int i : {1,-1}) {
        auto *button = new QPushButton(i==1 ? "+" : "−");
        button->setFixedWidth(33);
        tools->addWidget(button);
        connect(button,&QPushButton::clicked,this,[this,i]{ map->zoom(i==1 ? 1.6 : .625); });
    }
    legend = new QLabel;
    tools->addWidget(legend,1);
    auto *fit = new QPushButton(text("Overzicht","Fit area"));
    tools->addWidget(fit);
    connect(fit,&QPushButton::clicked,map,&DownloadMap::fit);

    auto *titles = new QHBoxLayout;
    right->addLayout(titles);
    heading = new QLabel;
    heading->setObjectName("modelName");
    titles->addWidget(heading,1);
    status = new QLabel;
    status->setObjectName("coverage");
    titles->addWidget(status);
    source = new QLabel;
    source->setOpenExternalLinks(true);
    source->setWordWrap(true);
    right->addWidget(source);
    auto *params = new QGridLayout;
    right->addLayout(params);
    regionLabel = new QLabel(text("Vaste regio","Fixed region"));
    fieldLabel = new QLabel(text("Gegevens","Data"));
    region = new QComboBox;
    region->setObjectName("eurosRegion");
    for (const auto &r : eurosRegions()) region->addItem(nl ? r.nl : r.en,r.suffix);
    region->setCurrentIndex(qMax(0,region->findData(Util::getSetting("eurosArea","_ijmg"))));
    fields = new QComboBox;
    fields->setObjectName("eurosFields");
    fields->addItems({text("Alle gegevens","All data"),text("Alleen wind","Wind only")});
    fields->setCurrentIndex(Util::getSetting("downloads/windOnly",false).toBool()?1:0);
    params->addWidget(regionLabel,0,0);
    params->addWidget(fieldLabel,0,2,1,2);
    params->addWidget(region,1,0,1,2);
    params->addWidget(fields,1,2,1,2);
    iconSource = new QComboBox;
    iconSource->setObjectName("iconSource");
    if (DwdWind::available())
        iconSource->addItem("DWD",true);
    iconSource->addItem("OpenSkiron",false);
    params->addWidget(iconSource,1,0);
    setupDwdOptions(params);
    connect(iconSource,&QComboBox::currentIndexChanged,this,&DownloadDialog::updateDetails);
    hint = new QLabel;
    hint->setWordWrap(true);
    hint->setMinimumHeight(40);
    right->addWidget(hint);
    use = new QPushButton(text("Gebruik bestandsgebied","Use file area"));
    use->setObjectName("useFileArea");
    titles->addWidget(use);
    connect(use,&QPushButton::clicked,this,[this]{
        if (icon) selectArea(text("Nederland","Netherlands"),iconNL);
        else selectArea(region->currentText(),eurosRegions()[region->currentIndex()].box);
    });
    connect(region,&QComboBox::currentIndexChanged,this,&DownloadDialog::updateDetails);
    connect(fields,&QComboBox::currentIndexChanged,this,&DownloadDialog::updateDetails);
    connect(filter,&QComboBox::currentIndexChanged,this,&DownloadDialog::updateModels);

    auto *footer = new QWidget;
    footer->setObjectName("footer");
    outer->addWidget(footer);
    auto *actions = new QHBoxLayout(footer);
    actions->setContentsMargins(15,12,15,12);
    open = new QCheckBox(text("Open na downloaden","Open after download"));
    open->setChecked(Util::getSetting("downloads/open",true).toBool());
    actions->addWidget(open);
    actions->addStretch();
    estimate = new QLabel;
    estimate->setObjectName("downloadEstimate");
    actions->addWidget(estimate);
    auto *cancel = new QPushButton(text("Annuleren","Cancel"));
    actions->addWidget(cancel);
    download = new QPushButton(text("Downloaden","Download"));
    download->setObjectName("downloadNow");
    actions->addWidget(download);
    connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
    connect(download,&QPushButton::clicked,this,&DownloadDialog::submit);
    for (auto *button : findChildren<QPushButton *>()) button->setAutoDefault(false);
    icon = Util::getSetting("downloads/icon",false).toBool();
    const int first = valid(viewport) && valid(selection) ? 1 : 0;
    selectArea(areas->itemText(first),areas->itemData(first).toRectF());
    updateTheme();
    resize(828,594);
}

void DownloadDialog::setupDwdOptions(QGridLayout *params)
{
    auto combo = [&](int col, QString title, QString name) {
        auto *label = new QLabel(title);
        auto *box = new QComboBox;
        box->setObjectName(name);
        label->setBuddy(box);
        params->addWidget(label,0,col);
        params->addWidget(box,1,col);
        dwdControls << label << box;
        return box;
    };
    profile = combo(1,text("Profiel","Profile"),"dwdProfile");
    profile->setPlaceholderText(text("Aangepast","Custom"));
    profile->addItem("Compact",DwdWind::Compact);
    profile->addItem(text("Zeilen","Sailing"),DwdWind::Sailing);
    profile->addItem(text("Uitgebreid","Extended"),DwdWind::Extended);
    hours = combo(2,text("Duur","Duration"),"dwdHours");
    for (int h : {12,24,36,48})
        hours->addItem(QString::number(h)+text(" uur"," hours"),h);
    interval = combo(3,text("Interval","Interval"),"dwdInterval");
    interval->addItem(text("Ieder uur","Hourly"),1);
    interval->addItem(text("Elke 3 uur","Every 3 hours"),3);
    const DwdWind::Options defaults;
    hours->setCurrentIndex(hours->findData(defaults.hours));
    interval->setCurrentIndex(interval->findData(defaults.interval));
    profile->setCurrentIndex(profile->findData(defaults.fields));
    auto *options = new QWidget;
    auto *grid = new QGridLayout(options);
    grid->setContentsMargins(0,4,0,0);
    params->addWidget(options,2,0,1,4);
    dwdControls << options;
    auto add = [&](int field, QString label, int row, int column) {
        auto *box = new QCheckBox(label);
        box->setObjectName("dwdField"+QString::number(field));
        box->setChecked(defaults.fields & field);
        variables.insert(field,box);
        grid->addWidget(box,row,column);
        connect(box,&QCheckBox::toggled,this,[this] {
            const QSignalBlocker block(profile);
            profile->setCurrentIndex(profile->findData(dwdOptions().fields));
            updateDetails();
        });
    };
    add(DwdWind::Wind,text("Wind (10 m)","Wind (10 m)"),0,0);
    add(DwdWind::Gust,text("Windstoten","Gusts"),0,1);
    add(DwdWind::Pressure,text("Luchtdruk","Pressure"),0,2);
    add(DwdWind::Temperature,text("Temperatuur","Temperature"),0,3);
    add(DwdWind::Rain,text("Neerslag","Precipitation"),1,0);
    add(DwdWind::Cloud,text("Bewolking","Cloud cover"),1,1);
    add(DwdWind::DewPoint,text("Dauwpunt","Dew point"),1,2);
    add(DwdWind::Humidity,text("Luchtvochtigheid","Humidity"),1,3);
    add(DwdWind::Cape,"CAPE",2,0);
    add(DwdWind::Reflectivity,text("Radarsimulatie","Simulated radar"),2,1);
    connect(profile,&QComboBox::currentIndexChanged,this,[this](int i) {
        if (i<0) return;
        for (auto it=variables.cbegin();it!=variables.cend();++it) {
            const QSignalBlocker block(it.value());
            it.value()->setChecked(profile->itemData(i).toInt() & it.key());
        }
        updateDetails();
    });
    connect(hours,&QComboBox::currentIndexChanged,this,&DownloadDialog::updateDetails);
    connect(interval,&QComboBox::currentIndexChanged,this,&DownloadDialog::updateDetails);
}

DwdWind::Options DownloadDialog::dwdOptions() const
{
    int selected = 0;
    for (auto it=variables.cbegin();it!=variables.cend();++it)
        if (it.value()->isChecked()) selected |= it.key();
    return {selected,hours->currentData().toInt(),interval->currentData().toInt()};
}

void DownloadDialog::selectArea(const QString &name, const QRectF &box)
{
    if (!valid(box)) return;
    if (bookmarks->currentItem() && saved.value(bookmarks->currentItem()->text())!=box)
        bookmarks->setCurrentRow(-1);
    current = box;
    if (areas->itemData(0,Qt::UserRole+1).toBool()) areas->removeItem(0);
    int index = areas->findData(box);
    if (index<0) {
        areas->insertItem(0,name,box);
        areas->setItemData(0,true,Qt::UserRole+1);
        index = 0;
    }
    areas->setCurrentIndex(index);
    const int best = bestRegion(box);
    if (best>=0) {
        const QSignalBlocker block(region);
        region->setCurrentIndex(best);
    }
    draw->setChecked(false);
    updateModels();
}

void DownloadDialog::updateModels()
{
    const bool match[] = {bestRegion(current)>=0, coverage(current,iconNL)==Coverage::Full};
    for (int i=0;i<2;++i) {
        bool favorite = star[i]->isChecked();
        star[i]->setText(favorite ? "★" : "☆");
        bool visible = filter->currentIndex()==0 || (filter->currentIndex()==1 ? match[i] : favorite);
        model[i]->setVisible(visible);
        star[i]->setVisible(visible);
    }
    if (model[icon]->isHidden() && !model[!icon]->isHidden()) icon = !icon;
    model[0]->setChecked(!icon);
    model[1]->setChecked(icon);
    updateDetails();
}

void DownloadDialog::updateDetails()
{
    const auto pack = package();
    const auto file = icon ? iconNL : eurosRegions()[pack.region].box;
    const auto coverageType = coverage(current,file);
    const bool empty = model[0]->isHidden() && model[1]->isHidden();
    region->setVisible(!empty && !icon);
    fields->setVisible(!empty && !icon);
    regionLabel->setText(icon ? text("Bron","Source") : text("Vaste regio","Fixed region"));
    regionLabel->setVisible(!empty);
    iconSource->setVisible(!empty && icon);
    for (auto *control : dwdControls) control->setVisible(!empty && pack.dwd);
    fieldLabel->setVisible(!empty && !icon);
    use->setVisible(!empty);
    map->showArea(current,empty ? QRectF() : file);
    const QString blue = dark ? "#72c2ff" : "#005bd6";
    const QString green = dark ? "#68e6cf" : "#007361";
    QString key = "<b style='color:"+blue+"'>━━</b> "+text("Vaargebied","Sailing area");
    if (coverageType!=Coverage::None && !empty)
        key += " &nbsp; <b style='color:"+green+"'>╍╍</b> "+text("Bestandsgrens","File boundary");
    legend->setText(draw->isChecked() ? text("Sleep van hoek naar hoek.","Drag from corner to corner.") : key);
    heading->setText(icon ? "ICON-D2" : "HARMONIE");
    status->setStyleSheet("font-weight:600;color:"+ (coverageType==Coverage::Full ? green :
                           QString(dark ? "#ffca77" : "#954800")));
    status->setText(coverageType==Coverage::Full ? text("✓ Volledige dekking","✓ Full coverage") :
                    coverageType==Coverage::Partial ? text("Deels gedekt","Partial coverage") :
                    text("Buiten gebied","No coverage"));
    const auto link = [&blue](const QString &url, const QString &label) {
        return "<a style='color:"+blue+"' href='"+url+"'>"+label+"</a>";
    };
    source->setText(pack.dwd ?
        link("https://opendata.dwd.de/weather/nwp/v1/m/icon-d2/", "Deutscher Wetterdienst")+
        text(" · Nieuwste volledige modelrun · Nederland en omgeving"," · Latest complete run · Netherlands and surroundings") :
        icon ?
        "DWD · "+link("https://openskiron.org/","OpenSkiron")+" · "+
        link("https://github.com/chartcatalogs/gribcatalog","chartcatalogs/gribcatalog")+" (CC BY)" :
        "KNMI (CC BY 4.0) · "+link("https://www.euroszeilen.utwente.nl/weer/grib/","Euros Zeilen")+" · "+
        text("2 km · 60 uur · per uur","2 km · 60 hours · hourly"));
    estimate->setText(!icon && pack.region==0 ? (pack.wind ? text("ca. 1,8 MB","≈ 1.8 MB") :
                                                  text("ca. 4,3 MB","≈ 4.3 MB")) : "");
    if (pack.dwd && pack.options.valid())
        estimate->setText(text("Download ca. %1 MB","Download ≈ %1 MB").arg(pack.options.estimatedMB()));
    download->setEnabled(!empty && coverageType==Coverage::Full && !draw->isChecked() &&
                         (!pack.dwd || pack.options.valid()));
    if (empty) {
        heading->setText(text("Geen passende modellen","No matching models"));
        source->clear();
        status->clear();
        estimate->clear();
        hint->setText(text("Kies Alle modellen of gebruik een andere bron.","Choose All models or use another source."));
    } else if (coverageType!=Coverage::Full) {
        QString name = icon ? text("Nederland","Netherlands") : region->currentText();
        hint->setText(name + text(" dekt je vaargebied niet volledig. Pas het gebied aan, kies het bestandsgebied of gebruik een andere bron.",
                                    " does not cover the whole area. Adjust the selection, use the file area or choose another source."));
    } else if (pack.dwd) {
        if (!pack.options.valid())
            hint->setText(text("Kies ten minste één gegeven.","Select at least one variable."));
        else if (pack.options.fields & DwdWind::Gust)
            hint->setText(text("Windstoten tonen het maximum van het voorafgaande uur, ook bij stappen van 3 uur. Op de starttijd ontbreekt die waarde.",
                               "Gusts show the maximum for the preceding hour, even at 3-hour steps. No gust value is available at the start."));
        else
            hint->setText(text("De verwachting begint bij de modelstart. Je ontvangt het hele bestandsgebied op een rooster van 0,02°.",
                               "The forecast begins at the model start. You receive the entire file area on a 0.02° grid."));
    } else if (icon) {
        hint->setText(text("Vaste regio Nederland met EWAM-golven. Experimenteel. MyGrib controleert de modelrun vóór de download.",
                           "Fixed Netherlands region with EWAM waves. Experimental. MyGrib checks the run before downloading."));
    } else {
        hint->setText((pack.wind ? text("Wind en windstoten.","Wind and gusts.") :
            text("Wind, windstoten, luchtdruk, temperatuur, luchtvochtigheid en neerslag.",
                 "Wind, gusts, pressure, temperature, humidity and precipitation."))+
            text(" Je ontvangt de hele regio."," You receive the entire region."));
    }
}

void DownloadDialog::updateTheme()
{
    theme->setText(dark ? "☀" : "☾");
    theme->setToolTip(text("Wissel licht en donker","Toggle light and dark"));
    setStyleSheet(QStringLiteral(
        "QDialog#downloads,QDialog#downloads QWidget {color:%1;font-size:14px;}"
        "QDialog#downloads,QDialog#downloads QDialog,QLineEdit,QDoubleSpinBox {background:%2;}"
        "QWidget#catalog,QWidget#footer {background:%3;}"
        "QWidget#catalog {border-right:1px solid %4;} QWidget#footer {border-top:1px solid %4;}"
        "QLabel {background:transparent;padding:0;border:none;}"
        "QDialog#downloads QLabel#section {font-size:13px;font-weight:600;padding-top:10px;}"
        "QDialog#downloads QLabel#modelName {font-size:19px;font-weight:600;}"
        "QListWidget {background:transparent;border:none;} QListWidget::item {padding:7px;}"
        "QListWidget::item:selected {background:%5;color:%1;}"
        "QPushButton,QComboBox {background:%2;padding:6px;border:1px solid %4;border-radius:6px;min-height:19px;}"
        "QComboBox QAbstractItemView {background:%2;color:%1;selection-background-color:%5;}"
        "QPushButton[model=true] {text-align:left;font-weight:600;padding:10px;}"
        "QPushButton[model=true], QPushButton[objectName^=star] {background:transparent;border:none;}"
        "QPushButton:checked,QPushButton:hover {background:%5;}"
        "QPushButton[model=true]:checked {background:%5;border-left:3px solid %6;}"
        "QDialog#downloads QPushButton[objectName^=star] {font-size:20px;padding:2px;}"
        "QDialog#downloads QPushButton[objectName^=star]:checked {color:%7;}"
        "QDialog#downloads QPushButton#downloadNow {background:#006ad5;color:white;padding:7px 18px;font-weight:600;}"
        "QDialog#downloads QPushButton:disabled,QDialog#downloads QPushButton#downloadNow:disabled {background:%3;color:%8;border:1px solid %4;}"
        "QDialog#downloads QPushButton#downloadTheme {font-size:18px;padding:2px;}"
        "QPushButton:focus,QComboBox:focus {border:1px solid %6;}")
        .arg(dark?"#edf6ff":"#102f52",dark?"#14263a":"#f8fbff",dark?"#1a3149":"#eaf4fe",
             dark?"#506d88":"#b9cfe5",dark?"#224f79":"#d5eaff",dark?"#80c4ff":"#0065cc",
             dark?"#ffd067":"#a66506",dark?"#9aaebe":"#63768a"));
    map->setDark(dark);
    updateDetails();
}

void DownloadDialog::bookmark()
{
    bool ok;
    auto name = QInputDialog::getText(this,text("Bewaar gebied","Save area"),text("Naam","Name"),
                                      QLineEdit::Normal,areas->currentText(),&ok).trimmed();
    if (!ok || name.isEmpty()) return;
    if (saved.contains(name) && QMessageBox::question(this,name,text("Dit gebied vervangen?","Replace this area?"),
        QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
    saved[name] = current;
    updateBookmarks();
}

void DownloadDialog::updateBookmarks(bool store)
{
    const QSignalBlocker block(bookmarks);
    bookmarks->clear();
    QVariantMap stored;
    for (auto it=saved.cbegin();it!=saved.cend();++it) {
        bookmarks->addItem(it.key());
        stored.insert(it.key(),it.value());
    }
    remove->setEnabled(false);
    if (store) Util::setSetting("downloads/areas",stored);
}

void DownloadDialog::coordinates()
{
    QDialog form(this);
    form.setWindowTitle(text("Coördinaten in graden","Coordinates in degrees"));
    auto *layout = new QFormLayout(&form);
    auto field = [&](QString label, double limit, double value) {
        auto *spin = new QDoubleSpinBox;
        spin->setDecimals(4);
        spin->setRange(-limit,limit);
        spin->setValue(value);
        layout->addRow(label,spin);
        return spin;
    };
    auto *n = field(text("Noord","North"),90,current.bottom());
    auto *s = field(text("Zuid","South"),90,current.top());
    auto *w = field("West",180,current.left());
    auto *e = field(text("Oost","East"),180,current.right());
    layout->addRow(new QLabel(text("West en zuid zijn negatief.","West and south are negative.")));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    layout->addRow(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&form,[&]{
        const auto box = bounds(w->value(),s->value(),e->value(),n->value());
        if (!valid(box)) {
            QMessageBox::information(&form,form.windowTitle(),text("Controleer de volgorde. Splits een gebied dat de datumgrens kruist.",
                "Check the order. Split areas that cross the date line."));
            return;
        }
        selectArea(text("Coördinaten","Coordinates"),box);
        form.accept();
    });
    connect(buttons,&QDialogButtonBox::rejected,&form,&QDialog::reject);
    form.exec();
}

void DownloadDialog::search()
{
    QDialog form(this);
    form.setWindowTitle(text("Zoek een plaats","Find a place"));
    auto *layout = new QVBoxLayout(&form);
    auto *query = new QLineEdit;
    query->setPlaceholderText(text("Plaatsnaam, bijv. New York","City, e.g. New York"));
    layout->addWidget(query);
    auto *results = new QListWidget;
    layout->addWidget(results);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    connect(query,&QLineEdit::textChanged,&form,[&](QString term) {
        results->clear();
        term = term.trimmed();
        QList<const GisCity *> hits;
        if (term.size()>=2) {
            for (auto *city : cities.cities())
                if (city->name.startsWith(term,Qt::CaseInsensitive)) hits.append(city);
        }
        std::sort(hits.begin(),hits.end(),[](auto *a, auto *b){return a->population>b->population;});
        for (auto *city : hits.mid(0,80)) {
            auto *item = new QListWidgetItem(city->name+" ("+city->country+")",results);
            item->setData(Qt::UserRole,bounds(qMax(-180.,city->x-.5),qMax(-90.,city->y-.3),
                                              qMin(180.,city->x+.5),qMin(90.,city->y+.3)));
        }
        results->setCurrentRow(0);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(results->count()>0);
    });
    connect(buttons,&QDialogButtonBox::accepted,&form,&QDialog::accept);
    connect(results,&QListWidget::itemActivated,&form,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&form,&QDialog::reject);
    form.resize(365,340);
    if (form.exec()==Accepted && results->currentItem()) {
        auto *item = results->currentItem();
        selectArea(item->text(),item->data(Qt::UserRole).toRectF());
    }
}

Package DownloadDialog::package() const
{
    return {icon, region->currentIndex(), fields->currentIndex()==1, icon && iconSource->currentData().toBool(), dwdOptions()};
}

bool DownloadDialog::openAfter() const { return open->isChecked(); }

void DownloadDialog::submit()
{
    Util::setSetting("downloads/open",openAfter());
    Util::setSetting("downloads/icon",icon);
    Util::setSetting("downloads/windOnly",package().wind);
    if (!icon) Util::setSetting("eurosArea",region->currentData());
    accept();
}
