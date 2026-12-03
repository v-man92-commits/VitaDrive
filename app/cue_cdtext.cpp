#include <string.h>
#include "common.h"
#include "cue_cdtext.h"

// ---- CD-Text from the cue sheet's TITLE / PERFORMER lines ------------------------
// Most BIN/CUE rips have no .cdt file, only TITLE and PERFORMER lines (album
// before the first TRACK, then one per track). Those are turned into CD-Text
// packs (Red Book / MMC: types 0x80 title, 0x81 performer, 0x8F size info).
#define CT_MAX_TRACKS 99
#define CT_LEN 80
static char sTitle[CT_MAX_TRACKS + 1][CT_LEN], sPerformer[CT_MAX_TRACKS + 1][CT_LEN];

static u16 ctCrc(const u8* p)
{
    u16 c = 0;
    for (u32 i = 0; i < 16; i++)
    {
        c ^= (u16)p[i] << 8;
        for (u32 b = 0; b < 8; b++)
            c = (c & 0x8000) ? (u16)((c << 1) ^ 0x1021) : (u16)(c << 1);
    }
    return c ^ 0xFFFF;
}

/// Next word of a cue line (quotes allowed); returns the position after it.
static const char* ctWord(const char* p, char* out, u32 outSize)
{
    while (*p == ' ' || *p == '\t')
        p++;
    u32 n = 0;
    if (*p == '"')
    {
        p++;
        while (*p && *p != '"' && *p != '\n' && *p != '\r')
        {
            if (n + 1 < outSize)
                out[n++] = *p;
            p++;
        }
        if (*p == '"')
            p++;
    }
    else
        while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
        {
            if (n + 1 < outSize)
                out[n++] = *p;
            p++;
        }
    out[n] = 0;
    return p;
}

static bool ctEq(const char* a, const char* b)
{
    for (; *a && *b; a++, b++)
        if ((*a | 0x20) != (*b | 0x20))
            return false;
    return *a == *b;
}

struct CtWriter
{
    u8* out;
    u32 max, len, seq;
    bool full;
};

static void ctPack(CtWriter& w, u8 type, u8 track, u8 charPos, const u8* text12)
{
    if (w.len + 18 > w.max)
    {
        w.full = true;
        return;
    }
    u8* pk = w.out + w.len;
    pk[0] = type;
    pk[1] = track;
    pk[2] = (u8)w.seq++;
    pk[3] = charPos > 15 ? 15 : charPos;   // block 0, single-byte characters
    memcpy(pk + 4, text12, 12);
    u16 crc = ctCrc(pk);
    pk[16] = crc >> 8;
    pk[17] = crc;
    w.len += 18;
}

/// One pack type: the strings of track 0 (album) .. last, each NUL-ended,
/// cut into 12-byte packs. Returns the number of packs.
static u32 ctType(CtWriter& w, u8 type, char (*strings)[CT_LEN], u32 first, u32 last)
{
    u32 packs = 0, fill = 0, charPos = 0;
    u8 buf[12];
    u8 packTrack = 0;
    for (u32 t = 0; t <= last; t++)
    {
        if (t != 0 && t < first)
            continue;
        const char* s = strings[t];
        u32 n = (u32)strlen(s);
        u32 pos = 0;
        for (u32 i = 0; i <= n; i++)
        {
            if (fill == 0)
            {
                packTrack = (u8)t;
                charPos = pos;
            }
            unsigned char c = (unsigned char)s[i];
            buf[fill++] = i < n ? (c >= 0x20 && c < 0x7F ? c : '?') : 0;
            pos++;
            if (fill == 12)
            {
                ctPack(w, type, packTrack, (u8)charPos, buf);
                packs++;
                fill = 0;
            }
        }
    }
    if (fill)
    {
        memset(buf + fill, 0, 12 - fill);
        ctPack(w, type, packTrack, (u8)charPos, buf);
        packs++;
    }
    return packs;
}

/// Builds CD-Text packs from the cue text. Returns their length (0: no titles).
u32 cdTextFromCue(const char* text, u8* out, u32 max)
{
    memset(sTitle, 0, sizeof(sTitle));
    memset(sPerformer, 0, sizeof(sPerformer));
    u32 track = 0, first = 0, last = 0;
    bool any = false;
    char cmd[16], arg[CT_LEN];
    for (const char* p = text; *p;)
    {
        const char* q = ctWord(p, cmd, sizeof(cmd));
        if (ctEq(cmd, "TRACK"))
        {
            ctWord(q, arg, sizeof(arg));
            u32 n = 0;
            for (const char* d = arg; *d >= '0' && *d <= '9'; d++)
                n = n * 10 + (u32)(*d - '0');
            if (n >= 1 && n <= CT_MAX_TRACKS)
            {
                track = n;
                if (!first || n < first)
                    first = n;
                if (n > last)
                    last = n;
            }
        }
        else if (ctEq(cmd, "TITLE") || ctEq(cmd, "PERFORMER"))
        {
            ctWord(q, arg, sizeof(arg));
            if (arg[0])
            {
                memcpy(ctEq(cmd, "TITLE") ? sTitle[track] : sPerformer[track], arg, CT_LEN);
                any = true;
            }
        }
        while (*p && *p != '\n')
            p++;
        if (*p)
            p++;
    }
    if (!any || !first)
        return 0;
    bool hasPerformer = false;
    for (u32 t = 0; t <= last; t++)
        if (sPerformer[t][0])
            hasPerformer = true;
    CtWriter w = { out, max, 0, 0, false };
    u32 counts[16] = {};
    counts[0] = ctType(w, 0x80, sTitle, first, last);
    if (hasPerformer)
        counts[1] = ctType(w, 0x81, sPerformer, first, last);
    // size information: 3 packs, 36 bytes
    u8 info[36] = {};
    info[0] = 0x00;            // ISO 8859-1
    info[1] = (u8)first;
    info[2] = (u8)last;
    counts[15] = 3;
    for (int i = 0; i < 16; i++)
        info[4 + i] = (u8)counts[i];
    info[20] = (u8)(w.seq + 2);  // last sequence number of block 0
    info[28] = 0x09;            // English
    for (u32 i = 0; i < 3; i++)
    {
        if (w.len + 18 > w.max)
            return 0;
        u8* pk = w.out + w.len;
        pk[0] = 0x8F;
        pk[1] = (u8)i;
        pk[2] = (u8)w.seq++;
        pk[3] = 0;
        memcpy(pk + 4, info + i * 12, 12);
        u16 crc = ctCrc(pk);
        pk[16] = crc >> 8;
        pk[17] = crc;
        w.len += 18;
    }
    return w.full ? 0 : w.len;
}

