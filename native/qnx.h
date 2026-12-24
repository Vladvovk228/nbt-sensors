/* Немного из QNX 6.5 (libc.so.3), чего нет в include/. Числа: заголовки openqnx; функции есть в прошивке NBT.
 * NBTS_FAKE: сборка для проверки на ПК (Linux), там числа другие. */
#ifndef NBTS_QNX_H
#define NBTS_QNX_H
#include <stddef.h>
#include <stdint.h>
#ifdef NBTS_FAKE
enum { kWriteOnly = 1, kReadWrite = 2, kCreate = 0x40, kTruncate = 0x200, kProtRW = 3, kNoHang = 1 };
typedef long long off_type;
#define NBTS_MEMORY "/proc/%d/mem"
#else
enum { kWriteOnly = 1, kReadWrite = 2, kCreate = 0x100, kTruncate = 0x200, kProtRW = 0x300, kNoHang = 0x40 };
typedef long off_type;
#define NBTS_MEMORY "/proc/%d/as"   /* память процесса; открываем только для чтения */
#endif
enum { kMapShared = 1, kSigKill = 9 };
/* struct inheritance из spawn.h; хвост с запасом, нули там означают "не задано" */
struct Inheritance { unsigned long flags; int group; uint32_t mask[2], defaults[2], rest[24]; };
enum { kSpawnNewGroup = 1, kSpawnSetMask = 2, kSpawnSetDefaults = 4 };
extern "C" {
int open(const char*, int, ...);
int close(int);
int ftruncate(int, off_type);
int unlink(const char*);
int rename(const char*, const char*);
void* mmap(void*, size_t, int, int, int, off_type);
int munmap(void*, size_t);
int spawn(const char* path, int fds, const int* map, const Inheritance*, char* const argv[], char* const envp[]);
int waitpid(int, int*, int);
int getpid();
off_type lseek(int, off_type, int);
int read(int, void*, size_t);
int kill(int, int);
void (*signal(int, void (*)(int)))(int);
int usleep(unsigned);
int ClockTime(int id, const uint64_t* set, uint64_t* get);   /* нс; 2: время с запуска */
}
inline long long nowMs() { uint64_t n = 0; ClockTime(2, 0, &n); return (long long)(n / 1000000); }
#endif
