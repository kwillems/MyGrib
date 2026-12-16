// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>

class Projection;
class GriddedRecord;
class ColorScale;

QImage windMetalImage(const GriddedRecord &u, const GriddedRecord &v, const Projection &proj,
                      const ColorScale &palette, bool interpolate, bool dark);
bool verifyMetalWind();
int benchmarkMetalWind();

// Layout shared with the Metal kernel. Coordinates are split to avoid
// losing fractional grid positions on large grids.
struct WindAxis { int lo, hi, exact; float weight; };
struct WindBand { float low, high; quint32 a, b; };
struct WindParams { quint32 width, height, nx, bands, dark; };
static_assert(sizeof(WindAxis)==16 && sizeof(WindBand)==16 && sizeof(WindParams)==20);
QImage dispatchWind(const WindParams &, const WindAxis *, const WindAxis *,
                    const float *, const float *, qsizetype, const WindBand *);
