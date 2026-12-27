/* stdlib.h for the IHU build: one function for lwIP. */
#ifndef ST_STDLIB_H
#define ST_STDLIB_H
#include <stddef.h>
static inline int atoi(const char *s) { int n = 0; while (*s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0'); return n; }
#endif
