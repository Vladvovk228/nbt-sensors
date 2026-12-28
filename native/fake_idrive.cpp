// Поддельный iDrive для проверки плагина на ПК: тот же 32-битный код, та же раскладка классов, вместо BMW эта программа.
//   cd папка; fake_idrive <номер проверки 1..4>    в папке assets.bin и nbt_sensors; кадры складывает туда же
#include "hmi.hpp"
#include "../tests/check.hpp"
#include <stdlib.h>
#include <string.h>
#include <string>
#include <map>
#include <vector>
#include <unistd.h>
extern "C" PluginAppInfo pluginAppInfo;

#include "fake_qnx.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <dirent.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
static int spawned = 0, lastPid = 0;
extern "C" int spawn(const char* path, int n, const int* fds, const void*, char* const argv[], char* const envp[]) {
    // как QNX: ошибка сразу, если файл не программа
    FILE* f = fopen(path, "rb");
    char h[4] = {0};
    if (f) { if (fread(h, 1, 4, f) != 4) h[0] = 0; fclose(f); }
    ++spawned;
    if (memcmp(h, "\x7f" "ELF", 4)) return -1;
    const pid_t p = fork();
    if (!p) { for (int i = 0; i < n; ++i) dup2(fds[i], i); for (int i = n; i < 64; ++i) close(i); execve(path, argv, envp); _exit(99); }
    return lastPid = p;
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
static void program(const char* from) { copy(from, "plugin/nbt_sensors"); chmod((dir + "/plugin/nbt_sensors").c_str(), 0755); }
static std::string text(const char* name) { std::string s; FILE* f = fopen((dir + "/" + name).c_str(), "r"); char b[4096]; size_t n; while (f && (n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); if (f) fclose(f); return s; }
static std::string proc(int pid) { const std::string d = dir; dir = "/proc/" + std::to_string(pid); const std::string s = text("stat"); dir = d; return s; }
static bool alive(int pid) { return pid > 0 && !kill(pid, 0) && proc(pid).find(") Z") == std::string::npos; }
static bmw::PluginApp* create() {
    static int d, b;
    return pluginAppInfo.create(reinterpret_cast<bmw::IDispatcher&>(d), "NbtSensors", reinterpret_cast<bmw::Bundle&>(b), reinterpret_cast<bmw::Bundle&>(b));
}
static void reset() { actions.clear(); focus.clear(); cds.clear(); queue.clear(); images.clear(); }

static void life();
static void crashes();
static void damage();
static void gearbox();
int main(int, char** argv) {
    dir = ".";
    const int part = atoi(argv[1]);
    if (part == 1) life(); else if (part == 2) crashes(); else if (part == 3) damage(); else gearbox();
    CHECK(waitpid(-1, 0, WNOHANG) == -1);
    printf(bad ? "%d failed\n" : "plugin %d: all passed\n", bad ? bad : part);
    return bad != 0;
}

static std::string empty;
// Шины: объект, как у iDrive, в нашей памяти; программа читает её через /proc
static unsigned monitor[0x60 / 4], *monitorPointer = 0;
static void tyres(const char* order, int bar) {
    monitor[0] = 0x97918d0;
    unsigned short* v = (unsigned short*)((char*)monitor + 0x4e);
    for (int i = 0; i < 8; ++i) v[i] = i < 4 ? 60 + i : bar + i;
    FILE* f = fopen((dir + "/plugin/tyres.cfg").c_str(), "w");
    fprintf(f, "%x 97918d0 4e 56 %s\n", (unsigned)(size_t)&monitorPointer, order);
    fclose(f);
}
static void life() {
    unlink((dir + "/nbt-sensors-demo.log").c_str());

    // обычная жизнь
    copy("assets.bin", "plugin/assets.bin"); program("nbt_sensors");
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
    empty = last();
    send("engine.temperature", "{\"temperature\":{\"engine\":88,\"oil\":93}}");
    send("sensors.battery", "{\"battery\":87}");
    send("driving.speedActual", "{\"speedActual\":0}");
    run(1500);
    CHECK(frames() >= 2 && last("p-data.png") != empty);
    const std::string heard = text("nbt-sensors.log");         // для самопроверки: какие данные машина отдаёт, по строке на каждые
    CHECK(heard.find("car data: engine.temperature") != std::string::npos && heard.find("car data: sensors.battery") != std::string::npos);
    CHECK(heard.find("car data: engine.temperature") == heard.rfind("car data: engine.temperature") && heard.find("car data: sensors.fuel") == std::string::npos);
    const size_t quiet = frames();
    run(1500);
    CHECK(frames() == quiet);   // числа те же: iDrive не трогаем
    press(22); run(800); const std::string temps = last("p-temps.png");
    press(23); run(800); const std::string sprint = last("p-sprint.png");
    CHECK(temps != sprint && frames() == quiet + 2);
    press(22); run(800);                                      // температуры меняются медленно: не чаще раза в 10 секунд
    const size_t graph = frames();
    for (int i = 0; i < 6; ++i) { send("engine.temperature", i & 1 ? "{\"temperature\":{\"engine\":88,\"oil\":91}}" : "{\"temperature\":{\"engine\":87,\"oil\":92}}"); run(500); }
    CHECK(frames() == graph);
    send("engine.temperature", "{\"temperature\":{\"engine\":88,\"oil\":93}}"); run(300);
    press(21); run(800);
    for (int i = 0; i < 500; ++i) send("engine.temperature", i & 1 ? "{\"temperature\":{\"engine\":88,\"oil\":94}}" : "мусор вместо JSON и очень длинная строка, которая не помещается в отведённое место, потому что её длина больше, чем плагин готов хранить для одного значения, и это не должно ничего сломать");
    run(1200);
    CHECK(frames() > graph + 1 && frames() <= graph + 3);   // 500 сообщений не дают потока кадров; пик масла может прийти следующим кадром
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
    CHECK(waitpid(-1, 0, WNOHANG) == -1 && access((dir + "/shared").c_str(), F_OK));   // ни процесса, ни памяти не осталось
    CHECK(text("plugin/tries") == "0" && text("plugin/proven") == "yes\n");             // версия проработала: отметки загрузчику

}

static void crashes() {
    bmw::PluginApp* a;
    copy("assets.bin", "plugin/assets.bin"); program("nbt_sensors");
    a = create(); setFocus(true); run(700); empty = last(); CHECK(!empty.empty());
    pluginAppInfo.destroy(a);
    // программа рисования погибает: iDrive жив, на экране "Нет данных", потом всё само возвращается
    reset(); unlink((dir + "/plugin/tries").c_str()); spawned = 0;
    a = create(); setFocus(true); run(3600);
    CHECK(text("plugin/tries").empty() || text("plugin/tries") == "0");
    send("engine.temperature", "{\"temperature\":{\"engine\":88,\"oil\":93}}"); run(1500);
    const std::string good = last();
    CHECK(good != empty && spawned == 1);
    kill(lastPid, SIGKILL); run(300);
    CHECK(last() == empty);
    run(2500);
    CHECK(spawned == 2 && last() != empty && alive(lastPid));   // данные вернулись, хотя машина их не повторяла
    kill(lastPid, SIGSTOP); run(4500);                          // зависла
    CHECK(spawned == 3 && last() != empty);
    for (int i = 0; i < 6; ++i) { if (alive(lastPid)) kill(lastPid, SIGKILL); run(1500); }
    CHECK(spawned == 4 && last() == empty);                     // после трёх перезапусков сдаётся до следующего включения
    setFocus(false); run(200); setFocus(true); run(300);
    CHECK(last() == empty);
    pluginAppInfo.destroy(a);

}

// Поддельный шлюз и коробка: отвечает на questions вопросов, затем молчит. Чужие вопросы записывает.
static int gateway(int port, int questions) {
    const pid_t p = fork();
    if (p) { usleep(200000); return p; }
    int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a = sockaddr_in();
    a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (sockaddr*)&a, sizeof a) || listen(s, 4)) _exit(1);
    for (int asked = 0;;) {
        const int c = accept(s, 0, 0);
        unsigned char b[64];
        for (int n; (n = recv(c, b, sizeof b, 0)) > 0;) {
            FILE* f = fopen("gateway.log", "a");
            for (int i = 0; i < n; ++i) fprintf(f, "%02x", b[i]);
            fprintf(f, "\n"); fclose(f);
            if (n != 11 || ++asked > questions) continue;
            static const unsigned char part1[] = {0, 0, 0, 5, 0, 2, 0xf4, 0x18, 0x22, 0xda, 0x12, 0, 0, 0, 5, 0, 1, 0x18, 0xf4, 0x7f, 0x22, 0x78, 0, 0, 0, 7, 0, 1, 0x18}, part2[] = {0xf4, 0x62, 0xda, 0x12, 0, 0x60};
            send(c, part1, sizeof part1, 0); usleep(150000); send(c, part2, sizeof part2, 0);
        }
        close(c);
    }
}
static void config(const char* text) { FILE* f = fopen("plugin/gearbox.cfg", "w"); fputs(text, f); fclose(f); }
static bool said(const char* what) { return text("nbt-sensors-svc.log").find(what) != std::string::npos; }
static void gearbox() {
    bmw::PluginApp* a;
    FILE* f;
    copy("assets.bin", "plugin/assets.bin"); program("nbt_sensors");
    config("127.0.0.1 16801 da12 0 2 100 -48\n");
    int g = gateway(16801, 2);
    a = create(); run(3600);
    send("engine.temperature", "{\"temperature\":{\"engine\":88,\"oil\":93}}"); run(1500);
    CHECK(text("gateway.log").empty());                       // страница закрыта: коробку не тревожим
    setFocus(true); run(2500);
    CHECK(text("gateway.log").empty());                       // двигатель не работает: тоже
    send("engine.RPMSpeed", "{\"RPMSpeed\":700}"); run(2500);
    const std::string some = last("p-gearbox.png");
    CHECK(text("gateway.log").find("000000050001f41822da12") == 0 && said("gearbox: first answer, C 48"));
    run(6500);                                                // третий вопрос без ответа
    send("engine.temperature", "{\"temperature\":{\"engine\":88,\"oil\":93}}"); run(500);
    CHECK(alive(lastPid) && last() != some);                  // число пропало, а не застыло
    CHECK(said("gearbox: connected, but silent"));
    setFocus(false); run(1000);
    const std::string before = text("gateway.log"); run(4000);
    CHECK(text("gateway.log") == before);
    for (size_t i = 0; i < before.size(); i += 23) CHECK(before.compare(i, 22, "000000050001f41822da12") == 0);   // ушли только вопросы
    pluginAppInfo.destroy(a);
    kill(g, SIGKILL); waitpid(g, 0, 0);

    // шлюз сменил адрес, на общий вопрос никто не отвечает: находим его среди соседей по сети; первый сосед не шлюз
    config("127.0.0.77 16802 da12 0 2 100 -48\n");
    { static const unsigned char arp[] = {1, 2, 3, 16, 2, 0, 0, 127, 0, 0, 78, 0, 0, 0, 0, 0, 0, 0, 0, 9, 16, 2, 0, 0, 127, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 5, 5};
      f = fopen("neighbours", "wb"); fwrite(arp, 1, sizeof arp, f); fclose(f); }
    g = gateway(16802, 100);
    reset(); a = create(); setFocus(true); run(3600);
    send("engine.RPMSpeed", "{\"RPMSpeed\":700}"); run(7000);
    CHECK(said("gearbox: no connection to") && said("gearbox: first answer, C 48"));
    // шлюз пропал и вернулся: пробуем снова через секунды, а не через минуты
    kill(g, SIGKILL); waitpid(g, 0, 0); run(6000);
    send("engine.RPMSpeed", "{\"RPMSpeed\":710}");
    unlink("gateway.log"); g = gateway(16802, 100); run(9000);
    CHECK(text("gateway.log").size() > 20 && said("gearbox: answers again"));
    pluginAppInfo.destroy(a);
    kill(g, SIGKILL); waitpid(g, 0, 0);
    unlink("neighbours"); unlink("plugin/gearbox.cfg");

    // рекорд записан сразу, читается при следующем включении, без нового рекорда файл не трогаем
    reset(); a = create(); run(3600);
    CHECK(access("best", F_OK));
    for (int v = 0; v <= 110; v += 10) { char j[40]; snprintf(j, sizeof j, "{\"speedActual\":%d}", v); send("driving.speedActual", j); run(300); }
    run(1200);
    const std::string best = text("best");
    CHECK(best.size() > 5 && best[0] == '3' && best.find(" 0\n") != std::string::npos && access("best.tmp", F_OK));
    pluginAppInfo.destroy(a);
    CHECK(!unlink("best")); f = fopen("best", "w"); fputs("2.90 0\n", f); fclose(f);
    reset(); a = create(); run(3600);
    CHECK(text("nbt-sensors-svc.log").find("records loaded") != std::string::npos);
    for (int v = 0; v <= 110; v += 10) { char j[40]; snprintf(j, sizeof j, "{\"speedActual\":%d}", v); send("driving.speedActual", j); run(300); }
    run(1200); CHECK(text("best") == "2.90 0\n");
    pluginAppInfo.destroy(a);
}

