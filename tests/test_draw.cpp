// Холст, шрифт, файл ресурсов, PNG. PNG проверяется настоящим zlib, а не нашим же кодом.
#include "../core/canvas.hpp"
#include "../core/pack.hpp"
#include "../core/png.hpp"
#include "check.hpp"
#include <stdlib.h>
#include <vector>
#include <zlib.h>
using namespace nbts;

static Canvas c, d;
static void clear(uint8_t v = 0) { memset(c.px, v, sizeof c.px); }
static int at(int x, int y, int k = 0) { return c.px[(y * Canvas::W + x) * 3 + k]; }

static void masks() {
    clear(100);
    const uint8_t m[4] = {0, 128, 255, 255};
    c.mask(m, 2, 2, 10, 20, rgb(0xC80000));
    CHECK(at(10, 20) == 100);
    CHECK(abs(at(11, 20) - 150) <= 1);
    CHECK(at(10, 21) == 200 && at(10, 21, 1) == 0);
    clear();   // за краем холста: рисуется только видимая часть
    const uint8_t f[4] = {255, 255, 255, 255};
    c.mask(f, 2, 2, -1, -1, rgb(0xFFFFFF));
    c.mask(f, 2, 2, Canvas::W - 1, Canvas::H - 1, rgb(0xFFFFFF));
    c.mask(f, 2, 2, 5000, -5000, rgb(0xFFFFFF));
    int lit = 0;
    for (size_t i = 0; i < sizeof c.px; i += 3) lit += c.px[i] != 0;
    CHECK(lit == 2 && at(0, 0) == 255 && at(Canvas::W - 1, Canvas::H - 1) == 255);
}

static void shapes() {
    clear();
    c.pill(100, 50, 60, 18, rgb(0xFFFFFF));
    CHECK(at(130, 59) == 255 && at(101, 59) == 255 && at(158, 59) == 255);
    CHECK(at(100, 50) == 0 && at(159, 67) == 0);            // концы круглые
    CHECK(at(130, 49) == 0 && at(130, 68) == 0 && at(99, 59) == 0 && at(160, 59) == 0);
    clear();
    c.line(10, 10.5, 50, 10.5, 5, rgb(0xFFFFFF));
    CHECK(at(30, 8) == 255 && at(30, 12) == 255 && at(30, 6) == 0 && at(30, 14) == 0);
    c.line(-50, -50, 5000, 9000, 4, rgb(0xFFFFFF));         // не выходит за память
    c.line(20, 100, 20, 100, 6, rgb(0xFFFFFF));             // нулевая длина: точка
    CHECK(at(20, 100) == 255);
}

struct Out {
    std::vector<uint8_t> v;
    void u32(uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back(x >> (8 * i)); }
    void i16(int x) { v.push_back(x & 255); v.push_back((x >> 8) & 255); }
    void name(const char* s) { char b[16] = {0}; strncpy(b, s, 15); v.insert(v.end(), b, b + 16); }
};
// Ресурсы: сжатая картинка 3x2, значок и шрифт из двух букв: "1" шириной 4 (шаг 6) и "м" шириной 5 (шаг 7.5)
static std::vector<uint8_t> samplePack() {
    Out f;
    f.u32(2);
    f.u32('1'); f.i16(6 * 64); f.i16(1); f.i16(-3); f.i16(4); f.i16(3); f.i16(0); f.u32(0);
    f.u32(0x43C); f.i16(7 * 64 + 32); f.i16(0); f.i16(-3); f.i16(5); f.i16(3); f.i16(0); f.u32(12);
    f.v.insert(f.v.end(), 27, 255);
    Out o;
    o.v.insert(o.v.end(), (const uint8_t*)"NBTS", (const uint8_t*)"NBTS" + 4);
    o.u32(3);
    const uint32_t base = 8 + 3 * 36;
    // строка 1: 7,8,9 три раза; строка 2: 0,0,0 1,1,1 1,1,0 (разности с точкой слева)
    static const uint8_t bg[] = {130, 7, 8, 9, 8, 130, 1, 1, 1, 1, 128, 255};
    o.name("bg"); o.u32(1); o.u32(3); o.u32(2); o.u32(base); o.u32(sizeof bg);
    o.name("f"); o.u32(3); o.u32(0); o.u32(0); o.u32(base + sizeof bg); o.u32(f.v.size());
    o.name("icon"); o.u32(4); o.u32(0); o.u32(0); o.u32(base); o.u32(2);
    o.v.insert(o.v.end(), bg, bg + sizeof bg);
    o.v.insert(o.v.end(), f.v.begin(), f.v.end());
    return o.v;
}

static void pack() {
    std::vector<uint8_t> b = samplePack();
    Pack p;
    CHECK(p.open(&b[0], b.size()));
    static const uint8_t want[] = {7, 8, 9, 7, 8, 9, 7, 8, 9, 0, 0, 0, 1, 1, 1, 1, 1, 0};
    uint8_t got[19] = {0};
    CHECK(p.unpack("bg", 3, 2, got) && !memcmp(got, want, 18) && got[18] == 0);
    CHECK(!p.unpack("bg", 2, 3, got) && !p.unpack("none", 3, 2, got) && !p.unpack("icon", 3, 2, got));
    int w = 0, h = 0;
    CHECK(!p.mask("bg", &w, &h) && !p.mask("none", &w, &h));
    CHECK(p.font("f").ok() && !p.font("bg").ok() && !p.font("none").ok());
    size_t len = 0;
    CHECK(p.blob("icon", &len) && len == 2 && p.blob("icon", &len)[1] == 7 && !p.blob("bg", &len));
    // битый файл отвергается, а не читается за границей
    int accepted = 0;
    for (size_t n = 0; n < b.size(); ++n) { std::vector<uint8_t> t(b.begin(), b.begin() + n); Pack x; accepted += x.open(n ? &t[0] : 0, n); }
    CHECK(accepted == 0);
    for (size_t i = 0; i < b.size(); ++i) for (int v = 0; v < 2; ++v) {
        std::vector<uint8_t> t = b; t[i] = v ? 255 : 128;
        Pack x;
        if (x.open(&t[0], t.size())) { x.font("f").draw(c, "1м1", 10, 40, rgb(0xFFFFFF)); x.unpack("bg", 3, 2, got); }
    }
}

