// Поддельный iDrive для проверки плагина на ПК: тот же 32-битный код, та же раскладка классов, вместо BMW эта программа.
//   fake_idrive <папка>    в папке assets.bin; кадры складывает туда же
#include "hmi.hpp"
#include "../tests/check.hpp"
#include <stdlib.h>
#include <string.h>
#include <string>
#include <map>
#include <vector>
#include <unistd.h>
extern "C" PluginAppInfo pluginAppInfo;

extern "C" int ClockTime(int id, const uint64_t*, uint64_t* get) {
    long t[2] = {0, 0};
    syscall(265, 1, t);   // clock_gettime, CLOCK_MONOTONIC, i386
    *get = id == 2 ? t[0] * 1000000000ull + t[1] : 0;
    return 0;
}
static long long now() { uint64_t n; ClockTime(2, 0, &n); return n / 1000000; }

static std::map<unsigned, bmw::ActionDelegate> actions, focus;
static std::map<std::string, bmw::CdsDelegate> cds;
static std::vector<std::pair<long long, bmw::Runnable*> > queue;
static std::map<unsigned, std::vector<std::string> > images;
static int apps = 0, started = 0, stopped = 0, strings = 0;
static bool parcelValue = false;

namespace bmw {
template <class T> BasicString<T>::BasicString(const T* s) { size_t n = 0; while (s[n]) ++n; data_ = (T*)malloc((n + 1) * sizeof(T)); memcpy(data_, s, (n + 1) * sizeof(T)); ++strings; }
template <class T> BasicString<T>::BasicString(const BasicString& o) { size_t n = 0; while (o.data_[n]) ++n; data_ = (T*)malloc((n + 1) * sizeof(T)); memcpy(data_, o.data_, (n + 1) * sizeof(T)); ++strings; }
template <class T> BasicString<T>::~BasicString() { free(data_); --strings; }
template class BasicString<char>;
template class BasicString<unsigned short>;
BufferStream::~BufferStream() { delete reinterpret_cast<std::string*>(storage_[0]); }
Image::Image(const unsigned char* p, unsigned n) : filename_(""), loaded_(true) { *reinterpret_cast<std::string**>(&stream_) = new std::string((const char*)p, n); }
bool Parcel::readBool(bool& v) const { v = parcelValue; return true; }
PluginApp::PluginApp(IDispatcher&, BasicString<char>, const Bundle&, const Bundle&) { ++apps; }
PluginApp::~PluginApp() { --apps; }
bool PluginApp::start() { ++started; return true; }
void PluginApp::stop() { ++stopped; queue.clear(); }
void PluginApp::post(Runnable* r, unsigned ms) { queue.push_back(std::make_pair(now() + ms, r)); }
void PluginApp::addHandler(unsigned a, const ActionDelegate& d) { actions[a] = d; }
void PluginApp::addHandler(unsigned s, unsigned e, const ActionDelegate& d) { if (e == 1) focus[s] = d; }
void PluginApp::updateModel(unsigned m, const Image& i) { images[m].push_back(**reinterpret_cast<std::string* const*>(reinterpret_cast<const char*>(&i) + 4)); }
static std::string text(const BasicString<char>& s) { return *reinterpret_cast<const char* const*>(&s); }
void PluginApp::cdsAddPropertyChangedEventHandler(BasicString<char>& n, unsigned, const CdsDelegate& d) { cds[text(n)] = d; }
void PluginApp::cdsRemovePropertyChangedEventHandler(BasicString<char>& n) { cds.erase(text(n)); }
}

static void run(int ms) {   // главный цикл iDrive
    for (const long long end = now() + ms; now() < end; usleep(5000))
        for (size_t i = 0; i < queue.size();) {
            if (queue[i].first > now()) { ++i; continue; }
            bmw::Runnable* r = queue[i].second;
            queue.erase(queue.begin() + i);
            r->run();
        }
}
static const bmw::Parcel& parcel() { static uint32_t p[5]; return reinterpret_cast<bmw::Parcel&>(p); }
static void setFocus(bool on) { parcelValue = on; bmw::ActionDelegate d = focus[10]; if (d.object) d.stub(d.object, parcel()); }
static void press(unsigned a) { bmw::ActionDelegate d = actions[a]; if (d.object) d.stub(d.object, parcel()); }
static void send(const char* name, const char* json) {
    unsigned short w[200]; size_t n = 0;
    for (; json[n] && n < 199; ++n) w[n] = json[n];
    w[n] = 0;
    if (cds.count(name)) cds[name].stub(cds[name].object, bmw::BasicString<unsigned short>(w));
}
static std::string dir;
static size_t frames() { return images[210].size(); }
static std::string last(const char* save = 0) {
    const std::string s = frames() ? images[210].back() : "";
    if (save) { FILE* f = fopen((dir + "/" + save).c_str(), "wb"); fwrite(s.data(), 1, s.size(), f); fclose(f); }
    return s;
}
static void copy(const char* from, const char* to) {
    FILE *a = fopen((dir + "/" + from).c_str(), "rb"), *b = fopen((dir + "/" + to).c_str(), "wb");
    char t[4096]; size_t n;
    while (a && (n = fread(t, 1, sizeof t, a)) > 0) fwrite(t, 1, n, b);
    if (a) fclose(a);
    fclose(b);
}
static bmw::PluginApp* create() {
    static int d, b;
    return pluginAppInfo.create(reinterpret_cast<bmw::IDispatcher&>(d), "NbtSensors", reinterpret_cast<bmw::Bundle&>(b), reinterpret_cast<bmw::Bundle&>(b));
}
static void reset() { actions.clear(); focus.clear(); cds.clear(); queue.clear(); images.clear(); }

