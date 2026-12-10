#include "../ui/capture_paths.h"
// sdcmd -- install theme packs and delete files on the SD card over the wired
// USB console, without pulling the card. Header-only and pure: no Arduino, no
// SD, no heap. The card is reached through the Io interface (device/main.cpp
// backs it with sdlog; sim/test_sdcmd.cpp with an in-memory fake), so the
// host test runs the very policy and state machine the board runs.
//
// This is a WIRED console feature only. Nothing here touches a radio or a
// network; it is reached only from pollConsole() on the USB UART.
//
// Protocol (one command per line, ASCII, LF or CRLF; every reply one line):
//   SDPUT <path> <size> <crc32>   -> OK put <canon> <size>  | ERR <reason>
//   D <offset> <hex>              -> OK <offset>            | ERR <reason>
//   END                           -> DONE <size> <crc32>    | ERR <reason>
//   ABORT                         -> OK aborted             | ERR no upload
//   SDDEL <path>                  -> OK                     | ERR <reason>
//   SDRMDIR <folder>              -> OK                     | ERR <reason>
//   REBOOT                        -> OK rebooting           (then the board restarts)
// <size> is decimal, <crc32> exactly 8 hex digits (zlib / IEEE 802.3 CRC-32,
// replies in lower case), <hex> 2..192 hex digits (1..96 bytes). Commands
// match exactly: one space between tokens, no leading or trailing space, and
// the exact upper-case word. An upload is abandoned 10 s after its last
// ACCEPTED chunk (refused lines do not count) or 120 s after its SDPUT,
// whichever comes first, with one unsolicited "ERR upload timed out" line. Other console output (log lines) may appear
// between replies; a host must ignore lines that are not replies.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include "themepack.h"
#include "themelayout.h"   // MAX_JSON for layout.json
#include "fontpack.h"
#include "artpack.h"
#include "../ui/v2/limits.h"   // format-2 file caps and name rules

