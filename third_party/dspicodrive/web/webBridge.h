#pragma once
// What the web UI needs from the image mounter. Implemented in main.cpp, so
// web actions go through exactly the same code as the buttons on the DS.
#include <stddef.h>
#include <nds/ndstypes.h>

struct WebImageInfo
{
    const char* name;
    u64 size;
    const char* kind;   ///< short description ("FATX", "ISO 9660", "BIN/CUE"...) or ""
    bool mounted;
    bool isCue;
    bool isDisc;        ///< mounts as a CD/DVD drive by default
};

/// The same details the DS shows on its top screen for the selected image.
struct WebImageDetail
{
    const char* name;
    u64 size;
    u32 sectors;
    u32 trailingBytes;  ///< bytes past the last whole 512-byte sector (ignored)
    const char* format; ///< e.g. "FATX (Xbox)", "ISO 9660"
    const char* detail; ///< second format line, may be ""
    const char* label;  ///< volume label, may be ""
    char layout[48];    ///< "contiguous", "3 pieces on SD", or the problem
    int layoutState;    ///< 0 ok, 1 note, 2 can't mount
    char hint[48];      ///< how A mounts it, e.g. "Mounts as a DVD drive"
    bool mounted;
};

struct WebStatus
{
    bool mounted;
    bool sdShared;
    bool readOnly;
    bool cd;
    bool hostEjected;
    bool safeToUnmount;
    bool busy;          ///< host is using the drive
    const char* mountedName;
    const char* usbState;
    u32 readKBs;
    const char* fsType;
    u32 maxImageMiB;    // largest image that can be created now (file limit and free space)
    u32 fsLimitMiB;     // the filesystem's own per-file limit
};

enum class WebMountMode
{
    Auto,       ///< like A on the DS
    ReadOnly,   ///< like L+A
    Disc        ///< like R+A
};

int webBridge_imageCount();
/// Reads the image (format, label, layout on the SD card) like the DS does when
/// the cursor rests on it. False if there's no such image.
bool webBridge_detail(const char* name, WebImageDetail& out);
bool webBridge_image(int index, WebImageInfo& out);
void webBridge_status(WebStatus& out);

// Actions return true on success; msg gets a short human-readable result.
bool webBridge_mount(const char* name, WebMountMode mode, char* msg, size_t msgSize);
bool webBridge_unmount(bool force, char* msg, size_t msgSize);
bool webBridge_reinsert(char* msg, size_t msgSize);
bool webBridge_delete(const char* name, char* msg, size_t msgSize);
bool webBridge_create(const char* name, u32 mib, char* msg, size_t msgSize);
bool webBridge_rescan(char* msg, size_t msgSize);
bool webBridge_shareSd(char* msg, size_t msgSize);
