// Файл ресурсов (design/art.js, tools/fonts.py): фоны, маски, шрифты. Проверяется целиком при открытии, дальше читается без проверок.
//   "NBTS", число записей; запись 36 байт: имя[16], вид, ширина, высота, смещение, длина. Числа little-endian.
//   вид 1: RGB, сжатый: разности с точкой слева, байт c < 128: c + 1 нулей, иначе c - 127 байт как есть; 2: маска; 3: шрифт = число букв, по 20 байт на букву (код, шаг*64, слева, сверху, w, h, 0, смещение), маски;
//   вид 4: файл как есть
#ifndef NBTS_PACK_HPP
#define NBTS_PACK_HPP

#include "canvas.hpp"

namespace nbts {

inline uint32_t u32At(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
inline int i16At(const uint8_t* p) { return (int16_t)(p[0] | p[1] << 8); }

class Font {
public:
    Font() : g_(0), bits_(0), n_(0) {}
    explicit Font(const uint8_t* p) : g_(p + 4), bits_(p + 4 + u32At(p) * 20), n_(u32At(p)) {}
    bool ok() const { return n_ > 0; }

    double width(const char* s) const {
        double w = 0;
        while (const uint32_t cp = next(s)) if (const uint8_t* g = glyph(cp)) w += i16At(g + 4) / 64.0;
        return w;
    }
    // y: базовая линия; align: l, c, r. Возвращает x после последней буквы.
    double draw(Canvas& c, const char* s, double x, int y, Rgb color, char align = 'l') const {
        if (align != 'l') x -= width(s) / (align == 'c' ? 2 : 1);
        while (const uint32_t cp = next(s)) if (const uint8_t* g = glyph(cp)) {
            c.mask(bits_ + u32At(g + 16), i16At(g + 10), i16At(g + 12), (int)floor(x + .5) + i16At(g + 6), y + i16At(g + 8), color);
            x += i16At(g + 4) / 64.0;
        }
        return x;
    }

    bool has(const char* s) const {   // все буквы есть
        while (const uint32_t cp = next(s)) if (!glyph(cp)) return false;
        return true;
    }

private:
    const uint8_t* glyph(uint32_t cp) const {
        for (uint32_t i = 0; i < n_; ++i) if (u32At(g_ + i * 20) == cp) return g_ + i * 20;
        return 0;
    }
    static uint32_t next(const char*& s) {   // UTF-8, до трёх байт; 0: конец
        const uint8_t* p = (const uint8_t*)s;
        if (!p[0]) return 0;
        const int n = p[0] < 0x80 ? 1 : (p[0] & 0xE0) == 0xC0 ? 2 : (p[0] & 0xF0) == 0xE0 ? 3 : 1;
        uint32_t v = n == 1 ? p[0] : p[0] & (n == 2 ? 0x1F : 0x0F);
        int i = 1;
        for (; i < n && (p[i] & 0xC0) == 0x80; ++i) v = v << 6 | (p[i] & 0x3F);
        s += i;
        return i < n || !v ? 0xFFFD : v;
    }
    const uint8_t *g_, *bits_;
    uint32_t n_;
};

class Pack {
public:
    Pack() : p_(0), n_(0) {}

    bool open(const uint8_t* p, size_t size) {
        p_ = 0; n_ = 0;
        if (!p || size < 8 || memcmp(p, "NBTS", 4)) return false;
        const uint32_t n = u32At(p + 4);
        if (n > 1000 || size < 8 + n * 36) return false;
        for (uint32_t i = 0; i < n; ++i) {
            const uint8_t* e = p + 8 + i * 36;
            const uint32_t t = u32At(e + 16), w = u32At(e + 20), h = u32At(e + 24), off = u32At(e + 28), len = u32At(e + 32);
            if (e[15] || off > size || len > size - off || w > 4096 || h > 4096) return false;
            if (t < 1 || t > 4 || (t == 1 && !packedOk(p + off, len, w * h * 3)) || (t == 2 && len != w * h) || (t == 3 && !fontOk(p + off, len))) return false;
        }
        p_ = p; n_ = n;
        return true;
    }
    // Картинка w x h в out (w * h * 3 байт). false: такой нет
    bool unpack(const char* name, int w, int h, uint8_t* out) const {
        const uint8_t* e = find(name, 1);
        if (!e || (int)u32At(e + 20) != w || (int)u32At(e + 24) != h) return false;
        const uint8_t *p = p_ + u32At(e + 28), *end = p + u32At(e + 32);
        uint8_t* o = out;
        while (p < end) {
            const int c = *p++, n = c < 128 ? c + 1 : c - 127;
            if (c < 128) memset(o, 0, n); else { memcpy(o, p, n); p += n; }
            o += n;
        }
        for (int y = 0; y < h; ++y, out += w * 3) for (int x = 3; x < w * 3; ++x) out[x] = (uint8_t)(out[x] + out[x - 3]);
        return true;
    }
    const uint8_t* mask(const char* name, int* w, int* h) const {
        const uint8_t* e = find(name, 2);
        if (!e) return 0;
        *w = u32At(e + 20); *h = u32At(e + 24);
        return p_ + u32At(e + 28);
    }
    // Готовый файл внутри ресурсов (значок PNG)
    const uint8_t* blob(const char* name, size_t* size) const {
        const uint8_t* e = find(name, 4);
        *size = e ? u32At(e + 32) : 0;
        return e ? p_ + u32At(e + 28) : 0;
    }
    Font font(const char* name) const {
        const uint8_t* e = find(name, 3);
        return e ? Font(p_ + u32At(e + 28)) : Font();
    }

private:
    static bool packedOk(const uint8_t* p, uint32_t len, uint32_t size) {   // распакуется ровно в size байт
        uint32_t at = 0;
        for (uint32_t i = 0; i < len;) {
            const uint32_t c = p[i++], n = c < 128 ? c + 1 : c - 127;
            if (c >= 128) { if (n > len - i) return false; i += n; }
            if (n > size - at) return false;
            at += n;
        }
        return at == size;
    }
    static bool fontOk(const uint8_t* f, uint32_t len) {
        if (len < 4) return false;
        const uint32_t n = u32At(f);
        if (n > 2000 || len < 4 + n * 20) return false;
        const uint32_t bits = len - 4 - n * 20;
        for (uint32_t i = 0; i < n; ++i) {
            const uint8_t* g = f + 4 + i * 20;
            const int w = i16At(g + 10), h = i16At(g + 12);
            const uint32_t o = u32At(g + 16);
            if (w < 0 || h < 0 || w > 1024 || h > 1024 || o > bits || (uint32_t)(w * h) > bits - o) return false;
        }
        return true;
    }
    const uint8_t* find(const char* name, uint32_t type) const {
        for (uint32_t i = 0; i < n_; ++i) {
            const uint8_t* e = p_ + 8 + i * 36;
            if (u32At(e + 16) == type && !strncmp((const char*)e, name, 16)) return e;
        }
        return 0;
    }
    const uint8_t* p_;
    uint32_t n_;
};

}   // namespace nbts
#endif
