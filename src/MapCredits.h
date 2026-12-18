// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QFrame>
#include <QTimer>

class QLabel;
struct MarineMap;

class MapCredits : public QFrame {
public:
    explicit MapCredits(QWidget *parent);
    void sync(const MarineMap &map, bool night, const QRegion &controls);

private:
    void arrange();
    void showSources();
    QLabel *label;
    QTimer intro;
    QString layers;
    QSize viewport;
    QRegion occupied;
    bool dark = false;
};
