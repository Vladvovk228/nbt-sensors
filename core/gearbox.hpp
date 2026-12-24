// Температура масла коробки: вопрос блоку 0x18 через шлюз машины и разбор ответа. Вопрос один: "прочитать значение" (UDS 0x22).
// Настройку "адрес порт номер место байт множитель*100 сдвиг" пишет tools/gearbox.py, проверив её на машине.
#ifndef NBTS_GEARBOX_HPP
#define NBTS_GEARBOX_HPP

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace nbts {

struct GearboxQuery {
    enum Answer { kMore, kSkip, kPing, kNo, kValue };   // мало байт; не наш кадр; проверка связи; отказ или мусор; число
    enum { kEgs = 0x18, kTester = 0xF4, kHead = 6, kMaxFrame = 512 };
    char ip[16];
    int port, did, at, size, hundredths, add;

    GearboxQuery() { memset(this, 0, sizeof *this); }

    bool parse(const char* s) {
        memset(this, 0, sizeof *this);
        size_t n = 0;
        int dots = 0;
        for (; (*s >= '0' && *s <= '9') || *s == '.'; ++s) { if (n == sizeof ip - 1) return false; dots += *s == '.'; ip[n++] = *s; }
        long v[6];
        for (int i = 0; i < 6; ++i) {
            if (*s++ != ' ' || !integer(s, i == 1 ? 16 : 10, &v[i])) return false;
        }
        if (dots != 3 || v[0] < 1 || v[0] > 65535 || v[1] < 1 || v[1] > 0xFFFF || v[2] < 0 || v[2] > 64 || v[3] < 1 || v[3] > 2) return false;
        port = (int)v[0]; at = (int)v[2]; size = (int)v[3]; hundredths = (int)v[4]; add = (int)v[5];
        did = (int)v[1];
        return true;
    }

    void question(uint8_t out[11]) const {
        static const uint8_t head[9] = {0, 0, 0, 5, 0, 1, kTester, kEgs, 0x22};
        memcpy(out, head, 9);
        out[9] = (uint8_t)(did >> 8); out[10] = (uint8_t)did;
    }

    static size_t frame(const uint8_t* b) { return kHead + ((size_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]); }

    // b: начало кадра, n: сколько байт уже пришло
    Answer answer(const uint8_t* b, size_t n, double* c) const {
        if (n < kHead) return kMore;
        const size_t all = frame(b);
        if (all > kMaxFrame) return kNo;
        if (n < all) return kMore;
        const int kind = b[4] << 8 | b[5];
        if (kind == 0x12) return kPing;
        if ((kind >= 0x40 && kind < 0x50) || kind == 0xFF) return kNo;
        if (kind != 1 || all < kHead + 5 || b[6] != kEgs) return kSkip;
        const uint8_t* u = b + 8;
        if (u[0] == 0x7F && u[1] == 0x22) return u[2] == 0x78 ? kSkip : kNo;   // 78: подождите
        if (u[0] != 0x62 || (u[1] << 8 | u[2]) != did) return kSkip;
        if (all < (size_t)(kHead + 5 + at + size)) return kNo;
        const uint8_t* d = u + 3 + at;
        const double v = (size == 2 ? d[0] << 8 | d[1] : d[0]) * hundredths / 100.0 + add;
        if (v < -50 || v > 200) return kNo;
        *c = v;
        return kValue;
    }

private:
    static bool integer(const char*& s, int base, long* out) {
        const bool minus = *s == '-';
        if (minus) ++s;
        long v = 0;
        int n = 0;
        for (;; ++s, ++n) {
            const int d = *s >= '0' && *s <= '9' ? *s - '0' : base == 16 && *s >= 'a' && *s <= 'f' ? *s - 'a' + 10 : 99;
            if (d >= base || n > 6) break;
            v = v * base + d;
        }
        *out = minus ? -v : v;
        return n > 0;
    }
};

}   // namespace nbts
#endif
