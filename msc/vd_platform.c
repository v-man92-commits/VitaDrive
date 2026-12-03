// The platform pieces DSPicoDrive's ImageDisk expects (libtwl rtos mutexes
// and threads, the DLDI sector functions, gCardMutex), on the Vita kernel.
#include <psp2kern/kernel/threadmgr.h>
#include <psp2kern/kernel/sysclib.h>
#include <psp2kern/io/fcntl.h>
#include <stdarg.h>
#include "common.h"
#include <nds/disc_io.h>
#include <libtwl/rtos/rtosThread.h>
#include "vd_files.h"
#include "vd_log.h"

rtos_mutex_t gCardMutex;
volatile u32 gDSPicoUsbSpuriousOutCompletions;  // DSpico-only counter ImageDisk publishes

void rtos_createMutex(rtos_mutex_t* m)
{
    m->id = ksceKernelCreateMutex("vd_mutex", 0, 0, NULL);
    m->locked = 0;
}

void rtos_lockMutex(rtos_mutex_t* m)
{
    if (m->id <= 0)
        rtos_createMutex(m);
    ksceKernelLockMutex(m->id, 1, NULL);
}

void rtos_unlockMutex(rtos_mutex_t* m)
{
    ksceKernelUnlockMutex(m->id, 1);
}

// ImageDisk starts its USB thread on the first mount, which happens in a
// syscall from the app; creating a kernel thread there failed on the Vita
// (test 04 Dec: "USB thread: ffffffff", so nothing answered the PC). The
// thread is therefore created at module start and waits until ImageDisk
// "creates" and wakes it.
static SceUID sThreadEvf = -1, sThreadId = -1;
static void (*sThreadFn)(void*);
static void* sThreadArg;

static int threadEntry(SceSize args, void* argp)
{
    (void)args; (void)argp;
    unsigned int bits = 0;
    ksceKernelWaitEventFlag(sThreadEvf, 3, SCE_EVENT_WAITOR | SCE_EVENT_WAITCLEAR_PAT, &bits, NULL);
    if ((bits & 1) && sThreadFn)
        sThreadFn(sThreadArg);
    return ksceKernelExitDeleteThread(0);
}

int vdplatform_startThread(void)
{
    sThreadEvf = ksceKernelCreateEventFlag("vd_usb_start", 0, 0, NULL);
    if (sThreadEvf < 0)
        return sThreadEvf;
    sThreadId = ksceKernelCreateThread("vd_usb_thread", threadEntry, 0x3C, 0x8000, 0, 0x10000, NULL);
    vdlog("USB thread: %x", sThreadId);
    if (sThreadId < 0)
        return sThreadId;
    return ksceKernelStartThread(sThreadId, 0, NULL);
}

/// Module stop: lets a thread that was never woken end.
void vdplatform_stopThread(void)
{
    if (sThreadEvf >= 0 && !sThreadFn)
        ksceKernelSetEventFlag(sThreadEvf, 2);
}

void rtos_createThread(rtos_thread_t* t, int priority, void (*fn)(void*), void* arg, u32* stack, u32 stackSize)
{
    (void)priority; (void)stack; (void)stackSize;
    t->fn = fn;
    t->arg = arg;
    t->id = sThreadId;
    sThreadFn = fn;
    sThreadArg = arg;
}

void rtos_wakeupThread(rtos_thread_t* t)
{
    (void)t;
    if (sThreadEvf >= 0)
        ksceKernelSetEventFlag(sThreadEvf, 1);
}

// ---- image files ---------------------------------------------------------------
static int kPread(int fd, void* buf, uint32_t len, uint64_t off) { return ksceIoPread(fd, buf, len, (SceOff)off); }
static int kPwrite(int fd, const void* buf, uint32_t len, uint64_t off) { return ksceIoPwrite(fd, buf, len, (SceOff)off); }
const VdFileIo gKernelIo = { kPread, kPwrite };

static bool dread(sec_t s, sec_t n, void* b) { return vdfiles_read(s, n, b); }
static bool dwrite(sec_t s, sec_t n, const void* b) { return vdfiles_write(s, n, b); }
FN_MEDIUM_READSECTORS _DLDI_readSectors_ptr = dread;
FN_MEDIUM_WRITESECTORS _DLDI_writeSectors_ptr = dwrite;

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

int vdlog_copyToUser(char* userBuf, int size)
{
    if (size <= 0)
        return 0;
    unsigned n = sLogLen < (unsigned)size ? sLogLen : (unsigned)size;
    extern int ksceKernelCopyToUser(void* dst, const void* src, SceSize len);
    if (ksceKernelCopyToUser(userBuf, sLog, n) < 0)
        return -1;
    return (int)n;
}

// ---- compiler support (no libc in a kernel module) ----------------------------------
void __aeabi_memcpy(void* d, const void* s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy4(void* d, const void* s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy8(void* d, const void* s, size_t n) { memcpy(d, s, n); }
void __aeabi_memmove(void* d, const void* s, size_t n) { memmove(d, s, n); }
void __aeabi_memset(void* d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memset4(void* d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memclr(void* d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr4(void* d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr8(void* d, size_t n) { memset(d, 0, n); }
