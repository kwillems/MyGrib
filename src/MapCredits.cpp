// SPDX-License-Identifier: GPL-3.0-or-later
#include "MapCredits.h"
#include "MarineMap.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLocale>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
bool dutch() { return QLocale().language()==QLocale::Dutch; }
bool regional(const QString &layers)
{
    return layers.startsWith(" · Offline ") && !layers.startsWith(" · Offline World");
}
QString link(const QString &url, const QString &name, bool dark)
{
    return QString("<a style='color:%1' href='%2'>%3</a>")
        .arg(dark ? "#9ddaff" : "#135783",url.toHtmlEscaped(),name);
}
}

MapCredits::MapCredits(QWidget *parent) : QFrame(parent)
{
    hide();
    setObjectName("mapCredits");
    auto *row=new QHBoxLayout(this);
    row->setContentsMargins(3,3,9,3);
    row->setSpacing(6);
    auto *info=new QToolButton(this);
    info->setObjectName("mapInfo");
    info->setText("i");
    info->setFixedSize(22,22);
    info->setFocusPolicy(Qt::StrongFocus);
    info->setCursor(Qt::PointingHandCursor);
    info->setAccessibleName(dutch() ? "Kaartbronnen en licenties" : "Map sources and licences");
    info->setToolTip(info->accessibleName());
    connect(info,&QToolButton::clicked,this,&MapCredits::showSources);
    row->addWidget(info);
    label=new QLabel(this);
    label->setOpenExternalLinks(true);
    label->setWordWrap(true);
    row->addWidget(label);
    intro.setSingleShot(true);
    intro.setTimerType(Qt::PreciseTimer);
    connect(&intro,&QTimer::timeout,this,&MapCredits::arrange);
}

void MapCredits::sync(const MarineMap &map, bool night, const QRegion &controls)
{
    if (!map.active) {
        intro.stop();
        hide();
        return;
    }
    const auto size=parentWidget()->size();
    if (!isHidden() && dark==night && layers==map.layerCredit && size==viewport && controls==occupied)
        return;
    if (isHidden() || dark!=night) {
        dark=night;
        setStyleSheet(QString(
            "#mapCredits {background:%1;border-radius:12px;}"
            "#mapCredits QLabel {background:transparent;color:%2;font-size:12px;}"
            "#mapInfo {color:%2;border:1px solid %2;border-radius:11px;font:bold 15px serif;}"
            "#mapInfo:hover,#mapInfo:focus {background:%2;color:%3;}")
            .arg(dark ? "rgba(19,36,49,225)" : "rgba(248,252,255,225)",
                 dark ? "#e1edf4" : "#243e50",dark ? "#132431" : "#f8fcff"));
    }
    if (isHidden()) intro.start(5000);
    layers=map.layerCredit;
    viewport=size;
    occupied=controls;
    arrange();
    show();
}

void MapCredits::arrange()
{
    QString text=link("https://openmaptiles.org/","© OpenMapTiles.org",dark);
    if (intro.isActive())
        text="OpenFreeMap · "+text+" · "+link("https://www.openstreetmap.org/copyright","© OpenStreetMap contributors",dark);
    if (regional(layers))
        text=link("https://www.openstreetmap.org/copyright","© OpenStreetMap contributors",dark);
    if (layers.startsWith(" · Offline World"))
        text=link("https://www.naturalearthdata.com/","Natural Earth",dark);
    label->setText(text+layers.toHtmlEscaped());
    label->setWordWrap(false);
    const int preferred=label->sizeHint().width()+44;
    label->setWordWrap(true);
    const int width=qMin(preferred,qMax(100,viewport.width()-32));
    const int height=qMax(28,layout()->heightForWidth(width));
    QRect box(12,viewport.height()-height-10,width,height);
    // Keep the bottom-left position above the timeline. On small screens
    // use the space alongside the weather panel when necessary.
    for (int y=box.top();y>=6;y-=4) {
        const QRect candidate(12,y,width,height);
        if (!occupied.intersects(candidate)) {
            setGeometry(candidate);
            return;
        }
    }
    const QRegion free=QRegion(parentWidget()->rect().adjusted(8,8,-8,-8))-occupied;
    for (const QRect &r : free) {
        if (r.width()<160) continue;
        const int w=qMin(width,r.width());
        const int h=qMax(28,layout()->heightForWidth(w));
        if (h<=r.height()) box=QRect(r.left(),r.bottom()-h+1,w,h);
    }
    setGeometry(box);
}

