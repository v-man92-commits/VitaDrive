// VitaDrive stage-1 test app.
//
// Lists the files in ux0:images/ and shares one at a time over USB using the
// Vita's own USB storage driver, with the VitaDrive kernel helper loaded.
// Every step's result code is shown and a log is saved, because this build is
// a feasibility test: it tells us what the driver does with each kind of image.

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/display.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/stat.h>
#include <psp2/appmgr.h>
#include <psp2/usbstorvstor.h>
#include <taihen.h>
#include <stdarg.h>
#include <stdint.h>
#include "font.h"
#include "imageinfo.h"
#include "../user/vitadrive_user.h"
#include <psp2/kernel/modulemgr.h>

int sceMtpIfStopDriver(int flags);
int sceMtpIfStartDriver(int flags);

#define APP_VERSION   "0.1 test"
#define IMAGE_DIR     "ux0:images"
#define DATA_DIR      "ux0:data/VitaDrive"
#define LOG_PATH      DATA_DIR "/log.txt"
#define KERNEL_PATH   "ux0:app/VITADRIVE/module/vitadrive_kern.skprx"
#define USER_PATH     "ux0:app/VITADRIVE/module/vitadrive_user.suprx"

// ---- tiny libc (the app is built without newlib) ---------------------------
void* memset(void* d, int c, unsigned n) { unsigned char* p = d; while (n--) *p++ = (unsigned char)c; return d; }
void* memcpy(void* d, const void* s, unsigned n) { unsigned char* p = d; const unsigned char* q = s; while (n--) *p++ = *q++; return d; }
static unsigned slen(const char* s) { unsigned n = 0; while (s[n]) n++; return n; }
static int fmt(char* out, unsigned size, const char* f, ...)
{
    va_list ap;
    va_start(ap, f);
    int n = sceClibVsnprintf(out, size, f, ap);
    va_end(ap);
    return n;
}

// ---- screen ----------------------------------------------------------------
#define SCREEN_W 960
#define SCREEN_H 544
#define FB_SIZE  (2 * 1024 * 1024)
#define SCALE    2
#define COLS     (SCREEN_W / (8 * SCALE))
#define ROWS     (SCREEN_H / (8 * SCALE))

enum { WHITE = 0xFFFFFFFF, GREY = 0xFF909090, GREEN = 0xFF60D060, RED = 0xFF6060FF,
       YELLOW = 0xFF40D0F0, CYAN = 0xFFE0C040, BG = 0xFF201812, SEL = 0xFF5A3A20 };

static uint32_t* sFb;           // the buffer being drawn (not on screen)
static uint32_t* sBuffers[2];
static int sBack;

static void clearScreen(uint32_t c)
{
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        sFb[i] = c;
}

static void fillRect(int x, int y, int w, int h, uint32_t c)
{
    for (int j = y; j < y + h && j < SCREEN_H; j++)
        for (int i = x; i < x + w && i < SCREEN_W; i++)
            sFb[j * SCREEN_W + i] = c;
}

static void text(int col, int row, uint32_t color, const char* s)
{
    for (; *s && col < COLS; s++, col++)
    {
        unsigned char ch = (unsigned char)*s;
        if (ch >= 128)
            ch = '?';
        const unsigned char* g = gFont8x8[ch];
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++)
                if (g[y] & (1 << x))
                    fillRect((col * 8 + x) * SCALE, (row * 8 + y) * SCALE, SCALE, SCALE, color);
    }
}

static void textf(int col, int row, uint32_t color, const char* f, ...)
{
    char buf[COLS + 1];
    va_list ap;
    va_start(ap, f);
    sceClibVsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    text(col, row, color, buf);
}

/// Shows the finished buffer at the next vblank and draws into the other one,
/// so a half-drawn screen is never displayed (no flicker).
static void present(void)
{
    SceDisplayFrameBuf fb;
    memset(&fb, 0, sizeof(fb));
    fb.size = sizeof(fb);
    fb.base = sFb;
    fb.pitch = SCREEN_W;
    fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    fb.width = SCREEN_W;
    fb.height = SCREEN_H;
    sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    sBack ^= 1;
    sFb = sBuffers[sBack];
}

