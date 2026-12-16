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

#include "../MapTiming.h"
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
static QFont cityFont(int fontCode)
{
    QFont font = Font::getFont(fontCode);
    font.setWeight(QFont::DemiBold);
    font.setItalic(false);
    if (font.pixelSize() > 0)
        font.setPixelSize(qMax(12, font.pixelSize()));
    else if (font.pointSizeF() > 0)
        font.setPointSizeF(qMax(10., font.pointSizeF()));
    return font;
}

bool compareCities_sup(GisCity *a, GisCity *b)
{
	return a->population > b->population;
}
//-----------------------------------------------------------------------
void GisReader::drawCitiesNames (QPainter &pnt, Projection *proj, int level, QRegion occupied,
                                const QMap<int, QList<QPair<QPoint, QString>>> &places)
{
    pnt.save();
    pnt.setRenderHint(QPainter::Antialiasing);
    auto *timing = MapTiming::active;
    std::vector<GisCity*> visible;
    for (auto *city : lsCities) {
        if (city->level <= level && proj->isPointVisible(city->x,city->y))
            visible.push_back(city);
    }
    std::sort(visible.begin(),visible.end(),compareCities_sup);
    if (timing) timing->mark(MapTiming::CitySearch);
    const QRect viewport(0, 0, proj->getW(), proj->getH());
    QHash<QString, QList<QPoint>> drawn;
    auto placeLabel = [&](const QString &name, QPoint point, const QFont &font, int tier) {
        const auto key = name.toCaseFolded();
        for (const auto &other : drawn.value(key))
            if ((other - point).manhattanLength() < 140) return;
        const QRect marker(point.x()-4, point.y()-4, 9, 9);
        if (!viewport.contains(marker) || occupied.intersects(marker)) return;
        pnt.setFont(font);
        const auto metrics = pnt.fontMetrics();
        const int w = metrics.horizontalAdvance(name) + 8, h = metrics.height() + 4;
        for (QPoint offset : {QPoint(-w/2,-h-5), QPoint(-w/2,6), QPoint(6,-h/2), QPoint(-w-5,-h/2)}) {
            const QRect label(point + offset, QSize(w,h));
            if (!viewport.contains(label) || occupied.intersects(label)) continue;
            if (timing) timing->mark(MapTiming::CityLayout);
            QPainterPath text;
            text.addText(0,0,font,name);
            text.translate(QPointF(label.center()) - text.boundingRect().center());
            pnt.strokePath(text, QPen(QColor(8,29,48,215), 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            pnt.fillPath(text,Qt::white);
            pnt.setPen(QPen(Qt::white,1.2));
            pnt.setBrush(QColor(16,43,65));
            pnt.drawEllipse(point,3,3);
            if (timing) timing->mark(MapTiming::CityPaint);
            const int gap = tier == 4 && level == 4 ? 12 : 1;
            occupied += label.adjusted(-gap, -gap/2, gap, gap/2);
            occupied += marker;
            drawn[key].append(point);
            return;
        }
    };
    auto city = visible.begin();
    for (int tier = 1; tier <= level && tier <= 5; ++tier) {
        while (city != visible.end() && (*city)->level == tier) {
            auto *item = *city++;
            int x, y;
            proj->map2screen(item->x, item->y, &x, &y);
            placeLabel(item->name, QPoint(x,y), cityFont(item->fontCode), tier);
        }
        const auto it = places.constFind(tier);
        if (it == places.cend()) continue;
        const int fonts[] = {0, FONT_MapCity_1, FONT_MapCity_2, FONT_MapCity_3, FONT_MapCity_4, FONT_MapCity_5};
        const auto font = cityFont(fonts[tier]);
        for (const auto &extra : it.value())
            placeLabel(extra.second, extra.first, font, tier);
    }
    pnt.restore();
}

