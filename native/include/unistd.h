#ifndef NBTS_UNISTD_H
#define NBTS_UNISTD_H
#include <stddef.h>
#define F_OK 0
int access(const char *, int);
int close(int);
int fsync(int);
int read(int, void *, size_t);
int write(int, const void *, size_t);
#endif
