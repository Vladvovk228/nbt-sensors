// Проигрывает запись из машины (tools/record.cmd) через то же ядро, что пойдёт в программу для NBT.
//   replay <файл>                 таблица, строка в секунду
//   replay <файл> --json <сек>    состояние экрана на этой секунде, для макета (design/)
// Формат записи: "@ <секунда>", затем строки "<имя> <json>".
#include "../core/telemetry.hpp"
#include "../core/trip.hpp"
#include "../core/tyres.hpp"

using namespace nbts;

struct App {
    Telemetry t;
    Tyres tyres;
    Warmup warm;
    Peak oil, coolant, atf;
    Sprint s100, s80;
    enum { kHist = 121, kHistStep = 5000 };   // 10 минут
    double ho[kHist], hc[kHist];
    int nh;
    long long lastH;
    App() : s100(0, 100), s80(80, 120), nh(0), lastH(-kHistStep) {}

    bool feed(const char* name, const char* json, long long ms) {
        t.sourceAlive(ms);
        if (!strcmp(name, "nbts.tyres")) { tyres.onJson(json); return true; }
        const bool known = t.onCds(name, json);
        if (!strcmp(name, "driving.speedActual")) {
            const Value v = t.get(kSpeed, ms);
            if (v.ok) { s100.onSpeed(v.v, ms); s80.onSpeed(v.v, ms); }
            else { s100.sourceLost(); s80.sourceLost(); }
        }
        return known;
    }
    void second(long long ms) {
        t.tick(ms);
        const Value o = t.get(kOil, ms), c = t.get(kCoolant, ms);
        warm.update(o, ms);
        oil.update(o, ms); coolant.update(c, ms); atf.update(t.get(kAtf, ms), ms);
        if (o.ok && c.ok && ms - lastH >= kHistStep) {
            if (nh == kHist) {
                memmove(ho, ho + 1, sizeof(ho[0]) * (kHist - 1));
                memmove(hc, hc + 1, sizeof(hc[0]) * (kHist - 1));
                --nh;
            }
            ho[nh] = o.v; hc[nh++] = c.v; lastH = ms;
        }
    }
};

static void jv(const char* k, const Value& v) {
    if (v.ok) printf("\"%s\":%.2f,", k, v.v); else printf("\"%s\":null,", k);
}
static void jp(const char* k, const Peak& p) {
    printf("\"%s\":{", k); jv("v", p.max); printf("\"at\":%lld},", p.atMs / 1000);
}

static void json(const App& a, long long ms) {
    printf("{\"sec\":%lld,\"gearLetter\":\"%c\",", ms / 1000, gearLetter(a.t.get(kGear, ms)));
    for (int i = 0; i < kIdCount; ++i) jv(idName(i), a.t.get(i, ms));
    jv("warmLeft", a.warm.secondsLeft());
    printf("\"warm\":%d,", (int)a.warm.state());
    jp("peakOil", a.oil); jp("peakCoolant", a.coolant); jp("peakAtf", a.atf);
    jv("s100", a.s100.last); jv("s100best", a.s100.best); jv("s80", a.s80.last); jv("s80best", a.s80.best);
    printf("\"tyres\":[");
    for (int i = 0; i < kWheels; ++i) {
        printf("%s{", i ? "," : "");
        jv("bar", a.tyres.w[i].bar); jv("temp", a.tyres.w[i].temp); jv("cold", a.tyres.w[i].cold());
        printf("\"state\":%d}", (int)a.tyres.state(i));
    }
    printf("],\"hist\":[");
    for (int i = 0; i < a.nh; ++i) printf("%s[%.0f,%.0f]", i ? "," : "", a.ho[i], a.hc[i]);
    printf("]}\n");
}

static void row(const App& a, long long ms) {
    static const char* const w[] = {"-", "cold", "warming", "READY"};
    printf("%6lld  %c", ms / 1000, gearLetter(a.t.get(kGear, ms)));
    for (int i = 0; i < kIdCount; ++i) {
        if (i == kGear) continue;
        const Value v = a.t.get(i, ms);
        if (v.ok) printf(" %7.*f", i == kAccelLong ? 2 : 1, v.v); else printf(" %7s", "--");
    }
    printf("  %s", w[a.warm.state()]);
    const Value l = a.warm.secondsLeft();
    if (l.ok) printf(" ~%.0fs", l.v);
    printf("\n");
}

int main(int argc, char** argv) {
    const bool js = argc == 4 && !strcmp(argv[2], "--json");
    if (argc != 2 && !js) { fprintf(stderr, "usage: replay <file> [--json <sec>]\n"); return 2; }
    const long long stop = js ? atoll(argv[3]) * 1000 : -1;
    FILE* f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }
    App a;
    if (!js) {
        printf("%6s  G", "sec");
        for (int i = 0; i < kIdCount; ++i) if (i != kGear) printf(" %7s", idName(i));
        printf("  oil warm-up\n");
    }
    char line[512];
    long long ms = -1, shown = -1;
    double sec;
    int unknown = 0;
    bool more = true;
    while (more) {
        more = fgets(line, sizeof(line), f) != 0;
        if (more) line[strcspn(line, "\r\n")] = 0;
        if (!more || sscanf(line, "@ %lf", &sec) == 1) {
            if (ms >= 0 && ms / 1000 != shown) {   // кадр собран
                shown = ms / 1000;
                a.second(ms);
                if (!js) row(a, ms);
                else if (ms >= stop) { json(a, ms); fclose(f); return 0; }
            }
            ms = (long long)(sec * 1000 + 0.5);
            continue;
        }
        char* sp = strchr(line, ' ');
        if (!sp || ms < 0) continue;
        *sp = 0;
        if (!a.feed(line, sp + 1, ms)) ++unknown;
    }
    fclose(f);
    if (js) { fprintf(stderr, "no such second in the recording\n"); return 1; }
    if (a.s100.best.ok) printf("0-100: %.1f s\n", a.s100.best.v);
    if (a.s80.best.ok) printf("80-120: %.1f s\n", a.s80.best.v);
    if (a.oil.max.ok) printf("oil peak: %.0f C at %lld s\n", a.oil.max.v, a.oil.atMs / 1000);
    fprintf(stderr, "%d lines the core does not use\n", unknown);
    return ms >= 0 ? 0 : 1;
}
