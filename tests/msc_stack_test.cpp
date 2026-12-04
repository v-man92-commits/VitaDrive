#include <algorithm>
// The VitaDrive USB storage stack end to end on the host: TinyUSB's MSC class
// (DSPicoDrive's patched copy) + ImageDisk + OpticalDrive + vd_files/vd_mount,
// driven by a fake USB host. Only vd_usbd.c (SceUdcd) is Vita-only.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <string>
#include <fcntl.h>
#include <unistd.h>
#include "common.h"
#include "tusb.h"
#include "device/dcd.h"
#include "ImageDisk.h"
#include "CueSheet.h"
#include "../app/cue_cdtext.h"
#include "vd_mount.h"

int gFails, gPasses;
#define CHECK(c, ...) do { if (c) gPasses++; else { gFails++; printf("  FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
extern const VdFileIo gHostIo;
static unsigned gPwrites;   // writes that reach the "card"
static int countPread(int fd, void* b, uint32_t len, uint64_t off) { return gHostIo.pread(fd, b, len, off); }
static int countPwrite(int fd, const void* b, uint32_t len, uint64_t off) { gPwrites++; return gHostIo.pwrite(fd, b, len, off); }
static const VdFileIo gCountingIo = { countPread, countPwrite };

// ---- fake device controller + host (as DSPicoDrive's cdda_test) --------------
extern "C" {
uint16_t mscd_open(uint8_t rhport, tusb_desc_interface_t const* itf_desc, uint16_t max_len);
bool mscd_xfer_cb(uint8_t rhport, uint8_t ep_addr, xfer_result_t event, uint32_t xferred_bytes);
bool mscd_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const* request);
void mscd_init(void);
void tud_mount_cb(void);
static uint8_t* gOutBuf; static uint16_t gOutLen; static uint8_t* gInBuf; static uint16_t gInLen; static bool gInArmed, gInStalled;
bool usbd_open_edpt_pair(uint8_t, uint8_t const*, uint8_t, uint8_t, uint8_t* out, uint8_t* in) { *out = 0x02; *in = 0x81; return true; }
bool usbd_edpt_xfer(uint8_t, uint8_t ep, uint8_t* buf, uint16_t len) { if (ep & 0x80) { gInBuf = buf; gInLen = len; gInArmed = true; } else { gOutBuf = buf; gOutLen = len; } return true; }
bool usbd_edpt_busy(uint8_t, uint8_t) { return false; }
void usbd_edpt_stall(uint8_t, uint8_t ep) { if (ep & 0x80) gInStalled = true; }
void usbd_edpt_clear_stall(uint8_t, uint8_t ep) { if (ep & 0x80) gInStalled = false; }
bool usbd_edpt_stalled(uint8_t, uint8_t ep) { return (ep & 0x80) && gInStalled; }
void dcd_event_handler(dcd_event_t const*, bool) { printf("  unexpected dcd event\n"); gFails++; }
bool tud_control_xfer(uint8_t, tusb_control_request_t const*, void*, uint16_t) { return true; }
bool tud_control_status(uint8_t, tusb_control_request_t const*) { return true; }
}

