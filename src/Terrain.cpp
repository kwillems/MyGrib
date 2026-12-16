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

#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QCheckBox>
#include <QSlider>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include "MapTiming.h"
#include <QScopedValueRollback>
#include <iostream>
#include <cassert>

#include <QApplication>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QProgressDialog>
#include <QMessageBox>

#include "Terrain.h"
#include <cmath>
#include "Orthodromie.h"
#include "Font.h"
#include "DataQString.h"

//---------------------------------------------------------
// Constructeur
//---------------------------------------------------------
Terrain::Terrain (QWidget *parent, Projection *proj, std::shared_ptr<GshhsReader> gshhsReader)
    : QWidget(parent)
{
	setSizePolicy (QSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding));
    this->proj = proj;
	
    quality = 0;
    selX0 = selY0 = 0;
    selX1 = selY1 = 0;
	lastMouseX = -1;
	lastMouseY = -1;
    setAutoFillBackground (false);
	drawCartouche = false; // Interactive layer and time are shown in the map badge.
	
    frameClock.start();
    windFrame.setTimerType(Qt::PreciseTimer);
    windFrame.setSingleShot(true);
    connect(&windFrame, &QTimer::timeout, this, [this] { update(); });
    timerResize = new QTimer(this);
    assert(timerResize);
    timerResize->setSingleShot(true);
    connect(timerResize, SIGNAL(timeout()), this, SLOT(slotTimerResize()));
    
    timerZoomWheel = new QTimer(this);
    assert(timerZoomWheel);
    timerZoomWheel->setTimerType(Qt::PreciseTimer);
    timerZoomWheel->setInterval(16);
    connect(timerZoomWheel, SIGNAL(timeout()), this, SLOT(slotTimerZoomWheel()));

    backgroundPool.setMaxThreadCount(1);
    settleMap.setSingleShot(true);
    settleMap.setObjectName("mapSettle");
    settleMap.setParent(this);
    connect(&settleMap, &QTimer::timeout, this, [this] {
        if (timerZoomWheel->isActive()) settleMap.start(90);
        else finishMotion();
    });
    
	//---------------------------------------------------
	drawer = new MapDrawer(gshhsReader);
    connect(MarineMap::updates(), &QTimer::timeout, this, [this] {
        if (Util::getSetting("baseMap","classic").toString() != "marine") return;
        if (buildingMap) {
            finishMotion();
            return;
        }
        isEarthMapValid = false;
        mustRedraw = true;
        update();
    });
	assert(drawer);
	currentFileType = DATATYPE_NONE;
    
    //----------------------------------------------------------------------------
    showOrthodromie   = Util::getSetting("showOrthodromie", false).toBool();
    duplicateFirstCumulativeRecord = Util::getSetting("duplicateFirstCumulativeRecord", true).toBool();
    interpolateMissingRecords = Util::getSetting("interpolateMissingRecords", true).toBool();
    duplicateMissingWaveRecords = Util::getSetting("duplicateMissingWaveRecords", true).toBool();
    interpolateValues = Util::getSetting("interpolateValues", true).toBool();
    windArrowsOnGribGrid = Util::getSetting("windArrowsOnGribGrid", false).toBool();
    currentArrowsOnGribGrid = Util::getSetting("currentArrowsOnGribGrid", false).toBool();
    
    isEarthMapValid = false;
    mustRedraw = true;
 	mustShowSpecialZone = false;
	firstDrawingIsDone = false;
    isResizing = false;
	pleaseWait = false;
	
    //---------------------------------------------------------------
    griddedPlot = nullptr;
    taskProgress = nullptr;

    //---------------------------------------------------------------
	updateGraphicsParameters();
    setIsobarsStep(drawer->isobarsStep);
    
    isSelectionZoneEnCours = false;
	isDraggingMapEnCours = false;

    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
	
	createCrossCursor ();

    setMouseLeftSelect(true);
}
//-------------------------------------------
void Terrain::updateGraphicsParameters()
{            
    if (buildingMap) commitView(proj);
    drawer->updateGraphicsParameters();
	if (griddedPlot)
		griddedPlot->updateGraphicsParameters();
	isEarthMapValid = false;
	mustRedraw = true;
    update();
}
//-------------------------------------------------------
void Terrain::createCrossCursor ()
{            
	//---------------------------------------------------
	// Define new cross cursor, more visible
	//---------------------------------------------------
/*		* B=1 and M=1 gives black.
		* B=0 and M=1 gives white.
		* B=0 and M=0 gives transparent.
		* B=1 and M=0 gives an XOR'd result.*/
    QPixmap *crossBits = new QPixmap(32,32);
	QBitmap *crossMask = new QBitmap(32,32);
    crossBits->fill(Qt::color0);
 	crossMask->clear();
	QPainter pb (crossBits);
	QPainter pm (crossMask);
	QPen pen1(Qt::color1);
	pen1.setWidth(1);
	pb.setPen(pen1);
	pb.drawLine(6,16, 26,16);
	pb.drawLine(16,6, 16,26);
	pm.setPen(pen1);
	 // black
	pm.drawLine(6,16, 26,16);
	pm.drawLine(16,6, 16,26);
	// white
	pm.drawLine(6,15, 26,15);
	pm.drawLine(6,17, 26,17);
	
	pm.drawLine(15,6, 15,26);
	pm.drawLine(17,6, 17,26);
	
	pb.end();
	pm.end();

    crossBits->setMask(*crossMask);
    myCrossCursor = QCursor(*crossBits);
    
    int v = 180;
    selectColor     = QColor(v,v,v);
    setCursor(myCrossCursor);
}

//-------------------------------------------------------
// Tracé récursif de la route orthodromique
void Terrain::draw_OrthodromieSegment(QPainter &pnt,
                            double x0,double y0, double x1,double y1,
                            int recurs
                            )
{
    if (recurs > 100)
        return;
    Orthodromie *ortho;
    int i0,j0, i1,j1, im,jm;
    double eps = 0.5;
    if (y0 > 90-eps) y0 = 90-eps;
    if (y0 <-90+eps) y0 =-90+eps;
    if (y1 > 90-eps) y1 = 90-eps;
    if (y1 <-90+eps) y1 =-90+eps;
    
    if (fabs(x0-x1)>180)  // il faut faire le tour du monde par derrière
    {
        if (x0 < x1) {
            draw_OrthodromieSegment(pnt, x1-360,y1, x0,y0, recurs+1);
            draw_OrthodromieSegment(pnt, x0+360,y0, x1,y1, recurs+1);
        }
        else {
            draw_OrthodromieSegment(pnt, x0-360,y0, x1,y1, recurs+1);
            draw_OrthodromieSegment(pnt, x1+360,y1, x0,y0, recurs+1);
        }
    }
    else
    {
        proj->map2screen(x0, y0, &i0, &j0);
        proj->map2screen(x1, y1, &i1, &j1);
        if (abs(i0-i1) > 10)
        {
            double xm, ym;
            
            ortho = new Orthodromie(x0, y0, x1, y1);
            ortho->getMidPoint(&xm, &ym);
            delete ortho;
            ortho = nullptr;
            
            xm *= 180.0/M_PI;
            ym *= 180.0/M_PI;
            while (ym > 90)
                ym -= 180;
            while (ym < -90)
                ym += 180;
            proj->map2screen(xm, ym, &im, &jm);
            //printf("%5d: (%5d %5d) (%5d %5d) (%5d %5d)      %f %f   %f %f\n",recurs,i0,j0, im,jm, i1,j1,x0,y0,x1,y1);
            draw_OrthodromieSegment(pnt, x0,y0, xm,ym, recurs+1);
            draw_OrthodromieSegment(pnt, xm,ym, x1,y1, recurs+1);
        }
        else {
                pnt.drawLine(i0,j0, i1,j1);
        }
    }
}

//-------------------------------------------------------
void Terrain::draw_Orthodromie(QPainter &pnt)
{
    draw_OrthodromieSegment(pnt, selX0, selY0, selX1, selY1);
}

