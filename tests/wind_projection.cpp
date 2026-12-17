// SPDX-License-Identifier: GPL-3.0-or-later
#include "MapVectorProjection.h"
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
    // Signed offsets on both sides of the centre must round back to the same pixel.
    for (int x : {500, 599, 600, 601, 700}) {
        for (int y : {300, 399, 400, 401, 500}) {
            double lon, lat;
            int i, j;
            map.screen2map(x, y, &lon, &lat);
            map.map2screen(lon, lat, &i, &j);
            if (i != x || j != y) {
                qCritical() << "Pixel round-trip mismatch" << latitude << x << y << "->" << i << j;
                return false;
            }
        }
    }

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
    MapVectorProjection projection(map);
    // A wave from the SW and a current towards the NE must have
    // the same tip direction. Check both axes and all four quadrants.
    for (double from = 0; from < 360; from += 45) {
        const double to = qDegreesToRadians(from + 180);
        const QPointF current = projection.vector(std::sin(to), std::cos(to), lat);
        const QPointF polar = projection.fromBearing(1., from, lat);
        const double shaft = qDegreesToRadians(projection.waveBearing(from, lat) - 90);
        const QPointF waveTip(-std::cos(shaft), std::sin(shaft));
        for (const QPointF &tip : {current, polar, waveTip}) {
            const double x = tip.x()*dx, y = tip.y()*dy;
            const double error = std::atan2(x*std::cos(to)-y*std::sin(to),
                                            x*std::sin(to)+y*std::cos(to));
            if (!(std::abs(error) < 1e-6 && std::abs(std::hypot(tip.x(), tip.y())-1.) < 1e-10)) {
                qCritical() << "Arrow mismatch" << latitude << from << tip;
                return false;
            }
        }
    }
    for (double u : {-3.,0.,3.}) {
        for (double v : {-4.,0.,4.}) {
            const QPointF w = projection.vector(u,v,lat);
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
