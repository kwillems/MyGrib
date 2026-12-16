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

#include <algorithm>
#include <QRegion>
#include <QPainterPath>

#include "GisReader.h"

GisCity::GisCity (const QString &country, const QString &name, int pop, float lon, float lat)
	: GisPoint(lon, lat)
{
	this->country = country;
	this->name = name;
	this->population = pop;
	if (population >= 1000000) {
		level = 1;
		fontCode = FONT_MapCity_1;
	}
	else if (population >= 100000) {
		level = 2;
		fontCode = FONT_MapCity_2;
	}
	else if (population >= 10000) {
		level = 3;
		fontCode = FONT_MapCity_3;
	}
	else if (population >= 1000) {
		level = 4;
		fontCode = FONT_MapCity_4;
	}
	else {
		//DBGQS(country+" "+name);
		level = 5;
		fontCode = FONT_MapCity_5;
	}
}

//==========================================================
// GisReader
//==========================================================
GisReader::GisReader()
{
    QString lang = Util::getSetting("appLanguage", "none").toString();
    
    QString fname;
    bool ok1, ok2, ok3;
    char *buf;
    GisCountry *country;
    GisCity    *city;
    long szmax = 32000000;
    buf = new char[szmax];
    assert(buf);
    ZUFILE *f;
    
    //------------------------------------
    // Read countries file
    //------------------------------------
    fname = (lang == "fr") ?
             Util::pathGis()+"countries_fr.txt.gz" : Util::pathGis()+"countries_en.txt.gz";
			
    f = zu_open (qPrintable(fname), "rb");
    if (f != nullptr) {
        long sz = zu_read(f, buf, szmax);
        QByteArray barr(buf, sz);
        QList<QByteArray> blist = barr.split('\n');
        for (const auto & bline : blist)
        {
            QList<QByteArray> bwords = bline.split(';');
            if (bwords.size() == 4) {
                country = new GisCountry(
                            bwords.at(0).trimmed(),
                            bwords.at(1).trimmed(),
                            bwords.at(3).toFloat(&ok1),
                            bwords.at(2).toFloat(&ok2)
                        );
                if (ok1 && ok2) {
                    assert(country);
                    lsCountries.push_back(country);
                }
                else
                	delete country;
            }
        }
        zu_close(f);
    }
    //------------------------------------
    // Read cities files
    //------------------------------------
    QDir dir (Util::pathGis());
	dir.setFilter(QDir::Files | QDir::Hidden | QDir::NoSymLinks);
	QFileInfoList list = dir.entryInfoList();
    for (const auto & fileInfo : list) {
        fname = fileInfo.fileName();
		if (fname.indexOf ("cities",0,Qt::CaseInsensitive) == 0) {
			// DBGQS(fname);
			f = zu_open( qPrintable(Util::pathGis()+fname), "rb");
            if (f != nullptr) {
				long sz = zu_read(f, buf, szmax);
				QByteArray barr(buf, sz);
				// barr.replace("\n","\r\n");
				QList<QByteArray> blist = barr.split('\n');
				//DBG("%d", blist.size());
				for (const auto & bline : blist)
				{
						QList<QByteArray> bwords = bline.split(';');
					if (bwords.size() >= 5) {
						city = new GisCity(
									bwords.at(0).trimmed(),
									bwords.at(1).trimmed(),
									bwords.at(2).trimmed().toInt(&ok3),
									bwords.at(4).trimmed().toFloat(&ok1),
									bwords.at(3).trimmed().toFloat(&ok2)
								);
						if (ok1 && ok2 && ok3) {
							assert(city);
							lsCities.push_back(city);
						}
						else
							delete city;
					}
				}
				zu_close(f);
				//DBG("%d", lsCities.size());
			}
		}
	}
	
    delete [] buf;
}

//-----------------------------------------------------------------------
// Destructeur
GisReader::~GisReader() {
    clearLists();
}

