// Host test of the kernel log (msc/vd_log.c): main log + recent-events ring.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../msc/vd_log.h"
static int64_t gNow;
int64_t ksceKernelGetSystemTimeWide(void) { return gNow; }
int ksceKernelCopyToUser(void* d, const void* s, unsigned n) { memcpy(d, s, n); return 0; }
static int pass, fail;
#define CHECK(c, ...) do { if (c) pass++; else { fail++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
int main(void)
{
    static char out[200 * 1024];
    vdlog("hello %d", 1);
    vdtrace(1, "first event %d", 1);
    vdtrace(0, "ring only %d", 2);
    int n = vdlog_copyToUser(out, sizeof out); out[n] = 0;
    CHECK(strstr(out, "hello 1\nfirst event 1\n") == out, "main log: %s", out);
    CHECK(strstr(out, "--- last USB events") && strstr(out, "] first event 1\n") && strstr(out, "] ring only 2\n"), "ring before wrap");
    CHECK(!strstr(out, "ring only 2\n--- last") && strstr(out, "ring only 2") > strstr(out, "--- last"), "ring-only event not in the main log");
    // wrap the ring several times: it must hold only the newest events, oldest first, whole lines
    for (int i = 0; i < 5000; i++) { gNow = (int64_t)i * 1500; vdtrace(0, "event %05d with some padding text to fill lines", i); }
    n = vdlog_copyToUser(out, sizeof out); out[n] = 0;
    char* r = strstr(out, "--- last USB events"); r = strchr(r, '\n') + 1;
    int first = -1, last = -1, prev = -1, ordered = 1, whole = 1, lines = 0;
    for (char* l = r; *l; ) {
        char* e = strchr(l, '\n'); if (!e) { whole = 0; break; }
        int v; if (sscanf(l, "[%*u.%*u] event %d", &v) == 1) { if (first < 0) first = v; if (prev >= 0 && v != prev + 1) ordered = 0; prev = last = v; lines++; }
        else whole = 0;
        l = e + 1;
    }
    CHECK(last == 4999, "newest event last (%d)", last);
    CHECK(ordered && whole, "oldest first, consecutive, whole lines (first %d, %d lines)", first, lines);
    CHECK(lines > 300 && n - (int)(r - out) <= VD_TRACE_RING, "ring keeps ~%d recent events in %d bytes", lines, n - (int)(r - out));
    CHECK(strstr(r, "[    7.498] event 04999") != NULL, "timestamps");
    // a small user buffer is never overrun
    static char small[100]; memset(small, 'X', sizeof small);
    n = vdlog_copyToUser(small, 50);
    CHECK(n <= 50 && small[50] == 'X', "small buffer respected (%d)", n);
    printf("log: %d checks passed, %d failed\n", pass, fail);
    return fail != 0;
}