namespace sdcmd {

// The longest console line. The longest D line is "D 9727 " + 192 hex = 199.
constexpr size_t   LINE_CAP  = 200;
// Raw bytes per D line. Hex keeps a 96-byte chunk under LINE_CAP.
constexpr size_t   CHUNK_MAX = 96;
// An upload with no D/END line for this long is abandoned and its temp removed.
constexpr uint32_t IDLE_MS   = 10000;
// ...and any upload is abandoned this long after its SDPUT, however busy the
// host keeps it: an upload locks out every other console command.
constexpr uint32_t TOTAL_MS  = 120000;
// A radar clip (up to 780312 bytes) cannot cross a 115200-baud console in 120 s. theme.json and emblem.bin (9728 bytes
// at most) keep exactly 120 s; a bigger file (radar.vid or alert.snd) earns 300 ms per KiB on top. The 10 s idle cap
// still guards a stalled host.
// While an upload runs, the device's loop would take one console round trip per pass (~70 ms with the animated scan
// screen: 1.3 KB/s, so a 650 KB clip could not finish). Instead the console is polled for up to POLL_SLICE_MS per pass,
// as long as bytes keep arriving: it stops after POLL_QUIET_MS without one (longer than a 200-character line takes at
// 115200 baud, 17.4 ms, plus the host's turnaround) so the screen, touch and radios still get their turn.
constexpr uint32_t POLL_SLICE_MS = 80;
constexpr uint32_t POLL_QUIET_MS = 30;
inline bool pollAgain(bool uploading, uint32_t sliceStartMs, uint32_t lastByteMs, uint32_t nowMs) {
    return uploading && (int32_t)(nowMs - sliceStartMs) < (int32_t)POLL_SLICE_MS && (int32_t)(nowMs - lastByteMs) < (int32_t)POLL_QUIET_MS;
}
inline uint32_t totalMsFor(uint32_t size) { return size <= 9728 ? TOTAL_MS : TOTAL_MS + (size >> 10) * 300u; }
// The longest path held: a format-2 file, "/themes/" + 31 + "/fonts/" + 19 + ".fnt" = 69
// ("/video/" + 19 + ".vid" is the same 69; screens: 68), + ".tmp" + NUL = 74.
constexpr size_t   PATH_CAP  = 76;
constexpr size_t   REPLY_CAP = 112;
// A diag-log note: the path, a reason and the frame around them, untruncated.
constexpr size_t   NOTE_CAP  = PATH_CAP + 128;

// --- CRC-32 (IEEE 802.3, reflected 0xEDB88320), as zlib.crc32 -------------
// Incremental: crc32(crc32(0, a), b) == crc32(0, a + b). A nibble table:
// 64 bytes of flash, two lookups a byte.
inline uint32_t crc32(uint32_t crc, const uint8_t* p, size_t n) {
    static const uint32_t T[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u,
        0x4DB26158u, 0x5005713Cu, 0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
        0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    crc = ~crc;
    for (size_t i = 0; i < n; i++) {
        crc ^= p[i];
        crc = (crc >> 4) ^ T[crc & 15];
        crc = (crc >> 4) ^ T[crc & 15];
    }
    return ~crc;
}

// --- strict field decoders --------------------------------------------------
inline int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
// 2..2*cap hex digits, even, nothing else -> the byte count; -1 on any fault.
inline long hexDecode(const char* s, size_t n, uint8_t* out, size_t cap) {
    if (!s || !out || n == 0 || (n & 1) || n / 2 > cap) return -1;
    for (size_t i = 0; i < n; i += 2) {
        const int hi = hexVal(s[i]), lo = hexVal(s[i + 1]);
        if (hi < 0 || lo < 0) return -1;
        out[i / 2] = (uint8_t)(hi << 4 | lo);
    }
    return (long)(n / 2);
}
// Decimal, 1..10 digits, no sign, no leading zero (except "0"), fits uint32.
inline bool parseDec(const char* s, size_t n, uint32_t& v) {
    if (!s || n == 0 || n > 10 || (n > 1 && s[0] == '0')) return false;
    uint64_t x = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        x = x * 10 + (uint64_t)(s[i] - '0');
    }
    if (x > 0xFFFFFFFFull) return false;
    v = (uint32_t)x;
    return true;
}
// Exactly 8 hex digits, either case.
inline bool parseCrc(const char* s, size_t n, uint32_t& v) {
    if (!s || n != 8) return false;
    uint32_t x = 0;
    for (size_t i = 0; i < 8; i++) {
        const int h = hexVal(s[i]);
        if (h < 0) return false;
        x = x << 4 | (uint32_t)h;
    }
    v = x;
    return true;
}

// Split on single spaces. count is -1 when the line is malformed: leading or
// trailing space, two spaces in a row, or more than MAX tokens.
struct Tokens {
    static constexpr int MAX = 4;
    const char* p[MAX];
    size_t      n[MAX];
    int         count = 0;
    bool is(int i, const char* w) const {
        return i < count && strlen(w) == n[i] && !memcmp(p[i], w, n[i]);
    }
};
inline Tokens split(const char* line) {
    Tokens t;
    if (!line || !*line) return t;
    const char* s = line;
    for (;;) {
        const char* e = s;
        while (*e && *e != ' ') e++;
        if (e == s || t.count == Tokens::MAX) { t.count = -1; return t; }
        t.p[t.count] = s; t.n[t.count] = (size_t)(e - s); t.count++;
        if (!*e) return t;
        s = e + 1;
    }
}

// --- line framing -------------------------------------------------------------
// Bytes in, whole lines out. A line is LINE_CAP printable ASCII bytes
// (0x20..0x7E) at most; a longer one is discarded whole (OVERLONG), never
// truncated and run, and a line holding any other byte (line noise, a NUL)
// is discarded whole (BADBYTE). Blank lines are skipped. Fixed buffer.
struct LineBuf {
    enum Kind { NONE, LINE, OVERLONG, BADBYTE };
    char   buf[LINE_CAP + 1] = "";
    size_t n = 0;
    bool   over = false, bad = false;
    Kind feed(char c) {
        if (c == '\n' || c == '\r') {
            const Kind k = bad ? BADBYTE : over ? OVERLONG : n ? LINE : NONE;
            if (k == NONE) return NONE;              // a blank line, or the LF of a CRLF
            buf[n] = 0;
            n = 0; over = bad = false;
            if (k != LINE) buf[0] = 0;
            return k;
        }
        const unsigned char u = (unsigned char)c;
        if (u < 0x20 || u > 0x7E) bad = true;
        else if (n < LINE_CAP) buf[n++] = c;
        else over = true;
        return NONE;
    }
};

// --- path policy ----------------------------------------------------------------
// The only files these commands may touch:
//   SDPUT  /themes/<folder>/theme.json   (<= v2lim::MAX_MANIFEST bytes: a format-2
//                                         manifest; the v1 loader skips one over 4096)
//          /themes/<folder>/emblem.bin   (<= themepack::MAX_EMBLEM bytes)
//          /themes/<folder>/radar.vid    (<= themepack::MAX_CLIP bytes)
//          /themes/<folder>/alert.snd    (<= themepack::MAX_SOUND bytes)
//          /themes/<folder>/layout.json, f0-f7.fnt, a0-a15.art (v1 pack media)
//          format 2 (docs/v2/format.md), the loader's own name rules:
//          /themes/<folder>/screens/<id>.json  (<= v2lim::MAX_SCREEN_FILE)
//          /themes/<folder>/sets/<id>.json     (<= v2lim::MAX_SET_FILE)
//            <id> = [a-z0-9_]{1,15} (ui/v2/loader.cpp idOk)
//          /themes/<folder>/art/<name>.art     (<= artpack::MAX_ART)
//          /themes/<folder>/fonts/<name>.fnt   (<= fontpack::MAX_FONT)
//          /themes/<folder>/video/<name>.vid   (<= v2lim::MAX_VIDEO_TOTAL: the loader holds all of a
//                                               theme's videos to that total; a file can be no larger)
//            <name> = [a-z0-9_-]{1,19} (loader fileNameOk: MAX_FILE - 4)
//          /themes/v2.txt                      (<= V2TXT_MAX: the selector)
//          SDPUT creates a missing subdir; a failed upload removes the subdir and
//          the pack folder it created, when empty.
//   SDDEL  all of the above, and their .tmp/.old leftovers (an interrupted
//          upload's), and recognized legacy/organized capture files.
//          Every active or draining writer is protected.
//   SDRMDIR /themes/<folder> or /themes/<folder>/<screens|sets|art|fonts>, given as
//          "<folder>" or "<folder>/<sub>", only if empty (FAT refuses a non-empty one).
// <id> and <name> must already be lower case (the loader compares exactly) and are
// not a DOS device name (as for <folder>); the subdir name and the extension compare
// any case and are lower case in the canon.
// <folder> passes themepack::folderNameOk (1-31 of A-Z a-z 0-9 _ -, so no
// '.', '/' or '\\', and thus no "..") and is not a DOS device name (CON, NUL,
// COM1...), which a Windows host could not open. The "themes" component and
// the file name compare case-insensitively, as FAT does, and the canonical
// path uses lower case for both; the folder keeps the case it was given (FAT
// finds an existing folder in any case). Nothing else: no diag.log, perf.csv,
// prefs, or any file in the root but a session log.
enum Kind : uint8_t { K_NONE, K_THEME_JSON, K_EMBLEM, K_CLIP, K_SOUND, K_SESSION, K_LAYOUT, K_FONT, K_ART,
                     K_SCREEN, K_SET, K_V2ART, K_V2FONT, K_V2VIDEO, K_V2TXT };
// /themes/v2.txt: one folder name line (device/v2dev.cpp reads at most 64 bytes).
constexpr uint32_t V2TXT_MAX = 64;
struct Path {
    Kind kind = K_NONE;
    bool temp = false;                 // a .tmp / .old leftover (delete only)
    char folder[32] = "";
    char canon[PATH_CAP] = "";
};

inline char lc(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
inline bool ieq(const char* a, size_t an, const char* b) {
    const size_t bn = strlen(b);
    if (an != bn) return false;
    for (size_t i = 0; i < an; i++) if (lc(a[i]) != lc(b[i])) return false;
    return true;
}

inline bool dosReserved(const char* f) {
    const size_t n = strlen(f);
    if (ieq(f, n, "con") || ieq(f, n, "prn") || ieq(f, n, "aux") || ieq(f, n, "nul")) return true;
    if (n == 4 && (ieq(f, 3, "com") || ieq(f, 3, "lpt")) && f[3] >= '0' && f[3] <= '9') return true;
    return false;
}
inline bool themeFolderOk(const char* f) { return themepack::folderNameOk(f) && !dosReserved(f); }

// A format-2 subdir: "screens", "sets", "art", "fonts" or "video" in any case -> its lower-case
// name, or nullptr.
inline const char* v2Sub(const char* s, size_t n) {
    static const char* const SUBS[] = {"screens", "sets", "art", "fonts", "video"};
    for (const char* w : SUBS) if (ieq(s, n, w)) return w;
    return nullptr;
}
// The loader's rules, exactly: ids [a-z0-9_]{1,MAX_ID}; art/font names [a-z0-9_-]{1,MAX_FILE-4}
// (fileNameOk takes 19 characters, though limits.h's comment says 18).
inline bool v2NameOk(const char* s, size_t n, bool id) {
    const size_t max = id ? (size_t)v2lim::MAX_ID : (size_t)v2lim::MAX_FILE - 4;
    if (n < 1 || n > max) return false;
    for (size_t i = 0; i < n; i++) {
        const char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || (!id && c == '-'))) return false;
    }
    return true;
}