//---------------------------------------------------------
void Terrain::indicateWaitingMap()
{
    pleaseWait = true;   // Affiche un message d'attente
}

//-------------------------------------------------------
void Terrain::setProjection(Projection *proj)
{ 
    timerZoomWheel->stop();
    remainingZoom = 0;
    commitView(proj);
}

Terrain::~Terrain()
{
    cancelBackground();
    backgroundPool.waitForDone();
}

void Terrain::cancelBackground()
{
    ++backgroundRevision;
    buildingMap = false;
    backgroundPool.clear();
}

void Terrain::finishMotion()
{
    cancelBackground();
    if (isResizing || !drawer->imgAll) {
        setProjection(proj);
        return;
    }
    auto frame = std::make_shared<MapDrawer::Background>();
    const auto density = devicePixelRatioF();
    auto paint = drawer->prepareBackground(proj, density, frame);
    if (!paint) {
        setProjection(proj);
        return;
    }
    buildingMap = true;
    const auto revision = backgroundRevision;
    backgroundPool.start([this, paint = std::move(paint), frame, revision, density] {
        paint();
        // Only the GUI thread touches widgets, live projection and pixmaps.
        QMetaObject::invokeMethod(this, [this, frame, revision, density] {
            if (revision != backgroundRevision) return;
            setProjection(proj);
            if (!frame->map.active || frame->earth.isNull() || density != devicePixelRatioF()) return;
            auto pixmap = QPixmap::fromImage(std::move(frame->earth));
            if (pixmap.isNull()) return;
            delete drawer->imgEarth;
            drawer->staticOverlay = {};
            drawer->imgEarth = new QPixmap(std::move(pixmap));
            drawer->marine = std::move(frame->map);
            drawer->coastShadow = std::move(frame->shadow);
            isEarthMapValid = true;
        }, Qt::QueuedConnection);
    });
}

void Terrain::commitView(Projection *proj)
{
    cancelBackground();
    indicateWaitingMap();
    settleMap.stop();
    motionOverview = {};
    previewOffset = {};
    previewScale = 1;
    this->proj = proj;
    proj->setScreenSize( width(), height());
	
    Util::setSetting("projectionCX", proj->getCX(), false);
    Util::setSetting("projectionCY", proj->getCY(), false);
    Util::setSetting("projectionScale",  proj->getScale());	
	
	QList<POI*> lpois = getListPOIs();
	for (auto lpoi : lpois) {
		lpoi->setProjection(proj);
	}
    isEarthMapValid = false;
	mustRedraw = true;
    update();
}

