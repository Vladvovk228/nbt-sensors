// Состояние поездки: всё, что нужно экрану. Питается строками "имя json", тик раз в секунду.
#ifndef NBTS_APP_HPP
#define NBTS_APP_HPP

#include "telemetry.hpp"
#include "trip.hpp"
#include "tyres.hpp"

namespace nbts {

struct App {
    Telemetry t;
    Tyres tyres;
    Warmup warm;
    Peak oil, coolant, atf;
    Sprint s100, s200;
    enum { kHist = 121, kHistStep = 5000 };   // 10 минут
    double ho[kHist], hc[kHist];
    int nh;
    long long lastH;
    App() : s100(0, 100), s200(100, 200), nh(0), lastH(-kHistStep) {}

    void gearbox(bool ok, double c) { t.setAtf(ok, c); }
    bool feed(const char* name, const char* json, long long ms) {
        if (!t.alive(ms)) tyres.clear();
        t.sourceAlive(ms);
        if (!strcmp(name, "nbts.tyres")) { tyres.onJson(json); return true; }
        const bool known = t.onCds(name, json);
        if (!strcmp(name, "driving.speedActual")) {
            const Value v = t.get(kSpeed, ms);
            if (v.ok) { s100.onSpeed(v.v, ms); s200.onSpeed(v.v, ms); }
            else { s100.sourceLost(); s200.sourceLost(); }
        }
        return known;
    }
    void second(long long ms) {
        t.tick(ms);
        const Value o = t.get(kOil, ms), c = t.get(kCoolant, ms);
        warm.update(o, ms);
        oil.update(o, ms); coolant.update(c, ms); atf.update(t.get(kAtf, ms), ms);
        if (o.ok && c.ok && ms - lastH >= kHistStep) {
            if (nh == kHist) {
                memmove(ho, ho + 1, sizeof(ho[0]) * (kHist - 1));
                memmove(hc, hc + 1, sizeof(hc[0]) * (kHist - 1));
                --nh;
            }
            ho[nh] = o.v; hc[nh++] = c.v; lastH = ms;
        }
    }
};

}   // namespace nbts
#endif
