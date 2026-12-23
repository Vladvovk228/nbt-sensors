// Плагин iDrive "Датчики" для NBT (iDrive 4, QNX 6.5, x86).
//
// Поток iDrive: принимает данные CDS и нажатия, показывает готовые кадры. Не рисует и не ждёт.
// Наш поток: считает (core/app.hpp), рисует (core/screen.hpp), сжимает. Кадр передаёт через g_frame.
//
// ПОКА ТОЛЬКО ДЛЯ ЭМУЛЯТОРА. Для машины нужны ещё загрузчик с откатом и отключением флешкой (docs/ARCHITECTURE.md).
#include "hmi.hpp"
#include "qnx.h"
#include "../core/file.hpp"
#include "../core/png.hpp"
#include "../core/screen.hpp"

#ifndef NBTS_DIR
#define NBTS_DIR "/var/opt/hmi/data/rw/Plugins/NbtSensors"
#endif
#ifndef NBTS_RAM
#define NBTS_RAM "/fs/ram3"
#endif

// Память плагин берёт только malloc; эти двое нужны компилятору для виртуальных классов
void operator delete(void*) noexcept {}
void operator delete(void*, size_t) noexcept {}
extern "C" void __cxa_pure_virtual() {}
inline void* operator new(size_t, void* p) noexcept { return p; }

using namespace nbts;

