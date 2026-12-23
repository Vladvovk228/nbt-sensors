// Рисует кадр тем же кодом, что пойдёт в NBT.
//   frame <запись> <assets.bin> <сек> <страница 0..2> <кадр.png>
//   frame <запись> <assets.bin> --bench       сколько кадров нужно за поездку и сколько стоит один
#include "../core/file.hpp"
#include "../core/png.hpp"
#include "../core/screen.hpp"
#include <time.h>
using namespace nbts;

static Canvas c;
static uint8_t out[Canvas::W * Canvas::H * 4];
static double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

int main(int argc, char** argv) {
    const bool bench = argc == 4 && !strcmp(argv[3], "--bench");
    if (argc != 6 && !bench) { fprintf(stderr, "usage: frame <log> <assets.bin> <sec> <page> <out.png> | --bench\n"); return 2; }
    size_t n;
    uint8_t* b = readFile(argv[2], &n);
    Pack p;
    if (!p.open(b, n)) { fprintf(stderr, "%s: bad assets\n", argv[2]); return 1; }
    FILE* f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }
    static App a;
    static Scene s[kPages], last[kPages];
    int drawn[kPages] = {0}, seconds = 0;
    double draw = 0, enc = 0;
    size_t biggest = 0;
    char line[512];
    long long ms = -1, shown = -1;
    double sec;
    bool more = true;
    while (more) {
        more = fgets(line, sizeof line, f) != 0;
        if (more) line[strcspn(line, "\r\n")] = 0;
        if (more && sscanf(line, "@ %lf", &sec) != 1) {
            char* sp = strchr(line, ' ');
            if (sp && ms >= 0) { *sp = 0; a.feed(line, sp + 1, ms); }
            continue;
        }
        if (ms >= 0 && ms / 1000 != shown) {
            shown = ms / 1000;
            ++seconds;
            a.second(ms);
            for (int page = 0; page < kPages; ++page) {
                if (!bench && (page != atoi(argv[4]) || shown < atol(argv[3]))) continue;
                buildScene(a, ms, page, s[page]);
                if (s[page].same(last[page]) && drawn[page]) continue;
                last[page] = s[page];
                ++drawn[page];
                const double t0 = now();
                const bool ok = drawScene(p, s[page], c);
                const double t1 = now();
                const size_t len = pngEncode(c, out, sizeof out);
                draw += t1 - t0; enc += now() - t1;
                if (len > biggest) biggest = len;
                if (!ok || !len) { fprintf(stderr, "frame failed\n"); return 1; }
                if (!bench) {
                    FILE* o = fopen(argv[5], "wb");
                    const bool done = o && fwrite(out, 1, len, o) == len;
                    if (o && fclose(o)) return 1;
                    return done ? 0 : 1;
                }
            }
        }
        ms = (long long)(sec * 1000 + 0.5);
    }
    fclose(f);
    if (!bench) { fprintf(stderr, "no such second\n"); return 1; }
    const int k = drawn[0] + drawn[1] + drawn[2];
    printf("%d s of driving; frames needed: car %d, temperatures %d, sprint %d\n", seconds, drawn[0], drawn[1], drawn[2]);
    printf("one frame: draw %.2f ms, png %.2f ms, up to %u KB\n", draw / k, enc / k, (unsigned)(biggest / 1024));
    return 0;
}
