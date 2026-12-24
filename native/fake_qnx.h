// Часы QNX для проверки на ПК (32-битный Linux)
#include <stdint.h>
#include <sys/syscall.h>
#include <unistd.h>
extern "C" int ClockTime(int id, const uint64_t*, uint64_t* get) {
    long t[2] = {0, 0};
    syscall(265, 1, t);   // clock_gettime, CLOCK_MONOTONIC, i386
    *get = id == 2 ? t[0] * 1000000000ull + t[1] : 0;
    return 0;
}
