// Связь с коробкой из NBT: шлюз машины, порт 6801. Ничего не ждёт: каждый вызов poll делает сколько может и возвращается.
// Спрашиваем раз в 5 секунд, только пока открыта страница, двигатель работает и машина не спит.
// Адрес шлюза меняется между включениями. Не ответил последний известный: спрашиваем всю сеть, как программы BMW, затем пробуем
// соседей из таблицы самой системы (ответ на общий вопрос мог задержать сетевой фильтр NBT). Не нашёлся: снова через 15 секунд.
#ifndef NBTS_GEARBOX_LINK_HPP
#define NBTS_GEARBOX_LINK_HPP

#include "../core/app.hpp"
#include "../core/gearbox.hpp"
#include "shared.hpp"

#ifndef NBTS_GEARBOX_MS
#define NBTS_GEARBOX_MS 5000
#endif
#ifndef NBTS_ASK_MS
#define NBTS_ASK_MS 3000      // столько ждём связи или ответа
#endif
#ifndef NBTS_PAUSE_MS
#define NBTS_PAUSE_MS 15000   // столько до нового круга, если шлюз не нашёлся
#endif

extern "C" {   // libsocket.so.3
int socket(int, int, int);
int connect(int, const void*, unsigned);
int send(int, const void*, size_t, int);
int recv(int, void*, size_t, int);
int sendto(int, const void*, size_t, int, const void*, unsigned);
int recvfrom(int, void*, size_t, int, void*, unsigned*);
int setsockopt(int, int, int, const void*, unsigned);
int fcntl(int, int, ...);
void* dlopen(const char*, int);
void* dlsym(void*, const char*);
}

namespace nbts {

class GearboxLink {
public:
    GearboxLink() : s_(-1), state_(kIdle), got_(0), next_(0), deadline_(0), value_(-1), step_(0), count_(0), lines_(0), open_(false), answered_(false), lost_(false) {}

    void open(const char* config) { q_.parse(config); memcpy(home_, q_.ip, sizeof home_); }

    void poll(long long now, bool wanted, App& app, Log& log) {
        if (!q_.did) return;
        if (value_ >= 0 && now - value_ > 3 * NBTS_GEARBOX_MS) { value_ = -1; app.gearbox(false, 0); }   // старое число не держим
        if (!wanted) { drop(); open_ = false; return; }
        if (!open_) { open_ = true; restart(now); }   // страницу открыли: спрашиваем сразу
        if (state_ == kIdle) {
            if (now < next_) return;
            if (s_ < 0 && !dial()) { fail(now, app, log, "gearbox: no socket"); return; }
            state_ = kSend;
            deadline_ = now + NBTS_ASK_MS;
        }
        if (state_ == kFind) { find(now, log); return; }
        if (state_ == kSend) {   // не ушло: связь ещё устанавливается
            uint8_t b[11];
            q_.question(b);
            const int n = send(s_, b, sizeof b, kQuietSend);
            if (n == (int)sizeof b) { state_ = kWait; got_ = 0; }
            else if (n > 0) { fail(now, app, log, "gearbox: question cut at"); return; }
        }
        if (state_ == kWait) {
            const int n = recv(s_, in_ + got_, sizeof in_ - got_, 0);
            if (n > 0) got_ += n;
            if (n == 0) { fail(now, app, log, "gearbox: closed by"); return; }
            for (;;) {
                double c = 0;
                const GearboxQuery::Answer a = q_.answer(in_, got_, &c);
                if (a == GearboxQuery::kMore) break;
                if (a == GearboxQuery::kNo) { fail(now, app, log, "gearbox: gateway refused"); return; }
                if (a == GearboxQuery::kPing) { const uint8_t alive[7] = {0, 0, 0, 1, 0, 0x13, GearboxQuery::kTester}; send(s_, alive, sizeof alive, kQuietSend); }
                if (a == GearboxQuery::kRefused) say(log, "gearbox: box refused, code", in_[10]);
                const size_t used = GearboxQuery::frame(in_);
                memmove(in_, in_ + used, got_ - used);
                got_ -= used;
                if (a == GearboxQuery::kValue) {
                    app.gearbox(true, c);
                    if (!answered_) log("gearbox: first answer, C", (long)c); else if (lost_) say(log, "gearbox: answers again, C", (long)c);
                    answered_ = true; lost_ = false; step_ = 0;
                    memcpy(home_, q_.ip, sizeof home_);
                    value_ = now;
                }
                if (a == GearboxQuery::kValue || a == GearboxQuery::kRefused) { next_ = now + NBTS_GEARBOX_MS; state_ = kIdle; return; }   // связь оставляем
            }
        }
        if (now > deadline_) fail(now, app, log, state_ == kSend ? "gearbox: no connection to" : "gearbox: connected, but silent");
    }

private:
#ifdef NBTS_FAKE
    enum { kNonBlock = 0x800, kLevel = 1, kBroadcast = 6, kQuietSend = 0x4000, kNet0 = 127, kNet1 = 0 };
#else
    enum { kNonBlock = 0x80, kLevel = 0xFFFF, kBroadcast = 0x20, kQuietSend = 0, kNet0 = 169, kNet1 = 254 };
#endif
    enum { kInet = 2, kStream = 1, kDatagram = 2, kSetFlags = 4, kMost = 8 };
    enum State { kIdle, kSend, kWait, kFind };

