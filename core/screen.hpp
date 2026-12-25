// Содержание экранов. buildScene составляет список элементов, drawScene рисует его поверх готового фона.
// Одинаковые списки означают одинаковую картинку: тогда кадр не рисуется и в iDrive не отправляется.
// Неподвижные линии и детали нарисованы в design/art.js, стили надписей описаны в tools/fonts.py.
#ifndef NBTS_SCREEN_HPP
#define NBTS_SCREEN_HPP

#include "app.hpp"
#include "pack.hpp"

namespace nbts {

struct Item {
    enum Kind { kText, kMask, kPill, kLine };
    int kind;
    char font[8];      // стиль из tools/fonts.py
    char s[72];        // текст или имя маски
    float x, y, w, h;  // у отрезка w, h: второй конец
    uint32_t color;
    char align;        // l, c, r; a: сразу после предыдущей надписи, x это отступ; у отрезка толщина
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
        for (size_t k = 0; font[k] && k < sizeof i.font - 1; ++k) i.font[k] = font[k];   // остальное уже нули
        for (size_t k = 0; s[k] && k < sizeof i.s - 1; ++k) i.s[k] = s[k];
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
    static const int at[kWheels][5] = {{102, 415, 442, 122, 340}, {102, 152, 123, 122, 172}, {427, 415, 442, 447, 340}, {427, 152, 123, 447, 172}};
    const int* p = at[wheel];
    const uint32_t c = state == Tyres::kLow ? HOT : state == Tyres::kUneven ? WARM : INK;
    if (c != INK) {
        const char name[8] = {'w', 'h', 'e', 'e', 'l', (char)('0' + wheel), 0, 0};
        s.mask(name, p[3], p[4], c);
        s.text("note", state == Tyres::kLow ? "низкое" : "ниже пары", p[0], p[2], c);
    }
    s.text("press", Str(t.bar, 1).s, p[0], p[1], c);
    s.text("unit", "бар", 7, p[1], DIM, 'a');
    s.text("temp", Str(t.temp, 0, "°").s, 14, p[1], INK, 'a');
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
    s.text("small", "масло", 168, 220, DIM);
    s.text("scheme", Str(oil, 0, "°").s, 168, 250, oc);
    s.text("scheme", Str(cool, 0, "°").s, 168, 314, INK);
    s.text("small", "антифриз", 168, 336, DIM);
    s.text("scheme", Str(atf, 0, "°").s, 283, 250, gc, 'c');
    s.text("small", "АКПП", 283, 311, DIM, 'c');
    s.text("scheme", Str(a.t.get(kInside, ms), 0, "°").s, 330, 284, INK);
    s.text("small", "салон", 6, 284, DIM, 'a');
    s.text("batt", Str(bat, 0, "%").s, 560, 268, INK, 'c');
    s.text("small", "АКБ", 560, 291, DIM, 'c');

    const char* sub = "";
    char b[72];
    if (hot) sub = "Снизить нагрузку";
    else if (ready) sub = "Можно полную нагрузку";
    else if (state != Warmup::kNoData) {
        const Value left = a.warm.secondsLeft();
        sub = "Пока без полной нагрузки";
        if (left.ok) { snprintf(b, sizeof b, "Не нагружать: ещё %d мин", left.v <= 60 ? 1 : (int)ceil(left.v / 60)); sub = b; }
    }
    static const char* const title[4] = {"Нет данных", "Двигатель холодный", "Почти прогрет", "Двигатель прогрет"};
    static const uint32_t tc[4] = {DIM, COLD, WARM, READY};
    s.text("title", hot ? "Масло перегрето" : title[state], X, 130, hot ? (uint32_t)HOT : tc[state]);
    s.text("sub", sub, X, 168, INK);

