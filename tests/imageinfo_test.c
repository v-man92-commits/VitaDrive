// Host test for app/imageinfo.c: builds small images in memory and checks
// what they're detected as (same cases as DSPicoDrive's info_test).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../app/imageinfo.h"

static int fails, passes;
#define CHECK(c, ...) do { if (c) passes++; else { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { unsigned char* data; uint64_t size; } Mem;
static int memRead(void* ctx, uint64_t off, void* buf, unsigned len)
{
    Mem* m = ctx;
    if (off >= m->size) return 0;
    if (off + len > m->size) len = (unsigned)(m->size - off);
    memcpy(buf, m->data + off, len);
    return (int)len;
}
static void check(const char* what, Mem* m, const char* name, VdKind kind)
{
    VdImageInfo info;
    vd_detect(memRead, m, m->size, &info);
    CHECK(!strcmp(info.name, name) && info.kind == kind, "%s: got %s/%d want %s/%d", what, info.name, info.kind, name, kind);
}
static Mem img(uint64_t size) { Mem m = { calloc(1, size), size }; return m; }

int main(void)
{
    Mem m = img(8 << 20);
    memcpy(m.data, "FATX", 4); check("FATX", &m, "FATX (Xbox)", VD_KIND_OTHER_DISK);
    memset(m.data, 0, 16); memcpy(m.data, "XTAF", 4); check("XTAF", &m, "XTAF (Xbox 360)", VD_KIND_OTHER_DISK);
    memset(m.data, 0, 512); check("blank", &m, "Blank", VD_KIND_OTHER_DISK);
    // FAT32 superfloppy
    unsigned char* s = m.data;
    s[0] = 0xEB; s[0x0B] = 0; s[0x0C] = 2; s[0x0D] = 8; memcpy(s + 0x52, "FAT32   ", 8); s[0x1FE] = 0x55; s[0x1FF] = 0xAA;
    check("FAT32", &m, "FAT32", VD_KIND_FAT);
    memset(s, 0, 512); s[0] = 0xEB; s[0x0C] = 2; s[0x0D] = 4; s[0x16] = 1; memcpy(s + 0x36, "FAT16   ", 8); s[0x1FE] = 0x55; s[0x1FF] = 0xAA;
    check("FAT16", &m, "FAT16", VD_KIND_FAT);
    memset(s, 0, 512); memcpy(s + 3, "EXFAT   ", 8); check("exFAT", &m, "exFAT", VD_KIND_FAT);
    memset(s, 0, 512); memcpy(s + 3, "NTFS    ", 8); check("NTFS", &m, "NTFS", VD_KIND_OTHER_DISK);
    memset(s, 0, 512); s[0x1BE + 4] = 0x0C; s[0x1FE] = 0x55; s[0x1FF] = 0xAA; check("MBR", &m, "MBR disk", VD_KIND_OTHER_DISK);
    s[0x1BE + 4] = 0xEE; check("GPT", &m, "GPT disk", VD_KIND_OTHER_DISK);
    memset(s, 0, 512); memcpy(m.data + 0x8001, "CD001", 5); check("ISO", &m, "ISO9660", VD_KIND_DISC);
    // hybrid ISO (MBR at 0) still a disc
    s[0x1BE + 4] = 0x17; s[0x1FE] = 0x55; s[0x1FF] = 0xAA; check("hybrid ISO", &m, "ISO9660", VD_KIND_DISC);
    memset(m.data, 0, 0x9000); memcpy(m.data + 0x8001, "BEA01", 5); check("UDF", &m, "UDF", VD_KIND_DISC);
    memset(m.data, 0, 0x9000); memcpy(m.data + 0x80000, "FATX", 4); s[5] = 1; check("Xbox HDD", &m, "Xbox HDD (FATX)", VD_KIND_OTHER_DISK);
    memset(m.data, 0, 0x81000); memcpy(m.data + 0x10000, "MICROSOFT*XBOX*MEDIA", 20); s[7] = 3; check("XISO", &m, "Xbox game disc", VD_KIND_DISC);
    Mem t = img(100); check("tiny", &t, "Too small", VD_KIND_UNKNOWN);

    char b[16];
    vd_formatSize(b, sizeof b, 8ull << 20); CHECK(!strcmp(b, "8.0 MB"), "size %s", b);
    vd_formatSize(b, sizeof b, 512ull << 20); CHECK(!strcmp(b, "512 MB"), "size %s", b);
    vd_formatSize(b, sizeof b, 4294966784ull); CHECK(!strcmp(b, "3.9 GB"), "size %s", b);
    vd_formatSize(b, sizeof b, 700); CHECK(!strcmp(b, "700 B"), "size %s", b);
    vd_formatSize(b, 4, 512ull << 20); CHECK(!strcmp(b, "512"), "truncated %s", b);
    CHECK(vd_isImageName("game.iso") && vd_isImageName("XBOX.IMG") && !vd_isImageName("notes.TXT") && !vd_isImageName(".hidden") && vd_isImageName("a.cue"), "names (cue sheets are listed)");
    CHECK(vd_nameCompare("abc", "ABD") < 0 && vd_nameCompare("B", "a") > 0 && vd_nameCompare("Same", "same") == 0, "compare");
    free(m.data); free(t.data);
    printf("imageinfo: %d checks passed, %d failed\n", passes, fails);
    return fails != 0;
}