static void damage() {
    bmw::PluginApp* a;
    copy("assets.bin", "plugin/assets.bin");
    // вместо программы мусор
    reset(); spawned = 0; program("synthetic.log");
    a = create(); setFocus(true); run(6000);
    CHECK(a && spawned == 4 && frames() == 0);
    CHECK(text("plugin/tries").empty() && text("plugin/proven").empty());   // рисовать не может: рабочей не считаем, будет откат
    pluginAppInfo.destroy(a);
    program("nbt_sensors");

    // iDrive исчез, не попрощавшись: программа уходит сама
    reset(); a = create(); run(500);
    const int orphan = lastPid;
    CHECK(alive(orphan));
    usleep(3500000);
    CHECK(!alive(orphan));
    pluginAppInfo.destroy(a);

    // шины
    program("nbt_sensors"); tyres("0123", 20);
    reset(); a = create(); setFocus(true); run(3600);
    send("engine.temperature", "{\"temperature\":{\"engine\":88,\"oil\":93}}"); run(1500);
    const std::string none = last();
    CHECK(text("nbt-sensors-svc.log").find("tyres: iDrive has not opened them yet") != std::string::npos);
    monitorPointer = monitor; run(3000);
    const std::string some = last("p-tyres.png");
    CHECK(some != none && text("nbt-sensors-svc.log").find("tyres, raw: 60 61 62 63 / 24 25 26 27") != std::string::npos);
    const size_t same = frames(); run(2500); CHECK(frames() == same);     // не меняются: не рисуем
    send("sensors.battery", "{\"battery\":255}");                        // iDrive ещё говорит: числа не забываем
    monitor[0] = 5; run(3000); CHECK(last() == none);                    // объект стал чужим: снова "--"
    send("sensors.battery", "{\"battery\":255}");
    monitorPointer = (unsigned*)16; run(3000); CHECK(last() == none && alive(lastPid));   // адрес в никуда: программа жива
    pluginAppInfo.destroy(a);
    unlink((dir + "/plugin/tyres.cfg").c_str());

    // долгая тишина: числа убираем, но с первым же сообщением возвращаем все, а не только изменившееся
    reset(); a = create(); setFocus(true); run(3600);
    send("engine.temperature", "{\"temperature\":{\"engine\":88,\"oil\":93}}"); send("sensors.battery", "{\"battery\":61}"); run(1500);
    const std::string full = last();
    run(3500); CHECK(last() == full);
    run(8500); CHECK(last() != full);
    send("driving.speedActual", "{\"speedActual\":3}"); run(1500);
    CHECK(last("p-back.png") == full);
    pluginAppInfo.destroy(a);

    // демо-запись вместо машины
    reset(); copy("synthetic.log", "nbt-sensors-demo.log");
    a = create(); run(200); setFocus(true); run(4500);
    CHECK(frames() >= 3);
    last("p-demo.png");
    pluginAppInfo.destroy(a);
    unlink((dir + "/nbt-sensors-demo.log").c_str());

    // ресурсы испорчены: пустая страница, но iDrive жив
    reset(); { FILE* f = fopen((dir + "/plugin/assets.bin").c_str(), "wb"); fputs("NBTS junk", f); fclose(f); }
    a = create(); CHECK(a != 0); run(300); setFocus(true); send("engine.temperature", "{}"); run(1500);
    CHECK(frames() == 0);
    pluginAppInfo.destroy(a);
    reset(); unlink((dir + "/plugin/assets.bin").c_str());
    a = create(); setFocus(true); run(300); CHECK(a && frames() == 0); pluginAppInfo.destroy(a);
    CHECK(apps == 0);
}
