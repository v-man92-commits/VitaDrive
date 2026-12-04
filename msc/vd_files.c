#include <string.h>
#include "vd_files.h"
#include "libtwl/rtos/rtosMutex.h"

static VdFileIo sIo;
static VdFile* sFiles;
static int sCount;

// ---- write combining ---------------------------------------------------------------
// The PC sends a big write as 32 KB pieces. Written to the memory card one
// by one they crawl (0-290 KB/s copying to an image, 04 Dec 15:35), while 4 MB
// writes reach ~10 MB/s. So pieces that follow on from each other are
// collected here and written as one, up to the cache size. Everything is
// written out before anything that could need it: an overlapping read, a
// write elsewhere, any other command from the PC (sync, eject, test unit
// ready...), 100 ms without writes (vd_usbd.c), and unmounting.
static rtos_mutex_t sWcMutex;
static uint8_t* sWc;
static uint32_t sWcSize, sWcLen, sWcErrors;
static int sWcFile = -1;
static uint64_t sWcOff;

void vdfiles_setCache(void* buffer, uint32_t size)
{
    rtos_lockMutex(&sWcMutex);
    sWc = (uint8_t*)buffer;
    sWcSize = buffer ? size : 0;
    sWcLen = 0;
    sWcFile = -1;
    rtos_unlockMutex(&sWcMutex);
}

static bool flushLocked(void)
{
    if (!sWcLen)
        return true;
    bool ok = sWcFile >= 0 && sWcFile < sCount &&
              sIo.pwrite(sFiles[sWcFile].fd, sWc, sWcLen, sWcOff) == (int)sWcLen;
    if (!ok)
        sWcErrors++;
    sWcLen = 0;
    sWcFile = -1;
    return ok;
}

bool vdfiles_flush(void)
{
    rtos_lockMutex(&sWcMutex);
    bool ok = flushLocked();
    rtos_unlockMutex(&sWcMutex);
    return ok;
}

uint32_t vdfiles_pending(void) { return sWcLen; }
uint32_t vdfiles_writeErrors(void) { return sWcErrors; }

void vdfiles_setIo(const VdFileIo* io)
{
    sIo = *io;
}

uint32_t vdfiles_set(VdFile* files, int count)
{
    uint64_t next = 0;
    for (int i = 0; i < count; i++)
    {
        uint64_t sectors = (files[i].size + 511) / 512;
        if (next + sectors > 0xFFFFFFFFull)
            return 0;
        files[i].firstSector = (uint32_t)next;
        files[i].sectors = (uint32_t)sectors;
        next += sectors;
    }
    sFiles = files;
    sCount = count;
    return (uint32_t)next;
}

void vdfiles_clear(void)
{
    rtos_lockMutex(&sWcMutex);
    flushLocked();
    sFiles = 0;
    sCount = 0;
    rtos_unlockMutex(&sWcMutex);
}

static int findFile(uint32_t sector)
{
    int lo = 0, hi = sCount - 1;
    while (lo <= hi)
    {
        int mid = (lo + hi) / 2;
        if (sector < sFiles[mid].firstSector)
            hi = mid - 1;
        else if (sector >= sFiles[mid].firstSector + sFiles[mid].sectors)
            lo = mid + 1;
        else
            return mid;
    }
    return -1;
}

static bool transfer(uint32_t sector, uint32_t count, uint8_t* buf, bool write)
{
    while (count)
    {
        int i = findFile(sector);
        if (i < 0)
            return false;
        const VdFile* f = &sFiles[i];
        uint32_t n = f->firstSector + f->sectors - sector;
        if (n > count)
            n = count;
        uint64_t off = (uint64_t)(sector - f->firstSector) * 512;
        uint32_t bytes = n * 512;
        uint32_t inFile = off >= f->size ? 0 : (f->size - off < bytes ? (uint32_t)(f->size - off) : bytes);
        if (inFile && write)
        {
            if (sWcLen && (sWcFile != i || off != sWcOff + sWcLen || sWcLen + inFile > sWcSize))
                if (!flushLocked())
                    return false;
            if (inFile < sWcSize)
            {
                if (!sWcLen)
                {
                    sWcFile = i;
                    sWcOff = off;
                }
                memcpy(sWc + sWcLen, buf, inFile);
                sWcLen += inFile;
                if (sWcLen == sWcSize && !flushLocked())
                    return false;
            }
            else if (sIo.pwrite(f->fd, buf, inFile, off) != (int)inFile)
                return false;
        }
        else if (inFile)
        {
            // what's still in the cache must reach the file before it's read back
            if (sWcLen && sWcFile == i && off < sWcOff + sWcLen && off + inFile > sWcOff)
                if (!flushLocked())
                    return false;
            if (sIo.pread(f->fd, buf, inFile, off) != (int)inFile)
                return false;
        }
        if (!write && inFile < bytes)
            memset(buf + inFile, 0, bytes - inFile);
        sector += n;
        count -= n;
        buf += bytes;
    }
    return true;
}

bool vdfiles_read(uint32_t sector, uint32_t count, void* buffer)
{
    rtos_lockMutex(&sWcMutex);
    bool ok = transfer(sector, count, (uint8_t*)buffer, false);
    rtos_unlockMutex(&sWcMutex);
    return ok;
}

bool vdfiles_write(uint32_t sector, uint32_t count, const void* buffer)
{
    rtos_lockMutex(&sWcMutex);
    bool ok = transfer(sector, count, (uint8_t*)buffer, true);
    rtos_unlockMutex(&sWcMutex);
    return ok;
}
