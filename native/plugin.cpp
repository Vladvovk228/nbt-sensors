// Плагин iDrive "Датчики" для NBT (iDrive 4, QNX 6.5, x86). Часть, которая живёт внутри iDrive, поэтому делает мало:
// подписывается на данные CDS, показывает готовые кадры, следит за программой nbt_sensors, где весь расчёт и рисование.
// Загружает его native/loader.c, он же не даст запустить версию, которая роняет iDrive.
#include "hmi.hpp"
#include "shared.hpp"
#include "../core/file.hpp"

#ifndef NBTS_PROVEN_MS
#define NBTS_PROVEN_MS 120000   // столько без сбоя: версия рабочая
#endif
#ifndef NBTS_STALE_MS
#define NBTS_STALE_MS 15000     // столько без признаков жизни программы: убить и запустить снова
#endif

// Память плагин берёт только malloc; эти двое нужны компилятору для виртуальных классов
void operator delete(void*) noexcept {}
void operator delete(void*, size_t) noexcept {}
extern "C" void __cxa_pure_virtual() {}
inline void* operator new(size_t, void* p) noexcept { return p; }

using namespace nbts;

namespace {

enum { kState = 10, kFocusEvent = 1, kFirstAction = 21, kFirstIcon = 31, kFrameModel = 210 };   // NbtSensors.xml
enum { kTickMs = 100, kSubscribeAfterMs = 3000, kRestarts = 3, kHealthyMs = 600000 };

// Место под объект без конструктора при загрузке библиотеки: объекты создаёт create()
template <class T> struct Place {
    char bytes[sizeof(T)] __attribute__((aligned(16)));
    T& operator*() { return *reinterpret_cast<T*>(bytes); }
};
Place<Log> g_logPlace;
void log(const char* text, long value = 0) { (*g_logPlace)(text, value); }

Shared* g_shared = 0;
bmw::PluginApp* g_app = 0;

// ---- Данные машины. Последнее значение держим и у себя: пригодится, если очередь полна или программа запущена заново ----

Sample g_last[kProperties];
bool g_unsent[kProperties];

bool send(int i) {
    Shared& m = *g_shared;
    if (m.in - m.out >= kRing) return false;
    m.ring[m.in % kRing] = g_last[i];
    __sync_synchronize();
    ++m.in;
    return true;
}
bool onCds(void* object, const bmw::BasicString<unsigned short>& v) {
    Sample& s = *(Sample*)object;
    const unsigned short* p = *reinterpret_cast<const unsigned short* const*>(&v);
    size_t n = 0;
    for (; p && p[n] && n < sizeof s.json - 1; ++n) s.json[n] = p[n] < 0x80 ? (char)p[n] : '?';
    s.json[n] = 0;
    if (!s.ms) {   // по этим строкам самопроверка видит, что машина отдаёт, а чего нет
        char b[64];
        snprintf(b, sizeof b, "car data: %s", propertyName(s.property));
        log(b);
    }
    s.ms = nowMs();
    const uint32_t second = (uint32_t)(s.ms / 1000);
    if (g_shared->heard && second - g_shared->heard >= NBTS_FORGET_SEC)
        for (int i = 0; i < kProperties; ++i) if (g_last[i].ms) { g_last[i].ms = s.ms; g_unsent[i] = true; }
    g_shared->heard = second;
    g_unsent[s.property] = !send(s.property);
    return true;
}
void subscribe(bool on) {
    for (int i = 0; i < kProperties; ++i) {
        bmw::BasicString<char> name(propertyName(i));
        const bmw::CdsDelegate d = {&g_last[i], &onCds};
        if (on) g_app->cdsAddPropertyChangedEventHandler(name, 0, d); else g_app->cdsRemovePropertyChangedEventHandler(name);
    }
}

// ---- Картинки ----

uint8_t *g_assets = 0, *g_empty = 0;
size_t g_assetsSize = 0;
unsigned g_emptySize = 0;

void show(unsigned model, const uint8_t* png, size_t size) { const bmw::Image i(png, (unsigned)size); g_app->updateModel(model, i); }

// Значки разделов. Те, что посланы до открытия страницы, iDrive не показывает (эмулятор, 24.12.2026): шлём и при открытии.
void sendIcons() {
    Pack pack;
    if (!pack.open(g_assets, g_assetsSize)) return;
    for (int i = 0; i < kPages; ++i) {
        char icon[8];
        size_t n;
        snprintf(icon, sizeof icon, "icon%d", i);
        if (const uint8_t* png = pack.blob(icon, &n)) show(kFirstIcon + i, png, n);
    }
}
void showEmpty() { if (g_empty && g_shared->visible) show(kFrameModel, g_empty, g_emptySize); }   // старые числа не оставляем

// ---- Программа nbt_sensors ----

class Service {
public:
    Service() : pid_(0), failures_(0), beat_(0), seen_(0), started_(0) {}

