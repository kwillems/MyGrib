#include "RegionalDownload.h"
#include "DownloadCatalog.h"
#include "GribTools.h"
#include "DwdWind.h"
#include <QEventLoop>
#include "Util.h"
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace Downloads {
QString download(QWidget *parent, QNetworkAccessManager *network, const Package &package,
                 const QString &directory, bool nl)
{
    const QString title = package.dwd ? "ICON-D2 · DWD" : package.icon ? "ICON-D2 · OpenSkiron" : "HARMONIE · Euros Zeilen";
    auto fail = [&](QString error) {
        QMessageBox::warning(parent,title,error);
        return QString();
    };
    QUrl finalUrl;
    bool cancelled = false;
    QString error;
    QProgressDialog progress("",nl ? "Annuleren" : "Cancel",0,0,parent);
    progress.setWindowTitle(title);
    progress.setWindowModality(Qt::WindowModal);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    progress.setMinimumDuration(0);
    auto fetch = [&](const QUrl &url, int limit, const QString &label, int step=0, int count=0) {
        if (cancelled || progress.wasCanceled()) {
            cancelled = true;
            return QByteArray();
        }
        progress.setLabelText(label);
        progress.setRange(0,count);
        if (step) progress.setValue(step-1);
        progress.show();
        QEventLoop loop;
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
        request.setTransferTimeout(60000);
        request.setRawHeader("User-Agent","MyGrib (https://github.com/kwillems/MyGrib)");
        QByteArray data;
        auto *reply = network->get(request);
        reply->setReadBufferSize(512*1024);
        bool oversized = false;
        auto read = [&] {
            data.append(reply->readAll());
            if (data.size() > limit && !oversized) {
                oversized = true;
                reply->abort();
            }
        };
        QObject::connect(reply,&QNetworkReply::readyRead,&loop,read);
        QObject::connect(reply,&QNetworkReply::downloadProgress,&loop,[&](qint64 done,qint64 total) {
            if (!count && total > 0 && done <= total) {
                progress.setMaximum(100);
                progress.setValue(int(100.0*done/total));
            }
        });
        QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
        QObject::connect(&progress,&QProgressDialog::canceled,&loop,[&]{
            cancelled = true;
            loop.quit();
        });
        if (!reply->isFinished() && !progress.wasCanceled()) loop.exec();
        cancelled = cancelled || progress.wasCanceled() || !reply->isFinished();
        if (cancelled) reply->abort();
        if (reply->isReadable()) read();
        finalUrl = reply->url();
        reply->deleteLater();
        if (cancelled) return QByteArray();
        if (oversized || reply->error() != QNetworkReply::NoError || data.isEmpty()) {
            error = oversized ? (nl ? "Bestand te groot." : "File too large.") :
                 (nl ? "Download mislukt. " : "Download failed. ") + reply->errorString();
            return QByteArray();
        }
        return data;
    };

    auto url = eurosUrl(package.region,package.wind);
    QByteArray data;
    QString name;
    if (package.dwd) {
        const auto forecast = DwdWind::download([&](const QUrl &file, int step, int count) {
            const QString label = step ? QString("ICON-D2 · %1 / %2").arg(step).arg(count) :
                (nl ? "Volledige modelrun opzoeken…" : "Looking up complete forecast…");
            return fetch(file,step ? 4*1024*1024 : 65536,label,step,count);
        },QDateTime::currentDateTimeUtc(),package.options);
        progress.hide();
        if (cancelled) return {};
        if (forecast.grib.isEmpty()) {
            if (!error.isEmpty()) return fail(error);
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
    } else if (package.icon) {
        const auto json = fetch(iconIndex,65536,nl ? "Modelrun opzoeken…" : "Looking up model run…");
        if (cancelled) return {};
        bool stale = false;
        url = iconUrl(json,QDateTime::currentDateTimeUtc(),stale);
        if (!url.isValid()) {
            const auto directoryData = fetch(iconDirectory,1024*1024,
                nl ? "Actuele bestanden bij OpenSkiron opzoeken…" : "Checking current files at OpenSkiron…");
            if (cancelled) return {};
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
                return fail(error);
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
        data = fetch(url,256*1024*1024,url.fileName());
        progress.hide();
        name = url.fileName();
    }
    if (cancelled) return {};
    if (data.isEmpty()) return fail(error);
    if (!(package.icon ? supportedGrib2(data) : GribTools::completeEurosFile(data)))
        return fail(nl ? "Ongeldig, onvolledig of niet ondersteund GRIB-bestand."
                       : "Invalid, incomplete or unsupported GRIB file.");

    if (!package.icon && QRegularExpression("^harmonie_xy_[0-9A-Za-z_-]+[.]grb$").match(finalUrl.fileName()).hasMatch())
        name = finalUrl.fileName();
    const auto dir = directory.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) : directory;
    const auto path = Util::getSaveFileName(parent,nl ? "GRIB-bestand opslaan" : "Save GRIB file",QDir(dir).filePath(name));
    if (path.isEmpty()) return {};
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data)!=data.size() || !file.commit())
        return fail(file.errorString());
    return path;
}
}
