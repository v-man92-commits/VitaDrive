#pragma once
// The VitaDrive USB drive module's calls (syscalls), shared with the app.
#include <stdint.h>
#ifndef __cplusplus
#include <stdbool.h>
#endif
#include "vd_mount.h"     // needs msc/shim and third_party/dspicodrive on the include path

#define VD_MSC_VERSION "0.2-test"
#define VD_MSC_API_VERSION 1
#define VD_PATH_LEN 160

enum
{
    VD_MSC_BUSY = -100,          // an image is already mounted
    VD_MSC_BAD_ARGS = -101,
    VD_MSC_NOT_MOUNTED = -102,
    VD_MSC_MOUNT_FAILED = -110,  // - MountResult
};

typedef struct
{
    u32 fileCount;                         // 1, or the .bin files of a BIN/CUE in cue order
    char paths[VD_MAX_FILES][VD_PATH_LEN];
    VdMountRequest req;
} VdMscMountArgs;

typedef struct
{
    u32 version;
    u32 mounted, usbState, readOnly, hostPrevent, hostEjected, writesSinceSync;
    u32 sectorsRead, sectorsWritten, ioErrors;
    u32 scsiRefused, lastRefusedOp, lastRefusedSense;
    u32 ticks, lastIoTick, lastWriteTick;   // ~10 ticks a second
    u32 usbAttached, usbDetached, usbResets, usbClearHalts, usbStalls, usbXferErrors;
    u32 usbConnected, usbConfigured, usbHighSpeed;
    int32_t lastStartError;
    u32 usbInXfers, usbOutXfers, usbMaxLun;
} VdMscStatus;

#ifdef __cplusplus
extern "C" {
#endif
int vdMscMount(const VdMscMountArgs* args);
int vdMscUnmount(void);
int vdMscReload(void);
int vdMscGetStatus(VdMscStatus* status);
int vdMscGetLog(char* buf, int size);
#ifdef __cplusplus
}
#endif
