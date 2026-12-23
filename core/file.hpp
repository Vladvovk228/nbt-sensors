// Файл целиком в память. Освобождать free().
#ifndef NBTS_FILE_HPP
#define NBTS_FILE_HPP
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
namespace nbts {
inline uint8_t* readFile(const char* path, size_t* size) {
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    uint8_t* p = 0;
    long n = -1;
    if (!fseek(f, 0, SEEK_END) && (n = ftell(f)) > 0 && n < 64 * 1048576L && !fseek(f, 0, SEEK_SET)) p = (uint8_t*)malloc(n);
    if (p && fread(p, 1, n, f) != (size_t)n) { free(p); p = 0; }
    fclose(f);
    *size = p ? n : 0;
    return p;
}
}
#endif
