// Связь с коробкой из NBT: шлюз машины, порт 6801. Ничего не ждёт: каждый вызов poll делает сколько может и возвращается.
// Спрашиваем раз в 5 секунд, только пока открыта страница и машина не спит. Не ответили: число убираем, повтор через 30 с и
// дальше реже, до 5 минут. Адрес шлюза бывает новым: тогда ищем его так же, как это делают программы BMW.
#ifndef NBTS_GEARBOX_LINK_HPP
#define NBTS_GEARBOX_LINK_HPP

#include "../core/app.hpp"
#include "../core/gearbox.hpp"
#include "shared.hpp"

#ifndef NBTS_GEARBOX_MS
#define NBTS_GEARBOX_MS 5000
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
}

namespace nbts {

class GearboxLink {
public:
    GearboxLink() : s_(-1), state_(kIdle), got_(0), next_(0), deadline_(0), value_(-1), pause_(kPause), failures_(0), answered_(false) {}

    void open(const char* config) { q_.parse(config); }

    void poll(long long now, bool wanted, App& app, Log& log) {
        if (!q_.did) return;
        if (value_ >= 0 && now - value_ > 3 * NBTS_GEARBOX_MS) { value_ = -1; app.gearbox(false, 0); }   // старое число не держим
        if (!wanted) { if (s_ >= 0) drop(); return; }
        if (state_ == kIdle) {
            if (now < next_) return;
            if (s_ < 0 && !dial()) { fail(now, app, log); return; }
            state_ = kSend;
            deadline_ = now + kTimeout;
        }
        if (state_ == kFind) { find(now, app, log); return; }
        if (state_ == kSend) {   // не ушло: связь ещё устанавливается
            uint8_t b[11];
            q_.question(b);
            const int n = send(s_, b, sizeof b, kQuietSend);
            if (n == (int)sizeof b) { state_ = kWait; got_ = 0; }
            else if (n > 0) { fail(now, app, log); return; }
        }
        if (state_ == kWait) {
            const int n = recv(s_, in_ + got_, sizeof in_ - got_, 0);
            if (n > 0) got_ += n;
            if (n == 0) { fail(now, app, log); return; }   // шлюз закрыл связь
            for (;;) {
                double c = 0;
                const GearboxQuery::Answer a = q_.answer(in_, got_, &c);
                if (a == GearboxQuery::kMore) break;
                if (a == GearboxQuery::kNo) { fail(now, app, log); return; }
                if (a == GearboxQuery::kPing) { const uint8_t alive[7] = {0, 0, 0, 1, 0, 0x13, GearboxQuery::kTester}; send(s_, alive, sizeof alive, kQuietSend); }
                const size_t used = GearboxQuery::frame(in_);
                memmove(in_, in_ + used, got_ - used);
                got_ -= used;
                if (a == GearboxQuery::kValue) {
                    app.gearbox(true, c);
                    if (!answered_) log("gearbox: first answer, C", (long)c);
                    answered_ = true; failures_ = 0; pause_ = kPause;
                    value_ = now; next_ = now + NBTS_GEARBOX_MS; state_ = kIdle;
                    return;
                }
            }
        }
        if (now > deadline_) fail(now, app, log);
    }

private:
#ifdef NBTS_FAKE
    enum { kNonBlock = 0x800, kLevel = 1, kBroadcast = 6, kQuietSend = 0x4000 };
#else
    enum { kNonBlock = 0x80, kLevel = 0xFFFF, kBroadcast = 0x20, kQuietSend = 0 };
#endif
    enum { kInet = 2, kStream = 1, kDatagram = 2, kSetFlags = 4, kTimeout = 3000, kPause = 30000, kMaxPause = 300000 };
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
    bool make(int kind) {
        s_ = socket(kInet, kind, 0);
        return s_ >= 0 && fcntl(s_, kSetFlags, kNonBlock) >= 0;
    }
    bool dial() {
        uint8_t ip[4] = {0, 0, 0, 0};
        int k = 0;
        for (const char* p = q_.ip; *p && k < 4; ++p) if (*p == '.') ++k; else ip[k] = (uint8_t)(ip[k] * 10 + (*p - '0'));
        if (!make(kStream)) return false;
        const Address a = address(ip, q_.port);
        connect(s_, &a, sizeof a);   // не ждём: готовность покажет первая отправка
        return true;
    }
    void find(long long now, App& app, Log& log) {
        uint8_t b[8];
        Address from;
        unsigned size = sizeof from;
        for (int i = 0; i < 8; ++i) {
            size = sizeof from;
            if (recvfrom(s_, b, sizeof b, 0, &from, &size) < 0) break;
            const uint8_t* ip = from.b + 4;
            if (ip[0] != 169 || ip[1] != 254 || (ip[2] == 199 && ip[3] == 99)) continue;   // себя не считаем
            snprintf(q_.ip, sizeof q_.ip, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
            log("gearbox: gateway found, last byte", ip[3]);
            drop();
            next_ = now;
            return;
        }
        if (now > deadline_) { drop(); wait(now); }
        (void)app;
    }
    void drop() { if (s_ >= 0) close(s_); s_ = -1; state_ = kIdle; got_ = 0; }
    void wait(long long now) { next_ = now + pause_; pause_ = pause_ * 2 > kMaxPause ? (int)kMaxPause : pause_ * 2; }
    void fail(long long now, App& app, Log& log) {
        drop();
        if (value_ >= 0) { value_ = -1; app.gearbox(false, 0); }
        if (++failures_ <= 5) log("gearbox: no answer, failures", failures_);
        if (failures_ % 2 && make(kDatagram)) {   // через раз: не сменил ли шлюз адрес
            const int yes = 1;
            static const uint8_t all[4] = {169, 254, 255, 255}, who[6] = {0, 0, 0, 0, 0, 0x11};
            const Address a = address(all, 6811);
            setsockopt(s_, kLevel, kBroadcast, &yes, sizeof yes);
            sendto(s_, who, sizeof who, 0, &a, sizeof a);
            state_ = kFind;
            deadline_ = now + kTimeout;
            return;
        }
        drop();
        wait(now);
    }

    GearboxQuery q_;
    int s_;
    State state_;
    uint8_t in_[GearboxQuery::kMaxFrame + 64];
    size_t got_;
    long long next_, deadline_, value_;
    int pause_, failures_;
    bool answered_;
};

}   // namespace nbts
#endif
