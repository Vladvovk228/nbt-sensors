// Проигрывает запись из машины (tools/record.cmd) через то же ядро, что пойдёт в плагин, и печатает экранные значения.
//   replay <файл>
// Формат: "@ <секунда>", затем строки "<имя CDS> <json>".
#include "../core/telemetry.hpp"

static void show(nbts::Telemetry& t, long long ms, nbts::Thermo& oil) {
    static const char* const lv[] = {"-", "cold", "ok", "HOT"};
    t.tick(ms);
    printf("%6lld  %c", ms / 1000, nbts::gearLetter(t.get(nbts::kGear, ms)));
    for (int i = 0; i < nbts::kIdCount; ++i) {
        if (i == nbts::kGear) continue;
        const nbts::Value v = t.get(i, ms);
        if (v.ok) printf(" %8.*f", i == nbts::kAccelLong ? 2 : 1, v.v);
        else printf(" %8s", "--");
    }
    printf("  oil:%s\n", lv[oil.update(t.get(nbts::kOil, ms))]);
}

int main(int argc, char** argv) {
    if (argc != 2) { fprintf(stderr, "usage: replay <file>\n"); return 2; }
    FILE* f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }
    nbts::Telemetry t;
    nbts::Thermo oil(70, 125);   // пороги временные: зависят от двигателя
    printf("%6s  G", "sec");
    for (int i = 0; i < nbts::kIdCount; ++i) if (i != nbts::kGear) printf(" %8s", nbts::idName(i));
    printf("\n");
    char line[512];
    long long ms = -1, sec;
    int frames = 0, unknown = 0;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (sscanf(line, "@ %lld", &sec) == 1) {
            if (ms >= 0) show(t, ms, oil);
            ms = sec * 1000;
            ++frames;
            continue;
        }
        char* sp = strchr(line, ' ');
        if (!sp || ms < 0) continue;
        *sp = 0;
        t.sourceAlive(ms);
        if (!t.onCds(line, sp + 1)) ++unknown;
    }
    if (ms >= 0) show(t, ms, oil);
    fclose(f);
    fprintf(stderr, "%d frames, %d lines with names the core does not use\n", frames, unknown);
    return frames ? 0 : 1;
}
