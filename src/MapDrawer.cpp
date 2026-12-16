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

#include "MapTiming.h"
#include "MetalShadow.h"
#include <QElapsedTimer>
#include <QDebug>
#include "MapTheme.h"
#include <cmath>
#include <iostream>
#include <cassert>

#include <QApplication>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>

#include "MapDrawer.h"
#include "LonLatGrid.h"
#include "Font.h"
#include "DataQString.h"

//===========================================================
MapDrawer::MapDrawer(std::shared_ptr<GshhsReader> gshhsReader)
{
    imgEarth = nullptr;
    imgAll   = nullptr;

    gisReader = std::make_shared<GisReader>();

	this->gshhsReader = gshhsReader;
	
	initGraphicsParameters();
	updateGraphicsParameters();
}
//---------------------------------------------------------------------
MapDrawer::MapDrawer(const MapDrawer &model)
{
    imgEarth = nullptr;
    imgAll   = nullptr;
	gisReader = model.gisReader;
    
	this->gshhsReader = model.gshhsReader;
	
	colorMapData = model.colorMapData;
	colorMapSmooth = model.colorMapSmooth;
	temperatureLabelsAlt = model.temperatureLabelsAlt;
	windArrowsAltitude   = model.windArrowsAltitude;
	currentArrowsAltitude   = model.currentArrowsAltitude;
	//geopotentialData = model.geopotentialData;
	//showGeopotential = model.showGeopotential;
	//showGeopotentialLabels = model.showGeopotentialLabels;
	//geopotentialStep = model.geopotentialStep;
	//geopotentialMin = model.geopotentialMin;
	//geopotentialMax = model.geopotentialMax;
	showWaveArrowsType = model.showWaveArrowsType;
	
	initGraphicsParameters();
	updateGraphicsParameters();
}
//---------------------------------------------------------------------
MapDrawer::~MapDrawer()
{
    delete imgAll;
    delete imgEarth;
}

//===========================================================
void MapDrawer::initGraphicsParameters()
{
    showCitiesNamesLevel = Util::getSetting("showCitiesNamesLevel", 3).toInt();
    showCountriesNames = Util::getSetting("showCountriesNames", false).toBool();
    showCountriesBorders  = Util::getSetting("showCountriesBorders", true).toBool();
    showRivers   = Util::getSetting("showRivers", false).toBool();
    showLonLatGrid   = Util::getSetting("showLonLatGrid", true).toBool();

    showIsobars  = Util::getSetting("showIsobars", true).toBool();
    showIsobarsLabels = Util::getSetting("showIsobarsLabels", true).toBool();
    isobarsStep = Util::getSetting("isobarsStep", 2).toDouble();
    showPressureMinMax = Util::getSetting("showPressureMinMax", false).toBool();

    showIsotherms0  = Util::getSetting("showIsotherms0", false).toBool();
    showIsotherms0Labels  = Util::getSetting("showIsotherms0Labels", false).toBool();
    isotherms0Step = Util::getSetting("isotherms0Step", 50).toDouble();

    showIsotherms_Labels = Util::getSetting("showIsotherms_Labels", false).toBool();
    isotherms_Step = Util::getSetting("isotherms_Step", 2).toDouble();
    QString stralt;
    showLinesThetaE = Util::getSetting("showLinesThetaE", false).toBool();
    showLinesThetaE_Labels  = Util::getSetting("showLinesThetaE_Labels", false).toBool();
    linesThetaE_Step = Util::getSetting("linesThetaE_Step", 2).toDouble();
	stralt = AltitudeStr::serialize (Altitude(LV_ISOBARIC,850));
	stralt = Util::getSetting("linesThetaEAltitude", stralt).toString();
	linesThetaEAltitude = AltitudeStr::unserialize (stralt);
	
	QString  strdtc = DataCodeStr::serialize (DataCode(GRB_PRV_WIND_XY2D,LV_ABOV_GND,10));
    strdtc = Util::getSetting("colorMapData", strdtc).toString();
	setColorMapData(DataCodeStr::unserialize(strdtc));

    showGeopotential = Util::getSetting("drawGeopotentialLines", false).toBool();
    showGeopotentialLabels = Util::getSetting("drawGeopotentialLinesLabels", false).toBool();
	strdtc = DataCodeStr::serialize (DataCode(GRB_GEOPOT_HGT,LV_ISOBARIC,925));
    strdtc = Util::getSetting("geopotentialLinesData", strdtc).toString();
	setGeopotentialData (DataCodeStr::unserialize (strdtc));

	colorMapSmooth = Util::getSetting("colorMapSmooth", true).toBool();
    showWindArrows = Util::getSetting("showWindArrows", true).toBool();
    showBarbules  = Util::getSetting("showBarbules", true).toBool();

    showCurrentArrows  = Util::getSetting("showCurrentArrows", true).toBool();

    showTemperatureLabels = Util::getSetting("showTemperatureLabels", false).toBool();
    showGribGrid = Util::getSetting("showGribGrid", false).toBool();
}

//-------------------------------------------
void MapDrawer::updateGraphicsParameters()
{
    staticOverlay = {};
    backgroundColor  = Util::getSetting("backgroundColor", QColor(0,0,45)).value<QColor>();
    seaColor  = Util::getSetting("seaColor", QColor(157,205,225)).value<QColor>();
    landColor = Util::getSetting("landColor", QColor(239,234,213)).value<QColor>();

    if (MapTheme::dark()) {
        seaColor = QColor("#0b2338");
        landColor = QColor("#304455");
        backgroundColor = QColor("#080f1c");
    }

    seaBordersPen.setCapStyle(Qt::RoundCap);
    seaBordersPen.setColor(Util::getSetting("seaBordersLineColor", QColor(0,218,250)).value<QColor>());
    seaBordersPen.setWidthF(Util::getSetting("seaBordersLineWidth", 1.4).toDouble());

    boundariesPen.setColor(Util::getSetting("boundariesLineColor", QColor(66,225,250)).value<QColor>());
    boundariesPen.setWidthF(Util::getSetting("boundariesLineWidth", 1.4).toDouble());

    riversPen.setColor(Util::getSetting("riversLineColor", QColor(93,156,188)).value<QColor>());
    riversPen.setWidthF(Util::getSetting("riversLineWidth", 1.0).toDouble());

    isobarsPen.setColor(Util::getSetting("isobarsLineColor", QColor(242,250,255)).value<QColor>());
    isobarsPen.setWidthF(Util::getSetting("isobarsLineWidth", 1.1).toDouble());

    isotherms0Pen.setColor(Util::getSetting("isotherms0LineColor", QColor(200,120,100)).value<QColor>());
    isotherms0Pen.setWidthF(Util::getSetting("isotherms0LineWidth", 1.6).toDouble());

    isotherms_Pen.setColor(Util::getSetting("isotherms_LineColor", QColor(40,40,150)).value<QColor>());
    isotherms_Pen.setWidthF(Util::getSetting("isotherms_LineWidth", 1.6).toDouble());

    linesThetaE_Pen.setColor(Util::getSetting("linesThetaE_LineColor", QColor(40,140,40)).value<QColor>());
    linesThetaE_Pen.setWidthF(Util::getSetting("linesThetaE_LineWidth", 1.6).toDouble());

    geopotentialsPen.setColor(Util::getSetting("geopotentials_LineColor", QColor(0, 140, 0)).value<QColor>());
    geopotentialsPen.setWidthF(Util::getSetting("geopotentials_LineWidth", 0.3).toDouble());
}