namespace {

// Место под объект без конструктора при загрузке библиотеки: объекты создаёт create()
template <class T> struct Place {
    char bytes[sizeof(T)] __attribute__((aligned(16)));
    T& operator*() { return *reinterpret_cast<T*>(bytes); }
};

enum { kState = 10, kFocusEvent = 1, kFirstAction = 21, kButtons = 4, kFirstIcon = 31, kIcons = 2, kFrameModel = 210 };   // NbtSensors.xml
enum { kGridPage = 3 };                                          // сетка: видно, какую часть картинки показывает iDrive
enum { kDrawEveryMs = 500, kSubscribeAfterMs = 3000, kQuietMs = 60000, kDemoSpeed = 4 };

long long nowMs() { uint64_t n = 0; ClockTime(2, 0, &n); return (long long)(n / 1000000); }

int g_logged = 0;
void log(const char* text, long value = 0) {
    if (g_logged >= 200) return;
    ++g_logged;
    if (FILE* f = fopen(NBTS_RAM "/nbt-sensors.log", "a")) {
        fprintf(f, "NBT_SENSORS %lld %s %ld\n", nowMs(), text, value);
        fclose(f);
    }
}

// ---- Данные машины: последнее значение каждого свойства, скорость с историей (нужна для замера разгона) ----

const char* const kNames[] = {"driving.speedActual", "driving.gear", "engine.temperature", "sensors.temperatureExterior", "sensors.fuel", "sensors.battery"};
enum { kProperties = sizeof kNames / sizeof *kNames, kSpeedRing = 32 };
struct Sample { long long ms; bool fresh; char json[160]; };
Sample g_last[kProperties], g_speed[kSpeedRing];
unsigned g_speedIn = 0, g_speedOut = 0;
long long g_lastEvent = -1;
pthread_mutex_t g_mutex;

void copyText(const bmw::BasicString<unsigned short>& v, char* out, size_t size) {
    const unsigned short* p = *reinterpret_cast<const unsigned short* const*>(&v);
    size_t n = 0;
    for (; p && p[n] && n < size - 1; ++n) out[n] = p[n] < 0x80 ? (char)p[n] : '?';
    out[n] = 0;
}
bool onCds(void* object, const bmw::BasicString<unsigned short>& v) {
    const int i = (int)((Sample*)object - g_last);
    Sample s;
    s.ms = nowMs(); s.fresh = true;
    copyText(v, s.json, sizeof s.json);
    pthread_mutex_lock(&g_mutex);
    g_lastEvent = s.ms;
    g_last[i] = s;
    if (i == 0) {
        g_speed[g_speedIn++ % kSpeedRing] = s;
        if (g_speedIn - g_speedOut > kSpeedRing) g_speedOut = g_speedIn - kSpeedRing;   // рисование отстало: теряем старые
    }
    pthread_mutex_unlock(&g_mutex);
    return true;
}
// false: больше нечего брать
bool take(int* property, Sample* s) {
    bool got = false;
    pthread_mutex_lock(&g_mutex);
    if (g_speedOut != g_speedIn) { *s = g_speed[g_speedOut++ % kSpeedRing]; *property = 0; got = true; }
    for (int i = 1; i < kProperties && !got; ++i) if (g_last[i].fresh) { *s = g_last[i]; g_last[i].fresh = false; *property = i; got = true; }
    pthread_mutex_unlock(&g_mutex);
    return got;
}

// ---- Обмен кадрами ----

struct Frame { volatile int ready; unsigned size; uint8_t png[kViewW * kViewH * 4 + 1000]; };
Frame g_frame;                    // ready 0: пишет наш поток, 1: показывает iDrive
volatile int g_stop = 0, g_page = 0, g_visible = 0;
volatile unsigned g_view = 0;     // растёт при открытии страницы и смене раздела: кадр нужен сразу

// ---- Наш поток ----

Place<App> g_state;                // поездка
Place<Scene> g_scene, g_shown;
Canvas g_canvas;
uint8_t* g_assets = 0;
size_t g_assetsSize = 0;

class Demo {   // запись вместо машины: файл кладёт tools/emulator.py, в машине его нет
public:
    Demo() : f_(0), next_(-1), start_(0) {}
    bool open() { f_ = fopen(NBTS_RAM "/nbt-sensors-demo.log", "r"); return f_ != 0; }
    void close() { if (f_) fclose(f_); f_ = 0; }
    bool on() const { return f_ != 0; }
    long long advance(App& a, long long now) {   // время внутри записи
        if (next_ < 0) { a = App(); start_ = now; next_ = 0; }
        const long long t = (now - start_) * kDemoSpeed;
        char b[256];
        while (next_ <= t) {
            if (!fgets(b, sizeof b, f_)) { fseek(f_, 0, SEEK_SET); next_ = -1; break; }   // с начала
            b[strcspn(b, "\r\n")] = 0;
            if (b[0] == '@') {
                const long long at = (long long)(strtod(b + 1, 0) * 1000 + 0.5);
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
Place<Demo> g_demo;

void drawGrid(const Pack& p, Canvas& c) {   // координаты внутри нашей картинки
    memset(c.px, 24, sizeof c.px);
    const Font f = p.font("24m");
    char b[16];
    for (int x = 0; x <= kViewW; x += 100) {
        c.line(kViewX + x, kViewY, kViewX + x, kViewY + kViewH, 2, rgb(x % 200 ? 0x606468 : 0x5DB7FF));
        snprintf(b, sizeof b, "%d", x);
        for (int y = 45; y < kViewH; y += 100) f.draw(c, b, kViewX + x + 4, kViewY + y, rgb(0xF3F1EC));
    }
    for (int y = 0; y <= kViewH; y += 50) {
        c.line(kViewX, kViewY + y, kViewX + kViewW, kViewY + y, 2, rgb(y % 100 ? 0x606468 : 0xFFB23E));
        snprintf(b, sizeof b, "%d", y);
        for (int x = 60; x < kViewW; x += 300) f.draw(c, b, kViewX + x, kViewY + y + 22, rgb(0xFFB23E));
    }
}

void* worker(void*) {
    App& app = *g_state;
    Demo& demo = *g_demo;
    Scene &scene = *g_scene, &shown = *g_shown;
    Pack pack;
    if (!pack.open(g_assets, g_assetsSize)) { log("assets.bin is missing or damaged, nothing to draw"); return 0; }
    if (demo.on()) log("demo recording instead of the car, speed", kDemoSpeed);
    unsigned view = g_view - 1;
    long long drawn = -kDrawEveryMs, second = -1;
    int frames = 0;
    for (; !g_stop; usleep(50000)) {
        const long long now = nowMs();
        long long ms = now;
        if (demo.on()) ms = demo.advance(app, now);
        else {
            int i;
            Sample s;
            while (take(&i, &s)) app.feed(kNames[i], s.json, s.ms);
            if (now / 1000 != second) {
                second = now / 1000;
                pthread_mutex_lock(&g_mutex);
                const long long heard = g_lastEvent;
                pthread_mutex_unlock(&g_mutex);
                if (heard >= 0 && now - heard < kQuietMs) app.t.sourceAlive(now);   // CDS молчит, пока ничего не меняется
                app.second(now);
            }
        }
        const unsigned want = g_view;
        if (!g_visible || g_frame.ready || (want == view && now - drawn < kDrawEveryMs)) continue;
        const int page = g_page;
        if (page == kGridPage) {
            if (want == view) continue;
            drawGrid(pack, g_canvas);
        } else {
            buildScene(app, ms, page, scene);
            if (want == view && scene.same(shown)) continue;
            shown = scene;
            if (!drawScene(pack, scene, g_canvas)) log("a letter or a picture is missing in assets.bin, page", page);
        }
        g_frame.size = (unsigned)pngEncode(g_canvas, g_frame.png, sizeof g_frame.png, kViewX, kViewY, kViewW, kViewH);
        view = want;
        drawn = now;
        if (++frames <= 5 || frames % 100 == 0) { log("frame, KB", g_frame.size / 1024); log("  took ms", (long)(nowMs() - now)); }
        __sync_synchronize();
        g_frame.ready = g_frame.size != 0;
    }
    return 0;
}

// ---- Поток iDrive ----

bmw::PluginApp* g_app = 0;
Place<bmw::PluginApp> g_appPlace;
pthread_t g_thread;
bool g_threadRuns = false, g_subscribed = false;
long long g_created = 0;
int g_buttons[kButtons] = {0, 1, 2, 3};

void subscribe(bool on) {
    for (int i = 0; i < kProperties; ++i) {
        bmw::BasicString<char> name(kNames[i]);
        bmw::CdsDelegate d = {&g_last[i], &onCds};
        if (on) g_app->cdsAddPropertyChangedEventHandler(name, 0, d); else g_app->cdsRemovePropertyChangedEventHandler(name);
    }
    g_subscribed = on;
}

// Значки первых двух кнопок. Те, что посланы до открытия страницы, iDrive не показал (эмулятор, 24.12.2026), поэтому
// шлём и при открытии. Остальные два берутся из NbtSensors_Images.zip: смотрим, какой способ сработает.
void sendIcons() {
    Pack pack;
    if (!pack.open(g_assets, g_assetsSize)) return;
    for (int i = 0; i < kIcons; ++i) {
        char icon[8];
        size_t n;
        snprintf(icon, sizeof icon, "icon%d", i);
        if (const uint8_t* png = pack.blob(icon, &n)) { const bmw::Image image(png, (unsigned)n); g_app->updateModel(kFirstIcon + i, image); }
    }
}

class Ticker : public bmw::Runnable {
public:
    void run() {
        if (g_stop || !g_app) return;
        if (!g_subscribed && nowMs() - g_created >= kSubscribeAfterMs) { subscribe(true); log("subscribed to car data", kProperties); }
        if (g_frame.ready) {
            __sync_synchronize();
            if (g_visible) { const bmw::Image i(g_frame.png, g_frame.size); g_app->updateModel(kFrameModel, i); }
            __sync_synchronize();
            g_frame.ready = 0;
        }
        g_app->post(this, 100);
    }
};
Place<Ticker> g_ticker;

bool onFocus(void*, const bmw::Parcel& p) {
    bool on = false;
    p.readBool(on);
    if (on) { ++g_view; sendIcons(); }
    g_visible = on;
    log("page focus", on);
    return true;
}
bool onButton(void* object, const bmw::Parcel&) {
    g_page = *(const int*)object;
    ++g_view;
    log("button", g_page);
    return true;
}

bmw::PluginApp* create(bmw::IDispatcher& d, const char* name, const bmw::Bundle& parameters, const bmw::Bundle& configuration) {
    if (g_app) return 0;
    g_created = nowMs();
    g_logged = 0;
    log("create");
    g_stop = g_page = g_visible = 0;
    g_view = 1;
    g_frame.ready = 0;
    memset(g_last, 0, sizeof g_last);
    g_speedIn = g_speedOut = 0;
    g_lastEvent = -1;
    pthread_mutex_init(&g_mutex, 0);
    new (g_state.bytes) App();
    new (g_demo.bytes) Demo();
    new (g_scene.bytes) Scene();
    (new (g_shown.bytes) Scene())->clear(-1);
    g_app = new (g_appPlace.bytes) bmw::PluginApp(d, bmw::BasicString<char>(name), parameters, configuration);
    for (int i = 0; i < kButtons; ++i) {
        const bmw::ActionDelegate b = {&g_buttons[i], &onButton};
        g_app->addHandler(kFirstAction + i, b);
    }
    const bmw::ActionDelegate f = {g_buttons, &onFocus};
    g_app->addHandler(kState, kFocusEvent, f);
    log("start", g_app->start());

    g_assets = readFile(NBTS_DIR "/assets.bin", &g_assetsSize);
    sendIcons();
    g_canvas.backPage = 0;
    (*g_demo).open();
    const int failed = pthread_create(&g_thread, 0, &worker, 0);
    g_threadRuns = !failed;
    if (failed) log("no thread", failed);
    g_app->post(new (g_ticker.bytes) Ticker(), 100);
    return g_app;
}

void destroy(bmw::PluginApp* app) {
    if (!app || app != g_app) return;
    log("destroy");
    g_stop = 1;
    if (g_threadRuns) pthread_join(g_thread, 0);   // не дольше одного кадра
    g_threadRuns = false;
    if (g_subscribed) subscribe(false);
    g_app->stop();
    g_app->~PluginApp();
    g_app = 0;
    (*g_demo).close();
    free(g_assets);
    g_assets = 0;
    g_assetsSize = 0;
}

}   // namespace

extern "C" __attribute__((visibility("default"))) PluginAppInfo pluginAppInfo;
PluginAppInfo pluginAppInfo = {1, 0, "NbtSensors", "nbt-sensors", create, destroy};