static std::vector<u8> command(const u8* cdb, int cdbLen, u32 len, bool in, int* status, const u8* outData = nullptr)
{
    u8 cbw[31] = { 'U', 'S', 'B', 'C', 1, 2, 3, 4 };
    cbw[8] = len; cbw[9] = len >> 8; cbw[10] = len >> 16; cbw[11] = len >> 24;
    cbw[12] = in ? 0x80 : 0; cbw[14] = cdbLen; memcpy(cbw + 15, cdb, cdbLen);
    memcpy(gOutBuf, cbw, 31);
    gInArmed = false;
    mscd_xfer_cb(0, 0x02, XFER_RESULT_SUCCESS, 31);
    std::vector<u8> data;
    *status = -1;
    u32 sent = 0;
    for (int guard = 0; guard < 1000000; guard++) {
        if (!in && !gInArmed && sent < len) { // host sends OUT data
            u32 n = len - sent < gOutLen ? len - sent : gOutLen;
            memcpy(gOutBuf, outData + sent, n); sent += n;
            mscd_xfer_cb(0, 0x02, XFER_RESULT_SUCCESS, n);
            continue;
        }
        if (gInStalled) {
            gInStalled = false; gInArmed = false;
            tusb_control_request_t req = {}; req.bmRequestType = 0x02; req.bRequest = 1; req.wIndex = 0x81;
            mscd_control_xfer_cb(0, CONTROL_STAGE_SETUP, &req);
        }
        if (!gInArmed) break;
        gInArmed = false;
        if (gInLen == 13 && !memcmp(gInBuf, "USBS", 4)) {
            *status = gInBuf[12];
            mscd_xfer_cb(0, 0x81, XFER_RESULT_SUCCESS, 13);
            return data;
        }
        data.insert(data.end(), gInBuf, gInBuf + gInLen);
        mscd_xfer_cb(0, 0x81, XFER_RESULT_SUCCESS, gInLen);
    }
    return data;
}
static void be32(u8* p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static u32 rdbe32(const u8* p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static int st;
static std::vector<u8> mediaCommand(const u8* cdb, int cdbLen, u32 len, int* status)
{
    auto d = command(cdb, cdbLen, len, true, status);
    if (*status != 0) d = command(cdb, cdbLen, len, true, status); // after "medium may have changed"
    return d;
}
// like a real host: a failed command is followed by REQUEST SENSE (which also clears it)
static void clearUnitAttention()
{
    u8 tur[6] = {}, rs[6] = { 0x03, 0, 0, 0, 18, 0 };
    for (int i = 0; i < 3; i++) { command(tur, 6, 0, true, &st); if (st == 0) break; command(rs, 6, 18, true, &st); }
}

static std::string writeFile(const char* name, const std::vector<u8>& d)
{
    std::string p = std::string("/tmp/vdmsc_") + name;
    FILE* f = fopen(p.c_str(), "wb"); fwrite(d.data(), 1, d.size(), f); fclose(f);
    return p;
}
static VdFile openFile(const std::string& p, bool rw)
{
    VdFile f = {}; f.fd = open(p.c_str(), rw ? O_RDWR : O_RDONLY);
    f.size = (u64)lseek(f.fd, 0, SEEK_END); return f;
}
static std::vector<u8> pattern(size_t n, u32 seed) { std::vector<u8> v(n); for (size_t i = 0; i < n; i++) v[i] = (u8)((i * 31 + seed * 7 + (i >> 9)) ^ seed); return v; }

int main()
{
    vdfiles_setIo(&gCountingIo);
    static u8 cache[256 * 1024];
    vdfiles_setCache(cache, sizeof cache);
    imageDisk_init();
    mscd_init();
    u8 itf[9 + 7 + 7] = { 9, 4, 0, 0, 2, 8, 6, 0x50, 0, 7, 5, 0x81, 2, 0, 2, 0, 7, 5, 0x02, 2, 0, 2, 0 };
    CHECK(mscd_open(0, (tusb_desc_interface_t const*)itf, sizeof itf) == sizeof itf, "mscd_open");
    tud_mount_cb();

    // ---- disk image: read, write, capacity -----------------------------------------
    {
        auto img = pattern(1 << 20, 1);
        std::string path = writeFile("disk.img", img);
        VdFile files[1] = { openFile(path, true) };
        VdMountRequest req = {}; req.media = MOUNT_MEDIA_DISK;
        CHECK(vdmount_mount(files, 1, &req) == MOUNT_RESULT_OK, "mount disk");
        clearUnitAttention();
        u8 inq[6] = { 0x12, 0, 0, 0, 36, 0 };
        auto d = command(inq, 6, 36, true, &st);
        CHECK(st == 0 && d.size() == 36 && (d[0] & 0x1F) == 0, "inquiry disk: st %d len %zu type %d", st, d.size(), d.empty() ? -1 : d[0]);
        u8 cap[10] = { 0x25 };
        d = command(cap, 10, 8, true, &st);
        CHECK(st == 0 && d.size() == 8 && rdbe32(&d[0]) == 2047 && rdbe32(&d[4]) == 512, "capacity disk");
        u8 rd[10] = { 0x28 }; be32(rd + 2, 100); rd[8] = 40;
        d = command(rd, 10, 40 * 512, true, &st);
        CHECK(st == 0 && d.size() == 40 * 512 && !memcmp(d.data(), &img[100 * 512], 40 * 512), "read10 disk");
        auto wdata = pattern(16 * 512, 9);
        u8 wr[10] = { 0x2A }; be32(wr + 2, 2000); wr[8] = 16;
        command(wr, 10, 16 * 512, false, &st, wdata.data());
        CHECK(st == 0, "write10 status %d", st);
        CHECK(vdfiles_flush(), "flush (the USB layer does this on the next command / when idle)");
        std::vector<u8> back(16 * 512);
        CHECK(pread(files[0].fd, back.data(), back.size(), 2000 * 512) == (ssize_t)back.size() && back == wdata, "write reached the file");
        u8 ms[6] = { 0x1A, 0, 0x3F, 0, 192, 0 };
        d = command(ms, 6, 192, true, &st);
        CHECK(st == 0 && d.size() >= 4 && (d[2] & 0x80) == 0, "mode sense: writable (st %d len %zu)", st, d.size());
        u8 bad[10] = { 0x28 }; be32(bad + 2, 2047); bad[8] = 2;
        d = command(bad, 10, 1024, true, &st);
        CHECK(st == 1, "read past the end fails (st %d)", st);
        CHECK(vdmount_unmount() == MOUNT_RESULT_OK, "unmount disk");
        close(files[0].fd);
    }

    // ---- write combining (vd_files.c) ------------------------------------------------------
    {
        const u32 SECTORS = 8192;                       // 4 MB image
        auto model = pattern(SECTORS * 512, 21);
        std::string path = writeFile("wc.img", model);
        VdFile files[1] = { openFile(path, true) };
        VdMountRequest req = {}; req.media = MOUNT_MEDIA_DISK;
        CHECK(vdmount_mount(files, 1, &req) == MOUNT_RESULT_OK, "mount for write combining");
        clearUnitAttention();
        auto wr = [&](u32 lba, u32 n, const u8* data) {
            u8 c[10] = { 0x2A }; be32(c + 2, lba); c[7] = (u8)(n >> 8); c[8] = (u8)n;
            command(c, 10, n * 512, false, &st, data);
            return st;
        };
        auto rd = [&](u32 lba, u32 n) {
            u8 c[10] = { 0x28 }; be32(c + 2, lba); c[7] = (u8)(n >> 8); c[8] = (u8)n;
            return command(c, 10, n * 512, true, &st);
        };
        // 2 MB sequential in 64 KB commands (TinyUSB passes them on in 32 KB pieces)
        gPwrites = 0;
        auto big = pattern(2 << 20, 22);
        bool ok = true;
        for (u32 i = 0; i < 32; i++)
            ok = ok && wr(i * 128, 128, &big[i * 65536]) == 0;
        CHECK(vdfiles_flush(), "flush");
        memcpy(&model[0], big.data(), big.size());
        CHECK(ok && gPwrites <= 9, "2 MB sequential: %u card writes (was 64 without combining)", gPwrites);
        std::vector<u8> file(model.size());
        CHECK(pread(files[0].fd, file.data(), file.size(), 0) == (ssize_t)file.size() && file == model, "sequential data on the card");
        // a read overlapping held data sees it
        auto w1 = pattern(40 * 512, 23);
        wr(5000, 40, w1.data());
        memcpy(&model[5000 * 512], w1.data(), w1.size());
        CHECK(vdfiles_pending() == 40 * 512, "held, not yet written (%u)", vdfiles_pending());
        auto d = rd(5020, 30);
        CHECK(st == 0 && !memcmp(d.data(), &model[5020 * 512], 30 * 512), "overlapping read returns the new data");
        CHECK(vdfiles_pending() == 0, "overlapping read wrote it out first");
        // a read elsewhere leaves held data alone
        wr(6000, 8, w1.data());
        memcpy(&model[6000 * 512], w1.data(), 8 * 512);
        d = rd(100, 4);
        CHECK(st == 0 && !memcmp(d.data(), &model[100 * 512], 4 * 512) && vdfiles_pending() == 8 * 512, "unrelated read: still held");
        // random reads and writes against a model, then unmount: everything on the card
        u32 seed = 12345;
        auto rnd = [&](u32 n) { seed = seed * 1103515245u + 12345u; return (seed >> 8) % n; };
        ok = true;
        for (int op = 0; op < 600 && ok; op++)
        {
            u32 n = 1 + rnd(256), lba = rnd(SECTORS - n);
            if (rnd(100) < 50)   // runs of following writes, like a file copy
                lba = (u32)std::min<u64>(SECTORS - n, (u64)rnd(4) * 1024 + (u32)op % 8 * 256);
            if (rnd(3))
            {
                auto w = pattern(n * 512, (u32)op + 100);
                ok = wr(lba, n, w.data()) == 0;
                memcpy(&model[(size_t)lba * 512], w.data(), w.size());
            }
            else
            {
                d = rd(lba, n);
                ok = st == 0 && !memcmp(d.data(), &model[(size_t)lba * 512], (size_t)n * 512);
            }
        }
        CHECK(ok, "600 random reads/writes match the model");
        CHECK(vdmount_unmount() == MOUNT_RESULT_OK, "unmount");
        CHECK(pread(files[0].fd, file.data(), file.size(), 0) == (ssize_t)file.size() && file == model, "after unmount the card has every write");
        CHECK(vdfiles_writeErrors() == 0, "no deferred write errors");
        close(files[0].fd);
    }

    // ---- ISO as a CD/DVD drive -------------------------------------------------------------
    {
        auto iso = pattern(300 * 2048 + 100, 3); // trailing partial sector ignored
        std::string path = writeFile("disc.iso", iso);
        VdFile files[1] = { openFile(path, false) };
        VdMountRequest req = {}; req.media = MOUNT_MEDIA_CDROM;
        CHECK(vdmount_mount(files, 1, &req) == MOUNT_RESULT_OK, "mount iso");
        clearUnitAttention();
        u8 inq[6] = { 0x12, 0, 0, 0, 36, 0 };
        auto d = command(inq, 6, 36, true, &st);
        CHECK(st == 0 && d.size() == 36 && (d[0] & 0x1F) == 5, "inquiry: CD/DVD drive");
        u8 cap[10] = { 0x25 };
        d = command(cap, 10, 8, true, &st);
        CHECK(st == 0 && rdbe32(&d[0]) == 299 && rdbe32(&d[4]) == 2048, "iso capacity %u", d.size() == 8 ? rdbe32(&d[0]) : 0);
        u8 rd[10] = { 0x28 }; be32(rd + 2, 10); rd[8] = 5;
        d = command(rd, 10, 5 * 2048, true, &st);
        CHECK(st == 0 && d.size() == 5 * 2048 && !memcmp(d.data(), &iso[10 * 2048], 5 * 2048), "iso read10");
        u8 toc[10] = { 0x43, 0, 0, 0, 0, 0, 0, 0, 20, 0 };
        d = mediaCommand(toc, 10, 20, &st);
        CHECK(st == 0 && d.size() >= 12 && d[2] == 1 && d[3] == 1, "iso TOC: one track (st %d len %zu %02x %02x)", st, d.size(), d.size() > 3 ? d[2] : 0, d.size() > 3 ? d[3] : 0);
        u8 wr[10] = { 0x2A }; be32(wr + 2, 0); wr[8] = 1;
        std::vector<u8> z(2048);
        command(wr, 10, 2048, false, &st, z.data());
        CHECK(st == 1, "iso is read-only (st %d)", st);
        CHECK(vdmount_unmount() == MOUNT_RESULT_OK, "unmount iso");
        close(files[0].fd);
    }

    // ---- BIN/CUE in two files (data + audio), the second starts padded -----------------------
    {
        const u32 f1 = 150, f2 = 300;           // frames
        auto bin1 = pattern(f1 * 2352, 5), bin2 = pattern(f2 * 2352 + 0, 6);
        bin2.resize(bin2.size());
        std::string p1 = writeFile("Game (Track 1).bin", bin1), p2 = writeFile("Game (Track 2).bin", bin2);
        const char* cue = "PERFORMER \"Some Band\"\nTITLE \"An Album With A Long Name\"\n"
                          "FILE \"Game (Track 1).bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n"
                          "FILE \"Game (Track 2).bin\" BINARY\n  TRACK 02 AUDIO\n    TITLE \"Song Two\"\n    PERFORMER \"Some Band\"\n"
                          "    INDEX 00 00:00:00\n    INDEX 01 00:02:00\n";
        static CueSheet sheet;
        CHECK(cue_parse(cue, strlen(cue), sheet) == CueError::None, "cue parse");
        static VdMountRequest req; memset(&req, 0, sizeof req);
        u64 sizes[2] = { bin1.size(), bin2.size() };
        u32 starts[2], total = 0;
        CHECK(cue_buildLayout(sheet, sizes, req.layout, starts, total) == CueError::None, "layout");
        VdFile files[2] = { openFile(p1, false), openFile(p2, false) };
        req.media = MOUNT_MEDIA_CDROM; req.hasLayout = 1;
        // CD-Text from the cue's TITLE/PERFORMER lines (app/cue_cdtext.cpp)
        req.cdTextLength = cdTextFromCue(cue, req.cdText, sizeof(req.cdText));
        CHECK(req.cdTextLength > 0 && req.cdTextLength % 18 == 0, "CD-Text built (%u bytes)", req.cdTextLength);
        {
            static u8 copy[CD_TEXT_MAX_BYTES], scratch[CD_TEXT_MAX_BYTES];
            memcpy(copy, req.cdText, req.cdTextLength);
            CHECK(cue_normalizeCdText(copy, req.cdTextLength, scratch) == req.cdTextLength, "CD-Text CRCs all valid");
            char title[64];
            cue_cdTextTitle(req.cdText, req.cdTextLength, title, sizeof title);
            CHECK(!strcmp(title, "An Album With A Long Name"), "CD-Text album title '%s'", title);
            u32 last = req.cdTextLength / 18 - 1;
            CHECK(req.cdText[last * 18] == 0x8F && req.cdText[last * 18 + 2] == last, "size info packs last, sequence numbers run on");
        }
        CHECK(vdmount_mount(files, 2, &req) == MOUNT_RESULT_OK, "mount bin/cue");
        CHECK(files[1].firstSector == starts[1], "file 2 starts where the cue layout expects (%u vs %u)", files[1].firstSector, starts[1]);
        clearUnitAttention();
        u8 toc[10] = { 0x43, 0, 0, 0, 0, 0, 0, 0, 100, 0 };
        auto d = mediaCommand(toc, 10, 100, &st);
        CHECK(st == 0 && d.size() >= 4 && d[2] == 1 && d[3] == 2, "TOC: 2 tracks");
        u8 toc5[10] = { 0x43, 0, 5, 0, 0, 0, 0, 0xFF, 0xFF, 0 };
        d = mediaCommand(toc5, 10, 0xFFFF, &st);
        CHECK(st == 0 && d.size() == 4 + req.cdTextLength && !memcmp(&d[4], req.cdText, req.cdTextLength), "READ TOC CD-Text (st %d len %zu)", st, d.size());
        // raw READ CD of the last data frame and the first audio frames (other file)
        u8 cd[12] = { 0xBE, 0 }; be32(cd + 2, f1 - 1); cd[8] = 3; cd[9] = 0xF8;
        d = command(cd, 12, 3 * 2352, true, &st);
        bool ok = st == 0 && d.size() == 3 * 2352 && !memcmp(d.data(), &bin1[(f1 - 1) * 2352], 2352)
                  && !memcmp(&d[2352], &bin2[0], 2 * 2352);
        CHECK(ok, "READ CD across the file boundary (st %d len %zu)", st, d.size());
        u8 rd[10] = { 0x28 }; be32(rd + 2, 5); rd[8] = 2;  // data via READ 10: 2048-byte user data
        d = command(rd, 10, 2 * 2048, true, &st);
        CHECK(st == 0 && d.size() == 4096 && !memcmp(d.data(), &bin1[5 * 2352 + 16], 2048), "READ 10 on the data track");
        // a long read: several 32 KB USB transfers, each from raw 2352-byte frames
        be32(rd + 2, 3); rd[7] = 0; rd[8] = 100;
        d = command(rd, 10, 100 * 2048, true, &st);
        ok = st == 0 && d.size() == 100 * 2048;
        for (u32 i = 0; ok && i < 100; i++)
            ok = !memcmp(&d[i * 2048], &bin1[(3 + i) * 2352 + 16], 2048);
        CHECK(ok, "READ 10 of 100 sectors (st %d len %zu)", st, d.size());
        CHECK(vdmount_unmount() == MOUNT_RESULT_OK, "unmount bin/cue");
        close(files[0].fd); close(files[1].fd);
    }

    // ---- bad requests -----------------------------------------------------------------------
    {
        VdFile none[1] = {};
        VdMountRequest req = {}; req.media = MOUNT_MEDIA_DISK; req.hasLayout = 1;
        CHECK(vdmount_mount(none, 1, &req) == MOUNT_RESULT_BAD_ARGS, "layout needs CD media");
        req.hasLayout = 0;
        VdFile two[2] = {};
        CHECK(vdmount_mount(two, 2, &req) == MOUNT_RESULT_BAD_ARGS, "plain image is one file");
    }
    printf("msc_stack: %d checks passed, %d failed\n", gPasses, gFails);
    return gFails != 0;
}