void MapCredits::showSources()
{
    const bool nl=dutch();
    QDialog dialog(this);
    dialog.setWindowTitle(nl ? "Kaartbronnen en licenties" : "Map sources and licences");
    dialog.setStyleSheet(dark ? "QDialog {background:#132431;} QLabel {color:#e1edf4;}" :
                                "QDialog {background:#f8fcff;} QLabel {color:#243e50;}");
    auto *layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(22,18,22,16);
    auto *body=new QLabel(&dialog);
    body->setWordWrap(true);
    body->setOpenExternalLinks(true);
    body->setTextInteractionFlags(Qt::TextBrowserInteraction);
    body->setFixedWidth(390);
    auto ref=[this](const QString &url,const QString &name){return link(url,name,dark);};
    QString text=nl ? "<h3>Maritieme kaart</h3>" : "<h3>Maritime map</h3>";
    text+=ref("https://openfreemap.org/","OpenFreeMap")+
          (nl ? " · vectortegels<p>Kaartontwerp aangepast door MyGrib<br>" :
                " · vector tiles<p>Map design adapted by MyGrib<br>")+
          ref("https://openmaptiles.org/","© OpenMapTiles")+" · "+
          ref("https://creativecommons.org/licenses/by/4.0/","CC BY 4.0")+"</p>"+
          ref("https://www.openstreetmap.org/copyright","© OpenStreetMap contributors")+" · "+
          ref("https://opendatacommons.org/licenses/odbl/1-0/","ODbL");
    text+=nl ? "<h3>Optionele kaartlagen</h3>" : "<h3>Optional layers</h3>";
    text+=ref("https://www.openseamap.org/","OpenSeaMap")+
          (nl ? " · zeetekens<br>Kaarttegels onder " : " · seamarks<br>Map tiles under ")+
          ref("https://creativecommons.org/licenses/by-sa/2.0/","CC BY-SA 2.0")+
          (nl ? " · gegevens onder ODbL<p>" : " · data under ODbL<p>")+
          ref("https://geo.rijkswaterstaat.nl/services/ogc/gdr/bodemhoogte_ijsselmeergebied/ows?service=WMS&request=GetCapabilities","Rijkswaterstaat")+
          (nl ? " · IJsselmeergebied, 2022<br>Bodemhoogte ten opzichte van NAP</p><b>Niet voor navigatie</b>" :
                " · IJsselmeer area, 2022<br>Bed elevation relative to NAP</p><b>Not for navigation</b>");
    if (regional(layers)) {
        const auto maps=layers.section(" · Auto",0,0).mid(QStringLiteral(" · Offline ").size());
        text=nl ? "<h3>Offline detailkaarten</h3>" : "<h3>Offline detail maps</h3>";
        text+=ref("https://www.openstreetmap.org/copyright","© OpenStreetMap contributors")
             +" · "+ref("https://opendatacommons.org/licenses/odbl/1-0/","ODbL")
             +"<p>Geofabrik · "+maps.toHtmlEscaped()+"</p>";
        if (layers.contains(" · Auto"))
            text+=nl ? "<p>Bij inzoomen verschijnt automatisch de beschikbare detailkaart.</p>"
                     : "<p>Available regional detail appears automatically when zooming in.</p>";
        if (layers.contains(" · Natural Earth"))
            text+=ref("https://www.naturalearthdata.com/","Natural Earth")
                 +(nl ? " · overzicht buiten het detailgebied" : " · overview outside the detail area");
        text+=nl ? "<p>Niet voor navigatie.</p>" : "<p>Not for navigation.</p>";
    }
    if (layers.startsWith(" · Offline World"))
        text=ref("https://www.naturalearthdata.com/","Natural Earth") + (nl ? "<p>Wereldkaart 1 op 10 miljoen. Geen havendetails. Niet voor navigatie.</p>" : "<p>World overview 1 to 10 million. No harbour detail. Not for navigation.</p>");
    body->setText(text);
    layout->addWidget(body);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}
