/*
 * The <string.h> that BearSSL and the updater (Sunrise2/update/) include. The console has no C library: these
 * functions are defined in Sunrise2/xf/xdk_compat.cpp.
 */
#ifndef SUNRISE_BEARSSL_STRING_H
#define SUNRISE_BEARSSL_STRING_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void *memcpy(void *Destination, const void *Source, size_t Count);
void *memmove(void *Destination, const void *Source, size_t Count);
void *memset(void *Destination, int Value, size_t Count);
int memcmp(const void *Left, const void *Right, size_t Count);
size_t strlen(const char *String);
int strcmp(const char *Left, const char *Right);

#ifdef __cplusplus
}
#endif

#endif
