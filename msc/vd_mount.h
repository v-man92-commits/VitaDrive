#pragma once
// Mounting an image (one or more files, see vd_files.h) on DSPicoDrive's
// ImageDisk. Shared by the Vita kernel module and the host tests.
#include <nds/ndstypes.h>
#include "cdLayout.h"
#ifdef __cplusplus
#include "mountIpc.h"
#else
// mountIpc.h aligns its IPC structs with C++ alignas; C code (the app) only
// needs its constants and doesn't use those structs.
#define alignas(x)
#include "mountIpc.h"
#undef alignas
#endif
#include "vd_files.h"

/// What the app asks for. The file paths travel separately (the kernel opens
/// the files); this block is copied from the app as it is.
typedef struct
{
    u32 media;          // MOUNT_MEDIA_DISK / MOUNT_MEDIA_CDROM
    u32 readOnly;
    u32 hasLayout;      // BIN/CUE: `layout` describes the disc (else plain image / ISO)
    u32 cdTextLength;
    cd_layout_t layout; // its pointers are ignored and set by the kernel
    u8 cdText[CD_TEXT_MAX_BYTES];
} VdMountRequest;

/// Lays out the files and mounts them. Returns a MountResult.
u32 vdmount_mount(VdFile* files, int count, const VdMountRequest* req);
u32 vdmount_unmount(void);