//---------------------------------------------------------------------
// Keep existing preferences for other layers. Wind starts with no temperature contours.
QString MapDrawer::isothermKey(const QString &key) const
{
    const auto type = colorMapData.dataType;
    if (type == GRB_PRV_WIND_XY2D || type == GRB_WIND_SPEED || type == GRB_PRV_WIND_JET)
        return "wind/" + key;
    return key;
}

void MapDrawer::setColorMapData(const DataCode &dtc)
{
    colorMapData = dtc;
    showIsotherms = Util::getSetting(isothermKey("showIsotherms"), false).toBool();
    const auto fallback = AltitudeStr::serialize(Altitude(LV_ABOV_GND, 2));
    isothermsAltitude = AltitudeStr::unserialize(
        Util::getSetting(isothermKey("isothermsAltitude"), fallback).toString());
}

void MapDrawer::setGeopotentialData (const DataCode &dtc)
{

	if (dtc.getAltitude().levelType == LV_ISOBARIC) {
		geopotentialData = dtc;
		switch (dtc.getAltitude().levelValue) {
			case 925:
				geopotentialMin = 250;
				geopotentialMax = 2000;
				break;
			case 850:
				geopotentialMin = 1000;
				geopotentialMax = 2000;
				break;
			case 700:
				geopotentialMin = 2000;
				geopotentialMax = 4000;
				break;
			case 600:
				geopotentialMin = 2000;
				geopotentialMax = 6000;
				break;
			case 500:
				geopotentialMin = 4000;
				geopotentialMax = 7000;
				break;
			case 400:
				geopotentialMin = 5000;
				geopotentialMax = 10000;
				break;
			case 300:
				geopotentialMin = 7000;
				geopotentialMax = 11000;
				break;
			case 200:
				geopotentialMin = 8000;
				geopotentialMax = 16000;
				break;
		}
		geopotentialStep = Util::getSetting("drawGeopotentialLinesStep", 10).toInt();
	}
	else {
		geopotentialMin = 0;
		geopotentialMax = 0;
	}
}

//---------------------------------------------------------------------
// Blur the land silhouette twice, then keep the shadow only on water.
// Sliding sums keep the cost per pixel independent of the blur radius.
static QImage coastalShadow(const QImage &earth, QRgb land, QRgb sea, int radius)
{
    if (land == sea || earth.isNull()) return {};
    // Blur a 2x2 area average. Replicate odd edges, then clip against the
    // original water pixels so even narrow channels retain their shape.
    const int width = earth.width(), height = earth.height();
    const int w = (width+1)/2, h = (height+1)/2, offset = radius/4;
    radius = qMax(1, radius/2);
    QImage mask(w,h,QImage::Format_Grayscale8);
    QImage temp(w,h,QImage::Format_Grayscale8);
    QImage shadow(width,height,QImage::Format_ARGB32_Premultiplied);
    if (mask.isNull() || temp.isNull() || shadow.isNull()) return {};
    auto coverage = [=](QRgb c) { return c == land ? 255 : c == sea ? 0 : 128; };
    for (int y = 0; y < h; ++y) {
        const auto *a = reinterpret_cast<const QRgb *>(earth.constScanLine(2*y));
        const auto *b = reinterpret_cast<const QRgb *>(earth.constScanLine(qMin(2*y+1,height-1)));
        auto *row = mask.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const int i = 2*x, j = qMin(i+1,width-1);
            row[x] = (coverage(a[i])+coverage(a[j])+coverage(b[i])+coverage(b[j])+2)/4;
        }
    }
    const int diameter = 2*radius+1;
    auto blur = [=](const uchar *src, uchar *dst, int length, qsizetype stride) {
        int sum = 0;
        for (int i = -radius; i <= radius; ++i)
            sum += src[qBound(0,i,length-1)*stride];
        for (int i = 0; i < length; ++i) {
            dst[i*stride] = (sum+radius)/diameter;
            sum += src[qMin(length-1,i+radius+1)*stride] - src[qMax(0,i-radius)*stride];
        }
    };
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < h; ++y)
            blur(mask.constScanLine(y),temp.scanLine(y),w,1);
        // Accumulate vertical windows a scanline at a time for contiguous reads.
        QVector<int> sums(w, 0);
        for (int i = -radius; i <= radius; ++i) {
            const auto *row = temp.constScanLine(qBound(0, i, h-1));
            for (int x = 0; x < w; ++x)
                sums[x] += row[x];
        }
        for (int y = 0; y < h; ++y) {
            const auto *add = temp.constScanLine(qMin(h-1, y+radius+1));
            const auto *remove = temp.constScanLine(qMax(0, y-radius));
            auto *out = mask.scanLine(y);
            for (int x = 0; x < w; ++x) {
                out[x] = (sums[x]+radius)/diameter;
                sums[x] += add[x] - remove[x];
            }
        }
    }
    // Pixel centres are a quarter sample from the nearest half-size texel.
    auto neighbour = [](int i, int last) {
        return qBound(0, i/2 + ((i & 1) ? 1 : -1), last);
    };
    for (int y = 0; y < height; ++y) {
        const auto *pixels = reinterpret_cast<const QRgb *>(earth.constScanLine(y));
        const int v = qMax(0,y-offset);
        const auto *a = mask.constScanLine(v/2);
        const auto *b = mask.constScanLine(neighbour(v,h-1));
        auto *out = reinterpret_cast<QRgb *>(shadow.scanLine(y));
        for (int x = 0; x < width; ++x) {
            if (pixels[x] != sea) { out[x] = 0; continue; }
            const int i = x/2, j = neighbour(x,w-1);
            const int value = (9*a[i]+3*a[j]+3*b[i]+b[j]+8)/16;
            out[x] = qRgba(0,0,0,qMin(56,value*3/8));
        }
    }
    return shadow;
}

