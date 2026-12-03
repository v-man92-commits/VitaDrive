#include "imageinfo.h"

static unsigned rd16(const unsigned char* p) { return p[0] | (p[1] << 8); }
static uint32_t rd32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

static int same(const unsigned char* p, const char* s)
{
    for (; *s; s++, p++)
        if (*p != (unsigned char)*s)
            return 0;
    return 1;
}

static void setName(VdImageInfo* out, const char* name, VdKind kind)
{
    unsigned i = 0;
    for (; name[i] && i < sizeof(out->name) - 1; i++)
        out->name[i] = name[i];
    out->name[i] = 0;
    out->kind = kind;
}

static int fatBoot(const unsigned char* s, VdImageInfo* out)
{
    if (same(s + 3, "EXFAT   "))
    {
        setName(out, "exFAT", VD_KIND_FAT);
        return 1;
    }
    if (same(s + 3, "NTFS    "))
    {
        setName(out, "NTFS", VD_KIND_OTHER_DISK);
        return 1;
    }
    if (s[0x1FE] != 0x55 || s[0x1FF] != 0xAA || (s[0] != 0xEB && s[0] != 0xE9))
        return 0;
    unsigned bps = rd16(s + 0x0B);
    if (bps < 512 || bps > 4096 || s[0x0D] == 0)
        return 0;
    if (same(s + 0x52, "FAT32") || (rd16(s + 0x16) == 0 && rd32(s + 0x24) != 0))
        setName(out, "FAT32", VD_KIND_FAT);
    else if (same(s + 0x36, "FAT12"))
        setName(out, "FAT12", VD_KIND_FAT);
    else
        setName(out, "FAT16", VD_KIND_FAT);
    return 1;
}

void vd_detect(VdReadFn read, void* ctx, uint64_t size, VdImageInfo* out)
{
    static unsigned char s[512], v[512];
    setName(out, "Unknown", VD_KIND_UNKNOWN);
    if (size < 512 || read(ctx, 0, s, 512) != 512)
    {
        setName(out, size < 512 ? "Too small" : "Unreadable", VD_KIND_UNKNOWN);
        return;
    }
    if (same(s, "FATX"))
    {
        setName(out, "FATX (Xbox)", VD_KIND_OTHER_DISK);
        return;
    }
    if (same(s, "XTAF"))
    {
        setName(out, "XTAF (Xbox 360)", VD_KIND_OTHER_DISK);
        return;
    }
    if (size >= 0x8000 + 512 && read(ctx, 0x8000, v, 512) == 512)
    {
        if (same(v + 1, "CD001"))
        {
            setName(out, "ISO9660", VD_KIND_DISC);
            return;
        }
        if (same(v + 1, "BEA01") || same(v + 1, "NSR0"))
        {
            setName(out, "UDF", VD_KIND_DISC);
            return;
        }
    }
    if (fatBoot(s, out))
        return;
    if (s[0x1FE] == 0x55 && s[0x1FF] == 0xAA)
    {
        int parts = 0;
        unsigned char first = 0;
        for (int i = 0; i < 4; i++)
        {
            unsigned char t = s[0x1BE + i * 16 + 4];
            if (t)
            {
                if (!parts)
                    first = t;
                parts++;
            }
        }
        if (parts)
        {
            setName(out, first == 0xEE ? "GPT disk" : "MBR disk", VD_KIND_OTHER_DISK);
            return;
        }
    }
    if (size >= 0x80000 + 512 && read(ctx, 0x80000, v, 512) == 512 && same(v, "FATX"))
    {
        setName(out, "Xbox HDD (FATX)", VD_KIND_OTHER_DISK);
        return;
    }
    if (size >= 0x10000 + 20 && read(ctx, 0x10000, v, 20) == 20 && same(v, "MICROSOFT*XBOX*MEDIA"))
    {
        setName(out, "Xbox game disc", VD_KIND_DISC);
        return;
    }
    int blank = 1;
    for (int i = 1; i < 512; i++)
        if (s[i] != s[0])
            blank = 0;
    setName(out, blank ? "Blank" : "Unknown", VD_KIND_OTHER_DISK);
}

void vd_formatSize(char* out, unsigned outSize, uint64_t bytes)
{
    static const char* units[] = { "B", "KB", "MB", "GB", "TB" };
    int u = 0;
    uint64_t whole = bytes, frac = 0;
    while (whole >= 1024 && u < 4)
    {
        frac = (whole % 1024) * 10 / 1024;
        whole /= 1024;
        u++;
    }
    // tiny formatter so this file needs no libc
    char tmp[24];
    int n = 0;
    char digits[24];
    int d = 0;
    uint64_t w = whole;
    do { digits[d++] = (char)('0' + w % 10); w /= 10; } while (w);
    while (d)
        tmp[n++] = digits[--d];
    if (u > 0 && whole < 10)
    {
        tmp[n++] = '.';
        tmp[n++] = (char)('0' + frac);
    }
    tmp[n++] = ' ';
    for (const char* p = units[u]; *p; p++)
        tmp[n++] = *p;
    tmp[n] = 0;
    unsigned i = 0;
    for (; tmp[i] && i + 1 < outSize; i++)
        out[i] = tmp[i];
    if (outSize)
        out[i] = 0;
}

static char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static int endsWith(const char* name, const char* ext)
{
    unsigned n = 0, e = 0;
    while (name[n]) n++;
    while (ext[e]) e++;
    if (e > n)
        return 0;
    for (unsigned i = 0; i < e; i++)
        if (lower(name[n - e + i]) != ext[i])
            return 0;
    return 1;
}

int vd_isImageName(const char* name)
{
    if (!name[0] || name[0] == '.')
        return 0;
    static const char* skip[] = { ".txt", ".cue", ".cdt", ".log", ".ini", ".md", ".sfo", ".vpk", 0 };
    for (int i = 0; skip[i]; i++)
        if (endsWith(name, skip[i]))
            return 0;
    return 1;
}

int vd_nameCompare(const char* a, const char* b)
{
    for (;; a++, b++)
    {
        char x = lower(*a), y = lower(*b);
        if (x != y || !x)
            return (unsigned char)x - (unsigned char)y;
    }
}
