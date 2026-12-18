#include "DownloadCatalog.h"
#include "DwdWind.h"
#include "OpenMeteo.h"
#include "DownloadDialog.h"
#include "GisReader.h"
#include "Settings.h"
#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QLabel>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QDebug>

#define CHECK(condition) do { if (!(condition)) { qCritical() << __LINE__ << #condition; return 1; } } while (false)

int main(int argc, char **argv)
{
    using namespace Downloads;
    QApplication app(argc,argv);
    QTemporaryDir tmp;
    CHECK(tmp.isValid());
    Settings::initializeSettingsDir(tmp.path());
    GLOB_AppDataDir = QDir::currentPath();
    QLocale::setDefault(QLocale::Dutch);
    auto lake = bounds(4.91,52.4,5.84,53.08);
    auto ny = bounds(-74.34,40.31,-73.53,40.96);
    CHECK(bestRegion(lake)==0 && bestRegion(ny)<0);
    CHECK(coverage(ny,iconNL)==Coverage::None);
    CHECK(coverage(lake,iconNL)==Coverage::Full);
    CHECK(coverage(bounds(3,53,4,54),iconNL)==Coverage::Partial);
    CHECK(eurosUrl(0,true).fileName()=="harmonie_xy_ijmg_wind.grb");
    CHECK(eurosUrl(7,false).fileName()=="harmonie_xy.grb");
    CHECK(!valid(bounds(170,50,-176,52)));

    bool stale;
    QByteArray entry = R"({"url":"https://openskiron.org/gribs_icon-d2/Netherlands_ICON-D2_EWAM_20260614-12.grb2"})";
    auto now = QDateTime::fromString("2026-06-14T16:00:00Z",Qt::ISODate);
    CHECK(iconUrl(entry,now,stale).isValid() && !stale);
    CHECK(iconUrl(entry,now.addDays(2),stale).isEmpty() && stale);
    CHECK(iconUrl(entry.replace("openskiron.org","example.org"),now,stale).isEmpty());
    QByteArray listing = R"(<a href="Netherlands_ICON-D2_EWAM_20260614-12.grb2">12</a>
        <a href="Netherlands_ICON-D2_EWAM_20260614-06.grb2">06</a>
        <a href="Netherlands_ICON-D2_EWAM_20260615-18.grb2">future</a>)";
    CHECK(iconFromDirectory(listing,now,stale).fileName()=="Netherlands_ICON-D2_EWAM_20260614-12.grb2");
    CHECK(!stale && iconFromDirectory(listing,now.addDays(4),stale).isEmpty() && stale);
    QFile sample("tests/wind.grib2");
    CHECK(sample.open(QIODevice::ReadOnly));
    QByteArray bytes = sample.readAll();
    CHECK(supportedGrib2(bytes) && !supportedGrib2(bytes.chopped(1)));
    CHECK(!supportedGrib2(bytes+"extra") && !supportedGrib2("<html>error</html>"));
    bytes[8] = 1;
    CHECK(!supportedGrib2(bytes));

    GisReader cities;
    DownloadDialog dialog(nullptr,cities,lake,{},{});
    dialog.show();
    app.processEvents();
    auto button = [&](QString name) { return dialog.findChild<QPushButton *>(name); };
    auto *filter = dialog.findChild<QComboBox *>("modelFilter");
    auto *fields = dialog.findChild<QComboBox *>("eurosFields");
    auto *map = dialog.findChild<QWidget *>("downloadMap");
    CHECK(map && fields && filter && button("downloadNow") && button("ICON-D2"));
    CHECK(dialog.area()==lake && dialog.package().region==0 && button("downloadNow")->isEnabled());
    if (argc>1) dialog.grab().save(argv[1]);
    auto *simple = button("simpleMode");
    auto *advanced = button("advancedMode");
    auto *source = dialog.findChild<QComboBox *>("iconSource");
    auto *west = dialog.findChild<QDoubleSpinBox *>("bound0");
    CHECK(simple && simple->isChecked() && advanced && source && west);
    CHECK(!filter->isVisible() && !source->isVisible() && !west->isVisible());
    CHECK(dialog.package().dwd==DwdWind::available());
    button("HARMONIE")->click();
    auto *region = dialog.findChild<QComboBox *>("eurosRegion");
    CHECK(fields->isVisible() && region && region->isVisible());
    const int full = region->findText("Hele modelgebied");
    CHECK(full>=0);
    auto *whole = button("fullDomain");
    CHECK(whole && whole->isVisible() && simple->isChecked());
    whole->click();
    CHECK(dialog.area()==eurosRegions().at(full).box && dialog.package().region==full);
    CHECK(button("downloadNow")->isEnabled());
    CHECK(eurosUrl(dialog.package().region,false).fileName()=="harmonie_xy.grb");
    advanced->click();
    CHECK(region->isVisible() && region->currentIndex()==full);
    simple->click();
    CHECK(region->isVisible() && region->currentIndex()==full);
    auto *areas = dialog.findChild<QComboBox *>("downloadArea");
    CHECK(areas && areas->findData(lake)>=0);
    areas->setCurrentIndex(areas->findData(lake));
    areas->activated(areas->currentIndex());
    CHECK(dialog.area()==lake && dialog.package().region==0);
    region->setCurrentIndex(full);
    region->activated(full);
    CHECK(dialog.area()==eurosRegions().at(full).box);
    areas->setCurrentIndex(areas->findData(lake));
    areas->activated(areas->currentIndex());
    fields->setCurrentIndex(1);
    CHECK(dialog.package().wind);
    CHECK(button("EWAM"));
    button("EWAM")->click();
    CHECK(dialog.package().ewam && !dialog.package().icon && !dialog.package().dwd);
    CHECK(button("downloadNow")->isEnabled() && fields->isHidden() && region->isHidden());
    CHECK(dialog.findChild<QComboBox *>("dwdProfile")->isHidden());
    CHECK(dialog.findChild<QComboBox *>("dwdHours")->isVisible());
    CHECK(dialog.findChild<QComboBox *>("dwdInterval")->isVisible());
    button("ICON-D2")->click();
    CHECK(dialog.package().icon && fields->isHidden() && !whole->isVisible());
    advanced->click();
    CHECK(west->isVisible() && filter->isVisible());
    west->setValue(8);
    CHECK(!button("downloadNow")->isEnabled());
    west->setValue(lake.left());
    CHECK(dialog.area()==lake && button("downloadNow")->isEnabled());
    button("downloadTheme")->click();
    app.processEvents();
    if (argc>2) dialog.grab().save(argv[2]);
    CHECK(source && source->isVisible() && dialog.package().dwd==DwdWind::available());
    auto *profile = dialog.findChild<QComboBox *>("dwdProfile");
    CHECK(profile);
    if (DwdWind::available()) {
        auto *waves = dialog.findChild<QCheckBox *>("includeEwam");
        CHECK(waves && waves->isVisible() && !dialog.package().ewam);
        waves->click();
        CHECK(dialog.package().ewam && dialog.package().icon && dialog.package().dwd);
        button("HARMONIE")->click();
        CHECK(!dialog.package().ewam && waves->isHidden());
        button("ICON-D2")->click();
        waves->click();
        auto *hours = dialog.findChild<QComboBox *>("dwdHours");
        auto *interval = dialog.findChild<QComboBox *>("dwdInterval");
        auto *estimate = dialog.findChild<QLabel *>("downloadEstimate");
        auto *gust = dialog.findChild<QCheckBox *>("dwdField2");
        auto *wind = dialog.findChild<QCheckBox *>("dwdField1");
        CHECK(hours && interval && gust && wind && estimate && profile->isVisible());
        const auto opt = dialog.package().options;
        CHECK(opt.fields==DwdWind::Sailing && opt.hours==24 && opt.interval==1);
        CHECK(estimate->text().contains(QString::number(opt.estimatedMB())));
        CHECK((source->findText("Open-Meteo")>=0)==OpenMeteo::available());
        if (OpenMeteo::available()) {
            source->setCurrentText("Open-Meteo");
            CHECK(dialog.package().openMeteo && dialog.package().area==lake);
            CHECK(button("downloadNow")->isEnabled() && !estimate->text().contains("MB"));
            profile->setCurrentIndex(profile->findData(DwdWind::Extended));
            CHECK(!button("downloadNow")->isEnabled());
            simple->click();
            CHECK(source->isVisible() && !button("downloadNow")->isEnabled());
            profile->setCurrentIndex(profile->findData(DwdWind::Sailing));
            CHECK(button("downloadNow")->isEnabled());
            advanced->click();
            source->setCurrentText("DWD");
            CHECK(!dialog.package().openMeteo);
        }
        profile->setCurrentIndex(profile->findData(DwdWind::Extended));
        CHECK(dialog.package().options.fields==DwdWind::Extended);
        profile->setCurrentIndex(profile->findData(DwdWind::Compact));
        CHECK(dialog.package().options.fields==DwdWind::Compact);
        gust->click();
        CHECK(profile->currentIndex()==-1 && dialog.package().options.fields==DwdWind::Wind);
        simple->click();
        CHECK(profile->isVisible() && hours->isVisible() && interval->isVisible());
        CHECK(!gust->isVisible() && !source->isVisible() && dialog.package().options.fields==DwdWind::Wind);
        advanced->click();
        CHECK(gust->isVisible() && !gust->isChecked());
        wind->click();
        CHECK(!button("downloadNow")->isEnabled() && estimate->text().isEmpty());
        gust->click();
        wind->click();
        CHECK(button("downloadNow")->isEnabled() && profile->currentData()==DwdWind::Compact);
        hours->setCurrentIndex(hours->findData(48));
        interval->setCurrentIndex(interval->findData(3));
        CHECK(dialog.package().options.hours==48 && dialog.package().options.interval==3);
        CHECK(estimate->text().contains(QString::number(dialog.package().options.estimatedMB())));
    }
    source->setCurrentIndex(source->count()-1);
    CHECK(profile->isHidden());
    CHECK(!dialog.package().dwd && dialog.package().icon);
    source->setCurrentIndex(0);
    button("HARMONIE")->click();
    CHECK(source->isHidden() && !dialog.package().dwd && dialog.package().wind);
    button("ICON-D2")->click();
    QTimer::singleShot(0,[] {
        auto *form = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!form) return;
        form->findChild<QLineEdit *>()->setText("New York");
        form->accept();
    });
    button("findPlace")->click();
    CHECK(dialog.area().contains(QPointF(-74,40.7)) && !button("downloadNow")->isEnabled());
    filter->setCurrentIndex(1);
    CHECK(button("ICON-D2")->isHidden() && button("HARMONIE")->isHidden());
    filter->setCurrentIndex(0);
    button("useFileArea")->click();
    CHECK(dialog.area()==iconNL && button("downloadNow")->isEnabled());
    button("drawArea")->click();
    const auto center = map->rect().center();
    for (auto type : {QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QPointF p = center + (type==QEvent::MouseButtonPress ? QPoint(15,20) : QPoint(-15,-20));
        QMouseEvent mouse(type,p,map->mapToGlobal(p),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(map,&mouse);
    }
    CHECK(dialog.area()!=iconNL && iconNL.contains(dialog.area()) && !button("drawArea")->isChecked());
    button("starICON-D2")->click();
    filter->setCurrentIndex(2);
    CHECK(button("ICON-D2")->isHidden() && !dialog.package().icon);
    simple->click();
    button("ICON-D2")->click();
    CHECK(button("downloadNow")->isEnabled());
    button("downloadNow")->click();
    CHECK(dialog.result()==QDialog::Accepted);
    DownloadDialog again(nullptr,cities,ny,lake,{});
    if (DwdWind::available()) {
        auto opt = again.package().options;
        CHECK(opt.fields==DwdWind::Compact && opt.hours==48 && opt.interval==3);
    }
    CHECK(again.area()==lake && !again.findChild<QPushButton *>("starICON-D2")->isChecked());
    return 0;
}
