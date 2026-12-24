#ifndef NBTS_DLFCN_H
#define NBTS_DLFCN_H
#define RTLD_NOW 0x0002
#define RTLD_LOCAL 0x0200
void *dlopen(const char *, int);
void *dlsym(void *, const char *);
#endif
