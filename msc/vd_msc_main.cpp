// VitaDrive USB drive kernel module (stage 2).
//
// Makes the Vita a USB mass storage device itself: DSPicoDrive's ImageDisk +
// OpticalDrive answer the host's SCSI commands (disk images, ISO as a CD/DVD
// drive, BIN/CUE with audio and CD-Text), through TinyUSB's MSC class on the
// Vita's USB device controller driver (vd_usbd.c). The app picks the image;
// these syscalls mount it.
#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/kernel/threadmgr.h>
#include <psp2kern/io/fcntl.h>
#include "common.h"
#include "ImageDisk.h"
#include "vd_mount.h"
#include "vd_usbd.h"
#include "vd_log.h"
#include "vd_msc_api.h"
#include <psp2kern/kernel/cpu.h>

extern "C" int vdplatform_startThread(void);
extern "C" void vdplatform_stopThread(void);

// Syscalls run in the app's context; switch to kernel context while in them.
struct SyscallScope
{
    uint32_t state;
    SyscallScope() { ENTER_SYSCALL(state); }
    ~SyscallScope() { EXIT_SYSCALL(state); }
};

extern "C" const VdFileIo gKernelIo;

static VdMscMountArgs sArgs;        // copied from the app
static VdFile sFiles[VD_MAX_FILES];
static int sFileCount;
static mount_status_t sStatus;
static SceUID sLock = -1;           // one syscall at a time

static void closeFiles()
{
    for (int i = 0; i < sFileCount; i++)
        if (sFiles[i].fd >= 0)
            ksceIoClose(sFiles[i].fd);
    sFileCount = 0;
}

extern "C" void vd_frameTick(void)
{
    imageDisk_updateFrame();
}

extern "C" int vdMscMount(const VdMscMountArgs* userArgs)
{
    SyscallScope scope;
    ksceKernelLockMutex(sLock, 1, NULL);
    int result;
    if (sFileCount)
        result = VD_MSC_BUSY;
    else if (ksceKernelCopyFromUser(&sArgs, userArgs, sizeof(sArgs)) < 0)
        result = VD_MSC_BAD_ARGS;
    else if (sArgs.fileCount == 0 || sArgs.fileCount > VD_MAX_FILES)
        result = VD_MSC_BAD_ARGS;
    else
    {
        result = 0;
        bool rw = sArgs.req.media == MOUNT_MEDIA_DISK && !sArgs.req.readOnly;
        for (u32 i = 0; i < sArgs.fileCount; i++)
        {
            sArgs.paths[i][VD_PATH_LEN - 1] = 0;
            SceUID fd = ksceIoOpen(sArgs.paths[i], rw ? SCE_O_RDWR : SCE_O_RDONLY, 0);
            vdlog("open %s -> %x", sArgs.paths[i], fd);
            if (fd < 0)
            {
                result = fd;
                break;
            }
            sFiles[sFileCount].fd = fd;
            SceOff size = ksceIoLseek(fd, 0, SCE_SEEK_END);
            sFiles[sFileCount].size = size > 0 ? (u64)size : 0;
            sFileCount++;
        }
        if (result == 0)
        {
            u32 r = vdmount_mount(sFiles, sFileCount, &sArgs.req);
            vdlog("mount (%s%s, %d file%s): result %u", sArgs.req.media == MOUNT_MEDIA_CDROM ? "CD/DVD" : "disk",
                  sArgs.req.hasLayout ? " BIN/CUE" : "", sFileCount, sFileCount == 1 ? "" : "s", (unsigned)r);
            result = r == MOUNT_RESULT_OK ? 0 : VD_MSC_MOUNT_FAILED - (int)r;
        }
        if (result != 0)
            closeFiles();
    }
    ksceKernelUnlockMutex(sLock, 1);
    return result;
}

extern "C" int vdMscUnmount(void)
{
    SyscallScope scope;
    ksceKernelLockMutex(sLock, 1, NULL);
    u32 r = vdmount_unmount();
    closeFiles();
    vdlog("unmount: %u", (unsigned)r);
    ksceKernelUnlockMutex(sLock, 1);
    return r == MOUNT_RESULT_OK ? 0 : VD_MSC_NOT_MOUNTED;
}

