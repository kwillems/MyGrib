// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QElapsedTimer>
#include <array>

// Scoped to a synchronous draw on the GUI thread. No timers in normal use.
struct MapTiming {
    inline static thread_local MapTiming *active = nullptr;
    QElapsedTimer clock;
    qint64 background = 0, weather = 0;
    enum Step { WeatherSetup, Colours, MetalBuffers, MetalWait, MetalCopy, WindBlend,
                Isobars, OtherLines, WindArrows, WaterArrows, WeatherLabels, WeatherFinish,
                Shadow, Region, Coast, Borders, Rivers, Marine, Grid, Countries,
                CitySearch, CityLayout, CityPaint, Cartouche, Copy, Finish,
                OverlaySetup, OverlayBlend, Setup, Classic, Coordinates, Tiles, Layers, Paths, Urban, Water, Shore,
                Nautical, Conversion, Relief, Composite, Count };
    using Times = std::array<qint64, Count>;
    Times times{};
    qint64 last = 0;

    // Checkpoints partition the background, weather and foreground passes.
    void mark(Step step) {
        const auto now = clock.nsecsElapsed();
        times[step] += now - last;
        last = now;
    }
    bool reusedOverlay = false;
    bool metalWind = false, metalShadow = false;
};