static int initScreen(void)
{
    for (int i = 0; i < 2; i++)
    {
        SceUID block = sceKernelAllocMemBlock(i ? "vitadrive_fb1" : "vitadrive_fb0", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, FB_SIZE, NULL);
        if (block < 0)
            return block;
        sceKernelGetMemBlockBase(block, (void**)&sBuffers[i]);
    }
    sBack = 0;
    sFb = sBuffers[0];
    clearScreen(BG);
    present();
    return 0;
}

// ---- images ----------------------------------------------------------------
#define MAX_IMAGES 64
#define NAME_LEN   128

typedef struct
{
    char name[NAME_LEN];
    uint64_t size;
    VdImageInfo info;
} Image;

static Image sImages[MAX_IMAGES];
static int sImageCount;
static int sCursor, sScroll;

static int readAt(void* ctx, uint64_t off, void* buf, unsigned len)
{
    return sceIoPread(*(SceUID*)ctx, buf, len, (SceOff)off);
}

static void scanImages(void)
{
    sImageCount = 0;
    sceIoMkdir(IMAGE_DIR, 0777);
    SceUID d = sceIoDopen(IMAGE_DIR);
    if (d < 0)
        return;
    SceIoDirent e;
    while (sImageCount < MAX_IMAGES)
    {
        memset(&e, 0, sizeof(e));
        if (sceIoDread(d, &e) <= 0)
            break;
        if (SCE_S_ISDIR(e.d_stat.st_mode) || !vd_isImageName(e.d_name) || slen(e.d_name) >= NAME_LEN)
            continue;
        Image* im = &sImages[sImageCount++];
        fmt(im->name, sizeof(im->name), "%s", e.d_name);
        im->size = (uint64_t)e.d_stat.st_size;
        char path[NAME_LEN + 16];
        fmt(path, sizeof(path), IMAGE_DIR "/%s", im->name);
        SceUID f = sceIoOpen(path, SCE_O_RDONLY, 0);
        if (f >= 0)
        {
            vd_detect(readAt, &f, im->size, &im->info);
            sceIoClose(f);
        }
        else
            fmt(im->info.name, sizeof(im->info.name), "Can't open (%08X)", f);
    }
    sceIoDclose(d);
    // sort by name
    for (int i = 1; i < sImageCount; i++)
        for (int j = i; j > 0 && vd_nameCompare(sImages[j - 1].name, sImages[j].name) > 0; j--)
        {
            Image t = sImages[j];
            sImages[j] = sImages[j - 1];
            sImages[j - 1] = t;
        }
    if (sCursor >= sImageCount)
        sCursor = sImageCount ? sImageCount - 1 : 0;
}

// ---- USB -------------------------------------------------------------------
static SceUID sKernelMod = -1;
static SceUID sUserMod = -1;
static int sKernelResident;     // helper was already loaded (e.g. left after a crash): keep it    // bridge to the helper's syscalls (see user/)
static int sMounted;
static char sMountedName[NAME_LEN];
static const char* sMountedAs = "";
static char sStatus[6][COLS + 1];
static int sStatusCount;

static void status(const char* f, ...)
{
    if (sStatusCount == 6)
    {
        for (int i = 1; i < 6; i++)
            memcpy(sStatus[i - 1], sStatus[i], sizeof(sStatus[0]));
        sStatusCount = 5;
    }
    va_list ap;
    va_start(ap, f);
    sceClibVsnprintf(sStatus[sStatusCount++], sizeof(sStatus[0]), f, ap);
    va_end(ap);
}