// Upper bound on any path this module reads. Longer is refused before parsing.
constexpr size_t PATH_IN_MAX = 120;

inline uint32_t capOf(Kind k) {
    return k == K_THEME_JSON ? (uint32_t)(themepack::MAX_JSON > v2lim::MAX_MANIFEST ? themepack::MAX_JSON : v2lim::MAX_MANIFEST)
         : k == K_SCREEN     ? (uint32_t)v2lim::MAX_SCREEN_FILE
         : k == K_SET        ? (uint32_t)v2lim::MAX_SET_FILE
         : k == K_V2ART      ? (uint32_t)artpack::MAX_ART
         : k == K_V2FONT     ? (uint32_t)fontpack::MAX_FONT
         : k == K_V2VIDEO    ? (uint32_t)v2lim::MAX_VIDEO_TOTAL
         : k == K_V2TXT      ? V2TXT_MAX
         : k == K_EMBLEM     ? (uint32_t)themepack::MAX_EMBLEM
         : k == K_CLIP       ? (uint32_t)themepack::MAX_CLIP
         : k == K_SOUND      ? (uint32_t)themepack::MAX_SOUND
         : k == K_LAYOUT     ? (uint32_t)themelayout::MAX_JSON
         : k == K_FONT       ? (uint32_t)fontpack::MAX_FONT
         : k == K_ART        ? (uint32_t)artpack::MAX_ART : 0;
}

// A ".tmp"/".old" ending on file[0..n) when allowTemp: the suffix and the base length.
inline const char* tempSuffix(const char* file, size_t n, bool allowTemp, size_t& base) {
    base = n;
    if (!allowTemp || n <= 4 || !(ieq(file + n - 4, 4, ".tmp") || ieq(file + n - 4, 4, ".old"))) return "";
    base = n - 4;
    return lc(file[n - 3]) == 't' ? ".tmp" : ".old";
}

