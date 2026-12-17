// VitaDrive's kernel log: a main log (64 KB, stops when full) and a ring of
// the most recent USB events. Only needs the clock and copy-to-user, so the
// host tests can run it (tests/log_test.c).
#include <stdarg.h>
#include <string.h>
#ifdef VD_HOST_TEST
#include <stdio.h>
#endif
#ifdef VD_HOST_TEST
#include <stdint.h>
typedef int64_t SceInt64;
typedef unsigned SceSize;
SceInt64 ksceKernelGetSystemTimeWide(void);
#else
#include <psp2kern/kernel/threadmgr.h>
#include <psp2kern/kernel/sysclib.h>
#endif
#include "vd_log.h"

// ---- log ------------------------------------------------------------------------
static char sLog[VD_KLOG_SIZE];
static unsigned sLogLen;

void vdlog(const char* fmt, ...)
{
    char line[160];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if (n >= (int)sizeof(line))
        n = sizeof(line) - 1;
    if (sLogLen + n + 1 >= sizeof(sLog))
        return;
    memcpy(sLog + sLogLen, line, n);
    sLogLen += n;
    sLog[sLogLen++] = '\n';
}

// The most recent USB events, oldest dropped first. The main log keeps only
// the first 400 events of each connection, which ended a Linux boot's log just
// as the trouble started (17 Dec); this ring always ends with the last events.
static char sRing[VD_TRACE_RING];
static unsigned sRingPos;   // next write position
static int sRingWrapped;

void vdtrace(int toMainLog, const char* fmt, ...)
{
    char line[176];
    SceInt64 us = ksceKernelGetSystemTimeWide();
    int t = snprintf(line, sizeof(line), "[%5u.%03u] ", (unsigned)(us / 1000000), (unsigned)(us / 1000 % 1000));
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line + t, sizeof(line) - t - 1, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    n += t;
    if (n > (int)sizeof(line) - 2)
        n = sizeof(line) - 2;
    if (toMainLog)
        vdlog("%s", line + t);
    line[n++] = '\n';
    for (int i = 0; i < n; i++)
    {
        sRing[sRingPos++] = line[i];
        if (sRingPos == sizeof(sRing))
        {
            sRingPos = 0;
            sRingWrapped = 1;
        }
    }
}

int vdlog_copyToUser(char* userBuf, int size)
{
    extern int ksceKernelCopyToUser(void* dst, const void* src, SceSize len);
    if (size <= 0)
        return 0;
    unsigned out = 0;
    unsigned n = sLogLen < (unsigned)size ? sLogLen : (unsigned)size;
    if (ksceKernelCopyToUser(userBuf, sLog, n) < 0)
        return -1;
    out = n;
    // then the recent USB events, oldest first, from the first whole line
    static const char head[] = "\n--- last USB events (newest last; [seconds since start]) ---\n";
    unsigned pos = sRingWrapped ? sRingPos : 0, len = sRingWrapped ? sizeof(sRing) : sRingPos;
    if (sRingWrapped)
        while (len && sRing[pos] != '\n')   // skip the partly overwritten first line
        {
            pos = (pos + 1) % sizeof(sRing);
            len--;
        }
    if (len && sRingWrapped)
    {
        pos = (pos + 1) % sizeof(sRing);
        len--;
    }
    if (out + sizeof(head) - 1 > (unsigned)size)
        return (int)out;
    if (ksceKernelCopyToUser(userBuf + out, head, sizeof(head) - 1) < 0)
        return (int)out;
    out += sizeof(head) - 1;
    while (len && out < (unsigned)size)
    {
        unsigned chunk = sizeof(sRing) - pos;
        if (chunk > len)
            chunk = len;
        if (chunk > (unsigned)size - out)
            chunk = (unsigned)size - out;
        if (ksceKernelCopyToUser(userBuf + out, sRing + pos, chunk) < 0)
            break;
        out += chunk;
        len -= chunk;
        pos = (pos + chunk) % sizeof(sRing);
    }
    return (int)out;
}