    struct Address { uint8_t b[16]; };   // sockaddr_in; у QNX первым байтом длина, у Linux семейство двумя байтами
    static Address address(const uint8_t ip[4], int port) {
        Address a;
        memset(&a, 0, sizeof a);
#ifdef NBTS_FAKE
        a.b[0] = kInet;
#else
        a.b[0] = sizeof a; a.b[1] = kInet;
#endif
        a.b[2] = (uint8_t)(port >> 8); a.b[3] = (uint8_t)port;
        memcpy(a.b + 4, ip, 4);
        return a;
    }
    void numbers(uint8_t ip[4]) const {
        memset(ip, 0, 4);
        int k = 0;
        for (const char* p = q_.ip; *p && k < 4; ++p) if (*p == '.') ++k; else ip[k] = (uint8_t)(ip[k] * 10 + (*p - '0'));
    }
    void use(const uint8_t ip[4]) { snprintf(q_.ip, sizeof q_.ip, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]); }
    bool make(int kind) {
        s_ = socket(kInet, kind, 0);
        return s_ >= 0 && fcntl(s_, kSetFlags, kNonBlock) >= 0;
    }
    bool dial() {
        uint8_t ip[4];
        numbers(ip);
        if (!make(kStream)) return false;
        const Address a = address(ip, q_.port);
        connect(s_, &a, sizeof a);   // не ждём: готовность покажет первая отправка
        return true;
    }
    bool ask(long long now) {   // вопрос всей сети: кто здесь шлюз
        static const uint8_t all[2][4] = {{169, 254, 255, 255}, {255, 255, 255, 255}}, who[6] = {0, 0, 0, 0, 0, 0x11};
        const int yes = 1;
        bool sent = false;
        if (make(kDatagram)) {
            setsockopt(s_, kLevel, kBroadcast, &yes, sizeof yes);
            for (int i = 0; i < 2; ++i) { const Address a = address(all[i], 6811); sent = sendto(s_, who, sizeof who, 0, &a, sizeof a) > 0 || sent; }
        }
        if (!sent) { drop(); return false; }
        state_ = kFind;
        deadline_ = now + NBTS_ASK_MS;
        return true;
    }
    void find(long long now, Log& log) {
        uint8_t b[8];
        Address from;
        for (int i = 0; i < 8; ++i) {
            unsigned size = sizeof from;
            if (recvfrom(s_, b, sizeof b, 0, &from, &size) < 0) break;
            const uint8_t* ip = from.b + 4;
            if (ip[0] != kNet0 || ip[1] != kNet1 || (ip[2] == 199 && ip[3] == 99)) continue;   // себя не считаем
            use(ip);
            say(log, "gearbox: gateway says it is", ip[2] * 1000L + ip[3]);
            drop();
            next_ = now;
            return;
        }
        if (now > deadline_) { say(log, "gearbox: nobody answered the search"); drop(); advance(now, log); }
    }
    static size_t table(uint8_t* out, size_t size) {   // соседи по сети, как их знает система
#ifdef NBTS_FAKE
        size_t n = 0;
        if (uint8_t* s = readFile(NBTS_RAM "/neighbours", &n)) { memcpy(out, s, n = n < size ? n : size); free(s); }
        return n;
#else
        typedef int (*Sysctl)(int*, unsigned, void*, size_t*, void*, size_t);
        void* lib = dlopen("libsocket.so.3", 2);   // функции может не быть: тогда просто обойдёмся
        const Sysctl call = lib ? (Sysctl)dlsym(lib, "sysctl") : 0;
        int what[6] = {4, 17, 0, kInet, 2, 0x400};   // CTL_NET, PF_ROUTE, 0, AF_INET, NET_RT_FLAGS, RTF_LLINFO
        size_t n = size;
        return call && call(what, 6, out, &n, 0, 0) == 0 && n <= size ? n : 0;
#endif
    }
    // Следующий, кого спросить: общий вопрос, затем соседи по очереди, затем пауза и всё сначала
    void advance(long long now, Log& log) {
        if (++step_ == 1) { if (ask(now)) return; ++step_; }
        if (step_ == 2) {
            static uint8_t t[8192];
            count_ = neighbours(t, table(t, sizeof t), kNet0, kNet1, near_, kMost);
            say(log, "gearbox: neighbours", count_);
        }
        if (step_ - 2 < count_) { use(near_[step_ - 2]); next_ = now; return; }
        restart(now + NBTS_PAUSE_MS);
    }
    void restart(long long when) { step_ = 0; next_ = when; memcpy(q_.ip, home_, sizeof home_); }
    void drop() { if (s_ >= 0) close(s_); s_ = -1; state_ = kIdle; got_ = 0; }
    void say(Log& log, const char* text, long value = 0) { if (lines_ < 40) { ++lines_; log(text, value); } }
    void fail(long long now, App& app, Log& log, const char* why) {
        uint8_t ip[4];
        numbers(ip);
        say(log, why, ip[2] * 1000L + ip[3]);
        drop();
        lost_ = true;
        if (value_ >= 0) { value_ = -1; app.gearbox(false, 0); }
        advance(now, log);
    }

    GearboxQuery q_;
    int s_;
    State state_;
    uint8_t in_[GearboxQuery::kMaxFrame + 64], near_[kMost][4];
    char home_[16];           // последний адрес, который отвечал
    size_t got_;
    long long next_, deadline_, value_;
    int step_, count_, lines_;
    bool open_, answered_, lost_;
};

}   // namespace nbts
#endif
