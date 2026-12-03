#pragma once
#include "../kernel/vitadrive_kern.h"
// Exported by vitadrive_user.suprx; only call them once it is loaded.
#ifdef __cplusplus
extern "C" {
#endif
int vdSetMode(int mode);
int vdGetLog(char* buf, int size);
int vdGetStats(VitaDriveStats* stats);
#ifdef __cplusplus
}
#endif
