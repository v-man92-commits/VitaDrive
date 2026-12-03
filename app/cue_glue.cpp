#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <string.h>
#include "common.h"
#include "CueSheet.h"
#include "cue_glue.h"
#include "cue_cdtext.h"

static CueSheet sSheet;
static char sText[32 * 1024 + 1];
static u8 sScratch[CD_TEXT_MAX_BYTES];

static void path(char* out, int size, const char* dir, const char* name)
{
    sceClibSnprintf(out, size, "%s/%s", dir, name);
    out[size - 1] = 0;
}

static int readFile(const char* p, void* buf, int max)
{
    SceUID f = sceIoOpen(p, SCE_O_RDONLY, 0);
    if (f < 0)
        return f;
    int n = sceIoRead(f, buf, max);
    sceIoClose(f);
    return n;
}

static int parse(const char* dir, const char* cueName, char* err, int errLen)
{
    char p[VD_PATH_LEN];
    path(p, sizeof(p), dir, cueName);
    int n = readFile(p, sText, sizeof(sText) - 1);
    if (n < 0)
    {
        sceClibSnprintf(err, errLen, "can't read the .cue (%08X)", n);
        return -1;
    }
    sText[n] = 0;
    u32 line = 0;
    CueError e = cue_parse(sText, (u32)n, sSheet, &line);
    if (e != CueError::None)
    {
        sceClibSnprintf(err, errLen, "line %u: %s", (unsigned)line, cue_errorString(e));
        return -1;
    }
    return 0;
}

extern "C" int vdcue_prepare(const char* dir, const char* cueName, VdMscMountArgs* args, char* err, int errLen)
{
    if (parse(dir, cueName, err, errLen) < 0)
        return -1;
    if (sSheet.fileCount == 0 || sSheet.fileCount > VD_MAX_FILES)
    {
        sceClibSnprintf(err, errLen, "no usable files in the .cue");
        return -1;
    }
    static u64 sizes[VD_MAX_FILES];
    memset(args, 0, sizeof(*args));
    for (u32 i = 0; i < sSheet.fileCount; i++)
    {
        path(args->paths[i], VD_PATH_LEN, dir, sSheet.files[i]);
        SceIoStat st;
        int r = sceIoGetstat(args->paths[i], &st);
        if (r < 0)
        {
            sceClibSnprintf(err, errLen, "missing %s", sSheet.files[i]);
            return -1;
        }
        sizes[i] = (u64)st.st_size;
    }
    args->fileCount = sSheet.fileCount;
    u32 starts[VD_MAX_FILES], total = 0;
    CueError e = cue_buildLayout(sSheet, sizes, args->req.layout, starts, total);
    if (e != CueError::None)
    {
        sceClibSnprintf(err, errLen, "%s", cue_errorString(e));
        return -1;
    }
    args->req.media = MOUNT_MEDIA_CDROM;
    args->req.readOnly = 1;
    args->req.hasLayout = 1;
    if (sSheet.cdTextFile[0])
    {
        char p[VD_PATH_LEN];
        path(p, sizeof(p), dir, sSheet.cdTextFile);
        int n = readFile(p, args->req.cdText, sizeof(args->req.cdText));
        if (n > 0)
            args->req.cdTextLength = cue_normalizeCdText(args->req.cdText, (u32)n, sScratch);
    }
    if (args->req.cdTextLength == 0)   // no (usable) .cdt file: from the cue's TITLE/PERFORMER lines
        args->req.cdTextLength = cdTextFromCue(sText, args->req.cdText, sizeof(args->req.cdText));
    return 0;
}

extern "C" void vdcue_describe(const char* dir, const char* cueName, char* out, int outLen, int* ok)
{
    *ok = 0;
    if (parse(dir, cueName, out, outLen) < 0)
        return;
    u32 tracks = sSheet.trackCount, audio = 0;
    for (u32 i = 0; i < tracks; i++)
        if (sSheet.tracks[i].mode == CD_TRACK_AUDIO)
            audio++;
    const char* kind = audio == tracks ? "Audio CD" : audio ? "Mixed-mode CD" : "Data CD";
    sceClibSnprintf(out, outLen, "%s, %u track%s", kind, (unsigned)tracks, tracks == 1 ? "" : "s");
    *ok = 1;
}

extern "C" void vdcue_forEachFile(const char* dir, const char* cueName, void (*fn)(const char* name, void* ctx), void* ctx)
{
    char err[64];
    if (parse(dir, cueName, err, sizeof(err)) < 0)
        return;
    for (u32 i = 0; i < sSheet.fileCount; i++)
        fn(sSheet.files[i], ctx);
    if (sSheet.cdTextFile[0])
        fn(sSheet.cdTextFile, ctx);
}
