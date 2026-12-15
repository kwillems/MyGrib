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
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor paper = palette().color(QPalette::Window);
    paper.setAlpha(232);
    painter.setPen(Qt::NoPen);
    painter.setBrush(paper);
    painter.drawRoundedRect(rect(), 12, 12);
    painter.setPen(palette().color(QPalette::WindowText));
    const int line = painter.fontMetrics().height() + 2;
    painter.drawText(0, 4, width(), line, Qt::AlignCenter, Util::getDataUnit(dtc));
    const int count = sc->colors.size();
    const int bottom = height() - line/2 - 4;
    const int span = bottom - 2*line;
    if (span < line) return;
    const int stride = qMax(1, int(std::ceil(double(count)*line/span)));
    for (int i = 0; i < count; ++i) {
        const double value = sc->colors[i]->vmax;
        const int y = bottom - (i+1)*span/count;
        const int end = bottom - i*span/count;
        painter.fillRect(9, y, 16, end-y,
                         QColor::fromRgba(datacolors->getDataCodeColor(dtc, value, true)));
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
