// nbt_sensors: отдельная программа. Берёт данные из общей памяти, считает поездку, рисует и сжимает кадры.
// Её ошибка iDrive не касается: плагин покажет "Нет данных" и запустит её заново.
//   nbt_sensors <файл общей памяти>
#include "shared.hpp"
#include "../core/file.hpp"
#include "../core/png.hpp"
#include "../core/tyre_memory.hpp"
#include "gearbox_link.hpp"
#include "../core/records.hpp"

#ifndef NBTS_ORPHAN_MS
#define NBTS_ORPHAN_MS 30000   // столько без признаков жизни iDrive: выходим сами
#endif
#ifndef NBTS_CRASH_MS
#define NBTS_CRASH_MS 20000
#endif

using namespace nbts;

namespace {

enum { kDrawEveryMs = 500, kGraphEveryMs = 10000, kQuietSec = 60, kDemoSpeed = 4 };

class Demo {   // запись вместо машины: файл кладёт tools/emulator.py, в машине его нет
public:
    Demo() : f_(0), next_(-1), start_(0) {}
    void open() { f_ = fopen(NBTS_RAM "/nbt-sensors-demo.log", "r"); }
    bool on() const { return f_ != 0; }
    long long advance(App& a, long long now) {   // время внутри записи
        if (next_ < 0) { a = App(); start_ = now; next_ = 0; }
        const long long t = (now - start_) * kDemoSpeed;
        char b[256];
        while (next_ <= t) {
            if (!fgets(b, sizeof b, f_)) { fseek(f_, 0, SEEK_SET); next_ = -1; break; }   // с начала
            b[strcspn(b, "\r\n")] = 0;
            if (b[0] == '@') {
                const char* e;
                const long long at = (long long)(parseNumber(b + 1 + (b[1] == ' '), &e) * 1000 + 0.5);
                if (at / 1000 != next_ / 1000) a.second(next_);
                next_ = at;
            } else if (char* sp = strchr(b, ' ')) { *sp = 0; a.feed(b, sp + 1, next_); }
        }
        return next_ < 0 ? t : next_;
    }
private:
    FILE* f_;
    long long next_, start_;
};

// Шины. Только чтение памяти iDrive, раз в две секунды 100 байт; iDrive при этом не останавливается.
class TyreReader {
public:
    TyreReader() : memory_(-1), next_(0), state_(-1), lines_(0) {}
    void open(int hmi) {
        char b[64] = "";
        size_t n = 0;
        if (uint8_t* s = readFile(NBTS_SLOT "/tyres.cfg", &n)) { memcpy(b, s, n < sizeof b - 1 ? n : sizeof b - 1); free(s); }
        if (!map_.parse(b)) return;
        snprintf(b, sizeof b, NBTS_MEMORY, hmi);
        memory_ = ::open(b, 0);
    }
    void poll(long long now, Tyres& t, Log& log) {
        if (now < next_) return;
        next_ = now + 2000;
        uint8_t p[4], o[TyreMap::kObject];
        const int state = memory_ < 0 ? 0 : !peek(map_.pointer, p, sizeof p) ? 1 : !TyreMap::word(p) ? 2 : !peek(TyreMap::word(p), o, sizeof o) || !map_.read(o, sizeof o, t) ? 3 : 4;
        if (state < 4) t.clear();
        static const char* const what[4] = {"tyres: this iDrive version is not known", "tyres: cannot read", "tyres: iDrive has not opened them yet", "tyres: not what was expected"};
        if (state == 4 && (state_ != 4 || memcmp(shown_, o + map_.temp, sizeof shown_)) && lines_ < 40) {   // для сверки со штатной страницей
            ++lines_;
            memcpy(shown_, o + map_.temp, sizeof shown_);
            char b[96];
            int n = snprintf(b, sizeof b, "tyres, raw:");
            for (int i = 0; i < 8; ++i) n += snprintf(b + n, sizeof b - n, i == 4 ? " / %d" : " %d", TyreMap::half(o + (i < 4 ? map_.temp : map_.bar) + 2 * (i % 4)));
            log(b);
        }
        if (state < 4 && state != state_) log(what[state]);
        state_ = state;
    }
private:
    bool peek(uint32_t at, void* to, int n) { return lseek(memory_, (off_type)at, 0) == (off_type)at && read(memory_, to, n) == n; }
    TyreMap map_;
    int memory_;
    long long next_;
    int state_, lines_;
    uint8_t shown_[16];
};

// Лучшие замеры. Две короткие записи на рекорд, а не раз в секунду: флеш-память не изнашивается.
class Records {
public:
    Records() { saved_[0] = 0; }
    void load(App& a, Log& log) {
        size_t n = 0;
        if (uint8_t* s = readFile(NBTS_KEEP "/best", &n)) { memcpy(saved_, s, n < sizeof saved_ - 1 ? n : sizeof saved_ - 1); free(s); }
        if (loadRecords(saved_, a)) log("records loaded");
    }
    void keep(const App& a, Log& log) {
        char t[sizeof saved_] = "";
        if (!saveRecords(a, t, sizeof t) || !strcmp(t, saved_)) return;
        memcpy(saved_, t, sizeof t);   // и при неудаче: не пробовать каждую секунду
        FILE* f = fopen(NBTS_KEEP "/best.tmp", "w");
        bool ok = f && fprintf(f, "%s", t) > 0;
        if (f) ok = !fclose(f) && ok;
        log(ok && !rename(NBTS_KEEP "/best.tmp", NBTS_KEEP "/best") ? "new record saved" : "cannot save the record");
    }
private:
    char saved_[40];
};

Canvas canvas;

int serve(Shared& m) {
    static Log log(NBTS_RAM "/nbt-sensors-svc.log");
    static App app;
    static Scene scene, shown;
    static Demo demo;
    static TyreReader tyres;
    static GearboxLink gearbox;
    static Records records;
    size_t size;
    const uint8_t* assets = readFile(NBTS_SLOT "/assets.bin", &size);
    Pack pack;
    if (!pack.open(assets, size)) { log("assets.bin is missing or damaged"); return 3; }
    demo.open();
    tyres.open(m.hmi);
    signal(13, (void (*)(int))1);   // SIGPIPE не замечаем: шлюз мог закрыть связь
    {
        char line[96] = "";
        size_t n = 0;
        if (uint8_t* s = readFile(NBTS_SLOT "/gearbox.cfg", &n)) { memcpy(line, s, n < sizeof line - 1 ? n : sizeof line - 1); free(s); }
        gearbox.open(line);
    }
    log("drawing program started, demo", demo.on());
    if (!demo.on()) records.load(app, log);
    const bool crash = demo.on() && fopen(NBTS_RAM "/nbt-sensors-crash", "r");   // испытание: emulator.py --test crash

    buildScene(app, nowMs(), 0, scene);
    if (!drawScene(pack, scene, canvas)) { log("assets.bin does not fit this version"); return 4; }
    const size_t empty = pngEncode(canvas, m.empty, sizeof m.empty, kViewX, kViewY, kViewW, kViewH);
    __sync_synchronize();
    m.emptySize = (uint32_t)empty;

    const long long begin = nowMs();
    uint32_t view = m.view - 1, beat = m.pluginBeat;
    long long drawn = begin - kDrawEveryMs, second = -1, alive = begin;
    int frames = 0;
    long worst = 0, total = 0;
    for (; !m.stop; usleep(50000)) {
        const long long now = nowMs();
        ++m.serviceBeat;
        if (m.pluginBeat != beat) { beat = m.pluginBeat; alive = now; }
        else if (now - alive > NBTS_ORPHAN_MS) { log("iDrive is gone, leaving"); return 0; }
        if (crash && now - begin > NBTS_CRASH_MS) { log("crash on purpose"); *(volatile int*)8 = 1; }

        long long ms = now;
        if (demo.on()) {   // числа из записи, а настоящие шины читаем только для журнала
            static Tyres real;
            m.out = m.in;
            ms = demo.advance(app, now);
            tyres.poll(now, real, log);
        }
        else {
            while (m.out != m.in) {
                __sync_synchronize();
                Sample s = m.ring[m.out % kRing];
                __sync_synchronize();
                ++m.out;
                s.json[sizeof s.json - 1] = 0;
                if (const char* name = propertyName(s.property)) app.feed(name, s.json, s.ms);
            }
            if (now / 1000 != second) {
                second = now / 1000;
                if (m.heard && second - (long long)m.heard < NBTS_FORGET_SEC) app.t.sourceAlive(now);   // CDS молчит, пока ничего не меняется
                app.second(now);
                records.keep(app, log);
                tyres.poll(now, app.tyres, log);
            }
            // не на странице разгона, не в спящей машине и не с заглушенным двигателем: лишние вопросы не дали бы блокам уснуть
            // и мешали бы диагностике (ISTA, E-Sys)
            gearbox.poll(now, app.engineRecently(now) && m.visible && m.page != 2 && m.heard && now / 1000 - (long long)m.heard < kQuietSec, app, log);
        }
        const uint32_t want = m.view;
        if (!m.visible || m.ready || (want == view && now - drawn < (m.page == 1 ? kGraphEveryMs : kDrawEveryMs))) continue;   // 1: температуры, они меняются медленно
        const int page = m.page < kPages ? (int)m.page : 0;
        buildScene(app, ms, page, scene);
        if (want == view && scene.same(shown)) continue;
        shown = scene;
        if (!drawScene(pack, scene, canvas)) log("a letter or a picture is missing, page", page);
        m.pngSize = (uint32_t)pngEncode(canvas, m.png, sizeof m.png, kViewX, kViewY, kViewW, kViewH);
        view = want;
        drawn = now;
        const long took = (long)(nowMs() - now);
        total += took;
        if (took > worst) worst = took;
        if (++frames <= 3) { log("frame, KB", m.pngSize / 1024); log("  took ms", took); }
        if (frames % 1000 == 0) { log("1000 frames, average ms", total / 1000);   // редко: в журнале всего 300 строк
            log("  worst ms", worst); worst = total = 0; }
        __sync_synchronize();
        m.ready = m.pngSize != 0;
    }
    log("drawing program stopped");
    return 0;
}

}   // namespace

