#pragma once
// BIN/CUE support for the app, using DSPicoDrive's CueSheet.cpp.
#include "../msc/vd_msc_api.h"
#ifdef __cplusplus
extern "C" {
#endif
/// Reads dir/cueName and fills a mount request for it (paths of the .bin
/// files, disc layout, CD-Text). Returns 0, or -1 with a reason in err.
int vdcue_prepare(const char* dir, const char* cueName, VdMscMountArgs* args, char* err, int errLen);
/// A short description ("Mixed-mode CD, 12 tracks") or the problem.
void vdcue_describe(const char* dir, const char* cueName, char* out, int outLen, int* ok);
/// Calls fn for each file the cue sheet names (to hide them from the list).
void vdcue_forEachFile(const char* dir, const char* cueName, void (*fn)(const char* name, void* ctx), void* ctx);
#ifdef __cplusplus
}
#endif
