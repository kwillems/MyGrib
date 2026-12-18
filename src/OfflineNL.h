// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "MarineMap.h"

namespace OfflineNL {
MarineMap::Paint prepare(Projection *, qreal, QColor, QColor);
bool checkTransitions();
int benchmark(bool world=false);
} // namespace OfflineNL
