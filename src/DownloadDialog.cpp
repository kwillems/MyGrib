#include "Ewam.h"
#include "DownloadDialog.h"
#include "DownloadCatalog.h"
#include "DownloadMap.h"
#include "GribTools.h"
#include "DwdWind.h"
#include "OpenMeteo.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QScrollArea>
#include <QScreen>
#include <QButtonGroup>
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
    auto *header = new QHBoxLayout;
    header->setSpacing(4);
    header->setContentsMargins(18,12,18,12);
    outer->addLayout(header);
    auto *heading = new QLabel(text("GRIB-bestand downloaden","Download GRIB file"));
    heading->setObjectName("modelName");
    header->addWidget(heading,1);
    simple = new QPushButton(text("Eenvoudig","Simple"));
    advanced = new QPushButton(text("Geavanceerd","Advanced"));
    simple->setObjectName("simpleMode");
    advanced->setObjectName("advancedMode");
    auto *modes = new QButtonGroup(this);
    for (auto *mode : {simple,advanced}) {
        mode->setCheckable(true);
        modes->addButton(mode);
        header->addWidget(mode);
    }
    simple->setChecked(true);

    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    outer->addWidget(scroll,1);
    auto *content = new QWidget;
    content->setObjectName("downloadContent");
    scroll->setWidget(content);
    auto *body = new QVBoxLayout(content);
    body->setContentsMargins(18,0,18,12);

    map = new DownloadMap(cities,this);
    map->setMaximumHeight(300);
    body->addWidget(map,1);
    auto *overlay = new QVBoxLayout(map);
    auto *bar = new QHBoxLayout;
    overlay->addLayout(bar);
    overlay->addStretch();
    auto *tools = new QHBoxLayout;
    overlay->addLayout(tools);

    limits = new QWidget;
    body->addWidget(limits);
    auto *coord = new QGridLayout(limits);
    coord->setContentsMargins(0,0,0,0);
    const QStringList labels = {"West",text("Zuid","South"),text("Oost","East"),text("Noord","North")};
    for (int i=0;i<4;++i) {
        auto *spin = edges[i] = new QDoubleSpinBox;
        spin->setObjectName("bound"+QString::number(i));
        spin->setDecimals(4);
        spin->setSuffix("°");
        const int limit = i%2 ? 90 : 180;
        spin->setRange(-limit,limit);
        spin->setKeyboardTracking(false);
        spin->setToolTip(text("West en zuid zijn negatief.","West and south are negative."));
        spin->setAccessibleName(labels[i]);
        coord->addWidget(new QLabel(labels[i]),0,i);
        coord->addWidget(spin,1,i);
        connect(spin,&QDoubleSpinBox::valueChanged,this,&DownloadDialog::editBounds);
    }

    auto *titles = new QHBoxLayout;
    body->addLayout(titles);
    titles->addWidget(new QLabel(text("Model","Model")));
    status = new QLabel;
    status->setObjectName("coverage");
    titles->addWidget(status,1);
    auto *models = new QHBoxLayout;
    body->addLayout(models);
    more = new QWidget;
    auto *extras = new QHBoxLayout(more);
    extras->setContentsMargins(0,0,0,0);
    filter = new QComboBox;
    filter->setObjectName("modelFilter");
    filter->addItems({text("Alle modellen","All models"),text("Voor dit gebied","For this area"),text("Favorieten","Favorites")});
    titles->addWidget(filter);
    for (Model i : {Icon,Harmonie,Waves}) {
        auto *row = new QHBoxLayout;
        row->setSpacing(4);
        models->addLayout(row,1);
        const QString name = i==Waves ? "EWAM" : i==Icon ? "ICON-D2" : "HARMONIE";
        const QString detail = i==Waves ? text("Golven","Waves") :
                               i==Icon ? text("DWD   2,2 km","DWD   2.2 km") : "KNMI   2 km";
        model[i] = new QPushButton(name+"   ·   "+detail);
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
            selectedModel = i;
            updateModels();
        });
    }
    auto *other = new QPushButton("OpenGribs…");
    auto *mail = new QPushButton("GFS · Saildocs…");
    other->setToolTip(text("Weer- en golfmodellen voor je gebied","Weather and wave models for your area"));
    mail->setToolTip(text("GFS per e-mail aanvragen","Request GFS by email"));
    extras->addWidget(other);
    extras->addWidget(mail);
    connect(other,&QPushButton::clicked,this,[this]{ done(OpenGribs); });
    connect(mail,&QPushButton::clicked,this,[this]{
        if (GribTools::saildocs(current.left(),current.top(),current.right(),current.bottom()).isEmpty()) {
            QMessageBox::information(this,"Saildocs",text("Kies een gebied van maximaal 180° breed, binnen de datumgrens.",
                                                          "Choose an area at most 180° wide that does not cross the date line."));
            return;
        }
        done(Saildocs);
    });

    remove = new QPushButton(text("Verwijder gebied","Remove area"));
    extras->insertWidget(0,remove);
    const auto stored = Util::getSetting("downloads/areas",QVariantMap{}).toMap();
    for (auto it=stored.cbegin();it!=stored.cend();++it)
        if (valid(it.value().toRectF())) saved.insert(it.key(),it.value().toRectF());
    connect(remove,&QPushButton::clicked,this,[this]{
        saved.remove(areas->currentData(Qt::UserRole+2).toString());
        updateBookmarks();
    });

    areas = new QComboBox;
    areas->setObjectName("downloadArea");
    areas->setMinimumContentsLength(17);
    areas->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    if (valid(viewport)) areas->addItem(text("Huidig kaartbeeld","Current view"),viewport);
    if (valid(selection)) areas->addItem(text("Kaartselectie","Map selection"),selection);
    if (valid(grib)) areas->addItem(text("Geopend GRIB-bestand","Open GRIB file"),grib);
    if (!areas->count()) areas->addItem(text("Wereld","World"),bounds(-180,-85,180,85));
    areas->addItem(text("Waddenzee","Wadden Sea"),bounds(4.52,52.96,6.95,53.62));
    areas->addItem("IJsselmeer",bounds(4.91,52.4,5.84,53.08));
    areas->addItem("Markermeer",bounds(4.98,52.37,5.48,52.66));
    areas->addItem("Zeeland",bounds(3.31,51.29,4.34,51.81));
    areas->addItem(text("Noordzee","North Sea"),bounds(1.1,51.4,4.78,53.75));
    areas->setAccessibleName(text("Vaargebied","Sailing area"));
    updateBookmarks(false);
    bar->addWidget(areas);
    bar->addStretch();
    auto *find = new QPushButton(text("Zoek plaats…","Find place…"));
    find->setObjectName("findPlace");
    bar->addWidget(find);
    draw = new QPushButton(text("Teken gebied","Draw area"));
    draw->setObjectName("drawArea");
    draw->setCheckable(true);
    bar->addWidget(draw);
    auto *keep = new QPushButton(text("Bewaar…","Save area…"));
    extras->insertWidget(0,keep);
    theme = new QPushButton;
    theme->setObjectName("downloadTheme");
    theme->setFixedWidth(36);
    header->addSpacing(8);
    header->addWidget(theme);
    connect(theme,&QPushButton::clicked,this,[this]{ dark=!dark; updateTheme(); });
    connect(find,&QPushButton::clicked,this,&DownloadDialog::search);
    connect(keep,&QPushButton::clicked,this,&DownloadDialog::bookmark);
    connect(areas,&QComboBox::activated,this,[this](int i) {
        selectArea(areas->itemText(i),areas->itemData(i).toRectF());
    });
    map->selected = [this](QRectF r){ selectArea(text("Getekend gebied","Drawn area"),r); };
    connect(draw,&QPushButton::toggled,this,[this](bool on){
        map->setDrawing(on);
        updateDetails();
    });
    fullDomain = new QPushButton(text("Hele modelgebied","Entire model domain"));
    fullDomain->setObjectName("fullDomain");
    tools->addWidget(fullDomain);
    connect(fullDomain,&QPushButton::clicked,this,[this] {
        // The unsuffixed Euros file contains the entire HARMONIE domain.
        const int index = region->findData(QString(""));
        if (index>=0) selectArea(region->itemText(index),eurosRegions().at(index).box);
    });
    tools->addStretch();
    for (int i : {1,-1}) {
        auto *button = new QPushButton(i==1 ? "+" : "−");
        button->setFixedWidth(33);
        tools->addWidget(button);
        connect(button,&QPushButton::clicked,this,[this,i]{ map->zoom(i==1 ? 1.6 : .625); });
    }
    legend = new QLabel;
    body->addWidget(legend);
    auto *fit = new QPushButton(text("Overzicht","Fit area"));
    tools->addWidget(fit);
    connect(fit,&QPushButton::clicked,map,&DownloadMap::fit);

    source = new QLabel;
    source->setOpenExternalLinks(true);
    source->setWordWrap(true);
    body->addWidget(source);
    auto *params = new QGridLayout;
    body->addLayout(params);
    regionLabel = new QLabel(text("Vaste regio","Fixed region"));
    fieldLabel = new QLabel(text("Gegevens","Data"));
    region = new QComboBox;
    region->setObjectName("eurosRegion");
    regionLabel->setBuddy(region);
    for (const auto &r : eurosRegions()) region->addItem(nl ? r.nl : r.en,r.suffix);
    region->setCurrentIndex(qMax(0,region->findData(Util::getSetting("eurosArea","_ijmg"))));
    fields = new QComboBox;
    fields->setObjectName("eurosFields");
    fields->addItems({text("Alle gegevens","All data"),text("Alleen wind","Wind only")});
    fields->setCurrentIndex(Util::getSetting("downloads/windOnly",false).toBool()?1:0);
    params->addWidget(regionLabel,0,0);
    params->addWidget(region,1,0);
    params->addWidget(fieldLabel,0,1);
    params->addWidget(fields,1,1);
    durationLabel = new QLabel(text("Verwachting","Forecast"));
    frequencyLabel = new QLabel(text("Interval","Interval"));
    duration = new QLabel(text("60 uur","60 hours"));
    frequency = new QLabel(text("Ieder uur","Hourly"));
    params->addWidget(durationLabel,0,2);
    params->addWidget(duration,1,2);
    params->addWidget(frequencyLabel,0,3);
    params->addWidget(frequency,1,3);
    for (int col=1;col<=3;++col) params->setColumnStretch(col,1);
    iconSource = new QComboBox;
    iconSource->setObjectName("iconSource");
    if (DwdWind::available())
        iconSource->addItem("DWD",true);
    if (OpenMeteo::available()) {
        iconSource->addItem("Open-Meteo",2);
        if (Util::getSetting("downloads/openMeteo",false).toBool())
            iconSource->setCurrentIndex(iconSource->count()-1);
    }
    iconSource->addItem("OpenSkiron",false);
    params->addWidget(iconSource,1,0);
    setupDwdOptions(params);
    includeWaves = new QCheckBox(text("EWAM-golven toevoegen · DWD","Include EWAM waves · DWD"));
    includeWaves->setObjectName("includeEwam");
    body->addWidget(includeWaves);
    connect(includeWaves,&QCheckBox::toggled,this,&DownloadDialog::updateDetails);
    connect(iconSource,&QComboBox::currentIndexChanged,this,&DownloadDialog::updateDetails);
    hint = new QLabel;
    hint->setWordWrap(true);
    hint->setObjectName("downloadHint");
    body->addWidget(hint);
    use = new QPushButton(text("Gebruik bestandsgebied","Use file area"));
    use->setObjectName("useFileArea");
    titles->addWidget(use);
    connect(use,&QPushButton::clicked,this,[this]{
        if (selectedModel==Waves) selectArea("EWAM",Ewam::domain);
        else if (selectedModel==Icon) selectArea(text("Nederland","Netherlands"),iconNL);
        else selectArea(region->currentText(),eurosRegions()[region->currentIndex()].box);
    });
    // A user picking a package explicitly also selects its full footprint.
    // Automatic suggestions for drawn areas must keep the original selection.
    connect(region,&QComboBox::activated,this,[this](int index) {
        selectArea(region->itemText(index),eurosRegions().at(index).box);
    });
    connect(region,&QComboBox::currentIndexChanged,this,&DownloadDialog::updateDetails);
    connect(fields,&QComboBox::currentIndexChanged,this,&DownloadDialog::updateDetails);
    connect(filter,&QComboBox::currentIndexChanged,this,&DownloadDialog::updateModels);

    body->addWidget(more);
    auto *footer = new QWidget;
    footer->setObjectName("footer");
    outer->addWidget(footer);
    auto *actions = new QHBoxLayout(footer);
    actions->setContentsMargins(15,12,15,12);
    open = new QCheckBox(text("Open na downloaden","Open after download"));
    open->setChecked(Util::getSetting("downloads/open",true).toBool());
    estimate = new QLabel;
    actions->addWidget(estimate);
    actions->addStretch();
    estimate->setObjectName("downloadEstimate");
    actions->addWidget(open);
    auto *cancel = new QPushButton(text("Annuleren","Cancel"));
    actions->addWidget(cancel);
    download = new QPushButton(text("Downloaden","Download"));
    download->setObjectName("downloadNow");
    actions->addWidget(download);
    connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
    connect(download,&QPushButton::clicked,this,&DownloadDialog::submit);
    for (auto *button : findChildren<QPushButton *>()) button->setAutoDefault(false);
    selectedModel = Util::getSetting("downloads/ewamOnly",false).toBool() ? Waves :
                    Util::getSetting("downloads/icon",DwdWind::available()).toBool() ? Icon : Harmonie;
    connect(advanced,&QPushButton::toggled,this,&DownloadDialog::setAdvanced);
    const int first = valid(viewport) && valid(selection) ? 1 : 0;
    selectArea(areas->itemText(first),areas->itemData(first).toRectF());
    updateTheme();
    setMinimumSize(640,420);
    setAdvanced(false);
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
    hours = combo(2,text("Verwachting","Forecast"),"dwdHours");
    for (int h : {12,24,36,48})
        hours->addItem(QString::number(h)+text(" uur"," hours"),h);
    interval = combo(3,text("Interval","Interval"),"dwdInterval");
    interval->addItem(text("Ieder uur","Hourly"),1);
    interval->addItem(text("Elke 3 uur","Every 3 hours"),3);
    DwdWind::Options defaults{
        Util::getSetting("downloads/dwdFields",DwdWind::Sailing).toInt(),
        Util::getSetting("downloads/dwdHours",24).toInt(),
        Util::getSetting("downloads/dwdInterval",1).toInt()};
    if (!defaults.valid()) defaults = {};
    hours->setCurrentIndex(hours->findData(defaults.hours));
    interval->setCurrentIndex(interval->findData(defaults.interval));
    profile->setCurrentIndex(profile->findData(defaults.fields));
    options = new QWidget;
    auto *grid = new QGridLayout(options);
    grid->setContentsMargins(0,4,0,0);
    params->addWidget(options,2,0,1,4);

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
    invalidBounds = false;
    int edge = 0;
    for (double value : {box.left(),box.top(),box.right(),box.bottom()}) {
        auto *spin = edges[edge++];
        const QSignalBlocker block(spin);
        spin->setValue(value);
    }
    current = box;
    if (areas->itemData(0,Qt::UserRole+1).toBool()) areas->removeItem(0);
    int index = areas->findText(name);
    if (index<0 || areas->itemData(index).toRectF()!=box) index = areas->findData(box);
    if (index<0) {
        areas->insertItem(0,name,box);
        areas->setItemData(0,true,Qt::UserRole+1);
        index = 0;
    }
    areas->setCurrentIndex(index);
    remove->setEnabled(areas->currentData(Qt::UserRole+2).isValid());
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
    const bool match[] = {bestRegion(current)>=0, coverage(current,iconNL)==Coverage::Full,
                          coverage(current,Ewam::domain)==Coverage::Full};
    for (int i=0;i<ModelCount;++i) {
        bool favorite = star[i]->isChecked();
        star[i]->setText(favorite ? "★" : "☆");
        bool visible = filter->currentIndex()==0 || (filter->currentIndex()==1 ? match[i] : favorite);
        model[i]->setVisible(visible);
        star[i]->setVisible(visible && advanced->isChecked());
    }
    for (Model i : {Harmonie,Icon,Waves})
        if (model[selectedModel]->isHidden() && !model[i]->isHidden()) selectedModel=i;
    for (int i=0;i<ModelCount;++i) model[i]->setChecked(i==selectedModel);
    updateDetails();
}

