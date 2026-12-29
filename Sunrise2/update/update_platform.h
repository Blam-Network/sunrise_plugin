// What the updater core (https.cpp, release.cpp, update.cpp) needs from the
// system it runs on. console.cpp implements it for the Xbox 360;
// tests/update/platform_posix.cpp implements it for the host test harness, so
// the TLS, HTTP and release parsing code runs the same way in both.

#ifndef SUNRISE_UPDATE_PLATFORM_H
#define SUNRISE_UPDATE_PLATFORM_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Opens a TCP connection to Host (a DNS name) on Port. Returns a socket
// handle, or -1.
long UpdConnect(const char *Host, unsigned short Port);
// Sends or receives up to Length bytes. Returns the count, 0 when the peer
// closed the connection (receive only), or -1 on an error or a timeout.
int UpdSend(long Socket, const unsigned char *Data, size_t Length);
int UpdRecv(long Socket, unsigned char *Data, size_t Length);
void UpdClose(long Socket);

// Fills Data with cryptographically strong random bytes.
void UpdRandom(unsigned char *Data, size_t Length);

// The current UTC time for certificate checks, as BearSSL counts it: days
// since January 1st of year 0 (proleptic Gregorian) and seconds in the day.
void UpdNow(unsigned long *Days, unsigned long *Seconds);

void *UpdAlloc(size_t Size);
void UpdFree(void *Pointer);

// Writes a line to the debug output (printf format, no newline needed).
void UpdLog(const char *Format, ...);

#ifdef __cplusplus
}
#endif

#endif
