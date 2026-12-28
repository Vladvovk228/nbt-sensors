#include "../core/telemetry.hpp"
#include "../core/trip.hpp"
#include "../core/tyres.hpp"
#include "../core/tyre_memory.hpp"
#include "../core/gearbox.hpp"
#include "../core/records.hpp"
#include "../core/app.hpp"
#include "../native/shared.hpp"
#include "check.hpp"
using namespace nbts;
static bool near(double a, double b, double e) { return fabs(a - b) <= e; }

int main() {
    double x;
    CHECK(number("{\"temperature\":{\"engine\":80,\"oil\":73}}", "oil", &x) && x == 73);
    CHECK(number("{\"temperatureExterior\":-11.5}", "temperatureExterior", &x) && x == -11.5);
    CHECK(number("{\"oil\": 7,\"x\":1}", "oil", &x) && x == 7);
    CHECK(number("{\"a\":1.25e2}", "a", &x) && x == 125 && number("{\"a\":5E-1}", "a", &x) && x == 0.5);
    CHECK(!number("{\"a\":-}", "a", &x) && !number("{\"a\":.}", "a", &x) && !number("{\"a\":", "a", &x));
    {   // язык iDrive может менять десятичный знак в libc; на разбор это влиять не должно
        const char* e;
        CHECK(near(parseNumber("11.5,", &e), 11.5, 1e-12) && *e == ',');
    }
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
        // настоящий прогрев 535i, 3.5 градуса на улице: секунда, градусы масла. Машина отдаёт целые числа
        static const int real[][2] = {{0, 13}, {51, 20}, {121, 30}, {217, 40}, {314, 50}, {412, 60}, {527, 70}, {781, 80}};
        int up = 0, minutes = 99;
        for (int s = 0, k = 0; s < 781; ++s, ms += 1000) {
            while (s >= real[k + 1][0]) ++k;
            o.set(floor(real[k][1] + (real[k + 1][1] - real[k][1]) * double(s - real[k][0]) / (real[k + 1][0] - real[k][0])));
            w.update(o, ms);
            if (s < 25) CHECK(!w.secondsLeft().ok);
            if (s < 60) continue;
            const Value left = w.secondsLeft();
            CHECK(left.ok && left.v > 781 - s - 30 && left.v < 781 - s + 150);   // обещать меньше, чем на деле, нельзя
            const int m = (int)ceil(left.v / 60);
            up += m > minutes; minutes = m;
            if (s == 200) CHECK(w.state() == Warmup::kColdOil);
            if (s == 700) CHECK(w.state() == Warmup::kWarming);
        }
        CHECK(up <= 2);   // минуты на экране не прыгают туда-сюда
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
    {   // шины из памяти iDrive: температура число - 40, давление число / 10
        TyreMap m;
        CHECK(m.parse("9900d30 97918d0 4e 56 0123\n") && m.pointer == 0x9900d30 && m.type == 0x97918d0 && m.temp == 0x4e && m.bar == 0x56);
        uint8_t o[0x60] = {0xd0, 0x18, 0x79, 0x09};
        static const int raw[8] = {60, 61, 62, 63, 24, 23, 25, 6};
        for (int i = 0; i < 8; ++i) { o[0x4e + 2 * i] = raw[i]; o[0x4f + 2 * i] = 0; }
        Tyres t;
        CHECK(m.read(o, sizeof o, t) && near(t.w[kFL].temp.v, 20, 1e-9) && near(t.w[kRR].temp.v, 23, 1e-9) && near(t.w[kFR].bar.v, 2.3, 1e-9) && near(t.w[kRR].bar.v, 0.6, 1e-9));
        CHECK(m.parse("9900d30 97918d0 4e 56 1032") && m.read(o, sizeof o, t) && near(t.w[kFL].bar.v, 2.3, 1e-9) && near(t.w[kFR].bar.v, 2.4, 1e-9));
        o[0x56] = 0xfe; o[0x57] = 0xff; o[0x4e] = 0xff; o[0x4f] = 0xff;      // нет данных об одном колесе
        CHECK(m.read(o, sizeof o, t) && !t.w[kFR].bar.ok && !t.w[kFR].temp.ok && t.w[kFL].bar.ok);
        o[0x58] = 0; o[0x59] = 9;                                          // 230 бар: это не давление, всему объекту не верим
        CHECK(!m.read(o, sizeof o, t) && !t.w[kFL].bar.ok && !t.w[kRR].temp.ok);
        o[0x58] = 23; o[0x59] = 0; o[0] = 0;                               // не тот объект
        CHECK(!m.read(o, sizeof o, t) && !t.w[kFL].bar.ok);
        o[0] = 0xd0; CHECK(!m.read(o, 0x50, t));
        static const char* const junk[] = {"", "9900d30", "0 97918d0 4e 56 0123", "9900d30 97918d0 4e 56 0122", "9900d30 97918d0 4e 56 012", "9900d30 97918d0 4e fff 0123", "zz 1 2 3 0123"};
        for (size_t i = 0; i < sizeof junk / sizeof *junk; ++i) CHECK(!m.parse(junk[i]));
    }
    {   // коробка: настройка, вопрос, ответ
        GearboxQuery q;
        CHECK(q.parse("169.254.12.34 6801 da12 0 2 100 -48\n") && !strcmp(q.ip, "169.254.12.34") && q.port == 6801 && q.did == 0xda12);
        uint8_t ask[11];
        q.question(ask);
        static const uint8_t want[11] = {0, 0, 0, 5, 0, 1, 0xf4, 0x18, 0x22, 0xda, 0x12};   // 0x22: только прочитать
        CHECK(!memcmp(ask, want, 11));
        double c = 0;
        static const uint8_t yes[] = {0, 0, 0, 7, 0, 1, 0x18, 0xf4, 0x62, 0xda, 0x12, 0, 0x60};
        static const uint8_t echo[] = {0, 0, 0, 5, 0, 2, 0xf4, 0x18, 0x22, 0xda, 0x12};
        static const uint8_t wait[] = {0, 0, 0, 5, 0, 1, 0x18, 0xf4, 0x7f, 0x22, 0x78};
        static const uint8_t no[] = {0, 0, 0, 5, 0, 1, 0x18, 0xf4, 0x7f, 0x22, 0x31};
        static const uint8_t other[] = {0, 0, 0, 7, 0, 1, 0x12, 0xf4, 0x62, 0xda, 0x12, 0, 0x60};
        static const uint8_t ping[] = {0, 0, 0, 0, 0, 0x12}, busy[] = {0, 0, 0, 2, 0, 0x43, 0xf4, 0x18}, mad[] = {0x7f, 0, 0, 5, 0, 1, 0};
        CHECK(q.answer(yes, sizeof yes, &c) == GearboxQuery::kValue && c == 48);
        for (size_t n = 0; n < sizeof yes; ++n) CHECK(q.answer(yes, n, &c) == GearboxQuery::kMore);
        CHECK(q.answer(echo, sizeof echo, &c) == GearboxQuery::kSkip && q.answer(wait, sizeof wait, &c) == GearboxQuery::kSkip && q.answer(other, sizeof other, &c) == GearboxQuery::kSkip);
        CHECK(q.answer(no, sizeof no, &c) == GearboxQuery::kRefused && q.answer(busy, sizeof busy, &c) == GearboxQuery::kNo && q.answer(mad, sizeof mad, &c) == GearboxQuery::kNo);
        CHECK(q.answer(ping, sizeof ping, &c) == GearboxQuery::kPing);
        CHECK(GearboxQuery::frame(yes) == 13 && GearboxQuery::frame(ping) == 6);
        static const uint8_t cold[] = {0, 0, 0, 7, 0, 1, 0x18, 0xf4, 0x62, 0xda, 0x12, 0xff, 0xff};
        CHECK(q.answer(cold, sizeof cold, &c) == GearboxQuery::kRefused);        // такой температуры не бывает
        static const char* const junk[] = {"", "1.2.3 6801 da12 0 2 100 -48", "1.2.3.4 0 da12 0 2 100 -48", "1.2.3.4 6801 da12 0 3 100 -48", "1.2.3.4 6801 da12 99 2 100 -48", "1.2.3.4 6801 da12 0 2 100"};
        for (size_t i = 0; i < sizeof junk / sizeof *junk; ++i) CHECK(!q.parse(junk[i]) && !q.did);
        App a;                                                             // коробка не продлевает жизнь остальным числам
        a.feed("engine.temperature", "{\"temperature\":{\"engine\":80,\"oil\":81}}", 0);
        a.gearbox(true, 48); CHECK(a.t.get(kAtf, 100).v == 48 && !a.t.get(kOil, 60000).ok);
        a.gearbox(false, 0); CHECK(!a.t.get(kAtf, 100).ok);
    }
    {   // салон; крайние значения датчика означают "нет данных"
        App a;
        a.feed("sensors.temperatureInterior", "{\"temperatureInterior\":22.5}", 0);
        CHECK(a.t.get(kInside, 100).ok && a.t.get(kInside, 100).v == 22.5 && !a.t.get(kOutside, 100).ok);
        a.feed("sensors.temperatureInterior", "{\"temperatureInterior\":87.5}", 200); CHECK(!a.t.get(kInside, 300).ok);
        a.feed("sensors.temperatureInterior", "{\"temperatureInterior\":-18.0}", 400); CHECK(a.t.get(kInside, 500).v == -18);
        a.feed("sensors.temperatureInterior", "{\"temperatureInterior\":-40.0}", 600); CHECK(!a.t.get(kInside, 700).ok);
        bool asked = false;
        for (int i = 0; i < kProperties; ++i) asked = asked || !strcmp(propertyName(i), "sensors.temperatureInterior");
        CHECK(asked && !propertyName(kProperties));
    }
    {   // у каждого показателя своё имя
        for (int i = 0; i < kIdCount; ++i) for (int j = 0; j <= i; ++j) CHECK(idName(i) && (i == j || strcmp(idName(i), idName(j))));
        CHECK(!strcmp(idName(kInside), "inside") && !strcmp(idName(kRange), "range") && !strcmp(idName(kAccelLong), "g_long"));
    }
    {   // двигатель работал недавно: только тогда спрашиваем коробку
        App a;
        a.second(0); CHECK(!a.engineRecently(1000));
        a.feed("engine.RPMSpeed", "{\"RPMSpeed\":0}", 1000); a.feed("driving.speedActual", "{\"speedActual\":5}", 1000); a.second(1000);
        CHECK(!a.engineRecently(2000));                                    // катится с заглушенным: обороты важнее скорости
        a.feed("engine.RPMSpeed", "{\"RPMSpeed\":720}", 3000); a.second(3000);
        CHECK(a.engineRecently(3000));
        a.feed("engine.RPMSpeed", "{\"RPMSpeed\":0}", 4000); a.second(4000);
        CHECK(a.engineRecently(100000) && !a.engineRecently(3000 + 121000));   // старт-стоп на светофоре не мешает
        App b;                                                             // машина оборотов не отдаёт: судим по скорости
        b.feed("engine.RPMSpeed", "{\"RPMSpeed\":65535}", 0); b.feed("driving.speedActual", "{\"speedActual\":5}", 0); b.second(0);
        CHECK(b.engineRecently(1000));
    }
    {   // соседи по сети из таблицы системы: берём все адреса 169.254, кроме своего, без повторов
        uint8_t t[200];
        memset(t, 0xEE, sizeof t);
        static const uint8_t who[5][4] = {{169, 254, 12, 34}, {169, 254, 199, 99}, {10, 0, 0, 1}, {169, 254, 12, 34}, {169, 254, 77, 5}};
        for (int i = 0; i < 5; ++i) { uint8_t* a = t + 7 + i * 33; memset(a, 0, 16); a[0] = 16; a[1] = 2; memcpy(a + 4, who[i], 4); }
        uint8_t ip[4][4];
        CHECK(neighbours(t, sizeof t, 169, 254, ip, 4) == 2 && !memcmp(ip[0], who[0], 4) && !memcmp(ip[1], who[4], 4));
        CHECK(neighbours(t, sizeof t, 169, 254, ip, 1) == 1 && neighbours(t, 20, 169, 254, ip, 4) == 0 && neighbours(t, 0, 169, 254, ip, 4) == 0);
        CHECK(neighbours(t, 7 + 16, 169, 254, ip, 4) == 1);
    }
    {   // рекорды переживают выключение
        App a, b;
        char t[64];
        CHECK(!saveRecords(a, t, sizeof t));                 // сохранять нечего
        a.s100.best.set(5.68); CHECK(saveRecords(a, t, sizeof t) && !strcmp(t, "5.68 0\n"));
        a.s200.best.set(14.4); CHECK(saveRecords(a, t, sizeof t) && !strcmp(t, "5.68 14.40\n"));
        CHECK(loadRecords(t, b) && near(b.s100.best.v, 5.68, 1e-9) && near(b.s200.best.v, 14.4, 1e-9) && !b.s100.last.ok);
        App c;
        CHECK(loadRecords("5.68 0\n", c) && c.s100.best.ok && !c.s200.best.ok);
        static const char* const junk[] = {"", "x", "5.68", "0 0\n", "0.30 -4\n", "999 999\n"};
        for (size_t i = 0; i < sizeof junk / sizeof *junk; ++i) { App d; CHECK(!loadRecords(junk[i], d) && !d.s100.best.ok && !d.s200.best.ok); }
        // новый результат хуже: рекорд прежний
        for (int i = 0; i <= 22; ++i) { char j[40]; snprintf(j, sizeof j, "{\"speedActual\":%d}", i * 5); b.feed("driving.speedActual", j, i * 500); }
        CHECK(b.s100.last.ok && b.s100.last.v > 9 && near(b.s100.best.v, 5.68, 1e-9));
    }
    printf(bad ? "%d failed\n" : "telemetry: all passed\n", bad);
    return bad != 0;
}
