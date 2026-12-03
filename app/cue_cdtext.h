#pragma once
#include "common.h"
/// CD-Text packs from a cue sheet's TITLE/PERFORMER lines (album and tracks).
/// Returns their length in bytes, 0 when the cue has no titles.
u32 cdTextFromCue(const char* cueText, u8* out, u32 max);