#ifdef Q_OS_MACOS
bool verifyMetalShadow()
{
    static const bool verified = [] {
        const QRgb land = qRgb(239,234,213), sea = qRgb(157,205,225);
        QImage test(103, 67, QImage::Format_RGB32);
        for (int y = 0; y < test.height(); ++y)
            for (int x = 0; x < test.width(); ++x)
                test.setPixel(x, y, x == y ? qRgb(42,56,70) : (x + 2*y) % 37 < 15 ? land : sea);
        // Keep a previous frame alive while the scratch buffers are reused.
        QImage first = metalShadow(test, land, sea, 2);
        if (first.isNull()) return false;
        first.setDevicePixelRatio(2);
        for (int radius : {2, 9, 18}) {
            const auto gpu = metalShadow(test, land, sea, radius);
            if (gpu.isNull() || gpu != coastalShadow(test, land, sea, radius))
                return false;
        }
        first.setDevicePixelRatio(1);
        return first == coastalShadow(test, land, sea, 2);
    }();
    return verified;
}

int benchmarkMetalShadow()
{
    if (!verifyMetalShadow()) {
        qCritical() << "Metal shadow self-test failed";
        return 1;
    }
    const QRgb land = qRgb(239,234,213), sea = qRgb(157,205,225);
    QImage earth(3600, 1900, QImage::Format_RGB32);
    for (int y = 0; y < earth.height(); ++y) {
        auto *row = reinterpret_cast<QRgb *>(earth.scanLine(y));
        for (int x = 0; x < earth.width(); ++x)
            row[x] = (x + y/2) % 530 < 200 ? land : sea;
    }
    QElapsedTimer clock;
    qint64 cpuTime = 0, metalTime = 0;
    for (int i = 0; i < 5; ++i) {
        clock.start();
        const auto cpu = coastalShadow(earth, land, sea, 16);
        cpuTime += clock.nsecsElapsed();
        clock.restart();
        const auto gpu = metalShadow(earth, land, sea, 16);
        metalTime += clock.nsecsElapsed();
        if (gpu.isNull() || gpu != cpu) {
            qCritical() << "Metal shadow mismatch or execution error";
            return 1;
        }
    }
    qInfo() << "Coastal shadow 3600x1900 (1800x950 blur, 5 runs), identical pixels. CPU"
            << cpuTime / 5e6 << "ms, Metal" << metalTime / 5e6 << "ms";
    return 0;
}
#endif

static QImage renderCoastalShadow(const QImage &earth, QRgb land, QRgb sea, int radius, bool useMetal)
{
#ifndef Q_OS_MACOS
    Q_UNUSED(useMetal)
#else
    if (land != sea && useMetal) {
        if (verifyMetalShadow()) {
            auto result = metalShadow(earth, land, sea, radius);
            if (!result.isNull()) {
                if (MapTiming::active) MapTiming::active->metalShadow = true;
                return result;
            }
        }
        qWarning() << "Metal shadow unavailable, falling back to CPU";
    }
#endif
    return coastalShadow(earth, land, sea, radius);
}

// Store the interactive vector map at the target display density. Export
// painters retain their own resolution. Limit memory on very large canvases.
static qreal mapDensity(qreal ratio, const Projection *proj)
{
    if (ratio <= 1 || Util::getSetting("baseMap", "classic").toString() != "marine")
        return 1;
    return ratio * ratio * proj->getW() * proj->getH() <= 16000000 ? ratio : 1;
}

std::function<void()> MapDrawer::prepareBackground(Projection *proj, qreal density,
                                                     std::shared_ptr<Background> frame)
{
    const auto ratio = mapDensity(density, proj);
    auto paint = frame->map.prepare(proj, ratio, landColor, seaColor);
    if (!paint) return {};
    const QSize size(qCeil(proj->getW()*ratio), qCeil(proj->getH()*ratio));
    const auto land = landColor.rgb(), sea = seaColor.rgb();
    const int radius = qRound(qBound(2,qRound(std::sqrt(proj->getScale())/3),9) * ratio);
    const bool shadow = Util::getSetting("showCoastShadow", true).toBool();
    const bool metal = Util::getSetting("metalCoastShadow", false).toBool();
    return [=] {
        frame->earth = QImage(size, QImage::Format_RGB32);
        if (frame->earth.isNull()) return;
        frame->earth.setDevicePixelRatio(ratio);
        QPainter painter(&frame->earth);
        paint(painter, frame->map);
        painter.end();
        if (shadow && frame->map.active) {
            frame->shadow = renderCoastalShadow(frame->earth, land, sea, radius, metal);
            frame->shadow.setDevicePixelRatio(ratio);
        }
    };
}

void MapDrawer::draw_Map_Background(bool isEarthMapValid, Projection *proj, qreal ratio)
{

    delete imgAll;
	const QSize pixels(qCeil(proj->getW() * ratio), qCeil(proj->getH() * ratio));
    imgAll = new QPixmap(pixels);
    imgAll->setDevicePixelRatio(ratio);
	assert(imgAll);

	QPainter pnt(imgAll);
	pnt.setRenderHint(QPainter::Antialiasing, true);

	if (!isEarthMapValid)
	{

        staticOverlay = {};
        delete imgEarth;
		imgEarth = new QPixmap(pixels);
        imgEarth->setDevicePixelRatio(ratio);
		assert(imgEarth);

        if (gshhsReader.get() != nullptr)
		{
			QPainter pnt1(imgEarth);
			pnt1.setRenderHint(QPainter::Antialiasing, false);
			gshhsReader.get()->drawBackground(pnt1, proj, seaColor, backgroundColor);
            if (auto *t = MapTiming::active) t->mark(MapTiming::Setup);
			const bool maritime = marine.render(proj,pnt1,landColor,seaColor);
            if (auto *t = MapTiming::active) t->mark(MapTiming::Layers);
            if (!maritime)
                gshhsReader.get()->drawContinents(pnt1, proj, seaColor, landColor);
            pnt1.end();
            const int radius = qBound(2,qRound(std::sqrt(proj->getScale())/3),9);
            if (auto *t = MapTiming::active) t->mark(maritime ? MapTiming::Layers : MapTiming::Classic);
            if (Util::getSetting("showCoastShadow", true).toBool()) {
                const auto earth = imgEarth->toImage().convertToFormat(QImage::Format_RGB32);
                if (auto *t = MapTiming::active) t->mark(MapTiming::Conversion);
                coastShadow = renderCoastalShadow(earth, landColor.rgb(), seaColor.rgb(),
                    qRound(radius * ratio), Util::getSetting("metalCoastShadow", false).toBool());
                coastShadow.setDevicePixelRatio(ratio);
                if (auto *t = MapTiming::active) t->mark(MapTiming::Relief);
            } else {
                coastShadow = {};
            }
		}
    }
    pnt.drawPixmap(0,0, *imgEarth);
    if (!marine.bottom.isNull()) pnt.drawImage(0,0,marine.bottom);
}
//----------------------------------------------------------------------
// All supported projections are cylindrical. Scan each axis independently
// so wrapped longitude intervals can produce multiple visible strips.
static QRegion forecastRegion(const Projection *proj, const GriddedReader *reader)
{
    QRegion region;
    if (!reader) return region;
    const int w = proj->getW(), h = proj->getH();
    int top = h, bottom = -1;
    double lon, lat;
    for (int y = 0; y < h; ++y) {
        proj->screen2map(w/2, y, &lon, &lat);
        if (lat >= reader->getYmin() && lat <= reader->getYmax()) {
            top = qMin(top,y);
            bottom = y;
        }
    }
    if (bottom < top) return region;
    int start = -1;
    double span = reader->getXmax() - reader->getXmin();
    if (span < 0) span += 360;
    for (int x = 0; x < w; ++x) {
        proj->screen2map(x, top, &lon, &lat);
        double offset = std::fmod(lon - reader->getXmin(),360.);
        if (offset < 0) offset += 360;
        if (offset <= span) {
            if (start < 0) start = x;
        } else if (start >= 0) {
            region += QRect(start,top,x-start,bottom-top+1);
            start = -1;
        }
    }
    if (start >= 0) region += QRect(start,top,w-start,bottom-top+1);
    return region;
}

