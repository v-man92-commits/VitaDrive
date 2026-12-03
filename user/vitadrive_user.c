// VitaDrive user bridge module.
//
// A user program can only call a kernel module's functions (syscalls) if the
// kernel module was already loaded when the program itself was loaded: the
// imports are resolved once, at load time. The app is started before the
// kernel helper, so (as VitaShell does) the app loads this small module after
// the helper; it imports the helper's syscalls and offers them to the app.
#include <psp2/kernel/modulemgr.h>
#include "../kernel/vitadrive_kern.h"

int vdSetMode(int mode) { return vitadriveSetMode(mode); }
int vdGetLog(char* buf, int size) { return vitadriveGetLog(buf, size); }
int vdGetStats(VitaDriveStats* stats) { return vitadriveGetStats(stats); }

void _start() __attribute__((weak, alias("module_start")));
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
