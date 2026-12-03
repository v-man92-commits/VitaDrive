// VitaDrive kernel helper (stage 1).
//
// The Vita's own USB storage driver (SceUsbstorVStorDriver, the one VitaShell's
// USB mode uses) can serve a file as a USB disk or CD-ROM. This module:
//   * lifts the driver's restriction on which paths it accepts,
//   * lets images that are not FAT/exFAT (FATX, raw, partitioned) report their
//     size: the driver takes the disk geometry from the first sector it reads,
//   * keeps the exFAT fix VitaShell uses,
//   * records what the driver does with the file (opens, seeks, reads, writes)
//     so the app can save it: stage 1 is a feasibility test.
//
// Offsets/NIDs are the same ones VitaShell's usbdevice module uses
// (TheFloW, VitaShell); this is an independent implementation.

#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/kernel/sysclib.h>
#include <stdarg.h>
#include <stdint.h>
#include <psp2kern/io/fcntl.h>
#include <psp2kern/udcd.h>
#include <taihen.h>
#include "vitadrive_kern.h"

#define IOFILEMGR_DRIVER_NID 0x40FD29C7
#define NID_IO_OPEN  0x75192972
#define NID_IO_READ  0xE17EFC03
#define NID_IO_WRITE 0x21EE91F0
#define NID_IO_LSEEK 0x62090481
#define NID_IO_CLOSE 0xF99DD8A3
#define NID_IO_PREAD 0x2A17515D
#define NID_IO_PWRITE 0x5F1512C8

#define HOOK_COUNT 8
static SceUID sHooks[HOOK_COUNT];
static tai_hook_ref_t sOpenRef, sReadRef, sWriteRef, sLseekRef, sCloseRef, sPreadRef, sPwriteRef;

static int sMode = VD_MODE_NORMAL;
static SceUID sImageFd = -1;
static SceOff sPos;
static int sFirstRead;
static unsigned int sReads, sWrites;
static SceOff sImageSize;

// ---- log (ring of text lines; the app copies it out) -----------------------
static char sLog[VD_LOG_SIZE];
static unsigned int sLogLen;
static unsigned int sLogDropped;
static unsigned int sLoggedReads;

static void vdlog(const char* fmt, ...)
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
    {
        sLogDropped++;
        return;
    }
    memcpy(sLog + sLogLen, line, n);
    sLogLen += n;
    sLog[sLogLen++] = '\n';
}

// Only the first few hundred reads/writes are logged one by one, so the log
// shows the driver's start-up sequence and the host's first accesses.
static int logThisIo(void)
{
    return sLoggedReads++ < 400;
}

// ---- geometry -----------------------------------------------------------------
static int isFatBoot(const unsigned char* s)
{
    if (s[0x1FE] != 0x55 || s[0x1FF] != 0xAA)
        return 0;
    if (s[0] != 0xEB && s[0] != 0xE9)
        return 0;
    unsigned bps = s[0x0B] | (s[0x0C] << 8);
    return bps >= 512 && bps <= 4096 && s[0x0D] != 0;
}

// Make the first sector the driver reads describe a disk of the image's size.
// Only that one read (the driver's own probe) is changed, never the file.
static void fakeGeometry(unsigned char* s, SceSize size)
{
    if (size < 512)
        return;
    if (memcmp(s + 3, "EXFAT", 5) == 0)
    {
        // as VitaShell: the driver reads FAT fields that exFAT leaves zero
        *(uint16_t*)(s + 0x0B) = (uint16_t)(1u << s[0x6C]);
        *(uint32_t*)(s + 0x20) = *(uint32_t*)(s + 0x48);
        vdlog("geometry: exFAT fix applied");
        return;
    }
    if (sMode != VD_MODE_ANY_IMAGE || isFatBoot(s))
        return;
    SceOff sectors = sImageSize / 512;
    if (sectors > 0xFFFFFFFFll)
        sectors = 0xFFFFFFFFll;
    // A minimal FAT32-style boot sector: the fields a disk driver reads for
    // the size. Nothing else in it is meant to be used.
    memset(s, 0, 512);
    s[0] = 0xEB; s[1] = 0x58; s[2] = 0x90;
    memcpy(s + 3, "VITADRV ", 8);
    s[0x0B] = 0x00; s[0x0C] = 0x02;          // 512 bytes per sector
    s[0x0D] = 8;                             // sectors per cluster
    s[0x0E] = 32;                            // reserved sectors
    s[0x10] = 2;                             // FATs
    s[0x15] = 0xF8;                          // fixed disk
    *(uint32_t*)(s + 0x20) = (uint32_t)sectors;
    *(uint32_t*)(s + 0x24) = 1;              // sectors per FAT (dummy)
    *(uint32_t*)(s + 0x2C) = 2;              // root cluster
    memcpy(s + 0x52, "FAT32   ", 8);
    s[0x1FE] = 0x55; s[0x1FF] = 0xAA;
    vdlog("geometry: faked boot sector, %u sectors", (unsigned)sectors);
}

