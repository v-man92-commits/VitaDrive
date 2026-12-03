// Bridge from the app to the USB drive module's syscalls (see vitadrive_user.c
// for why: the app is loaded before the kernel module, so it can't import
// them itself). The app looks these up by NID once this module is loaded.
#include <psp2/kernel/modulemgr.h>
#include "../msc/vd_msc_api.h"

int vdmMount(const VdMscMountArgs* args) { return vdMscMount(args); }
int vdmUnmount(void) { return vdMscUnmount(); }
int vdmReload(void) { return vdMscReload(); }
int vdmGetStatus(VdMscStatus* st) { return vdMscGetStatus(st); }
int vdmGetLog(char* buf, int size) { return vdMscGetLog(buf, size); }

int module_start(SceSize args, void* argp);
int _start(SceSize args, void* argp) __attribute__((weak, alias("module_start")));
int module_start(SceSize args, void* argp)
{
    (void)args; (void)argp;
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize args, void* argp)
{
    (void)args; (void)argp;
    return SCE_KERNEL_STOP_SUCCESS;
}
