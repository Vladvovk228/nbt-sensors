// Шины из памяти iDrive. Штатная страница "Состояние а/м" хранит их в объекте CDevVehTyresMonitor: четыре температуры и
// четыре давления подряд, по два байта, 0xFFFE и 0xFFFF значат "нет данных". Где объект, находит tools/tyres.py.
#ifndef NBTS_TYRE_MEMORY_HPP
#define NBTS_TYRE_MEMORY_HPP

#include "tyres.hpp"
#include <stdint.h>

namespace nbts {

struct TyreMap {
    enum { kObject = 0x60 };       // столько байт объекта читаем
    uint32_t pointer, type;        // где лежит указатель на объект; первое слово самого объекта
    uint32_t temp, bar;            // смещения в объекте
    int wheel[kWheels];            // какое колесо у каждого из четырёх чисел

    TyreMap() : pointer(0) {}

    // "9900d30 97918d0 4e 56 0123"
    bool parse(const char* s) {
        uint32_t* const f[4] = {&pointer, &type, &temp, &bar};
        for (int i = 0; i < 4; ++i) {
            int digits = 0;
            *f[i] = 0;
            for (; hex(*s) >= 0 && digits < 8; ++s, ++digits) *f[i] = *f[i] << 4 | (uint32_t)hex(*s);
            if (!digits || *s++ != ' ') return pointer = 0, false;
        }
        int seen = 0;
        for (int i = 0; i < kWheels; ++i, ++s) {
            if (*s < '0' || *s > '3') return pointer = 0, false;
            wheel[i] = *s - '0';
            seen |= 1 << wheel[i];
        }
        if (seen != 15 || !type || temp > kObject - 8 || bar > kObject - 8) pointer = 0;
        return pointer != 0;
    }

    // false: это не тот объект или в нём не шины; тогда не показываем ничего
    bool read(const uint8_t* object, size_t size, Tyres& t) const {
        t.clear();
        if (!pointer || size < kObject || word(object) != type) return false;
        for (int i = 0; i < kWheels; ++i) {
            const int c = half(object + temp + 2 * i), b = half(object + bar + 2 * i);
            if ((c < 0xFFFE && c > 200) || (b < 0xFFFE && b > 60)) { t.clear(); return false; }
            if (c < 0xFFFE) t.w[wheel[i]].temp.set(c - 40);
            if (b < 0xFFFE) t.w[wheel[i]].bar.set(b / 10.0);
        }
        return true;
    }

    static uint32_t word(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
    static int half(const uint8_t* p) { return p[0] | p[1] << 8; }

private:
    static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
};

}   // namespace nbts
#endif
