#include "../core/telemetry.hpp"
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
        t.fuelScale = 1.1;
        t.sourceAlive(700000);
        CHECK(t.fuelScale == 1.1);               // калибровка не сбрасывается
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
    {   // расход через переполнение счётчика, ускорение, разрыв
        Telemetry t;
        long c = 65000;
        for (int s = 0; s < 8; ++s) {
            char b[64];
            t.sourceAlive(s * 1000);
            snprintf(b, sizeof(b), "{\"consumption\":%ld}", c);
            t.onCds("engine.consumption", b);
            snprintf(b, sizeof(b), "{\"speedActual\":%d}", 50 + s * 10);
            t.onCds("driving.speedActual", b);
            t.tick(s * 1000);
            c = (c + 1000) % 65536;
        }
        CHECK(near(t.get(kFuelRate, 7000).v, 3.6, 0.001));
        CHECK(near(t.get(kFuelPer100, 7000).v, 3.0, 0.001));       // 3.6 л/ч при 120 км/ч
        CHECK(near(t.get(kAccelLong, 7000).v, 10 / 3.6 / 9.80665, 0.001));
        t.onCds("driving.speedActual", "{\"speedActual\":0}");
        t.sourceAlive(8000); t.tick(8000);
        CHECK(!t.get(kFuelPer100, 8000).ok && t.get(kFuelRate, 8000).ok);
        t.sourceAlive(12500); t.tick(12500);
        CHECK(!t.get(kFuelRate, 12500).ok);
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
