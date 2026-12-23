// PNG без zlib: фильтр строк и сжатие повторов на расстояниях 1 (ровные места), 3 (пиксель) и строка.
// Сжимает хуже zlib, зато быстро и без зависимостей: iDrive получает небольшую картинку, а не 1.8 МБ.
#ifndef NBTS_PNG_HPP
#define NBTS_PNG_HPP

#include "canvas.hpp"

namespace nbts {

class PngWriter {
public:
    PngWriter(uint8_t* out, size_t cap) : o_(out), cap_(cap), n_(0), bits_(0), nb_(0), full_(false) { codes(); }

    size_t write(const Canvas& c, int X, int Y, int W, int H) {
        const int ROW = W * 3 + 1;
        static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
        for (int i = 0; i < 8; ++i) byte(sig[i]);
        size_t at = begin("IHDR");
        be(W); be(H); byte(8); byte(2); byte(0); byte(0); byte(0);
        end(at);
        at = begin("IDAT");
        byte(0x78); byte(0x01);
        put(1, 1); put(1, 2);   // один последний блок, постоянные коды
        static uint8_t win[2][Canvas::W * 3 + 1];   // прошлая и текущая строка после фильтра
        uint32_t a = 1, b = 0;
        memset(win, 0, sizeof win);
        for (int y = 0; y < H && !full_; ++y) {
            uint8_t *cur = win[y & 1], *old = win[~y & 1];
            filter(c, X, Y + y, W * 3, y > 0, cur);
            for (int i = 0; i < ROW; ++i) { a += cur[i]; b += a; if (i % 2048 == 2047) { a %= 65521; b %= 65521; } }
            a %= 65521; b %= 65521;
            for (int i = 0; i < ROW;) {
                const int dist[3] = {1, 3, ROW};
                int best = 0, bd = 0;
                for (int k = 0; k < 3 && best < 258; ++k) {
                    const int d = dist[k];
                    if (d == ROW ? y == 0 : i < d) continue;
                    const uint8_t* r = d == ROW ? old + i : cur + i - d;
                    if (best && (i + best >= ROW || r[best] != cur[i + best])) continue;   // длиннее уже не будет
                    int m = 0;
                    while (m < 258 && i + m < ROW && cur[i + m] == r[m]) ++m;
                    if (m > best) { best = m; bd = d; }
                }
                if (best >= 4) { match(best, bd); i += best; } else symbol(cur[i++]);
            }
        }
        symbol(256);
        if (nb_) put(0, 8 - nb_);
        be(b << 16 | a);
        end(at);
        end(begin("IEND"));
        return full_ ? 0 : n_;
    }

private:
    void byte(int v) { if (n_ < cap_) o_[n_++] = (uint8_t)v; else full_ = true; }
    void be(uint32_t v) { byte(v >> 24); byte(v >> 16); byte(v >> 8); byte(v); }
    size_t begin(const char* t) { const size_t at = n_; be(0); for (int i = 0; i < 4; ++i) byte(t[i]); return at; }
    void end(size_t at) {
        if (full_) return;
        const uint32_t len = n_ - at - 8;
        for (int i = 0; i < 4; ++i) o_[at + i] = len >> (24 - 8 * i);
        static uint32_t tab[256];
        if (!tab[1]) for (uint32_t i = 0; i < 256; ++i) { uint32_t v = i; for (int k = 0; k < 8; ++k) v = v & 1 ? 0xEDB88320u ^ v >> 1 : v >> 1; tab[i] = v; }
        uint32_t crc = ~0u;
        for (size_t i = at + 4; i < n_; ++i) crc = tab[(crc ^ o_[i]) & 255] ^ crc >> 8;
        be(~crc);
    }
    static int mag(uint8_t v) { return v < 128 ? v : 256 - v; }
    static void filter(const Canvas& c, int x, int y, int n, bool up, uint8_t* o) {   // Sub или Up, что ближе к нулю
        const uint8_t *p = c.px + (y * Canvas::W + x) * 3, *u = up ? p - Canvas::W * 3 : 0;
        long s = 0, t = 0;
        for (int i = 0; i < n; ++i) { s += mag(p[i] - (i >= 3 ? p[i - 3] : 0)); t += mag(p[i] - (u ? u[i] : 0)); }
        o[0] = t < s ? 2 : 1;
        if (o[0] == 2) for (int i = 0; i < n; ++i) o[1 + i] = p[i] - (u ? u[i] : 0);
        else for (int i = 0; i < n; ++i) o[1 + i] = p[i] - (i >= 3 ? p[i - 3] : 0);
    }
    void put(uint32_t v, int n) {
        bits_ |= v << nb_; nb_ += n;
        while (nb_ >= 8) { byte(bits_ & 255); bits_ >>= 8; nb_ -= 8; }
    }
    static uint32_t reversed(uint32_t v, int n) { uint32_t r = 0; for (int i = 0; i < n; ++i) r |= (v >> i & 1) << (n - 1 - i); return r; }
    void symbol(int s) { put(sym_[s] & 0xFFFF, sym_[s] >> 16); }
    void codes() {   // постоянные коды deflate, биты уже перевёрнуты; старшая половина: длина
        for (uint32_t s = 0; s < 286; ++s) {
            const int n = s < 144 ? 8 : s < 256 ? 9 : s < 280 ? 7 : 8;
            const uint32_t v = s < 144 ? 0x30 + s : s < 256 ? 0x190 + s - 144 : s < 280 ? s - 256 : 0xC0 + s - 280;
            sym_[s] = reversed(v, n) | n << 16;
        }
    }
    void match(int len, int dist) {
        static const int base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const int extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        int k = 28;
        while (base[k] > len) --k;
        symbol(257 + k);
        put(len - base[k], extra[k]);
        // код расстояния: 1..4 без добавки, дальше по два кода на каждую степень двойки
        int e = 0, d = dist - 1;
        while (d >> (e + 1) > 1) ++e;
        const int c = d < 4 ? d : 2 * e + (d >> e);
        put(reversed(c, 5), 5);
        if (d >= 4) put(d & ((1 << e) - 1), e);
    }

    uint32_t sym_[286];
    uint8_t* o_;
    size_t cap_, n_;
    uint32_t bits_;
    int nb_;
    bool full_;
};

// Часть холста x, y, w, h (по умолчанию весь). 0: не поместилось или вне холста. Хватает w * h * 4 + 1000 байт.
inline size_t pngEncode(const Canvas& c, uint8_t* out, size_t cap, int x = 0, int y = 0, int w = Canvas::W, int h = Canvas::H) {
    if (x < 0 || y < 0 || w < 1 || h < 1 || x + w > Canvas::W || y + h > Canvas::H) return 0;
    return PngWriter(out, cap).write(c, x, y, w, h);
}

}   // namespace nbts
#endif