    void tick(long long now) {
        Shared& m = *g_shared;
        if (pid_ > 0) {
            int status = 0;
            const int r = waitpid(pid_, &status, kNoHang);
            if (r) {   // закончилась (или её уже кто-то дождался): номер больше не наш, kill по нему нельзя
                pid_ = 0;
                m.ready = 0;
                ++failures_;
                log("drawing program ended, status", status);
                log("  failures", failures_);
                if (failures_ > kRestarts) log("giving up until the next start");
                showEmpty();
            } else if (m.serviceBeat != beat_) {
                beat_ = m.serviceBeat; seen_ = now;
                if (failures_ && now - started_ > kHealthyMs) failures_ = 0;
            } else if (now - seen_ > NBTS_STALE_MS) { log("drawing program hangs, killing it"); kill(pid_, kSigKill); seen_ = now; }
        }
        if (pid_ <= 0 && failures_ <= kRestarts && now - started_ > 1000) start(now);
    }
    bool running() const { return pid_ > 0; }

    void stop() {
        g_shared->stop = 1;
        for (int i = 0; pid_ > 0 && i < 40; ++i) {
            int status;
            if (waitpid(pid_, &status, kNoHang)) { pid_ = 0; break; }
            if (i == 20) kill(pid_, kSigKill);   // секунды хватит на любой кадр
            usleep(50000);
        }
    }

private:
    void start(long long now) {
        Shared& m = *g_shared;
        m.ready = 0; m.out = m.in; ++m.view;
        // значения действуют и сейчас: со старым временем новая программа сочла бы их пропавшими
        for (int i = 0; i < kProperties; ++i) if (g_last[i].ms) { g_last[i].ms = now; g_unsent[i] = true; }
        started_ = seen_ = now;
        beat_ = m.serviceBeat;
        const int null = open("/dev/null", kReadWrite);
        const int fds[3] = {null, null, null};   // только эти: файлы iDrive программе не достаются
        Inheritance how;
        memset(&how, 0, sizeof how);
        how.flags = kSpawnNewGroup | kSpawnSetMask | kSpawnSetDefaults;
        how.defaults[0] = how.defaults[1] = 0xFFFFFFFFu;
        char path[] = NBTS_SLOT "/nbt_sensors", shared[] = NBTS_SHARED;
        char lib[] = "LD_LIBRARY_PATH=/lib:/usr/lib:/opt/sys/lib:/boot/lib:/proc/boot";   // LD_PRELOAD iDrive не передаём
        char* const argv[] = {path, shared, 0};
        char* const env[] = {lib, 0};
        pid_ = null < 0 ? -1 : spawn(path, 3, fds, &how, argv, env);
        if (null >= 0) close(null);
        if (pid_ <= 0) { pid_ = 0; ++failures_; log("cannot start the drawing program, failures", failures_); if (failures_ > kRestarts) log("giving up until the next start"); }
        else log("drawing program, pid", pid_);
    }
    int pid_, failures_;
    uint32_t beat_;
    long long seen_, started_;
};
Place<Service> g_service;

// ---- Поток iDrive ----

long long g_created = 0;
bool g_subscribed = false, g_proven = false;
int g_buttons[kPages] = {0, 1, 2};

bool writeSmall(const char* path, const char* text) {
    char tmp[128];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE* f = fopen(tmp, "w");
    if (!f) return false;
    const bool ok = fprintf(f, "%s", text) >= 0;
    return !fclose(f) && ok && !rename(tmp, path);
}

class Ticker : public bmw::Runnable {
public:
    void run() {
        if (!g_app) return;
        Shared& m = *g_shared;
        const long long now = nowMs();
        ++m.pluginBeat;
        if (!g_subscribed && now - g_created >= kSubscribeAfterMs) { g_subscribed = true; subscribe(true); log("subscribed to car data", kProperties); }
        // iDrive с нами работает и рисовать получается: загрузчик начнёт счёт заново. Иначе в следующий раз он возьмёт другую версию
        if (!g_proven && now - g_created >= NBTS_PROVEN_MS && (*g_service).running()) {
            g_proven = true;
            const bool ok = writeSmall(NBTS_SLOT "/tries", "0") && writeSmall(NBTS_SLOT "/proven", "yes\n");
            log(ok ? "this version works, marked" : "cannot mark this version");
        }
        for (int i = 0; i < kProperties; ++i) if (g_unsent[i]) g_unsent[i] = !send(i);
        if (!g_empty && m.emptySize && m.emptySize <= kEmptyMax) {
            __sync_synchronize();
            g_emptySize = m.emptySize;
            g_empty = (uint8_t*)malloc(g_emptySize);
            if (g_empty) memcpy(g_empty, m.empty, g_emptySize);
        }
        if (m.ready) {
            __sync_synchronize();
            if (m.visible && m.pngSize <= kPngMax) show(kFrameModel, m.png, m.pngSize);
            __sync_synchronize();
            m.ready = 0;
        }
        (*g_service).tick(now);
        g_app->post(this, kTickMs);
    }
};
Place<Ticker> g_ticker;

bool onFocus(void*, const bmw::Parcel& p) {
    bool on = false;
    p.readBool(on);
    if (on) { sendIcons(); ++g_shared->view; }
    g_shared->visible = on;
    if (on && !(*g_service).running()) showEmpty();
    log("page focus", on);
    return true;
}
bool onButton(void* object, const bmw::Parcel&) {
    g_shared->page = *(const int*)object;
    ++g_shared->view;
    return true;
}

Shared* makeShared() {
    unlink(NBTS_SHARED);   // от прошлого запуска; его программа, если жива, выйдет сама
    const int f = open(NBTS_SHARED, kReadWrite | kCreate | kTruncate, 0600);
    if (f < 0) return 0;
    void* p = ftruncate(f, sizeof(Shared)) ? (void*)-1 : mmap(0, sizeof(Shared), kProtRW, kMapShared, f, 0);
    close(f);
    if (p == (void*)-1) return 0;
    Shared* m = (Shared*)p;
    m->size = sizeof(Shared);
    m->magic = kMagic;
    m->hmi = getpid();
    return m;
}

bmw::PluginApp* create(bmw::IDispatcher& d, const char* name, const bmw::Bundle& parameters, const bmw::Bundle& configuration) {
    if (g_app) return 0;
    new (g_logPlace.bytes) Log(NBTS_RAM "/nbt-sensors.log");
    log("create");
    g_shared = makeShared();
    if (!g_shared) { log("no shared memory"); return 0; }
    g_created = nowMs();
    g_subscribed = g_proven = false;
    memset(g_last, 0, sizeof g_last);
    memset(g_unsent, 0, sizeof g_unsent);
    for (int i = 0; i < kProperties; ++i) g_last[i].property = i;
    new (g_service.bytes) Service();
    static Place<bmw::PluginApp> place;
    g_app = new (place.bytes) bmw::PluginApp(d, bmw::BasicString<char>(name), parameters, configuration);
    for (int i = 0; i < kPages; ++i) {
        const bmw::ActionDelegate b = {&g_buttons[i], &onButton};
        g_app->addHandler(kFirstAction + i, b);
    }
    const bmw::ActionDelegate f = {g_buttons, &onFocus};
    g_app->addHandler(kState, kFocusEvent, f);
    log("start", g_app->start());
    g_assets = readFile(NBTS_SLOT "/assets.bin", &g_assetsSize);
    sendIcons();
    g_app->post(new (g_ticker.bytes) Ticker(), kTickMs);
    return g_app;
}

void destroy(bmw::PluginApp* app) {
    if (!app || app != g_app) return;
    log("destroy");
    (*g_service).stop();
    if (g_subscribed) subscribe(false);
    g_app->stop();
    g_app->~PluginApp();
    g_app = 0;
    munmap(g_shared, sizeof(Shared));
    g_shared = 0;
    unlink(NBTS_SHARED);
    free(g_assets); free(g_empty);
    g_assets = g_empty = 0;
    g_assetsSize = g_emptySize = 0;
}

}   // namespace

extern "C" __attribute__((visibility("default"))) PluginAppInfo pluginAppInfo;
PluginAppInfo pluginAppInfo = {1, 0, "NbtSensors", "nbt-sensors", create, destroy};
