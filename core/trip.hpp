// Фишки экрана: прогрев двигателя, пики температур за поездку, замер разгона.
#ifndef NBTS_TRIP_HPP
#define NBTS_TRIP_HPP

#include "telemetry.hpp"

namespace nbts {

// Прогрев считаем по МАСЛУ: ОЖ горячая уже через несколько минут, а масло ещё нет.
// Пороги для N55 временные: уточнить по записи с машины.
class Warmup {
public:
    enum State { kNoData, kColdOil, kWarming, kReady };
    enum { kWarmFrom = 60, kReadyFrom = 80, kReadyLost = 75, kSpanMs = 60000, kStepMs = 5000, kN = kSpanMs / kStepMs + 1 };

    Warmup() : state_(kNoData), n_(0) {}

    State update(const Value& oil, long long ms) {
        if (!oil.ok) { n_ = 0; return state_ = kNoData; }
        state_ = oil.v >= kReadyFrom || (state_ == kReady && oil.v >= kReadyLost) ? kReady
               : oil.v >= kWarmFrom ? kWarming : kColdOil;
        if (!n_ || ms - t_[n_ - 1] >= kStepMs) {
            if (n_ && ms - t_[n_ - 1] > 3 * kStepMs) n_ = 0;
            if (n_ == kN) {
                for (int i = 1; i < kN; ++i) { t_[i - 1] = t_[i]; v_[i - 1] = v_[i]; }
                --n_;
            }
            t_[n_] = ms; v_[n_++] = oil.v;
        }
        return state_;
    }
    State state() const { return state_; }

    // Сколько секунд осталось, по скорости нагрева за последнюю минуту. Нет данных или масло не греется: ok == false.
    Value secondsLeft() const {
        Value r;
        if (state_ != kColdOil && state_ != kWarming) return r;
        if (n_ < 7) return r;   // меньше 30 с наблюдения
        const double rate = (v_[n_ - 1] - v_[0]) / ((t_[n_ - 1] - t_[0]) / 1000.0);
        if (rate < 0.02) return r;
        const double s = (kReadyFrom - v_[n_ - 1]) / rate;
        if (s <= 3600) r.set(s < 0 ? 0 : s);
        return r;
    }

private:
    State state_;
    long long t_[kN];
    double v_[kN];
    int n_;
};

// Наибольшее значение за поездку и когда оно было. Потеря связи пики не стирает, только новая поездка.
struct Peak {
    Value max;
    long long atMs;
    Peak() : atMs(0) {}
    void update(const Value& v, long long ms) {
        if (v.ok && (!max.ok || v.v > max.v)) { max = v; atMs = ms; }
    }
    void newTrip() { max.clear(); atMs = 0; }
};

// Замер разгона from..to км/ч. Моменты пересечения скоростей считаются между отсчётами.
class Sprint {
public:
    Sprint(double from, double to) : from_(from), to_(to), running_(false), have_(false), first_(false), prevMs_(0),
                                     startMs_(0), prev_(0), top_(0) {}

    // Каждое новое значение скорости. true: замер только что завершён, результат в last.
    bool onSpeed(double v, long long ms) {
        const bool had = have_;
        const double p = prev_;
        const long long pm = prevMs_;
        if (had && ms <= pm) return false;
        prev_ = v; prevMs_ = ms; have_ = true;
        if (!had) return false;

        if (running_) {
            if (first_) {   // момент старта с места: продолжаем прямую по двум первым отсчётам назад до нуля
                first_ = false;
                if (v > p) {
                    const double t0 = pm - p * (ms - pm) / (v - p);
                    if (t0 > startMs_) startMs_ = (long long)t0;   // не раньше последнего отсчёта "стоим"
                } else startMs_ = pm;
            }
            if (v > top_) top_ = v;
            if (v < top_ - 3 || ms - pm > 2000 || ms - startMs_ > 60000) running_ = false;   // сброс газа, пропуск данных
            else if (v >= to_) {
                running_ = false;
                last.set((cross(p, pm, v, ms, to_) - startMs_) / 1000.0);
                if (!best.ok || last.v < best.v) best = last;
                return true;
            }
        } else if (from_ <= 0) {
            if (p < 0.5 && v >= 0.5) { running_ = first_ = true; startMs_ = pm; top_ = v; }
        } else if (p < from_ && v >= from_ && v < to_ && ms - pm <= 2000) {
            running_ = true; first_ = false; startMs_ = (long long)cross(p, pm, v, ms, from_); top_ = v;
        }
        return false;
    }
    void sourceLost() { running_ = have_ = false; }
    bool running() const { return running_; }

    Value last, best;

private:
    static double cross(double a, long long at, double b, long long bt, double x) { return at + (x - a) / (b - a) * (bt - at); }
    double from_, to_;
    bool running_, have_, first_;
    long long prevMs_, startMs_;
    double prev_, top_;
};

}   // namespace nbts
#endif
