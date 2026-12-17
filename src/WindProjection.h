// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Projection.h"
#include <QPointF>
#include <QtMath>
#include <cmath>

// Convert east/north wind to map axes (still north-positive). Only the
// direction changes: barb counts and animation speed depend on the norm.
class WindProjection {
public:
    explicit WindProjection(const Projection &projection) {
        if (auto *p = dynamic_cast<const Projection_libproj *>(&projection))
            type = p->getProjection();
    }

    QPointF vector(double east, double north, double latitude) const {
        if (type == Projection::PROJ_MERCATOR || east == 0 || north == 0)
            return {east, north};

        // Cylindrical maps have constant longitude scale. Multiply dy/dphi
        // by the WGS84 ratio of metres per degree longitude to latitude.
        const double phi = qDegreesToRadians(qBound(-89.99999, latitude, 89.99999));
        const double c = std::cos(phi);
        constexpr double e2 = 0.0066943799901413165;
        double ratio = c * (1 + e2 * c * c / (1 - e2));
        switch (type) {
        case Projection::PROJ_ZYGRIB: ratio *= 1.2; break;
        case Projection::PROJ_EQU_CYL: break;
        case Projection::PROJ_CENTRAL_CYL: ratio /= c * c; break;
        case Projection::PROJ_MILLER: ratio /= std::cos(0.8 * phi); break;
        default: return {east, north};
        }
        const double vertical = north * ratio;
        const double scale = std::hypot(east, north) / std::hypot(east, vertical);
        return {east * scale, vertical * scale};
    }

private:
    int type = Projection::PROJ_ZYGRIB;
};
