#include "common.h"
#include "vd_mount.h"
#include "ImageDisk.h"
#include "vd_log.h"

static mount_extent_t sExtents[VD_MAX_FILES];
static mount_ipc_cmd_t sCmd;
static cd_layout_t sLayout;
alignas(64) static u8 sBounce[CD_BOUNCE_BYTES];
static u8 sCdText[CD_TEXT_MAX_BYTES];

u32 vdmount_mount(VdFile* files, int count, const VdMountRequest* req)
{
    if (count <= 0 || count > VD_MAX_FILES)
        return MOUNT_RESULT_BAD_ARGS;
    if (req->hasLayout && req->media != MOUNT_MEDIA_CDROM)
        return MOUNT_RESULT_BAD_ARGS;
    if (!req->hasLayout && count != 1)
        return MOUNT_RESULT_BAD_ARGS;
    u32 total = vdfiles_set(files, count);
    if (total == 0)
        return MOUNT_RESULT_BAD_ARGS;
    // A plain image or ISO: whole 512-byte sectors only, as DSPicoDrive (a
    // trailing partial sector is ignored). BIN/CUE: every file padded.
    if (!req->hasLayout)
        total = (u32)(files[0].size / MOUNT_SECTOR_SIZE);
    for (int i = 0; i < count; i++)
    {
        sExtents[i].fileSector = files[i].firstSector;
        sExtents[i].sdSector = files[i].firstSector;
        sExtents[i].count = files[i].sectors;
    }
    memset(&sCmd, 0, sizeof(sCmd));
    sCmd.cmd = MOUNT_IPC_CMD_MOUNT;
    sCmd.extents = sExtents;
    sCmd.extentCount = (u32)count;
    sCmd.totalSectors = total;
    sCmd.mediaType = req->media;
    sCmd.readOnly = req->readOnly || req->media == MOUNT_MEDIA_CDROM;
    if (req->hasLayout)
    {
        sLayout = req->layout;
        sLayout.bounce = sBounce;
        sLayout.bounceSize = sizeof(sBounce);
        u32 textLen = req->cdTextLength <= sizeof(sCdText) ? req->cdTextLength : 0;
        memcpy(sCdText, req->cdText, textLen);
        sLayout.cdText = textLen ? sCdText : nullptr;
        sLayout.cdTextLength = textLen;
        vdlog("disc: %u tracks, CD-Text %u bytes", (unsigned)sLayout.trackCount, (unsigned)textLen);
        sCmd.cdLayout = &sLayout;
    }
    u32 r = imageDisk_mount(&sCmd);
    if (r != MOUNT_RESULT_OK)
        vdfiles_clear();
    return r;
}

u32 vdmount_unmount(void)
{
    u32 r = imageDisk_unmount();
    vdfiles_clear();
    return r;
}