// "/themes/<folder>/<sub>/<file>" for a format-2 subdir (see the policy above).
// file has no '/'; sub is the canonical subdir name.
inline bool v2File(const char* sub, const char* file, Path& out, bool allowTemp) {
    const size_t n = strlen(file);
    if (strchr(file, '/')) return false;
    size_t base;
    const char* suffix = tempSuffix(file, n, allowTemp, base);
    const bool json = sub[0] == 's';                         // screens, sets
    const bool video = sub[0] == 'v';
    const char* ext = json ? ".json" : sub[0] == 'a' ? ".art" : video ? ".vid" : ".fnt";
    const size_t en = strlen(ext);
    if (base <= en || !ieq(file + base - en, en, ext)) return false;
    const size_t nn = base - en;
    if (!v2NameOk(file, nn, json)) return false;
    char nm[24];                                             // nn <= 19 (v2NameOk)
    memcpy(nm, file, nn);
    nm[nn] = 0;
    if (dosReserved(nm)) return false;                       // as for folders: a Windows host could not open it
    out.kind = sub[1] == 'c' ? K_SCREEN : sub[1] == 'e' ? K_SET : json ? K_NONE : sub[0] == 'a' ? K_V2ART : video ? K_V2VIDEO : K_V2FONT;
    out.temp = suffix[0] != 0;
    const int w = snprintf(out.canon, sizeof out.canon, "/themes/%s/%s/%.*s%s%s", out.folder, sub, (int)nn, file, ext, suffix);
    return out.kind != K_NONE && w > 0 && (size_t)w < sizeof out.canon;
}

// "/themes/<folder>/<file>" where <file> is a pack file (see the policy above),
// "/themes/<folder>/<sub>/<file>" for format 2, or "/themes/v2.txt"; plus
// ".tmp"/".old" when allowTemp.
inline bool themeFile(const char* path, Path& out, bool allowTemp) {
    out = Path();
    if (!path || path[0] != '/') return false;
    const size_t len = strnlen(path, PATH_IN_MAX + 1);
    if (len > PATH_IN_MAX) return false;
    if (len < 8 || !ieq(path, 8, "/themes/")) return false;
    const char* f = path + 8;
    const char* slash = strchr(f, '/');
    if (!slash) {                                            // /themes/v2.txt, the only file directly in /themes
        size_t base;
        const char* suffix = tempSuffix(f, strlen(f), allowTemp, base);
        if (!ieq(f, base, "v2.txt")) return false;
        out.kind = K_V2TXT;
        out.temp = suffix[0] != 0;
        snprintf(out.canon, sizeof out.canon, "/themes/v2.txt%s", suffix);
        return true;
    }
    const size_t fn = (size_t)(slash - f);
    if (fn == 0 || fn > 31) return false;
    memcpy(out.folder, f, fn);
    out.folder[fn] = 0;
    if (!themeFolderOk(out.folder)) return false;
    const char* file = slash + 1;
    if (const char* s2 = strchr(file, '/')) {                // one subdir level, format 2 only
        const char* sub = v2Sub(file, (size_t)(s2 - file));
        if (!sub || !v2File(sub, s2 + 1, out, allowTemp)) { out = Path(); return false; }
        return true;
    }
    const size_t n = strlen(file);
    size_t base;
    const char* suffix = tempSuffix(file, n, allowTemp, base);
    out.temp = suffix[0] != 0;
    char media[8] = "";                      // "f0.fnt".."f7.fnt", "a0.art".."a15.art" (canonical lower case)
    if (ieq(file, base, "theme.json"))       out.kind = K_THEME_JSON;
    else if (ieq(file, base, "emblem.bin"))  out.kind = K_EMBLEM;
    else if (ieq(file, base, "radar.vid"))   out.kind = K_CLIP;
    else if (ieq(file, base, "alert.snd"))   out.kind = K_SOUND;
    else if (ieq(file, base, "layout.json")) out.kind = K_LAYOUT;
    else if ((base == 6 || base == 7) && (lc(file[0]) == 'f' || lc(file[0]) == 'a')) {
        const bool font = lc(file[0]) == 'f';
        const size_t digits = base - 5;      // the name is <letter><digits>.<ext>
        if (!ieq(file + 1 + digits, 4, font ? ".fnt" : ".art")) { out = Path(); return false; }
        int n = 0;
        for (size_t i = 1; i <= digits; i++) {
            if (file[i] < '0' || file[i] > '9') { out = Path(); return false; }
            n = n * 10 + (file[i] - '0');
        }
        if ((digits == 2 && file[1] == '0') || n >= (font ? 8 : 16) || (font && digits != 1)) { out = Path(); return false; }
        out.kind = font ? K_FONT : K_ART;
        snprintf(media, sizeof media, "%c%d.%s", font ? 'f' : 'a', n, font ? "fnt" : "art");
    }
    else { out = Path(); return false; }
    snprintf(out.canon, sizeof out.canon, "/themes/%s/%s%s", out.folder,
             media[0] ? media : out.kind == K_THEME_JSON ? "theme.json" : out.kind == K_EMBLEM ? "emblem.bin" : out.kind == K_SOUND ? "alert.snd"
             : out.kind == K_LAYOUT ? "layout.json" : "radar.vid", suffix);
    return true;
}