extern "C" int serviceMain(int argc, char** argv) {
    if (argc < 2) return 2;
    const int f = open(argv[1], kReadWrite);
    if (f < 0) return 2;
    void* p = mmap(0, sizeof(Shared), kProtRW, kMapShared, f, 0);
    close(f);
    if (p == (void*)-1) return 2;
    Shared& m = *(Shared*)p;
    return m.magic == kMagic && m.size == sizeof(Shared) ? serve(m) : 2;
}

#ifdef NBTS_FAKE
extern "C" int main(int argc, char** argv) { return serviceMain(argc, argv); }
#else
// Начало программы, как у программ самой прошивки: сначала libc, затем main. На стеке argc, argv, 0, среда, 0, auxv; в edx
// функция завершения от загрузчика.
extern "C" void _init_libc(int, char**, char**, void*, void*);
extern "C" void exit(int) __attribute__((noreturn));
extern "C" __attribute__((used)) void serviceStart(int* sp, void* fini) {
    const int argc = *sp;
    char **argv = (char**)(sp + 1), **env = argv + argc + 1, **aux = env;
    while (*aux) ++aux;
    _init_libc(argc, argv, env, aux + 1, fini);
    exit(serviceMain(argc, argv));
}
__asm__(".text\n.globl _start\n.type _start,@function\n_start:\n"
        "  mov %esp, %eax\n  and $-16, %esp\n  sub $8, %esp\n  push %edx\n  push %eax\n  call serviceStart\n  hlt\n");
#endif
