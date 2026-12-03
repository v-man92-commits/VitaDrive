#include <string.h>
#include "vd_files.h"

static VdFileIo sIo;
static VdFile* sFiles;
static int sCount;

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
    sFiles = 0;
    sCount = 0;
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
        if (inFile)
        {
            int r = write ? sIo.pwrite(f->fd, buf, inFile, off) : sIo.pread(f->fd, buf, inFile, off);
            if (r != (int)inFile)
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
    return transfer(sector, count, (uint8_t*)buffer, false);
}

bool vdfiles_write(uint32_t sector, uint32_t count, const void* buffer)
{
    return transfer(sector, count, (uint8_t*)buffer, true);
}
