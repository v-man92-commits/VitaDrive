#pragma once
// What main.c offers the web UI (web_bridge.cpp).
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    const char* name;
    uint64_t size;
    const char* kind;       // format ("FAT32", "ISO9660", "Mixed-mode CD, 3 tracks"...)
    const char* detail;
    int mounted, isCue, isDisc;
} VdAppImage;

typedef struct
{
    int mounted, readOnly, cd, hostEjected, safe, busy;
    const char* name;
    const char* usb;
    uint32_t readKBs, maxMiB, fsLimitMiB;
} VdAppStatus;

enum { VDAPP_MOUNT_AUTO, VDAPP_MOUNT_RO, VDAPP_MOUNT_DISC };

int vdapp_imageCount(void);
int vdapp_image(int index, VdAppImage* out);
int vdapp_find(const char* name);
void vdapp_status(VdAppStatus* out);
// actions: 0 on success, message in msg either way
int vdapp_mount(const char* name, int mode, char* msg, int msgLen);
int vdapp_unmount(int force, char* msg, int msgLen);
int vdapp_reinsert(char* msg, int msgLen);
int vdapp_delete(const char* name, char* msg, int msgLen);
int vdapp_create(const char* name, uint32_t mib, char* msg, int msgLen);
int vdapp_rescan(char* msg, int msgLen);

// DSPicoDrive's web UI (webApp.h is C++), in web_bridge.cpp
int vdweb_start(unsigned now);
void vdweb_stop(void);
void vdweb_poll(unsigned now);
int vdweb_running(void);
const char* vdweb_pin(void);

#ifdef __cplusplus
}
#endif
