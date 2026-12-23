#include <math.h>
#include <stdio.h>
static int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++bad; } } while (0)
