// Что показывают экраны. Проверяется список элементов, а не точки; вид сверяет tools/compare.py с утверждённым макетом.
#include "../core/screen.hpp"
#include "check.hpp"
using namespace nbts;

static const uint32_t kCold = 0x5DB7FF, kWarm = 0xFFB23E, kHot = 0xFF5340, kReady = 0x8FDC9A, kInk = 0xF3F1EC, kDim = 0xA09C95;
static Scene s;
static const Item* find(const char* t) { for (int i = 0; i < s.n; ++i) if (s.it[i].kind == Item::kText && !strcmp(s.it[i].s, t)) return &s.it[i]; return 0; }
static const Item* mask(const char* t) { for (int i = 0; i < s.n; ++i) if (s.it[i].kind == Item::kMask && !strcmp(s.it[i].s, t)) return &s.it[i]; return 0; }
static const Item& got(const Item* i) { static const Item none = Item(); return i ? *i : none; }
static int count(int kind) { int n = 0; for (int i = 0; i < s.n; ++i) n += s.it[i].kind == kind; return n; }
static int texts(const char* t) { int n = 0; for (int i = 0; i < s.n; ++i) n += s.it[i].kind == Item::kText && !strcmp(s.it[i].s, t); return n; }

static bool fmt(double v, int d, const char* want) { Value x; x.set(v); char b[24]; format(x, d, b, sizeof b); return !strcmp(b, want); }

static void temp(App& a, int oil, int coolant, long long ms) {
    char b[80];
    snprintf(b, sizeof b, "{\"temperature\":{\"engine\":%d,\"oil\":%d}}", coolant, oil);
    a.feed("engine.temperature", b, ms);
}
static void show(const App& a, long long ms, int page) { buildScene(a, ms, page, s); }

static void formats() {
    CHECK(fmt(2.2, 1, "2,2") && fmt(49, 0, "49") && fmt(-5.6, 0, "−6") && fmt(6.5, 0, "7") && fmt(-6.5, 0, "−7"));
    CHECK(fmt(-0.4, 0, "0"));   // не "−0"
    char b[24];
    format(Value(), 0, b, sizeof b);
    CHECK(!strcmp(b, "--"));
}

static void noData() {
    App a;
    show(a, 0, 0);
    CHECK(find("Нет данных") && got(find("Нет данных")).color == kDim);
    CHECK(texts("--") >= 10);                // 4 шины, масло дважды, ОЖ, АКПП, АКБ, пик, улица
    CHECK(count(Item::kPill) == 0);          // шкала пустая, а не на нуле
    CHECK(!find("Двигатель прогрет") && mask("engine") && got(mask("engine")).color == kDim);
    CHECK(!mask("wheel0") && !mask("wheel3"));
    CHECK(find("антифриз") && find("АКПП") && find("На улице") && texts("бар") == 4);   // подписи рисует плагин
    show(a, 0, 1); CHECK(s.n > 0 && count(Item::kLine) == 0);
    show(a, 0, 2); CHECK(texts("--") == 5 && !find("с") && find("0–100 км/ч") && find("100–200 км/ч"));
}

static void warmup() {
    App a;
    long long ms = 0;
    for (int i = 0; i <= 60; ++i, ms += 1000) { temp(a, 20 + i / 2, 60, ms); a.second(ms); }
    show(a, ms - 1000, 0);
    CHECK(find("Двигатель холодный") && got(find("Двигатель холодный")).color == kCold);
    char want[80];   // минуты с округлением вверх
    snprintf(want, sizeof want, "Не нагружать: ещё %d мин", (int)ceil(a.warm.secondsLeft().v / 60));
    CHECK(a.warm.secondsLeft().v > 240 && a.warm.secondsLeft().v < 420 && find(want));
    CHECK(texts("50°") == 3 && got(mask("engine")).color == kCold);
    CHECK(count(Item::kPill) == 1);
    temp(a, 70, 90, ms); a.second(ms); show(a, ms, 0);
    CHECK(find("Почти прогрет") && got(find("Почти прогрет")).color == kWarm);
    temp(a, 95, 95, ms += 1000); a.second(ms); show(a, ms, 0);
    CHECK(find("Двигатель прогрет") && find("Можно полную нагрузку"));
    // прогретое масло: двигатель и коробка на схеме зелёные, с числами вместе
    CHECK(got(mask("engine")).color == kReady && got(mask("gearbox")).color == kReady && got(find("95°")).color == kReady);
    bool green = false, red = false;
    for (int i = 0; i < s.n; ++i) if (s.it[i].kind == Item::kPill) green = s.it[i].color == kReady;
    CHECK(green);
    temp(a, 135, 100, ms += 1000); a.second(ms); show(a, ms, 0);
    for (int i = 0; i < s.n; ++i) if (s.it[i].kind == Item::kPill) red = s.it[i].color == kHot;
    CHECK(red && got(mask("engine")).color == kHot && got(mask("gearbox")).color != kReady);
    CHECK(!find("Можно полную нагрузку"));     // перегрев: разрешать нагрузку нельзя
    CHECK(find("Масло перегрето"));
    // коробка перегрета сама по себе: красная, хотя масло двигателя в норме; холодная до прогрева двигателя: синяя
    temp(a, 95, 95, ms += 1000); a.feed("nbts.atf", "{\"atf\":125}", ms); a.second(ms); show(a, ms, 0);
    CHECK(got(mask("gearbox")).color == kHot && got(mask("engine")).color == kReady);
    App b;
    temp(b, 30, 40, 0); b.feed("nbts.atf", "{\"atf\":25}", 0); b.second(0); show(b, 0, 0);
    CHECK(got(mask("gearbox")).color == kCold);
}

