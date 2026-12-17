#pragma once

#include <QDialog>
#include <QElapsedTimer>
#include <QUrl>

class QNetworkAccessManager;
class QProgressBar;
class QLabel;
class QPushButton;

namespace OpenMeteo { struct Range; }
namespace Downloads {
// One dialog per forecast. Each fetch is one independently retryable file.
class DownloadTransfer : public QDialog {
public:
    DownloadTransfer(QWidget *parent, QNetworkAccessManager *manager, const QString &title, bool dutch);
    QByteArray fetch(const QUrl &url, int limit, const QString &label, int step=0, int count=0,
                     OpenMeteo::Range *range=nullptr);
    bool cancelled() const { return stopped; }
    QString error() const { return failure; }
    QUrl finalUrl() const { return resolved; }
private:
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
    QElapsedTimer clock;
    qint64 completed = 0;
};
}
