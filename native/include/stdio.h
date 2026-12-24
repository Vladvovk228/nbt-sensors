/* Минимальные заголовки libc.so.3 (QNX 6.5, x86). Заголовки Linux брать нельзя: числа и структуры другие. */
#ifndef NBTS_STDIO_H
#define NBTS_STDIO_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct nbts_FILE FILE;
#define SEEK_SET 0
#define SEEK_END 2
FILE* fopen(const char*, const char*);
int fclose(FILE*);
size_t fread(void*, size_t, size_t, FILE*);
int fseek(FILE*, long, int);
long ftell(FILE*);
char* fgets(char*, int, FILE*);
int fprintf(FILE*, const char*, ...) __attribute__((format(printf, 2, 3)));
int rename(const char*, const char*);
int snprintf(char*, size_t, const char*, ...) __attribute__((format(printf, 3, 4)));
#ifdef __cplusplus
}
#endif
#endif
