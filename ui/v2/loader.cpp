// loader.cpp -- format-2 theme loader. See theme.h and docs/v2/format.md.
//
// Order: the manifest is read and fully validated before any screen file is
// read; screen files are read in manifest order into the one scratch buffer;
// the whole-set rule (every classic screen wrapped) is checked last.
#include "theme.h"
#include "json.h"
#include "data.h"
#include "nav.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace v2theme {

namespace {

static_assert(v2lim::MAX_ID == 15 && v2lim::MAX_NAME == 20 && v2lim::MAX_AUTHOR == 24 && v2lim::MAX_FILE == 23,
              "the %.Ns precisions below");
constexpr int Font5x7H = 7;                // the built-in font's line (ui/font5x7.h); text_y is checked against it
constexpr int BODY_Y = 44, BODY_H = 230;   // the body band: rows 44..273 (drawChrome's header 0..43, footer 274..319)

const char* const kClassic[C_N] = {"scan", "domain", "codex", "menu", "mesh", "omens",
                                   "echoes", "attune", "aspect", "detail", "files"};

bool say(char* why, size_t cap, const char* fmt, ...) {
    if (why && cap) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(why, cap, fmt, ap);
        va_end(ap);
    }
    return false;
}

bool jsonFail(char* why, size_t cap, const char* file, const v2json::Reader& r) {
    return say(why, cap, "%s: %s at byte %u", file, r.error(), (unsigned)r.offset());
}

bool idOk(const char* s) {
    const size_t n = strlen(s);
    if (n < 1 || n > (size_t)v2lim::MAX_ID) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}

bool nameOk(const char* s) {                     // v1 rule: A-Z 0-9 space - .
    const size_t n = strlen(s);
    if (n < 1 || n > (size_t)v2lim::MAX_NAME) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = s[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '.')) return false;
    }
    return true;
}

bool authorOk(const char* s) {                   // printable ASCII
    const size_t n = strlen(s);
    if (n < 1 || n > (size_t)v2lim::MAX_AUTHOR) return false;
    for (size_t i = 0; i < n; ++i) if (s[i] < 0x20 || s[i] > 0x7e) return false;
    return true;
}

// Reads one file into scratch. On false, why is set.
bool readFile(const Source& src, const char* path, char* buf, size_t cap, long& n, char* why, size_t whyCap) {
    n = src.read(src.ctx, path, buf, cap);
    if (n == -1) return say(why, whyCap, "%s missing", path);
    if (n == -2) return say(why, whyCap, "%s over %u bytes", path, (unsigned)cap);
    if (n < 0 || (size_t)n > cap) return say(why, whyCap, "%s could not be read", path);
    return true;
}