//------------------------------------------------------
void GisReader::clearLists() {
    for (auto & lsCountrie : lsCountries) {
        delete lsCountrie;
    }
    lsCountries.clear();
    
    for (auto & lsCitie : lsCities) {
        delete lsCitie;
    }
    lsCities.clear();
}


//-----------------------------------------------------------------------
void GisPoint::draw(QPainter */*img*/, Projection */*proj*/)
{
}
//-----------------------------------------------------------------------
void GisCountry::draw(QPainter *pnt, Projection *proj)
{
    int x0, y0;
    if (proj->isPointVisible(x,y)) {
        proj->map2screen(x, y, &x0, &y0);
        pnt->drawText(QRect(x0,y0,1,1), Qt::AlignCenter|Qt::TextDontClip, name);
    }
}

//-----------------------------------------------------------------------
void GisReader::drawCountriesNames(QPainter &pnt, Projection *proj)
{
    pnt.setPen(QColor(120,100,60));
    pnt.setFont(Font::getFont(FONT_MapCountry));
    for (auto & lsCountrie : lsCountries) {
        lsCountrie->draw(&pnt, proj);
    }
}

//-----------------------------------------------------------------------
void GisCity::draw(QPainter *pnt, Projection *proj, int popmin)
{
    if (population < popmin)
        return;
    int x0, y0;
	if (proj->isPointVisible(x,y)) {
        proj->map2screen(x, y, &x0, &y0);
        pnt->drawEllipse(x0-2,y0-2, 5,5);
        pnt->drawText(QRect(x0,y0-7,1,1), Qt::AlignCenter|Qt::TextDontClip, name);
    }
}
//-----------------------------------------------------------------------
void GisCity::drawCityName (QPainter *pnt, QRect *rectName)
{
	// Warning: getRectName must be called first !!!
    const QColor ink(16,43,65);
    pnt->save();
    QPainterPath text;
    text.addText(0,0,pnt->font(),name);
    text.translate(QPointF(rectName->center()) - text.boundingRect().center());
    pnt->setPen(QPen(QColor(8,29,48,215), 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    pnt->setBrush(Qt::NoBrush);
    pnt->drawPath(text);
    pnt->fillPath(text,Qt::white);
    pnt->setPen(QPen(Qt::white,1.2));
    pnt->setBrush(ink);
    pnt->drawEllipse(QPoint(x0,y0),3,3);
    pnt->restore();
}
//-----------------------------------------------------------------------
void GisCity::getRectName (QPainter *pnt, Projection *proj, QRect *rectName)
{
	proj->map2screen(x, y, &x0, &y0);
	QFont font = Font::getFont(fontCode);
    font.setWeight(QFont::DemiBold);
    if (font.pixelSize() > 0)
        font.setPixelSize(qMax(12, font.pixelSize()));
    else if (font.pointSizeF() > 0)
        font.setPointSizeF(qMax(10., font.pointSizeF()));
    pnt->setFont(font);
    const QFontMetrics metrics(font);
    const int w = metrics.horizontalAdvance(name)+10;
    const int h = metrics.height()+4;
    *rectName = QRect(x0-w/2, y0-h-5, w, h);
}
//-----------------------------------------------------------------------
bool compareCities_sup(GisCity *a, GisCity *b)
{
	return a->population > b->population;
}
//-----------------------------------------------------------------------
void GisReader::drawCitiesNames (QPainter &pnt, Projection *proj, int level, QRegion occupied)
{
    pnt.save();
    std::vector<GisCity*> visible;
    for (auto *city : lsCities) {
        if (city->level <= level && proj->isPointVisible(city->x,city->y))
            visible.push_back(city);
    }
    std::sort(visible.begin(),visible.end(),compareCities_sup);
    for (auto *city : visible) {
        QRect label;
        city->getRectName(&pnt,proj,&label);
        const QRect bounds = label.adjusted(-3,-2,3,10);
        if (!QRect(0, 0, proj->getW(), proj->getH()).contains(bounds) || occupied.intersects(bounds)) continue;
        city->drawCityName(&pnt,&label);
        occupied += bounds;
    }
    pnt.restore();
}

