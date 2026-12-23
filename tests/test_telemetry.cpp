#include "../core/telemetry.hpp"
#include "../core/trip.hpp"
#include "../core/tyres.hpp"
#include <math.h>
using namespace nbts;
static int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++bad; } } while (0)
static bool near(double a, double b, double e) { return fabs(a - b) <= e; }

int main() {
    double x;
    CHECK(number("{\"temperature\":{\"engine\":80,\"oil\":73}}", "oil", &x) && x == 73);
    CHECK(number("{\"temperatureExterior\":-11.5}", "temperatureExterior", &x) && x == -11.5);
    CHECK(!number("{\"oil\":null}", "oil", &x));
    CHECK(!number("{\"error\":400}", "oil", &x));

    {   // нет источника: нет значений; тишина CDS при живом источнике значение не портит
        Telemetry t;
        CHECK(!t.get(kOil, 0).ok);
        t.sourceAlive(0);
        t.onCds("engine.temperature", "{\"temperature\":{\"engine\":90,\"oil\":100}}");
        for (int s = 1; s <= 600; ++s) t.sourceAlive(s * 1000);
        CHECK(t.get(kOil, 600000).ok && t.get(kOil, 600000).v == 100);
        CHECK(!t.get(kOil, 606000).ok);          // источник замолчал
        t.sourceAlive(700000);
        CHECK(!t.get(kOil, 700000).ok);          // вернулся: старое масло не показываем
        CHECK(!t.onCds("no.such", "{}"));
    }
    {   // "нет данных" от машины
        Telemetry t;
        t.sourceAlive(0);
        t.onCds("sensors.battery", "{\"battery\":87}");
        CHECK(t.get(kBattery, 0).ok);
        t.onCds("sensors.battery", "{\"battery\":255}");
        CHECK(!t.get(kBattery, 0).ok);
        t.onCds("driving.gear", "{\"gear\":15}");
        CHECK(gearLetter(t.get(kGear, 0)) == '-');
        t.onCds("driving.gear", "{\"gear\":2}");
        CHECK(gearLetter(t.get(kGear, 0)) == 'R');
    }
    {   // ускорение и разрыв записи
        Telemetry t;
        for (int s = 0; s < 4; ++s) {
            char b[64];
            t.sourceAlive(s * 1000);
            snprintf(b, sizeof(b), "{\"speedActual\":%d}", 50 + s * 10);
            t.onCds("driving.speedActual", b);
            t.tick(s * 1000);
        }
        CHECK(near(t.get(kAccelLong, 3000).v, 10 / 3.6 / 9.80665, 0.001));
        t.sourceAlive(7500); t.tick(7500);
        CHECK(!t.get(kAccelLong, 7500).ok);
    }
    {   // прогрев: масло растёт на 0.5 градуса в секунду
        Warmup w;
        Value o;
        CHECK(w.update(o, 0) == Warmup::kNoData && !w.secondsLeft().ok);
        long long ms = 0;
        for (double v = 20; v <= 50; v += 0.5, ms += 1000) { o.set(v); w.update(o, ms); if (ms < 25000) CHECK(!w.secondsLeft().ok); }
        CHECK(w.state() == Warmup::kColdOil);
        CHECK(w.secondsLeft().ok && near(w.secondsLeft().v, 60, 3));
        o.set(60); CHECK(w.update(o, ms) == Warmup::kWarming);
        o.set(80); CHECK(w.update(o, ms) == Warmup::kReady && !w.secondsLeft().ok);
        o.set(76); CHECK(w.update(o, ms) == Warmup::kReady);
        o.set(74); CHECK(w.update(o, ms) == Warmup::kWarming);
        Warmup idle;   // масло не греется: прогноз не выдумываем
        o.set(40);
        for (int s = 0; s < 120; ++s) idle.update(o, s * 1000);
        CHECK(!idle.secondsLeft().ok);
    }
    {   // пики
        Peak p;
        Value v;
        p.update(v, 0); CHECK(!p.max.ok);
        v.set(-5); p.update(v, 1000); CHECK(p.max.ok && p.max.v == -5);
        v.set(110); p.update(v, 2000);
        v.set(90); p.update(v, 3000);
        p.update(Value(), 4000);
        CHECK(p.max.v == 110 && p.atMs == 2000);
        p.newTrip(); CHECK(!p.max.ok);
    }
    {   // разгон: ровно 20 км/ч в секунду, старт на 1300 мс, отсчёты каждые 200 мс
        Sprint a(0, 100), b(80, 120);
        int done = 0;
        for (int ms = 0; ms <= 9000; ms += 200) {
            const double v = ms < 1300 ? 0 : (ms - 1300) / 50.0;
            done += a.onSpeed(v, ms); b.onSpeed(v, ms);
        }
        CHECK(done == 1 && near(a.last.v, 5.0, 0.01) && near(b.last.v, 2.0, 0.01));
        Sprint c(0, 100);   // сброс газа отменяет замер
        for (int ms = 0; ms <= 9000; ms += 200) c.onSpeed(ms < 4000 ? ms / 50.0 : ms < 5000 ? 60 : 60 + (ms - 5000) / 50.0, ms);
        CHECK(!c.last.ok);
        Sprint d(0, 100);   // пропуск данных тоже
        d.onSpeed(0, 0); d.onSpeed(10, 500); d.onSpeed(20, 1000); d.onSpeed(110, 5000);
        CHECK(!d.last.ok && !d.running());
        Sprint e(0, 100);   // долго стояли: ожидание в замер не входит
        e.onSpeed(0, 0);
        for (int ms = 60000; ms <= 66000; ms += 200) e.onSpeed((ms - 60000) / 50.0 + 1, ms);
        CHECK(e.last.ok && near(e.last.v, 5.0, 0.06));
    }
    {   // шины
        Tyres t;
        CHECK(t.state(kFL) == Tyres::kNoData);
        t.onJson("{\"fl\":2.5,\"flt\":45,\"fr\":2.5,\"frt\":20,\"rl\":2.4,\"rlt\":20,\"rr\":2.4,\"rrt\":25}");
        CHECK(near(t.w[kFL].cold().v, 2.22, 0.01) && near(t.w[kFR].cold().v, 2.5, 0.001));
        CHECK(t.state(kFL) == Tyres::kUneven && t.state(kFR) == Tyres::kOk);   // одинаковые бары, но левое горячее
        CHECK(t.state(kRL) == Tyres::kOk && t.state(kRR) == Tyres::kOk);
        t.target[1] = 2.8;
        CHECK(t.state(kRL) == Tyres::kLow);
        t.onJson("{\"fl\":2.5}");
        CHECK(t.state(kFL) == Tyres::kOk && !t.w[kFL].cold().ok && t.state(kFR) == Tyres::kNoData);
    }
    {   // гистерезис
        Thermo o(70, 125);
        Value v;
        CHECK(o.update(v) == kUnknown);
        v.set(69); CHECK(o.update(v) == kCold);
        v.set(71); CHECK(o.update(v) == kCold);
        v.set(72); CHECK(o.update(v) == kNormal);
        v.set(69.9); CHECK(o.update(v) == kCold);
        v.set(126); CHECK(o.update(v) == kHot);
        v.set(124); CHECK(o.update(v) == kHot);
        v.set(122); CHECK(o.update(v) == kNormal);
    }
    printf(bad ? "%d failed\n" : "all passed\n", bad);
    return bad != 0;
}