int main(int, char** argv) {
    dir = argv[1];
    unlink((dir + "/nbt-sensors-demo.log").c_str());

    // обычная жизнь
    copy("assets.bin", "plugin/assets.bin");
    bmw::PluginApp* a = create();
    CHECK(a && apps == 1 && started == 1 && !strcmp(pluginAppInfo.name, "NbtSensors"));
    CHECK(create() == 0);   // второй экземпляр не создаётся
    CHECK(focus.count(10) && actions.count(21) && actions.count(22) && actions.count(23) && !actions.count(24));
    run(3500);
    CHECK(cds.count("engine.temperature") && cds.count("driving.speedActual") && cds.count("driving.gear") && cds.count("sensors.battery"));
    CHECK(images[31].size() == 1 && images[32].size() == 1 && images[33].size() == 1);
    CHECK(images[31].size() && images[31][0].compare(1, 3, "PNG") == 0);
    CHECK(frames() == 0);   // страница закрыта: ничего не рисуем
    setFocus(true); run(700);
    CHECK(last().size() > 24 && (unsigned char)last()[18] * 256 + (unsigned char)last()[19] == 945);   // ширина в заголовке PNG
    CHECK(frames() == 1 && last("p-nodata.png").compare(1, 3, "PNG") == 0);
    const std::string empty = last();
    send("engine.temperature", "{\"temperature\":{\"engine\":88,\"oil\":93}}");
    send("sensors.battery", "{\"battery\":87}");
    send("driving.speedActual", "{\"speedActual\":0}");
    run(1500);
    CHECK(frames() >= 2 && last("p-data.png") != empty);
    const size_t quiet = frames();
    run(1500);
    CHECK(frames() == quiet);   // числа те же: iDrive не трогаем
    press(22); run(800); const std::string temps = last("p-temps.png");
    press(23); run(800); const std::string sprint = last("p-sprint.png");
    CHECK(temps != sprint && frames() == quiet + 2);
    press(21); run(800);
    for (int i = 0; i < 500; ++i) send("engine.temperature", i & 1 ? "{\"temperature\":{\"engine\":88,\"oil\":94}}" : "мусор вместо JSON и очень длинная строка, которая не помещается в отведённое место, потому что её длина больше, чем плагин готов хранить для одного значения, и это не должно ничего сломать");
    run(1200);
    CHECK(frames() > quiet + 3 && frames() <= quiet + 5);   // 500 сообщений не дают потока кадров; пик масла может прийти следующим кадром
    setFocus(false); run(300);
    const size_t hidden = frames();
    send("engine.temperature", "{\"temperature\":{\"engine\":70,\"oil\":71}}"); run(1500);
    CHECK(frames() == hidden);
    setFocus(true); run(700);
    CHECK(frames() == hidden + 1);   // вернулись: сразу свежий кадр
    CHECK(images[31].size() == 3 && images[33].size() == 3);   // значки шлём и при каждом открытии
    pluginAppInfo.destroy(a);
    CHECK(apps == 0 && stopped == 1 && cds.empty());
    const size_t gone = frames();
    run(700);
    CHECK(frames() == gone && strings == 0);

    // демо-запись вместо машины
    reset(); copy("synthetic.log", "nbt-sensors-demo.log");
    a = create(); run(200); setFocus(true); run(4500);
    CHECK(frames() >= 3);
    last("p-demo.png");
    pluginAppInfo.destroy(a);
    unlink((dir + "/nbt-sensors-demo.log").c_str());

    // ресурсы испорчены: пустая страница, но iDrive жив
    reset(); { FILE* f = fopen((dir + "/plugin/assets.bin").c_str(), "wb"); fputs("NBTS junk", f); fclose(f); }
    a = create(); CHECK(a != 0); run(300); setFocus(true); send("engine.temperature", "{}"); run(700);
    CHECK(frames() == 0);
    pluginAppInfo.destroy(a);
    reset(); unlink((dir + "/plugin/assets.bin").c_str());
    a = create(); setFocus(true); run(300); CHECK(a && frames() == 0); pluginAppInfo.destroy(a);
    CHECK(apps == 0);
    printf(bad ? "%d failed\n" : "plugin: all passed\n", bad);
    return bad != 0;
}
