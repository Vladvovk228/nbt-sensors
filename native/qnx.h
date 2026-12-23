/* Немного из QNX 6.5 (libc.so.3), чего нет в include/ */
#ifndef NBTS_QNX_H
#define NBTS_QNX_H
#include <stdint.h>
extern "C" {
typedef int pthread_t;
struct pthread_mutex_t { uint32_t storage[8]; };   /* в QNX занято 8 байт, запас безвреден */
int pthread_create(pthread_t*, const void*, void* (*)(void*), void*);
int pthread_join(pthread_t, void**);
int pthread_mutex_init(pthread_mutex_t*, const void*);
int pthread_mutex_lock(pthread_mutex_t*);
int pthread_mutex_unlock(pthread_mutex_t*);
int usleep(unsigned);
int ClockTime(int id, const uint64_t* set, uint64_t* get);   /* нс; 2: время с запуска */
}
#endif
