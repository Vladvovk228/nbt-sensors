// Ядро nbt-sensors: разбор данных машины и расчёт показателей.
// Без зависимостей от QNX и BMW, C++98: один и тот же код идёт в тесты на ПК и в машину (QNX 6.5, gcc 4.4).
#ifndef NBTS_TELEMETRY_HPP
#define NBTS_TELEMETRY_HPP

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace nbts {

enum Id {
    kSpeed, kGear, kCoolant, kOil, kOutside, kRange, kFuel, kBattery,
    kFuelRate,      // л/ч, расчёт по счётчику
    kFuelPer100,    // л/100 км, только от 5 км/ч
    kAccelLong,     // продольное ускорение, g, расчёт по скорости
    kIdCount
};

inline const char* idName(int i) {
    static const char* const n[kIdCount] = {"speed", "gear", "coolant", "oil", "outside", "range", "fuel", "battery",
                                            "l/h", "l/100", "g_long"};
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

// Число после "key": в значении CDS вида {"temperature":{"engine":80,"oil":73}}
inline bool number(const char* json, const char* key, double* out) {
    char k[40];
    const int n = snprintf(k, sizeof(k), "\"%s\":", key);
    if (n < 0 || n >= (int)sizeof(k)) return false;
    const char* p = strstr(json, k);
    if (!p) return false;
    p += n;
    while (*p == ' ') ++p;
    if (*p != '-' && (*p < '0' || *p > '9')) return false;   // null, строка, вложенный объект
    char* e;
    *out = strtod(p, &e);
    return e != p;
}

class Telemetry {
public:
    enum { kSourceLostMs = 5000, kWindow = 6 };

    Telemetry() : fuelScale(1.0) { reset(); }

    void reset() {
        for (int i = 0; i < kIdCount; ++i) val_[i].clear();
        aliveMs_ = -1;
        clearRates();
    }

    // CDS шлёт значение только при изменении, поэтому старое значение само по себе НЕ устаревшее (масло может
    // стоять на 100 градусах полчаса). Живость источника отмечается отдельно, этим вызовом.
    void sourceAlive(long long ms) {
        if (aliveMs_ >= 0 && ms - aliveMs_ > kSourceLostMs) reset();
        aliveMs_ = ms;
    }

    Value get(int id, long long nowMs) const {
        if (id < 0 || id >= kIdCount || aliveMs_ < 0 || nowMs - aliveMs_ > kSourceLostMs) return Value();
        return val_[id];
    }

    // Одно свойство CDS. false: имя неизвестно.
    bool onCds(const char* name, const char* json) {
        if (!strcmp(name, "driving.speedActual")) { put(kSpeed, json, "speedActual", 0, 400); return true; }
        if (!strcmp(name, "driving.gear")) { put(kGear, json, "gear", 0, 14); return true; }   // 15: нет данных
        if (!strcmp(name, "engine.temperature")) {
            put(kCoolant, json, "engine", -50, 160);
            put(kOil, json, "oil", -50, 200);
            return true;
        }
        if (!strcmp(name, "sensors.temperatureExterior")) { put(kOutside, json, "temperatureExterior", -50, 70); return true; }
        if (!strcmp(name, "sensors.fuel")) {
            put(kRange, json, "range", 0, 3000);
            put(kFuel, json, "tanklevel", 0, 150);
            return true;
        }
        if (!strcmp(name, "sensors.battery")) { put(kBattery, json, "battery", 0, 100); return true; }   // 255: нет данных
        if (!strcmp(name, "engine.consumption")) {
            double x;
            haveCounter_ = number(json, "consumption", &x) && x >= 0 && x <= 65535;
            if (haveCounter_) counter_ = (long)x;
            return true;
        }
        return false;
    }

    // Раз в секунду: производные величины.
    void tick(long long ms) {
        if (n_ && ms <= when_[n_ - 1]) return;
        if (n_ && ms - when_[n_ - 1] > 3000) clearSamples();   // разрыв записи: по нему скорость изменения не считать
        if (!haveCounter_ || !val_[kSpeed].ok) {
            clearSamples();
            return;
        }
        if (n_ == kWindow) {
            for (int i = 1; i < kWindow; ++i) { when_[i - 1] = when_[i]; cnt_[i - 1] = cnt_[i]; spd_[i - 1] = spd_[i]; }
            --n_;
        }
        when_[n_] = ms; cnt_[n_] = counter_; spd_[n_] = val_[kSpeed].v;
        ++n_;
        if (n_ < 3) return;

        // engine.consumption: счётчик с переполнением на 65536. Цена деления (1 мкл) ПРЕДПОЛОЖЕНИЕ, проверить
        // по заправке или бортовому компьютеру и поправить fuelScale.
        long counts = 0;
        for (int i = 1; i < n_; ++i) counts += (cnt_[i] - cnt_[i - 1]) & 0xffff;
        const double lph = counts / ((when_[n_ - 1] - when_[0]) / 1000.0) * 0.0036 * fuelScale;
        val_[kFuelRate].set(lph);
        if (val_[kSpeed].v >= 5) val_[kFuelPer100].set(lph / val_[kSpeed].v * 100);
        else val_[kFuelPer100].clear();

        const double dt = (when_[n_ - 1] - when_[n_ - 3]) / 1000.0;
        val_[kAccelLong].set((spd_[n_ - 1] - spd_[n_ - 3]) / 3.6 / dt / 9.80665);
    }

    double fuelScale;   // калибровка расхода, потерю связи переживает

private:
    void put(int id, const char* json, const char* key, double lo, double hi) {
        double x;
        if (number(json, key, &x) && x >= lo && x <= hi) val_[id].set(x);
        else val_[id].clear();
    }
    void clearSamples() {
        n_ = 0;
        val_[kFuelRate].clear(); val_[kFuelPer100].clear(); val_[kAccelLong].clear();
    }
    void clearRates() { clearSamples(); haveCounter_ = false; counter_ = 0; }

    Value val_[kIdCount];
    long long aliveMs_, when_[kWindow];
    long counter_, cnt_[kWindow];
    double spd_[kWindow];
    int n_;
    bool haveCounter_;
};

// Передача по driving.gear: 1 N, 2 R, 3 P, 5 и выше: D (номер ступени из числа не выводим, пока не проверен).
inline char gearLetter(const Value& g) {
    if (!g.ok) return '-';
    const int x = (int)g.v;
    return x == 1 ? 'N' : x == 2 ? 'R' : x == 3 ? 'P' : x >= 5 ? 'D' : '-';
}

// Цвет показателя с гистерезисом, чтобы на границе он не мигал.
enum Level { kUnknown, kCold, kNormal, kHot };
struct Thermo {
    double coldBelow, hotAbove, hyst;
    Level level;
    Thermo(double c, double h) : coldBelow(c), hotAbove(h), hyst(2), level(kUnknown) {}
    Level update(const Value& t) {
        if (!t.ok) return level = kUnknown;
        const double c = coldBelow + (level == kCold ? hyst : 0), h = hotAbove - (level == kHot ? hyst : 0);
        return level = t.v < c ? kCold : t.v > h ? kHot : kNormal;
    }
};

}   // namespace nbts
#endif