static void tyres() {
    App a;
    a.feed("nbts.tyres", "{\"fl\":2.4,\"flt\":20,\"fr\":2.4,\"frt\":21,\"rl\":2.6,\"rlt\":20,\"rr\":2.3,\"rrt\":20}", 0);
    show(a, 0, 0);
    CHECK(find("2,3") && got(find("2,3")).color == kWarm && find("ниже пары"));
    CHECK(mask("wheel3") && got(mask("wheel3")).color == kWarm && !mask("wheel0") && !mask("wheel1") && !mask("wheel2"));
    CHECK(got(find("2,6")).color == kInk && find("21°"));
    // подпись стоит у своего колеса: перед слева на схеме, левый борт внизу
    CHECK(got(find("2,4")).x < 300 && got(find("2,6")).x > 380 && got(find("2,6")).y > 400 && got(find("2,3")).x > 380 && got(find("2,3")).y < 200);
    a.tyres.target[0] = 3; show(a, 0, 0);
    CHECK(find("низкое") && mask("wheel0") && got(mask("wheel0")).color == kHot);
    // источник замолчал: старые давления не показываем
    show(a, 6000, 0);
    CHECK(!find("2,3") && !mask("wheel3") && !mask("wheel0"));
    temp(a, 50, 50, 20000); show(a, 20000, 0);   // вернулся, но шин ещё нет
    CHECK(!find("2,3") && !mask("wheel0"));
}

static void changes() {
    App a;
    temp(a, 50, 60, 0); a.second(0);
    show(a, 0, 0);
    const Scene first = s;
    a.t.sourceAlive(3000); show(a, 3000, 0);
    CHECK(s.same(first));                      // ничего не изменилось: перерисовки не будет
    temp(a, 51, 60, 4000); a.second(4000); show(a, 4000, 0);
    CHECK(!s.same(first));
    show(a, 0, 1); CHECK(!s.same(first));
}

static void peaksAndGraph() {
    App a;
    for (int i = 0; i < 200; ++i) { temp(a, i == 130 ? 111 : 90, 95, i * 1000LL); a.second(i * 1000LL); }
    show(a, 199000, 1);
    CHECK(find("111°") && find("пик на 3-й мин") && find("пик на 1-й мин"));
    CHECK(count(Item::kLine) == 2 * 39);       // точка раз в 5 секунд
    for (int i = 0; i < s.n; ++i) if (s.it[i].kind == Item::kLine) CHECK(s.it[i].x >= 120 && s.it[i].w <= 566 && s.it[i].y >= 80 && s.it[i].h <= 425);
    for (int i = 200; i < 3000; ++i) { temp(a, i % 7 ? 90 : -40, i % 5 ? 95 : 159, i * 1000LL); a.second(i * 1000LL); }
    show(a, 2999000, 1);
    CHECK(count(Item::kLine) == 240 && s.n < Scene::kMax);
    for (int i = 0; i < s.n; ++i) if (s.it[i].kind == Item::kLine) CHECK(s.it[i].y >= 80 && s.it[i].h <= 425 && s.it[i].h >= 80 && s.it[i].y <= 425);
}

static void sprint() {
    App a;
    char b[40];
    temp(a, 90, 90, 0);
    for (int i = 0; i <= 55; ++i) { snprintf(b, sizeof b, "{\"speedActual\":%d}", i * 4); a.feed("driving.speedActual", b, i * 200); }
    a.second(11000); show(a, 11000, 2);
    CHECK(find("220") && texts("5,0") == 4 && texts("с") == 4);   // 0-100 и 100-200, последний и лучший
    CHECK(find("Масло 90°, можно") && got(find("Масло 90°, можно")).color == kReady);
    App c;
    temp(c, 40, 90, 0); c.second(0); show(c, 0, 2);
    CHECK(find("Масло 40°, рано") && got(find("Масло 40°, рано")).color == kWarm);
    App h;
    temp(h, 140, 90, 0); h.second(0); show(h, 0, 2);
    CHECK(!find("Масло 140°, можно") && find("Масло 140°, рано"));
}

int main() {
    formats(); noData(); warmup(); tyres(); changes(); peaksAndGraph(); sprint();
    printf(bad ? "%d failed\n" : "screen: all passed\n", bad);
    return bad != 0;
}