// ---- hooks on the driver's own file I/O ----------------------------------
static SceUID openPatched(const char* file, int flags, SceMode mode)
{
    SceUID fd = TAI_CONTINUE(SceUID, sOpenRef, file, flags, mode);
    if (fd == (SceUID)0x800F090D)    // read-only medium: open read-only
        fd = TAI_CONTINUE(SceUID, sOpenRef, file, flags & ~SCE_O_WRONLY, mode);
    vdlog("open \"%s\" flags=%x -> %x", file ? file : "(null)", flags, fd);
    if (fd >= 0)
    {
        sImageFd = fd;
        sPos = 0;
        sFirstRead = 1;
        sImageSize = ksceIoLseek(fd, 0, SCE_SEEK_END);
        ksceIoLseek(fd, 0, SCE_SEEK_SET);
        vdlog("  size %u KiB", (unsigned)(sImageSize / 1024));
    }
    return fd;
}

static int readPatched(SceUID fd, void* data, SceSize size)
{
    SceOff at = sPos;
    int res = TAI_CONTINUE(int, sReadRef, fd, data, size);
    if (fd == sImageFd)
    {
        if (res > 0)
            sPos += res;
        sReads++;
        if (logThisIo())
            vdlog("read  @sector %u len %u -> %d", (unsigned)(at / 512), (unsigned)size, res);
        if (sFirstRead && res >= 512)
        {
            sFirstRead = 0;
            fakeGeometry((unsigned char*)data, (SceSize)res);
        }
    }
    return res;
}

static int writePatched(SceUID fd, const void* data, SceSize size)
{
    SceOff at = sPos;
    int res = TAI_CONTINUE(int, sWriteRef, fd, data, size);
    if (fd == sImageFd)
    {
        if (res > 0)
            sPos += res;
        sWrites++;
        if (logThisIo())
            vdlog("write @sector %u len %u -> %d", (unsigned)(at / 512), (unsigned)size, res);
    }
    return res;
}

static SceOff lseekPatched(SceUID fd, SceOff offset, int whence)
{
    SceOff res = TAI_CONTINUE(SceOff, sLseekRef, fd, offset, whence);
    if (fd == sImageFd && res >= 0)
        sPos = res;
    return res;
}

static int preadPatched(SceUID fd, void* data, SceSize size, SceOff offset)
{
    int res = TAI_CONTINUE(int, sPreadRef, fd, data, size, offset);
    if (fd == sImageFd)
    {
        sReads++;
        if (logThisIo())
            vdlog("pread @sector %u len %u -> %d", (unsigned)(offset / 512), (unsigned)size, res);
        if (sFirstRead && res >= 512)
        {
            sFirstRead = 0;
            fakeGeometry((unsigned char*)data, (SceSize)res);
        }
    }
    return res;
}

static int pwritePatched(SceUID fd, const void* data, SceSize size, SceOff offset)
{
    int res = TAI_CONTINUE(int, sPwriteRef, fd, data, size, offset);
    if (fd == sImageFd)
    {
        sWrites++;
        if (logThisIo())
            vdlog("pwrite @sector %u len %u -> %d", (unsigned)(offset / 512), (unsigned)size, res);
    }
    return res;
}

static int closePatched(SceUID fd)
{
    int res = TAI_CONTINUE(int, sCloseRef, fd);
    if (fd == sImageFd)
    {
        vdlog("close (reads %u, writes %u)", sReads, sWrites);
        sImageFd = -1;
    }
    return res;
}

