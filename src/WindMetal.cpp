// SPDX-License-Identifier: GPL-3.0-or-later
#include "WindMetal.h"
#include "GribRecord.h"
#include "Projection.h"
#include "ColorScale.h"
#include "MapTheme.h"
#include "WindPalette.h"
#include <QDebug>
#include <cmath>

namespace {
WindAxis axis(double pos, int count, bool interpolate)
{
    if (!std::isfinite(pos) || pos < -1 || pos >= count) return {-1,-1,-1,0};
    const int i = int(std::floor(pos));
    const double d = pos - i;
    const int exact = d < 1e-4 ? i : 1-d < 1e-4 ? i+1 : -1;
    const float weight = interpolate ? float((3 - 2*d)*d*d) : float(d >= .5);
    return {i, i+1 < count ? i+1 : -1, exact < count ? exact : -1, weight};
}

// Deterministic regional GRIB grid exercised through the production reader math.
class Sample : public GribRecord {
public:
    explicit Sample(bool east) {
        Ni = 481; Nj = 321; Di = .025; Dj = .025;
        xmin = -1; xmax = 11; ymin = 48; ymax = 56;
        entireWorldInLongitude = false;
        grid = std::make_shared<PlateCarree>(Ni,Nj,xmin,ymin,Di,Dj);
        data.reset(new data_t[Ni*Nj], std::default_delete<data_t[]>());
        for (int j=0; j<Nj; ++j)
            for (int i=0; i<Ni; ++i)
                data.get()[j*Ni+i] = east ? 21*std::sin(.042*i+.017*j) : 14*std::cos(.025*j-.012*i);
        ok = true;
    }
};

QImage reference(const Sample &u, const Sample &v, const Projection &proj,
                 const ColorScale &palette, bool interpolate, bool dark)
{
    QImage out(proj.getW(), proj.getH(), QImage::Format_ARGB32);
    out.fill(0);
    for (int j=0; j+1<out.height(); j+=2) {
        auto *top = reinterpret_cast<QRgb *>(out.scanLine(j));
        auto *bottom = reinterpret_cast<QRgb *>(out.scanLine(j+1));
        for (int i=0; i+1<out.width(); i+=2) {
            double lon, lat;
            proj.screen2map(i,j,&lon,&lat);
            if (!u.isXInMap(lon)) lon += 360;
            if (!u.isPointInMap(lon,lat)) continue;
            const double x = u.getInterpolatedValue(lon,lat,interpolate);
            const double y = v.getInterpolatedValue(lon,lat,interpolate);
            if (GribDataIsDef(x) && GribDataIsDef(y))
                top[i] = top[i+1] = bottom[i] = bottom[i+1] =
                    MapTheme::weather(palette.getColor(std::sqrt(x*x+y*y),true),dark);
        }
    }
    return out;
}

bool compare(const QImage &a, const QImage &b, int &changed, int &maxError)
{
    if (b.isNull() || a.size()!=b.size()) {
        qWarning() << "Expected wind image" << a.size() << "but got" << b.size();
        return false;
    }
    changed = maxError = 0;
    int covered = 0;
    for (int j=0; j<a.height(); ++j) {
        auto *x = reinterpret_cast<const QRgb *>(a.constScanLine(j));
        auto *y = reinterpret_cast<const QRgb *>(b.constScanLine(j));
        for (int i=0; i<a.width(); ++i) {
            if (qAlpha(x[i]) != qAlpha(y[i])) {
                qWarning() << "Wind opacity mismatch at pixel" << i << j;
                return false;
            }
            covered += qAlpha(x[i]) != 0;
            if (x[i] == y[i]) continue;
            ++changed;
            for (int shift : {0,8,16})
                maxError = qMax(maxError, qAbs(int((x[i]>>shift)&255)-int((y[i]>>shift)&255)));
        }
    }
    if (!covered) qWarning() << "Empty wind coverage";
    return covered > 0 && maxError <= 2 && changed * 100LL <= covered;
}

bool checkWindModes(const Sample &u, const Sample &v, const Projection &proj,
                    const ColorScale &colors, const char *name)
{
    for (bool dark : {false,true}) for (bool interp : {false,true}) {
        int changed = 0, error = 0;
        if (!compare(reference(u,v,proj,colors,interp,dark),
                     windMetalImage(u,v,proj,colors,interp,dark),changed,error)) {
            qWarning() << "Metal wind" << name << "failed" << proj.getW() << "x" << proj.getH()
                       << "dark" << dark << "interpolation" << interp
                       << "changed pixels" << changed << "max RGB error" << error;
            return false;
        }
    }
    return true;
}
}

