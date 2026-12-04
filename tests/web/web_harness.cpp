// Runs DSPicoDrive's web UI with VitaDrive's bridge (app/web_bridge.cpp) on
// the host, with a fake app behind vd_app.h, on 127.0.0.1:18091.
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <signal.h>
#include <unistd.h>
#include <stdlib.h>
#include "vd_app.h"
#include "webApp.h"

struct Img { std::string name; uint64_t size; std::string kind; int cue, disc; };
static std::vector<Img> gImgs = {
    { "XBOX_HDD.img", 8ull << 30, "FATX (Xbox)", 0, 0 },
    { "GAME.iso", 700ull << 20, "ISO9660", 0, 1 },
    { "Album \"<b>\".cue", 0, "Mixed-mode CD, 3 tracks", 1, 1 },
};
static std::string gMounted;
static int gMode, gEjected, gBusy;
static std::string gLastCall;

static int find(const char* n) { for (size_t i = 0; i < gImgs.size(); i++) if (gImgs[i].name == n) return (int)i; return -1; }
extern "C" {
int vdapp_imageCount(void) { return (int)gImgs.size(); }
int vdapp_image(int i, VdAppImage* o)
{
    if (i < 0 || i >= (int)gImgs.size()) return 0;
    o->name = gImgs[i].name.c_str(); o->size = gImgs[i].size; o->kind = gImgs[i].kind.c_str(); o->detail = "";
    o->isCue = gImgs[i].cue; o->isDisc = gImgs[i].disc; o->mounted = gImgs[i].name == gMounted;
    return 1;
}
int vdapp_find(const char* n) { return find(n); }
void vdapp_status(VdAppStatus* s)
{
    memset(s, 0, sizeof *s);
    s->mounted = !gMounted.empty(); s->name = gMounted.c_str(); s->usb = s->mounted ? "host connected (high speed)" : "";
    s->readOnly = gMode != VDAPP_MOUNT_AUTO; s->cd = gMode == VDAPP_MOUNT_DISC; s->hostEjected = gEjected;
    s->safe = !gBusy; s->busy = gBusy; s->readKBs = gBusy ? 25000 : 0; s->maxMiB = 30000; s->fsLimitMiB = 1u << 20;
}
int vdapp_mount(const char* name, int mode, char* msg, int len)
{
    gLastCall = "mount " + std::to_string(mode);
    if (!gMounted.empty()) { snprintf(msg, len, "Unmount the current image first."); return -1; }
    int i = find(name); if (i < 0) { snprintf(msg, len, "No such image."); return -1; }
    gMounted = name; gMode = mode == VDAPP_MOUNT_AUTO && gImgs[i].disc ? VDAPP_MOUNT_DISC : mode;
    snprintf(msg, len, "Mounted %s", name); return 0;
}
int vdapp_unmount(int force, char* msg, int len)
{
    if (gMounted.empty()) { snprintf(msg, len, "Nothing is mounted."); return -1; }
    if (gBusy && !force) { snprintf(msg, len, "The PC is using the drive. Eject it there first."); return -1; }
    gMounted.clear(); gEjected = 0; snprintf(msg, len, "Unmounted"); return 0;
}
int vdapp_reinsert(char* msg, int len) { if (!gEjected) { snprintf(msg, len, "Nothing to reinsert."); return -1; } gEjected = 0; snprintf(msg, len, "Reinsert: 00000000"); return 0; }
int vdapp_delete(const char* name, char* msg, int len)
{
    int i = find(name); if (i < 0) { snprintf(msg, len, "No such image."); return -1; }
    gImgs.erase(gImgs.begin() + i); snprintf(msg, len, "Deleted %s", name); return 0;
}
int vdapp_create(const char* name, uint32_t mib, char* msg, int len)
{
    gImgs.push_back({ std::string(name) + ".img", (uint64_t)mib << 20, "", 0, 0 });
    snprintf(msg, len, "Creating %s.img", name); return 0;
}
int vdapp_rescan(char* msg, int len) { snprintf(msg, len, "%zu images", gImgs.size()); return 0; }
}

int main()
{
    if (getenv("VD_SHOT"))   // tidy names for the README screenshot
        gImgs = { { "Audio_Disc.cue", 612ull << 20, "Audio CD, 10 tracks", 1, 1 },
                  { "Linux_Live.iso", 700ull << 20, "ISO9660", 0, 1 },
                  { "XBOX_HDD.img", 8ull << 30, "FATX (Xbox)", 0, 0 },
                  { "FAT32_DISK.img", 4095ull << 20, "FAT32", 0, 0 } };
    signal(SIGPIPE, SIG_IGN);
    unsigned frame = 0;
    if (!vdweb_start(frame)) { perror("start"); return 1; }
    FILE* f = fopen("pin.txt", "w"); fprintf(f, "%s", vdweb_pin()); fclose(f);
    while (access("stop", F_OK) != 0)
    {
        vdweb_poll(frame++);
        gBusy = access("busy", F_OK) == 0;
        if (access("eject", F_OK) == 0) { gEjected = 1; unlink("eject"); }
        usleep(16667);
    }
    vdweb_stop();
    return 0;
}