// "/WD-<1..24 of digits and '-'>.csv", any case. canon is the path as given.
inline bool sessionFile(const char* path, Path& out) {
    out=Path();if(capturepaths::classify(path)==capturepaths::None)return false;
    out.kind=K_SESSION;snprintf(out.canon,sizeof out.canon,"%s",path);return true;
}

constexpr const char* NOT_ALLOWED = "path not allowed";

// The message below spells the video cap out; it must follow the loader's (the one source is v2lim::MAX_VIDEO_TOTAL).
static_assert(v2lim::MAX_VIDEO_TOTAL == 2097152, "putPolicy's \"a video max 2097152 bytes\" message is stale: update it");

// nullptr = allowed (out filled); otherwise the reason for "ERR <reason>".
inline const char* putPolicy(const char* path, uint32_t size, Path& out) {
    if (!themeFile(path, out, false)) { out = Path(); return NOT_ALLOWED; }
    if (size == 0) return "empty file";
    if (size > capOf(out.kind))
        return out.kind == K_THEME_JSON ? "too large (theme.json max 8192 bytes)"
             : out.kind == K_SCREEN     ? "too large (a screen max 16384 bytes)"
             : out.kind == K_SET        ? "too large (a set max 16384 bytes)"
             : out.kind == K_V2ART      ? "too large (a picture max 196608 bytes)"
             : out.kind == K_V2FONT     ? "too large (a font max 12800 bytes)"
             : out.kind == K_V2VIDEO    ? "too large (a video max 2097152 bytes)"
             : out.kind == K_V2TXT      ? "too large (v2.txt max 64 bytes)"
             : out.kind == K_EMBLEM     ? "too large (emblem.bin max 9728 bytes)"
             : out.kind == K_SOUND      ? "too large (alert.snd max 576020 bytes)"
             : out.kind == K_LAYOUT     ? "too large (layout.json max 16384 bytes)"
             : out.kind == K_FONT       ? "too large (a font max 12800 bytes)"
             : out.kind == K_ART        ? "too large (a picture max 196608 bytes)"
                                        : "too large (radar.vid max 780312 bytes)";
    return nullptr;
}

// `active` is logging::fileName() ("" or null when not logging).
inline const char* delPolicy(const char* path, const char* active, Path& out) {
    if (themeFile(path, out, true)) return nullptr;
    if (sessionFile(path, out)) {
        if (active && active[0]) {
            const char* a = active[0] == '/' ? active : nullptr;
            if (a && strlen(a) == strlen(out.canon) && ieq(out.canon, strlen(out.canon), a))
                return "file is the active logging session";
        }
        return nullptr;
    }
    out = Path();
    return NOT_ALLOWED;
}

inline const char* delPolicy(const char* path,const capturepaths::ActiveFiles& active,Path& out){
    const char* why=delPolicy(path,static_cast<const char*>(nullptr),out);
    if(why)return why;
    return active.contains(path)?"file is active or draining":nullptr;
}

// "<folder>" -> /themes/<folder>; "<folder>/<sub>" -> /themes/<folder>/<sub> for a
// format-2 subdir (screens, sets, art, fonts; canonical lower case).
inline const char* rmdirPolicy(const char* folder, Path& out) {
    out = Path();
    if (!folder) return NOT_ALLOWED;
    const char* slash = strchr(folder, '/');
    const size_t n = slash ? (size_t)(slash - folder) : strnlen(folder, 32);
    if (n > 31) return NOT_ALLOWED;
    memcpy(out.folder, folder, n);
    out.folder[n] = 0;
    if (!themeFolderOk(out.folder)) { out = Path(); return NOT_ALLOWED; }
    const char* sub = nullptr;
    if (slash && !(sub = v2Sub(slash + 1, strlen(slash + 1)))) { out = Path(); return NOT_ALLOWED; }
    snprintf(out.canon, sizeof out.canon, sub ? "/themes/%s/%s" : "/themes/%s", out.folder, sub ? sub : "");
    return nullptr;
}

// --- the card -------------------------------------------------------------------
// All paths absolute. One temp file is open at a time (the upload's).
struct Io {
    virtual ~Io() {}
    virtual bool present() = 0;
    virtual bool exists(const char* path) = 0;
    virtual bool isDir(const char* path) = 0;
    virtual bool mkdir(const char* path) = 0;           // false if it exists
    virtual bool remove(const char* path) = 0;          // a file
    virtual bool rmdir(const char* path) = 0;           // an empty directory
    virtual bool rename(const char* from, const char* to) = 0;   // fails if `to` exists
    virtual bool tmpOpen(const char* path) = 0;         // create/truncate, read+write
    virtual bool tmpAppend(const uint8_t* data, size_t n) = 0;   // false on a short write
    virtual long tmpRead(uint32_t off, uint8_t* buf, size_t n) = 0;  // bytes, -1 on error
    virtual bool tmpClose() = 0;                        // flush + close; false on error
    virtual bool crcOf(const char* path, uint32_t& size, uint32_t& crc) = 0;  // re-read from the card
    virtual void note(bool warn, const char* msg) = 0;  // one diag-log line
};

