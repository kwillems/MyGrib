#include "RegionalDownload.h"
#include "DownloadCatalog.h"
#include "GribTools.h"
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
    const QString title = package.icon ? "ICON-D2 · OpenSkiron" : "HARMONIE · Euros Zeilen";
    auto fail = [&](QString error) {
        QMessageBox::warning(parent,title,error);
        return QString();
    };
    QUrl finalUrl;
    bool cancelled = false;
    QString error;
    auto fetch = [&](const QUrl &url, int limit, const QString &label) {
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
        request.setTransferTimeout(60000);
        request.setRawHeader("User-Agent","MyGrib (https://github.com/kwillems/MyGrib)");
        QProgressDialog progress(label, nl ? "Annuleren" : "Cancel",0,0,parent);
        progress.setWindowTitle(title);
        progress.setAutoClose(false);
        progress.setAutoReset(false);
        progress.setMinimumDuration(0);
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
        QObject::connect(reply,&QNetworkReply::readyRead,&progress,read);
        QObject::connect(reply,&QNetworkReply::downloadProgress,&progress,[&](qint64 done,qint64 total) {
            if (total > 0 && done <= total) {
                progress.setMaximum(100);
                progress.setValue(int(100.0*done/total));
            }
        });
        QObject::connect(reply,&QNetworkReply::finished,&progress,&QDialog::accept);
        cancelled = !reply->isFinished() && progress.exec() != QDialog::Accepted;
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
    if (package.icon) {
        const auto json = fetch(iconIndex,65536,nl ? "Modelrun opzoeken…" : "Looking up model run…");
        if (cancelled) return {};
        bool stale = false;
        url = iconUrl(json,QDateTime::currentDateTimeUtc(),stale);
        if (!url.isValid()) {
            const auto directoryData = fetch(iconDirectory,1024*1024,
                nl ? "Actuele bestanden bij OpenSkiron opzoeken…" : "Checking current files at OpenSkiron…");
            if (cancelled) return {};
            if (directoryData.isEmpty()) {
                if (stale) return fail(nl ?
                    "De ICON-D2-catalogus verwijst naar een verouderde of toekomstige modelrun. "
                    "De actuele lijst bij OpenSkiron is niet bereikbaar. Probeer het later opnieuw." :
                    "The ICON-D2 catalog lists an outdated or future run. "
                    "The current OpenSkiron listing is unavailable. Try again later.");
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
    const auto data = fetch(url,256*1024*1024,url.fileName());
    if (cancelled) return {};
    if (data.isEmpty()) return fail(error);
    if (!(package.icon ? supportedGrib2(data) : GribTools::completeEurosFile(data)))
        return fail(nl ? "Ongeldig, onvolledig of niet ondersteund GRIB-bestand."
                       : "Invalid, incomplete or unsupported GRIB file.");

    auto name = url.fileName();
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
