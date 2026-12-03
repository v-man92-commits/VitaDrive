#pragma once
#include <stdint.h>

// What an image file holds, from its first sectors (same idea as DSPicoDrive's
// ImageInfo). Portable C: built for the Vita and for the host tests.
typedef enum
{
    VD_KIND_UNKNOWN = 0,
    VD_KIND_FAT,        // FAT12/16/32 or exFAT boot sector at 0: the Vita's driver reads it as-is
    VD_KIND_OTHER_DISK, // FATX, XTAF, MBR/GPT, NTFS, blank...: needs the geometry fix
    VD_KIND_DISC,       // ISO9660 / UDF / Xbox game disc: CD/DVD drive
} VdKind;

typedef struct
{
    char name[32];
    VdKind kind;
} VdImageInfo;

/// read(ctx, offset, buf, len) returns the bytes read.
typedef int (*VdReadFn)(void* ctx, uint64_t offset, void* buf, unsigned len);

void vd_detect(VdReadFn read, void* ctx, uint64_t size, VdImageInfo* out);

/// "1.2 GB", "512 MB", "720 KB"
void vd_formatSize(char* out, unsigned outSize, uint64_t bytes);

/// Image file names worth listing (not hidden, not a known non-image type).
int vd_isImageName(const char* name);

/// Case-insensitive compare for sorting the list.
int vd_nameCompare(const char* a, const char* b);