QImage windMetalImage(const GriddedRecord &u, const GriddedRecord &v, const Projection &proj,
                      const ColorScale &palette, bool interpolate, bool dark)
{
    const auto *a = dynamic_cast<const GribRecord *>(&u);
    const auto *b = dynamic_cast<const GribRecord *>(&v);
    const int w=proj.getW(), h=proj.getH(), nx=u.getNi(), ny=u.getNj();
    if (!a || !b || !a->hasPlateCarreeGrid() || !b->hasPlateCarreeGrid() ||
        !proj.isCylindrical() || w<2 || h<2 || nx<2 || ny<2 || u.entireWorldInLongitude ||
        v.entireWorldInLongitude || nx!=v.getNi() || ny!=v.getNj() ||
        !u.getDeltaX() || !u.getDeltaY() || u.getDeltaX()!=v.getDeltaX() ||
        u.getDeltaY()!=v.getDeltaY() || u.getXmin()!=v.getXmin() || u.getXmax()!=v.getXmax() ||
        u.getYmin()!=v.getYmin() || u.getYmax()!=v.getYmax() || palette.colors.empty() ||
        palette.colors.size()>256 || qint64(nx)*ny>8000000 || qint64(w)*h>32000000) return {};
    double x,y,x2,y2;
    u.getXY(0,0,&x,&y); v.getXY(0,0,&x2,&y2);
    if (x!=x2 || y!=y2) return {};
    QVector<WindBand> bands;
    for (auto *c : palette.colors) {
        if (c->alpha!=255 || !(float(c->vmax)>float(c->vmin))) return {};
        bands.append({float(c->vmin),float(c->vmax),qRgb(c->ra,c->ga,c->ba),qRgb(c->rb,c->gb,c->bb)});
    }
    QVector<WindAxis> xs(w/2), ys(h/2);
    for (int i=0; i<w/2; ++i) {
        double lon,lat,pi,pj;
        proj.screen2map(2*i,h/2,&lon,&lat);
        if (!u.isXInMap(lon)) lon += 360;
        u.lonLat2XY(lon,y,&pi,&pj);
        xs[i] = u.isXInMap(lon) ? axis(pi,nx,interpolate) : WindAxis{-1,-1,-1,0};
    }
    for (int j=0; j<h/2; ++j) {
        double lon,lat,pi,pj;
        proj.screen2map(w/2,2*j,&lon,&lat);
        u.lonLat2XY(x,lat,&pi,&pj);
        ys[j] = u.isYInMap(lat) ? axis(pj,ny,interpolate) : WindAxis{-1,-1,-1,0};
    }
    const auto count = qsizetype(nx)*ny;
    const float *east=a->windSamples(), *north=b->windSamples();
    for (qsizetype i=0; i<count; ++i)
        if (!GribDataIsDef(east[i]) || !GribDataIsDef(north[i]) ||
            !std::isfinite(east[i]) || !std::isfinite(north[i])) return {};
    return dispatchWind({uint(w),uint(h),uint(nx),uint(bands.size()),uint(dark)},
                        xs.constData(),ys.constData(),east,north,count,bands.constData());
}

bool verifyMetalWind()
{
    static const bool verified = [] {
        Sample u(true), v(false);
        ColorScale colors;
        if (!colors.readFile(windPalettePath(),1.852/3.6,0)) return false;
        Projection_ZYGRIB proj(357,255,5,52,25);
        return checkWindModes(u,v,proj,colors,"ZyGrib");
    }();
    return verified;
}

int checkMetalWind()
{
    Sample u(true), v(false);
    ColorScale colors;
    if (!colors.readFile(windPalettePath(),1.852/3.6,0)) {
        qCritical() << "Cannot load wind palette" << windPalettePath();
        return 1;
    }

    // Keep the full projection matrix out of the application's cached self-test.
    bool passed = true;
    qInfo() << "Metal wind vs CPU: 357x255 light/dark with and without interpolation,"
               " 3600x1900 light with interpolation";
    auto checkProjection = [&](Projection &proj, const char *name) {
        proj.setMapPointInScreen(5,52,proj.getW()/2,proj.getH()/2);
        const bool modes = checkWindModes(u,v,proj,colors,name);

        proj.setScreenSize(3600,1900);
        proj.setScale(300);
        proj.setMapPointInScreen(5,52,proj.getW()/2,proj.getH()/2);
        const auto ref = reference(u,v,proj,colors,true,false);
        const auto result = windMetalImage(u,v,proj,colors,true,false);
        int changed = 0, error = 0;
        const bool large = compare(ref,result,changed,error);
        if (!large) qCritical() << "Metal wind" << name << "failed at 3600x1900";
        qInfo() << "Metal wind" << name << (modes && large ? "PASS" : "FAIL")
                << "3600x1900 changed pixels" << changed << "max RGB error" << error;
        if (!modes || !large) passed = false;
    };

    Projection_ZYGRIB classic(357,255,5,52,25);
    checkProjection(classic,"ZyGrib");
    const struct { Projection::ProjectionType type; const char *name; } projections[] = {
        {Projection::PROJ_MERCATOR, "Mercator"},
        {Projection::PROJ_MILLER, "Miller"},
        {Projection::PROJ_CENTRAL_CYL, "Central cylindrical"},
        {Projection::PROJ_EQU_CYL, "Plate Carree"}
    };
    for (const auto &entry : projections) {
        Projection_libproj proj(entry.type,357,255,0,0,25);
        checkProjection(proj,entry.name);
    }
    return passed ? 0 : 1;
}
