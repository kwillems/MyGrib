#pragma once

#include <QDialog>
#include "OpenMeteo.h"
#include "DownloadStats.h"
#include <QUrl>

class QNetworkAccessManager;
class QProgressBar;
class QLabel;
class QPushButton;

class QNetworkReply;
namespace Downloads {
// One dialog per forecast. Each fetch is one independently retryable file.
class DownloadTransfer : public QDialog {
public:
    DownloadTransfer(QWidget *parent, QNetworkAccessManager *manager, const QString &title, bool dutch);
    QByteArray fetch(const QUrl &url, int limit, const QString &label, int step=0, int count=0,
                     OpenMeteo::Range *range=nullptr);
    QByteArrayList fetchRanges(const QUrl &, int step, int count, OpenMeteo::Ranges &);
    qint64 receivedBytes() const { return stats.received; }
    QString summary() const { return stats.summary(windowTitle(),nl); }
    bool cancelled() const { return stopped; }
    QString error() const { return failure; }
    QUrl finalUrl() const { return resolved; }
private:
    QNetworkReply *start(const QUrl &, const OpenMeteo::Range *);
    QByteArray receive(const QUrl &, int limit, int step, int count, OpenMeteo::Range *, QNetworkReply *);
    bool waitForRetry(int seconds);
    void display(qint64 bytes, qint64 size, int step, int count, const OpenMeteo::Range *range);
    QNetworkAccessManager *network;
    const bool nl;
    bool stopped = false;
    QString failure;
    QUrl resolved;
    QLabel *task, *details;
    QProgressBar *bar;
    QPushButton *retry;
    DownloadStats stats;
    qint64 completed = 0;
};
}
