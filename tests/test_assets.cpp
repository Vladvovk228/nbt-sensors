// Настоящие ресурсы: для любого состояния машины хватает букв и картинок, текст не вылезает за экран и на соседей.
#include "../core/file.hpp"
#include "../core/screen.hpp"
#include "check.hpp"
using namespace nbts;

static Canvas c;
static Scene s;
static Pack p;

static void frames(const App& a, long long ms) {
    for (int page = 0; page < kPages; ++page) {
        buildScene(a, ms, page, s);
        CHECK(drawScene(p, s, c));
        for (int i = 0; i < s.n; ++i) if (s.it[i].kind == Item::kText) {
            const Item& t = s.it[i];
            const double w = p.font(t.font).width(t.s), l = t.align == 'l' ? t.x : t.align == 'r' ? t.x - w : t.x - w / 2;
            // свободное место: страница 0 делится схемой и панелью, на странице 1 подпись пика не доходит до чисел
            const double max = page == 0 && t.x < 630 ? 628 : page == 1 && t.align == 'l' ? 790 : t.y > 235 && t.y < 320 ? 1004 : kViewX + kViewW - 8;   // справа посередине кнопка OPT
            for (int k = 0; k < i; ++k) if (s.it[k].kind == Item::kText && fabs(s.it[k].y - t.y) < 14) {
                const Item& u = s.it[k];
                const double uw = p.font(u.font).width(u.s), ul = u.align == 'l' ? u.x : u.align == 'r' ? u.x - uw : u.x - uw / 2;
                if (l < ul + uw + 2 && ul < l + w + 2) { printf("page %d: '%s' on '%s'\n", page, t.s, u.s); CHECK(!"texts apart"); }
            }
            if (l < kViewX + 4 || l + w > max) { printf("page %d: '%s' %.0f..%.0f\n", page, t.s, l, l + w); CHECK(!"text fits"); }
        }
    }
}

int main(int argc, char** argv) {
    size_t n = 0;
    uint8_t* b = argc > 1 ? readFile(argv[1], &n) : 0;
    CHECK(b && p.open(b, n));
    if (bad) return 1;
    CHECK(!drawScene(Pack(), s, c));
    { App a; frames(a, 0); }
    static const int oils[] = {-40, -5, 45, 70, 99, 129, 135, 199};
    for (size_t i = 0; i < sizeof oils / sizeof *oils; ++i) {
        App a;
        char t[160];
        a.tyres.target[0] = 2.4;
        long long ms = 0;
        for (int k = 0; k < 90; ++k, ms += 1000) {
            snprintf(t, sizeof t, "{\"temperature\":{\"engine\":%d,\"oil\":%d}}", oils[i] / 2 - 10, oils[i] - (90 - k) / 9);
            a.feed("engine.temperature", t, ms);
            snprintf(t, sizeof t, "{\"speedActual\":%d}", k * 5); a.feed("driving.speedActual", t, ms);
            a.feed("driving.gear", "{\"gear\":5}", ms);
            a.feed("nbts.atf", oils[i] < 0 ? "{\"atf\":-30}" : "{\"atf\":128}", ms);
            a.feed("sensors.battery", "{\"battery\":100}", ms);
            a.feed("sensors.fuel", "{\"fuel\":{\"range\":1299,\"tanklevel\":70}}", ms);
            a.feed("sensors.temperatureExterior", i & 1 ? "{\"temperatureExterior\":-28.5}" : "{\"temperatureExterior\":41}", ms);
            a.feed("nbts.tyres", i & 1 ? "{\"fl\":1.0,\"flt\":-20,\"fr\":2.6,\"frt\":105,\"rl\":2.6,\"rlt\":-20,\"rr\":2.0,\"rrt\":-20}" : "{\"fl\":2.6,\"fr\":0.0,\"rl\":5.9,\"rlt\":100,\"rr\":2.0,\"rrt\":100}", ms);
            a.second(ms);
        }
        frames(a, ms - 1000);
        a.t.sourceAlive(ms + 200 * 60000LL); a.oil.atMs = a.coolant.atMs = 998 * 60000LL;
        frames(a, ms + 200 * 60000LL);
    }
    // соседние надписи и числа одной строки не налезают друг на друга даже при самых длинных значениях
    CHECK(kViewW == 945 && kViewH == 412);   // измерено сеткой в эмуляторе 24.12.2026
    free(b);
    printf(bad ? "%d failed\n" : "assets: all passed\n", bad);
    return bad != 0;
}