//=========================================================
void Terrain::setDrawRivers(bool b) {
    if (drawer->showRivers != b) {
        drawer->staticOverlay = {};
        drawer->showRivers = b;
        Util::setSetting("showRivers", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setDrawLonLatGrid(bool b) {
    if (drawer->showLonLatGrid != b) {
        drawer->staticOverlay = {};
        drawer->showLonLatGrid = b;
        Util::setSetting("showLonLatGrid", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::slotTemperatureLabels(bool b) {
    if (drawer->showTemperatureLabels != b) {
        drawer->showTemperatureLabels = b;
        Util::setSetting("showTemperatureLabels", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setDrawOrthodromie(bool b) {
    if (showOrthodromie != b) {
        showOrthodromie = b;
        Util::setSetting("showOrthodromie", b);
        mustRedraw = false;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setDrawCountriesBorders(bool b) {
    if (drawer->showCountriesBorders != b) {
        drawer->staticOverlay = {};
        drawer->showCountriesBorders = b;
        Util::setSetting("showCountriesBorders", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setCountriesNames(bool b) {
    if (drawer->showCountriesNames != b) {
        drawer->staticOverlay = {};
        drawer->showCountriesNames = b;
        Util::setSetting("showCountriesNames", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setCitiesNamesLevel  (int level) {
    if (drawer->showCitiesNamesLevel != level) {
        drawer->staticOverlay = {};
        drawer->showCitiesNamesLevel = level;
        Util::setSetting("showCitiesNamesLevel", level);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setWaveArrowsType  (int type) {
    if (drawer->showWaveArrowsType != type) {
        drawer->showWaveArrowsType = type;
        Util::setSetting("waveArrowsType", type);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setMapQuality (int q) {
    indicateWaitingMap();
    if (quality != q) {
        if (drawer->gshhsReader.get() == nullptr)
            return;
        quality = q;
        pleaseWait = true;
        //update();
        QCursor oldcursor = cursor();
        setCursor(Qt::WaitCursor);
            drawer->gshhsReader.get()->setUserPreferredQuality(q);
            isEarthMapValid = false;
            update();
        setCursor(oldcursor);
        pleaseWait = false;
    }
}
//-------------------------------------------------------
void Terrain::setDuplicateMissingWaveRecords (bool b) {
    if (duplicateMissingWaveRecords != b) {
        duplicateMissingWaveRecords = b;
        Util::setSetting("duplicateMissingWaveRecords", b);
	    griddedPlot->duplicateMissingWaveRecords (b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setDuplicateFirstCumulativeRecord (bool b) {
    if (duplicateFirstCumulativeRecord != b) {
        duplicateFirstCumulativeRecord = b;
        Util::setSetting("duplicateFirstCumulativeRecord", b);
	    griddedPlot->duplicateFirstCumulativeRecord (b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setInterpolateMissingRecords (bool b) {
    if (interpolateMissingRecords != b) {
        interpolateMissingRecords = b;
        Util::setSetting("interpolateMissingRecords", b);
	    griddedPlot->interpolateMissingRecords (b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setInterpolateValues (bool b) {
    if (interpolateValues != b) {
        interpolateValues = b;
        Util::setSetting("interpolateValues", b);
	    griddedPlot->setInterpolateValues (b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setWindArrowsOnGribGrid (bool b) {
    if (windArrowsOnGribGrid != b) {
        windArrowsOnGribGrid = b;
        Util::setSetting("windArrowsOnGribGrid", b);
	    griddedPlot->setWindArrowsOnGrid (b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setColorMapData (const DataCode &dtc)
{
	//DBGQS (DataCodeStr::toString (dtc));
    if (drawer)
    {
		Util::setSetting ("colorMapData", DataCodeStr::serialize(dtc));
        drawer->setColorMapData (dtc);
        if (griddedPlot!=nullptr && griddedPlot->isReaderOk()) {
			griddedPlot->setUseJetStreamColorMap (
						Util::getSetting("useJetStreamColorMap", false).toBool());
			griddedPlot->setUseGustColorAbsolute (
						Util::getSetting("useAbsoluteGustSpeed", false).toBool());
		}
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setCurrentArrowsOnGribGrid (bool b) {
    if (currentArrowsOnGribGrid != b) {
        currentArrowsOnGribGrid = b;
        Util::setSetting("currentArrowsOnGribGrid", b);
	    griddedPlot->setCurrentArrowsOnGrid (b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setColorMapSmooth (bool b) {
    if (drawer->colorMapSmooth != b) {
        drawer->colorMapSmooth = b;
        Util::setSetting("colorMapSmooth", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setDrawCurrentArrows (bool b) {
    if (drawer->showCurrentArrows != b) {
        drawer->showCurrentArrows = b;
        Util::setSetting("showCurrentArrows", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
static WindSymbols::Options loadWindOptions()
{
    auto index = [](const char *key) { return qBound(0,Util::getSetting(key,1).toInt(),2); };
    return {index("particleDensity"),index("particleLength"),index("particleSpeed"),
            qBound(0,Util::getSetting("particleTransparency",0).toInt(),100),
            Util::getSetting("particleFps",60).toInt()==30 ? 30 : 60,
            Util::getSetting("particleBarbs",false).toBool()};
}

void Terrain::editWindOptions(bool nl)
{
    QDialog box(this);
    box.setWindowTitle(nl ? "Dynamische wind" : "Animated wind");
    auto *form = new QFormLayout(&box);
    auto combo = [&](QString label, QStringList items) {
        auto *c = new QComboBox;
        c->addItems(items);
        form->addRow(label,c);
        return c;
    };
    auto *density = combo(nl ? "Dichtheid" : "Density",
                          {nl ? "Weinig" : "Low", nl ? "Normaal" : "Normal", nl ? "Veel" : "High"});
    auto *length = combo(nl ? "Spoorlengte" : "Trail length",
                         {nl ? "Kort" : "Short", nl ? "Normaal" : "Normal", nl ? "Lang" : "Long"});
    auto *speed = combo(nl ? "Bewegingssnelheid" : "Motion speed", {"50%", "100%", "150%"});
    auto *alpha = new QSlider(Qt::Horizontal);
    alpha->setRange(0,100);
    auto *percent = new QLabel;
    auto *row = new QHBoxLayout;
    row->addWidget(alpha);
    row->addWidget(percent);
    form->addRow(nl ? "Transparantie" : "Transparency",row);
    auto *fps = combo(nl ? "Beeldfrequentie" : "Frame rate", {"30 fps","60 fps"});
    auto *barbs = new QCheckBox(nl ? "Ook klassieke windveren tonen" : "Also show classic wind barbs");
    form->addRow(barbs);
    form->addRow(new QLabel(nl ? "Deze instellingen gelden voor de stijl Dynamisch."
                              : "These settings apply to the Dynamic style."));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *reset = buttons->addButton(nl ? "Standaardwaarden" : "Restore defaults",QDialogButtonBox::ResetRole);
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&box,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&box,&QDialog::reject);

    const auto original = loadWindOptions();
    const bool arrows = drawer->showWindArrows, feathers = drawer->showBarbules;
    const auto style = griddedPlot ? griddedPlot->symbols.style : WindSymbols::Classic;
    auto current = [&] {
        return WindSymbols::Options{density->currentIndex(),length->currentIndex(),speed->currentIndex(),
                                    alpha->value(),fps->currentIndex() ? 60 : 30,barbs->isChecked()};
    };
    bool loading = false;
    auto preview = [&] {
        if (loading) return;
        percent->setText(QString::number(alpha->value())+"%");
        if (!griddedPlot) return;
        auto &symbols = griddedPlot->symbols;
        auto options = current();
        if (symbols.options.fps != options.fps) lastPaint = 0;
        mustRedraw |= !drawer->showWindArrows || !drawer->showBarbules ||
                      symbols.style != WindSymbols::Dynamic || symbols.options.density != options.density ||
                      symbols.options.barbs != options.barbs;
        drawer->showWindArrows = drawer->showBarbules = true;
        symbols.style = WindSymbols::Dynamic;
        symbols.options = options;
        update();
    };
    auto populate = [&](WindSymbols::Options o) {
        loading = true;
        density->setCurrentIndex(o.density);
        length->setCurrentIndex(o.length);
        speed->setCurrentIndex(o.speed);
        alpha->setValue(o.transparency);
        fps->setCurrentIndex(o.fps == 60);
        barbs->setChecked(o.barbs);
        loading = false;
        preview();
    };
    for (auto *c : {density,length,speed,fps})
        connect(c,&QComboBox::currentIndexChanged,&box,preview);
    connect(alpha,&QSlider::valueChanged,&box,preview);
    connect(barbs,&QCheckBox::toggled,&box,preview);
    connect(reset,&QPushButton::clicked,&box,[&]{ populate({}); });
    populate(original);
    const bool save = box.exec() == QDialog::Accepted;
    const auto options = save ? current() : original;
    if (save) {
        Util::setSetting("particleDensity",options.density);
        Util::setSetting("particleLength",options.length);
        Util::setSetting("particleSpeed",options.speed);
        Util::setSetting("particleTransparency",options.transparency);
        Util::setSetting("particleFps",options.fps);
        Util::setSetting("particleBarbs",options.barbs);
    }
    drawer->showWindArrows = arrows;
    drawer->showBarbules = feathers;
    if (griddedPlot) {
        griddedPlot->symbols.style = style;
        griddedPlot->symbols.options = options;
    }
    lastPaint = 0;
    mustRedraw = true;
    update();
}

void Terrain::chooseWindStyle(int index)
{
    Util::setSetting("windSymbolStyle",index);
    if (griddedPlot) griddedPlot->symbols.style = WindSymbols::Style(index);
    mustRedraw = true;
    update();
}

void Terrain::setDrawWindArrows (bool b) {
    if (drawer->showWindArrows != b) {
        drawer->showWindArrows = b;
        Util::setSetting("showWindArrows", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setBarbules (bool b) {
    if (drawer->showBarbules != b) {
        drawer->showBarbules = b;
        Util::setSetting("showBarbules", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setThinArrows (bool b) {
	bool actual = Util::getSetting("thinWindArrows", false).toBool();
    if (actual != b) {
        Util::setSetting("thinWindArrows", b);
		if (griddedPlot) {
			griddedPlot->updateGraphicsParameters ();
		}
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setGribGrid (bool b) {
    if (drawer->showGribGrid != b) {
        drawer->showGribGrid = b;
        Util::setSetting("showGribGrid", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setPressureMinMax (bool b) {
    if (drawer->showPressureMinMax != b) {
        drawer->showPressureMinMax = b;
        Util::setSetting("showPressureMinMax", b);
        mustRedraw = true;
        update();
    }
}

//-------------------------------------------------------
void Terrain::setDrawIsobars (bool b) {
    if (drawer->showIsobars != b) {
        drawer->showIsobars = b;
        Util::setSetting("showIsobars", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setIsobarsStep (double step)
{
    if (drawer->isobarsStep != step) {
        Util::setSetting("isobarsStep", step);
        drawer->isobarsStep = step;
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setDrawIsobarsLabels (bool b) {
    if (drawer->showIsobarsLabels != b) {
        drawer->showIsobarsLabels = b;
        Util::setSetting("showIsobarsLabels", b);
        mustRedraw = true;
        update();
    }
}
//=============================================================
void Terrain::setDrawIsotherms0 (bool b) {
    if (drawer->showIsotherms0 != b) {
        drawer->showIsotherms0 = b;
        Util::setSetting("showIsotherms0", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setIsotherms0Step (double step)
{
    if (drawer->isotherms0Step != step) {
        Util::setSetting("isotherms0Step", step);
        drawer->isotherms0Step = step;
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setDrawIsotherms0Labels (bool b) {
    if (drawer->showIsotherms0Labels != b) {
        drawer->showIsotherms0Labels = b;
        Util::setSetting("showIsotherms0Labels", b);
        mustRedraw = true;
        update();
    }
}
//=================================================================
void Terrain::setIsotherms_Altitude (Altitude alt)
{
    if (drawer->isothermsAltitude != alt) {
        drawer->isothermsAltitude = alt;
		//DBGQS (AltitudeStr::toString (alt));
        Util::setSetting (drawer->isothermKey("isothermsAltitude"), AltitudeStr::serialize(alt));
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setDrawIsotherms (bool b) {
    if (drawer->showIsotherms != b) {
        drawer->showIsotherms = b;
        Util::setSetting(drawer->isothermKey("showIsotherms"), b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setIsotherms_Step (double step)
{
    if (drawer->isotherms_Step != step) {
		Util::setSetting("isotherms_Step", step);
		drawer->isotherms_Step = step;
		mustRedraw = true;
		update();
    }
}
//-------------------------------------------------------
void Terrain::setDrawIsotherms_Labels (bool b) {
    if (drawer->showIsotherms_Labels != b) {
        drawer->showIsotherms_Labels = b;
        Util::setSetting("showIsotherms_Labels", b);
        mustRedraw = true;
        update();
    }
}
//=================================================================
void Terrain::setLinesThetaE_Altitude (Altitude alt)
{
    if (drawer->linesThetaEAltitude != alt) {
        drawer->linesThetaEAltitude = alt;
		DBGQS (AltitudeStr::toString (alt));
        Util::setSetting ("linesThetaEAltitude", AltitudeStr::serialize(alt));
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setDrawLinesThetaE (bool b) {
    if (drawer->showLinesThetaE != b) {
        drawer->showLinesThetaE = b;
        Util::setSetting("showLinesThetaE", b);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setLinesThetaE_Step (double step) {
    if (drawer->linesThetaE_Step != step) {
		Util::setSetting("linesThetaE_Step", step);
		drawer->linesThetaE_Step = step;
		mustRedraw = true;
		update();
    }
}
//-------------------------------------------------------
void Terrain::setDrawLinesThetaE_Labels (bool b) {
    if (drawer->showLinesThetaE_Labels != b) {
        drawer->showLinesThetaE_Labels = b;
        Util::setSetting("showLinesThetaE_Labels", b);
        mustRedraw = true;
        update();
    }
}

//=================================================================
bool  Terrain::getSelectedRectangle(double *x0, double *y0, double *x1, double *y1)
{
    if (selX0!=selX1 && selY0!=selY1)
    {   // Si nécessaire, réoriente le rectangle sélectionné
        if (selX0 > selX1) {
            *x0 = selX1;
            *x1 = selX0;
        }
        else {
            *x0 = selX0;
            *x1 = selX1;
        }
        if (selY0 < selY1) {
            *y0 = selY0;
            *y1 = selY1;
        }
        else {
            *y0 = selY1;
            *y1 = selY0;
        }
        return true;
    }
    else {
        return false;
    }
}
//---------------------------------------------------------
bool  Terrain::getSelectedLine(double *x0, double *y0, double *x1, double *y1)
{
    *x0 = selX0;
    *x1 = selX1;
    *y0 = selY0;
    *y1 = selY1;
    return true;
}
//---------------------------------------------------------
bool  Terrain::getGribFileRectangle(double *x0, double *y0, double *x1, double *y1)
{
	if (griddedPlot) {
		if (griddedPlot->isReaderOk()) {
			return griddedPlot->getReader()->getZoneExtension (x0,y0, x1,y1);
		}
	}
    return false;
}

//---------------------------------------------------------
// Grib files or ...
//---------------------------------------------------------
FileDataType Terrain::loadMeteoDataFile (const QString& fileName, bool zoom)
{
    if (buildingMap) commitView(proj);
    indicateWaitingMap();
	currentFileType = DATATYPE_NONE;
	bool ok = false;
	
	taskProgress = new LongTaskProgress (this);
	assert (taskProgress);
	taskProgress->continueDownload = true;
	
    if (griddedPlot != nullptr) {
		delete griddedPlot;
        griddedPlot = nullptr;
	}
	taskProgress->setMessage (LongTaskMessage::LTASK_OPEN_FILE);
	taskProgress->setValue (0);
    //--------------------------------------------------------
    // Ouverture du fichier
    //--------------------------------------------------------
    int nbrecs;
    {
	    ZUFILE *file = zu_open (qPrintable(fileName), "rb", ZU_COMPRESS_AUTO);
        if (file == nullptr) {
        	erreur("Can't open file: %s", qPrintable(fileName));
			taskProgress->setVisible (false);
			delete taskProgress;
            taskProgress = nullptr;
	        return DATATYPE_NONE;
		}
		GribReader r;
	    QObject::connect(taskProgress, &LongTaskProgress::canceled, &r, &LongTaskMessage::cancel);
		nbrecs = r.countGribRecords (file);
		zu_close(file);
	}

    //----------------------------------------------
    GriddedPlotter  *griddedPlot_Temp = nullptr;
	if (nbrecs>0 && !ok && taskProgress->continueDownload) {	// try to load a GRIB file
		//DBGQS("try to load a GRIB file: "+fileName);
		taskProgress->setWindowTitle (tr("Open file")+" GRIB");
		taskProgress->setVisible (true);
		taskProgress->setValue (0);
		griddedPlot_Temp = new GribPlot ();
		assert(griddedPlot_Temp);
		griddedPlot_Temp->loadFile (fileName, taskProgress, nbrecs);    // GRIB file ?
		if (griddedPlot_Temp->isReaderOk()) {
			currentFileType = DATATYPE_GRIB;
			ok = true;
		}
		else {
			delete griddedPlot_Temp;
            griddedPlot_Temp = nullptr;
		}
	}
	taskProgress->setVisible (false);
	
	griddedPlot = griddedPlot_Temp;
    if (griddedPlot) griddedPlot->symbols.options = loadWindOptions();
    if (griddedPlot) griddedPlot->symbols.style = WindSymbols::Style(
        qBound(0,Util::getSetting("windSymbolStyle",0).toInt(),2));
	if (ok) {	// initializes data plotter
		switch (currentFileType) {
			case DATATYPE_GRIB :
				griddedPlot_Temp->setInterpolateValues (interpolateValues);
				griddedPlot_Temp->setWindArrowsOnGrid  (windArrowsOnGribGrid);
				griddedPlot_Temp->setCurrentArrowsOnGrid  (currentArrowsOnGribGrid);
				griddedPlot_Temp->interpolateMissingRecords (interpolateMissingRecords);
				griddedPlot_Temp->duplicateFirstCumulativeRecord (duplicateFirstCumulativeRecord);
				griddedPlot_Temp->duplicateMissingWaveRecords (duplicateMissingWaveRecords);
				griddedPlot_Temp->setCurrentDateClosestFromNow ();
				griddedPlot_Temp->setUseJetStreamColorMap (
								Util::getSetting("useJetStreamColorMap", false).toBool());
				griddedPlot_Temp->setUseGustColorAbsolute (
								Util::getSetting("useAbsoluteGustSpeed", false).toBool());

				break;
			default :
				break;
		}
	}
	else {
		//DBG("ERROR: unknown file type");
	}
	
	isSelectionZoneEnCours = false;
	isDraggingMapEnCours = false;
    selX0 = selY0 = 0;
    selX1 = selY1 = 0;
    isEarthMapValid = false;
	mustRedraw = true;
    if (zoom) {
        zoomOnFileZone();    // Zoom sur la zone couverte par le fichier GRIB
    }

    drawer -> initGraphicsParameters(); // reset the map drawer to app settings

    update();

	bool cancelled = ! taskProgress->continueDownload;
	delete taskProgress;
    taskProgress = nullptr;
	
	if (cancelled)
		return DATATYPE_CANCELLED;

    return currentFileType;
}

//---------------------------------------------------------
GriddedPlotter *Terrain::getGriddedPlotter ()
{
    if (currentFileType == DATATYPE_GRIB) {
		return griddedPlot;
    }
    return nullptr;
}

//---------------------------------------------------------
void   Terrain::closeMeteoDataFile()
{
    if (griddedPlot != nullptr) {
		delete griddedPlot;
        griddedPlot = nullptr;
	}
	currentFileType = DATATYPE_NONE;
	mustRedraw = true;
    update();
}

//---------------------------------------------------------
void Terrain::zoomOnFileZone ()
{
	double x0,y0, x1,y1;
	bool ok = false;
    if (currentFileType == DATATYPE_GRIB) {
        if (griddedPlot!=nullptr && griddedPlot->isReaderOk()) {
			ok = griddedPlot->getReader()->getZoneExtension(&x0,&y0, &x1,&y1);
		}
    }

	if (ok)	{
		this->zoomOnZone (x0, y0, x1, y1);
	}
}
//---------------------------------------------------------
void  Terrain::setSpecialZone  (double x0, double y0, double x1, double y1)
{
	double tmp;
	if (x0 > y0) {
		tmp=x0; x0=x1; x1=tmp;
	}
	if (y0 > y0) {
		tmp=y0; y0=y1; y1=tmp;
	}
	specialZoneX0 = x0;
	specialZoneY0 = y0;
	specialZoneX1 = x1;
	specialZoneY1 = y1;

    // we need to show the special zone after selecting it
    zoomOnZone(x0, y0, x1, y1);
}

//---------------------------------------------------------
void  Terrain::showSpecialZone (bool b)
{
 	mustShowSpecialZone = b;
}

//---------------------------------------------------------
void Terrain::zoomOnZone (double x0, double y0, double x1, double y1)
{
	DBG("zoom on x0 %f x1 %f\n", x0, x1);
	double mh, mv;
	if (x0 > x1) {
		x0 -= 360.;
		DBG("NEW zoom on x0 %f x1 %f\n", x0, x1);
	}
	mh = fabs(x0-x1)*0.05;
	mv = fabs(y0-y1)*0.05;
	proj->setVisibleArea (x0-mh,y0-mv, x1+mh,y1+mv);
	setProjection (proj);
}

//---------------------------------------------------------
void Terrain::slotMustRedraw()
{
    if (buildingMap) commitView(proj);
    indicateWaitingMap();
    isEarthMapValid = false;
	mustRedraw = true;
    update();
}
//---------------------------------------------------------
void Terrain::setCurrentDate(time_t t)
{
    if (griddedPlot->getCurrentDate() != t)
    {
        indicateWaitingMap();
        griddedPlot->setCurrentDate(t);
		mustRedraw = true;
        update();
    }
}


//---------------------------------------------------------
// Events
//---------------------------------------------------------
//---------------------------------------------------------
void Terrain::enterEvent (QEvent * /*e*/) {
//printf("enter\n");
    enterCursor = cursor();
    setCursor(primaryCursor);
}
//---------------------------------------------------------
void Terrain::leaveEvent (QEvent * e) {
//printf("leave\n");
	emit mouseLeave (e);
    setCursor(enterCursor);
}

//---------------------------------------------------------
void  Terrain::keyPressEvent (QKeyEvent *e)
{
//printf("Terrain::keyPressEvent\n");
	keyModifiers = e->modifiers();
    if (keyModifiers == Qt::ControlModifier) {
        setCursor(controlCursor);
    }
    else if (keyModifiers == Qt::ShiftModifier) {
        setCursor(shiftCursor);
    }
    else {
        setCursor(primaryCursor);
    }
}
//---------------------------------------------------------
void  Terrain::keyReleaseEvent (QKeyEvent *e)
{
//printf("keyReleaseEvent\n");
	keyModifiers = e->modifiers();
    if (keyModifiers == Qt::ControlModifier) {
        setCursor(controlCursor);
    }
    else if (keyModifiers == Qt::ShiftModifier) {
        setCursor(shiftCursor);
    }
    else {
        setCursor(primaryCursor);
    }
}
//---------------------------------------------------------
// Keep projection coordinates current for cursor readouts, but defer the
// expensive redraw and settings writes until the gesture settles.
void Terrain::previewMotion(QPointF shift, double factor)
{
    if (buildingMap) cancelBackground();
    if (!drawer->imgAll || isResizing) {
        commitView(proj);
        return;
    }
    previewOffset = previewOffset * factor + shift;
    previewScale *= factor;
    if (previewScale < 0.55 || previewScale > 2.5 ||
        qAbs(previewOffset.x()) > width() / 2 || qAbs(previewOffset.y()) > height() / 2) {
        commitView(proj);
        return;
    }
    settleMap.start(90);
    update();
}

void Terrain::zoomMap(double factor, QPointF anchorOffset)
{
    zoomAnchorOffset = anchorOffset;
    // Interpolate logarithmic scale so that equal steps feel the same
    // at every zoom level. Drop residual motion on direction reversal.
    const double step = std::log(factor);
    const bool starting = !timerZoomWheel->isActive();
    if (starting || remainingZoom * step < 0)
        remainingZoom = 0;
    remainingZoom = qBound(-1.5, remainingZoom + step, 1.5);
    zoomTimeLeft = 128;
    if (starting) {
        zoomClock.start();
        timerZoomWheel->start();
        slotTimerZoomWheel();
    }
}

void Terrain::wheelEvent(QWheelEvent *e)
{
    const int delta = e->angleDelta().y();
    if (!delta) {
        e->ignore();
        return;
    }
    zoomMap(std::pow(1.24, qBound(-4., delta / 120., 4.)),
            e->position() - QPointF(width() / 2., height() / 2.));
}

void Terrain::slotTimerZoomWheel()
{
    // Quadratic ease-out. Use elapsed time to catch up after slow frames.
    if (!timerZoomWheel->isActive()) return;
    const int elapsed = qMax(8, int(zoomClock.restart()));
    const int next = qMax(0, zoomTimeLeft - elapsed);
    const double fraction = double(next) / zoomTimeLeft;
    const double tail = remainingZoom * fraction * fraction;
    const double before = proj->getScale();
    const double factor = std::exp(remainingZoom - tail);
    if (zoomAnchorOffset.isNull())
        proj->zoom(factor);
    else {
        const auto anchor = zoomAnchorOffset + QPointF(width() / 2., height() / 2.);
        proj->zoomAt(factor, anchor.x(), anchor.y());
    }
    remainingZoom = tail;
    zoomTimeLeft = next;
    if (!next || proj->getScale() == before) {
        timerZoomWheel->stop();
        remainingZoom = 0;
    }
    const double ratio = proj->getScale() / before;
    previewMotion(zoomAnchorOffset * (1 - ratio), ratio);
}

void Terrain::mousePressEvent (QMouseEvent * e) {
//printf("press\n");
    if (e->button() == Qt::LeftButton)
    {
        // Début de sélection de zone rectangulaire
		if (e->modifiers() == Qt::ControlModifier) {
		// TODO use  tiles to drag map
            setCursor(controlCursorClick);

            if (isMouseLeftSelect) {
                isDraggingMapEnCours = true;
            } else {
                isSelectionZoneEnCours = true;
            }

        } else if (e->modifiers() == Qt::ShiftModifier) {
            setCursor(shiftCursorClick);

            isSelectionZoneEnCours = true;
        } else {
            setCursor(primaryCursorClick);

            if (isMouseLeftSelect) {
                isSelectionZoneEnCours = true;
            } else {
                isDraggingMapEnCours = true;
            }
		}
        proj->screen2map(e->position().toPoint().x(),e->position().toPoint().y(), &selX1, &selY1);
        selX0 = selX1;
        selY0 = selY1;
		globalX0 = e->globalPosition().toPoint().x();
		globalY0 = e->globalPosition().toPoint().y();
        lastMouseX = e->position().toPoint().x();
        lastMouseY = e->position().toPoint().y();
        update();
    }
}
//---------------------------------------------------------
void Terrain::mouseReleaseEvent (QMouseEvent * e) {
    double x0, y0, x1, y1;
    
    globalX0 = 0;
    globalY0 = 0;

    if (e->modifiers() == Qt::ControlModifier) {
        setCursor(controlCursor);
    } else if (e->modifiers() == Qt::ShiftModifier) {
        setCursor(shiftCursor);
    } else {
        setCursor(primaryCursor);
    }
	
    if (isDraggingMapEnCours)
    {
		// TODO use  tiles to drag map
        isDraggingMapEnCours = false;
        if (settleMap.isActive()) {
            settleMap.stop();
            finishMotion();
        }
    }
    if (isSelectionZoneEnCours)
    {
        isSelectionZoneEnCours = false;
        proj->screen2map(e->position().toPoint().x(),e->position().toPoint().y(), &selX1, &selY1);
        if (getSelectedRectangle(&x0,&y0, &x1,&y1))
        {
            emit selectionOK(x0, y0, x1, y1);
            // Zoom sur la sélection si Shift appuyé
            if (e->modifiers() == Qt::ShiftModifier) {
                this->slot_Zoom_Sel();
            }
        }
        else {
            emit mouseClicked(e);
        }
    }
    else {
        emit mouseClicked(e);
    }
}

//---------------------------------------------------------
void Terrain::mouseMoveEvent (QMouseEvent * e) 
{
    if (isDraggingMapEnCours)
    {
		// TODO use  tiles to drag map
		double x0, y0, x1, y1;
		int mx = lastMouseX-e->position().toPoint().x();
		int my = lastMouseY-e->position().toPoint().y();
		proj->screen2map (mx, my,  &x0, &y0);
		proj->screen2map (mx+width(), my+height(),  &x1, &y1);
		proj->setVisibleArea (x0,y0, x1,y1);
        previewMotion(QPointF(-mx, -my), 1);
    }
    else if (isSelectionZoneEnCours)
    {
		proj->screen2map (e->position().toPoint().x(),e->position().toPoint().y(), &selX1, &selY1);
		update();	// draw selection rectangle
    }
    
	lastMouseX = e->position().toPoint().x();
	lastMouseY = e->position().toPoint().y();
	emit mouseMoved(e);
}
//---------------------------------------------------------
void Terrain::setMouseLeftSelect(bool isSelect)
{
    // sets whether the primary (unmodified) left mouse click is select [true] or pan (drag) [false]
    // also sets the appropriate cursors according to the isSelect value
    // sets up shift cursor, so that all cursor setting is in one place

    primaryCursor = (isSelect) ? myCrossCursor : Qt::OpenHandCursor;
    primaryCursorClick = (isSelect) ? myCrossCursor : Qt::ClosedHandCursor;
    controlCursor = (isSelect) ? Qt::OpenHandCursor : myCrossCursor;
    controlCursorClick = (isSelect)? Qt::ClosedHandCursor : myCrossCursor;

    shiftCursor = Qt::UpArrowCursor;
    shiftCursorClick = Qt::UpArrowCursor;

    isMouseLeftSelect = isSelect;
}

//---------------------------------------------------------
void Terrain::resizeEvent (QResizeEvent * /*e*/)
{
	static int cpt = 0;
	cpt ++;
	
    indicateWaitingMap();

	int W = width();
	int H = height();
	double x, y;
	proj->screen2map(0, 0, &x, &y);	// position du coin haut-gauche
    if (buildingMap) commitView(proj);
    proj->setScreenSize(W, H);
	
    if (cpt > 1) {   // pas de repositionnement lors de l'ouverture (1er resize)
    	proj->setMapPointInScreen(x,y, 0,0); // coin haut-gauche fixe
    }
    isResizing = true;
	
	// Le timer évite les multiples update() pendant les changements de taille
    timerResize->stop();	 // pas d'update() tout de suite
	timerResize->start(100); // update() seulement après une petite inactivité
}
//---------------------------------------------------------
void Terrain::slotTimerResize () {
    if (isResizing) {
		isEarthMapValid = false;
		mustRedraw = true;
        isResizing = false;
        update();
    }
}

//---------------------------------------------------------
// Keep the full-detail frame in the centre and fill only exposed strips
// from a small offline map. Both rectangles are in the original frame's
// coordinates so the overview follows the same drag and zoom transform.
void Terrain::drawMotionPreview(QPainter &painter)
{
    const QPointF center(width() / 2., height() / 2.);
    const QRectF frame(-center, QSizeF(size()));
    painter.translate(center + previewOffset);
    painter.scale(previewScale, previewScale);
    const QRectF visible((-center - previewOffset) / previewScale, QSizeF(size()) / previewScale);
    if (!frame.contains(visible)) {
        if (motionOverview.isNull() || !overviewBounds.contains(visible)) {
            std::unique_ptr<Projection> overview(proj->clone());
            // Approximately 1/5 linear resolution, with spare area for the
            // next wheel events. Respect the projection's minimum scale.
            const int w = 2 * qCeil(width() / 5.);
            const int h = 2 * qCeil(height() / 5.);
            overview->setScreenSize(w, h);
            overview->setScale(proj->getScale() / 5.);
            const double scale = proj->getScale() / overview->getScale();
            if (w * scale < width() || h * scale < height()) {
                overview->setScreenSize(width(), height());
                overview->setScale(proj->getScale());
            }
            const double pixel = proj->getScale() / overview->getScale() / previewScale;
            overviewBounds = QRectF(QPointF(), QSizeF(overview->getW(), overview->getH()) * pixel);
            overviewBounds.moveCenter(visible.center());
            motionOverview = QImage(overview->getW(), overview->getH(), QImage::Format_RGB32);
            motionOverview.fill(drawer->seaColor);
            QPainter map(&motionOverview);
            if (drawer->gshhsReader) {
                drawer->gshhsReader->drawBackground(map, overview.get(), drawer->seaColor, drawer->backgroundColor);
                drawer->gshhsReader->drawContinents(map, overview.get(), drawer->seaColor, drawer->landColor);
            }
            if (currentFileType == DATATYPE_GRIB && griddedPlot) {
                griddedPlot->draw_ColoredMapPlain(drawer->colorMapData, drawer->colorMapSmooth, map, overview.get());
                if (drawer->gshhsReader) {
                    map.setPen(QPen(QColor(18, 45, 54, 100), 0));
                    drawer->gshhsReader->drawSeaBorders(map, overview.get());
                }
            }
        }
        painter.save();
        QPainterPath exposed;
        exposed.addRect(visible);
        exposed.addRect(frame);
        painter.setClipPath(exposed);
        painter.drawImage(overviewBounds, motionOverview);
        painter.restore();
    }
    painter.drawPixmap(-center, *drawer->imgAll);
}

//---------------------------------------------------------
// paintEvent
//---------------------------------------------------------
void Terrain::paintEvent(QPaintEvent *)
{
    if ((settleMap.isActive() || buildingMap) && drawer->imgAll && !isResizing) {
        QPainter preview(this);
        drawMotionPreview(preview);
        return;
    }
    // Exclude the floating panels from label placement on the interactive map.
    const QRegion controls = childrenRegion();
    if (drawer->mapControls != controls) {
        drawer->staticOverlay = {};
        drawer->mapControls = controls;
        mustRedraw = true;
    }
    QPainter pnt (this);
    QColor transp;
    int r = 100;
    if (!isResizing || !firstDrawingIsDone)
    {
		firstDrawingIsDone = true;
        // Draw the map and the GRIB data
        switch (currentFileType) {
			case DATATYPE_GRIB :
#ifdef Q_OS_MACOS
                if (mustRedraw || !isEarthMapValid)
                    griddedPlot->symbols.useMetal = Util::getSetting("metalParticles",true).toBool();
#endif
				drawer->draw_GSHHS_and_GriddedData 
					(pnt, mustRedraw, isEarthMapValid, proj, griddedPlot, drawCartouche);
                if (!griddedPlot->symbols.particles.isEmpty()) {
                    // Absolute deadlines account for render time and timer jitter.
                    const qint64 now = frameClock.nsecsElapsed();
                    const qint64 period = 1000000000LL/griddedPlot->symbols.options.fps;
                    if (!lastPaint || now-lastPaint > 250000000) {
                        nextFrame = fpsStart = now;
                        frameCount = 0;
                        windFps = 0;
                    } else {
                        ++frameCount;
                        if (now-fpsStart >= 1000000000LL) {
                            windFps = frameCount*1e9/(now-fpsStart);
                            fpsStart = now;
                            frameCount = 0;
                        }
                    }
                    lastPaint = now;
                    if (!windFrame.isActive()) {
                        nextFrame += period;
                        if (nextFrame < now-period) nextFrame = now;
                        windFrame.start(qMax(1,int((nextFrame-now+999999)/1000000)));
                    }
                } else {
                    windFrame.stop();
                    lastPaint = 0;
                    windFps = 0;
                }
				break;
			default :
				drawer->draw_GSHHS (pnt, mustRedraw, isEarthMapValid, proj);
        }
		
		isEarthMapValid = true;
		mustRedraw = false;
		pleaseWait = false;
        
        if (selX0!=selX1 && selY0!=selY1) {
            // Draw the rectangle of the selected zone
            pnt.setPen(selectColor);
            transp = QColor(r,r,r, 80);
            pnt.setBrush(transp);
            int x0,y0, x1,y1;
            proj->map2screen(selX0, selY0, &x0, &y0);
            proj->map2screen(selX1, selY1, &x1, &y1);
            pnt.drawRect(x0, y0, x1-x0, y1-y0);
            
            if (showOrthodromie)
            {
                QPen penLine(Qt::white);
                penLine.setWidthF(1.6);
                pnt.setPen(penLine);
                draw_Orthodromie(pnt);
            }
        }
    }
    else {
        switch (currentFileType) {
			case DATATYPE_GRIB :
				drawer->draw_GSHHS_and_GriddedData 
						(pnt, false, true, proj, griddedPlot);
				break;
			default :
				drawer->draw_GSHHS (pnt, mustRedraw, isEarthMapValid, proj);
        }
	}
    
    if (mustShowSpecialZone) {
		if (specialZoneX0!=specialZoneX1 && specialZoneY0!=specialZoneY1) {
			pnt.setPen(QColor(Qt::white));
			r = 80;
			transp = QColor(r,r,r, 50);
			pnt.setBrush(transp);
			int x0,y0, x1,y1;
			proj->map2screen(specialZoneX0, specialZoneY0, &x0, &y0);
			proj->map2screen(specialZoneX1, specialZoneY1, &x1, &y1);
			pnt.drawRect(x0, y0, x1-x0, y1-y0);
		}
    }
    
    if (pleaseWait) {
        // Write the message "please wait..." on the map
        QFont fontWait = Font::getFont(FONT_MapWait);
        QFontMetrics fmet(fontWait);
        pnt.setPen(QColor(Qt::white));
        r = 80;
        transp = QColor(r,r,r, 80);
        pnt.setFont(fontWait);
        pnt.setBrush(transp);
        QString txt = tr("  Please wait...  ");
        QRect rect = fmet.boundingRect(txt);

        rect.moveTo(20,20);
        pnt.drawRect(rect);
        pnt.drawText(rect, Qt::AlignHCenter|Qt::AlignVCenter , txt);
    }
}
//------------------------------------------------------------------
QString Terrain::benchmarkMap(bool dutch)
{
    if (buildingMap || settleMap.isActive())
        return dutch ? "Wacht tot de kaart klaar is en meet opnieuw." : "Wait for the map to settle and try again.";
    if (currentFileType != DATATYPE_GRIB || !griddedPlot || !griddedPlot->isReaderOk())
        return dutch ? "Open eerst een GRIB-bestand." : "Open a GRIB file first.";
    const qreal ratio = devicePixelRatioF();
    QPixmap target(QSize(qCeil(proj->getW()*ratio), qCeil(proj->getH()*ratio)));
    if (target.isNull()) return dutch ? "Geen tekenruimte beschikbaar." : "Cannot allocate map buffer.";
    target.setDevicePixelRatio(ratio);
    target.fill(Qt::transparent);
    QString report = QString(dutch ? "%1 × %2 pixels, gemiddelde van 5 metingen" :
                                     "%1 × %2 pixels, mean of 5 draws").arg(target.width()).arg(target.height());
    if (griddedPlot->symbols.style == WindSymbols::Dynamic && windFps > 0
        && frameClock.nsecsElapsed()-lastPaint < 500000000)
        report += QString(dutch ? "\nLive kaartweergave %1 fps · doel %2 fps"
                                : "\nLive map paints %1 fps · target %2 fps").arg(windFps,0,'f',1).arg(griddedPlot->symbols.options.fps);
    for (bool cached : {false,true}) {
        qint64 total = 0, base = 0, weather = 0;
        MapTiming::Times parts{};
        int wind = 0, shadow = 0, hits = 0;
        for (int i = -1; i < 5; ++i) {
            MapTiming t;
            QScopedValueRollback<MapTiming *> scope(MapTiming::active, &t);
            t.clock.start();
            QPainter painter(&target);
            drawer->draw_GSHHS_and_GriddedData(painter,true,cached,proj,griddedPlot,drawCartouche);
            painter.end();
            const auto elapsed = t.clock.nsecsElapsed();
            if (i < 0) continue; // warm up caches and Metal
            t.times[MapTiming::Finish] += elapsed - t.last;
            for (int k = 0; k < MapTiming::Count; ++k) parts[k] += t.times[k];
            total += elapsed;
            base += t.background;
            weather += t.weather;
            hits += t.reusedOverlay;
            wind += t.metalWind;
            shadow += t.metalShadow;
        }
        report += cached ? (dutch ? "\n\nMet bewaarde achtergrond" : "\n\nCached background")
                         : (dutch ? "\n\nVolledige kaart" : "\n\nFull map");
        auto ms = [](qint64 ns) { return QString::number(ns/5e6,'f',2); };
        report += QString(dutch ? "  %1 ms\nAchtergrond %2 · Weer %3 · Overig %4 ms\nMetal wind %5/5"
                                : "  %1 ms\nBackground %2 · Weather %3 · Other %4 ms\nMetal wind %5/5")
            .arg(ms(total),ms(base),ms(weather),ms(total-base-weather)).arg(wind);
        if (!cached) report += QString(dutch ? " · Metal kustschaduw %1/5" : " · Metal shadow %1/5").arg(shadow);
        else report += QString(dutch ? "\nVaste kaartlagen hergebruikt %1/5" : "\nStatic overlay reused %1/5").arg(hits);
        static constexpr const char *labels[][2] = {
            {"Weather setup","Weer voorbereiden"}, {"Colour map excl. Metal","Kleurvlak excl. Metal"},
            {"Metal buffers and encoding","Metal-buffers en opdrachten"}, {"Metal submit and wait","Metal starten en wachten"},
            {"Metal buffer wrap","Metal-buffer koppelen"}, {"Metal wind blend","Metal-windlaag tekenen"},
            {"Isobars","Isobaren"}, {"Other contours","Overige isolijnen"},
            {"Wind arrows/barbs","Windpijlen en windveren"}, {"Waves and currents","Golf- en stromingspijlen"},
            {"Weather labels","Weerlabels"}, {"Grid and cleanup","GRIB-punten en afronding"},
            {"Shadow overlay","Schaduwlaag"}, {"GRIB mask","GRIB-masker"},
            {"Coastlines","Kustlijnen"}, {"Borders","Landsgrenzen"}, {"Rivers","Rivieren"},
            {"Marine overlay","Maritieme details"}, {"Grid","Raster"}, {"Countries","Landnamen"},
            {"City selection","Plaatsen selecteren"}, {"Label placement","Namen plaatsen"},
            {"Label drawing","Namen tekenen"}, {"Map info","Kaartinfo"},
            {"Final copy","Eindkopie"}, {"Finish","Afronding"},
            {"Overlay setup","Laag voorbereiden"}, {"Overlay blend","Vaste lagen tekenen"},
            {"Setup","Opbouw"}, {"Classic land","Klassiek land"},
            {"Projection","Projectie"}, {"Tiles and names","Tegels en namen"},
            {"Layers and land","Lagen en land"}, {"Vector paths","Vectorpaden"},
            {"Buildings","Bebouwing"}, {"Water fill","Watervlakken"},
            {"Marine shores","Maritieme oevers"}, {"Marks and depth","Tekens en diepte"},
            {"Conversion","Beeldconversie"}, {"Shadow calculation","Schaduwberekening"},
            {"Composition","Samenvoegen"}
        };
        static_assert(std::size(labels) == MapTiming::Count);
        report += dutch ? "\nWeer in ms" : "\nWeather in ms";
        for (int k = 0; k < (cached ? MapTiming::Setup : MapTiming::Count); ++k) {
            if (k == MapTiming::Shadow)
                report += dutch ? "\nOverig in ms" : "\nOther in ms";
            if (k == MapTiming::Setup)
                report += dutch ? "\nAchtergrond in ms" : "\nBackground in ms";
            report += k % 2 ? "  ·  " : "\n";
            report += QString::fromUtf8(labels[k][dutch]) + " " + ms(parts[k]);
        }
    }
    if (drawer->showWindArrows && drawer->hasWindForArrows) {
        report += dutch ? "\n\nWindstijlen met bewaarde achtergrond (ms)"
                        : "\n\nWind styles with cached background (ms)";
        auto &symbols = griddedPlot->symbols;
        QScopedValueRollback<bool> restoreMetal(symbols.useMetal);
        QScopedValueRollback<double> restorePhase(symbols.testPhase);
        QScopedValueRollback<WindSymbols::Style> restoreStyle(symbols.style);
        QScopedValueRollback<bool> restoreBarbs(drawer->showBarbules,true);
        const auto ms = [](qint64 ns) { return QString::number(ns/5e6,'f',2); };
        int passes = 3;
#ifdef Q_OS_MACOS
        if (Util::getSetting("metalParticles",true).toBool()) ++passes;
#endif
        for (int pass=0; pass<passes; ++pass) {
            const auto style = WindSymbols::Style(qMin(pass,2));
            symbols.useMetal = pass == 3;
            int metalDraws = 0, metalFrames = 0;
            symbols.style = style;
            qint64 total = 0, arrows = 0, animation = 0;
            for (int i=-1;i<5;++i) {
                symbols.testPhase = (i+1)*.15;
                MapTiming t;
                QScopedValueRollback<MapTiming *> scope(MapTiming::active,&t);
                t.clock.start();
                QPainter painter(&target);
                drawer->draw_GSHHS_and_GriddedData(painter,true,true,proj,griddedPlot,drawCartouche);
                painter.end();
                if (i<0) continue;
                total += t.clock.nsecsElapsed();
                arrows += t.times[MapTiming::WindArrows];
                if (style == WindSymbols::Dynamic) {
                    metalDraws += symbols.usedMetal;
                    symbols.testPhase += .02;
                    t.clock.restart();
                    QPainter frame(&target);
                    drawer->draw_GSHHS_and_GriddedData(frame,false,true,proj,griddedPlot,drawCartouche);
                    frame.end();
                    animation += t.clock.nsecsElapsed();
                    metalFrames += symbols.usedMetal;
                }
            }
            if (symbols.useMetal && (metalDraws != 5 || metalFrames != 5)) {
                report += QString(dutch ? "\nMetal-deeltjes niet volledig actief (%1/5 · %2/5). CPU-terugval."
                                        : "\nMetal particles incomplete (%1/5 · %2/5). CPU fallback.")
                              .arg(metalDraws).arg(metalFrames);
                continue;
            }
            QString name = WindSymbols::name(style,dutch);
            if (style == WindSymbols::Dynamic)
                name += symbols.useMetal ? " (Metal 5/5)" : " (CPU)";
            report += "\n" + name
                + QString(dutch ? "   symbolen %1 · totaal %2" : "   symbols %1 · total %2")
                    .arg(ms(arrows),ms(total));
            if (style == WindSymbols::Dynamic)
                report += QString(dutch ? "\nAnimatiebeeld inclusief kaartkopie %1 ms · %2 deeltjes"
                                        : "\nAnimation frame including map copy %1 ms · %2 particles")
                              .arg(ms(animation)).arg(symbols.particles.size());
        }
        // The last measured pixmap belongs to the test style.
        mustRedraw = true;
        update();
    } else {
        report += dutch ? "\nGeen vergelijking. Zet windpijlen aan met windgegevens in beeld."
                        : "\nEnable wind arrows with wind data to compare styles.";
    }
    return report;
}

time_t Terrain::getCurrentDate()
{
	switch (currentFileType) {
		case DATATYPE_GRIB :
			if (griddedPlot && griddedPlot->isReaderOk() )
				return griddedPlot->getCurrentDate();
			break;
		default :
			return 0;
	}
	return 0;
}
//------------------------------------------------------------------------
QPixmap * Terrain::createPixmap (time_t date, int width, int height)
{
	Projection *scaledproj = proj->clone(); 
	MapDrawer  *scaleddrawer = new MapDrawer (*drawer);
    QPixmap *pixmap = nullptr;
	
	if (scaledproj && scaleddrawer)
	{
		double x0,y0, x1,y1;
		scaledproj->getVisibleArea (&x0,&y0, &x1,&y1);
		scaledproj->setScreenSize  (width, height);
		scaledproj->setVisibleArea (x0,y0, x1,y1);
		switch (currentFileType) {
			case DATATYPE_GRIB :
				if (griddedPlot && griddedPlot->isReaderOk() )
				{
					pixmap = scaleddrawer->createPixmap_GriddedData ( 
										date, 
										false, 
										griddedPlot, 
										scaledproj, 
										getListPOIs() );
				}
				break;
			default :	// draw only map
				pixmap = scaleddrawer->createPixmap_GriddedData ( 
									date, 
									false, 
                                    nullptr,
									scaledproj, 
									getListPOIs() );
		}
	}
	else {
		DBG("Memory problem... ");
	}
	delete scaledproj;
	delete scaleddrawer;
	return pixmap;
}

//---------------------------------------------------------
void Terrain::slot_Zoom_In()
{
    zoomMap(1.3);
}
void Terrain::slot_Zoom_Out()
{
    zoomMap(1.0 / 1.3);
}
//---------------------------------------------------------
void Terrain::slot_Zoom_Sel()
{
    double x0, y0, x1, y1;
    if (getSelectedRectangle(&x0,&y0, &x1,&y1))
    {
        // zoom sur la zone sélectionnée
        proj->setVisibleArea(x0,y0, x1,y1);
        isSelectionZoneEnCours = false;
        selX0 = selY0 = 0;
        selX1 = selY1 = 0;
    }
    else {
        indicateWaitingMap();
        selX0 = selY0 = 0;
        selX1 = selY1 = 0;
        isSelectionZoneEnCours = false;
        isEarthMapValid = false;
		mustRedraw = true;
        zoomOnFileZone();
        update();
    }
	setProjection(proj);
}
//---------------------------------------------------------
void Terrain::slot_Zoom_All()
{
	proj->setVisibleAreaEarth();
    setProjection(proj);
}
//------------------------------------------------
void Terrain::slot_Go_Left()
{
    proj->move( 0.25, 0);
    setProjection(proj);
}
void Terrain::slot_Go_Right()
{
    proj->move(-0.25, 0);
    setProjection(proj);
}
void Terrain::slot_Go_Up()
{
    proj->move(0,  -0.25);
    setProjection(proj);
}
void Terrain::slot_Go_Down()
{
    proj->move(0,  0.25);
    setProjection(proj);
}

//---------------------------------------------------------
void Terrain::setShowPOIs(bool show)
{
	Util::setSetting("showPOIs", show);
	// list of all the POI's
	QList<POI*> lpois = getListPOIs();
	for (auto lpoi : lpois)
	{
		if (show)
			lpoi->setVisible(true);
		else
			lpoi->setVisible(false);
	}
}

//-------------------------------------------------------
void Terrain::setGeopotentialData (const DataCode &dtc)
{
//	griddedPlot->getReader()->hasData (dtc);
    if (drawer->getGeopotentialData() != dtc) {
		Util::setSetting ("geopotentialLinesData", DataCodeStr::serialize(dtc));
        drawer->setGeopotentialData (dtc);
        mustRedraw = true;
        update();
    }
}
//-------------------------------------------------------
void Terrain::setDrawGeopotential (bool b)
{
    if (drawer->showGeopotential != b) {
		drawer->showGeopotential = b;
		Util::setSetting ("drawGeopotentialLines", b);
		mustRedraw = true;
		update();
    }
}
//-------------------------------------------------------
void Terrain::setDrawGeopotentialLabels (bool b)
{
    if (drawer->showGeopotentialLabels != b) {
		drawer->showGeopotentialLabels = b;
		Util::setSetting ("drawGeopotentialLinesLabels", b);
		mustRedraw = true;
		update(); 
    }
}
//-------------------------------------------------------
void Terrain::setGeopotentialStep (int step)
{
    if (drawer->geopotentialStep != step)  {
		drawer->geopotentialStep = step;
		Util::setSetting ("drawGeopotentialLinesStep", step);
		mustRedraw = true;
		update();
    }
}
//-------------------------------------------------------
DataCode Terrain::getColorMapData ()
{ 
	DataCode dtc = drawer->getColorMapData();
	if (dtc.dataType == GRB_PRV_WIND_XY2D) {
		if (Util::getSetting("useJetStreamColorMap", false).toBool()) {
			dtc.dataType = GRB_PRV_WIND_JET;
		}
	}
	return dtc; 
}

