// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QElapsedTimer>

// Scoped to a synchronous draw on the GUI thread. No timers in normal use.
struct MapTiming {
    inline static thread_local MapTiming *active = nullptr;
    QElapsedTimer clock;
    qint64 background = 0, weather = 0;
    bool metalWind = false, metalShadow = false;
};