void MapDrawer::draw_Map_Foreground(QPainter &pnt, Projection *proj, const GriddedReader *reader)
{
    auto *timing = MapTiming::active;
    if (gshhsReader.get() != nullptr)
	{
        pnt.save();
        if (!coastShadow.isNull()) {
            pnt.drawImage(0,0,coastShadow);
            if (timing) timing->mark(MapTiming::Shadow);
        }
        const auto inside = forecastRegion(proj,reader);
        const auto outside = QRegion(0,0,proj->getW(),proj->getH()) - inside;
        if (timing) timing->mark(MapTiming::Region);
        if (!outside.isEmpty()) {
            pnt.save();
            pnt.setClipRegion(outside,Qt::IntersectClip);
            const QColor ink = MapTheme::dark() ? QColor(186,201,206,145) : QColor(35,51,49,155);
            pnt.setPen(QPen(ink,0.9));
            if (!marine.active) gshhsReader->drawSeaBorders(pnt,proj);
            if (timing) timing->mark(MapTiming::Coast);
            if (showCountriesBorders) {
                pnt.setPen(QPen(ink,0.8,Qt::DashLine));
                gshhsReader->drawBoundaries(pnt,proj);
                if (timing) timing->mark(MapTiming::Borders);
            }
            pnt.restore();
        }
        pnt.setClipRegion(inside,Qt::IntersectClip);
        // Let the forecast colour show through the coastline.
        QPen coast = seaBordersPen;
        if (coast.color() == QColor(0,218,250) || coast.color() == QColor(19,49,71)
            || coast.color() == QColor(40,45,30))
            coast.setColor(QColor(9,28,24,176));
        if (qFuzzyCompare(coast.widthF(),1.4)) coast.setWidthF(1.05);
        pnt.setPen(coast);
        if (!marine.active) gshhsReader->drawSeaBorders(pnt,proj);
            if (timing) timing->mark(MapTiming::Coast);
        if (showCountriesBorders) {
            QPen border = boundariesPen;
            if (border.color() == QColor(40,40,40) || border.color() == QColor(66,225,250))
                border.setColor(QColor(8,24,22,182));
            if (qFuzzyCompare(border.widthF(),1.4)) border.setWidthF(1.);
            border.setCapStyle(Qt::RoundCap);
            border.setDashPattern({1.0,3.0});
            pnt.setPen(border);
            gshhsReader->drawBoundaries(pnt,proj);
                if (timing) timing->mark(MapTiming::Borders);
        }
        pnt.restore();
		if (showRivers && !marine.active) {
			pnt.setPen(riversPen);
			gshhsReader.get()->drawRivers(pnt, proj);
			if (timing) timing->mark(MapTiming::Rivers);
		}
	}
	const auto occupied = marine.overlay(pnt,mapControls);
	if (timing) timing->mark(MapTiming::Marine);
	if (showLonLatGrid) {
		LonLatGrid gr;
		gr.drawLonLatGrid(pnt, proj);
		if (timing) timing->mark(MapTiming::Grid);
	}
	if (showCountriesNames) {
		gisReader.get()->drawCountriesNames(pnt, proj);
		if (timing) timing->mark(MapTiming::Countries);
	}
	if (showCitiesNamesLevel > 0) {
		gisReader.get()->drawCitiesNames(pnt, proj, showCitiesNamesLevel, occupied, marine.places);
		if (timing) timing->mark(MapTiming::CityLayout);
	}
}

//=======================================================================
// GSHHS Map
//=======================================================================
void MapDrawer::draw_GSHHS (
			QPainter &pntGlobal,
			bool mustRedraw, bool isEarthMapValid,
			Projection *proj
	)
{
    const qreal ratio = mapDensity(pntGlobal.device()->devicePixelRatioF(), proj);
    if (!imgEarth || !qFuzzyCompare(imgEarth->devicePixelRatio(), ratio))
        isEarthMapValid = false;
    if (mustRedraw  ||  !isEarthMapValid)
    {
		//===================================================
		// Dessin du fond de carte
		//===================================================
		draw_Map_Background (isEarthMapValid, proj, ratio);
		//===================================================
		// Dessin des bordures et frontières
		//===================================================
		QPainter pnt (imgAll);
		pnt.setRenderHint (QPainter::Antialiasing, true);
		draw_Map_Foreground (pnt, proj);
    }
    // Recopie l'image complète
    pntGlobal.drawPixmap (0,0, *imgAll);
}

