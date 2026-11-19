// theme.h -- the parsed form of an UMBRAVOX 2.0 (format 2) theme, and its loader.
//
// A theme is a folder: theme.json (the manifest) and screens/<id>.json, one per
// screen (docs/v2/format.md). load() reads them through a Source, validates
// everything and fills one compact Theme (PSRAM on the device). It runs once at
// boot; nothing parses JSON per frame. Untrusted input: any problem refuses the
// whole theme with a one-line reason, and the device uses the built-in theme.
//
// Stage 1 has one block type, "classic": it fills the panel and draws one of
// today's engine screens (Classic, in uinav::Screen order; ui/v2/runner.h
// asserts the match).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "limits.h"

namespace v2theme {

enum Classic : uint8_t { C_SCAN, C_DOMAIN, C_CODEX, C_MENU, C_MESH, C_OMENS, C_ECHOES, C_ATTUNE, C_ASPECT, C_DETAIL, C_FILES, C_N };
const char* classicName(Classic c);                 // "scan" ... "files"; "" for C_N
bool classicFrom(const char* name, Classic& out);

enum BlockType : uint8_t { B_CLASSIC };

struct Rect16 { int16_t x, y, w, h; };
struct Block { BlockType type; Classic classic; Rect16 r; };   // classic is C_N for non-classic blocks
struct Screen { char id[v2lim::MAX_ID + 1]; uint16_t first; uint8_t n; };   // blocks[first .. first+n)

struct Theme {
    char name[v2lim::MAX_NAME + 1];
    char author[v2lim::MAX_AUTHOR + 1];
    uint8_t nScreens, start;
    uint16_t nBlocks;
    Screen screens[v2lim::MAX_SCREENS];
    Block blocks[v2lim::MAX_BLOCKS];
    int screenFor(Classic c) const;                 // the screen whose classic block draws c, or -1
};

// Reads a theme-relative file ("theme.json", "screens/<id>.json") into buf.
// Returns the bytes read, -1 when the file is missing, -2 when it is larger than cap.
using ReadFn = long (*)(void* ctx, const char* path, char* buf, size_t cap);
struct Source { ReadFn read; void* ctx; };

// scratchCap must be at least v2lim::MAX_SCREEN_FILE. out is fully rewritten.
// On false, why holds one NUL-terminated line (truncated to whyCap).
bool load(const Source& src, Theme& out, char* scratch, size_t scratchCap, char* why, size_t whyCap);

// The manifest's top-level "format" integer; 0 when absent or unreadable.
int formatOf(const char* json, size_t n);

}  // namespace v2theme
