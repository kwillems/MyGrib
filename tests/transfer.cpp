#include "DownloadTransfer.h"
#include "OpenMeteo.h"
#include <QApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <cstring>

#define CHECK(condition) do { if (!(condition)) { qCritical() << __LINE__ << #condition; return 1; } } while (false)

// No external network or system proxy required. Failed responses include
// partial bytes to catch accidental concatenation when a file is retried.
class Reply : public QNetworkReply {
    QByteArray payload;
public:
    Reply(QObject *parent,const QNetworkRequest &request,int status) : QNetworkReply(parent)
    {
        setRequest(request);
        setUrl(request.url());
        open(ReadOnly);
        if (!status) return; // stalled request
        QTimer::singleShot(0,this,[this,status] {
            setAttribute(QNetworkRequest::HttpStatusCodeAttribute,status);
            payload = status==200 ? "complete" : "partial";
            if (status==206) {
                setRawHeader("Content-Range",this->request().rawHeader("Range")=="bytes=-7" ?
                    "bytes 13-19/20" : "bytes 1-7/20");
                setRawHeader("ETag","\"v1\"");
            }
            emit readyRead();
            if (isFinished()) return;
            emit downloadProgress(8,8);
            if (status==1) setError(RemoteHostClosedError,"Connection lost");
            else if (status!=200 && status!=206) setError(status==404 ? ContentNotFoundError : ServiceUnavailableError,"Unavailable");
            setFinished(true);
            emit finished();
        });
    }
    void abort() override {
        if (isFinished()) return;
        setError(OperationCanceledError,"Stopped");
        setFinished(true);
        emit finished();
    }
    qint64 readData(char *data,qint64 max) override {
        if (payload.isEmpty()) return -1;
        const auto n = qMin<qint64>(max,payload.size());
        std::memcpy(data,payload.constData(),n);
        payload.remove(0,n);
        return n;
    }
};

class Network : public QNetworkAccessManager {
public:
    QList<int> responses;
    QList<QUrl> requests;
    int active=0, peak=0;
    QNetworkReply *createRequest(Operation,const QNetworkRequest &r,QIODevice *) override {
        requests << r.url();
        auto *reply=new Reply(this,r,responses.isEmpty() ? 404 : responses.takeFirst());
        peak=qMax(peak,++active);
        connect(reply,&QNetworkReply::finished,this,[this]{ --active; });
        return reply;
    }
};

int main(int argc,char **argv)
{
    QApplication app(argc,argv);
    app.setQuitOnLastWindowClosed(false);
    Network net;
    const QUrl a("https://example.invalid/a"),b("https://example.invalid/b");
    Downloads::DownloadTransfer transfer(nullptr,&net,"ICON-D2",true);
    auto *bar = transfer.findChild<QProgressBar *>();
    CHECK(bar);
    net.responses = {200,1,503,503,200};
    CHECK(transfer.fetch(a,100,"1/2",1,2)=="complete");
    CHECK(bar->value()*2==bar->maximum());
    auto *retry = transfer.findChild<QPushButton *>("retryDownload");
    CHECK(retry);
    bool prompted = false;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,[&] {
        if (retry->isVisible()) {
            prompted = true;
            retry->click();
        }
    });
    poll.start(50);
    CHECK(transfer.fetch(b,100,"2/2",2,2)=="complete");
    poll.stop();
    CHECK(prompted && transfer.error().isEmpty() && !transfer.cancelled());
    CHECK(bar->value()==bar->maximum());
    CHECK(net.requests==QList<QUrl>({a,b,b,b,b}));
    CHECK(transfer.receivedBytes()==2*8+3*7);
    CHECK(transfer.summary().contains("MB ontvangen"));
    OpenMeteo::Object object;
    OpenMeteo::Range range{object,-1,7};
    net.responses={206,206,206,206,200};
    CHECK(transfer.fetch(a,100,"suffix",1,2,&range)=="partial");
    CHECK(object.size==20 && object.etag=="\"v1\"");
    range.offset=1;
    CHECK(transfer.fetch(a,100,"data",2,2,&range)=="partial");
    OpenMeteo::Ranges parts(4,range);
    net.responses={206,503,206,206,206};
    const auto before=transfer.receivedBytes();
    CHECK(transfer.fetchRanges(a,2,2,parts)==QByteArrayList({"partial","partial","partial","partial"}));
    CHECK(net.peak==4 && !net.active && net.responses.isEmpty());
    CHECK(transfer.receivedBytes()==before+5*7);
    net.responses={404,0,0,0};
    CHECK(transfer.fetchRanges(a,2,2,parts).isEmpty() && !net.active);
    net.responses={206,206,200};
    range.offset=2;
    CHECK(transfer.fetch(a,100,"offset",2,2,&range).isEmpty());
    range.offset=1;
    object.etag="\"v2\"";
    CHECK(transfer.fetch(a,100,"version",2,2,&range).isEmpty());
    range.length=8;
    CHECK(transfer.fetch(a,100,"ignored range",2,2,&range).isEmpty());
    net.responses = {404,200,503,200};
    CHECK(transfer.fetch(a,100,"404").isEmpty() && net.responses.size()==3);
    CHECK(transfer.fetch(a,3,"oversized").isEmpty() && net.responses.size()==2);
    QTimer::singleShot(100,&transfer,&QDialog::reject);
    CHECK(transfer.fetch(a,100,"retry").isEmpty() && transfer.cancelled());
    CHECK(net.responses.size()==1);
    Downloads::DownloadTransfer pending(nullptr,&net,"HARMONIE",false);
    net.responses = {0,200};
    QTimer::singleShot(100,&pending,&QDialog::reject);
    CHECK(pending.fetch(a,100,"cancel").isEmpty() && pending.cancelled());
    CHECK(net.responses.size()==1);
    Downloads::DownloadTransfer batch(nullptr,&net,"ICON-D2",false);
    net.responses={0,0,0,0};
    QTimer::singleShot(50,&batch,&QDialog::reject);
    CHECK(batch.fetchRanges(a,2,2,parts).isEmpty() && batch.cancelled() && !net.active);
    CHECK(batch.summary().contains("MB received"));
    return 0;
}