//=======================================================================
// Gridded data
//=======================================================================
void MapDrawer::draw_GSHHS_and_GriddedData (
			QPainter &pntGlobal,
			bool mustRedraw, bool isEarthMapValid,
			Projection *proj,
			GriddedPlotter   *plotter,
			bool drawCartouche
	)
{
    const qreal ratio = mapDensity(pntGlobal.device()->devicePixelRatioF(), proj);
    if (!imgEarth || !qFuzzyCompare(imgEarth->devicePixelRatio(), ratio))
        isEarthMapValid = false;
    if (mustRedraw  ||  !isEarthMapValid)
    {
		//===================================================
		// Dessin du fond de carte
		//===================================================
		draw_Map_Background (isEarthMapValid, proj, ratio);
		//===================================================
		// Dessin des données Meteo
		//===================================================
		if (auto *t = MapTiming::active) {
            t->mark(MapTiming::Composite);
            t->background = t->last;
        }
        QPainter pnt (imgAll);
        pnt.setRenderHint (QPainter::Antialiasing, true);
        pnt.save();
        draw_MeteoData_Gridded (pnt, proj, plotter);
        pnt.restore();
        auto *timing = MapTiming::active;
        if (timing) {
            timing->mark(MapTiming::WeatherFinish);
            timing->weather = timing->last - timing->background;
        }

		//===================================================
		// Dessin des bordures et frontières
		//===================================================
        // The foreground depends on the earth view and forecast extent, not time.
        // Build lazily on repeated views so pan/zoom pays no extra allocation.
        const auto *reader = plotter->getReader();
        const QRectF bounds = reader
            ? QRectF(QPointF(reader->getXmin(), reader->getYmin()),
                     QPointF(reader->getXmax(), reader->getYmax())) : QRectF();
        if (bounds != overlayBounds || !reader)
            staticOverlay = {};
        if (isEarthMapValid && reader && staticOverlay.isNull()
            && qint64(imgAll->width()) * imgAll->height() <= 16000000) {
            staticOverlay = QImage(imgAll->size(), QImage::Format_ARGB32_Premultiplied);
            if (!staticOverlay.isNull()) {
                overlayBounds = bounds;
                staticOverlay.setDevicePixelRatio(ratio);
                staticOverlay.fill(Qt::transparent);
                QPainter layer(&staticOverlay);
                layer.setRenderHint(QPainter::Antialiasing);
                if (timing) timing->mark(MapTiming::OverlaySetup);
                draw_Map_Foreground(layer, proj, reader);
            }
        } else if (timing) {
            timing->reusedOverlay = !staticOverlay.isNull();
        }
        if (staticOverlay.isNull()) {
            draw_Map_Foreground(pnt, proj, reader);
        } else {
            pnt.drawImage(0, 0, staticOverlay);
            if (timing) timing->mark(MapTiming::OverlayBlend);
        }

		//===================================================
		// Cartouche
		//===================================================
		if (drawCartouche)
			draw_Cartouche_Gridded (pnt, proj, plotter);
        if (timing) timing->mark(MapTiming::Cartouche);
    }
    if (auto *t = MapTiming::active) t->mark(MapTiming::Finish);
    pntGlobal.drawPixmap(0,0, *imgAll);
    if (auto *t = MapTiming::active) t->mark(MapTiming::Copy);
    if (!plotter->symbols.particles.isEmpty()) {
        plotter->symbols.animate(pntGlobal,QSize(proj->getW(),proj->getH()));
        if (auto *t = MapTiming::active) {
            const auto start = t->last;
            t->mark(MapTiming::WindArrows);
            t->weather += t->last - start;
        }
    }
}
//===================================================================
void MapDrawer::addUsedDataCenterModel (const DataCode &dtc, GriddedPlotter *plotter)
{
	auto reader = plotter->getReader();
	assert(reader != nullptr);

	int type = reader->getDataTypeAlias(dtc.dataType);

	GriddedRecord *rec = reader->getRecord
			(DataCode(type,dtc.levelType,dtc.levelValue),  plotter->getCurrentDate());
	if (rec != nullptr) {
		setUsedDataCenters.insert (rec->getDataCenterModel());
	}
}
//===================================================================
// Draw gridded data
//===================================================================
void MapDrawer::draw_MeteoData_Gridded 
			( QPainter &pnt, Projection *proj,
			GriddedPlotter   *plotter )
{
	auto *timing = MapTiming::active;
	setUsedDataCenters.clear ();
	plotter->draw_CoveredZone (pnt, proj);
	
	Altitude mapAltitude =  colorMapData.getAltitude ();
	
	if (showWindArrows) {
		hasWindForArrows = true;
		if (plotter->hasData (DataCode(GRB_PRV_WIND_XY2D, mapAltitude))) {
			windArrowsAltitude = mapAltitude;
		}
		else if (plotter->hasData (DataCode(GRB_PRV_WIND_XY2D,LV_ABOV_GND,10))) {
			windArrowsAltitude = Altitude (LV_ABOV_GND,10);
		}
		else if (plotter->hasData (DataCode(GRB_PRV_WIND_XY2D,LV_ABOV_GND,3))) {
			windArrowsAltitude = Altitude (LV_ABOV_GND,3);
		}
		else if (plotter->hasData (DataCode(GRB_PRV_WIND_XY2D,LV_ABOV_GND,2))) {
			windArrowsAltitude = Altitude (LV_ABOV_GND,2);
		}
		else if (plotter->hasData (DataCode(GRB_PRV_WIND_XY2D,LV_ABOV_GND,1))) {
			windArrowsAltitude = Altitude (LV_ABOV_GND,1);
		}
		else if (plotter->hasData (DataCode(GRB_PRV_WIND_XY2D,LV_GND_SURF,0))) {
			windArrowsAltitude = Altitude (LV_GND_SURF,0);
		}
		else if (plotter->hasData (DataCode(GRB_WIND_SPEED,LV_ABOV_GND,10))
		 && plotter->hasData (DataCode(GRB_WIND_DIR,LV_ABOV_GND,10)) )
		{
			windArrowsAltitude = Altitude (LV_ABOV_GND,10);
		}
		else {
			hasWindForArrows = false;
		}
	}
	if (showWaveArrowsType != GRB_TYPE_NOT_DEFINED) {
		hasWaveForArrows = false;
		switch (showWaveArrowsType) {
		case GRB_PRV_WAV_SIG:
			hasWaveForArrows = plotter->hasData(DataCode(GRB_WAV_DIR,LV_GND_SURF,0));
			break;
		case GRB_PRV_WAV_PRIM:
            //hasWaveForArrows = plotter->hasData(DataCode(GRB_WAV_DIR,LV_GND_SURF,0));
            hasWaveForArrows = plotter->hasData(DataCode(GRB_WAV_PRIM_DIR,LV_GND_SURF,0));
            break;
		case GRB_PRV_WAV_SCDY:
			hasWaveForArrows = plotter->hasData(DataCode(GRB_WAV_SCDY_DIR,LV_GND_SURF,0));
			break;
		case GRB_PRV_WAV_MAX:
			hasWaveForArrows = plotter->hasData(DataCode(GRB_WAV_MAX_DIR,LV_GND_SURF,0));
			break;
		case GRB_PRV_WAV_SWL:
			hasWaveForArrows = plotter->hasData(DataCode(GRB_WAV_SWL_DIR,LV_GND_SURF,0));
			break;
		case GRB_PRV_WAV_WND:
			hasWaveForArrows = plotter->hasData(DataCode(GRB_WAV_WND_DIR,LV_GND_SURF,0));
			break;
		}
	}

	if (showCurrentArrows) {
		hasCurrentForArrows = true;
        if (plotter->hasData (DataCode(GRB_PRV_CUR_XY2D, LV_GND_SURF,0))) {
            currentArrowsAltitude = Altitude (LV_GND_SURF,0);
        } else if (plotter->hasData (DataCode(GRB_PRV_CUR_XY2D, LV_BLW_SURF,1))) {
            currentArrowsAltitude = Altitude (LV_BLW_SURF,1);
            colorMapData.levelType = LV_BLW_SURF;
            colorMapData.levelValue = 1;
        } else if (plotter->hasData (DataCode(GRB_PRV_CUR_XY2D, LV_BLW_SURF,2))) {
            currentArrowsAltitude = Altitude (LV_BLW_SURF,2);
            colorMapData.levelType = LV_BLW_SURF;
            colorMapData.levelValue = 2;
        } else if (plotter->hasData (DataCode(GRB_PRV_CUR_XY2D, LV_BLW_SURF,3))) {
            currentArrowsAltitude = Altitude (LV_BLW_SURF,3);
            colorMapData.levelType = LV_BLW_SURF;
            colorMapData.levelValue = 3;
        }
		else if (plotter->hasData (DataCode(GRB_CUR_SPEED, LV_GND_SURF,0))
		 && plotter->hasData (DataCode(GRB_CUR_DIR, LV_GND_SURF,0)) )
		{
			currentArrowsAltitude = Altitude (LV_GND_SURF,0);
		}
        else {
			hasCurrentForArrows = false;
		}
	}
	
	temperatureLabelsAlt = Altitude (LV_ABOV_GND,2);
	switch (colorMapData.dataType) 
	{
		case GRB_PRV_WIND_XY2D :
		case GRB_PRV_CUR_XY2D :
		case GRB_WAV_SIG_HT :
		case GRB_WAV_MAX_HT :
		case GRB_WAV_WHITCAP_PROB :
			windArrowsColor.setRgb(255, 255, 255);
			currentArrowsColor.setRgb(255, 255, 255);
			break;
		case GRB_TEMP :
		case GRB_WTMP :
		case GRB_TEMP_POT :
		case GRB_DEWPOINT :
			temperatureLabelsAlt = mapAltitude;	
			windArrowsColor.setRgb(255, 255, 255);
			currentArrowsColor.setRgb(255, 255, 255);
			break;
		case GRB_PRV_DIFF_TEMPDEW :
		case GRB_CLOUD_TOT :
		case GRB_HUMID_REL :
			windArrowsColor.setRgb(180, 180, 80);
			currentArrowsColor.setRgb(180, 180, 80);
			break;
		case GRB_CAPE :
			windArrowsColor.setRgb(100, 80, 80);
			currentArrowsColor.setRgb(100, 80, 80);
			break;
		case GRB_PRECIP_TOT :
        case GRB_PRECIP_RATE :
        case GRB_SNOW_DEPTH :
		case GRB_SNOW_CATEG :
		case GRB_FRZRAIN_CATEG :
			windArrowsColor.setRgb(140, 120, 100);
			currentArrowsColor.setRgb(140, 120, 100);
			break;
		default:
			windArrowsColor.setRgb(25, 25, 25);
			currentArrowsColor.setRgb(25, 25, 25);
			break;
	}
	
	//-------------------------------------------------------
	// draw complete colored map
	//-------------------------------------------------------
    if (timing) timing->mark(MapTiming::WeatherSetup);
	plotter->draw_ColoredMapPlain (colorMapData, colorMapSmooth,pnt,proj);
    if (timing) timing->mark(MapTiming::Colours);
    addUsedDataCenterModel (colorMapData, plotter);
	//-------------------------------------------------------

	std::vector <IsoLine *> listIsobars;
	std::vector <IsoLine *> listIsotherms0;
	std::vector <IsoLine *> listGeopotential;
	std::vector <IsoLine *> listIsotherms;
	std::vector <IsoLine *> listLinesThetaE;

	if (! plotter->hasData (GRB_PRESSURE_MSL,LV_MSL,0))
		showIsobars = false;
	if (! plotter->hasData (GRB_GEOPOT_HGT,LV_ISOTHERM0,0))
		showIsotherms0 = false;
	if (! plotter->hasData (geopotentialData))
		showGeopotential = false;
	const bool drawIsotherms = showIsotherms && plotter->hasData(GRB_TEMP,isothermsAltitude);
	if (! plotter->hasData (GRB_PRV_THETA_E,linesThetaEAltitude))
		showLinesThetaE = false;

    if (timing) timing->mark(MapTiming::WeatherSetup);
	if (showIsobars) {
		pnt.setPen (isobarsPen);
		DataCode dtc (GRB_PRESSURE_MSL,LV_MSL,0);
		addUsedDataCenterModel (dtc, plotter);
		plotter->complete_listIsolines (&listIsobars, dtc,
						   84000, 112000, isobarsStep*100, proj);
        plotter->draw_listIsolines (listIsobars, pnt,proj);
	}

    if (timing) timing->mark(MapTiming::Isobars);
	if (showIsotherms0) {
		pnt.setPen (isotherms0Pen);
		DataCode dtc (GRB_GEOPOT_HGT,LV_ISOTHERM0,0);
		addUsedDataCenterModel (dtc, plotter);
		plotter->complete_listIsolines (&listIsotherms0, dtc,
						   0, 15000, isotherms0Step, proj);
        plotter->draw_listIsolines (listIsotherms0, pnt,proj);
	}

	if (showGeopotential) {
        pnt.setPen (geopotentialsPen);
        addUsedDataCenterModel(geopotentialData, plotter);
		plotter->complete_listIsolines (&listGeopotential,
						   geopotentialData,
						   geopotentialMin, geopotentialMax, geopotentialStep, proj);
        plotter->draw_listIsolines (listGeopotential, pnt,proj);
	}
	
	if (drawIsotherms) {
		pnt.setPen (isotherms_Pen);
		DataCode dtc (GRB_TEMP,isothermsAltitude);
		addUsedDataCenterModel (dtc, plotter);
		plotter->complete_listIsolines (&listIsotherms, dtc,
						   -140+273.15, 80+273.15, isotherms_Step, proj);
        plotter->draw_listIsolines (listIsotherms, pnt,proj);
	}
	
	if (showLinesThetaE) {
		pnt.setPen (linesThetaE_Pen);
		DataCode dtc (GRB_PRV_THETA_E,linesThetaEAltitude);
		addUsedDataCenterModel (dtc, plotter);
		plotter->complete_listIsolines (&listLinesThetaE, dtc,
						   -80+273.15, 140+273.15, linesThetaE_Step, proj);
        plotter->draw_listIsolines (listLinesThetaE, pnt,proj);
	}

    if (timing) timing->mark(MapTiming::OtherLines);
	if (showWaveArrowsType != GRB_TYPE_NOT_DEFINED && hasWaveForArrows) {
		plotter->draw_WAVES_Arrows (showWaveArrowsType, pnt, proj);
	}
	
	if (timing) timing->mark(MapTiming::WaterArrows);
    plotter->symbols.particles.clear();
	if (showWindArrows && hasWindForArrows) {
		if (colorMapData.dataType == GRB_PRV_WIND_XY2D || colorMapData.dataType == GRB_WIND_GUST)
            windArrowsColor = QColor(11,38,61);
        if (MapTheme::dark()) windArrowsColor = QColor(232,246,255,210);
        else windArrowsColor.setAlpha(196);
        plotter->draw_WIND_Arrows (windArrowsAltitude, showBarbules, windArrowsColor, pnt, proj);
	}
    if (timing) timing->mark(MapTiming::WindArrows);
	if (showCurrentArrows && hasCurrentForArrows) {
		plotter->draw_CURRENT_Arrows (currentArrowsAltitude, currentArrowsColor, pnt, proj);
	}

    if (timing) timing->mark(MapTiming::WaterArrows);
	if (showIsobarsLabels && showIsobars) {
		QColor color (40,40,40);
        plotter->draw_listIsolines_labels (listIsobars, 0.01,0, color, pnt,proj);
	}
	if (showIsotherms0Labels && showIsotherms0) {
		QColor color(200,80,80);
		DataCode dtc (GRB_GEOPOT_HGT,LV_ISOTHERM0,0);
		addUsedDataCenterModel (dtc, plotter);
		double coef = Util::getDataCoef (dtc);
        plotter->draw_listIsolines_labels (listIsotherms0, coef,0, color, pnt,proj);
	}
	if (showGeopotentialLabels && showGeopotential) {
        QColor color(200,80,80);
		addUsedDataCenterModel (geopotentialData, plotter);
		double coef = Util::getDataCoef (geopotentialData);
        plotter->draw_listIsolines_labels (listGeopotential, coef,0, color, pnt,proj);
	}
	if (showIsotherms_Labels && drawIsotherms) {
		QColor color(40,40,150); 
        plotter->draw_listIsolines_labels (listIsotherms,
										1.,-273.15,
										color, pnt,proj, 
										16	// TODO: labels density
										);
	} 
	if (showLinesThetaE_Labels && showLinesThetaE) {
		QColor color(40,40,150); 
        plotter->draw_listIsolines_labels (listLinesThetaE,
										1.,-273.15,
										color, pnt,proj, 
										16	// TODO: labels density
										);
	} 

	if (showPressureMinMax) {
		DataCode dtc (GRB_PRESSURE_MSL,LV_MSL,0);
		addUsedDataCenterModel (dtc, plotter);
		plotter->draw_DATA_MinMax ( 
						dtc, 101200, "L", "H",
						Font::getFont(FONT_GRIB_PressHL),
						QColor(0,0,0), pnt, proj);
	}
	if (showTemperatureLabels ) {
		auto dataType = colorMapData.dataType == GRB_WTMP?GRB_WTMP:GRB_TEMP;

		DataCode dtc (dataType, temperatureLabelsAlt);
		if (plotter->hasData (dtc)) {
			addUsedDataCenterModel (dtc, plotter);
			plotter->draw_DATA_Labels (
					dtc, Font::getFont(FONT_GRIB_Temp),
					QColor(0,0,0),
					Util::formatTemperature_short, pnt, proj);
		}
	}

	//===================================================
    if (timing) timing->mark(MapTiming::WeatherLabels);
	// Grille
	//===================================================
	if (showGribGrid) {
		pnt.setPen(QColor (40,40,40));
		plotter->draw_GridPoints (colorMapData, pnt, proj);
	}

	// cleanup
	for (auto const &it :listIsobars) { delete it;}
	for (auto const &it :listIsotherms0) { delete it;}
	for (auto const &it :listGeopotential) { delete it;}
	for (auto const &it :listIsotherms) { delete it;}
	for (auto const &it :listLinesThetaE) { delete it;}
}
//-------------------------------------------------------------
// Cartouche : dates de la prévision courante + infos générales
//-------------------------------------------------------------
void MapDrawer::draw_Cartouche_Gridded 
		(QPainter &pnt, const Projection *proj, GriddedPlotter *plotter)
{
	GriddedReader *reader = plotter->getReader();
    if (reader == nullptr) {
        return;
    }
	//------------------------------------------
	QString origine, duplicated;
	DataCode dtmp = colorMapData;
	dtmp.dataType = reader->getDataTypeAlias(dtmp.dataType);

	GriddedRecord *rec = reader->getRecord (dtmp, plotter->getCurrentDate());
	if (rec != nullptr) {
		origine = DataCodeStr::toString (rec->getDataCenterModel());
		duplicated = rec->isDuplicated() ? " (dup)" : "";
	}
	//------------------------------------------
    if (reader->getNumberOfDates() > 0)
    {
        QString  tval = "Val: "+Util::formatDateTimeLong (plotter->getCurrentDate());
		QFont fontbig   = Font::getFont (FONT_MapInfo_Big);
		QFont fontsmall  = Font::getFont (FONT_MapInfo_Medium);
		QFont fontdate = Font::getFont (FONT_MapInfo_DateRef);
		QFont fontsign = Font::getFont (FONT_MapInfo_Small);
		QFontMetrics fmbig   (fontbig);
		QFontMetrics fmsmall (fontsmall);
		QFontMetrics fmsign  (fontsign);
		QFontMetrics fmdate  (fontdate);
        int n = 1;
				
		//---------------------------------------------------------
		// Top left : Data
		//---------------------------------------------------------
        QStringList datalist;
		if (origine != "")
			datalist.append (tr("Data: ") + origine + duplicated);
		
		if (colorMapData.dataType != GRB_TYPE_NOT_DEFINED)
			datalist.append (DataCodeStr::toString_levelShort (colorMapData));
		
		if (showIsobars)
			datalist.append (tr("Isobars MSL (hPa)"));
		if (showIsotherms0)
			datalist.append (tr("Isotherms 0°C") 
				+" (" 
				+Util::getDataUnit(DataCode(GRB_GEOPOT_HGT,LV_ISOTHERM0,0)) +")");
		if (showIsotherms && plotter->hasData(GRB_TEMP,isothermsAltitude))
			datalist.append (tr("Isotherms")+" "+AltitudeStr::toStringShort(isothermsAltitude)+" "+tr("(°C)"));
		if (showLinesThetaE)
			datalist.append (tr("Theta-e")+" "+AltitudeStr::toStringShort(linesThetaEAltitude)+" "+tr("(°C)"));
		if (showTemperatureLabels) {
			auto dataType = colorMapData.dataType == GRB_WTMP?GRB_WTMP:GRB_TEMP;

			DataCode dtc (dataType, temperatureLabelsAlt);
			if (plotter->hasData (dtc)) {
				datalist.append (tr("Temperature label")
					+" ("+AltitudeStr::toStringShort(temperatureLabelsAlt)+")");
			}
		}
		if (showGeopotential)
			datalist.append (tr("Geopotential")
					+" "+AltitudeStr::toStringShort(geopotentialData.getAltitude())
					+" (" 
					+Util::getDataUnit(DataCode(GRB_GEOPOT_HGT,LV_ISOBARIC,0)) 
					+")");
		if (showWindArrows && hasWindForArrows)
			datalist.append (tr("Wind arrows")
					+" ("+AltitudeStr::toStringShort(windArrowsAltitude)+")");
		if (showCurrentArrows && hasCurrentForArrows)
			datalist.append (tr("Current arrows"));
		if (showWaveArrowsType != GRB_TYPE_NOT_DEFINED && hasWaveForArrows) {
			switch (showWaveArrowsType) {
			case GRB_PRV_WAV_SIG:
				datalist.append (tr("Combined wind and swell wave arrows"));
				break;
			case GRB_PRV_WAV_PRIM:
				datalist.append (tr("Primary wave arrows"));
				break;
			case GRB_PRV_WAV_SCDY:
				datalist.append (tr("Secondary wave arrows"));
				break;
			case GRB_PRV_WAV_MAX:
				datalist.append (tr("Maximum wave arrows"));
				break;
			case GRB_PRV_WAV_SWL:
				datalist.append (tr("Swell arrows"));
				break;
			case GRB_PRV_WAV_WND:
				datalist.append (tr("Wind wave arrows"));
				break;
			}
		}
        int dy, w, h, x, y, w1, w2;
		QColor   transpcolor(255,255,255,180);
		QColor   textcolor(20,20,20,255);

		// use a gradient, because it's a bug sometimes with solid pattern (black background)
		QLinearGradient gradient;
		gradient.setColorAt(0, transpcolor);
		gradient.setColorAt(1, transpcolor);
		pnt.setBrush(gradient);
		//---------------------------------------------------------
		// forecast validity date (top left corner) + data type
		//---------------------------------------------------------
        QString  tval2 = Util::formatDateTimeLong(plotter->getCurrentDate());
		n +=  datalist.size();
        w1 = fmbig.horizontalAdvance(tval2)+5;
		w2 = 0;
		// get largest string data
		for (int i = 0; i < datalist.size(); i++) {
            int t = fmsmall.horizontalAdvance (datalist.at(i))+5;
			if (t>w2)
				w2 = t;
		}
        w  = (w1>w2) ? w1 : w2;
		dy = fontbig.pointSize()+1;
        h = n*dy+8;
		// A. Degwerth [Cassidian] added support of Arabic language
        x = QApplication::isRightToLeft() ? proj->getW() - w : 0;
        y = 0;
        pnt.setPen(transpcolor);
        pnt.drawRect(x,y,w,h);
        pnt.setPen(textcolor);
        pnt.setFont(fontbig);
        pnt.drawText(x+3, y+dy+2, tval2);// forecast validity date
		// show other data drawed in map
        pnt.setFont(fontsmall);
		for (int i = 0; i < datalist.size(); i++) {
        	pnt.drawText(x+3, y+(i+2)*dy+4, datalist.at(i));
		}
		//--------------------------------------------------
        // Reference dates (bottom left)
		//--------------------------------------------------
        datalist.clear ();
		time_t  tref;
		for (auto dcm : setUsedDataCenters) {
				tref = reader->getRefDateForDataCenter (dcm);
			// DBGN(tref);
			if (tref != 0) {
				QString stref = "Ref ";
				if (dcm != OTHER_DATA_CENTER)
					stref += DataCodeStr::toString(dcm);
				stref += ": "+Util::formatDateTimeLong (tref);
				datalist.append (stref);
			}
		}
		if (!datalist.empty()) {
			pnt.setFont (fontdate);
			w = 0;  // get largest string data
			for (int i = 0; i < datalist.size(); i++) {
                int t = fmdate.horizontalAdvance (datalist.at(i))+5;
				if (t>w)
					w = t;
			}
			n = datalist.size ();
			dy = fontdate.pointSize()+2;
			h = n*dy+2;
			// A. Degwerth [Cassidian] added support of Arabic language
			x = QApplication::isRightToLeft() ? proj->getW() - w : 0;
			y = proj->getH() - h;
			pnt.setPen(transpcolor);
			pnt.drawRect(x,y,w,h);
			pnt.setPen(textcolor);
			for (int i = 0; i < datalist.size(); i++) {
				pnt.drawText(x+3, y+(i+1)*dy+2, datalist.at(i));
			}
		}
		//--------------------------------------------------
        // Signature XyGrib (coin bas droite)
		//--------------------------------------------------
        QString sign = tr("MyGrib");
        pnt.setFont(fontsign);
        w = fmsign.horizontalAdvance(sign)+5;
		dy = fontsign.pointSize()+1;
        h = dy+2;
        x = QApplication::isRightToLeft() ? 0 : proj->getW() - w;
        y = proj->getH() - h;
        pnt.setPen(transpcolor);
        pnt.drawRect(x,y,w,h);
        pnt.setPen(textcolor);
        pnt.drawText(x+3, y+dy, sign);
	}
}


//===========================================================
QPixmap * MapDrawer::createPixmap_GriddedData ( 
						time_t date, 
						bool isEarthMapValid, 
						GriddedPlotter *plotter,
						Projection *proj,
						const QList<POI*>& lspois )
{
	QPixmap *pixmap = new QPixmap(proj->getW(), proj->getH());

	QPainter pnt;
	pnt.begin (pixmap);
	
		if (plotter) {
			plotter->setCurrentDate (date);
			this->draw_GSHHS_and_GriddedData (pnt, true, isEarthMapValid, proj, plotter);
		}
		else {
			this->draw_GSHHS (pnt, true, isEarthMapValid, proj);
		}
		// Ajoute les pOIs visibles
		for (auto poi : lspois) {
            if (poi->isVisible()) {
				poi->drawContent (pnt, proj, true);
			}
		}
	pnt.end();
	return pixmap;
}