void DownloadDialog::updateDetails()
{
    const auto pack = package();
    const bool icon = pack.icon;
    const bool waves = selectedModel==Waves;
    const bool harmonie = selectedModel==Harmonie;
    const auto file = waves ? Ewam::domain : icon ? iconNL : eurosRegions()[pack.region].box;
    const auto coverageType = coverage(current,file);
    const bool empty = model[selectedModel]->isHidden();
    const bool details = advanced->isChecked();
    const bool showSource = !empty && details;
    fullDomain->setVisible(!empty && harmonie);
    region->setVisible(!empty && harmonie);
    regionLabel->setText(icon ? text("Downloadbron","Download source") : text("Vaste regio","Fixed region"));
    regionLabel->setVisible(!empty && !waves && (harmonie || details || pack.openMeteo));
    iconSource->setVisible(!empty && icon && (details || pack.openMeteo));
    // The first pair is the weather profile. Both models support duration and interval.
    for (int i=0;i<dwdControls.size();++i)
        dwdControls[i]->setVisible(!empty && (pack.dwd || (waves && i>=2)));
    includeWaves->setVisible(!empty && pack.dwd);
    options->setVisible(showSource && pack.dwd);
    for (QLabel *label : {fieldLabel,durationLabel,frequencyLabel,duration,frequency})
        label->setVisible(!empty && harmonie);
    fields->setVisible(!empty && harmonie);
    use->setVisible(!empty && (details || coverageType!=Coverage::Full));
    source->setVisible(showSource || (!empty && pack.openMeteo));
    legend->setVisible(details || draw->isChecked());
    map->showArea(current,showSource ? file : QRectF());
    const QString blue = dark ? "#72c2ff" : "#005bd6";
    const QString green = dark ? "#68e6cf" : "#007361";
    QString key = "<b style='color:"+blue+"'>━━</b> "+text("Vaargebied","Sailing area");
    if (coverageType!=Coverage::None && !empty)
        key += " &nbsp; <b style='color:"+green+"'>╍╍</b> "+text("Bestandsgrens","File boundary");
    legend->setText(draw->isChecked() ? text("Sleep van hoek naar hoek.","Drag from corner to corner.") : key);

    status->setStyleSheet("font-weight:600;color:"+ (coverageType==Coverage::Full ? green :
                           QString(dark ? "#ffca77" : "#954800")));
    status->setText(coverageType==Coverage::Full && pack.ewam ? text("Binnen bereik · golven op zee","Within bounds · sea waves only") :
                    coverageType==Coverage::Full ? text("✓ Volledige dekking","✓ Full coverage") :
                    coverageType==Coverage::Partial ? text("Deels gedekt","Partial coverage") :
                    text("Buiten gebied","No coverage"));
    const auto link = [&blue](const QString &url, const QString &label) {
        return "<a style='color:"+blue+"' href='"+url+"'>"+label+"</a>";
    };
    source->setText(waves ? link(Ewam::root,"Deutscher Wetterdienst · EWAM") : pack.openMeteo ?
        "Deutscher Wetterdienst · "+link("https://open-meteo.com/","Open-Meteo")+" · "+
        link("https://creativecommons.org/licenses/by/4.0/","CC BY 4.0") :
        pack.dwd ?
        link("https://opendata.dwd.de/weather/nwp/v1/m/icon-d2/", "Deutscher Wetterdienst")+
        text(" · Nieuwste volledige modelrun · Nederland en omgeving"," · Latest complete run · Netherlands and surroundings") :
        icon ?
        "DWD · "+link("https://openskiron.org/","OpenSkiron")+" · "+
        link("https://github.com/chartcatalogs/gribcatalog","chartcatalogs/gribcatalog")+" (CC BY)" :
        "KNMI (CC BY 4.0) · "+link("https://www.euroszeilen.utwente.nl/weer/grib/","Euros Zeilen")+" · "+
        text("2 km · 60 uur · per uur","2 km · 60 hours · hourly"));
    estimate->setText(harmonie && pack.region==0 ? (pack.wind ? text("ca. 1,8 MB","≈ 1.8 MB") :
                                                  text("ca. 4,3 MB","≈ 4.3 MB")) : "");
    const bool unsupported = pack.openMeteo && (pack.options.fields & ~DwdWind::Sailing);
    if (pack.openMeteo && pack.options.valid() && !unsupported)
        estimate->setText(text("Alleen je vaargebied","Selected area only"));
    else if (pack.dwd && !pack.openMeteo && pack.options.valid())
        estimate->setText(text("Download ca. %1 MB","Download ≈ %1 MB").arg(pack.options.estimatedMB()));
    if (pack.ewam) {
        const int mb=(pack.options.hours/pack.options.interval+2)/2;
        estimate->setText((waves ? QString() : estimate->text()+" + ")+
                          text("EWAM ca. %1 MB","EWAM ≈ %1 MB").arg(mb));
    }
    simple->setEnabled(!invalidBounds);
    more->setEnabled(!invalidBounds && !draw->isChecked());
    download->setEnabled(!invalidBounds && !empty && coverageType==Coverage::Full && !draw->isChecked() &&
                         (!pack.dwd || (pack.options.valid() && !unsupported)));
    if (invalidBounds) {
        hint->setText(text("Controleer de grenzen. West moet kleiner zijn dan oost en zuid kleiner dan noord.",
                           "Check the bounds. West must be less than east and south less than north."));
        estimate->clear();
    } else if (empty) {

        source->clear();
        status->clear();
        estimate->clear();
        hint->setText(text("Kies Alle modellen of gebruik een andere bron.","Choose All models or use another source."));
    } else if (coverageType!=Coverage::Full) {
        QString name = waves ? "EWAM" : icon ? text("Nederland","Netherlands") : region->currentText();
        hint->setText(name + text(" dekt je vaargebied niet volledig. Pas het gebied aan, kies het bestandsgebied of gebruik een andere bron.",
                                    " does not cover the whole area. Adjust the selection, use the file area or choose another source."));
    } else if (waves) {
        hint->setText(text("DWD · Significante golfhoogte, gemiddelde periode en richting uit. Alleen op zee. MyGrib snijdt het gebied na de download uit.",
                           "DWD · Significant wave height, mean period and direction from. Sea only. MyGrib crops the area after download."));
    } else if (pack.dwd) {
        if (!pack.options.valid())
            hint->setText(text("Kies ten minste één gegeven.","Select at least one variable."));
        else if (unsupported)
            hint->setText(text("Kies DWD voor extra gegevens of kies Compact of Zeilen voor Open-Meteo.",
                               "Choose DWD for additional fields or Compact or Sailing for Open-Meteo."));
        else if (pack.openMeteo)
            hint->setText(text("Experimenteel · MyGrib zet de selectie om naar GRIB2 op 0,02°. Windstoten gelden voor het voorgaande uur.",
                               "Experimental · MyGrib converts the selection to 0.02° GRIB2. Gusts cover the preceding hour."));
        else if (!details) {
            QStringList summary;
            for (auto *variable : variables)
                if (variable->isChecked()) summary << variable->text();
            hint->setText(summary.join(" · "));
        } else if (pack.options.fields & DwdWind::Gust)
            hint->setText(text("Windstoten tonen het maximum van het voorafgaande uur, ook bij stappen van 3 uur. Op de starttijd ontbreekt die waarde.",
                               "Gusts show the maximum for the preceding hour, even at 3-hour steps. No gust value is available at the start."));
        else
            hint->setText(text("De verwachting begint bij de modelstart. Je ontvangt het hele bestandsgebied op een rooster van 0,02°.",
                               "The forecast begins at the model start. You receive the entire file area on a 0.02° grid."));
        if (pack.ewam && !unsupported && pack.options.valid())
            hint->setText(hint->text()+text(" EWAM · Alleen op zee, dezelfde tijdstippen. De modelstart kan verschillen.",
                                            " EWAM · Sea only, matching forecast times. Run times may differ."));
    } else if (icon) {
        hint->setText(text("OpenSkiron · Vaste regio Nederland met EWAM-golven. Experimenteel. MyGrib controleert de modelrun vóór de download.",
                           "OpenSkiron · Fixed Netherlands region with EWAM waves. Experimental. MyGrib checks the run before downloading."));
    } else {
        hint->setText(region->currentText()+" · "+(pack.wind ? text("Wind en windstoten.","Wind and gusts.") :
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
        "QWidget#downloadContent,QScrollArea {background:%2;} QWidget#footer {background:%3;}"
        "QWidget#footer {border-top:1px solid %4;}"
        "QLabel {background:transparent;padding:0;border:none;}"
        "QDialog#downloads QLabel#downloadHint {font-size:13px;} QCheckBox::indicator {width:15px;height:15px;}"
        "QDialog#downloads QLabel#modelName {font-size:19px;font-weight:600;}"
        "QListWidget {background:transparent;border:none;} QListWidget::item {padding:7px;}"
        "QListWidget::item:selected {background:%5;color:%1;}"
        "QPushButton,QComboBox {background:%2;padding:6px;border:1px solid %4;border-radius:6px;min-height:19px;}"
        "QComboBox QAbstractItemView {background:%2;color:%1;selection-background-color:%5;}"
        "QPushButton[model=true] {text-align:left;font-weight:600;padding:10px;}"
        "QPushButton[objectName^=star] {background:transparent;border:none;}"
        "QPushButton:checked,QPushButton:hover {background:%5;}"
        "QPushButton[model=true]:checked,QPushButton#advancedMode:checked,QPushButton#simpleMode:checked {background:%5;border:1px solid %6;color:%6;font-weight:600;}"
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
                                      QLineEdit::Normal,areas->currentData(Qt::UserRole+2).toString().isEmpty() ?
                                      areas->currentText() : areas->currentData(Qt::UserRole+2).toString(),&ok).trimmed();
    if (!ok || name.isEmpty()) return;
    if (saved.contains(name) && QMessageBox::question(this,name,text("Dit gebied vervangen?","Replace this area?"),
        QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
    saved[name] = current;
    updateBookmarks();
    selectArea("★ "+name,current);
}

void DownloadDialog::updateBookmarks(bool store)
{
    for (int i=areas->count()-1;i>=0;--i)
        if (areas->itemData(i,Qt::UserRole+2).isValid()) areas->removeItem(i);
    QVariantMap stored;
    for (auto it=saved.cbegin();it!=saved.cend();++it) {
        areas->addItem("★ "+it.key(),it.value());
        areas->setItemData(areas->count()-1,it.key(),Qt::UserRole+2);
        stored.insert(it.key(),it.value());
    }
    if (store) {
        Util::setSetting("downloads/areas",stored);
        selectArea(text("Eigen gebied","Custom area"),current);
    }
}

void DownloadDialog::editBounds()
{
    const auto box = bounds(edges[0]->value(),edges[1]->value(),edges[2]->value(),edges[3]->value());
    if (valid(box)) selectArea(text("Eigen gebied","Custom area"),box);
    else {
        invalidBounds = true;
        updateDetails();
    }
}

void DownloadDialog::setAdvanced(bool enabled)
{
    // Leave room for the bottom actions on smaller laptop screens.
    const QRect room = screen()->availableGeometry();
    map->parentWidget()->layout()->setSpacing(enabled && room.height()<850 ? 5 : 9);
    limits->setVisible(enabled);
    more->setVisible(enabled);
    filter->setVisible(enabled);
    open->setVisible(enabled);
    if (!enabled) filter->setCurrentIndex(0);
    updateModels();
    resize(qMax(width(),720),qMin(enabled ? 810 : 580,room.height()-65));
    if (isVisible() && frameGeometry().bottom()>room.bottom())
        move(x(),qMax(room.top(),room.bottom()-frameGeometry().height()));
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
    const bool icon=selectedModel==Icon;
    const int provider=icon ? iconSource->currentData().toInt() : 0;
    return {icon,region->currentIndex(),fields->currentIndex()==1,provider!=0,dwdOptions(),provider==2,current,
            selectedModel==Waves || (provider!=0 && includeWaves->isChecked())};
}

bool DownloadDialog::openAfter() const { return open->isChecked(); }

void DownloadDialog::submit()
{
    if (!download->isEnabled()) return;
    const bool icon=selectedModel==Icon;
    if (icon && OpenMeteo::available()) Util::setSetting("downloads/openMeteo",package().openMeteo);
    if (package().dwd || selectedModel==Waves) {
        const auto opt = dwdOptions();
        if (icon) Util::setSetting("downloads/dwdFields",opt.fields);
        Util::setSetting("downloads/dwdHours",opt.hours);
        Util::setSetting("downloads/dwdInterval",opt.interval);
    }
    Util::setSetting("downloads/open",openAfter());
    Util::setSetting("downloads/ewamOnly",selectedModel==Waves);
    Util::setSetting("downloads/icon",icon);
    Util::setSetting("downloads/windOnly",package().wind);
    if (selectedModel==Harmonie) Util::setSetting("eurosArea",region->currentData());
    accept();
}