// rect: exactly four integers, inside the panel, at least 1x1.
bool rect(v2json::Reader& r, Rect16& out) {
    if (!r.arrayBegin()) return false;
    long v[4];
    int k = 0;
    while (r.nextItem()) {
        if (k == 4 || !r.integer(v[k])) return false;
        ++k;
    }
    if (!r.ok() || k != 4) return false;
    const long x = v[0], y = v[1], w = v[2], h = v[3];
    if (x < 0 || x >= v2lim::PANEL_W || y < 0 || y >= v2lim::PANEL_H) return false;
    if (w < 1 || w > v2lim::PANEL_W - x || h < 1 || h > v2lim::PANEL_H - y) return false;
    out = Rect16{(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h};
    return true;
}

// ---- blocks ----

enum Key : uint32_t {
    K_TYPE = 1u << 0, K_RECT = 1u << 1, K_SCREEN = 1u << 2, K_BG = 1u << 3, K_FRAME = 1u << 4, K_ON_TAP = 1u << 5,
    K_ON_HOLD = 1u << 6, K_TEXT = 1u << 7, K_INK = 1u << 8, K_FONT = 1u << 9, K_SCALE = 1u << 10, K_FIT = 1u << 11,
    K_ALIGN = 1u << 12, K_VALIGN = 1u << 13, K_UNDERLINE = 1u << 14, K_SOURCE = 1u << 15, K_TEMPLATE = 1u << 16,
    K_TONES = 1u << 17, K_SHOW = 1u << 18, K_ART = 1u << 19, K_LABEL = 1u << 20, K_ICON = 1u << 21,
    K_PRESSED = 1u << 22, K_SELECTED = 1u << 23, K_BLOCKS = 1u << 24, K_INCLUDE = 1u << 25, K_TEXT_Y = 1u << 26,
    K_ACCENT = 1u << 27,
};
const char* const kKeys[] = {"type", "rect", "screen", "bg", "frame", "on_tap", "on_hold", "text", "ink", "font", "scale",
                             "fit", "align", "valign", "underline", "source", "template", "tones", "show", "art", "label",
                             "icon", "pressed", "selected", "blocks", "include", "text_y", "accent"};
constexpr int kNKeys = sizeof kKeys / sizeof kKeys[0];
constexpr uint32_t COMMON = K_TYPE | K_RECT | K_BG | K_FRAME | K_ON_TAP | K_ON_HOLD;
constexpr uint32_t TEXTF = K_INK | K_FONT | K_SCALE | K_FIT | K_ALIGN | K_VALIGN | K_UNDERLINE | K_TEXT_Y;
const char* const kTypes[] = {"classic", "text", "value", "picture", "button", "group",   // BlockType order
                               "count", "badge", "channel", "radar", "spectrum"};
constexpr int kNTypes = sizeof kTypes / sizeof kTypes[0];
const uint32_t kAllowed[] = {K_TYPE | K_RECT | K_SCREEN, COMMON | TEXTF | K_TEXT,
                             COMMON | TEXTF | K_SOURCE | K_TEMPLATE | K_TONES | K_SHOW, COMMON | K_ART,
                             COMMON | TEXTF | K_LABEL | K_ICON | K_PRESSED | K_SELECTED, COMMON | K_BLOCKS,
                             COMMON | K_SOURCE | K_LABEL | K_ACCENT, COMMON, COMMON, COMMON, COMMON};
static_assert(sizeof kAllowed / sizeof kAllowed[0] == kNTypes && kNTypes == B_SPECTRUM + 1, "one key set per block type");
// Scan's parts (stage 3, plan decision 5): the smallest w x h each draws in (the radar: square, MIN..MAX_RADAR_BOX).
struct MinSize { uint8_t w, h; };
constexpr MinSize kScanMin[5] = {{48, 44}, {24, 24}, {100, 24}, {v2lim::MIN_RADAR_BOX, v2lim::MIN_RADAR_BOX}, {42, 22}};

const char* const kRoles[20] = {"void", "panel", "grid", "edge", "edgeLit", "dim", "text", "bright",   // = themepack::ROLE_KEYS
                                "witch", "witchHi", "bone", "sweep", "sweepHi", "live", "liveHi",       // (sim/test_v2_loader
                                "magenta", "ice", "green", "amber", "red"};                            //  checks they match)
enum : uint16_t { R_DIM = 5, R_TEXT = 6, R_BRIGHT = 7, R_MAGENTA = 15, R_ICE = 16, R_GREEN = 17, R_AMBER = 18, R_RED = 19 };

int pick(const char* s, const char* const* names, int n) {
    for (int i = 0; i < n; ++i) if (!strcmp(s, names[i])) return i;
    return -1;
}

bool fileNameOk(const char* s, const char* ext) {     // ^[a-z0-9_-]{1,19}\.(art|fnt)$
    const size_t n = strlen(s);
    if (n < 5 || n > (size_t)v2lim::MAX_FILE || strcmp(s + n - 4, ext)) return false;
    for (size_t i = 0; i < n - 4; ++i) {
        const char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    }
    return true;
}

bool printable(const char* s) {
    for (; *s; ++s) if (*s < 0x20 || *s > 0x7e) return false;
    return true;
}

// Where one file's blocks go, and how its messages name it.
struct Ctx {
    Theme& out;
    const char* path;      // "screens/x.json" / "sets/bars.json"
    char label[40];        // "screen \"x\"" / "set \"bars\""
    bool isSet;
    int first;             // index of the file's first block in out.blocks
    int cap;               // last usable index + 1 in out.blocks
    int setFirst[v2lim::MAX_SETS], setN[v2lim::MAX_SETS];
    char* why; size_t whyCap;
    const char* ids[v2lim::MAX_SCREENS];   // screen ids, for go:<screen>
    bool engineScan = false;               // a scan engine screen was loaded (for "scan is wrapped twice")
};

// Scan's parts and sources only on the scan engine screen; one radar per screen (stage 3, plan decisions 5, 11).
bool scanRules(Ctx& c, const Screen& sc) {
    int radars = 0;
    for (int i = 0; i < sc.n; ++i) {
        const Block& b = c.out.blocks[sc.first + i];
        const bool part = b.type >= B_COUNT && b.type <= B_SPECTRUM;
        const bool src = (b.type == B_VALUE || b.type == B_COUNT) && v2data::scanOnly((v2data::Src)b.source);
        if ((part || src) && sc.engine != C_SCAN)
            return say(c.why, c.whyCap, "%s: block %d: %s needs the scan screen", c.label, i, part ? kTypes[b.type] : v2data::srcName((v2data::Src)b.source));
        radars += b.type == B_RADAR;
    }
    if (radars > 1) return say(c.why, c.whyCap, "%s: more than one radar", c.label);
    return true;
}

bool addString(Ctx& c, const char* s, uint16_t& at) {
    const size_t n = strlen(s);
    if ((size_t)c.out.nStrings + n + 1 > (size_t)v2lim::MAX_STRINGS) return say(c.why, c.whyCap, "strings over %d bytes", v2lim::MAX_STRINGS);
    memcpy(c.out.strings + c.out.nStrings, s, n + 1);
    at = c.out.nStrings;
    c.out.nStrings = (uint16_t)(c.out.nStrings + n + 1);
    return true;
}

bool readColour(Ctx& c, v2json::Reader& r, int bi, Color& out) {
    char v[16];
    if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
    if (!colourFrom(v, out)) return say(c.why, c.whyCap, "%s: block %d: bad colour \"%s\"", c.label, bi, v);
    return true;
}

bool readArt(Ctx& c, v2json::Reader& r, uint8_t& out) {
    char v[32];
    if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
    for (int i = 0; i < c.out.nArt; ++i) if (!strcmp(c.out.art[i], v)) { out = (uint8_t)i; return true; }
    return say(c.why, c.whyCap, "art \"%s\" not listed", v);
}

bool readString(Ctx& c, v2json::Reader& r, int bi, uint16_t& at) {
    char v[128];
    if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
    if (strlen(v) > (size_t)v2lim::MAX_TEXT) return say(c.why, c.whyCap, "%s: block %d: text too long", c.label, bi);
    if (!printable(v)) return say(c.why, c.whyCap, "%s: block %d: bad text", c.label, bi);
    return addString(c, v, at);
}

bool readChoice(Ctx& c, v2json::Reader& r, int bi, const char* what, const char* const* names, int n, uint8_t& out) {
    char v[32];
    if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
    const int k = pick(v, names, n);
    if (k < 0) return say(c.why, c.whyCap, "%s: block %d: bad %s", c.label, bi, what);
    out = (uint8_t)k;
    return true;
}

bool readSmall(Ctx& c, v2json::Reader& r, int bi, const char* what, int lo, int hi, uint8_t& out) {
    long v;
    if (!r.integer(v)) return say(c.why, c.whyCap, "%s: block %d: bad %s", c.label, bi, what);
    if (v < lo || v > hi) return say(c.why, c.whyCap, "%s: block %d: bad %s", c.label, bi, what);
    out = (uint8_t)v;
    return true;
}

// {"bg": colour, "ink": colour}
bool readLook(Ctx& c, v2json::Reader& r, int bi, const char* what, Look& out) {
    char key[32];
    if (!r.objectBegin()) return say(c.why, c.whyCap, "%s: block %d: bad %s", c.label, bi, what);
    while (r.nextKey(key, sizeof key)) {
        Color* dst = !strcmp(key, "bg") ? &out.bg : !strcmp(key, "ink") ? &out.ink : nullptr;
        if (!dst) return say(c.why, c.whyCap, "%s: block %d: bad %s", c.label, bi, what);
        if (!readColour(c, r, bi, *dst)) return false;
    }
    return r.ok() || jsonFail(c.why, c.whyCap, c.path, r);
}

bool parseBlock(Ctx& c, v2json::Reader& r, int& n, bool inGroup);

// The value of one key of a block object into b (and, for "blocks", the children after it).
bool blockKey(Ctx& c, v2json::Reader& r, uint32_t k, Block& b, int bi, int& n, char* type, size_t typeCap, char* cls,
              size_t clsCap, char* include, size_t incCap, bool inGroup) {
    switch (k) {
    case K_TYPE: if (!r.str(type, typeCap)) return jsonFail(c.why, c.whyCap, c.path, r); return true;
    case K_RECT: if (!rect(r, b.r)) return say(c.why, c.whyCap, "%s: block %d: bad rect", c.label, bi); return true;
    case K_SCREEN: if (!r.str(cls, clsCap)) return jsonFail(c.why, c.whyCap, c.path, r); return true;
    case K_INCLUDE: if (!r.str(include, incCap)) return jsonFail(c.why, c.whyCap, c.path, r); return true;
    case K_BG: return readColour(c, r, bi, b.bg);
    case K_INK: return readColour(c, r, bi, b.ink);
    case K_ACCENT: return readColour(c, r, bi, b.accent);
    case K_TEXT: case K_LABEL: case K_TEMPLATE: return readString(c, r, bi, b.str);
    case K_ON_TAP: case K_ON_HOLD: {
        char v[32], tail[64];
        if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
        if (!v2nav::parseAction(v, c.ids, c.out.nScreens, k == K_ON_TAP ? b.tap : b.hold, tail, sizeof tail))
            return say(c.why, c.whyCap, "%s: block %d: %s", c.label, bi, tail);
        return true;
    }
    case K_FONT: {
        char v[32];
        if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
        if (!strcmp(v, "5x7")) { b.font = 0xFF; return true; }
        for (int i = 0; i < c.out.nFonts; ++i) if (!strcmp(c.out.fonts[i], v)) { b.font = (uint8_t)i; return true; }
        return say(c.why, c.whyCap, "font \"%s\" not listed", v);
    }
    case K_SCALE: return readSmall(c, r, bi, "scale", 1, 4, b.scale);
    case K_FIT: return readSmall(c, r, bi, "fit", 1, 4, b.fit);
    case K_TEXT_Y: return readSmall(c, r, bi, "text_y", 0, 127, b.textY);
    case K_ALIGN: { static const char* const v[] = {"left", "center", "right"}; uint8_t o; if (!readChoice(c, r, bi, "align", v, 3, o)) return false; b.align = (Align)o; return true; }
    case K_VALIGN: { static const char* const v[] = {"top", "middle", "bottom"}; uint8_t o; if (!readChoice(c, r, bi, "valign", v, 3, o)) return false; b.valign = (VAlign)o; return true; }
    case K_SHOW: { static const char* const v[] = {"text", "title", "battery", "sd", "poi", "rec"}; return readChoice(c, r, bi, "show", v, 6, b.show); }
    case K_ICON: { static const char* const v[] = {"none", "menu"}; return readChoice(c, r, bi, "icon", v, 2, b.icon); }
    case K_SOURCE: {
        char v[32];
        if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
        v2data::Src s;
        if (!v2data::srcFrom(v, s)) return say(c.why, c.whyCap, "%s: block %d: unknown source \"%s\"", c.label, bi, v);
        b.source = (uint8_t)s;
        return true;
    }
    case K_ART: return readArt(c, r, b.art);
    case K_PRESSED: return readLook(c, r, bi, "pressed", b.pressed);
    case K_SELECTED: return readLook(c, r, bi, "selected", b.selected);
    case K_TONES: {
        static const char* const v[] = {"good", "warn", "off", "on", "alert"};   // Tone order from T_GOOD
        char key[32];
        if (!r.objectBegin()) return say(c.why, c.whyCap, "%s: block %d: bad tones", c.label, bi);
        while (r.nextKey(key, sizeof key)) {
            const int t = pick(key, v, 5);
            if (t < 0) return say(c.why, c.whyCap, "%s: block %d: bad tones", c.label, bi);
            if (!readColour(c, r, bi, b.tone[T_GOOD + t])) return false;
        }
        return r.ok() || jsonFail(c.why, c.whyCap, c.path, r);
    }
    case K_UNDERLINE: {
        char key[32];
        bool sawY = false;
        b.ulWhen = UW_ALWAYS;
        if (!r.objectBegin()) return say(c.why, c.whyCap, "%s: block %d: bad underline", c.label, bi);
        while (r.nextKey(key, sizeof key)) {
            if (!strcmp(key, "y")) {
                long y;
                if (!r.integer(y) || y < -64 || y > 127) return say(c.why, c.whyCap, "%s: block %d: bad underline", c.label, bi);
                b.ulY = (int8_t)y;
                sawY = true;
            } else if (!strcmp(key, "x") || !strcmp(key, "w")) {
                long v;
                const bool isX = key[0] == 'x';
                if (!r.integer(v) || v < (isX ? 0 : 1) || v > (isX ? 255 : v2lim::PANEL_W)) return say(c.why, c.whyCap, "%s: block %d: bad underline", c.label, bi);
                if (isX) b.ulX = (uint8_t)v; else b.ulW = (uint16_t)v;
            } else if (!strcmp(key, "ink")) {
                if (!readColour(c, r, bi, b.ulInk)) return false;
            } else if (!strcmp(key, "when")) {
                static const char* const v[] = {"always", "on", "selected"};
                uint8_t o;
                if (!readChoice(c, r, bi, "when", v, 3, o)) return false;
                b.ulWhen = (UnderWhen)(UW_ALWAYS + o);
            } else {
                return say(c.why, c.whyCap, "%s: block %d: bad underline", c.label, bi);
            }
        }
        if (!r.ok()) return jsonFail(c.why, c.whyCap, c.path, r);
        if (!sawY) return say(c.why, c.whyCap, "%s: block %d: bad underline", c.label, bi);
        return true;
    }
    case K_FRAME: {
        char key[32];
        bool sawArt = false;
        if (!r.objectBegin()) return say(c.why, c.whyCap, "%s: block %d: bad frame", c.label, bi);
        while (r.nextKey(key, sizeof key)) {
            if (!strcmp(key, "art")) {
                if (!readArt(c, r, b.frame.art)) return false;
                sawArt = true;
            } else if (!strcmp(key, "slice")) {
                if (!r.arrayBegin()) return say(c.why, c.whyCap, "%s: block %d: bad frame", c.label, bi);
                int k2 = 0;
                while (r.nextItem()) {
                    long v;
                    if (k2 == 4 || !r.integer(v) || v < 0 || v > 255) return say(c.why, c.whyCap, "%s: block %d: bad frame", c.label, bi);
                    b.frame.slice[k2++] = (uint8_t)v;
                }
                if (!r.ok() || k2 != 4) return say(c.why, c.whyCap, "%s: block %d: bad frame", c.label, bi);
            } else {
                return say(c.why, c.whyCap, "%s: block %d: bad frame", c.label, bi);
            }
        }
        if (!r.ok()) return jsonFail(c.why, c.whyCap, c.path, r);
        if (!sawArt) return say(c.why, c.whyCap, "%s: block %d: bad frame", c.label, bi);
        return true;
    }
    case K_BLOCKS: {
        if (inGroup) return say(c.why, c.whyCap, "%s: group inside a group", c.label);
        if (!r.arrayBegin()) return jsonFail(c.why, c.whyCap, c.path, r);
        while (r.nextItem()) if (!parseBlock(c, r, n, true)) return false;
        return r.ok() || jsonFail(c.why, c.whyCap, c.path, r);
    }
    }
    return say(c.why, c.whyCap, "%s: unknown key", c.path);
}

bool room(Ctx& c, int n) {
    if (n >= v2lim::MAX_BLOCKS_PER_SCREEN) return say(c.why, c.whyCap, "%s: too many blocks", c.label);
    if (c.first + n >= c.cap) return say(c.why, c.whyCap, "too many blocks");
    return true;
}

// One block object (and, for a group, its children right after it) at blocks[c.first + n]; n grows.
bool parseBlock(Ctx& c, v2json::Reader& r, int& n, bool inGroup) {
    if (!room(c, n)) return false;
    const int bi = n, at = c.first + n;
    Block& b = c.out.blocks[at];
    memset(&b, 0, sizeof b);
    b.classic = C_N; b.group = -1; b.str = 0xFFFF; b.font = 0xFF; b.scale = 1; b.align = AL_CENTER; b.valign = VA_MIDDLE;
    b.art = 0xFF; b.frame.art = 0xFF; b.ink = Color{1, R_TEXT}; b.textY = 0xFF;
    ++n;
    char key[32], type[32] = "", cls[32] = "", include[32] = "";
    uint32_t seen = 0;
    if (!r.objectBegin()) return jsonFail(c.why, c.whyCap, c.path, r);
    while (r.nextKey(key, sizeof key)) {
        const int ki = pick(key, kKeys, kNKeys);
        if (ki < 0) return say(c.why, c.whyCap, "%s: unknown key \"%s\"", c.path, key);
        const uint32_t k = 1u << ki;
        if (seen & k) return say(c.why, c.whyCap, "%s: key \"%s\" twice", c.path, key);
        seen |= k;
        if (!blockKey(c, r, k, b, bi, n, type, sizeof type, cls, sizeof cls, include, sizeof include, inGroup)) return false;
    }
    if (!r.ok()) return jsonFail(c.why, c.whyCap, c.path, r);

    if (seen & K_INCLUDE) {
        if (seen != K_INCLUDE) return say(c.why, c.whyCap, "%s: unknown key \"include\"", c.path);
        if (c.isSet) return say(c.why, c.whyCap, "%s: a set cannot hold a classic block or an include", c.path);
        if (inGroup) return say(c.why, c.whyCap, "%s: unknown key \"include\"", c.path);
        int s = -1;
        for (int i = 0; i < c.out.nSets; ++i) if (!strcmp(c.out.sets[i], include)) s = i;
        if (s < 0) return say(c.why, c.whyCap, "unknown set \"%s\"", include);
        --n;                                       // the include entry itself is not a block
        const int base = c.first + n;
        for (int j = 0; j < c.setN[s]; ++j) {
            if (!room(c, n)) return false;
            Block cp = c.out.blocks[c.setFirst[s] + j];
            if (cp.group >= 0) cp.group = (int16_t)(base + cp.group);   // set blocks keep set-relative group indices
            c.out.blocks[c.first + n++] = cp;
        }
        return true;
    }
    if (!(seen & K_TYPE)) return say(c.why, c.whyCap, "%s: missing \"type\"", c.label);
    const int t = pick(type, kTypes, kNTypes);
    if (t < 0) return say(c.why, c.whyCap, "%s: unknown block type \"%s\"", c.label, type);
    b.type = (BlockType)t;
    if (inGroup && b.type == B_GROUP) return say(c.why, c.whyCap, "%s: group inside a group", c.label);
    if (const uint32_t bad = seen & ~kAllowed[t]) {
        for (int i = 0; i < kNKeys; ++i) if (bad & (1u << i)) return say(c.why, c.whyCap, "%s: unknown key \"%s\"", c.path, kKeys[i]);
    }
    if (!(seen & K_RECT)) return say(c.why, c.whyCap, "%s: block %d: bad rect", c.label, bi);
    if (b.type == B_CLASSIC) {
        if (c.isSet) return say(c.why, c.whyCap, "%s: a set cannot hold a classic block or an include", c.path);
        if (!(seen & K_SCREEN)) return say(c.why, c.whyCap, "%s: missing \"screen\"", c.label);
        Classic cl;
        if (!classicFrom(cls, cl)) return say(c.why, c.whyCap, "%s: unknown classic screen \"%s\"", c.label, cls);
        b.classic = cl;
        b.ink = Color{0, 0};
        const Rect16 rc = b.r;
        const bool full = rc.x == 0 && rc.y == 0 && rc.w == v2lim::PANEL_W && rc.h == v2lim::PANEL_H;
        const bool body = rc.x == 0 && rc.y == BODY_Y && rc.w == v2lim::PANEL_W && rc.h == BODY_H;
        if (!full && !body) return say(c.why, c.whyCap, "%s: a classic block must fill the screen or the body", c.label);
        return true;
    }
    if (b.type == B_TEXT && !(seen & K_TEXT)) return say(c.why, c.whyCap, "%s: block %d: missing \"text\"", c.label, bi);
    if (b.type == B_VALUE && !(seen & K_SOURCE)) return say(c.why, c.whyCap, "%s: block %d: missing \"source\"", c.label, bi);
    if (b.type == B_PICTURE && !(seen & K_ART)) return say(c.why, c.whyCap, "%s: block %d: missing \"art\"", c.label, bi);
    if ((seen & K_SCALE) && (seen & K_FIT)) return say(c.why, c.whyCap, "%s: block %d: bad fit", c.label, bi);
    if (b.type == B_VALUE) {
        if (!(seen & K_TEMPLATE) && !addString(c, "{}", b.str)) return false;
        static const uint16_t kTone[T_N] = {0, R_GREEN, R_AMBER, R_DIM, R_BRIGHT, R_RED};
        for (int i = T_GOOD; i < T_N; ++i) if (!b.tone[i].kind) b.tone[i] = Color{1, kTone[i]};
    }
    if (b.type == B_COUNT) {
        if (!(seen & K_SOURCE)) return say(c.why, c.whyCap, "%s: block %d: missing \"source\"", c.label, bi);
        if (b.source < v2data::S_WIFI || b.source > v2data::S_BLE) return say(c.why, c.whyCap, "%s: block %d: bad source", c.label, bi);
        const int k = b.source - v2data::S_WIFI;
        static const char* const kLabel[3] = {"WIFI", "5 GHZ", "BLE"};
        static const uint16_t kAccent[3] = {R_MAGENTA, R_ICE, R_GREEN};
        if (!(seen & K_LABEL) && !addString(c, kLabel[k], b.str)) return false;
        if (!(seen & K_ACCENT)) b.accent = Color{1, kAccent[k]};
    }
    if (b.type == B_RADAR) {
        if (b.r.w != b.r.h || b.r.w < v2lim::MIN_RADAR_BOX || b.r.w > v2lim::MAX_RADAR_BOX)
            return say(c.why, c.whyCap, "%s: block %d: radar must be square, %d to %d px", c.label, bi, v2lim::MIN_RADAR_BOX, v2lim::MAX_RADAR_BOX);
    } else if (b.type >= B_COUNT) {
        const MinSize m = kScanMin[b.type - B_COUNT];
        if (b.r.w < m.w || b.r.h < m.h) return say(c.why, c.whyCap, "%s: block %d: too small", c.label, bi);
    }
    const int minSide = b.type == B_GROUP ? 1 : b.type == B_PICTURE ? 1 : v2lim::MIN_BLOCK;   // picture: its art's size (assets)
    if (b.r.w < minSide || b.r.h < minSide) return say(c.why, c.whyCap, "%s: block %d: too small", c.label, bi);
    // Stage 2 minor folded in (plan decision 15): text_y and the underline's x,w must fit the block (the 5x7's line).
    if (b.textY != 0xFF && b.textY + Font5x7H * (b.fit ? b.fit : b.scale) > b.r.h)
        return say(c.why, c.whyCap, "%s: block %d: text_y outside the block", c.label, bi);
    if (b.ulW && b.ulX + b.ulW > b.r.w) return say(c.why, c.whyCap, "%s: block %d: underline outside the block", c.label, bi);
    if (b.type == B_GROUP) {                       // children: relative -> absolute, and inside the group
        for (int k = bi + 1; k < n; ++k) {
            Block& ch = c.out.blocks[c.first + k];
            if (ch.r.x + ch.r.w > b.r.w || ch.r.y + ch.r.h > b.r.h) return say(c.why, c.whyCap, "%s: block %d: outside its group", c.label, k);
            ch.r.x = (int16_t)(ch.r.x + b.r.x);
            ch.r.y = (int16_t)(ch.r.y + b.r.y);
            ch.group = (int16_t)at;
        }
    }
    return true;
}

bool overlaps(const Rect16& a, const Rect16& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

// One screen or set file: {"bg"?: colour, "engine"?: "scan", "blocks": [...]} into blocks[c.first ...]; n = how many.
// bg and engine: screens only (null for a set).
bool blockFile(Ctx& c, const char* text, size_t len, int& n, Color* bg, uint8_t* engine) {
    v2json::Reader r(text, len);
    char key[32];
    bool sawBlocks = false, sawBg = false, sawEngine = false;
    n = 0;
    if (!r.objectBegin()) return jsonFail(c.why, c.whyCap, c.path, r);
    while (r.nextKey(key, sizeof key)) {
        const bool isBg = bg && !strcmp(key, "bg"), isEngine = engine && !strcmp(key, "engine");
        if (strcmp(key, "blocks") && !isBg && !isEngine) return say(c.why, c.whyCap, "%s: unknown key \"%s\"", c.path, key);
        bool& seen = isBg ? sawBg : isEngine ? sawEngine : sawBlocks;
        if (seen) return say(c.why, c.whyCap, "%s: key \"%s\" twice", c.path, key);
        seen = true;
        if (isEngine) {
            char v[16];
            if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
            if (strcmp(v, "scan")) return say(c.why, c.whyCap, "%s: bad engine \"%s\"", c.label, v);
            *engine = C_SCAN;
            continue;
        }
        if (isBg) {
            char v[16];
            if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
            if (!colourFrom(v, *bg)) return say(c.why, c.whyCap, "%s: bad colour \"%s\"", c.label, v);
            continue;
        }
        if (!r.arrayBegin()) return jsonFail(c.why, c.whyCap, c.path, r);
        while (r.nextItem()) if (!parseBlock(c, r, n, false)) return false;
        if (!r.ok()) return jsonFail(c.why, c.whyCap, c.path, r);
    }
    if (!r.ok() || !r.end()) return jsonFail(c.why, c.whyCap, c.path, r);
    if (!sawBlocks || n == 0) return say(c.why, c.whyCap, "%s: no blocks", c.label);
    return true;
}

// The tap rules of one loaded screen (plan decision 8), run after every screen is read.
bool tapRules(const Theme& t, int s, char* why, size_t whyCap) {
    const Screen& sc = t.screens[s];
    int taps = 0, holds = 0;
    for (int i = 0; i < sc.n; ++i) {
        const Block& b = t.blocks[sc.first + i];
        const bool tap = b.tap.kind || b.hold.kind;
        if (b.type == B_BUTTON && !b.tap.kind) return say(why, whyCap, "screen \"%s\": a button needs on_tap", sc.id);
        if (tap && (b.r.w < v2lim::MIN_TAP || b.r.h < v2lim::MIN_TAP)) return say(why, whyCap, "screen \"%s\": block %d: taps need 44x44", sc.id, i);
        const Action both[2] = {b.tap, b.hold};
        for (const Action& a : both) {
            const int to = v2nav::target(t, s, a);
            if (a.kind == v2nav::ACT_GO && to >= 0 && t.classicBlock(to) >= 0 && t.blocks[t.classicBlock(to)].classic == C_DETAIL)
                return say(why, whyCap, "screen \"%s\": block %d: go:detail needs a row (stage 4)", sc.id, i);
        }
        if (tap && b.group >= 0) {
            const Block& g = t.blocks[b.group];
            if (g.tap.kind || g.hold.kind) return say(why, whyCap, "screen \"%s\": a group with on_tap cannot hold taps", sc.id);
        }
        taps += tap;
        holds += b.hold.kind != 0;
    }
    if (holds > 1) return say(why, whyCap, "screen \"%s\": more than one on_hold", sc.id);
    const int cb = t.classicBlock(s);
    if (taps > v2lim::MAX_TAPS - (cb >= 0 ? v2nav::kBodyHits[t.blocks[cb].classic] : 0)) return say(why, whyCap, "screen \"%s\": too many taps", sc.id);
    return true;
}

// The classic rules of one loaded screen: first, alone in its rect, each classic screen once (an engine
// screen counts as its classic's wrapper and holds no classic block).
bool classicRules(Ctx& c, const Screen& sc, bool (&used)[C_N]) {
    const Block* b = c.out.blocks + sc.first;
    for (int i = 0; i < sc.n; ++i) {
        if (b[i].type == B_CLASSIC && sc.engine < C_N) return say(c.why, c.whyCap, "%s: an engine screen cannot hold a classic block", c.label);
        if (b[i].type == B_CLASSIC && i) return say(c.why, c.whyCap, "%s: a classic block must be first", c.label);
    }
    if (sc.engine < C_N || b[0].type == B_CLASSIC) {
        const Classic w = sc.engine < C_N ? (Classic)sc.engine : b[0].classic;
        if (used[w] && w == C_SCAN && (sc.engine < C_N || c.engineScan)) return say(c.why, c.whyCap, "scan is wrapped twice");
        if (sc.engine < C_N) { used[w] = true; c.engineScan = true; }
    }
    if (b[0].type != B_CLASSIC) return true;
    for (int i = 1; i < sc.n; ++i)
        if (overlaps(b[i].r, b[0].r)) return say(c.why, c.whyCap, "%s: block %d overlaps the classic block", c.label, i);
    if (used[b[0].classic]) return say(c.why, c.whyCap, "classic screen \"%s\" used twice", kClassic[b[0].classic]);
    used[b[0].classic] = true;
    return true;
}

}  // namespace

const char* classicName(Classic c) { return c < C_N ? kClassic[c] : ""; }

bool classicFrom(const char* name, Classic& out) {
    for (int i = 0; i < C_N; ++i) if (!strcmp(name, kClassic[i])) { out = (Classic)i; return true; }
    return false;
}

int Theme::screenFor(Classic c) const {
    for (int i = 0; i < nScreens; ++i) if (wraps(i) == (int)c) return i;
    return -1;
}

bool colourFrom(const char* s, Color& out) {
    if (s[0] == '#') {
        if (strlen(s) != 7) return false;
        unsigned v = 0;
        for (int i = 1; i < 7; ++i) {
            const char ch = s[i];
            const int d = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1;
            if (d < 0) return false;
            v = v << 4 | (unsigned)d;
        }
        const unsigned r = v >> 16 & 0xFF, g = v >> 8 & 0xFF, b = v & 0xFF;
        out = Color{2, (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3)};
        return true;
    }
    const int k = pick(s, kRoles, 20);
    if (k < 0) return false;
    out = Color{1, (uint16_t)k};
    return true;
}

namespace {

// A manifest list of file names ("art", "fonts") into names[]; ext ".art"/".fnt".
bool fileList(v2json::Reader& r, char (*names)[v2lim::MAX_FILE + 1], uint8_t& count, int max, const char* ext, const char* kind,
              const char* tooMany, char* why, size_t whyCap) {
    if (!r.arrayBegin()) return jsonFail(why, whyCap, "theme.json", r);
    while (r.nextItem()) {
        char v[32];
        if (!r.str(v, sizeof v)) return jsonFail(why, whyCap, "theme.json", r);
        if (!fileNameOk(v, ext)) return say(why, whyCap, "bad %s file \"%s\"", kind, v);
        for (int i = 0; i < count; ++i) if (!strcmp(names[i], v)) return say(why, whyCap, "%s \"%s\" listed twice", kind, v);
        if (count >= max) return say(why, whyCap, "%s", tooMany);
        snprintf(names[count++], v2lim::MAX_FILE + 1, "%.23s", v);   // fileNameOk: <= MAX_FILE
    }
    return r.ok() || jsonFail(why, whyCap, "theme.json", r);
}

}  // namespace

bool load(const Source& src, Theme& out, char* scratch, size_t scratchCap, char* why, size_t whyCap) {
    memset(&out, 0, sizeof out);
    if (why && whyCap) why[0] = 0;
    if (!scratch || scratchCap < v2lim::MAX_SCREEN_FILE || scratchCap < v2lim::MAX_SET_FILE) return say(why, whyCap, "loader scratch too small");

    // --- manifest ---
    long n = 0;
    if (!readFile(src, "theme.json", scratch, v2lim::MAX_MANIFEST, n, why, whyCap)) return false;
    v2json::Reader r(scratch, (size_t)n);
    char key[32], start[32] = "", board[32] = "", name[32] = "", author[32] = "", menu[32] = "";
    long format = 0;
    bool sawFormat = false, sawBoard = false, sawName = false, sawAuthor = false, sawStart = false, sawScreens = false;
    bool sawSets = false, sawMenu = false, sawArt = false, sawFonts = false;
    if (!r.objectBegin()) return jsonFail(why, whyCap, "theme.json", r);
    while (r.nextKey(key, sizeof key)) {
        bool* seen = !strcmp(key, "format") ? &sawFormat : !strcmp(key, "board") ? &sawBoard
                   : !strcmp(key, "name") ? &sawName : !strcmp(key, "author") ? &sawAuthor
                   : !strcmp(key, "start") ? &sawStart : !strcmp(key, "screens") ? &sawScreens
                   : !strcmp(key, "sets") ? &sawSets : !strcmp(key, "menu") ? &sawMenu
                   : !strcmp(key, "art") ? &sawArt : !strcmp(key, "fonts") ? &sawFonts : nullptr;
        if (!seen) return say(why, whyCap, "unknown key \"%s\"", key);
        if (*seen) return say(why, whyCap, "key \"%s\" twice", key);
        *seen = true;
        bool ok = true;
        if (seen == &sawFormat) {
            ok = r.integer(format);
        } else if (seen == &sawBoard) {
            ok = r.str(board, sizeof board);
        } else if (seen == &sawName) {
            ok = r.str(name, sizeof name);
        } else if (seen == &sawAuthor) {
            ok = r.str(author, sizeof author);
        } else if (seen == &sawStart) {
            ok = r.str(start, sizeof start);
        } else if (seen == &sawMenu) {
            ok = r.str(menu, sizeof menu);
        } else if (seen == &sawArt) {
            if (!fileList(r, out.art, out.nArt, v2lim::MAX_ART_FILES, ".art", "art", "too many art files", why, whyCap)) return false;
        } else if (seen == &sawFonts) {
            if (!fileList(r, out.fonts, out.nFonts, v2lim::MAX_FONT_FILES, ".fnt", "font", "too many fonts", why, whyCap)) return false;
        } else if (seen == &sawSets) {
            if (!r.arrayBegin()) return jsonFail(why, whyCap, "theme.json", r);
            while (r.nextItem()) {
                char id[32];
                if (!r.str(id, sizeof id)) return jsonFail(why, whyCap, "theme.json", r);
                if (!idOk(id)) return say(why, whyCap, "bad set id \"%s\"", id);
                for (int i = 0; i < out.nSets; ++i)
                    if (!strcmp(out.sets[i], id)) return say(why, whyCap, "set \"%s\" listed twice", id);
                if (out.nSets >= v2lim::MAX_SETS) return say(why, whyCap, "too many sets");
                snprintf(out.sets[out.nSets++], sizeof out.sets[0], "%.15s", id);   // idOk: <= MAX_ID
            }
            ok = r.ok();
        } else {
            if (!r.arrayBegin()) return jsonFail(why, whyCap, "theme.json", r);
            while (r.nextItem()) {
                char id[32];
                if (!r.str(id, sizeof id)) return jsonFail(why, whyCap, "theme.json", r);
                if (!idOk(id)) return say(why, whyCap, "bad screen id \"%s\"", id);
                for (int i = 0; i < out.nScreens; ++i)
                    if (!strcmp(out.screens[i].id, id)) return say(why, whyCap, "screen \"%s\" listed twice", id);
                if (out.nScreens >= v2lim::MAX_SCREENS) return say(why, whyCap, "too many screens");
                snprintf(out.screens[out.nScreens++].id, sizeof out.screens[0].id, "%.15s", id);   // idOk: <= MAX_ID
            }
            ok = r.ok();
        }
        if (!ok) return jsonFail(why, whyCap, "theme.json", r);
    }
    if (!r.ok() || !r.end()) return jsonFail(why, whyCap, "theme.json", r);
    if (!sawFormat || format != 2) return say(why, whyCap, "format must be 2");
    if (!sawBoard || strcmp(board, "waveshare35")) return say(why, whyCap, "board must be waveshare35");
    if (!sawName) return say(why, whyCap, "missing \"name\"");
    if (!sawStart) return say(why, whyCap, "missing \"start\"");
    if (!sawScreens) return say(why, whyCap, "missing \"screens\"");
    if (!nameOk(name)) return say(why, whyCap, "bad name");
    if (sawAuthor && !authorOk(author)) return say(why, whyCap, "bad author");
    int st = -1, mn = -1;
    for (int i = 0; i < out.nScreens; ++i) {
        if (!strcmp(out.screens[i].id, start)) st = i;
        if (sawMenu && !strcmp(out.screens[i].id, menu)) mn = i;
    }
    if (st < 0) return say(why, whyCap, "start screen \"%s\" not listed", start);
    if (sawMenu && mn < 0) return say(why, whyCap, "menu screen \"%s\" not listed", menu);
    snprintf(out.name, sizeof out.name, "%.20s", name);          // nameOk: <= MAX_NAME
    snprintf(out.author, sizeof out.author, "%.24s", author);    // authorOk: <= MAX_AUTHOR
    out.start = (uint8_t)st;

    // --- set files, in manifest order: parsed to blocks[0..), then moved to the top of blocks[] ---
    Ctx c{out, "", "", true, 0, v2lim::MAX_BLOCKS, {}, {}, why, whyCap, {}};
    for (int i = 0; i < out.nScreens; ++i) c.ids[i] = out.screens[i].id;
    int setTotal = 0;
    for (int i = 0; i < out.nSets; ++i) {
        char path[48];
        snprintf(path, sizeof path, "sets/%s.json", out.sets[i]);
        if (!readFile(src, path, scratch, v2lim::MAX_SET_FILE, n, why, whyCap)) return false;
        c.path = path;
        snprintf(c.label, sizeof c.label, "set \"%.15s\"", out.sets[i]);
        c.first = setTotal;
        int k = 0;
        if (!blockFile(c, scratch, (size_t)n, k, nullptr, nullptr)) return false;
        c.setFirst[i] = setTotal;
        c.setN[i] = k;
        setTotal += k;
    }
    if (setTotal) {
        const int top = v2lim::MAX_BLOCKS - setTotal;
        memmove(out.blocks + top, out.blocks, (size_t)setTotal * sizeof out.blocks[0]);
        for (int i = 0; i < out.nSets; ++i) {
            for (int j = 0; j < c.setN[i]; ++j) {       // a set's group indices become set-relative
                Block& b = out.blocks[top + c.setFirst[i] + j];
                if (b.group >= 0) b.group = (int16_t)(b.group - c.setFirst[i]);
            }
            c.setFirst[i] += top;
        }
        memset(out.blocks, 0, (size_t)setTotal * sizeof out.blocks[0]);
        c.cap = top;
    }

    // --- screen files ---
    bool used[C_N] = {};
    c.isSet = false;
    for (int i = 0; i < out.nScreens; ++i) {
        Screen& sc = out.screens[i];
        char path[48];
        snprintf(path, sizeof path, "screens/%s.json", sc.id);
        if (!readFile(src, path, scratch, v2lim::MAX_SCREEN_FILE, n, why, whyCap)) return false;
        c.path = path;
        snprintf(c.label, sizeof c.label, "screen \"%.15s\"", sc.id);
        c.first = out.nBlocks;
        sc.bg = Color{1, 0};                           // void
        sc.engine = C_N;
        int k = 0;
        if (!blockFile(c, scratch, (size_t)n, k, &sc.bg, &sc.engine)) return false;
        sc.first = out.nBlocks;
        sc.n = (uint8_t)k;
        out.nBlocks = (uint16_t)(out.nBlocks + k);
        if (!classicRules(c, sc, used) || !scanRules(c, sc)) return false;
    }
    if (setTotal) memset(out.blocks + c.cap, 0, (size_t)setTotal * sizeof out.blocks[0]);
    for (int k = 0; k < C_N; ++k)
        if (!used[k]) return say(why, whyCap, "classic screen \"%s\" missing", kClassic[k]);
    out.menu = (uint8_t)(sawMenu ? mn : out.screenFor(C_MENU));
    // --- navigation: tap rules per screen in manifest order, then reachability ---
    for (int i = 0; i < out.nScreens; ++i) if (!tapRules(out, i, why, whyCap)) return false;
    const int lost = v2nav::unreachable(out);
    if (lost >= 0) return say(why, whyCap, "screen \"%s\" cannot be reached from \"%s\"", out.screens[lost].id, out.screens[out.start].id);
    return true;
}

int formatOf(const char* json, size_t n) {
    v2json::Reader r(json, n);
    char key[32];
    if (!r.objectBegin()) return 0;
    while (r.nextKey(key, sizeof key)) {
        if (!strcmp(key, "format")) {
            long v = 0;
            return r.integer(v) ? (int)v : 0;
        }
        if (!r.skip()) return 0;
    }
    return 0;
}

}  // namespace v2theme
