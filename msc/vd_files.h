#pragma once
// The image the USB drive serves, as files on the Vita's storage.
//
// DSPicoDrive's ImageDisk reads "SD card sectors" through a list of extents.
// On the Vita an image is one file (disk image, ISO) or several (the .bin
// files of a BIN/CUE disc). They are laid out back to back in one virtual
// sector space, each starting on a 512-byte sector, exactly like DSPicoDrive's
// "virtual image" for BIN/CUE (cdLayout.h), and ImageDisk's extents map the
// image 1:1 onto that space. Portable C: also built for the host tests.
#include <stdint.h>
#include <stdbool.h>

#define VD_MAX_FILES 99

typedef struct
{
    int (*pread)(int fd, void* buf, uint32_t len, uint64_t offset);         // bytes read or < 0
    int (*pwrite)(int fd, const void* buf, uint32_t len, uint64_t offset);  // bytes written or < 0
} VdFileIo;

typedef struct
{
    int fd;
    uint64_t size;          // bytes
    uint32_t firstSector;   // where it starts in the virtual sector space
    uint32_t sectors;       // ceil(size / 512)
} VdFile;

#ifdef __cplusplus
extern "C" {
#endif
void vdfiles_setIo(const VdFileIo* io);
/// Lays the files out; returns the total sectors (0 if too big for 32 bits).
uint32_t vdfiles_set(VdFile* files, int count);
void vdfiles_clear(void);
/// Sector reads/writes in the virtual space. Bytes past a file's end (the
/// padding up to its last sector) read as zeros; writes there are dropped.
bool vdfiles_read(uint32_t sector, uint32_t count, void* buffer);
bool vdfiles_write(uint32_t sector, uint32_t count, const void* buffer);
/// Write combining (vd_files.c): consecutive writes are held in `buffer` and
/// written as one. NULL turns it off (every write goes straight to the file).
void vdfiles_setCache(void* buffer, uint32_t size);
bool vdfiles_flush(void);           // writes out what's held; false on a write error
uint32_t vdfiles_pending(void);     // bytes held, not yet in the file
uint32_t vdfiles_writeErrors(void); // held writes that failed later (already acknowledged)
#ifdef __cplusplus
}
#endif
