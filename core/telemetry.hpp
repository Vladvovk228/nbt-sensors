// Ядро nbt-sensors: разбор данных машины и расчёт показателей.
// Без зависимостей от QNX и BMW, C++98: один и тот же код идёт в тесты на ПК и в машину (QNX 6.5, gcc 4.4).
#ifndef NBTS_TELEMETRY_HPP
#define NBTS_TELEMETRY_HPP

#include <stdio.h>
#include <string.h>

namespace nbts {

enum Id {
    kSpeed, kGear, kCoolant, kOil, kAtf, kOutside, kInside, kRange, kFuel, kBattery,
    kRpm,
    kAccelLong,     // продольное ускорение, g, расчёт по скорости
    kIdCount
};

inline const char* idName(int i) {
    static const char* const n[] = {"speed", "gear", "coolant", "oil", "atf", "outside", "inside", "range", "fuel", "battery", "rpm", "g_long"};
    typedef char EveryIdHasAName[sizeof n / sizeof *n == kIdCount ? 1 : -1];
    (void)sizeof(EveryIdHasAName);
    return i >= 0 && i < kIdCount ? n[i] : "?";
}

// Значение и есть ли оно. Экран обязан рисовать "--", когда ok == false: выдуманный ноль хуже пустого места.
struct Value {
    double v;
    bool ok;
    Value() : v(0), ok(false) {}
    void set(double x) { v = x; ok = true; }
    void clear() { v = 0; ok = false; }
};

// Число в начале строки, десятичный знак всегда точка (strtod зависит от языка, выбранного в системе).
// *end == s: числа нет.
inline double parseNumber(const char* s, const char** end) {
    const char* p = s;
    const bool minus = *p == '-';
    if (minus) ++p;
    double v = 0, unit = 1;
    int digits = 0;
    for (; *p >= '0' && *p <= '9'; ++p, ++digits) v = v * 10 + (*p - '0');
    if (*p == '.') for (++p; *p >= '0' && *p <= '9'; ++p, ++digits) { v = v * 10 + (*p - '0'); unit *= 10; }
    if (!digits) { *end = s; return 0; }
    v /= unit;
    if (*p == 'e' || *p == 'E') {
        const char* q = p + 1;
        const bool down = *q == '-';
        if (*q == '-' || *q == '+') ++q;
        if (*q >= '0' && *q <= '9') {
            int e = 0;
            for (; *q >= '0' && *q <= '9'; ++q) if (e < 400) e = e * 10 + (*q - '0');
            for (; e > 0; --e) v = down ? v / 10 : v * 10;
            p = q;
        }
    }
    *end = p;
    return minus ? -v : v;
}

// Число после "key": в значении CDS вида {"temperature":{"engine":80,"oil":73}}
inline bool number(const char* json, const char* key, double* out) {
    char k[40];
    const int n = snprintf(k, sizeof(k), "\"%s\":", key);
    if (n < 0 || n >= (int)sizeof(k)) return false;
    const char* p = strstr(json, k);
    if (!p) return false;
    p += n;
    while (*p == ' ') ++p;
    const char* e;
    const double v = parseNumber(p, &e);
    if (e == p) return false;   // null, строка, вложенный объект
    *out = v;
    return true;
}

class Telemetry {
public:
    enum { kSourceLostMs = 5000 };

    Telemetry() { reset(); }

    void reset() {
        for (int i = 0; i < kIdCount; ++i) val_[i].clear();
        aliveMs_ = -1;
        n_ = 0;
    }

    // CDS шлёт значение только при изменении, поэтому старое значение само по себе НЕ устаревшее (масло может
    // стоять на 100 градусах полчаса). Живость источника отмечается отдельно, этим вызовом.
    void sourceAlive(long long ms) {
        if (aliveMs_ >= 0 && ms - aliveMs_ > kSourceLostMs) reset();
        aliveMs_ = ms;
    }

    bool alive(long long nowMs) const { return aliveMs_ >= 0 && nowMs - aliveMs_ <= kSourceLostMs; }
    Value get(int id, long long nowMs) const {
        if (id < 0 || id >= kIdCount || !alive(nowMs)) return Value();
        return val_[id];
    }

    // Одно свойство. false: ядру оно не нужно.
    bool onCds(const char* name, const char* json) {
        if (!strcmp(name, "driving.speedActual")) { put(kSpeed, json, "speedActual", 0, 400); return true; }
        if (!strcmp(name, "engine.RPMSpeed")) { put(kRpm, json, "RPMSpeed", 0, 9000); return true; }   // 65535: нет данных
        if (!strcmp(name, "driving.gear")) { put(kGear, json, "gear", 0, 14); return true; }   // 15: нет данных
        if (!strcmp(name, "engine.temperature")) {
            put(kCoolant, json, "engine", -50, 160);
            put(kOil, json, "oil", -50, 200);
            return true;
        }
        if (!strcmp(name, "sensors.temperatureExterior")) { put(kOutside, json, "temperatureExterior", -50, 70); return true; }
        if (!strcmp(name, "sensors.temperatureInterior")) { put(kInside, json, "temperatureInterior", -39.5, 80); return true; }   // края шкалы: нет данных
        if (!strcmp(name, "sensors.fuel")) {
            put(kRange, json, "range", 0, 3000);
            put(kFuel, json, "tanklevel", 0, 150);
            return true;
        }
        if (!strcmp(name, "sensors.battery")) { put(kBattery, json, "battery", 0, 100); return true; }   // 255: нет данных
        if (!strcmp(name, "nbts.atf")) { put(kAtf, json, "atf", -50, 200); return true; }   // наше имя: в CDS этого нет
        return false;
    }

    // Раз в секунду: продольное ускорение за последние две секунды.
    void tick(long long ms) {
        if (n_ && ms <= when_[n_ - 1]) return;
        if (!val_[kSpeed].ok || (n_ && ms - when_[n_ - 1] > 3000)) { n_ = 0; val_[kAccelLong].clear(); }
        if (!val_[kSpeed].ok) return;
        if (n_ == 3) {
            for (int i = 1; i < 3; ++i) { when_[i - 1] = when_[i]; spd_[i - 1] = spd_[i]; }
            --n_;
        }
        when_[n_] = ms; spd_[n_] = val_[kSpeed].v;
        if (++n_ == 3) val_[kAccelLong].set((spd_[2] - spd_[0]) / 3.6 / ((when_[2] - when_[0]) / 1000.0) / 9.80665);
    }

    // Не из CDS, поэтому жизнь остальным числам не продлевает
    void setAtf(bool ok, double c) { if (ok) val_[kAtf].set(c); else val_[kAtf].clear(); }

private:
    void put(int id, const char* json, const char* key, double lo, double hi) {
        double x;
        if (number(json, key, &x) && x >= lo && x <= hi) val_[id].set(x);
        else val_[id].clear();
    }

    Value val_[kIdCount];
    long long aliveMs_, when_[3];
    double spd_[3];
    int n_;
};

// Передача по driving.gear: 1 N, 2 R, 3 P, 5 и выше: D (номер ступени из числа не выводим, пока не проверен).
inline char gearLetter(const Value& g) {
    if (!g.ok) return '-';
    const int x = (int)g.v;
    return x == 1 ? 'N' : x == 2 ? 'R' : x == 3 ? 'P' : x >= 5 ? 'D' : '-';
}

}   // namespace nbts
#endif