enum Action { NOT_MINE, HANDLED, REBOOT };

class Console {
public:
    explicit Console(Io& io) : io_(io) {}

    bool uploading() const { return up_; }

    // One console line (from LineBuf). Writes a one-line reply (no newline)
    // to `reply` unless NOT_MINE, in which case the caller's own command
    // table runs. `active` is the live logging session file.
    Action line(const char* line, uint32_t nowMs, const char* active, char* reply, size_t cap, const capturepaths::ActiveFiles* protectedFiles=nullptr) {
        if (cap) reply[0] = 0;
        const Tokens t = split(line);
        const bool isPut = firstIs(line, "SDPUT"), isD = firstIs(line, "D"), isEnd = firstIs(line, "END"),
                   isAbort = firstIs(line, "ABORT"), isDel = firstIs(line, "SDDEL"),
                   isRmdir = firstIs(line, "SDRMDIR"), isReboot = firstIs(line, "REBOOT");
        if (isReboot) {
            if (t.count != 1) { out(reply, cap, "ERR usage: REBOOT"); return HANDLED; }
            if (up_) abort("reboot");
            out(reply, cap, "OK rebooting");
            return REBOOT;
        }
        if (isPut) {
            if (up_) abort("replaced by a new SDPUT");
            put(t, nowMs, reply, cap);
            return HANDLED;
        }
        if (isD || isEnd || isAbort) {
            if (!up_) { out(reply, cap, "ERR no upload"); return HANDLED; }
            if (isAbort) {
                if (t.count != 1) { out(reply, cap, "ERR usage: ABORT"); return HANDLED; }
                abort("aborted by the host");
                out(reply, cap, "OK aborted");
                return HANDLED;
            }
            if (isD) { if (chunk(t, reply, cap)) lastMs_ = nowMs; }
            else if (t.count != 1) out(reply, cap, "ERR usage: END");
            else finish(reply, cap);
            return HANDLED;
        }
        if (up_) { out(reply, cap, "ERR upload in progress (ABORT to cancel)"); return HANDLED; }
        if (isDel)   { del(t, active, reply, cap, protectedFiles); return HANDLED; }
        if (isRmdir) { rmdir(t, reply, cap); return HANDLED; }
        return NOT_MINE;
    }

    // Every loop. True (and a reply line to print) when an upload timed out.
    bool tick(uint32_t nowMs, char* reply, size_t cap) {
        if (!up_) return false;
        if (nowMs - startMs_ >= totalMsFor(size_)) abort("took too long");
        else if (nowMs - lastMs_ >= IDLE_MS) abort("timed out, no accepted chunk for 10 s");
        else return false;
        out(reply, cap, "ERR upload timed out");
        return true;
    }

    // Abandon a running upload: close and remove the temp, keep the target.
    void abort(const char* why) {
        if (!up_) return;
        up_ = false;
        io_.tmpClose();
        io_.remove(tmp_);
        dropNewDir();
        char m[NOTE_CAP];
        snprintf(m, sizeof m, "put %s abandoned (%s), card unchanged", target_, why);
        io_.note(true, m);
    }

private:
    Io&      io_;
    bool     up_ = false;
    uint32_t size_ = 0, crc_ = 0, written_ = 0, run_ = 0, lastMs_ = 0, startMs_ = 0;
    char     target_[PATH_CAP] = "", tmp_[PATH_CAP + 4] = "", old_[PATH_CAP + 4] = "";
    // Whether THIS upload created the pack folder (newDir_) and the format-2
    // subdir (newSub_). A failed upload removes what it created if it is empty
    // (FAT refuses otherwise), the subdir first, so a host looping SDPUT+ABORT
    // cannot fill /themes with empty folders that push real packs out of the
    // loader's 32-folder scan. Both paths are cut from target_ (no buffer of
    // their own: this object is a static in internal RAM).
    bool     newDir_ = false, newSub_ = false;

    // target_ cut after its n-th '/' (n = 2: "/themes/<folder>", 3: the subdir).
    bool dirOf(int n, char (&d)[PATH_CAP]) const {
        const char* p = target_;
        for (int i = 0; i <= n; i++) { p = strchr(p + (i ? 1 : 0), '/'); if (!p) return false; }
        memcpy(d, target_, (size_t)(p - target_));
        d[p - target_] = 0;
        return true;
    }
    void dropNewDir() {
        char d[PATH_CAP];
        if (newSub_ && dirOf(3, d) && io_.isDir(d)) io_.rmdir(d);
        if (newDir_ && dirOf(2, d) && io_.isDir(d)) io_.rmdir(d);
        newDir_ = newSub_ = false;
    }

    static bool firstIs(const char* line, const char* w) {
        const size_t n = strlen(w);
        return line && !strncmp(line, w, n) && (line[n] == 0 || line[n] == ' ');
    }
    static void out(char* r, size_t cap, const char* fmt, ...) __attribute__((format(printf, 3, 4))) {
        if (!cap) return;
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(r, cap, fmt, ap);
        va_end(ap);
    }