static void text() {
    std::vector<uint8_t> b = samplePack();
    Pack p;
    p.open(&b[0], b.size());
    const Font f = p.font("f");
    CHECK(f.width("1") == 6 && f.width("1м") == 13.5 && f.width("") == 0);
    CHECK(f.has("1м") && !f.has("1?"));
    CHECK(f.width("1?1") == 12);                            // буквы нет в шрифте: пропускается
    clear();
    CHECK(f.draw(c, "11", 100, 50, rgb(0xFFFFFF)) == 112);  // возвращает, где закончил
    CHECK(at(100, 48) == 0 && at(101, 48) == 255 && at(104, 48) == 255 && at(105, 48) == 0 && at(107, 48) == 255);
    CHECK(at(101, 46) == 0 && at(101, 47) == 255 && at(101, 49) == 255 && at(101, 50) == 0);
    clear();
    f.draw(c, "11", 100, 50, rgb(0xFFFFFF), 'r');
    CHECK(at(89, 48) == 255 && at(100, 48) == 0);
    clear();
    f.draw(c, "11", 100, 50, rgb(0xFFFFFF), 'c');
    CHECK(at(95, 48) == 255 && at(106, 48) == 0);
    f.draw(c, "\xD0", 1, 1, rgb(0));                        // оборванный UTF-8
    CHECK(Font().width("1") == 0);
}

static uint32_t be(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static bool decode(const uint8_t* p, size_t n, int W = Canvas::W, int H = Canvas::H) {   // в d, строки по W точек
    if (n < 8 || memcmp(p, "\x89PNG\r\n\x1a\n", 8)) return false;
    std::vector<uint8_t> z;
    bool end = false;
    for (size_t i = 8; i + 12 <= n && !end;) {
        const uint32_t len = be(p + i);
        if (i + 12 + len > n || crc32(0, p + i + 4, len + 4) != be(p + i + 8 + len)) return false;
        if (!memcmp(p + i + 4, "IHDR", 4) && (be(p + i + 8) != (uint32_t)W || be(p + i + 12) != (uint32_t)H || p[i + 16] != 8 || p[i + 17] != 2)) return false;
        if (!memcmp(p + i + 4, "IDAT", 4)) z.insert(z.end(), p + i + 8, p + i + 8 + len);
        end = !memcmp(p + i + 4, "IEND", 4);
        i += 12 + len;
    }
    const size_t row = W * 3 + 1;
    std::vector<uint8_t> o(row * H + 1);
    uLongf on = o.size();
    if (!end || z.empty() || uncompress(&o[0], &on, &z[0], z.size()) != Z_OK || on != row * H) return false;
    for (int y = 0; y < H; ++y) for (size_t x = 0; x < row - 1; ++x) {
        const int t = o[y * row], a = x >= 3 ? d.px[y * (row - 1) + x - 3] : 0, u = y ? d.px[(y - 1) * (row - 1) + x] : 0;
        if (t > 2) return false;
        d.px[y * (row - 1) + x] = o[y * row + 1 + x] + (t == 1 ? a : t == 2 ? u : 0);
    }
    return true;
}
static void png() {
    static uint8_t buf[Canvas::W * Canvas::H * 4];
    for (int kind = 0; kind < 3; ++kind) {   // ровный фон, полосы, шум
        for (size_t i = 0; i < sizeof c.px; ++i) c.px[i] = kind == 0 ? 17 : kind == 1 ? (i / 40 % 9) * 20 : rand();
        const size_t n = pngEncode(c, buf, sizeof buf);
        CHECK(n && decode(buf, n) && !memcmp(c.px, d.px, sizeof c.px));
        if (kind == 0) CHECK(n && n < 40000);
    }
    CHECK(pngEncode(c, buf, 1000) == 0);     // не влезло: 0, без записи за край
    // часть холста: ширины с разными кодами расстояния
    static const int part[][4] = {{40, 66, 1200, 414}, {0, 0, 1, 1}, {1279, 479, 1, 1}, {3, 5, 2, 9}, {7, 1, 341, 20}, {8, 0, 1024, 480}};
    for (int kind = 0; kind < 2; ++kind) {
        for (size_t i = 0; i < sizeof c.px; ++i) c.px[i] = kind ? rand() : (i / 3 % 50) * 5;
        for (size_t k = 0; k < sizeof part / sizeof *part; ++k) {
            const int* q = part[k];
            const size_t n = pngEncode(c, buf, sizeof buf, q[0], q[1], q[2], q[3]);
            bool same = n && decode(buf, n, q[2], q[3]);
            for (int y = 0; same && y < q[3]; ++y) same = !memcmp(d.px + y * q[2] * 3, c.px + ((q[1] + y) * Canvas::W + q[0]) * 3, q[2] * 3);
            CHECK(same);
        }
    }
    CHECK(!pngEncode(c, buf, sizeof buf, 100, 0, 1200, 10) && !pngEncode(c, buf, sizeof buf, -1, 0, 5, 5) && !pngEncode(c, buf, sizeof buf, 0, 0, 0, 5));
}

int main() {
    masks(); shapes(); pack(); text(); png();
    printf(bad ? "%d failed\n" : "draw: all passed\n", bad);
    return bad != 0;
}
