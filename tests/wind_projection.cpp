// SPDX-License-Identifier: GPL-3.0-or-later
#include "WindProjection.h"
#include <QDebug>

// ECEF coordinates on the WGS84 meridian, in metres.
static QPointF meridian(double latitude)
{
    const double phi = qDegreesToRadians(latitude);
    constexpr double a = 6378137., b = 6356752.314245;
    const double r = std::hypot(a * std::cos(phi), b * std::sin(phi));
    return {a*a * std::cos(phi)/r, b*b * std::sin(phi)/r};
}

static bool check(Projection &map, double latitude)
{
    map.setMapPointInScreen(5.44, latitude, 600, 400);
    // Measure the ground distance of two perpendicular 2-pixel spans
    // using the map's inverse transform, independently of the wind code.
    double west, east, north, south, lon, lat;
    map.screen2map(599,400,&west,&lat);
    map.screen2map(601,400,&east,&lat);
    map.screen2map(600,399,&lon,&north);
    map.screen2map(600,401,&lon,&south);
    const double dx = meridian(lat).x() * qDegreesToRadians(east-west);
    const QPointF delta = meridian(north) - meridian(south);
    const double dy = std::hypot(delta.x(),delta.y());
    WindProjection wind(map);
    for (double u : {-3.,0.,3.}) {
        for (double v : {-4.,0.,4.}) {
            const QPointF w = wind.vector(u,v,lat);
            const double x = w.x()*dx, y = w.y()*dy;
            if (!(std::abs(std::hypot(w.x(),w.y()) - std::hypot(u,v)) < 1e-10
                  && std::abs(std::atan2(x*v-y*u,x*u+y*v)) < 1e-6)) {
                qCritical() << latitude << u << v << w << dx << dy;
                return false;
            }
        }
    }
    return true;
}

int main()
{
    Projection_ZYGRIB classic(1200,800,0,0,1000);
    for (double lat : {-84.,-52.54,0.,52.54,84.}) {
        if (!check(classic,lat)) return 1;
        for (int type : {Projection::PROJ_MERCATOR, Projection::PROJ_MILLER,
                         Projection::PROJ_CENTRAL_CYL, Projection::PROJ_EQU_CYL}) {
            Projection_libproj map(type,1200,800,0,0,1000);
            if (!check(map,lat)) {
                qCritical() << "Projection" << type;
                return 1;
            }
        }
    }
}