static void saveLog(void)
{
    if (sUserMod < 0)
        return;
    static char buf[VD_LOG_SIZE];
    int n = vdGetLog(buf, sizeof(buf));
    VitaDriveStats st;
    memset(&st, 0, sizeof(st));
    vdGetStats(&st);
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(DATA_DIR, 0777);
    SceUID f = sceIoOpen(LOG_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (f < 0)
    {
        status("Log: can't write %s (%08X)", LOG_PATH, f);
        return;
    }
    char head[256];
    int h = fmt(head, sizeof(head), "VitaDrive %s log\nreads %u writes %u hooks %X dropped %u\n\n",
                APP_VERSION, st.reads, st.writes, st.hooks, st.logDropped);
    sceIoWrite(f, head, h);
    for (int i = 0; i < sStatusCount; i++)
    {
        sceIoWrite(f, sStatus[i], slen(sStatus[i]));
        sceIoWrite(f, "\n", 1);
    }
    sceIoWrite(f, "\n", 1);
    if (n > 0)
        sceIoWrite(f, buf, n);
    sceIoClose(f);
    status("Log saved: %s", LOG_PATH);
}

static int loadKernel(void)
{
    if (sKernelMod >= 0 || sKernelResident)
        return 0;
    SceUID mod = taiLoadStartKernelModule(KERNEL_PATH, 0, NULL, 0);
    if (mod == (SceUID)0x8002D013)
    {
        // SCE_KERNEL_ERROR_MODULEMGR_OLD_LIB: its library is already
        // registered, i.e. the helper is still loaded from an earlier run that
        // didn't unload it. Use that one (a reboot clears it).
        status("Kernel helper already loaded (from earlier): using it");
        sKernelResident = 1;
    }
    else if (mod < 0)
    {
        status("Kernel helper didn't load: %08X", mod);
        return mod;
    }
    else
        sKernelMod = mod;
    SceUID um = sceKernelLoadStartModule(USER_PATH, 0, NULL, 0, NULL, NULL);
    if (um < 0)
    {
        status("Bridge module didn't load: %08X", um);
        if (sKernelMod >= 0)
        {
            int res = 0;
            taiStopUnloadKernelModule(sKernelMod, 0, NULL, 0, NULL, &res);
            sKernelMod = -1;
        }
        return um;
    }
    sUserMod = um;
    return 0;
}

static void unloadKernel(void)
{
    int res = 0;
    if (sUserMod >= 0)
    {
        sceKernelStopUnloadModule(sUserMod, 0, NULL, 0, NULL, NULL);
        sUserMod = -1;
    }
    if (sKernelMod < 0)
        return;
    taiStopUnloadKernelModule(sKernelMod, 0, NULL, 0, NULL, &res);
    sKernelMod = -1;
}

/// asCd: CD-ROM drive (ISO). anyImage: fix the size of non-FAT images.
static void mountImage(const Image* im, int asCd, int anyImage)
{
    if (sMounted)
    {
        status("Unmount first (O).");
        return;
    }
    char path[NAME_LEN + 16];
    fmt(path, sizeof(path), IMAGE_DIR "/%s", im->name);
    if (loadKernel() < 0)
        return;
    vdSetMode(anyImage ? VD_MODE_ANY_IMAGE : VD_MODE_NORMAL);

    sceAppMgrDestroyOtherApp();
    int r = sceMtpIfStopDriver(1);
    if (r < 0 && r != (int)0x8054360C)
    {
        status("Stopping MTP failed: %08X", r);
        saveLog();
        unloadKernel();
        return;
    }
    int r1 = sceUsbstorVStorSetDeviceInfo("VitaDrive", "0.10");
    int r2 = sceUsbstorVStorSetImgFilePath(path);
    int r3 = (r1 < 0 || r2 < 0) ? -1 : sceUsbstorVStorStart(asCd ? SCE_USBSTOR_VSTOR_TYPE_CDROM : SCE_USBSTOR_VSTOR_TYPE_FAT);
    status("Info %08X  Path %08X  Start %08X", r1, r2, r3);
    if (r1 < 0 || r2 < 0 || r3 < 0)
    {
        sceMtpIfStartDriver(1);
        status("Mount failed.");
        saveLog();
        unloadKernel();
        return;
    }
    sMounted = 1;
    fmt(sMountedName, sizeof(sMountedName), "%s", im->name);
    sMountedAs = asCd ? "CD-ROM drive" : (anyImage ? "USB disk (size fix)" : "USB disk");
    status("Mounted %s as %s", im->name, sMountedAs);
}

static void unmountImage(void)
{
    if (!sMounted)
        return;
    int r1 = sceUsbstorVStorStop();
    int r2 = sceMtpIfStartDriver(1);
    status("Unmounted (stop %08X, MTP %08X)", r1, r2);
    sMounted = 0;
    // like VitaShell: the helper is loaded for each mount and unloaded after
    saveLog();
    unloadKernel();
}

// ---- UI --------------------------------------------------------------------
static void draw(void)
{
    clearScreen(BG);
    textf(1, 0, CYAN, "VitaDrive %s  (USB image mounter test)", APP_VERSION);
    text(1, 1, GREY, "Images in ux0:images/");

    int listRows = ROWS - 14;
    if (sCursor < sScroll)
        sScroll = sCursor;
    if (sCursor >= sScroll + listRows)
        sScroll = sCursor - listRows + 1;
    if (!sImageCount)
        text(2, 3, GREY, "No images. Copy .img/.iso files to ux0:images/ and press R.");
    for (int i = 0; i < listRows && sScroll + i < sImageCount; i++)
    {
        const Image* im = &sImages[sScroll + i];
        int row = 3 + i;
        if (sScroll + i == sCursor)
            fillRect(0, row * 16, SCREEN_W, 16, SEL);
        char size[16];
        vd_formatSize(size, sizeof(size), im->size);
        uint32_t c = im->info.kind == VD_KIND_DISC ? YELLOW : im->info.kind == VD_KIND_FAT ? WHITE : GREEN;
        textf(1, row, c, "%-32.32s %9s  %s", im->name, size, im->info.name);
    }

    int r = ROWS - 11;
    if (sMounted)
    {
        textf(1, r, GREEN, "MOUNTED: %.40s", sMountedName);
        textf(1, r + 1, GREEN, "as %s. Don't suspend the Vita.", sMountedAs);
    }
    else
        text(1, r, GREY, "Nothing mounted");
    for (int i = 0; i < sStatusCount; i++)
        text(1, r + 3 + i, WHITE, sStatus[i]);
    text(1, ROWS - 2, GREY, "X: disk  []: disk+size fix  /\\: CD-ROM  O: unmount");
    text(1, ROWS - 1, GREY, "SELECT: save log  R: rescan  START: exit");
}

int main(void)
{
    if (initScreen() < 0)
        return 1;
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_DIGITAL);
    scanImages();
    status("Ready. Kernel helper: %s", KERNEL_PATH);

    unsigned prev = 0;
    for (;;)
    {
        SceCtrlData pad;
        memset(&pad, 0, sizeof(pad));
        sceCtrlPeekBufferPositive(0, &pad, 1);
        unsigned down = pad.buttons & ~prev;
        prev = pad.buttons;

        if (down & SCE_CTRL_UP && sCursor > 0)
            sCursor--;
        if (down & SCE_CTRL_DOWN && sCursor + 1 < sImageCount)
            sCursor++;
        if (down & SCE_CTRL_CROSS && sImageCount)
            mountImage(&sImages[sCursor], 0, 0);
        if (down & SCE_CTRL_SQUARE && sImageCount)
            mountImage(&sImages[sCursor], 0, 1);
        if (down & SCE_CTRL_TRIANGLE && sImageCount)
            mountImage(&sImages[sCursor], 1, 0);
        if (down & SCE_CTRL_CIRCLE)
            unmountImage();
        if (down & SCE_CTRL_SELECT)
        {
            if (sUserMod >= 0)
                saveLog();
            else
                status("The log is saved after each mount: %s", LOG_PATH);
        }
        if (down & SCE_CTRL_RTRIGGER && !sMounted)
            scanImages();
        if (down & SCE_CTRL_START)
            break;
        if (sMounted)
            sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);

        draw();
        present();
    }
    unmountImage();
    return 0;
}

// Entry point (no newlib crt0).
int _start(SceSize args, void* argp) __attribute__((used));
int _start(SceSize args, void* argp)
{
    (void)args; (void)argp;
    main();
    sceKernelExitProcess(0);
    return 0;
}
