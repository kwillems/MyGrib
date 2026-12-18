#include "RegionalDownload.h"
#include "DownloadCatalog.h"
#include "GribTools.h"
#include "DwdWind.h"
#include "OpenMeteo.h"
#include "DownloadTransfer.h"
#include "Util.h"
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace Downloads {
QString download(QWidget *parent, QNetworkAccessManager *network, const Package &package,
                 const QString &directory, bool nl, QString &summary)
{
    const QString title = package.openMeteo ? "ICON-D2 · Open-Meteo" : package.dwd ? "ICON-D2 · DWD" : package.icon ? "ICON-D2 · OpenSkiron" : "HARMONIE · Euros Zeilen";
    auto fail = [&](QString error) {
        QMessageBox::warning(parent,title,error);
        return QString();
    };
    DownloadTransfer progress(parent,network,title,nl);
    auto url = eurosUrl(package.region,package.wind);
    QByteArray data;
    QString name;
    if (package.dwd) {
        const auto now=QDateTime::currentDateTimeUtc();
        const auto forecast = package.openMeteo ? OpenMeteo::download(
            [&](const QUrl &file,int step,int count,OpenMeteo::Range *range) {
                const auto label=step>2 ? QString("Open-Meteo · %1/%2 · %3").arg(step).arg(count).arg(file.fileName()) :
                    step ? (nl ? "DWD-raster ophalen…" : "Downloading DWD grid…") :
                           (nl ? "Modelrun opzoeken…" : "Looking up model run…");
                return progress.fetch(file,step ? 4*1024*1024 : 65536,label,step,count,range);
            },now,package.options,package.area,
            [&](const QUrl &file,int step,int count,OpenMeteo::Ranges &parts) {
                return progress.fetchRanges(file,step,count,parts);
            }) :
        DwdWind::download([&](const QUrl &file, int step, int count) {
            const QString label = step ? (nl ? QString("ICON-D2 · Bestand %1 van %2") :
                                              QString("ICON-D2 · File %1 of %2")).arg(step).arg(count) :
                (nl ? "Volledige modelrun opzoeken…" : "Looking up complete forecast…");
            return progress.fetch(file,step ? 4*1024*1024 : 65536,label,step,count);
        },now,package.options);
        progress.hide();
        if (progress.cancelled()) return {};
        if (forecast.grib.isEmpty()) {
            if (package.openMeteo)
                return fail((progress.error().isEmpty() ? QString() : progress.error()+"\n")+
                    (nl ? "Geen volledige, actuele Open-Meteo-verwachting. Kies DWD als downloadbron om rechtstreeks te downloaden."
                        : "No complete current Open-Meteo forecast. Choose DWD as source to download directly."));
            if (!progress.error().isEmpty()) return fail(progress.error());
            return fail(nl ? "Geen volledige, leesbare ICON-D2-verwachting van de afgelopen 12 uur gevonden bij DWD."
                           : "No complete, readable ICON-D2 forecast from the last 12 hours found at DWD.");
        }
        data = forecast.grib;
        const auto &o = package.options;
        const QString profile = o.fields==DwdWind::Sailing ? (nl ? "Zeilen" : "Sailing") :
            o.fields==DwdWind::Compact ? "Compact" :
            o.fields==DwdWind::Extended ? (nl ? "Uitgebreid" : "Extended") :
            QString(nl ? "Aangepast-%1" : "Custom-%1").arg(o.fields,0,16);
        name = QString("DWD_ICON-D2_NL_%1Z_%2h_%3h_%4.grb2")
            .arg(forecast.run.toString("yyyyMMdd-HH")).arg(o.hours).arg(o.interval)
            .arg(profile);
        if (package.openMeteo) {
            const auto &a=package.area;
            name.replace("DWD_ICON-D2_NL",QString("Open-Meteo_ICON-D2_%1_%2_%3_%4")
                .arg(a.left(),0,'f',2).arg(a.top(),0,'f',2).arg(a.right(),0,'f',2).arg(a.bottom(),0,'f',2));
        }
    } else if (package.icon) {
        const auto json = progress.fetch(iconIndex,65536,nl ? "Modelrun opzoeken…" : "Looking up model run…");
        if (progress.cancelled()) return {};
        bool stale = false;
        url = iconUrl(json,QDateTime::currentDateTimeUtc(),stale);
        if (!url.isValid()) {
            const auto directoryData = progress.fetch(iconDirectory,1024*1024,
                nl ? "Actuele bestanden bij OpenSkiron opzoeken…" : "Checking current files at OpenSkiron…");
            if (progress.cancelled()) return {};
            progress.hide();
            if (directoryData.isEmpty()) {
                if (stale) {
                    QString message = nl ?
                        "Geen actuele ICON-D2-run in de catalogus. De bestandslijst van OpenSkiron is onbereikbaar." :
                        "No current ICON-D2 run in the catalog. The OpenSkiron file listing is unavailable.";
                    if (DwdWind::available())
                        message += nl ? "\n\nKies DWD als bron voor weergegevens zonder golven."
                                      : "\n\nChoose DWD for weather data without waves.";
                    return fail(message);
                }
                return fail(progress.error());
            }
            url = iconFromDirectory(directoryData,QDateTime::currentDateTimeUtc(),stale);
            if (!url.isValid()) {
                if (stale) return fail(nl ? "Geen actuele ICON-D2-run gevonden (maximaal 36 uur oud). Controleer ook de systeemklok."
                                          : "No current ICON-D2 run found (maximum age 36 hours). Check the system clock too.");
                return fail(nl ? "Geen ICON-D2-bestand voor Nederland gevonden bij OpenSkiron."
                               : "No Netherlands ICON-D2 file found at OpenSkiron.");
            }
        }
    }
    if (!package.dwd) {
        data = progress.fetch(url,256*1024*1024,url.fileName());
        progress.hide();
        name = url.fileName();
    }
    if (progress.cancelled()) return {};
    if (data.isEmpty()) return fail(progress.error());
    if (!(package.icon ? supportedGrib2(data) : GribTools::completeEurosFile(data)))
        return fail(nl ? "Ongeldig, onvolledig of niet ondersteund GRIB-bestand."
                       : "Invalid, incomplete or unsupported GRIB file.");

    if (!package.icon && QRegularExpression("^harmonie_xy_[0-9A-Za-z_-]+[.]grb$").match(progress.finalUrl().fileName()).hasMatch())
        name = progress.finalUrl().fileName();
    summary=progress.summary();
    const auto dir = directory.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) : directory;
    const auto path = Util::getSaveFileName(parent,nl ? "GRIB-bestand opslaan" : "Save GRIB file",QDir(dir).filePath(name));
    if (path.isEmpty()) return {};
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data)!=data.size() || !file.commit())
        return fail(file.errorString());
    return path;
}
}