// ---- calls from the app (syscalls) ----------------------------------------
int vitadriveSetMode(int mode)
{
    sMode = mode;
    sReads = sWrites = 0;
    sLoggedReads = 0;
    vdlog("mode %d", mode);
    return 0;
}

int vitadriveGetLog(char* userBuf, int size)
{
    if (size <= 0)
        return 0;
    unsigned int n = sLogLen < (unsigned)size ? sLogLen : (unsigned)size;
    if (ksceKernelCopyToUser(userBuf, sLog, n) < 0)
        return -1;
    return (int)n;
}

int vitadriveGetStats(VitaDriveStats* userStats)
{
    VitaDriveStats st;
    st.reads = sReads;
    st.writes = sWrites;
    st.logBytes = sLogLen;
    st.logDropped = sLogDropped;
    st.hooks = 0;
    for (int i = 0; i < HOOK_COUNT; i++)
        if (sHooks[i] >= 0)
            st.hooks |= 1u << i;
    return ksceKernelCopyToUser(userStats, &st, sizeof(st));
}

// ---- module --------------------------------------------------------------
void _start() __attribute__((weak, alias("module_start")));
int module_start(SceSize args, void* argp)
{
    (void)args; (void)argp;
    for (int i = 0; i < HOOK_COUNT; i++)
        sHooks[i] = -1;
    tai_module_info_t info;
    info.size = sizeof(info);
    if (taiGetModuleInfoForKernel(KERNEL_PID, "SceUsbstorVStorDriver", &info) < 0)
    {
        vdlog("SceUsbstorVStorDriver not found");
        return SCE_KERNEL_START_SUCCESS;
    }
    vdlog("VitaDrive kernel helper %s, VStor modid %x", VD_VERSION, info.modid);

    // remove the driver's image path restriction (as VitaShell)
    char zero[0x6E];
    memset(zero, 0, sizeof(zero));
    sHooks[0] = taiInjectDataForKernel(KERNEL_PID, info.modid, 0, 0x1738, zero, sizeof(zero));

    const char* drv = "SceUsbstorVStorDriver";
    sHooks[1] = taiHookFunctionImportForKernel(KERNEL_PID, &sOpenRef, drv, IOFILEMGR_DRIVER_NID, NID_IO_OPEN, openPatched);
    sHooks[2] = taiHookFunctionImportForKernel(KERNEL_PID, &sReadRef, drv, IOFILEMGR_DRIVER_NID, NID_IO_READ, readPatched);
    sHooks[3] = taiHookFunctionImportForKernel(KERNEL_PID, &sWriteRef, drv, IOFILEMGR_DRIVER_NID, NID_IO_WRITE, writePatched);
    sHooks[4] = taiHookFunctionImportForKernel(KERNEL_PID, &sLseekRef, drv, IOFILEMGR_DRIVER_NID, NID_IO_LSEEK, lseekPatched);
    sHooks[5] = taiHookFunctionImportForKernel(KERNEL_PID, &sCloseRef, drv, IOFILEMGR_DRIVER_NID, NID_IO_CLOSE, closePatched);
    sHooks[6] = taiHookFunctionImportForKernel(KERNEL_PID, &sPreadRef, drv, IOFILEMGR_DRIVER_NID, NID_IO_PREAD, preadPatched);
    sHooks[7] = taiHookFunctionImportForKernel(KERNEL_PID, &sPwriteRef, drv, IOFILEMGR_DRIVER_NID, NID_IO_PWRITE, pwritePatched);
    for (int i = 0; i < HOOK_COUNT; i++)
        vdlog("hook %d -> %x", i, sHooks[i]);

    ksceUdcdStopCurrentInternal(2);
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize args, void* argp)
{
    (void)args; (void)argp;
    tai_hook_ref_t* refs[HOOK_COUNT] = { 0, &sOpenRef, &sReadRef, &sWriteRef, &sLseekRef, &sCloseRef, &sPreadRef, &sPwriteRef };
    for (int i = HOOK_COUNT - 1; i >= 1; i--)
        if (sHooks[i] >= 0)
            taiHookReleaseForKernel(sHooks[i], *refs[i]);
    if (sHooks[0] >= 0)
        taiInjectReleaseForKernel(sHooks[0]);
    return SCE_KERNEL_STOP_SUCCESS;
}
