// Фишки экрана: прогрев двигателя, пики температур за поездку, замер разгона.
#ifndef NBTS_TRIP_HPP
#define NBTS_TRIP_HPP

#include "telemetry.hpp"

namespace nbts {

// Прогрев считаем по МАСЛУ: ОЖ горячая уже через несколько минут, а масло ещё нет.
// По записи с 535i (24.12.2026, на улице 3.5): антифриз прошёл 60 градусов на 6-й минуте, масло на 7-й, 80 градусов
// масло набрало за 13 минут. Порог 80 выбрал владелец.
class Warmup {
public:
    enum State { kNoData, kColdOil, kWarming, kReady };
    enum { kWarmFrom = 60, kReadyFrom = 80, kReadyLost = 75, kWatchMs = 30000, kStuckMs = 120000, kGapMs = 15000 };

    Warmup() : state_(kNoData), seen_(false), from_(0), max_(0), start_(0), rise_(0), last_(0) {}

    State update(const Value& oil, long long ms) {
        if (!oil.ok) { seen_ = false; return state_ = kNoData; }
        state_ = oil.v >= kReadyFrom || (state_ == kReady && oil.v >= kReadyLost) ? kReady
               : oil.v >= kWarmFrom ? kWarming : kColdOil;
        if (!seen_ || ms - last_ > kGapMs || oil.v < from_) { seen_ = true; from_ = max_ = oil.v; start_ = rise_ = last_ = ms; left_ = Value(); }
        else if (oil.v > max_) { max_ = oil.v; rise_ = ms; }
        forecast(oil.v, ms, (ms - last_) / 1000.0);
        last_ = ms;
        return state_;
    }
    State state() const { return state_; }

    // Сколько секунд осталось. Нет данных или масло не греется: ok == false.
    Value secondsLeft() const { return left_; }

private:
    // Масло греется всё медленнее, как будто приближается к kGoal. Быстроту берём из наблюдения с начала прогрева, а пока оно
    // короткое, подмешиваем обычную (kUsual, вес kWeight секунд). Подобрано по записи с 535i (24.12.2026): ошибка от -7 до
    // +111 с, на минуту вперёд почти точно. Запись одна, в другую погоду ошибка может быть больше.
    void forecast(double v, long long ms, double step) {
        static const double kGoal = 95, kUsual = 1 / 450.0, kWeight = 180;
        if ((state_ != kColdOil && state_ != kWarming) || ms - start_ < kWatchMs || max_ - from_ < 2 || ms - rise_ > kStuckMs) { left_ = Value(); return; }
        const double watched = (ms - start_) / 1000.0;
        const double rate = (kWeight * kUsual + ln((kGoal - from_) / (kGoal - v))) / (kWeight + watched);
        const double now = ln((kGoal - v) / (kGoal - kReadyFrom)) / rate;
        const double shown = left_.ok ? left_.v - step : now;   // идёт вниз, как часы, и плавно поправляется
        const double next = shown + (now - shown) * (left_.ok ? (step < 30 ? step / 30 : 1) : 1);
        left_.set(next < 0 ? 0 : next);
    }
    // Натуральный логарифм без libm (в плагине её нет). x от 0.05 до 20 с запасом.
    static double ln(double x) {
        int twos = 0;
        while (x > 1.5) { x /= 2; ++twos; }
        while (x < 0.75) { x *= 2; --twos; }
        const double y = (x - 1) / (x + 1), q = y * y;
        return 2 * y * (1 + q * (1 / 3.0 + q * (1 / 5.0 + q * (1 / 7.0 + q / 9)))) + twos * 0.6931471805599453;
    }

    State state_;
    bool seen_;
    double from_, max_;
    long long start_, rise_, last_;
    Value left_;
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
