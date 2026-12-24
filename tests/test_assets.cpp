// Настоящие ресурсы: для любого состояния машины хватает букв и картинок, текст не вылезает за экран и на соседей.
#include "../core/file.hpp"
#include "../core/screen.hpp"
#include "check.hpp"
using namespace nbts;

static Canvas c;
static Scene s;
static Pack p;

struct Box { double l, r; };
static Box box(int i) {   // где окажется надпись; align 'a': сразу после предыдущей
    const Item& t = s.it[i];
    const double w = p.font(t.font).width(t.s), l = t.align == 'a' ? box(i - 1).r + t.x : t.align == 'l' ? t.x : t.align == 'r' ? t.x - w : t.x - w / 2;
    const Box b = {l, l + w};
    return b;
}
static void frames(const App& a, long long ms) {
    for (int page = 0; page < kPages; ++page) {
        buildScene(a, ms, page, s);
        CHECK(drawScene(p, s, c));
        for (int i = 0; i < s.n; ++i) if (s.it[i].kind == Item::kText) {
            const Item& t = s.it[i];
            const Box b = box(i);
            // справа посередине кнопка OPT; на странице 0 схема не заходит на панель
            const double max = page == 0 && b.l < 630 ? 630 : t.y > 235 && t.y < 320 ? 1004 : kViewX + kViewW - 8;
            if (b.l < kViewX + 4 || b.r > max || t.y > kViewY + kViewH - 6) { printf("page %d: '%s' %.0f..%.0f\n", page, t.s, b.l, b.r); CHECK(!"text fits"); }
            for (int k = 0; k < i; ++k) if (s.it[k].kind == Item::kText && fabs(s.it[k].y - t.y) < 14) {
                const Box u = box(k);
                if (b.l < u.r + 3 && u.l < b.r + 3) { printf("page %d: '%s' %.0f..%.0f on '%s' %.0f..%.0f\n", page, t.s, b.l, b.r, s.it[k].s, u.l, u.r); CHECK(!"texts apart"); }
            }
        }
    }
}

int main(int argc, char** argv) {
    size_t n = 0;
    uint8_t* b = argc > 1 ? readFile(argv[1], &n) : 0;
    CHECK(b && p.open(b, n));
    if (bad) return 1;
    CHECK(!drawScene(Pack(), s, c));
    {   // надпись 'a' нарисована вплотную за предыдущей, как бы та ни была выровнена: по самой картинке
        static Canvas whole;
        for (const char* al = "lcr"; *al; ++al) {
            s.clear(0); s.text("press", "8888", 500, 200, 0xFFFFFF, *al);
            CHECK(drawScene(p, s, whole));
            const double w = p.font("press").width("8888"), half = w / 2;
            s.clear(0); s.text("press", "88", *al == 'l' ? 500 : *al == 'c' ? 500 - half / 2 : 500 - half, 200, 0xFFFFFF, *al); s.text("press", "88", 0, 200, 0xFFFFFF, 'a');
            CHECK(drawScene(p, s, c) && !memcmp(c.px, whole.px, sizeof c.px));
        }
    }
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
    CHECK(kViewW == 945 && kViewH == 412);   // измерено сеткой в эмуляторе 24.12.2026
    free(b);
    printf(bad ? "%d failed\n" : "assets: all passed\n", bad);
    return bad != 0;
}