    s.text("name", "Масло", X, 248, DIM);
    s.text("oil", Str(oil, 0, "°").s, X + WIDTH, 250, oc, 'r');
    if (oil.ok) {
        const double k = oil.v < 0 ? 0 : oil.v > 140 ? 1 : oil.v / 140;
        s.pill(X, 272, k * WIDTH < 18 ? 18 : k * WIDTH, 18, oc);
    }
    for (int i = 0; i < 2; ++i) { const double x = X + (i ? 130 : 80) / 140.0 * WIDTH; s.line(x, 271.5, x, 294.5, 3, INK); s.text("cap", i ? "130°" : "80° готов", x, 321, DIM, 'c'); }   // отметки поверх шкалы
    const char* const name[3] = {"На улице", "Запас, км", "Пик масла"};
    const Str value[3] = {Str(a.t.get(kOutside, ms), 0, "°"), Str(a.t.get(kRange, ms), 0), Str(a.oil.max, 0, "°")};
    for (int i = 0; i < 3; ++i) { s.text("label", name[i], X + i * 119, 402, DIM); s.text("cell", value[i].s, X + i * 119, 444, INK); }
}

inline double graphY(double v) { return 420 - (v < 0 ? 0 : v > 130 ? 130 : v) / 130 * 316; }

inline void temperatures(const App& a, long long ms, Scene& s) {
    const Value now[3] = {a.t.get(kOil, ms), a.t.get(kCoolant, ms), a.t.get(kAtf, ms)};
    const Peak* const peak[3] = {&a.oil, &a.coolant, &a.atf};
    static const char* const axis[4] = {"0°", "40°", "80°", "120°"};
    for (int i = 0; i < 4; ++i) s.text("cap", axis[i], 116, graphY(i * 40) + 7, DIM, 'r');
    s.text("cap", "масло прогрето", 134, graphY(80) - 8, DIM);
    s.text("cap", "10 мин назад", 126, 456, DIM);
    s.text("cap", "сейчас", 560, 456, DIM, 'r');
    s.text("cap", "Пики за эту поездку", 596, 456, DIM);
    s.text("cap", "сейчас", 860, 104, DIM, 'r');
    s.text("cap", "пик", 992, 104, DIM, 'r');
    static const char* const name[3] = {"Масло", "Антифриз", "АКПП"};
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
        s.text("name", name[i], 618, y, INK);
        if (peak[i]->max.ok) { char b[48]; snprintf(b, sizeof b, "пик на %lld-й мин", peak[i]->atMs / 60000 + 1); s.text("cap", b, 618, y + 31, DIM); }
        s.text("now", Str(now[i], 0, "°").s, 860, y + 18, DIM, 'r');
        s.text("max", Str(peak[i]->max, 0, "°").s, 992, y + 20, INK, 'r');
    }
}

inline void sprint(const App& a, long long ms, Scene& s) {
    const Value oil = a.t.get(kOil, ms);
    const bool ready = oil.ok && a.warm.state() == Warmup::kReady && !overheated(oil);
    const uint32_t c = ready ? READY : WARM;
    s.text("speed", Str(a.t.get(kSpeed, ms), 0).s, 225, 290, INK, 'c');
    s.text("name", "км/ч", 225, 338, DIM, 'c');
    s.text("head", "последний", 820, 118, DIM, 'r');
    s.text("head", "лучший", 975, 118, DIM, 'r');
    s.text("cap", "Замеры начинаются сами", 410, 422, DIM);
    s.mask("box", 76, 380, c);
    char b[72];
    snprintf(b, sizeof b, "Масло %s, %s", Str(oil, 0, "°").s, ready ? "можно" : "рано");
    s.text("box", b, 225, 424, c, 'c');
    const Sprint* const r[2] = {&a.s100, &a.s200};
    for (int i = 0; i < 2; ++i) {
        const int y = 202 + i * 110;
        s.text("run", i ? "100–200 км/ч" : "0–100 км/ч", 410, y + 6, INK);
        s.text("last", Str(r[i]->last, 1).s, 800, y + 10, INK, 'r');
        if (r[i]->last.ok) s.text("name", "с", 7, y + 10, DIM, 'a');
        s.text("best", Str(r[i]->best, 1).s, 957, y + 6, READY, 'r');
        if (r[i]->best.ok) s.text("head", "с", 7, y + 6, DIM, 'a');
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
    double end = 0;
    for (int i = 0; i < s.n; ++i) {
        const Item& t = s.it[i];
        const Rgb col = rgb(t.color);
        if (t.kind == Item::kText) {
            const Font f = p.font(t.font);
            ok = ok && f.ok() && f.has(t.s);
            const double x = t.align == 'a' ? end + t.x : t.x;
            f.draw(c, t.s, x, (int)t.y, col, t.align == 'a' ? 'l' : t.align);
            end = t.align == 'r' ? x : x + f.width(t.s) / (t.align == 'c' ? 2 : 1);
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
