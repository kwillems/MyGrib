// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>

bool hasMetalDevice();
QImage metalShadow(const QImage &earth, QRgb land, QRgb sea, int radius);
bool verifyMetalShadow();
int benchmarkMetalShadow();