    // Fail an upload that has started: the temp goes, the target stays.
    void fail(char* reply, size_t cap, const char* why) {
        abort(why);
        out(reply, cap, "ERR %s", why);
    }

    void put(const Tokens& t, uint32_t nowMs, char* reply, size_t cap) {
        if (t.count != 4) { out(reply, cap, "ERR usage: SDPUT <path> <size> <crc32hex>"); return; }
        if (t.n[1] > PATH_IN_MAX) { out(reply, cap, "ERR %s", NOT_ALLOWED); return; }
        char path[PATH_IN_MAX + 1];
        memcpy(path, t.p[1], t.n[1]);
        path[t.n[1]] = 0;
        uint32_t size = 0, crc = 0;
        if (!parseDec(t.p[2], t.n[2], size)) { out(reply, cap, "ERR bad size"); return; }
        if (!parseCrc(t.p[3], t.n[3], crc))  { out(reply, cap, "ERR bad crc32 (8 hex digits)"); return; }
        Path p;
        if (const char* why = putPolicy(path, size, p)) { out(reply, cap, "ERR %s", why); return; }
        if (!io_.present()) { out(reply, cap, "ERR no card"); return; }
        snprintf(target_, sizeof target_, "%s", p.canon);   // canon < PATH_CAP (themeFile checks); tmp_/old_ hold 4 more
        snprintf(tmp_, sizeof tmp_, "%s.tmp", p.canon);
        snprintf(old_, sizeof old_, "%s.old", p.canon);
        newDir_ = newSub_ = false;
        if (!ensureDir("/themes")) { out(reply, cap, "ERR cannot create /themes"); return; }
        // The pack folder (none for /themes/v2.txt), then a format-2 subdir.
        const bool sub = p.kind == K_SCREEN || p.kind == K_SET || p.kind == K_V2ART || p.kind == K_V2FONT || p.kind == K_V2VIDEO;
        for (int level = 2; p.kind != K_V2TXT && level <= (sub ? 3 : 2); level++) {
            char d[PATH_CAP];
            dirOf(level, d);
            const bool had = io_.isDir(d);
            if (!ensureDir(d)) { dropNewDir(); out(reply, cap, "ERR cannot create %s", d); return; }
            (level == 2 ? newDir_ : newSub_) = !had;
        }
        // Power-cut recovery: a cut between "target -> .old" and "temp ->
        // target" (or a swap whose restore failed) leaves no target and the
        // previous file as .old. Put it back before anything else, so an
        // upload that then fails still leaves the old file where it was.
        if (!io_.exists(target_) && io_.exists(old_) && !io_.isDir(old_)) {
            if (!io_.rename(old_, target_)) { out(reply, cap, "ERR cannot restore %s", old_); return; }
            char m[NOTE_CAP];
            snprintf(m, sizeof m, "recovered %s from .old (an interrupted swap)", target_);
            io_.note(false, m);
        }
        if (io_.exists(tmp_) && (io_.isDir(tmp_) || !io_.remove(tmp_))) {
            dropNewDir();
            out(reply, cap, "ERR cannot clear %s", tmp_); return;
        }
        if (!io_.tmpOpen(tmp_)) { io_.remove(tmp_); dropNewDir(); out(reply, cap, "ERR cannot create %s", tmp_); return; }
        up_ = true;
        size_ = size; crc_ = crc; written_ = 0; run_ = 0; lastMs_ = nowMs; startMs_ = nowMs;
        out(reply, cap, "OK put %s %u", target_, (unsigned)size_);
    }

    bool ensureDir(const char* d) {
        if (io_.isDir(d)) return true;
        if (io_.exists(d)) return false;              // a file in the way
        return io_.mkdir(d) && io_.isDir(d);
    }

    // True when the chunk was accepted (OK): only that refreshes the idle clock.
    bool chunk(const Tokens& t, char* reply, size_t cap) {
        uint32_t off = 0;
        uint8_t data[CHUNK_MAX];
        if (t.count != 3 || !parseDec(t.p[1], t.n[1], off)) { out(reply, cap, "ERR usage: D <offset> <hex>"); return false; }
        const long n = hexDecode(t.p[2], t.n[2], data, sizeof data);
        if (n <= 0) { out(reply, cap, "ERR bad hex"); return false; }
        if ((uint64_t)off + (uint64_t)n > size_) { out(reply, cap, "ERR past declared size %u", (unsigned)size_); return false; }
        if (off > written_) { out(reply, cap, "ERR gap, expected offset %u", (unsigned)written_); return false; }
        if (!io_.present()) { fail(reply, cap, "no card"); return false; }
        // A repeat of bytes already written (the host's retry after a lost
        // OK) is accepted only if it matches what is on the card.
        size_t same = written_ - off < (uint32_t)n ? (size_t)(written_ - off) : (size_t)n;
        if (same) {
            uint8_t have[CHUNK_MAX];
            if (io_.tmpRead(off, have, same) != (long)same) { fail(reply, cap, "read-back failed"); return false; }
            if (memcmp(have, data, same)) { out(reply, cap, "ERR chunk at %u differs from bytes written", (unsigned)off); return false; }
        }
        if ((size_t)n > same) {
            const size_t k = (size_t)n - same;
            if (!io_.tmpAppend(data + same, k)) { fail(reply, cap, "write failed (card full or removed?)"); return false; }
            run_ = crc32(run_, data + same, k);
            written_ += (uint32_t)k;
        }
        out(reply, cap, "OK %u", (unsigned)off);
        return true;
    }

