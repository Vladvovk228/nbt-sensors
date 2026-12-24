// Проигрывает запись из машины (tools/record.cmd) через то же ядро, что пойдёт в программу для NBT.
//   replay <файл>      таблица, строка в секунду
// Формат записи: "@ <секунда>", затем строки "<имя> <json>".
#include "../core/app.hpp"

using namespace nbts;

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
    if (argc != 2) { fprintf(stderr, "usage: replay <file>\n"); return 2; }
    FILE* f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }
    App a;
    {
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
                row(a, ms);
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
    if (a.s100.best.ok) printf("0-100: %.1f s\n", a.s100.best.v);
    if (a.s200.best.ok) printf("100-200: %.1f s\n", a.s200.best.v);
    if (a.oil.max.ok) printf("oil peak: %.0f C at %lld s\n", a.oil.max.v, a.oil.atMs / 1000);
    fprintf(stderr, "%d lines the core does not use\n", unknown);
    return ms >= 0 ? 0 : 1;
}
