#ifndef _NES_STRING_H
#define _NES_STRING_H
#include "../../../../../user/string.h"
void *memmove(void *dst, const void *src, size_t n);
void *memchr(const void *s, int c, size_t n);
char *strncat(char *dst, const char *src, size_t n);
#endif
