// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QPainter>
#include <QElapsedTimer>
#include <cmath>

struct WindSymbols {
    enum Style { Classic, Maritime, Dynamic };
    Style style = Classic;
    struct Options {
        int density = 1, length = 1, speed = 1, transparency = 0, fps = 60;
        bool barbs = false;
        int duration() const { return 3600/(speed+1); }
        double spacing() const { return (length+1)*.5; }
        double opacity() const { return 1.-transparency/100.; }
    } options;
    // Two extra upstream samples for long trails. Logical steps run from -2 to 12.
    struct Particle {
        QPointF path[15];
        double phase;
        QPointF position(double step) const {
            step += 2;
            const int i = qBound(0,int(step),13);
            return path[i]+(path[i+1]-path[i])*(step-i);
        }
    };
    QVector<Particle> particles;
    QElapsedTimer clock;
    bool useMetal = false;
    bool usedMetal = false;
    double testPhase = -1;
#ifdef Q_OS_MACOS
    bool drawMetal(QPainter &p, QSize view, double time) const;
#endif

    static QString name(Style s, bool nl) {
        if (s == Dynamic) return nl ? "Dynamisch" : "Dynamic";
        if (s == Maritime) return nl ? "Modern maritiem" : "Modern maritime";
        return nl ? "Verfijnd klassiek" : "Refined classic";
    }

    // Integrate once per forecast/view, never in the animation loop.
    template<class Field>
    void trace(QPointF at, Field velocity) {
        Particle s;
        s.path[10] = at;
        for (int dir : {-1,1}) {
            QPointF point = at;
            bool valid = true;
            for (int i=10+dir; i>=0 && i<=14; i+=dir) {
                if (valid) {
                    const QPointF wind = velocity(point);
                    const double speed = std::hypot(wind.x(),wind.y());
                    valid = std::isfinite(speed) && speed >= 0.1;
                    if (valid) point += wind*(dir*qMin(1.,12.5/speed));
                    else if (i == 9) return;
                }
                s.path[i] = point;
            }
        }
        const quint32 hash = quint32(at.x())*2654435761u + quint32(at.y())*2246822519u;
        s.phase = double(hash ^ (hash >> 16))/4294967296.;
        particles.append(s);
        if (!clock.isValid()) clock.start();
    }

    void animate(QPainter &p, QSize view) {
        usedMetal = false;
        if (particles.isEmpty()) return;
        const double time = testPhase >= 0 ? testPhase : double(clock.elapsed()%options.duration())/options.duration();
#ifdef Q_OS_MACOS
        if (useMetal && drawMetal(p,view,time)) {
            usedMetal = true;
            return;
        }
#else
        Q_UNUSED(view)
#endif
        p.save();
        p.setRenderHint(QPainter::Antialiasing);

        QPen pen(Qt::white,1.6,Qt::SolidLine,Qt::RoundCap);
        for (const auto &s : particles) {
            const double phase = std::fmod(time+s.phase,1.);
            const double fade = qMin(1.,5.*qMin(phase,1.-phase));
            const double step = 4+8*phase;
            for (int k=0;k<4;++k) {
                const auto a = s.position(step-k*options.spacing()), b = s.position(step-(k+1)*options.spacing());
                if (a == b) continue;
                pen.setColor(QColor(255,255,255,int((205-56*k)*fade*options.opacity())));
                p.setPen(pen);
                p.drawLine(a,b);
            }
        }
        p.restore();
    }

    static void maritime(QPainter &p, QPointF at, double u, double v, bool south,
                         QColor ink, bool thin, int size) {
        const double speed = std::hypot(u,v);
        if (!std::isfinite(speed)) return;
        p.save();
        p.setPen(QPen(ink,thin ? 1.35 : 1.7,Qt::SolidLine,Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        if (speed*3.6/1.852 < 1) {
            p.drawEllipse(at,3.,3.);
        } else {
            const QPointF axis(-u/speed,v/speed);
            const QPointF side = QPointF(-axis.y(),axis.x())*(south ? -1 : 1);
            const int units = qMax(1,qRound(speed*3.6/1.852/5));
            const int flags = qMin(5,units/10), bars = (units%10)/2;
            const double half = qMax(size*.42,(flags*7+bars*3.6+9)*.5);
            const QPointF tip = at-axis*half;
            p.drawLine(tip+axis*3,at+axis*half);
            p.setBrush(ink);
            p.setPen(Qt::NoPen);
            p.drawPolygon(QPolygonF{tip-axis*2,tip+axis*5+side*3,tip+axis*4,tip+axis*5-side*3});
            QPointF b = at+axis*half;
            for (int i=0;i<flags;++i,b-=axis*7)
                p.drawPolygon(QPolygonF{b,b+side*9,b-axis*6});
            p.setPen(QPen(ink,thin ? 1.35 : 1.7,Qt::SolidLine,Qt::RoundCap));
            for (int i=0;i<bars;++i,b-=axis*3.6)
                p.drawLine(b,b+axis*1.6+side*8);
            if (units%2) p.drawLine(b,b+axis*.8+side*4);
        }
        p.restore();
    }
};
