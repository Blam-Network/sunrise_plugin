// update_platform.h for Linux, so the updater core can be tested off the console.

#include "../../Sunrise2/update/update_platform.h"

#include <netdb.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

// Seconds to add to the clock, so a test can pretend the clock is wrong.
long TestClockOffset = 0;

extern "C" long UpdConnect(const char *Host, unsigned short Port)
{
    char Service[8];
    snprintf(Service, sizeof(Service), "%u", Port);
    addrinfo Hints = {};
    Hints.ai_family = AF_INET;
    Hints.ai_socktype = SOCK_STREAM;
    addrinfo *Results = NULL;
    if (getaddrinfo(Host, Service, &Hints, &Results) != 0)
        return -1;
    int Socket = socket(AF_INET, SOCK_STREAM, 0);
    timeval Timeout = {30, 0};
    setsockopt(Socket, SOL_SOCKET, SO_RCVTIMEO, &Timeout, sizeof(Timeout));
    setsockopt(Socket, SOL_SOCKET, SO_SNDTIMEO, &Timeout, sizeof(Timeout));
    int Connected = connect(Socket, Results->ai_addr, Results->ai_addrlen);
    freeaddrinfo(Results);
    if (Connected != 0) {
        close(Socket);
        return -1;
    }
    return Socket;
}

extern "C" int UpdSend(long Socket, const unsigned char *Data, size_t Length)
{
    return (int)send((int)Socket, Data, Length, MSG_NOSIGNAL);
}

extern "C" int UpdRecv(long Socket, unsigned char *Data, size_t Length)
{
    return (int)recv((int)Socket, Data, Length, 0);
}

extern "C" void UpdClose(long Socket)
{
    if (Socket >= 0)
        close((int)Socket);
}

extern "C" void UpdRandom(unsigned char *Data, size_t Length)
{
    FILE *Random = fopen("/dev/urandom", "rb");
    if (!Random || fread(Data, 1, Length, Random) != Length)
        abort();
    fclose(Random);
}

extern "C" void UpdNow(unsigned long *Days, unsigned long *Seconds)
{
    long long Now = (long long)time(NULL) + TestClockOffset;
    *Days = (unsigned long)(719528 + Now / 86400);
    *Seconds = (unsigned long)(Now % 86400);
}

extern "C" void *UpdAlloc(size_t Size)
{
    return malloc(Size ? Size : 1);
}

extern "C" void UpdFree(void *Pointer)
{
    free(Pointer);
}

extern "C" void UpdLog(const char *Format, ...)
{
    va_list Arguments;
    va_start(Arguments, Format);
    printf("  [update] ");
    vprintf(Format, Arguments);
    printf("\n");
    va_end(Arguments);
}
