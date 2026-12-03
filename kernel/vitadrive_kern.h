#pragma once
// Shared between the kernel helper and the app.
#define VD_VERSION "0.1-test"
#define VD_LOG_SIZE (32 * 1024)

enum
{
    VD_MODE_NORMAL = 0,     // FAT/exFAT images and ISOs, as the driver expects
    VD_MODE_ANY_IMAGE = 1,  // also fix the geometry of non-FAT images (FATX, raw)
};

typedef struct VitaDriveStats
{
    unsigned int reads, writes;
    unsigned int logBytes, logDropped;
    unsigned int hooks;     // bit per installed hook/patch (0 = path patch)
} VitaDriveStats;

#ifdef __cplusplus
extern "C" {
#endif
int vitadriveSetMode(int mode);
int vitadriveGetLog(char* buf, int size);
int vitadriveGetStats(VitaDriveStats* stats);
#ifdef __cplusplus
}
#endif
