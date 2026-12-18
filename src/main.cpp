/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2008-2012 - Jacques Zaninetti - http://www.zygrib.org

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
***********************************************************************/

#include <QProgressDialog>
#include "WindMetal.h"
#include "MetalShadow.h"
#include <QMenu>
#include <QToolButton>
#include "MapTheme.h"
#include <QApplication>
#include "OfflineNL.h"
#include <QDir>
#include <QFile>
#include <QDebug>
#include <QScreen>
#include <QTranslator>
#include <QTimer>
#include <QWheelEvent>
#include <QHash>
#include <QMessageBox>
#include <QImageWriter>
#ifdef Q_OS_MACOS
#include <QSvgRenderer>
#endif

#include "MainWindow.h"
#include "ForecastView.h"
#include <QTableWidget>
#include <QHeaderView>
#include <QAction>
#include <QKeyEvent>
#include <QWindow>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <optional>
#include "Settings.h"
#include "Version.h"
#include "Font.h"
#include "Util.h"
#include "DataMeteoAbstract.h"
#include "ColorScale.h"



//===========================================================
int main (int argc, char *argv[])
{
    QApplication app(argc, argv);

    bool foundAppData;

    QCoreApplication::setOrganizationName("openGribs");
    QCoreApplication::setOrganizationDomain("opengribs.org");
    QCoreApplication::setApplicationName("MyGrib");
    QCoreApplication::setApplicationVersion(Version::getVersion());
    if (app.arguments().contains("--check-offline-auto")) return OfflineNL::checkTransitions() ? 0 : 1;
    if (app.arguments().contains("--benchmark-nl")) return OfflineNL::benchmark();
    if (app.arguments().contains("--benchmark-world")) return OfflineNL::benchmark(true);
    if (app.arguments().contains("--version")) {
        qInfo().noquote() << Version::getShortName() << Version::getDate() << Version::runtimeInfo();
        return 0;
    }

#ifdef Q_OS_MACOS
    if (app.arguments().contains("--check-metal")) {
        if (!hasMetalDevice()) { qWarning() << "No Metal device"; return 77; }
        return checkMetalShadow();
    }
    const QString projData = QDir(QCoreApplication::applicationDirPath()
                                  + "/../Resources/proj").absolutePath();
    if (QFile::exists(projData + "/proj.db")) {
        qputenv("PROJ_DATA", projData.toUtf8());
        qputenv("PROJ_LIB", projData.toUtf8());
    }

    // Run before settings initialization so user data cannot mask missing files.
    if (app.arguments().contains("--check-bundle")) {
        QSvgRenderer svg(QByteArrayLiteral("<svg xmlns='http://www.w3.org/2000/svg' width='8' height='8'>"
                                           "<rect width='8' height='8'/></svg>"));
        if (!svg.isValid()) {
            qCritical() << "Cannot load SVG artwork";
            return 1;
        }
        QDir resources(QCoreApplication::applicationDirPath() + "/../Resources");
        for (const QString &file : QStringList{"data/maps/gshhs/gshhs_2.rim",
                                                "data/gis/countries_en.txt.gz"}) {
            QFile input(resources.filePath(file));
            if (!input.open(QIODevice::ReadOnly) || input.read(1).isEmpty()) {
                qCritical() << "Cannot read" << input.fileName();
                return 1;
            }
        }
        QTranslator translation;
        if (!translation.load(resources.filePath("data/tr/xyGrib_nl.qm"))) {
            qCritical() << "Cannot load Dutch translation";
            return 1;
        }
        return 0;
    }
#endif

    Util::setSetting("AppVersion", Version::getCompleteName());

	//----------------------------------------------------------
    // Find/initialize application settings files
    //----------------------------------------------------------
    // A saved row profile takes precedence over the test's row flags. Keep
    // test reads and writes separate from user preferences, including on macOS.
    std::optional<QTemporaryDir> testSettings;
    if (app.arguments().contains("--check-startup") || app.arguments().contains("--check-metal-wind")) {
        testSettings.emplace();
        if (!testSettings->isValid()) {
            qCritical() << "Cannot create test settings directory" << testSettings->errorString();
            return 1;
        }
        Settings::initializeSettingsDir(testSettings->path());
        Settings::setUserSetting("gribFilePath", testSettings->path());
    } else {
        Settings::initializeSettingsDir();
        Settings::initializeGribFilesDir();
    }

    //----------------------------------------------------------
    // Find application data files
    //----------------------------------------------------------
    foundAppData = Settings::findAppDataDir();
#ifdef Q_OS_MACOS
    if (app.arguments().contains("--check-metal-wind")) {
        if (!hasMetalDevice()) { qWarning() << "No Metal device"; return 77; }
        return checkMetalWind();
    }
#endif

   //----------------------------------------------------------
    // Fonts
    //----------------------------------------------------------
	Font::loadAllFonts();

	//----------------------------------------------------------
    // Load language
    //----------------------------------------------------------
    QTranslator trXygrib;
    QTranslator trSystem;

    // A. Degwerth [Cassidian]: added new parsing of command line options
    // added new Command line option "-Ini:<key>=<value>" to make it possible to replace
    // ini-entries via the command line.
    // e.g. zygrip.exe -Ini:appLanguage=ar starts zygrib always with the arabic UI
    bool openLatestGribFile = true;
	bool shiftsWindow = false;
    //--
    // check if we have commandline arguments which should replace some INI settings
    //--
    QStringList cmdLineArgs = QApplication::arguments();
    
    foreach(QString str, cmdLineArgs)
    {
		//qDebug() << "CommandLineArg: " << str;
		if (str.startsWith("-Ini:", Qt::CaseInsensitive))
		{
			// replace all "
			str.remove("\"");
			str.remove("-Ini:", Qt::CaseInsensitive);

			QStringList kv = str.split("=");
			if (kv.size() == 2)
			{
				// put the values into the ini
				Util::setSetting(kv[0].trimmed(),kv[1].trimmed());
				//qDebug() << "Overwrite INI:" << kv[0].trimmed() << "=" << kv[1].trimmed();
			}
		}
		else if (str == "-n")
		{
			openLatestGribFile = false;
		}
		else if (str == "-sw")
		{
			shiftsWindow = true;
		}
    }

    QString lang = Util::getSetting("appLanguage", "").toString();
    if (lang == "") {
		//----------------------------------------------------------
        // first call of XyGrib : choice language
		//----------------------------------------------------------
        DialogChooseLang langChooser (nullptr, "");
		langChooser.exec ();
        lang = langChooser.getLanguage();
        Util::setSetting("appLanguage", lang);
    }

    //-----------------------------------------------
    // Set language
    //-----------------------------------------------
    // Keep the existing translation file keys, including cz, gr and cn.
    const QHash<QString, QString> locales {
        {"fr", "fr_FR"}, {"fi", "fi_FI"}, {"de", "de_DE"}, {"ru", "ru_RU"},
        {"pl", "pl_PL"}, {"pt", "pt_PT"}, {"es", "es_ES"}, {"it", "it_IT"},
        {"nl", "nl_NL"}, {"cz", "cs_CZ"}, {"ar", "ar_EG"}, {"gr", "el_GR"},
        {"he", "he_IL"}, {"cn", "zh_CN"}
    };
    const QLocale locale(locales.value(lang, "en_US"));
    QLocale::setDefault(locale);
    if (locales.contains(lang)) {
        const auto translations = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
        if (trSystem.load(locale, "qtbase", "_", translations))
            QApplication::installTranslator(&trSystem);
        if (trXygrib.load(Util::pathTr(lang)))
            QApplication::installTranslator(&trXygrib);
        else
            qWarning() << "Missing translation" << lang;
    }
    QApplication::setLayoutDirection(locale.textDirection());

    //====================================================
    // Open main window
    //====================================================
	Util::setApplicationProxy ();

	MainWindow *win = new MainWindow (800, 600);
	assert (win);
	//-----------------------------------------------------
	if (shiftsWindow) {
		QRect rsz = QGuiApplication::primaryScreen()->geometry();
		int ws = rsz.width ();
		int hs = rsz.height ();
		int x = win->x ();
		int y = win->y ();
		int w = win->width ();
		int h = win->height ();
		int d = 20;
		if (x+w+d < ws)
			x += d;
		else
			x = 0;
		if (y+h+d < hs)
			y += d;
		else
			y = 0;
		win->move (x, y);
	}
	//---------------------
    win->show();
    //-------------------------------------------------------------------
    // Open file (command line parameter or last open)
    //-------------------------------------------------------------------
    // A. Degwerth [Cassidian] short modifications because the command line is parsed above
    QString filename;
    if (openLatestGribFile) {

		if (cmdLineArgs.size() > 1) {
			// find the last argument without "-"
			for(int i = 1; i < cmdLineArgs.size(); i++)
			{
				QString arg = cmdLineArgs[i];
				//qDebug() << "CommandLineArg: " << str;
				if (! arg.startsWith("-"))
				{
					filename = arg;
				}
			}
			if (!filename.isEmpty() && !QFile::exists(filename)) {
                if (cmdLineArgs.contains("--check-startup"))
                    return 1;
				filename = "";
			}
		}
		
		if (filename.isEmpty() && !cmdLineArgs.contains("--check-startup")) {
			filename = Util::getSetting("gribFileName", "").toString();
		}
		if (QFile::exists(filename))
		{
            // Cocoa may repaint the map synchronously while hiding the load dialog.
            struct LoadCheck : QObject {
                bool consistent = true;
                bool eventFilter(QObject *obj, QEvent *event) override {
                    if (event->type() == QEvent::Hide && qobject_cast<QProgressDialog *>(obj)) {
                        if (auto *map = qobject_cast<Terrain *>(obj->parent())) {
                            if (map->getMeteoFileType() == DATATYPE_GRIB && !map->getGriddedPlotter())
                                consistent = false;
                        }
                    }
                    return false;
                }
            } check;
            if (cmdLineArgs.contains("--check-startup"))
                qApp->installEventFilter(&check);
            win->openMeteoDataFile(filename);
            if (!check.consistent) {
                qCritical() << "GRIB map exposed before its plotter was ready";
                return 1;
            }
		}

	}
    if (cmdLineArgs.contains("--check-startup")) {
        const bool opened = filename.isEmpty() || win->windowTitle().endsWith(QFileInfo(filename).fileName());
        QTimer::singleShot(0, win, [win, opened, foundAppData, &trXygrib, &locales, lang]() {
            bool ok = opened && foundAppData && win->isVisible() && !win->grab().isNull()
                && (!locales.contains(lang) || !trXygrib.isEmpty());
            if (ok && QCoreApplication::arguments().contains("--check-window")) {
                win->resize(1280,720);
                auto *bar = win->findChild<MenuBar *>();
                auto *panel = win->findChild<BoardPanel *>();
                auto *timeline = win->findChild<DateChooser *>();
                auto *styleSelect = win->findChild<QComboBox *>("mapStyleSelect");
                auto *mapSelect = win->findChild<QComboBox *>("mapThemeSelect");
                auto *zoom = win->findChild<QFrame *>("mapZoom");
                auto *badge = win->findChild<QFrame *>("mapBadge");
                auto *scale = win->findChild<ColorScaleWidget *>();
                auto *wind = win->findChild<QAction *>("quickWind");
                ok = styleSelect && styleSelect->findData("marine") >= 0 && mapSelect && mapSelect->count() == 3 && bar && panel && timeline && zoom && badge && scale && wind && wind->isEnabled()
                    && bar->appearanceMenu->actions().size() == 3;
                if (ok) {
                    auto *popup = win->findChild<QMenu *>("mapContextMenu");
                    ok = popup && popup->font().pointSizeF() >= 15
                        && bar->acHelp_APropos->text().contains("MyGrib");
                    const auto steps = badge->findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly);
                    ok = ok && steps.size() == 2;
                    for (auto *step : steps)
                        ok = ok && !step->icon().isNull() && !step->property("symbol").toString().isEmpty();
                    // Check both directions while the handle is still held down.
                    auto *slider = timeline->findChild<QSlider *>();
                    auto *plot = win->findChild<Terrain *>()->getGriddedPlotter();
                    ok = ok && slider && slider->maximum() > 0 && plot;
                    if (ok) {
                        const int start = slider->value();
                        slider->setSliderDown(true);
                        for (int index : {start == 0 ? slider->maximum() : 0, start}) {
                            slider->setSliderPosition(index);
                            ok = ok && slider->isSliderDown() && bar->cbDatesGrib->currentIndex() == index
                                && plot->getCurrentDate() == bar->getDateGribById(index);
                        }
                        slider->setSliderDown(false);
                    }
                    const auto previous = Util::getSetting("mainAppearance","auto").toString();
                    for (auto *mode : bar->appearanceMenu->actions()) {
                        mode->trigger();
                        const auto key = mode->data().toString();
                        win->resize(key=="dark" ? 800 : 1280,720);
                        QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                        ok = ok && mapSelect->x()+mapSelect->width() == mapSelect->parentWidget()->width()-12
                            && mapSelect->y() == 12 && mapSelect->size() == styleSelect->size()
                            && mapSelect->width() >= 160 && mapSelect->height() >= 40
                            && styleSelect->x() == mapSelect->x()
                            && mapSelect->font().pointSizeF() >= 15 && styleSelect->font().pointSizeF() >= 15;
                        if (timeline->isVisible()) {
                            const QRect map = timeline->parentWidget()->rect();
                            ok = ok && timeline->geometry().bottom() == map.bottom()
                                && timeline->width() == map.width() && timeline->height() >= 71;
                        }
                        const QList<QWidget *> controls{panel,zoom,mapSelect,styleSelect,badge,scale,timeline};
                        for (auto *control : controls) {
                            if (!control->isVisible()) continue;
                            ok = ok && control->parentWidget() == zoom->parentWidget()
                                && control->parentWidget()->rect().contains(control->geometry());
                            for (auto *other : controls)
                                if (other != control && other->isVisible())
                                    ok = ok && !other->geometry().intersects(control->geometry());
                        }
                        ok = ok && wind->isVisible() == (key != "dark");
                        ok = ok && mapSelect->isVisible() && mapSelect->currentData() == key && mode->isChecked() && !win->grab().isNull();
                        if (key != "auto") {
                            const bool night = key == "dark";
                            ok = ok && timeline->property("dark").toBool() == night && MapTheme::dark() == night;
                            const QRgb sample = qRgba(100,200,50,175);
                            ok = ok && MapTheme::weather(qRgba(10,30,50,0),night) == qRgba(10,30,50,0);
                            ok = ok && MapTheme::weather(sample,night) == (night ? qRgba(72,144,36,175) : qRgba(181,237,154,175));
                        }
                    }
                    for (int i = 0; i < mapSelect->count(); ++i) {
                        mapSelect->activated(i);
                        ok = ok && mapSelect->currentIndex() == i && bar->appearanceMenu->actions().at(i)->isChecked()
                            && MapTheme::dark() == timeline->property("dark").toBool();
                    }
                    for (auto *mode : bar->appearanceMenu->actions())
                        if (mode->data().toString() == previous) mode->trigger();
                    const bool shown = panel->isVisible();
                    bar->acView_ShowBoardPanel->trigger();
                    ok = ok && panel->isVisible() != shown;
                    bar->acView_ShowBoardPanel->trigger();
                    const bool active = wind->isChecked();
                    wind->trigger();
                    ok = ok && wind->isChecked() != active && wind->isChecked() == bar->acView_WindColors->isChecked();
                    wind->trigger();
                    ok = ok && wind->isChecked() == active && panel->isVisible() == shown;
                    auto *terrain = win->findChild<Terrain *>();
                    auto *settle = terrain->findChild<QTimer *>("mapSettle");
                    QEventLoop loop;
                    QTimer::singleShot(160, &loop, &QEventLoop::quit);
                    loop.exec();
                    auto waitForZoom = [&] {
                        QElapsedTimer timeout;
                        timeout.start();
                        while (settle && settle->isActive() && timeout.elapsed() < 2000) {
                            QTimer::singleShot(20, &loop, &QEventLoop::quit);
                            loop.exec();
                        }
                    };
                    terrain->grab();
                    WindSymbols curve;
                    curve.trace({100,100}, [](QPointF at) {
                        return QPointF(5,(at.x()-100)/5);
                    });
                    ok = ok && curve.particles.size() == 1;
                    if (!curve.particles.isEmpty()) {
                        const auto &trail = curve.particles.first();
                        ok = ok && trail.position(8) == QPointF(100,100)
                            && trail.position(12) == QPointF(120,106)
                            && trail.position(9.5) == QPointF(107.5,100.5);
                    }
                    auto *settings = bar->menuMap->findChild<QAction *>("windStyleSettings");
                    ok = ok && settings;
                    for (int pass=0;settings && pass<3;++pass) {
                        QTimer::singleShot(0,terrain,[&] {
                            auto *box = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                            if (!box) { ok = false; return; }
                            auto choices = box->findChildren<QComboBox *>();
                            auto *slider = box->findChild<QSlider *>();
                            auto *barbs = box->findChild<QCheckBox *>();
                            auto *buttons = box->findChild<QDialogButtonBox *>();
                            if (choices.size()!=4 || !slider || !barbs || !buttons) {
                                ok = false;
                                box->reject();
                                return;
                            }
                            if (pass == 2) {
                                ok = ok && slider->value()==35 && barbs->isChecked();
                                for (auto *button : buttons->buttons())
                                    if (buttons->buttonRole(button)==QDialogButtonBox::ResetRole) button->click();
                            } else {
                                for (auto *choice : choices) choice->setCurrentIndex(choice->count()==2 ? 0 : 2);
                                slider->setValue(35);
                                barbs->setChecked(true);
                                terrain->grab();
                                auto &preview = terrain->getGriddedPlotter()->symbols;
                                ok = ok && preview.style == WindSymbols::Dynamic && !preview.particles.isEmpty()
                                    && preview.options.barbs && preview.options.duration()==1200
                                    && preview.options.spacing()==1.5 && preview.options.fps==30;
                            }
                            if (pass) box->accept(); else box->reject();
                        });
                        settings->trigger();
                        const auto &saved = terrain->getGriddedPlotter()->symbols.options;
                        ok = ok && saved.transparency == (pass==1 ? 35 : 0)
                            && saved.fps == (pass==1 ? 30 : 60) && saved.barbs == (pass==1);
                    }
                    const auto classic = terrain->grab().toImage();
                    for (int i : {1,2,0}) {
                        auto *style = bar->menuMap->findChild<QAction *>(QString("windStyle%1").arg(i));
                        if (!style) { ok = false; continue; }
                        style->trigger();
                        const auto image = terrain->grab().toImage();
                        ok = ok && style->isChecked() && (i == 0 ? image == classic : image != classic);
                        if (i == 2) {
                            QTimer::singleShot(1350, &loop, &QEventLoop::quit);
                            loop.exec();
                            ok = ok && terrain->grab().toImage() != image;
                        }
                    }
                    auto *shadow = bar->menuMap->findChild<QAction *>("coastShadowAction");
                    ok = ok && shadow && shadow->isCheckable();
                    auto *buildings = bar->menuMap->findChild<QAction *>("marineBuildings");
                    auto *layers = bar->menuMap->findChild<QMenu *>("marineLayers");
                    ok = ok && buildings && layers;
                    auto *simplify = bar->menuMap->findChild<QAction *>("offlineSimplify");
                    ok = ok && simplify && styleSelect->findData("offlineWorld") >= 0;
                    if (buildings && layers && simplify) {
                        const int original = styleSelect->currentIndex();
                        const bool rivers = bar->acMap_Rivers->isChecked();
                        const bool built = buildings->isChecked();
                        auto *quality = bar->acMap_GroupQuality->checkedAction();
                        const bool highRes = bar->acMap_Quality5->isEnabled();
                        // Check the initial menu before any user interaction.
                        for (int step = 0; step < styleSelect->count(); ++step) {
                            styleSelect->setCurrentIndex((original + step) % styleSelect->count());
                            const bool marine = styleSelect->currentData() != "classic";
                            const bool online = styleSelect->currentData() == "marine";
                            ok = ok && bar->menuQuality->isEnabled() == !marine
                                && layers->isEnabled() == online;
                            ok = ok && bar->menuQuality->menuAction()->isEnabled() == !marine
                                && bar->acMap_Rivers->isEnabled() == !marine
                                && simplify->isEnabled() == (marine && !online)
                                && buildings->isEnabled() == marine
                                && layers->menuAction()->isEnabled() == online
                                && shadow->isEnabled() && bar->acMap_CountriesBorders->isEnabled()
                                && bar->acMap_Rivers->isChecked() == rivers && buildings->isChecked() == built
                                && bar->acMap_GroupQuality->checkedAction() == quality
                                && bar->acMap_Quality5->isEnabled() == highRes;
                        }
                        styleSelect->setCurrentIndex(original);
                    }
                    if (shadow) {
                        const bool enabled = shadow->isChecked();
                        shadow->setChecked(false);
                        ok = ok && !terrain->grab().isNull();
                        shadow->setChecked(enabled);
                    }
                    const double initialScale = terrain->getProjection()->getScale();
                    terrain->slot_Zoom_In();
                    const double intermediate = terrain->getProjection()->getScale();
                    ok = ok && intermediate > initialScale && intermediate < initialScale * 1.3;
                    ok = ok && settle && settle->isActive() && !terrain->grab().isNull();
                    waitForZoom();
                    ok = ok && settle && !settle->isActive() && !terrain->grab().isNull();
                    ok = ok && qFuzzyCompare(terrain->getProjection()->getScale(), initialScale * 1.3);
                    // A zoom-out must render map pixels in the newly exposed margins.
                    const QPalette original = terrain->palette();
                    QPalette sentinel = original;
                    sentinel.setColor(QPalette::Window, Qt::magenta);
                    terrain->setPalette(sentinel);
                    terrain->slot_Zoom_Out();
                    const QImage preview = terrain->grab().toImage();
                    ok = ok && settle && settle->isActive() && !preview.isNull();
                    for (int x : {3, preview.width()-4})
                        ok = ok && preview.pixelColor(x, preview.height()/2) != QColor(Qt::magenta);
                    terrain->setPalette(original);
                    waitForZoom();
                    ok = ok && settle && !settle->isActive()
                        && qFuzzyCompare(terrain->getProjection()->getScale(), initialScale);
                    auto wheel = [terrain](int delta) {
                        QWheelEvent event(QPointF(50,50), QPointF(50,50), {}, QPoint(0,delta),
                                          Qt::NoButton, Qt::NoModifier, Qt::ScrollUpdate, false);
                        QCoreApplication::sendEvent(terrain, &event);
                    };
                    double anchorLon, anchorLat;
                    terrain->getProjection()->screen2map(50, 50, &anchorLon, &anchorLat);
                    auto anchored = [&] {
                        double lon, lat;
                        terrain->getProjection()->screen2map(50, 50, &lon, &lat);
                        return qAbs(lon - anchorLon) < 1e-7 && qAbs(lat - anchorLat) < 1e-7;
                    };
                    wheel(120);
                    ok = ok && anchored();
                    const double turningPoint = terrain->getProjection()->getScale();
                    wheel(-120);
                    waitForZoom();
                    ok = ok && anchored() && turningPoint > initialScale && !settle->isActive()
                        && terrain->getProjection()->getScale() < turningPoint;
                    // Check each menu action at Lelystad. A 0.1 degree step north
                    // has a different projected height in each cylindrical view.
                    const int originalStyle = styleSelect->currentIndex();
                    // Exercise the half-pixel offset when the canvas and window have opposite parity.
                    terrain->setFixedSize(901 - (win->width() % 2), 501 - (win->height() % 2));
                    for (int style : {0, 1, 2, 3}) {
                        styleSelect->setCurrentIndex(style);
                        styleSelect->activated(style);
                        auto *initial = terrain->getProjection();
                        initial->setScale(400);
                        initial->setMapPointInScreen(5.44, 52.54, initial->getW()/2, initial->getH()/2);
                        terrain->setProjection(initial);
                        const QPair<QAction *, int> projections[] = {
                            {bar->acMap_PROJ_MERCATOR, 66}, {bar->acMap_PROJ_MILLER, 54},
                            {bar->acMap_PROJ_CENTRAL_CYL, 108}, {bar->acMap_PROJ_EQU_CYL, 40},
                            {bar->acMap_PROJ_ZYGRIB, 48}
                        };
                        for (const auto &entry : projections) {
                            entry.first->trigger();
                            auto *p = terrain->getProjection();
                            const int cx = p->getW()/2, cy = p->getH()/2;
                            double lon, lat;
                            p->screen2map(cx, cy, &lon, &lat);
                            int i, j;
                            p->map2screen(5.54, 52.64, &i, &j);
                            if (style >= 2) {
                                MarineMap offline;
                                QImage testMap(p->getW(), p->getH(), QImage::Format_RGB32);
                                QPainter painter(&testMap);
                                if (!offline.render(p, painter, Qt::white, Qt::blue) || offline.places.isEmpty()
                                    || !offline.layerCredit.startsWith(" · Offline NL")
                                    || offline.layerCredit.contains(" · Auto") != (style == 3)) {
                                    qCritical() << "Offline map failed" << entry.first->text();
                                    ok = false;
                                }
                            }
                            if (!(std::abs(lon-5.44) < .0002 && std::abs(lat-52.54) < .0002
                                  && std::abs(i-cx-40) <= 1 && std::abs(cy-j-entry.second) <= 1)
                                || terrain->grab().isNull()) {
                                qCritical() << styleSelect->currentData() << entry.first->text()
                                            << lon << lat << i-cx << cy-j;
                                ok = false;
                            }
                        }
                    }
                    styleSelect->setCurrentIndex(originalStyle);
                    styleSelect->activated(originalStyle);
                    if (QCoreApplication::arguments().contains("--check-wind-default")) {
                        auto *drawer = win->findChild<Terrain *>()->getDrawer();
                        if (wind->isChecked()) wind->trigger();
                        ok = ok && drawer->isothermsEnabled();
                        wind->trigger();
                        ok = ok && !drawer->isothermsEnabled() && !bar->acView_Isotherms_2m->isChecked();
                        if (!active) wind->trigger();
                    }
                }
            }
            if (ok && QCoreApplication::arguments().contains("--check-ewam")) {
                // tests/ewam.cpp encodes (parameter + forecast hour) / 100 at the centre.
                auto *plotter=win->findChild<Terrain *>()->getGriddedPlotter();
                auto *reader=plotter ? plotter->getReader() : nullptr;
                ok = reader && reader->getNumberOfDates()==5;
                const auto run=QDateTime::fromString("2026-12-18T00:00:00Z",Qt::ISODate).toSecsSinceEpoch();
                for (int h=6;ok && h<=18;h+=3) {
                    auto matches = [&](int type,int parameter) {
                        auto *record=reader->getRecord(DataCode(type,LV_GND_SURF,0),run+h*3600);
                        return record && std::abs(record->getValueOnRegularGrid(1,1)-(parameter+h)/100.)<1e-5;
                    };
                    ok = matches(GRB_WAV_SIG_HT,3) && matches(GRB_WAV_DIR,14) && matches(GRB_WAV_PER,15);
                }
            }
            if (ok && QCoreApplication::arguments().contains("--check-meteotable")) {
                auto *plotter=win->findChild<Terrain *>()->getGriddedPlotter();
                auto *reader=plotter ? plotter->getReader() : nullptr;
                // The original fixtures include 10 E, 40 N. A regional
                // download needs an in-bounds point to avoid a modal warning.
                double lon=10,lat=40;
                if (reader && !reader->isPointInMap(lon,lat)) {
                    lon=(reader->getXmin()+reader->getXmax())/2;
                    lat=(reader->getYmin()+reader->getYmax())/2;
                }
                auto *dialog = reader ? win->openForecast(lon,lat,"Test") : nullptr;
                auto *view = dialog ? dialog->findChild<ForecastView *>() : nullptr;
                auto *grid = view ? view->findChild<QTableWidget *>() : nullptr;
                QTemporaryDir tmp;
                const auto csv = tmp.filePath("forecast.csv");
                const auto pdf = tmp.filePath("forecast.pdf");
                ok = grid && grid->columnCount() && grid->item(0,0)->text() != "–"
                    && tmp.isValid() && view->writeFile(csv,false) && view->writeFile(pdf,true)
                    && QFileInfo(pdf).size()>100 && QFileInfo(csv).size()>30;
                if (ok) {
                    if (QCoreApplication::arguments().contains("--check-forecast-units")) {
                        QFile exported(csv);
                        ok = exported.open(QIODevice::ReadOnly);
                        const auto columns = exported.readLine().trimmed().split(';');
                        const auto data = exported.readLine().trimmed().split(';');
                        ok = ok && columns.size() == 38 && data.size() == columns.size()
                            && columns.at(34).endsWith(" m")
                            && data.at(0) == "2007-03-23T15:00:00+03:00"
                            && data.at(1) == "18.0" && data.at(5) == "6.6"
                            && data.at(10) == "1.0" && data.at(11) == "90"
                            && data.at(12) == "55.4" && data.at(13) == "180"
                            && data.at(14).isEmpty() && data.at(17) == "3.3"
                            && data.at(20) == "4.9" && data.at(28) == "80.0"
                            && data.at(29) == "70.0" && data.at(30) == "41.0"
                            && data.at(31) == "9.0" && data.at(35) == "15.0";
                        if (!ok) qCritical() << "Unexpected forecast CSV" << columns << data;
                    }
                    if (QCoreApplication::arguments().contains("--check-profiles")) {
                        auto choose = [view](QString id){
                            auto *action = view->findChild<QAction *>("profile_"+id);
                            if (action) action->trigger();
                            return action && action->isChecked();
                        };
                        const int column = grid->currentColumn();
                        auto *header = grid->verticalHeader();
                        ok = ok && choose("sea") && !grid->isRowHidden(4) && grid->isRowHidden(0);
                        header->moveSection(header->visualIndex(11),0);
                        ok = ok && choose("weather") && header->logicalIndex(0) == 7
                            && choose("sailing") && !grid->isRowHidden(9) && choose("sea")
                            && header->logicalIndex(0) == 11 && grid->currentColumn() == column
                            && view->writeFile(csv,false) && view->writeFile(pdf,true);
                        QFile exported(csv);
                        ok = ok && exported.open(QIODevice::ReadOnly)
                            && exported.readLine().split(';').value(1).startsWith("Watertemperatuur")
                            && exported.readLine().split(';').value(1) == "13.0";
                        ok = ok && choose("personal") && header->logicalIndex(0) == 0;
                    }
                    grid->selectColumn(grid->columnCount()-1);
                    auto *appearance = dialog->findChild<QComboBox *>("forecastAppearance");
                    if (appearance) {
                        const int initial = appearance->currentIndex();
                        QColor lightWind;
                        for (int mode : {1,2,0,initial}) {
                            appearance->setCurrentIndex(mode);
                            QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                            const auto image = dialog->grab();
                            ok = ok && !image.isNull() && grid->currentColumn() == grid->columnCount()-1;
                            const QColor windColor = grid->item(0,0)->background().color();
                            ok = ok && grid->item(0,0)->foreground().color() == DataColors::getContrastedColor(windColor);
                            if (mode == 1) lightWind = windColor;
                            if (mode == 2) ok = ok && lightWind.lightness() > windColor.lightness();
                            if (mode != 0 && QCoreApplication::arguments().contains("--check-forecast-units")) {
                                // The marine fixture reports 5 m/s as 18 km/h in the table.
                                auto *plot = win->findChild<Terrain *>()->getGriddedPlotter();
                                ok = ok && windColor == QColor::fromRgb(MapTheme::weather(plot->getWindColor(5.,true),mode == 2));
                            }
                            if (mode != 0)
                                ok = ok && (grid->item(1,0)->foreground().color().lightness() < 128) == (mode == 1);
                        }
                    } else ok = false;
                    if (grid->columnCount()>1) {
                        QKeyEvent left(QEvent::KeyPress,Qt::Key_Left,Qt::NoModifier);
                        QKeyEvent right(QEvent::KeyPress,Qt::Key_Right,Qt::NoModifier);
                        QApplication::sendEvent(grid,&left);
                        ok = ok && grid->currentColumn() == grid->columnCount()-2;
                        QApplication::sendEvent(view->findChild<QComboBox *>(),&right);
                        ok = ok && grid->currentColumn() == grid->columnCount()-1;
                        // Qt on macOS marks ordinary arrows as keypad events.
                        QKeyEvent macLeft(QEvent::KeyPress,Qt::Key_Left,Qt::KeypadModifier);
                        QKeyEvent macRight(QEvent::KeyPress,Qt::Key_Right,Qt::KeypadModifier);
                        QApplication::sendEvent(dialog,&macLeft);
                        ok = ok && grid->currentColumn() == grid->columnCount()-2;
                        QApplication::sendEvent(dialog->windowHandle(),&macRight);
                        ok = ok && grid->currentColumn() == grid->columnCount()-1;
                        win->slotDateGribChanged_prev();
                        ok = ok && grid->currentColumn() == grid->columnCount()-2;
                    }
                }
            }
            qInfo() << "MyGrib startup" << qVersion() << lang << ok;
            QCoreApplication::exit(ok ? 0 : 1);
        });
        return app.exec();
    }
    //====================================================
    // TODO implement manual selection of data folder if appData not found
    if ( ! foundAppData ){
        // implement folder selection dialog via mainwindow method
    }


    return QApplication::exec();
}