extern "C" int vdMscReload(void)
{
    SyscallScope scope;
    return imageDisk_reload() == MOUNT_RESULT_OK ? 0 : VD_MSC_NOT_MOUNTED;
}

extern "C" int vdMscGetStatus(VdMscStatus* userStatus)
{
    SyscallScope scope;
    VdMscStatus st;
    memset(&st, 0, sizeof(st));
    st.version = VD_MSC_API_VERSION;
    st.mounted = sStatus.mounted;
    st.usbState = sStatus.usbState;
    st.readOnly = sStatus.readOnly;
    st.hostPrevent = sStatus.hostPrevent;
    st.hostEjected = sStatus.hostEjected;
    // writes still held in the write-combining cache aren't on the card yet
    st.writesSinceSync = sStatus.writesSinceSync + (vdfiles_pending() ? 1 : 0);
    st.sectorsRead = sStatus.sectorsRead;
    st.sectorsWritten = sStatus.sectorsWritten;
    st.ioErrors = sStatus.ioErrors + vdfiles_writeErrors();
    st.scsiRefused = sStatus.scsiRefused;
    st.lastRefusedOp = sStatus.lastRefusedOp;
    st.lastRefusedSense = sStatus.lastRefusedSense;
    st.ticks = sStatus.frame;
    st.lastIoTick = sStatus.lastIoFrame;
    st.lastWriteTick = sStatus.lastWriteFrame;
    const VdUsbStats* u = vdusb_stats();
    st.usbAttached = u->attached;
    st.usbDetached = u->detached;
    st.usbResets = u->resets;
    st.usbClearHalts = u->clearHalts;
    st.usbStalls = u->stalls;
    st.usbXferErrors = u->xferErrors;
    st.usbConnected = u->connected;
    st.usbConfigured = u->configured;
    st.usbHighSpeed = u->highSpeed;
    st.lastStartError = u->lastStartError;
    st.usbInXfers = u->inXfers;
    st.usbOutXfers = u->outXfers;
    st.usbMaxLun = u->maxLunRequests;
    return ksceKernelCopyToUser(userStatus, &st, sizeof(st));
}

extern "C" int vdMscGetLog(char* userBuf, int size)
{
    SyscallScope scope;
    return vdlog_copyToUser(userBuf, size);
}

#define VD_WRITE_CACHE (1024 * 1024)
static SceUID sWriteCache = -1;

extern "C" int _start(SceSize, void*) __attribute__((weak, alias("module_start")));
extern "C" int module_start(SceSize args, void* argp)
{
    (void)args; (void)argp;
    vdlog("VitaDrive USB drive module %s", VD_MSC_VERSION);
    vdfiles_setIo(&gKernelIo);
    // write-combining cache (vd_files.c)
    {
        SceUID wc = ksceKernelAllocMemBlock("vd_write_cache", 0x1020D006, VD_WRITE_CACHE, NULL);
        void* base = NULL;
        if (wc >= 0 && ksceKernelGetMemBlockBase(wc, &base) >= 0)
        {
            sWriteCache = wc;
            vdfiles_setCache(base, VD_WRITE_CACHE);
            vdlog("write cache %u KB", VD_WRITE_CACHE / 1024);
        }
        else
            vdlog("write cache not allocated (%08X): writes go straight to the card", wc);
    }
    sLock = ksceKernelCreateMutex("vd_msc_api", 0, 0, NULL);
    rtos_createMutex(&gCardMutex);
    imageDisk_init();
    imageDisk_setStatus(&sStatus);
    if (vdusb_init() < 0)
        vdlog("USB driver not available");
    if (vdplatform_startThread() < 0)
        vdlog("USB thread not started");
    return SCE_KERNEL_START_SUCCESS;
}

extern "C" int module_stop(SceSize args, void* argp)
{
    (void)args; (void)argp;
    vdmount_unmount();
    closeFiles();
    vdfiles_setCache(NULL, 0);
    if (sWriteCache >= 0)
        ksceKernelFreeMemBlock(sWriteCache);
    vdusb_requestStop();
    vdplatform_stopThread();
    ksceKernelDelayThread(200 * 1000);   // let the USB thread end
    vdusb_term();
    return SCE_KERNEL_STOP_SUCCESS;
}
