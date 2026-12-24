// Содержание экранов. buildScene составляет список элементов, drawScene рисует его поверх готового фона.
// Одинаковые списки означают одинаковую картинку: тогда кадр не рисуется и в iDrive не отправляется.
// Координаты, цвета и надписи повторяют design/screens.js; расхождение ловит make compare.
#ifndef NBTS_SCREEN_HPP
#define NBTS_SCREEN_HPP

#include "app.hpp"
#include "pack.hpp"

namespace nbts {

struct Item {
    enum Kind { kText, kMask, kPill, kLine };
    int kind;
    char font[8];      // размер и насыщенность: "46b"
    char s[72];        // текст или имя маски
    float x, y, w, h;  // у отрезка w, h: второй конец
    uint32_t color;
    char align;        // l, c, r; у отрезка толщина
};

struct Scene {
    enum { kMax = 320 };
    int page, n;
    Item it[kMax];
    Scene() { clear(0); }
    void clear(int p) { memset(this, 0, sizeof *this); page = p; }
    bool same(const Scene& o) const { return page == o.page && n == o.n && !memcmp(it, o.it, n * sizeof(Item)); }

    void add(int kind, const char* font, const char* s, double x, double y, double w, double h, uint32_t color, char align) {
        if (n == kMax || (kind == Item::kText && !*s)) return;
        Item& i = it[n++];
        i.kind = kind; i.x = (float)x; i.y = (float)y; i.w = (float)w; i.h = (float)h; i.color = color; i.align = align;
        snprintf(i.font, sizeof i.font, "%s", font);
        snprintf(i.s, sizeof i.s, "%s", s);
    }
    void text(const char* font, const char* s, double x, double y, uint32_t color, char align = 'l') { add(Item::kText, font, s, x, y, 0, 0, color, align); }
    void mask(const char* name, double x, double y, uint32_t color) { add(Item::kMask, "", name, x, y, 0, 0, color, 0); }
    void pill(double x, double y, double w, double h, uint32_t color) { add(Item::kPill, "", "", x, y, w, h, color, 0); }
    void line(double x0, double y0, double x1, double y1, int width, uint32_t color) { add(Item::kLine, "", "", x0, y0, x1, y1, color, (char)width); }
};

// "2,2", "−6", "--"
inline void format(const Value& v, int decimals, char* o, size_t size) {
    if (!v.ok) { snprintf(o, size, "--"); return; }
    const double k = decimals ? 10 : 1, a = floor(fabs(v.v) * k + 0.5 + 1e-9) / k;
    snprintf(o, size, "%s%.*f", v.v < 0 && a > 0 ? "−" : "", decimals, a);
    if (char* p = strchr(o, '.')) *p = ',';
}

namespace screen {

enum { INK = 0xF3F1EC, DIM = 0xA09C95, COLD = 0x5DB7FF, WARM = 0xFFB23E, HOT = 0xFF5340, READY = 0x8FDC9A, COOL = 0x8E9AA6 };
enum { kOilHot = 130, kAtfCold = 40, kAtfHot = 120 };   // временные, уточнить по записи с машины

struct Str {   // число с единицей
    char s[40];
    Str(const Value& v, int decimals, const char* unit = "") {
        format(v, decimals, s, 32);
        if (v.ok) strcat(s, unit);
    }
};

inline bool overheated(const Value& oil) { return oil.ok && oil.v > kOilHot; }
inline uint32_t oilColor(const Value& v) { return !v.ok ? DIM : v.v < Warmup::kWarmFrom ? COLD : v.v < Warmup::kReadyFrom ? WARM : overheated(v) ? HOT : INK; }

inline void tyre(Scene& s, const Tyre& t, int state, int wheel) {
    // надпись x, y; y предупреждения; колесо на схеме
    static const int at[kWheels][5] = {{78, 430, 460, 122, 340}, {78, 134, 92, 122, 172}, {401, 430, 460, 447, 340}, {401, 134, 92, 447, 172}};
    const int* p = at[wheel];
    const uint32_t c = state == Tyres::kLow ? HOT : state == Tyres::kUneven ? WARM : INK;
    if (c != INK) {
        const char name[8] = {'w', 'h', 'e', 'e', 'l', (char)('0' + wheel), 0, 0};
        s.mask(name, p[3], p[4], c);
        s.text("26s", state == Tyres::kLow ? "низкое" : "ниже пары", p[0], p[2], c);
    }
    // ширина чисел постоянная (цифры моноширинные), поэтому места известны заранее
    s.text("46b", Str(t.bar, 1).s, p[0], p[1], c);
    s.text("24m", "бар", p[0] + 66.3, p[1], DIM);
    s.text("32s", Str(t.temp, 0, "°").s, p[0] + 113.9, p[1], INK);
}

inline void overview(const App& a, long long ms, Scene& s) {
    const Value oil = a.t.get(kOil, ms), cool = a.t.get(kCoolant, ms), atf = a.t.get(kAtf, ms), bat = a.t.get(kBattery, ms), none;
    const int state = oil.ok ? a.warm.state() : Warmup::kNoData;
    const bool ready = state == Warmup::kReady, hot = overheated(oil);
    // масло прогрето: двигатель и коробка зелёные (так решил владелец); перегрев коробки важнее
    const uint32_t oc = ready && !hot ? (uint32_t)READY : oilColor(oil);
    const uint32_t gc = atf.ok && atf.v > kAtfHot ? HOT : ready && !hot ? READY : !atf.ok ? DIM : atf.v < kAtfCold ? COLD : INK;
    enum { X = 636, WIDTH = 356 };

    static const Tyres empty;
    const Tyres& w = a.t.alive(ms) ? a.tyres : empty;
    for (int i = 0; i < kWheels; ++i) tyre(s, w.w[i], w.state(i), i);
    s.mask("engine", 106, 254, oc);
    s.mask("gearbox", 217, 252, gc);
    s.text("34b", Str(oil, 0, "°").s, 174, 251, oc);
    s.text("34b", Str(cool, 0, "°").s, 174, 313, INK);
    s.text("34b", Str(atf, 0, "°").s, 283, 251, gc, 'c');
    s.text("25b", Str(bat, 0, "%").s, 560, 269, INK, 'c');

    const char* sub = "";
    char b[72];
    if (hot) sub = "Снизить нагрузку";
    else if (ready) sub = "Можно полную нагрузку";
    else if (state != Warmup::kNoData) {
        const Value left = a.warm.secondsLeft();
        sub = "Пока без полной нагрузки";
        if (left.ok) { snprintf(b, sizeof b, "Не нагружать ещё ≈ %d мин", left.v <= 60 ? 1 : (int)ceil(left.v / 60)); sub = b; }
    }
    static const char* const title[4] = {"Нет данных", "Двигатель холодный", "Почти прогрет", "Двигатель прогрет"};
    static const uint32_t tc[4] = {DIM, COLD, WARM, READY};
    s.text("46b", hot ? "Масло перегрето" : title[state], X, 130, hot ? (uint32_t)HOT : tc[state]);
    s.text("30m", sub, X, 168, INK);

    s.text("60b", Str(oil, 0, "°").s, X + WIDTH, 250, oc, 'r');
    if (oil.ok) {
        const double k = oil.v < 0 ? 0 : oil.v > 140 ? 1 : oil.v / 140;
        s.pill(X, 272, k * WIDTH < 18 ? 18 : k * WIDTH, 18, oc);
    }
    for (int i = 0; i < 2; ++i) { const double x = X + (i ? 130 : 80) / 140.0 * WIDTH; s.line(x, 271.5, x, 294.5, 3, INK); }   // отметки поверх шкалы
    s.text("34b", Str(a.t.get(kOutside, ms), 0, "°").s, X, 444, INK);
    s.text("34b", Str(a.t.get(kRange, ms), 0, " км").s, X + 119, 444, INK);
    s.text("34b", Str(a.oil.max, 0, "°").s, X + 238, 444, INK);
}

inline double graphY(double v) { return 420 - (v < 0 ? 0 : v > 130 ? 130 : v) / 130 * 316; }

inline void temperatures(const App& a, long long ms, Scene& s) {
    const Value now[3] = {a.t.get(kOil, ms), a.t.get(kCoolant, ms), a.t.get(kAtf, ms)};
    const Peak* const peak[3] = {&a.oil, &a.coolant, &a.atf};
    for (int k = 0; k < 2; ++k) {   // антифриз, поверх него масло
        const double* h = k ? a.ho : a.hc;
        for (int i = 1; i < a.nh; ++i) {
            const double x = 560 - (a.nh - 1 - i) * (434.0 / (App::kHist - 1));
            const uint32_t c = !k ? COOL : overheated(now[0]) ? HOT : WARM;
            s.line(x - 434.0 / (App::kHist - 1), graphY(h[i - 1]), x, graphY(h[i]), k ? 5 : 4, c);
        }
    }
    for (int i = 0; i < 3; ++i) {
        const int y = 158 + i * 100;
        if (peak[i]->max.ok) { char b[48]; snprintf(b, sizeof b, "пик на %lld-й мин", peak[i]->atMs / 60000 + 1); s.text("24m", b, 618, y + 31, DIM); }
        s.text("34s", Str(now[i], 0, "°").s, 860, y + 18, DIM, 'r');
        s.text("50b", Str(peak[i]->max, 0, "°").s, 992, y + 20, INK, 'r');
    }
}

inline void sprint(const App& a, long long ms, Scene& s) {
    const Value oil = a.t.get(kOil, ms);
    const bool ready = oil.ok && a.warm.state() == Warmup::kReady && !overheated(oil);
    const uint32_t c = ready ? READY : WARM;
    s.text("200b", Str(a.t.get(kSpeed, ms), 0).s, 225, 292, INK, 'c');
    s.mask("box", 76, 380, c);
    char b[72];
    snprintf(b, sizeof b, "Масло %s, %s", Str(oil, 0, "°").s, ready ? "можно" : "рано");
    s.text("32s", b, 225, 424, c, 'c');
    const Sprint* const r[2] = {&a.s100, &a.s200};
    for (int i = 0; i < 2; ++i) {
        const int y = 202 + i * 110;
        s.text("74b", Str(r[i]->last, 1).s, 800, y + 10, INK, 'r');
        if (r[i]->last.ok) s.text("30m", "с", 808, y + 10, DIM);
        s.text("50s", Str(r[i]->best, 1).s, 955, y + 6, READY, 'r');
        if (r[i]->best.ok) s.text("26m", "с", 963, y + 6, DIM);
    }
}

}   // namespace screen

enum { kPages = 3 };
enum { kViewX = 66, kViewY = 66, kViewW = 945, kViewH = 412 };   // часть холста, которую показывает iDrive в широком виде

inline void buildScene(const App& a, long long ms, int page, Scene& s) {
    s.clear(page);
    if (page == 0) screen::overview(a, ms, s);
    else if (page == 1) screen::temperatures(a, ms, s);
    else if (page == 2) screen::sprint(a, ms, s);
}

// false: в ресурсах чего-то не хватает, кадр показывать нельзя
inline bool drawScene(const Pack& p, const Scene& s, Canvas& c) {
    char name[8];
    int w, h;
    snprintf(name, sizeof name, "bg%d", s.page);
    if (c.backPage != s.page + 1) {
        c.backPage = 0;
        if (!p.unpack(name, Canvas::W, Canvas::H, c.back)) return false;
        c.backPage = s.page + 1;
    }
    memcpy(c.px, c.back, sizeof c.px);
    bool ok = true;
    for (int i = 0; i < s.n; ++i) {
        const Item& t = s.it[i];
        const Rgb col = rgb(t.color);
        if (t.kind == Item::kText) {
            const Font f = p.font(t.font);
            ok = ok && f.ok() && f.has(t.s);
            f.draw(c, t.s, t.x, (int)t.y, col, t.align);
        } else if (t.kind == Item::kMask) {
            const uint8_t* m = p.mask(t.s, &w, &h);
            if (m) c.mask(m, w, h, (int)t.x, (int)t.y, col); else ok = false;
        } else if (t.kind == Item::kPill) c.pill(t.x, t.y, t.w, t.h, col);
        else c.line(t.x, t.y, t.w, t.h, t.align, col);
    }
    return ok;
}

}   // namespace nbts
#endif
