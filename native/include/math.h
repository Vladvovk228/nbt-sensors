#ifndef NBTS_MATH_H
#define NBTS_MATH_H
/* Без libm: корень и модуль даёт процессор, округление своё (числа на экране далеки от 2^52) */
static inline double fabs(double x) { return __builtin_fabs(x); }
static inline double sqrt(double x) { return __builtin_sqrt(x); }
static inline double floor(double x) { const double t = (double)(long long)x; return t > x ? t - 1 : t; }
static inline double ceil(double x) { const double t = (double)(long long)x; return t < x ? t + 1 : t; }
#endif
