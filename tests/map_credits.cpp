#include "MapCredits.h"
#include "MarineMap.h"
#include <QApplication>
#include <QDialog>
#include <QLabel>
#include <QLocale>
#include <QToolButton>
#include <QDebug>

#define CHECK(test) do { if (!(test)) { qCritical() << __LINE__ << #test; return 1; } } while (false)

int main(int argc,char **argv)
{
    QApplication app(argc,argv);
    QLocale::setDefault(QLocale("nl_NL"));
    QWidget map;
    map.resize(850,500);
    MapCredits credits(&map);
    map.show();
    const QRegion timeline(0,420,850,80);
    MarineMap state;
    credits.sync(state,false,timeline);
    CHECK(credits.isHidden());
    state.active=true;
    state.layerCredit=" · OpenSeaMap · Geen bodemlaag · Niet voor navigatie";
    credits.sync(state,false,timeline);
    app.processEvents();
    auto *button=credits.findChild<QToolButton *>("mapInfo");
    auto *label=credits.findChild<QLabel *>();
    CHECK(button && button->isVisible() && label && label->text().contains("OpenStreetMap"));
    CHECK(!credits.geometry().intersects(timeline.boundingRect()));
    if (argc>1) credits.grab().save(argv[1]);
    QEventLoop wait;
    QTimer::singleShot(5200,Qt::PreciseTimer,&wait,&QEventLoop::quit);
    wait.exec();
    credits.sync(state,true,timeline);
    CHECK(!label->text().contains("OpenStreetMap") && label->text().contains("OpenMapTiles.org"));
    CHECK(label->text().contains("OpenSeaMap") && label->text().contains("Niet voor navigatie"));
    CHECK(!credits.geometry().intersects(timeline.boundingRect()));
    if (argc>2) credits.grab().save(argv[2]);
    bool opened=false;
    QTimer::singleShot(0,[&] {
        auto *dialog=qobject_cast<QDialog *>(app.activeModalWidget());
        if (!dialog) return;
        auto *body=dialog->findChild<QLabel *>();
        opened=body && body->openExternalLinks() && body->text().contains("openstreetmap.org/copyright")
               && body->text().contains("OpenSeaMap") && body->text().contains("Rijkswaterstaat");
        if (argc>3) dialog->grab().save(argv[3]);
        dialog->accept();
    });
    button->click();
    CHECK(opened);
    state.layerCredit=" · Offline NL · 2026-12-18 · Auto · Natural Earth";
    credits.sync(state,true,timeline);
    CHECK(label->text().contains("OpenStreetMap") && label->text().contains("Natural Earth")
          && !label->text().contains("OpenMapTiles"));
    opened=false;
    QTimer::singleShot(0,[&] {
        auto *dialog=qobject_cast<QDialog *>(app.activeModalWidget());
        if (!dialog) return;
        auto *body=dialog->findChild<QLabel *>();
        opened=body && body->text().contains("openstreetmap.org/copyright")
               && body->text().contains("Geofabrik · NL · 2026-12-18")
               && body->text().contains("naturalearthdata.com") && !body->text().contains("OpenFreeMap");
        dialog->accept();
    });
    button->click();
    CHECK(opened);
    state.layerCredit=" · Offline World";
    credits.sync(state,true,timeline);
    CHECK(label->text().contains("Natural Earth") && !label->text().contains("OpenStreetMap"));
    state.active=false;
    credits.sync(state,false,timeline);
    CHECK(credits.isHidden());
    return 0;
}
