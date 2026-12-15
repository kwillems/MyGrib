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
#include "MapTheme.h"
#include <QPainter>
#include <cmath>

#include "ColorScaleWidget.h" 
#include "DataQString.h" 
#include "Font.h" 

//================================================================
ColorScaleGraph::ColorScaleGraph (QWidget *parent) : QWidget(parent)
{
	sc = nullptr;
	datacolors = nullptr;
}
//---------------------------------------------------------------
void ColorScaleGraph::setColorScale (DataColors *datacolors, const DataCode& dtc)
{
// 	DBGQS(DataCodeStr::toString(dtc));
	this->datacolors = datacolors;
	if (datacolors == nullptr)
		this->sc = nullptr;
	else
		this->sc = datacolors->getColorScale (dtc);
	this->dtc = dtc;
	update ();
}
//---------------------------------------------------------------
void ColorScaleGraph::paintEvent (QPaintEvent *)
{
    if (!sc || sc->colors.empty()) return;
    const bool night = MapTheme::dark();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor paper = palette().color(QPalette::Window);
    paper.setAlpha(232);
    painter.setPen(Qt::NoPen);
    painter.setBrush(paper);
    painter.drawRect(rect());
    painter.setPen(palette().color(QPalette::WindowText));
    const int line = painter.fontMetrics().height() + 2;
    const bool wind = dtc.dataType == GRB_WIND_SPEED || dtc.dataType == GRB_PRV_WIND_XY2D
        || dtc.dataType == GRB_WIND_GUST;
    QString unit = Util::getDataUnit(dtc);
    if (wind && unit == "kts") unit = "kn";
    painter.drawText(0, 4, width(), line, Qt::AlignCenter, unit);
    const int count = sc->colors.size();
    const int bottom = height() - line/2 - 4;
    const int span = bottom - 2*line;
    if (span < line) return;
    if (wind && count > 1 && sc->colors.back()->vmax > sc->colors.front()->vmax) {
        const double low = sc->colors.front()->vmax;
        const double high = sc->colors.back()->vmax;
        const bool smooth = Util::getSetting("colorMapSmooth",true).toBool();
        painter.setRenderHint(QPainter::Antialiasing,false);
        for (int dy=0; dy<=span; ++dy) {
            const double value = low + (high-low)*dy/span;
            painter.fillRect(8,bottom-dy,18,1,QColor::fromRgba(MapTheme::weather(sc->getColor(value,smooth),night)));
        }
        // Keep ticks proportional to the physical speed, even with uneven colour stops.
        const int ticks = qMin(15,span/line);
        for (int i=0; i<=ticks; ++i) {
            const int y = bottom - qRound(double(i)*span/ticks);
            const double value = low + (high-low)*i/ticks;
            painter.drawLine(26,y,31,y);
            painter.drawText(32,y-line/2,width()-37,line,Qt::AlignRight | Qt::AlignVCenter,
                             formatValue(value).trimmed());
        }
        return;
    }
    const int stride = qMax(1, int(std::ceil(double(count)*line/span)));
    for (int i = 0; i < count; ++i) {
        const double value = sc->colors[i]->vmax;
        const int y = bottom - (i+1)*span/count;
        const int end = bottom - i*span/count;
        painter.fillRect(9, y, 16, end-y,
                         QColor::fromRgba(MapTheme::weather(datacolors->getDataCodeColor(dtc, value, true),night)));
        if (i % stride == 0)
            painter.drawText(28, (y+end-line)/2, width()-34, line,
                             Qt::AlignRight | Qt::AlignVCenter, formatValue(value).trimmed());
    }
}
//------------------------------------------------------------
QString ColorScaleGraph::formatValue (double v)
{
	float t0, tv;
	switch (dtc.dataType) {
		case GRB_WIND_SPEED :
		case GRB_WIND_GUST :
		case GRB_PRV_WIND_XY2D :
		case GRB_PRV_WIND_JET :
			return Util::formatSpeed_Wind (v, false);
		case GRB_CUR_SPEED :
		case GRB_PRV_CUR_XY2D :
			return Util::formatSpeed_Current (v, false);
		case GRB_PRV_DIFF_TEMPDEW :
			t0 = Util::convertTemperature (273.15);
			tv = Util::convertTemperature (v+273.15);
			return QString("%1").arg(std::fabs(tv-t0),0,'f',1);
		case GRB_CLOUD_TOT : 
			return Util::formatPercentValue (v, false);
		case GRB_PRECIP_TOT :
        case GRB_PRECIP_RATE  :
            return QString("%1").arg(v,0,'f',2);
		case GRB_HUMID_REL :
			return Util::formatPercentValue (v, false);
		case GRB_WTMP :
		case GRB_TEMP :
		case GRB_TEMP_POT :
		case GRB_DEWPOINT :
		case GRB_PRV_THETA_E :
			return Util::formatTemperature_short (v, false);
		case GRB_SNOW_DEPTH :
			return Util::formatSnowDepth (v, false);
		case GRB_SNOW_CATEG :
			return QString("%1").arg(v,0,'f',0);
		case GRB_FRZRAIN_CATEG :
			return QString("%1").arg(v,0,'f',0);
		case GRB_CAPE :
			return Util::formatCAPEsfc (v, false);
		case GRB_WAV_SIG_HT :
		case GRB_WAV_MAX_HT :
			return Util::formatWaveHeight (v, false);
		case GRB_WAV_WHITCAP_PROB :
			return Util::formatWhiteCap (v, false);
		default :
			return QString("%1").arg(v,0,'f',0);
	}
}

//================================================================
ColorScaleWidget::ColorScaleWidget (QWidget *parent)
    : ColorScaleGraph(parent)
{
    setObjectName("ColorScaleWidget");
    setFixedWidth(88);
    setAttribute(Qt::WA_TransparentForMouseEvents);
}
