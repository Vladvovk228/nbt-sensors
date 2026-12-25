// Лучшие замеры в файле: "5.68 14.40" (0: ещё не было). Пишется только при новом рекорде.
#ifndef NBTS_RECORDS_HPP
#define NBTS_RECORDS_HPP

#include "app.hpp"

namespace nbts {

inline bool plausible(double s) { return s >= 2 && s <= 60; }

// false: рекордов нет
inline bool saveRecords(const App& a, char* o, size_t size) {
    const Value *const v[2] = {&a.s100.best, &a.s200.best};
    char t[2][16];
    bool any = false;
    for (int i = 0; i < 2; ++i) {
        const bool ok = v[i]->ok && plausible(v[i]->v);
        if (ok) snprintf(t[i], sizeof t[i], "%.2f", v[i]->v); else snprintf(t[i], sizeof t[i], "0");
        any = any || ok;
    }
    if (any) snprintf(o, size, "%s %s\n", t[0], t[1]);
    return any;
}

inline bool loadRecords(const char* s, App& a) {
    const char *e, *f;
    const double x = parseNumber(s, &e);
    if (e == s || *e != ' ') return false;
    const double y = parseNumber(e + 1, &f);
    if (f == e + 1) return false;
    if (plausible(x)) a.s100.best.set(x);
    if (plausible(y)) a.s200.best.set(y);
    return plausible(x) || plausible(y);
}

}   // namespace nbts
#endif
