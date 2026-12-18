#include "DownloadTransfer.h"
#include "OpenMeteo.h"
#include <QEventLoop>
#include <QCoreApplication>
#include <QLocale>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QtMath>
#include <QVBoxLayout>

namespace Downloads {
namespace {
bool transient(QNetworkReply::NetworkError code, int status)
{
    if (status>=400)
        return status==408 || status==429 || status==500 || status==502 || status==503 || status==504;
    switch (code) {
    case QNetworkReply::ConnectionRefusedError:
    case QNetworkReply::RemoteHostClosedError:
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::TimeoutError:
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::NetworkSessionFailedError:
    case QNetworkReply::ProxyConnectionClosedError:
    case QNetworkReply::ProxyTimeoutError:
    case QNetworkReply::OperationCanceledError: // Qt transfer timeout, unless stopped by user
        return true;
    default:
        return false;
    }
}
}

DownloadTransfer::DownloadTransfer(QWidget *parent,QNetworkAccessManager *manager,
                                   const QString &title,bool dutch)
    : QDialog(parent), network(manager), nl(dutch)
{
    setWindowTitle(title);
    setWindowModality(Qt::WindowModal);
    setMinimumWidth(420);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18,16,18,16);
    layout->setSpacing(10);
    task = new QLabel;
    details = new QLabel;
    bar = new QProgressBar;
    bar->setTextVisible(false);
    task->setTextFormat(Qt::PlainText);
    details->setTextFormat(Qt::PlainText);
    details->setWordWrap(true);
    layout->addWidget(task);
    layout->addWidget(bar);
    layout->addWidget(details);
    auto *buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    buttons->addStretch();
    retry = new QPushButton(nl ? "Opnieuw proberen" : "Retry");
    retry->setObjectName("retryDownload");
    retry->hide();
    buttons->addWidget(retry);
    auto *stop = new QPushButton(nl ? "Annuleren" : "Cancel");
    buttons->addWidget(stop);
    connect(stop,&QPushButton::clicked,this,&QDialog::reject);
    connect(this,&QDialog::rejected,this,[this]{ stopped = true; });
}

void DownloadTransfer::display(qint64 bytes,qint64 size,int step,int count,const OpenMeteo::Range *range)
{
    const auto mb = [this](qint64 n) {
        return (nl ? QLocale(QLocale::Dutch) : QLocale::c()).toString(n/1e6,'f',2);
    };
    QString line = mb(stats.received);
    if (!step && size>0 && stats.received<=size && !completed) line += " / "+mb(size);
    line += " MB";
    const qint64 elapsed = stats.clock.elapsed();
    if (elapsed>=500)
        line += "   ·   "+mb(stats.received*1000/elapsed)+" MB/s";
    if (step || size>0) {
        const double part = size>0 ? qBound(0.,double(bytes)/size,1.) : 0.;
        bar->setRange(0,1000);
        const double done = range ? range->begin+part*(range->end-range->begin) : part;
        const double fraction = step ? (step-1+done)/count : done;
        bar->setValue(int(1000*fraction));
        line.prepend(QString::number(bar->value()/10)+"%   ·   ");
        if (elapsed>=3000 && fraction>=.05 && fraction<1) {
            const int remaining = qCeil(elapsed*(1.-fraction)/(1000*fraction));
            line += (nl ? QString("   ·   nog ca. %1") : QString("   ·   about %1 left"))
                        .arg(remaining>=60 ? QString::number(qCeil(remaining/60.))+" min"
                                           : QString::number(remaining)+" s");
        }
    } else {
        bar->setRange(0,0);
    }
    details->setText(line);
}

bool DownloadTransfer::waitForRetry(int seconds)
{
    QEventLoop loop;
    QTimer tick;
    const bool manual = seconds==0;
    connect(this,&QDialog::rejected,&loop,&QEventLoop::quit);
    connect(retry,&QPushButton::clicked,&loop,&QEventLoop::quit);
    retry->setVisible(manual);
    if (manual) {
        details->setText(failure+"\n"+(nl ? "Controleer je verbinding en probeer opnieuw." :
                                                "Check your connection and retry."));
        retry->setFocus();
    } else {
        auto countdown = [&] {
            details->setText((nl ? QString("Verbinding onderbroken. Nieuwe poging over %1 s.")
                                 : "Connection interrupted. Retrying in %1 s.").arg(seconds));
        };
        countdown();
        connect(&tick,&QTimer::timeout,&loop,[&,countdown] {
            if (--seconds==0) loop.quit();
            else countdown();
        });
        tick.start(1000);
    }
    if (!stopped && loop.exec()!=0) stopped = true;
    retry->hide();
    return !stopped && !QCoreApplication::closingDown();
}

QByteArray DownloadTransfer::fetch(const QUrl &url,int limit,const QString &label,int step,int count,OpenMeteo::Range *range)
{
    failure.clear();
    task->setText(label);
    if (!stats.clock.isValid()) stats.clock.start();
    if (stopped) return {};
    show();
    return receive(url,range ? range->length : limit,step,count,range,nullptr);
}

