// Шины: давление и температура каждого колеса.
#ifndef NBTS_TYRES_HPP
#define NBTS_TYRES_HPP

#include "telemetry.hpp"

namespace nbts {

enum Wheel { kFL, kFR, kRL, kRR, kWheels };

struct Tyre {
    Value bar, temp;
    // Давление, приведённое к 20 градусам. Горячая шина показывает больше, и это скрывает утечку:
    // 2.5 бар при 45 градусах это всего 2.2 бар на холодную.
    Value cold() const {
        Value r;
        if (bar.ok && temp.ok) r.set((bar.v + 1.013) * 293.15 / (temp.v + 273.15) - 1.013);
        return r;
    }
};

struct Tyres {
    enum State { kNoData, kOk, kUneven, kLow };
    Tyre w[kWheels];
    double target[2];   // норма на холодную, перед и зад, с таблички в проёме двери; 0: не задана

    Tyres() { target[0] = target[1] = 0; }

    State state(int i) const {
        const Tyre& me = w[i];
        const Tyre& other = w[i ^ 1];   // второе колесо той же оси
        if (!me.bar.ok) return kNoData;
        const Value c = me.cold(), oc = other.cold();
        if (target[i / 2] > 0 && c.ok && c.v < target[i / 2] - 0.3) return kLow;
        if (other.bar.ok) {
            const bool both = c.ok && oc.ok;
            if ((both ? oc.v - c.v : other.bar.v - me.bar.v) > 0.2) return kUneven;
        }
        return kOk;
    }
    // Наш формат, пока источник в машине не найден: {"fl":2.4,"flt":21,"fr":...}
    void onJson(const char* json) {
        static const char* const k[kWheels][2] = {{"fl", "flt"}, {"fr", "frt"}, {"rl", "rlt"}, {"rr", "rrt"}};
        for (int i = 0; i < kWheels; ++i) {
            double x;
            if (number(json, k[i][0], &x) && x >= 0 && x <= 6) w[i].bar.set(x); else w[i].bar.clear();
            if (number(json, k[i][1], &x) && x >= -50 && x <= 150) w[i].temp.set(x); else w[i].temp.clear();
        }
    }
    void clear() { for (int i = 0; i < kWheels; ++i) { w[i].bar.clear(); w[i].temp.clear(); } }
};

}   // namespace nbts
#endif
