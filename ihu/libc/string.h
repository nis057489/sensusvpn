/* string.h for the IHU build: the five functions the SDK's crt0 provides. */
#ifndef ST_STRING_H
#define ST_STRING_H
#include <stddef.h>
void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
/* for lwIP */
static inline int strncmp(const char *a, const char *b, size_t n)
{
  for (; n; a++, b++, n--) if (*a != *b || !*a) return (unsigned char)*a - (unsigned char)*b;
  return 0;
}
#endif