QNetworkReply *DownloadTransfer::start(const QUrl &url,const OpenMeteo::Range *range)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
    request.setAttribute(QNetworkRequest::AutoDeleteReplyOnFinishAttribute,false);
    request.setTransferTimeout(30000);
    request.setRawHeader("User-Agent","MyGrib (https://github.com/kwillems/MyGrib)");
    if (range) {
        const int limit=range->length;
        request.setRawHeader("Accept-Encoding","identity");
        if (range->offset<0) {
            request.setRawHeader("Range","bytes=-"+QByteArray::number(limit));
        } else {
            request.setRawHeader("Range","bytes="+QByteArray::number(range->offset)+"-"+
                                 QByteArray::number(range->offset+limit-1));
            request.setRawHeader("If-Match",range->object.etag);
        }
    }
    auto *reply = network->get(request);
    // Bound buffering even if a server ignores Range.
    reply->setReadBufferSize(range ? range->length+1 : 512*1024);
    return reply;
}

QByteArrayList DownloadTransfer::fetchRanges(const QUrl &url,int step,int count,OpenMeteo::Ranges &parts)
{
    if (stopped || parts.empty() || parts.size()>OpenMeteo::maxBatch) return {};
    if (!stats.clock.isValid()) stats.clock.start();
    QList<QNetworkReply *> pending;
    for (const auto &part : parts) pending.append(start(url,&part));
    QByteArrayList result;
    for (auto &part : parts) {
        // Requests run concurrently on Qt's network manager. Consume in order
        // so each part retains its existing validation and retry policy.
        auto data=receive(url,part.length,step,count,&part,pending.takeFirst());
        if (data.isEmpty()) {
            for (auto *other : pending) {
                if (!other->isFinished()) other->abort();
                other->deleteLater();
            }
            return {};
        }
        result.append(data);
    }
    return result;
}

QByteArray DownloadTransfer::receive(const QUrl &url,int limit,int step,int count,
                                     OpenMeteo::Range *range,QNetworkReply *reply)
{
    int attempts = 0;
    while (!stopped) {
        display(0,-1,step,count,range);
        QEventLoop loop;
        if (!reply) reply=start(url,range);

        QByteArray data;
        bool oversized = false;
        auto read = [&] {
            if (oversized || stopped) return;
            const auto chunk=reply->readAll();
            stats.received+=chunk.size(); // Include partial responses and retries.
            data.append(chunk);
            if (data.size()>limit) {
                oversized = true;
                reply->abort();
            }
        };
        connect(reply,&QNetworkReply::readyRead,&loop,read);
        connect(reply,&QNetworkReply::downloadProgress,&loop,[&](qint64 done,qint64 total) {
            if (reply->error()==QNetworkReply::NoError) display(done,total,step,count,range);
        });
        connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
        connect(this,&QDialog::rejected,&loop,&QEventLoop::quit);
        if (reply->bytesAvailable()>0) read();
        if (!reply->isFinished() && !stopped) loop.exec();
        stopped = stopped || !reply->isFinished();
        if (stopped) reply->abort();
        if (reply->isReadable()) read();
        resolved = reply->url();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto code = reply->error();
        const auto reason = reply->errorString();
        const auto after = reply->rawHeader("Retry-After");
        const auto header=reply->rawHeader("Content-Range");
        const auto etag=reply->rawHeader("ETag");
        reply->deleteLater();
        reply=nullptr;
        if (stopped) return {};
        if (oversized) {
            failure = nl ? "Bestand te groot." : "File too large.";
            return {};
        }
        if (code==QNetworkReply::NoError && status<400 && data.isEmpty()) {
            failure = nl ? "De server heeft een leeg bestand gestuurd." : "The server returned an empty file.";
            return {};
        }
        if (code==QNetworkReply::NoError && status<400) {
            if (range) {
                const auto size=header.mid(header.lastIndexOf('/')+1).toLongLong();
                const bool suffix=range->offset<0;
                const auto first=suffix ? size-limit : range->offset;
                if (status!=206 || data.size()!=limit || size<limit || size>128*1024*1024 ||
                    first<0 || first>size-limit || etag.isEmpty() || etag.startsWith("W/") ||
                    (!suffix && (size!=range->object.size || etag!=range->object.etag)) ||
                    header!="bytes "+QByteArray::number(first)+"-"+QByteArray::number(first+limit-1)+
                            "/"+QByteArray::number(size)) {
                    failure=nl ? "Onjuist of gewijzigd deelbestand." : "Invalid or changed file range.";
                    return {};
                }
                if (suffix) range->object={size,etag};
            }
            display(data.size(),data.size(),step,count,range);
            completed += data.size();
            failure.clear();
            return data;
        }
        failure = (nl ? "Download mislukt. " : "Download failed. ")+reason;
        if (!transient(code,status)) return {};
        // Discard the partial response. Retrying a mutable URL with a byte
        // offset could join two different model runs into one GRIB.
        data.clear();
        int delay = attempts==0 ? 2 : 5;
        if (!after.isEmpty()) {
            bool ok;
            const int requested = after.toInt(&ok);
            if (!ok || requested>120) return {};
            delay = qMax(delay,requested);
        }
        if (attempts==2) {
            if (!after.isEmpty() || !waitForRetry(0)) return {};
            attempts = 0;
        } else {
            if (!waitForRetry(delay)) return {};
            ++attempts;
        }
    }
    return {};
}
}
