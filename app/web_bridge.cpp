// The web UI's view of VitaDrive (DSPicoDrive's webBridge.h), on top of the
// app (main.c), so web actions go through the same code as the buttons.
#include <string.h>
#include <psp2/kernel/clib.h>
#include "webBridge.h"
#include "vd_app.h"
#include "webApp.h"

int webBridge_imageCount() { return vdapp_imageCount(); }

bool webBridge_image(int index, WebImageInfo& out)
{
    VdAppImage im;
    if (!vdapp_image(index, &im))
        return false;
    out.name = im.name;
    out.size = im.size;
    out.kind = im.kind;
    out.mounted = im.mounted;
    out.isCue = im.isCue;
    out.isDisc = im.isDisc;
    return true;
}

bool webBridge_detail(const char* name, WebImageDetail& out)
{
    int i = vdapp_find(name);
    VdAppImage im;
    if (i < 0 || !vdapp_image(i, &im))
        return false;
    out.name = im.name;
    out.size = im.size;
    out.sectors = (u32)(im.size / 512);
    out.trailingBytes = (u32)(im.size % 512);
    out.format = im.kind;
    out.detail = im.detail;
    out.label = "";
    sceClibSnprintf(out.layout, sizeof(out.layout), "%s", im.isCue ? "cue sheet + its files" : "file on the memory card");
    out.layoutState = 0;
    sceClibSnprintf(out.hint, sizeof(out.hint), "%s", im.isDisc ? "Mounts as a CD/DVD drive" : "Mounts as a USB disk");
    out.mounted = im.mounted;
    return true;
}

void webBridge_status(WebStatus& out)
{
    VdAppStatus s;
    vdapp_status(&s);
    memset(&out, 0, sizeof(out));
    out.mounted = s.mounted;
    out.sdShared = false;
    out.readOnly = s.readOnly;
    out.cd = s.cd;
    out.hostEjected = s.hostEjected;
    out.safeToUnmount = s.safe;
    out.busy = s.busy;
    out.mountedName = s.name;
    out.usbState = s.usb;
    out.readKBs = s.readKBs;
    out.fsType = "exFAT";
    out.maxImageMiB = s.maxMiB;
    out.fsLimitMiB = s.fsLimitMiB;
}

bool webBridge_mount(const char* name, WebMountMode mode, char* msg, size_t msgSize)
{
    int m = mode == WebMountMode::ReadOnly ? VDAPP_MOUNT_RO : mode == WebMountMode::Disc ? VDAPP_MOUNT_DISC : VDAPP_MOUNT_AUTO;
    return vdapp_mount(name, m, msg, (int)msgSize) == 0;
}

bool webBridge_unmount(bool force, char* msg, size_t msgSize) { return vdapp_unmount(force, msg, (int)msgSize) == 0; }
bool webBridge_reinsert(char* msg, size_t msgSize) { return vdapp_reinsert(msg, (int)msgSize) == 0; }
bool webBridge_delete(const char* name, char* msg, size_t msgSize) { return vdapp_delete(name, msg, (int)msgSize) == 0; }
bool webBridge_create(const char* name, u32 mib, char* msg, size_t msgSize) { return vdapp_create(name, mib, msg, (int)msgSize) == 0; }
bool webBridge_rescan(char* msg, size_t msgSize) { return vdapp_rescan(msg, (int)msgSize) == 0; }

bool webBridge_shareSd(char* msg, size_t msgSize)
{
    sceClibSnprintf(msg, msgSize, "Not available on the Vita.");
    return false;
}

// webApp for main.c (C)
extern "C" int vdweb_start(unsigned now) { return webApp_start(now); }
extern "C" void vdweb_stop(void) { webApp_stop(); }
extern "C" void vdweb_poll(unsigned now) { webApp_poll(now); }
extern "C" int vdweb_running(void) { return webApp_running(); }
extern "C" const char* vdweb_pin(void) { return webApp_pin(); }