    void finish(char* reply, size_t cap) {
        if (written_ != size_) {
            char why[64];
            snprintf(why, sizeof why, "short, %u of %u bytes", (unsigned)written_, (unsigned)size_);
            fail(reply, cap, why);
            return;
        }
        if (run_ != crc_) { fail(reply, cap, "crc mismatch on the received bytes"); return; }
        up_ = false;                                   // from here the temp is closed
        if (!io_.tmpClose()) { io_.remove(tmp_); bad(reply, cap, "flush failed"); return; }
        // Verify what is on the CARD, not what was received: re-read it.
        uint32_t sz = 0, c = 0;
        if (!io_.crcOf(tmp_, sz, c) || sz != size_ || c != crc_) {
            io_.remove(tmp_);
            bad(reply, cap, "crc mismatch reading the card back");
            return;
        }
        // Swap: target -> .old, temp -> target, drop .old. FAT's rename will
        // not replace an existing file. Any failure puts the old file back.
        const bool hadOld = io_.exists(target_);
        if (hadOld) {
            if (io_.exists(old_)) io_.remove(old_);
            if (!io_.rename(target_, old_)) { io_.remove(tmp_); bad(reply, cap, "rename failed"); return; }
        }
        if (!io_.rename(tmp_, target_)) {
            const bool restored = !hadOld || io_.rename(old_, target_);
            io_.remove(tmp_);
            if (restored) { bad(reply, cap, "rename failed"); return; }
            // The old file is safe but under another name; the next SDPUT of
            // this file renames it back first (see put()).
            char why[PATH_CAP + 48];
            snprintf(why, sizeof why, "rename failed, old file left as %s", old_);
            char m[NOTE_CAP + PATH_CAP];
            snprintf(m, sizeof m, "put %s failed (%s)", target_, why);
            io_.note(true, m);
            out(reply, cap, "ERR %s", why);
            return;
        }
        newDir_ = false;                               // installed: the folder stays
        if (hadOld) io_.remove(old_);
        char m[NOTE_CAP];
        snprintf(m, sizeof m, "put %s %u bytes", target_, (unsigned)size_);
        io_.note(false, m);
        out(reply, cap, "DONE %u %08x", (unsigned)size_, (unsigned)crc_);
    }

    // A failure after the temp was closed (abort() no longer applies).
    void bad(char* reply, size_t cap, const char* why) {
        dropNewDir();
        char m[NOTE_CAP];
        snprintf(m, sizeof m, "put %s failed (%s), card unchanged", target_, why);
        io_.note(true, m);
        out(reply, cap, "ERR %s", why);
    }

    void del(const Tokens& t, const char* active, char* reply, size_t cap, const capturepaths::ActiveFiles* protectedFiles) {
        if (t.count != 2) { out(reply, cap, "ERR usage: SDDEL <path>"); return; }
        if (t.n[1] > PATH_IN_MAX) { out(reply, cap, "ERR %s", NOT_ALLOWED); return; }
        char path[PATH_IN_MAX + 1];
        memcpy(path, t.p[1], t.n[1]);
        path[t.n[1]] = 0;
        Path p;
        const char* why = delPolicy(path, active, p);
        if (!why && protectedFiles) why = delPolicy(path, *protectedFiles, p);
        if (why) { out(reply, cap, "ERR %s", why); return; }
        if (!io_.present()) { out(reply, cap, "ERR no card"); return; }
        if (!io_.exists(p.canon) || io_.isDir(p.canon)) { out(reply, cap, "ERR no such file"); return; }
        if (!io_.remove(p.canon)) { out(reply, cap, "ERR remove failed"); return; }
        char m[NOTE_CAP];
        snprintf(m, sizeof m, "del %s", p.canon);
        io_.note(false, m);
        out(reply, cap, "OK");
    }

    void rmdir(const Tokens& t, char* reply, size_t cap) {
        if (t.count != 2) { out(reply, cap, "ERR usage: SDRMDIR <folder>"); return; }
        char f[40];                                    // "<folder>/<sub>": 31 + 1 + 7
        if (t.n[1] > sizeof f - 1) { out(reply, cap, "ERR %s", NOT_ALLOWED); return; }
        memcpy(f, t.p[1], t.n[1]);
        f[t.n[1]] = 0;
        Path p;
        if (const char* why = rmdirPolicy(f, p)) { out(reply, cap, "ERR %s", why); return; }
        if (!io_.present()) { out(reply, cap, "ERR no card"); return; }
        if (!io_.isDir(p.canon)) { out(reply, cap, "ERR no such folder"); return; }
        if (!io_.rmdir(p.canon)) { out(reply, cap, "ERR folder not empty"); return; }
        char m[NOTE_CAP];
        snprintf(m, sizeof m, "rmdir %s", p.canon);
        io_.note(false, m);
        out(reply, cap, "OK");
    }
};

} // namespace sdcmd
