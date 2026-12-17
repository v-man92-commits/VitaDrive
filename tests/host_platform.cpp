// Host stand-ins for the Vita platform layer, so the USB storage stack
// (TinyUSB MSC + DSPicoDrive's ImageDisk/OpticalDrive + vd_files/vd_mount)
// runs on a PC with a fake USB host.
#include <stdio.h>
#include <unistd.h>
#include "common.h"
#include <nds/disc_io.h>
#include <libtwl/rtos/rtosThread.h>
#include "tusb.h"
#include "vd_files.h"

rtos_mutex_t gCardMutex;
volatile u32 gDSPicoUsbSpuriousOutCompletions; // DSpico-only counter ImageDisk reports
extern int gFails;
void rtos_createMutex(rtos_mutex_t* m) { m->locked = 0; }
void rtos_lockMutex(rtos_mutex_t* m) { if (m->locked) { printf("  FAIL: mutex locked twice\n"); gFails++; } m->locked = 1; }
void rtos_unlockMutex(rtos_mutex_t* m) { m->locked = 0; }
void rtos_createThread(rtos_thread_t*, int, void (*)(void*), void*, u32*, u32) {}
void rtos_wakeupThread(rtos_thread_t*) {}

static bool dread(sec_t s, sec_t n, void* b) { return vdfiles_read(s, n, b); }
static bool dwrite(sec_t s, sec_t n, const void* b) { return vdfiles_write(s, n, b); }
FN_MEDIUM_READSECTORS _DLDI_readSectors_ptr = dread;
FN_MEDIUM_WRITESECTORS _DLDI_writeSectors_ptr = dwrite;

extern "C" {
bool tusb_init(uint8_t, const tusb_rhport_init_t*) { return true; }
void tud_task_ext(uint32_t, bool) {}
bool tud_connect(void) { return true; }
bool tud_disconnect(void) { return true; }
bool tud_suspended(void) { return false; }
bool tud_mounted(void) { return true; }
}

static int hostPread(int fd, void* b, uint32_t len, uint64_t off) { return (int)pread(fd, b, len, (off_t)off); }
static int hostPwrite(int fd, const void* b, uint32_t len, uint64_t off) { return (int)pwrite(fd, b, len, (off_t)off); }
extern const VdFileIo gHostIo;
const VdFileIo gHostIo = { hostPread, hostPwrite };

// kernel log (msc/vd_log.h): printed when VD_TEST_LOG is set
#include <stdarg.h>
#include <stdlib.h>
extern "C" void vdlog(const char* fmt, ...)
{
    if (!getenv("VD_TEST_LOG"))
        return;
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}
extern "C" void vdtrace(int toMainLog, const char* fmt, ...)
{
    if (!toMainLog || !getenv("VD_TEST_LOG"))
        return;
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}
