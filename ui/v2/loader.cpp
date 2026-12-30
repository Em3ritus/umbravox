// loader.cpp -- format-2 theme loader. See theme.h and docs/v2/format.md.
//
// Order: the manifest is read and fully validated before any screen file is
// read; screen files are read in manifest order into the one scratch buffer;
// the whole-set rule (every engine screen exactly once) is checked last.
#include "em3.h"
#include "theme.h"
#include "json.h"
#include "data.h"
#include "nav.h"
#include "../layout_engine.h"   // uieng::builtinChrome: the map block's body bound (stage 5)
#include "../scan_render.h"     // scanr::Rite and scanr::alertWordsMin (ui/scan_alert.h): the alert block (2.0 alerts)
#include "../alert_fx.h"        // alertfx::fxFrom: an alert block's "in" and "out" (2.0 alerts, layer 2)
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace v2theme {

namespace {

static_assert(v2lim::MAX_ID == 15 && v2lim::MAX_NAME == 20 && v2lim::MAX_AUTHOR == 24 && v2lim::MAX_FILE == 23,
              "the %.Ns precisions below");
constexpr int Font5x7H = 7;                // the built-in font's line (ui/font5x7.h); text_y is checked against it

const char* const kKinds[C_N] = {"scan", "domain", "codex", "menu", "mesh", "omens",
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

// Draft mode: the line say() just wrote into why becomes the next problem (when the list is full, more is set).
void note(Draft& d, const char* why, const char* file, int screen, int item, int child, const char* key) {
    if (d.n >= kMaxProblems) { d.more = true; return; }
    Problem& p = d.p[d.n++];
    snprintf(p.file, sizeof p.file, "%s", file);
    p.screen = (int8_t)screen;
    p.item = (int16_t)item;
    p.child = (int16_t)child;
    snprintf(p.key, sizeof p.key, "%s", key);
    snprintf(p.reason, sizeof p.reason, "%s", why);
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

enum Key : uint64_t {
    K_TYPE = 1ull << 0, K_RECT = 1ull << 1, K_SCREEN = 1ull << 2, K_BG = 1ull << 3, K_FRAME = 1ull << 4, K_ON_TAP = 1ull << 5,
    K_ON_HOLD = 1ull << 6, K_TEXT = 1ull << 7, K_INK = 1ull << 8, K_FONT = 1ull << 9, K_SCALE = 1ull << 10, K_FIT = 1ull << 11,
    K_ALIGN = 1ull << 12, K_VALIGN = 1ull << 13, K_UNDERLINE = 1ull << 14, K_SOURCE = 1ull << 15, K_TEMPLATE = 1ull << 16,
    K_TONES = 1ull << 17, K_SHOW = 1ull << 18, K_ART = 1ull << 19, K_LABEL = 1ull << 20, K_ICON = 1ull << 21,
    K_PRESSED = 1ull << 22, K_SELECTED = 1ull << 23, K_BLOCKS = 1ull << 24, K_INCLUDE = 1ull << 25, K_TEXT_Y = 1ull << 26,
    K_ACCENT = 1ull << 27,
    // stage 4
    K_ROW_H = 1ull << 28, K_ROWS = 1ull << 29, K_EMPTY_Y = 1ull << 30, K_EDGE = 1ull << 31, K_DISABLED = 1ull << 32, K_TEXT_X = 1ull << 33,
    // stage 4b
    K_WHEN = 1ull << 34, K_LINE_H = 1ull << 35, K_LINES = 1ull << 36, K_EMPTY_Y2 = 1ull << 37, K_INK2 = 1ull << 38, K_SCROLLBAR = 1ull << 39,
    // stage 5
    K_INKS = 1ull << 40,
    // stage 6a
    K_CLIP = 1ull << 41,
    // 2.0 alerts
    K_RITE = 1ull << 42,
    // 2.0 alerts, layer 2
    K_VIDEO = 1ull << 43, K_IN = 1ull << 44, K_OUT = 1ull << 45, K_IN_MS = 1ull << 46, K_OUT_MS = 1ull << 47, K_WORDS = 1ull << 48,
    // EM3RITUS
    K_PART = 1ull << 49,
};
const char* const kKeys[] = {"type", "rect", "screen", "bg", "frame", "on_tap", "on_hold", "text", "ink", "font", "scale",
                             "fit", "align", "valign", "underline", "source", "template", "tones", "show", "art", "label",
                             "icon", "pressed", "selected", "blocks", "include", "text_y", "accent",
                             "row_h", "rows", "empty_y", "edge", "disabled", "text_x",
                             "when", "line_h", "lines", "empty_y2", "ink2", "scrollbar",
                             "inks", "clip", "rite",
                             "video", "in", "out", "in_ms", "out_ms", "words", "part"};
constexpr int kNKeys = sizeof kKeys / sizeof kKeys[0];
static_assert(kNKeys <= 64, "one bit per key");
constexpr uint64_t COMMON = K_TYPE | K_RECT | K_BG | K_FRAME | K_ON_TAP | K_ON_HOLD | K_WHEN;
constexpr uint64_t TEXTF = K_INK | K_FONT | K_SCALE | K_FIT | K_ALIGN | K_VALIGN | K_UNDERLINE | K_TEXT_Y | K_TEXT_X;
const char* const kTypes[] = {nullptr, "text", "value", "picture", "button", "group",   // BlockType order (B_NONE: no name, never picked)
                               "count", "badge", "channel", "radar", "spectrum", "list", "para", "map", "chart", "touchpad", "alert", "seal", "em3"};
constexpr int kNTypes = sizeof kTypes / sizeof kTypes[0];
const uint64_t kAllowed[] = {0, COMMON | TEXTF | K_TEXT | K_EDGE,   // B_NONE: nothing
                             COMMON | TEXTF | K_SOURCE | K_TEMPLATE | K_TONES | K_SHOW | K_CLIP, COMMON | K_ART,
                             COMMON | TEXTF | K_LABEL | K_ICON | K_PRESSED | K_SELECTED | K_EDGE | K_DISABLED, COMMON | K_BLOCKS,
                             COMMON | K_SOURCE | K_LABEL | K_ACCENT, COMMON, COMMON, COMMON, COMMON,
                             COMMON | K_SOURCE | K_INK | K_FONT | K_ROW_H | K_ROWS | K_EMPTY_Y | K_EMPTY_Y2 | K_INK2 | K_SCROLLBAR,
                             K_TYPE | K_RECT | K_BG | K_FRAME | K_WHEN | K_SOURCE | K_INK | K_FONT | K_SCALE | K_FIT | K_TEXT_X | K_LINE_H | K_LINES | K_ALIGN,
                             K_TYPE | K_RECT | K_INKS,    // map (plan decision 9): its rect and its inks only
                             K_TYPE | K_RECT | K_WHEN | K_INKS,    // chart (stage 6a, plan decision 4): likewise, and a mode (Detail hides it on the clients page)
                             K_TYPE | K_RECT | K_WHEN | K_INKS,    // touchpad (stage 6b, plan Names): as the chart
                             K_TYPE | K_RECT | K_WHEN | K_RITE | K_CLIP | K_FONT |   // alert (2.0 alerts): no colour keys, no taps (the firmware dismisses); a font for the seance
                                 K_VIDEO | K_IN | K_OUT | K_IN_MS | K_OUT_MS | K_WORDS,   // ... layer 2: a video, its transitions, its words
                             K_TYPE | K_RECT | K_WHEN | K_INKS,    // seal (GRIMOIRE): as the chart; no colour keys but its inks, no taps
                             K_TYPE | K_RECT | K_WHEN | K_PART};   // em3 (EM3RITUS): which part; it brings its own colours and touch areas
static_assert(sizeof kAllowed / sizeof kAllowed[0] == kNTypes && kNTypes == B_EM3 + 1, "one key set per block type");
// An alert's "rite" names, in scanr::Rite order (the Block holds the value; theme.h does not include scan_alert.h, ruling R1).
const char* const kRites[] = {"supernova", "vortex", "comet", "lockon", "ward", "summon", "seance", "sigil"};
static_assert(scanr::RITE_SUPERNOVA == 0 && scanr::RITE_VORTEX == 1 && scanr::RITE_COMET == 2 && scanr::RITE_LOCKON == 3 &&
              scanr::RITE_WARD == 4 && scanr::RITE_SUMMON == 5 && scanr::RITE_SEANCE == 6 && scanr::RITE_SIGIL == 7 && sizeof kRites / sizeof kRites[0] == 8, "kRites is scanr::Rite's order");
static_assert(kRiteTheme > scanr::RITE_SIGIL, "kRiteTheme is no rite");
static_assert(v2data::M_SCAN_ALERT_MED == v2data::M_SCAN_ALERT_LOW + 1 && v2data::M_SCAN_ALERT_HIGH == v2data::M_SCAN_ALERT_LOW + 2,
              "alert levels 0..2 are M_SCAN_ALERT_LOW + level");
const char* const kAlertLevel[3] = {"LOW", "MED", "HIGH"};
// Scan's parts (stage 3, plan decision 5): the smallest w x h each draws in (the radar: square, MIN..MAX_RADAR_BOX).
struct MinSize { uint8_t w, h; };
constexpr MinSize kScanMin[5] = {{48, 44}, {24, 24}, {100, 24}, {v2lim::MIN_RADAR_BOX, v2lim::MIN_RADAR_BOX}, {42, 22}};

const char* const kRoles[20] = {"void", "panel", "grid", "edge", "edgeLit", "dim", "text", "bright",   // = themepack::ROLE_KEYS
                                "witch", "witchHi", "bone", "sweep", "sweepHi", "live", "liveHi",       // (sim/test_v2_loader
                                "magenta", "ice", "green", "amber", "red"};                            //  checks they match)
enum : uint16_t { R_VOID = 0, R_PANEL = 1, R_GRID = 2, R_EDGE = 3, R_EDGELIT = 4, R_DIM = 5, R_TEXT = 6, R_BRIGHT = 7, R_WITCH = 8, R_WITCHHI = 9,
                  R_BONE = 10, R_SWEEP = 11, R_LIVEHI = 14, R_MAGENTA = 15, R_ICE = 16, R_GREEN = 17, R_AMBER = 18, R_RED = 19 };

int pick(const char* s, const char* const* names, int n) {
    for (int i = 0; i < n; ++i) if (names[i] && !strcmp(s, names[i])) return i;   // a null name (kTypes' B_NONE) never matches
    return -1;
}

bool fileNameOk(const char* s, const char* ext) {     // ^[a-z0-9_-]{1,19}\.(art|fnt|vid)$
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
    char cellField[v2lim::MAX_ROW_CELLS][3][16];   // the list being parsed: its cells' field, when and before names
    uint8_t cellRowColour[v2lim::MAX_ROW_CELLS];   // ... and the row-colour words each names (bit 0 "band", bit 1 "conf")
    uint16_t inks = 0;                             // the block being parsed: the "inks" names it gave (bit i: panel, edge, grid, ring, text, dim,
                                                   // cross, dot, then a seal's ground, bone, ember, blood, ash, violet)
    Color padInk[2] = {};                          // ... and its cross and dot (a touchpad's only; the map's inks hold the other six)
    bool clipPic = false;                          // the block being parsed: its "clip" was a string (an alert's picture, named in clipArt;
    char clipArt[32] = {};                         // parseBlock resolves it once the type is known: a value's clip is a number)
    char video[32] = {};                           // the block being parsed: layer 2 (2.0 alerts) "video", "in"/"out" (alertfx::Fx) and
    uint8_t fxIn = 0, fxOut = 0;                   // "in_ms"/"out_ms"; parseBlock moves them into a Theme::alertX slot
    uint16_t inMs = 0, outMs = 0;
    uint8_t wordsGot = 0;                          // ... its "words": the lines given (bit AW_*) and each one's rect, font and plate
    AlertLine wline[AW_N] = {};
#if UV2_DRAFT
    Draft* d = nullptr;                            // draft mode only (loadDraft); nullptr for load(). Draft-only state lives in
                                                   // d->w, not here, so load()'s stack grows by this pointer only
#else
    static constexpr Draft* d = nullptr;           // firmware: no draft mode, so every `if (c.d)` folds away
#endif
};

// A problem caught in a set or screen file: false for load() (it stops); in draft mode, recorded and true (carry on).
bool caught(Ctx& c, int item, int child, const char* key) {
    if (!c.d) return false;
    note(*c.d, c.why, c.path, c.d->w.screen, item, child, key);
    return true;
}
const char* const kRowColour[2] = {"band", "conf"};

// Scan's parts and the engine sources only on their engine screen; one radar and one list per screen (stage 3, plan
// decisions 5, 11; stage 4, plan decisions 8, 16). Stage 5 (plan decision 9): one map, on the domain screen only. Stage 6a
// (plan decisions 3, 4): one chart, on the detail screen only; the "band" ink on the detail screen only. Stage 6b (plan
// Names): one touchpad, on the aspect screen only.
bool overlaps(const Rect16& a, const Rect16& b);
// Whether theme block bi shows while the alert is up at level 0..2 (LOW, MED, HIGH): every "when" on its way (the block, then
// its group) holds with scan.alert and scan.alert.<level> on and every other mode off.
bool alertShownAt(const Theme& t, int bi, int level) {
    for (int k = bi; k >= 0; k = t.blocks[k].group) {
        const Block& b = t.blocks[k];
        if (b.mode == v2data::M_NONE) continue;
        const bool on = b.mode == v2data::M_SCAN_ALERT || b.mode == v2data::M_SCAN_ALERT_LOW + level;
        if (on == b.modeNot) return false;
    }
    return true;
}
// One block's engine rules (i: screen-relative). engineRules: every block in order, then the totals, then the alert coverage.
bool engineBlock(Ctx& c, const Screen& sc, int i) {
    const Block& b = c.out.blocks[sc.first + i];
    const v2data::Src src = (v2data::Src)b.source;
    const bool part = b.type >= B_COUNT && b.type <= B_SPECTRUM;
    if ((part || b.type == B_ALERT || b.type == B_SEAL) && sc.engine != C_SCAN) return say(c.why, c.whyCap, "%s: block %d: %s needs the scan screen", c.label, i, kTypes[b.type]);
    if (b.type == B_EM3) {   // EM3RITUS: each part on its screen, at its own place; the daemon brings the frame
        static const ScreenKind kNeeds[v2em3::PT_N] = {C_SCAN, C_N, C_MESH, C_DETAIL, C_DOMAIN};
        const ScreenKind need = kNeeds[b.part];
        if (need < C_N && sc.engine != need) return say(c.why, c.whyCap, "%s: block %d: em3 %s needs the %s screen", c.label, i, v2em3::kParts[b.part], kKinds[need]);
        const uieng::Rect at = v2em3::partRect((v2em3::Part)b.part);
        if (b.r.x != at.x || b.r.y != at.y || b.r.w != at.w || b.r.h != at.h)
            return say(c.why, c.whyCap, "%s: block %d: em3 %s must be at %d, %d, %d x %d", c.label, i, v2em3::kParts[b.part], at.x, at.y, at.w, at.h);
        for (int j = 0; j < i; ++j) {
            const Block& a = c.out.blocks[sc.first + j];
            if (a.type != B_EM3) continue;
            if (a.part == b.part) return say(c.why, c.whyCap, "%s: more than one em3 %s", c.label, v2em3::kParts[b.part]);
            if (a.part + b.part == v2em3::PT_SCAN + v2em3::PT_FRAME) return say(c.why, c.whyCap, "%s: block %d: em3 frame is part of em3 scan", c.label, i);
        }
    }
    if (b.type == B_ALERT && b.rite == scanr::RITE_SIGIL && alertShownAt(c.out, sc.first + i, 2) &&
        (b.r.x || b.r.y || b.r.w != v2lim::PANEL_W || b.r.h != v2lim::PANEL_H))
        return say(c.why, c.whyCap, "%s: block %d: alert: the sigil rite at HIGH needs the whole screen", c.label, i);
    if (b.type == B_MAP && sc.engine != C_DOMAIN) return say(c.why, c.whyCap, "%s: block %d: map needs the domain screen", c.label, i);
    if (b.type == B_CHART && sc.engine != C_DETAIL) return say(c.why, c.whyCap, "%s: block %d: chart needs the detail screen", c.label, i);
    if (b.type == B_TOUCHPAD && sc.engine != C_ASPECT) return say(c.why, c.whyCap, "%s: block %d: touchpad needs the aspect screen", c.label, i);
    if (b.type == B_MAP || b.type == B_CHART || b.type == B_TOUCHPAD) {   // final review item 5: inside the body (absolute: group children are placed by now), not only its size
        const uieng::Rect bd = uieng::builtinChrome(v2lim::PANEL_W, v2lim::PANEL_H).body;
        if (b.r.x < bd.x || b.r.y < bd.y || b.r.x + b.r.w > bd.x + bd.w || b.r.y + b.r.h > bd.y + bd.h)
            return say(c.why, c.whyCap, "%s: block %d: %s must sit inside the body (%d, %d, %d x %d)", c.label, i, kTypes[b.type], bd.x, bd.y, bd.w, bd.h);
    }
    if (b.ink.kind == 5 && sc.engine != C_DETAIL) return say(c.why, c.whyCap, "%s: block %d: ink \"band\" needs the detail screen", c.label, i);
    const bool reads = b.type == B_VALUE || b.type == B_COUNT || b.type == B_LIST || b.type == B_PARA;
    if (reads && v2data::engineOf(src) < C_N && v2data::engineOf(src) != sc.engine)
        return say(c.why, c.whyCap, "%s: block %d: %s needs the %s screen", c.label, i, v2data::srcName(src), kKinds[v2data::engineOf(src)]);
    if (b.type == B_VALUE && (v2data::listSrc(src) || v2data::paraSrc(src))) return say(c.why, c.whyCap, "%s: block %d: bad source", c.label, i);
    // stage 4b (plan decisions 1, 8): a mode and Omens'/Files' actions only on their engine screen
    if (b.mode != v2data::M_NONE && v2data::engineOf((v2data::Mode)b.mode) != sc.engine)
        return say(c.why, c.whyCap, "%s: block %d: %s needs the %s screen", c.label, i, v2data::modeName((v2data::Mode)b.mode),
                   kKinds[v2data::engineOf((v2data::Mode)b.mode)]);
    const Action acts[2] = {b.tap, b.hold};
    for (const Action& a : acts) {
        const ScreenKind need = v2nav::actionEngine(a.kind);
        if (need < C_N && need != sc.engine)
            return say(c.why, c.whyCap, "%s: block %d: %s needs the %s screen", c.label, i, v2nav::actionName(a.kind, a.arg), kKinds[need]);
    }
    // 2.0 alerts, loader rule 2: nothing after an alert block in draw order overlaps it while both show, at any level.
    for (int j = 0; j < i; ++j) {
        const Block& a = c.out.blocks[sc.first + j];
        if (a.type != B_ALERT || !overlaps(a.r, b.r)) continue;
        for (int level = 0; level < 3; ++level)
            if (alertShownAt(c.out, sc.first + j, level) && alertShownAt(c.out, sc.first + i, level))
                return say(c.why, c.whyCap, "%s: block %d: covers the alert block", c.label, i);
    }
    return true;
}
// 2.0 alerts, loader rule 1: a screen with an alert block shows one at every level (rule 3: with none, the built-in takeover).
bool alertCoverage(Ctx& c, const Screen& sc) {
    bool any = false, shown[3] = {};
    for (int i = 0; i < sc.n; ++i) {
        if (c.out.blocks[sc.first + i].type != B_ALERT) continue;
        any = true;
        for (int level = 0; level < 3; ++level) shown[level] = shown[level] || alertShownAt(c.out, sc.first + i, level);
    }
    for (int level = 0; any && level < 3; ++level)
        if (!shown[level]) return say(c.why, c.whyCap, "%s: no alert block shows at %s", c.label, kAlertLevel[level]);
    return true;
}
// One radar, list, map, chart, touchpad and seal per screen, checked in that order. On false, bad = the screen-relative index
// of the second one.
bool engineTotals(Ctx& c, const Screen& sc, int& bad) {
    static const BlockType kOne[] = {B_RADAR, B_LIST, B_MAP, B_CHART, B_TOUCHPAD, B_SEAL};
    constexpr int nOne = sizeof kOne / sizeof kOne[0];
    int count[nOne] = {}, second[nOne] = {};
    for (int i = 0; i < sc.n; ++i) {
        const BlockType t = c.out.blocks[sc.first + i].type;
        for (int k = 0; k < nOne; ++k)
            if (t == kOne[k] && ++count[k] == 2) second[k] = i;
    }
    for (int k = 0; k < nOne; ++k)
        if (count[k] > 1) { bad = second[k]; return say(c.why, c.whyCap, "%s: more than one %s", c.label, kTypes[kOne[k]]); }
    return true;
}
// Scan's parts and the engine sources only on their engine screen; one radar and one list per screen (stage 3, plan
// decisions 5, 11; stage 4, plan decisions 8, 16). Stage 5 (plan decision 9): one map, on the domain screen only. Stage 6a
// (plan decisions 3, 4): one chart, on the detail screen only; the "band" ink on the detail screen only. Stage 6b (plan
// Names): one touchpad, on the aspect screen only.
bool engineRules(Ctx& c, const Screen& sc) {
    for (int i = 0; i < sc.n; ++i) if (!engineBlock(c, sc, i)) return false;
    int bad = -1;
    return engineTotals(c, sc, bad) && alertCoverage(c, sc);
}

// Draft mode: removes the screen's block i (and its children when it is a group) from the Theme: later blocks, their
// absolute group indices and d->origin shift down; the freed tail is cleared (no block, no origin). Its strings and cells
// stay in the Theme, unused. load() never drops a block.
void dropBlock(Ctx& c, Screen& sc, int i) {
    Theme& t = c.out;
    const int g = sc.first + i, end = t.nBlocks;
    int k = 1;
    if (t.blocks[g].type == B_GROUP) while (i + k < sc.n && t.blocks[g + k].group == g) ++k;   // its children follow it
    memmove(t.blocks + g, t.blocks + g + k, (size_t)(end - g - k) * sizeof t.blocks[0]);
    memmove(c.d->origin + g, c.d->origin + g + k, (size_t)(end - g - k) * sizeof c.d->origin[0]);
    for (int j = g; j < end - k; ++j) if (t.blocks[j].group >= g + k) t.blocks[j].group = (int16_t)(t.blocks[j].group - k);
    memset(t.blocks + end - k, 0, (size_t)k * sizeof t.blocks[0]);
    for (int j = end - k; j < end; ++j) c.d->origin[j] = Origin{-1, -1};
    for (int s = 0; s < t.nScreens; ++s) if (&t.screens[s] != &sc && t.screens[s].first > g) t.screens[s].first = (uint16_t)(t.screens[s].first - k);
    sc.n = (uint8_t)(sc.n - k);
    t.nBlocks = (uint16_t)(end - k);
}

// Draft mode (plan decision 1): a block failing an engine rule is recorded at its origin and dropped, and the same index
// checked again; then the totals, the second of a kind recorded and dropped until they hold.
// Only the failing block goes, even a group's child: by now every block is placed and independent. A parse-time failure
// in a child drops its whole group instead (draftItem), since undoing part of a group means rewinding inside it. Both on purpose.
__attribute__((noinline)) void draftEngine(Ctx& c, Screen& sc) {
    auto drop = [&](int i) {
        const Origin o = c.d->origin[sc.first + i];
        note(*c.d, c.why, c.path, c.d->w.screen, o.item, o.child, "");
        dropBlock(c, sc, i);
    };
    for (int i = 0; i < sc.n;) {
        if (engineBlock(c, sc, i)) ++i;
        else drop(i);
    }
    for (int bad = -1; !engineTotals(c, sc, bad);) drop(bad);
    if (!alertCoverage(c, sc)) note(*c.d, c.why, c.path, c.d->w.screen, -1, -1, "");   // the screen's: listed, nothing dropped
}

bool addString(Ctx& c, const char* s, uint16_t& at) {
    const size_t n = strlen(s);
    if ((size_t)c.out.nStrings + n + 1 > (size_t)v2lim::MAX_STRINGS) return say(c.why, c.whyCap, "strings over %d bytes", v2lim::MAX_STRINGS);
    memcpy(c.out.strings + c.out.nStrings, s, n + 1);
    at = c.out.nStrings;
    c.out.nStrings = (uint16_t)(c.out.nStrings + n + 1);
    return true;
}

// rowWord (a cell's colour): "band" or "conf" (the row's colour, kind 4) is allowed too; its bit is set in *rowWord
// (listRules checks it against the source). band (a block's ink, stage 6a): "band" is the Detail scene's band colour (kind 5;
// engineRules keeps it on the detail screen).
bool readColour(Ctx& c, v2json::Reader& r, int bi, Color& out, uint8_t* rowWord = nullptr, bool band = false) {
    char v[32];
    if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
    if (band && !strcmp(v, "band")) { out = Color{5, 0}; return true; }
    for (int i = 0; rowWord && i < 2; ++i)
        if (!strcmp(v, kRowColour[i])) { out = Color{4, 0}; *rowWord = (uint8_t)(*rowWord | 1u << i); return true; }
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

// A transition's length (2.0 alerts, layer 2): an integer v2lim::MIN_FX_MS..MAX_FX_MS, refused as readSmall refuses.
bool readMs(Ctx& c, v2json::Reader& r, int bi, const char* what, uint16_t& out) {
    long v;
    if (!r.integer(v) || v < v2lim::MIN_FX_MS || v > v2lim::MAX_FX_MS) return say(c.why, c.whyCap, "%s: block %d: bad %s", c.label, bi, what);
    out = (uint16_t)v;
    return true;
}

// A transition's name (2.0 alerts, layer 2: alertfx::fxFrom), refused as readChoice refuses.
bool readFx(Ctx& c, v2json::Reader& r, int bi, const char* what, uint8_t& out) {
    char v[32];
    if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
    alertfx::Fx f;
    if (!alertfx::fxFrom(v, f)) return say(c.why, c.whyCap, "%s: block %d: bad %s", c.label, bi, what);
    out = (uint8_t)f;
    return true;
}

// A "font" value: "5x7" (0xFF) or a font the manifest lists (its Theme::fonts index); else the unlisted-font refusal.
bool fontIndex(Ctx& c, v2json::Reader& r, uint8_t& out) {
    char v[32];
    if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
    if (!strcmp(v, "5x7")) { out = 0xFF; return true; }
    for (int i = 0; i < c.out.nFonts; ++i) if (!strcmp(c.out.fonts[i], v)) { out = (uint8_t)i; return true; }
    return say(c.why, c.whyCap, "font \"%s\" not listed", v);
}

// An alert block's "words" (2.0 alerts, layer 2; spec "The alert block's new keys"): {"<line>": {"rect": [x, y, w, h],
// "font"?: font, "plate"?: true|false}, ...} with each line (kAlertLineName) at most once, into c.wordsGot and c.wline;
// parseBlock checks that all five are there, inside the block, big enough and apart.
bool readWords(Ctx& c, v2json::Reader& r, int bi) {
    char key[32];
    c.wordsGot = 0;
    if (!r.objectBegin()) return say(c.why, c.whyCap, "%s: block %d: alert: bad words", c.label, bi);
    while (r.nextKey(key, sizeof key)) {
        const int i = pick(key, kAlertLineName, AW_N);
        if (i < 0 || (c.wordsGot >> i & 1u)) return say(c.why, c.whyCap, "%s: block %d: alert: bad words", c.label, bi);
        c.wordsGot |= (uint8_t)(1u << i);
        AlertLine& l = c.wline[i];
        l = AlertLine{{0, 0, 0, 0}, 0xFF, false};
        unsigned got = 0;   // bit 0 rect, 1 font, 2 plate
        if (!r.objectBegin()) return say(c.why, c.whyCap, "%s: block %d: alert: bad words", c.label, bi);
        while (r.nextKey(key, sizeof key)) {
            static const char* const kLineKeys[3] = {"rect", "font", "plate"};
            const int k = pick(key, kLineKeys, 3);
            if (k < 0 || (got >> k & 1u)) return say(c.why, c.whyCap, "%s: block %d: alert: bad words", c.label, bi);
            got |= 1u << k;
            if (k == 0 && !rect(r, l.r)) return say(c.why, c.whyCap, "%s: block %d: alert: bad words", c.label, bi);
            if (k == 1 && !fontIndex(c, r, l.font)) return false;
            if (k == 2 && !r.boolean(l.plate)) return say(c.why, c.whyCap, "%s: block %d: alert: bad words", c.label, bi);
        }
        if (!r.ok()) return jsonFail(c.why, c.whyCap, c.path, r);
        if (!(got & 1u)) return say(c.why, c.whyCap, "%s: block %d: alert: bad words", c.label, bi);
    }
    return r.ok() || jsonFail(c.why, c.whyCap, c.path, r);
}

// {"bg": colour, "ink": colour}
bool readLook(Ctx& c, v2json::Reader& r, int bi, const char* what, Look& out) {
    char key[32];
    if (!r.objectBegin()) return say(c.why, c.whyCap, "%s: block %d: bad %s", c.label, bi, what);
    while (r.nextKey(key, sizeof key)) {
        Color* dst = !strcmp(key, "bg") ? &out.bg : !strcmp(key, "ink") ? &out.ink : !strcmp(key, "edge") ? &out.edge : nullptr;
        if (!dst) return say(c.why, c.whyCap, "%s: block %d: bad %s", c.label, bi, what);
        if (!readColour(c, r, bi, *dst)) return false;
    }
    return r.ok() || jsonFail(c.why, c.whyCap, c.path, r);
}

bool parseBlock(Ctx& c, v2json::Reader& r, int& n, bool inGroup);

// A list's "rows": its cells, appended to Theme::cells (field names kept in c.cellField until the source is known).
bool readCells(Ctx& c, v2json::Reader& r, Block& b, int bi) {
    if (!r.arrayBegin()) return say(c.why, c.whyCap, "%s: block %d: bad rows", c.label, bi);
    b.firstCell = c.out.nCells;
    int k = 0;
    while (r.nextItem()) {
        if (k == v2lim::MAX_ROW_CELLS) return say(c.why, c.whyCap, "%s: block %d: more than %d cells", c.label, bi, v2lim::MAX_ROW_CELLS);
        if (c.out.nCells >= v2lim::MAX_CELLS) return say(c.why, c.whyCap, "too many cells");
        Cell& cl = c.out.cells[c.out.nCells];
        memset(&cl, 0, sizeof cl);
        cl.field = cl.when = cl.before = cl.font = 0xFF; cl.scale = 1; cl.wrap = 1; cl.align = AL_LEFT; cl.gap = 8;
        cl.ink = Color{1, R_TEXT}; cl.off = Color{1, R_EDGE};
        c.cellField[k][0][0] = c.cellField[k][1][0] = c.cellField[k][2][0] = 0;
        c.cellRowColour[k] = 0;
        bool sawKind = false, sawRect = false, sawScale = false, sawFit = false;
        char key[32];
        if (!r.objectBegin()) return say(c.why, c.whyCap, "%s: block %d: bad rows", c.label, bi);
        while (r.nextKey(key, sizeof key)) {
            if (!strcmp(key, "kind")) {
                static const char* const v[] = {"text", "box", "frame", "meter", "tally", "sigil"};
                uint8_t o;
                if (!readChoice(c, r, bi, "kind", v, 6, o)) return false;
                cl.kind = (CellKind)o; sawKind = true;
            } else if (!strcmp(key, "rect")) {
                if (!r.arrayBegin()) return say(c.why, c.whyCap, "%s: block %d: cell %d outside the row", c.label, bi, k);
                long v[4]; int m = 0;
                while (r.nextItem()) { if (m == 4 || !r.integer(v[m])) return say(c.why, c.whyCap, "%s: block %d: cell %d outside the row", c.label, bi, k); ++m; }
                if (!r.ok() || m != 4 || v[0] < 0 || v[1] < 0 || v[2] < 1 || v[3] < 1 || v[0] > v2lim::PANEL_W || v[1] > v2lim::PANEL_H ||
                    v[2] > v2lim::PANEL_W || v[3] > v2lim::PANEL_H)
                    return say(c.why, c.whyCap, "%s: block %d: cell %d outside the row", c.label, bi, k);
                cl.r = Rect16{(int16_t)v[0], (int16_t)v[1], (int16_t)v[2], (int16_t)v[3]}; sawRect = true;
            } else if (!strcmp(key, "field") || !strcmp(key, "when") || !strcmp(key, "before")) {
                const int w = key[0] == 'f' ? 0 : key[0] == 'w' ? 1 : 2;   // when may be negated ("!selected"), resolved in listRules
                if (!r.str(c.cellField[k][w], sizeof c.cellField[k][0])) return say(c.why, c.whyCap, "%s: block %d: bad field", c.label, bi);
                if (!c.cellField[k][w][0]) return say(c.why, c.whyCap, "%s: block %d: unknown field \"\"", c.label, bi);
            } else if (!strcmp(key, "font")) {
                if (!fontIndex(c, r, cl.font)) return false;
            } else if (!strcmp(key, "fade")) {
                if (!r.boolean(cl.fade)) return say(c.why, c.whyCap, "%s: block %d: bad fade", c.label, bi);
            } else if (!strcmp(key, "gap")) {
                if (!readSmall(c, r, bi, "gap", 0, v2lim::MAX_CELL_GAP, cl.gap)) return false;
            } else if (!strcmp(key, "skip_first")) {
                if (!r.boolean(cl.skipFirst)) return say(c.why, c.whyCap, "%s: block %d: bad skip_first", c.label, bi);
            } else if (!strcmp(key, "ink")) {
                if (!readColour(c, r, bi, cl.ink, &c.cellRowColour[k])) return false;
            } else if (!strcmp(key, "off")) {
                if (!readColour(c, r, bi, cl.off, &c.cellRowColour[k])) return false;
            } else if (!strcmp(key, "scale")) {
                if (!readSmall(c, r, bi, "scale", 1, 4, cl.scale)) return false;
                sawScale = true;
            } else if (!strcmp(key, "fit")) {
                if (!readSmall(c, r, bi, "fit", 1, 4, cl.fit)) return false;
                sawFit = true;
            } else if (!strcmp(key, "wrap")) {
                if (!readSmall(c, r, bi, "wrap", 1, 2, cl.wrap)) return false;
            } else if (!strcmp(key, "align")) {
                static const char* const v[] = {"left", "center", "right"};
                uint8_t o;
                if (!readChoice(c, r, bi, "align", v, 3, o)) return false;
                cl.align = (Align)o;
            } else {
                return say(c.why, c.whyCap, "%s: unknown key \"%s\"", c.path, key);
            }
        }
        if (!r.ok()) return jsonFail(c.why, c.whyCap, c.path, r);
        if (!sawKind) return say(c.why, c.whyCap, "%s: block %d: cell %d: missing \"kind\"", c.label, bi, k);
        if (!sawRect) return say(c.why, c.whyCap, "%s: block %d: cell %d outside the row", c.label, bi, k);
        if (sawScale && sawFit) return say(c.why, c.whyCap, "%s: block %d: bad fit", c.label, bi);
        ++c.out.nCells;
        ++k;
    }
    if (!r.ok()) return jsonFail(c.why, c.whyCap, c.path, r);
    b.nCells = (uint8_t)k;
    return true;
}

// A list block's rules once all its keys are read (plan decisions 5, 8, 10, 15).
bool listRules(Ctx& c, Block& b, int bi, uint64_t seen) {
    if (!(seen & K_SOURCE)) return say(c.why, c.whyCap, "%s: block %d: missing \"source\"", c.label, bi);
    const v2data::Src src = (v2data::Src)b.source;
    if (!v2data::listSrc(src)) return say(c.why, c.whyCap, "%s: block %d: bad source", c.label, bi);
    if (!(seen & K_ROW_H)) return say(c.why, c.whyCap, "%s: block %d: row_h must be %d to %d", c.label, bi, v2lim::MIN_ROW_H, v2lim::MAX_ROW_H);
    if (b.hold.kind) return say(c.why, c.whyCap, "%s: block %d: a list cannot have on_hold", c.label, bi);
    const v2list::Spec& sp = *v2list::spec(src);
    if (b.tap.kind && b.tap.kind != v2nav::ACT_OPEN_ROW && b.tap.kind != v2nav::ACT_SELECT)
        return say(c.why, c.whyCap, "%s: block %d: a list's on_tap must be open", c.label, bi);
    if (b.tap.kind && sp.rowAction != b.tap.kind)
        return say(c.why, c.whyCap, "%s: block %d: %s rows cannot be %s", c.label, bi, v2data::srcName(src), b.tap.kind == v2nav::ACT_SELECT ? "selected" : "opened");
    if (b.tap.kind && b.rowH < v2lim::MIN_TAP) return say(c.why, c.whyCap, "%s: block %d: a list with on_tap needs row_h of %d or more", c.label, bi, v2lim::MIN_TAP);
    const int shown = b.r.h / b.rowH, win = v2data::listWindow(src), most = win < v2lim::MAX_LIST_ROWS ? win : v2lim::MAX_LIST_ROWS;
    if (shown < 1) return say(c.why, c.whyCap, "%s: block %d: too small", c.label, bi);
    if (shown > most) return say(c.why, c.whyCap, "%s: block %d: %s shows at most %d rows", c.label, bi, v2data::srcName(src), most);
    if (b.textY != 0xFF && b.textY + Font5x7H > b.r.h) return say(c.why, c.whyCap, "%s: block %d: empty_y outside the block", c.label, bi);
    if (b.list.empty2Y != 0xFF && b.list.empty2Y + Font5x7H > b.r.h) return say(c.why, c.whyCap, "%s: block %d: empty_y2 outside the block", c.label, bi);
    if (b.list.bar.on) {   // its left is bar.x px from the list's right edge; the whole bar on the panel
        const int x = b.r.x + b.r.w + b.list.bar.x;
        if (x < 0 || x + b.list.bar.w > v2lim::PANEL_W) return say(c.why, c.whyCap, "%s: block %d: bad scrollbar", c.label, bi);
    }
    for (int k = 0; k < b.nCells; ++k) {
        Cell& cl = c.out.cells[b.firstCell + k];
        uint8_t* const dst[3] = {&cl.field, &cl.when, &cl.before};
        for (int w = 0; w < 3; ++w) {
            const char* name = c.cellField[k][w];
            if (!name[0]) continue;
            if (w == 1 && name[0] == '!') { cl.whenNot = true; ++name; }
            if (!v2data::fieldFrom(src, name, *dst[w])) return say(c.why, c.whyCap, "%s: block %d: unknown field \"%s\"", c.label, bi, name);
        }
        if ((cl.kind == CK_TEXT || cl.kind >= CK_METER) && cl.field == 0xFF) return say(c.why, c.whyCap, "%s: block %d: cell %d: missing \"field\"", c.label, bi, k);
        if (cl.before != 0xFF && (cl.kind != CK_TEXT || cl.before == cl.field || v2data::fieldIsFlag(src, cl.before)))
            return say(c.why, c.whyCap, "%s: block %d: cell %d: bad before", c.label, bi, k);
        for (int i = 0; i < 2; ++i)   // "band" / "conf": only on the source whose row colour it names (plan decision 4)
            if ((c.cellRowColour[k] >> i & 1u) && !(sp.rowColour && !strcmp(sp.rowColour, kRowColour[i])))
                return say(c.why, c.whyCap, "%s: block %d: bad colour \"%s\"", c.label, bi, kRowColour[i]);
        if (cl.r.x + cl.r.w > b.r.w || cl.r.y + cl.r.h > b.rowH) return say(c.why, c.whyCap, "%s: block %d: cell %d outside the row", c.label, bi, k);
    }
    return true;
}

// A para block's rules once all its keys are read (stage 4b, plan decision 2).
bool paraRules(Ctx& c, Block& b, int bi, uint64_t seen) {
    if (!(seen & K_SOURCE)) return say(c.why, c.whyCap, "%s: block %d: missing \"source\"", c.label, bi);
    if (!v2data::paraSrc((v2data::Src)b.source)) return say(c.why, c.whyCap, "%s: block %d: bad source", c.label, bi);
    if (!(seen & K_LINE_H)) return say(c.why, c.whyCap, "%s: block %d: line_h must be %d to %d", c.label, bi, v2lim::MIN_LINE_H, v2lim::MAX_LINE_H);
    if (!(seen & K_LINES)) return say(c.why, c.whyCap, "%s: block %d: lines must be 1 to %d", c.label, bi, v2lim::MAX_PARA_LINES);
    b.para.textX = b.textX == 0xFF ? 0 : b.textX;
    if (!(seen & K_ALIGN)) b.align = AL_LEFT;   // a para is left-aligned unless it says (a text block: centre)
    if ((b.r.w - 2 * b.para.textX) / (6 * b.scale) < 1) return say(c.why, c.whyCap, "%s: block %d: too small", c.label, bi);   // no column fits
    return true;
}

// The value of one key of a block object into b (and, for "blocks", the children after it).
bool blockKey(Ctx& c, v2json::Reader& r, uint64_t k, Block& b, int bi, int& n, char* type, size_t typeCap, char* cls,
              size_t clsCap, char* include, size_t incCap, bool inGroup) {
    switch (k) {
    case K_TYPE: if (!r.str(type, typeCap)) return jsonFail(c.why, c.whyCap, c.path, r); return true;
    case K_RECT: if (!rect(r, b.r)) return say(c.why, c.whyCap, "%s: block %d: bad rect", c.label, bi); return true;
    case K_SCREEN: if (!r.str(cls, clsCap)) return jsonFail(c.why, c.whyCap, c.path, r); return true;
    case K_INCLUDE: if (!r.str(include, incCap)) return jsonFail(c.why, c.whyCap, c.path, r); return true;
    case K_BG: return readColour(c, r, bi, b.bg);
    case K_INK: return readColour(c, r, bi, b.ink, nullptr, true);
    case K_ACCENT: return readColour(c, r, bi, b.accent);
    case K_EDGE: return readColour(c, r, bi, b.edge);
    case K_DISABLED: return readLook(c, r, bi, "disabled", b.disabled);
    case K_TEXT_X: return readSmall(c, r, bi, "text_x", 0, 127, b.textX);
    case K_EMPTY_Y: return readSmall(c, r, bi, "empty_y", 0, 254, b.textY);
    case K_ROWS: return readCells(c, r, b, bi);
    case K_WHEN: {
        char v[32];
        if (!r.str(v, sizeof v)) return say(c.why, c.whyCap, "%s: block %d: bad when", c.label, bi);
        const bool no = v[0] == '!';
        v2data::Mode m;
        if (!v2data::modeFrom(v + no, m)) return say(c.why, c.whyCap, "%s: block %d: bad when", c.label, bi);
        b.mode = (uint8_t)m; b.modeNot = no;
        return true;
    }
    case K_LINE_H: case K_LINES: {
        long v;
        const bool lh = k == K_LINE_H;
        const long lo = lh ? v2lim::MIN_LINE_H : 1, hi = lh ? v2lim::MAX_LINE_H : v2lim::MAX_PARA_LINES;
        if (!r.integer(v) || v < lo || v > hi) return say(c.why, c.whyCap, "%s: block %d: %s must be %ld to %ld", c.label, bi, lh ? "line_h" : "lines", lo, hi);
        (lh ? b.para.lineH : b.para.lines) = (uint8_t)v;
        return true;
    }
    case K_EMPTY_Y2: return readSmall(c, r, bi, "empty_y2", 0, 254, b.list.empty2Y);
    case K_INK2: return readColour(c, r, bi, b.list.ink2);
    case K_SCROLLBAR: {   // {"x": dx from the list's right edge, "w": 1..4, "track"?: colour, "thumb"?: colour}
        char key[32];
        bool sawW = false;
        b.list.bar.track = Color{1, R_EDGE}; b.list.bar.thumb = Color{1, R_WITCHHI};   // v1 Files' (ui/files_render.h)
        if (!r.objectBegin()) return say(c.why, c.whyCap, "%s: block %d: bad scrollbar", c.label, bi);
        while (r.nextKey(key, sizeof key)) {
            if (!strcmp(key, "x") || !strcmp(key, "w")) {
                long v;
                const bool isX = key[0] == 'x';
                if (!r.integer(v) || v < (isX ? -128 : 1) || v > (isX ? 127 : v2lim::MAX_SCROLLBAR_W)) return say(c.why, c.whyCap, "%s: block %d: bad scrollbar", c.label, bi);
                if (isX) b.list.bar.x = (int8_t)v; else { b.list.bar.w = (uint8_t)v; sawW = true; }
            } else if (!strcmp(key, "track") || !strcmp(key, "thumb")) {
                if (!readColour(c, r, bi, key[1] == 'r' ? b.list.bar.track : b.list.bar.thumb)) return false;
            } else {
                return say(c.why, c.whyCap, "%s: block %d: bad scrollbar", c.label, bi);
            }
        }
        if (!r.ok()) return jsonFail(c.why, c.whyCap, c.path, r);
        if (!sawW) return say(c.why, c.whyCap, "%s: block %d: bad scrollbar", c.label, bi);
        b.list.bar.on = true;
        return true;
    }
    case K_INKS: {   // {"panel"?, "edge"?, "grid"?, "ring"?, "text"?, "dim"?, "cross"?, "dot"?, "ground"?, "bone"?, "ember"?, "blood"?,
                     // "ash"?, "violet"?: colour}, each at most once (a map takes the first six, plan decision 9; a chart panel, edge
                     // and text; a touchpad edge, cross and dot; a seal the last six: parseBlock checks c.inks and moves them once the
                     // type is known). A seal's share the map's bytes: a block naming both kinds is refused by every type.
        static const char* const v[] = {"panel", "edge", "grid", "ring", "text", "dim", "cross", "dot",
                                        "ground", "bone", "ember", "blood", "ash", "violet"};
        constexpr int nv = sizeof v / sizeof v[0];
        Color* const dst[nv] = {&b.map.panel, &b.map.edge, &b.map.grid, &b.map.ring, &b.map.text, &b.map.dim, &c.padInk[0], &c.padInk[1],
                                &b.seal.ground, &b.seal.bone, &b.seal.ember, &b.seal.blood, &b.seal.ash, &b.seal.violet};
        static_assert(nv <= 16, "one bit of c.inks per ink");
        char key[32];
        unsigned got = 0;
        c.padInk[0] = c.padInk[1] = Color{0, 0};
        if (!r.objectBegin()) return say(c.why, c.whyCap, "%s: block %d: bad inks", c.label, bi);
        while (r.nextKey(key, sizeof key)) {
            const int i = pick(key, v, nv);
            if (i < 0 || (got >> i & 1u)) return say(c.why, c.whyCap, "%s: block %d: bad inks", c.label, bi);
            got |= 1u << i;
            if (!readColour(c, r, bi, *dst[i])) return false;
        }
        c.inks = (uint16_t)got;
        return r.ok() || jsonFail(c.why, c.whyCap, c.path, r);
    }
    case K_CLIP:   // stage 6a, plan decision 1: a value's, a number; 2.0 alerts: an alert's, a picture's name (parseBlock resolves it)
        if (r.peek() == '"') {
            c.clipPic = true;
            return r.str(c.clipArt, sizeof c.clipArt) || jsonFail(c.why, c.whyCap, c.path, r);
        }
        return readSmall(c, r, bi, "clip", v2lim::MIN_CLIP, v2lim::MAX_CLIP, b.value.clip);
    case K_RITE: return readChoice(c, r, bi, "rite", kRites, 8, b.rite);
    case K_PART: return readChoice(c, r, bi, "part", v2em3::kParts, v2em3::PT_N, b.part);
    case K_VIDEO: return r.str(c.video, sizeof c.video) || jsonFail(c.why, c.whyCap, c.path, r);   // parseBlock resolves it
    case K_IN: return readFx(c, r, bi, "in", c.fxIn);
    case K_OUT: return readFx(c, r, bi, "out", c.fxOut);
    case K_IN_MS: return readMs(c, r, bi, "in_ms", c.inMs);
    case K_OUT_MS: return readMs(c, r, bi, "out_ms", c.outMs);
    case K_WORDS: return readWords(c, r, bi);
    case K_ROW_H: {
        long v;
        if (!r.integer(v) || v < v2lim::MIN_ROW_H || v > v2lim::MAX_ROW_H)
            return say(c.why, c.whyCap, "%s: block %d: row_h must be %d to %d", c.label, bi, v2lim::MIN_ROW_H, v2lim::MAX_ROW_H);
        b.rowH = (uint8_t)v;
        return true;
    }
    case K_TEXT: case K_LABEL: case K_TEMPLATE: return readString(c, r, bi, b.str);
    case K_ON_TAP: case K_ON_HOLD: {
        char v[32], tail[64];
        if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r);
        if (!v2nav::parseAction(v, c.ids, c.out.nScreens, k == K_ON_TAP ? b.tap : b.hold, tail, sizeof tail))
            return say(c.why, c.whyCap, "%s: block %d: %s", c.label, bi, tail);
        return true;
    }
    case K_FONT: return fontIndex(c, r, b.font);
    case K_SCALE: return readSmall(c, r, bi, "scale", 1, 4, b.scale);
    case K_FIT: {   // an integer 1..4 (text, value, button), or true / false (a para, stage 5): marked 0x80 until the type is known
        if (r.peek() != 't' && r.peek() != 'f') return readSmall(c, r, bi, "fit", 1, 4, b.fit);
        bool v;
        if (!r.boolean(v)) return say(c.why, c.whyCap, "%s: block %d: bad fit", c.label, bi);
        b.fit = (uint8_t)(0x80 | v);
        return true;
    }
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
            if (!readColour(c, r, bi, b.value.tone[T_GOOD + t])) return false;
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
        for (int ci = 0; r.nextItem(); ++ci)
            if (!parseBlock(c, r, n, true)) {
                if (c.d) c.d->w.failChild = (int16_t)ci;
                return false;
            }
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
    b.group = -1; b.str = 0xFFFF; b.font = 0xFF; b.scale = 1; b.align = AL_CENTER; b.valign = VA_MIDDLE;
    b.art = 0xFF; b.frame.art = 0xFF; b.ink = Color{1, R_TEXT}; b.textY = 0xFF; b.textX = 0xFF;   // mode: 0 = M_NONE
    b.rite = kRiteTheme; b.alertX = 0xFF;
    c.clipPic = false; c.clipArt[0] = 0;
    c.video[0] = 0; c.fxIn = c.fxOut = alertfx::FX_CUT; c.inMs = 1200; c.outMs = 800;   // plan decision 4: the defaults
    c.wordsGot = 0;
    ++n;
    char key[32], type[32] = "", cls[32] = "", include[32] = "";
    uint64_t seen = 0;
    if (!r.objectBegin()) return jsonFail(c.why, c.whyCap, c.path, r);
    while (r.nextKey(key, sizeof key)) {
        if (c.d) snprintf(c.d->w.failKey, sizeof c.d->w.failKey, "%.15s", key);   // Problem::key: 15 chars
        const int ki = pick(key, kKeys, kNKeys);
        if (ki < 0) return say(c.why, c.whyCap, "%s: unknown key \"%s\"", c.path, key);
        const uint64_t k = 1ull << ki;
        if (seen & k) return say(c.why, c.whyCap, "%s: key \"%s\" twice", c.path, key);
        seen |= k;
        if (!blockKey(c, r, k, b, bi, n, type, sizeof type, cls, sizeof cls, include, sizeof include, inGroup)) return false;
    }
    if (c.d) c.d->w.failKey[0] = 0;                     // the rules below are checked after the keys
    if (!r.ok()) return jsonFail(c.why, c.whyCap, c.path, r);

    if (seen & K_INCLUDE) {
        if (seen != K_INCLUDE) return say(c.why, c.whyCap, "%s: unknown key \"include\"", c.path);
        if (c.isSet) return say(c.why, c.whyCap, "%s: a set cannot hold an include", c.path);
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
        if (c.d) c.d->w.included = true;
        return true;
    }
    if (!(seen & K_TYPE)) return say(c.why, c.whyCap, "%s: missing \"type\"", c.label);
    // Stage 6c: retired (its BlockType slot is B_NONE, which no name picks). Refused before pick() and before the
    // key and rect checks, so the one line names it wherever it sits (a group, a set) and whatever its keys
    // ("screen" is still read, by blockKey, for this).
    if (!strcmp(type, "classic")) return say(c.why, c.whyCap, "%s: block %d: the classic block is retired; use \"engine\"", c.label, bi);
    const int t = pick(type, kTypes, kNTypes);
    if (t < 0) return say(c.why, c.whyCap, "%s: unknown block type \"%s\"", c.label, type);
    b.type = (BlockType)t;
    if (inGroup && b.type == B_GROUP) return say(c.why, c.whyCap, "%s: group inside a group", c.label);
    if (const uint64_t bad = seen & ~kAllowed[t]) {
        for (int i = 0; i < kNKeys; ++i) if (bad & (1ull << i)) return say(c.why, c.whyCap, "%s: unknown key \"%s\"", c.path, kKeys[i]);
    }
    if (!(seen & K_RECT)) return say(c.why, c.whyCap, "%s: block %d: bad rect", c.label, bi);
    if (b.type == B_TEXT && !(seen & K_TEXT)) return say(c.why, c.whyCap, "%s: block %d: missing \"text\"", c.label, bi);
    if (b.type == B_EM3 && !(seen & K_PART)) return say(c.why, c.whyCap, "%s: block %d: missing \"part\"", c.label, bi);
    if (b.type == B_VALUE && !(seen & K_SOURCE)) return say(c.why, c.whyCap, "%s: block %d: missing \"source\"", c.label, bi);
    if (b.type == B_PICTURE && !(seen & K_ART)) return say(c.why, c.whyCap, "%s: block %d: missing \"art\"", c.label, bi);
    if ((seen & K_CLIP) && c.clipPic != (b.type == B_ALERT)) return say(c.why, c.whyCap, "%s: block %d: bad clip", c.label, bi);
    if (b.type == B_ALERT) {   // 2.0 alerts (spec "The alert block"); its clip's size is checked against the art by v2assets
        if ((seen & K_RITE) && (seen & K_CLIP)) return say(c.why, c.whyCap, "%s: block %d: alert: rite and clip are exclusive", c.label, bi);
        if ((seen & K_FONT) && b.rite != scanr::RITE_SEANCE) return say(c.why, c.whyCap, "%s: block %d: alert: font needs the seance rite", c.label, bi);
        // layer 2 (spec "The alert block's new keys"; plan decisions 1, 4): a video, not with rite or clip; transitions only
        // with a video; its frames are the rect halved, so the rect is even; at most MAX_ALERT_X such blocks in a theme.
        if ((seen & K_VIDEO) && (seen & K_RITE)) return say(c.why, c.whyCap, "%s: block %d: alert: video and rite are exclusive", c.label, bi);
        if ((seen & K_VIDEO) && (seen & K_CLIP)) return say(c.why, c.whyCap, "%s: block %d: alert: video and clip are exclusive", c.label, bi);
        if ((seen & (K_IN | K_OUT | K_IN_MS | K_OUT_MS)) && !(seen & K_VIDEO))
            return say(c.why, c.whyCap, "%s: block %d: alert: in and out need a video", c.label, bi);
        if ((seen & K_WORDS) && !(seen & K_VIDEO)) return say(c.why, c.whyCap, "%s: block %d: alert: words need a video", c.label, bi);   // plan decision 3
        int vi = -1;
        if (seen & K_VIDEO) {
            for (int i = 0; i < c.out.nVideos && vi < 0; ++i) if (!strcmp(c.out.videos[i], c.video)) vi = i;
            if (vi < 0) return say(c.why, c.whyCap, "video \"%s\" not listed", c.video);   // as an unlisted art
            if ((b.r.w & 1) || (b.r.h & 1)) return say(c.why, c.whyCap, "%s: block %d: alert: video needs an even rect", c.label, bi);
            if (c.out.nAlertX >= v2lim::MAX_ALERT_X)
                return say(c.why, c.whyCap, "%s: block %d: alert: more than %d alert blocks with video or words", c.label, bi, v2lim::MAX_ALERT_X);
        }
        if (seen & K_CLIP) {
            int k = -1;
            for (int i = 0; i < c.out.nArt && k < 0; ++i) if (!strcmp(c.out.art[i], c.clipArt)) k = i;
            if (k < 0) return say(c.why, c.whyCap, "art \"%s\" not listed", c.clipArt);   // readArt's
            b.art = (uint8_t)k;
        }
        if (b.mode < v2data::M_SCAN_ALERT || b.mode > v2data::M_SCAN_ALERT_HIGH || b.modeNot)
            return say(c.why, c.whyCap, "%s: block %d: alert: when must be an alert mode", c.label, bi);
        int w = 0, h = 0;
        alertMinSize(w, h, b.mode == v2data::M_SCAN_ALERT || b.mode == v2data::M_SCAN_ALERT_HIGH);   // ruling R3: can it show at HIGH
        if (b.rite == scanr::RITE_SIGIL) { w = v2em3::CARD_W; h = v2em3::CARD_H; }   // EM3RITUS: its own card
        if (b.r.w < w || b.r.h < h) return say(c.why, c.whyCap, "%s: block %d: alert: rect too small for the alert words (min %dx%d)", c.label, bi, w, h);
        if (seen & K_WORDS) {   // plan decision 3: all five lines, each inside the block (its own space), big enough for the 5x7
                                // (a theme font's lines: v2assets, once the font is read), no two overlapping
            if (c.wordsGot != (1u << AW_N) - 1) return say(c.why, c.whyCap, "%s: block %d: alert: words needs name, why, device, conf and eye", c.label, bi);
            for (int i = 0; i < AW_N; ++i) {
                const Rect16& q = c.wline[i].r;
                if (q.x < b.r.x || q.y < b.r.y || q.x + q.w > b.r.x + b.r.w || q.y + q.h > b.r.y + b.r.h)
                    return say(c.why, c.whyCap, "%s: block %d: alert: words %s is outside the block", c.label, bi, kAlertLineName[i]);
                if (c.wline[i].font != 0xFF && i != AW_EYE) continue;
                int lw = 0, lh = 0;
                scanr::alertLineMin(i, nullptr, lw, lh);
                if (q.w < lw || q.h < lh) return say(c.why, c.whyCap, "%s: block %d: alert: words %s too small (min %dx%d)", c.label, bi, kAlertLineName[i], lw, lh);
            }
            for (int i = 0; i < AW_N; ++i)
                for (int j = i + 1; j < AW_N; ++j)
                    if (overlaps(c.wline[i].r, c.wline[j].r))
                        return say(c.why, c.whyCap, "%s: block %d: alert: words %s and %s overlap", c.label, bi, kAlertLineName[i], kAlertLineName[j]);
        }
        if (vi >= 0) {   // every rule passed: take the slot (a set's copies share it: the same keys)
            AlertX& x = c.out.alertX[c.out.nAlertX];
            memset(&x, 0, sizeof x);
            x.video = (uint8_t)vi; x.fxIn = c.fxIn; x.fxOut = c.fxOut; x.inMs = c.inMs; x.outMs = c.outMs;
            x.words = (seen & K_WORDS) != 0;
            if (x.words) memcpy(x.line, c.wline, sizeof x.line);
            b.alertX = c.out.nAlertX++;
        }
    }
    if (seen & K_FIT) {   // stage 5: a para's fit is true / false, every other block's an integer
        const bool asBool = (b.fit & 0x80) != 0;
        if (asBool != (b.type == B_PARA)) return say(c.why, c.whyCap, "%s: block %d: bad fit", c.label, bi);
        if (asBool) { b.para.fit = (b.fit & 1) != 0; b.fit = 0; }
    }
    if ((seen & K_SCALE) && (seen & K_FIT) && b.type != B_PARA) return say(c.why, c.whyCap, "%s: block %d: bad fit", c.label, bi);
    if (b.type == B_VALUE) {
        if (!(seen & K_TEMPLATE) && !addString(c, "{}", b.str)) return false;
        static const uint16_t kTone[T_N] = {0, R_GREEN, R_AMBER, R_DIM, R_BRIGHT, R_RED};
        for (int i = T_GOOD; i < T_N; ++i) if (!b.value.tone[i].kind) b.value.tone[i] = Color{1, kTone[i]};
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
    } else if (b.type >= B_COUNT && b.type <= B_SPECTRUM) {
        const MinSize m = kScanMin[b.type - B_COUNT];
        if (b.r.w < m.w || b.r.h < m.h) return say(c.why, c.whyCap, "%s: block %d: too small", c.label, bi);
    }
    if (b.type == B_MAP) {   // stage 5 (plan decision 9; the bounds: ui/v2/limits.h); inks default to v1's
        if (b.r.w < v2lim::MIN_MAP_W || b.r.w > v2lim::MAX_MAP_W || b.r.h < v2lim::MIN_MAP_H || b.r.h > v2lim::MAX_MAP_H)
            return say(c.why, c.whyCap, "%s: block %d: map must be %d to %d px wide, %d to %d tall", c.label, bi, v2lim::MIN_MAP_W, v2lim::MAX_MAP_W,
                       v2lim::MIN_MAP_H, v2lim::MAX_MAP_H);
        static const uint16_t kInk[6] = {R_PANEL, R_EDGE, R_GRID, R_EDGELIT, R_TEXT, R_DIM};
        Color* const ink[6] = {&b.map.panel, &b.map.edge, &b.map.grid, &b.map.ring, &b.map.text, &b.map.dim};
        if ((seen & K_INKS) && (c.inks & ~0x3Fu)) return say(c.why, c.whyCap, "%s: block %d: bad inks", c.label, bi);   // cross, dot: a touchpad's
        for (int i = 0; i < 6; ++i) if (!ink[i]->kind) *ink[i] = Color{1, kInk[i]};
        return true;
    }
    if (b.type == B_CHART) {   // stage 6a (plan decision 4): at least MIN_CHART_H tall; inks panel, edge, text, defaulting to v1's
        if (b.r.h < v2lim::MIN_CHART_H) return say(c.why, c.whyCap, "%s: block %d: chart must be at least %d px tall", c.label, bi, v2lim::MIN_CHART_H);
        if ((seen & K_INKS) && (c.inks & ~(1u << 0 | 1u << 1 | 1u << 4))) return say(c.why, c.whyCap, "%s: block %d: bad inks", c.label, bi);
        const Color panel = b.map.panel, edge = b.map.edge, ink = b.map.text;   // parsed into the map's inks (they share the bytes)
        b.chart.panel = panel.kind ? panel : Color{3, (uint16_t)(0 /* void */ | R_PANEL << 5 | 1 << 10 | (2 - 1) << 13)};   // mix:void,panel,1/2
        b.chart.edge = edge.kind ? edge : Color{1, R_EDGE};
        b.chart.text = ink.kind ? ink : Color{1, R_DIM};
    }
    if (b.type == B_TOUCHPAD) {   // stage 6b (plan Names): at least MIN_PAD_W x MIN_PAD_H; inks edge, cross, dot, defaulting to v1's
        if (b.r.w < v2lim::MIN_PAD_W || b.r.h < v2lim::MIN_PAD_H)
            return say(c.why, c.whyCap, "%s: block %d: touchpad must be at least %d x %d px", c.label, bi, v2lim::MIN_PAD_W, v2lim::MIN_PAD_H);
        if ((seen & K_INKS) && (c.inks & ~(1u << 1 | 1u << 6 | 1u << 7))) return say(c.why, c.whyCap, "%s: block %d: bad inks", c.label, bi);
        const Color edge = b.map.edge;   // parsed into the map's inks (they share the bytes)
        const Color cross = (seen & K_INKS) ? c.padInk[0] : Color{0, 0}, dot = (seen & K_INKS) ? c.padInk[1] : Color{0, 0};
        b.pad.edge = edge.kind ? edge : Color{1, R_EDGE};
        b.pad.cross = cross.kind ? cross : Color{1, R_WITCHHI};
        b.pad.dot = dot.kind ? dot : Color{1, R_GREEN};
    }
    if (b.type == B_SEAL) {   // GRIMOIRE: square, MIN..MAX_SEAL_BOX; inks ground..violet, defaulting as v2seal::defaultInks
        if (b.r.w != b.r.h) return say(c.why, c.whyCap, "%s: block %d: seal must be square", c.label, bi);
        if (b.r.w < v2lim::MIN_SEAL_BOX || b.r.w > v2lim::MAX_SEAL_BOX)
            return say(c.why, c.whyCap, "%s: block %d: seal must be %d to %d px", c.label, bi, v2lim::MIN_SEAL_BOX, v2lim::MAX_SEAL_BOX);
        if ((seen & K_INKS) && (c.inks & ~(0x3Fu << 8))) return say(c.why, c.whyCap, "%s: block %d: bad inks", c.label, bi);
        static const uint16_t kInk[6] = {R_VOID, R_BONE, R_LIVEHI, R_SWEEP, R_DIM, R_WITCH};
        Color* const ink[6] = {&b.seal.ground, &b.seal.bone, &b.seal.ember, &b.seal.blood, &b.seal.ash, &b.seal.violet};
        for (int i = 0; i < 6; ++i) if (!ink[i]->kind) *ink[i] = Color{1, kInk[i]};
    }
    const int minSide = b.type == B_GROUP ? 1 : b.type == B_PICTURE ? 1 : v2lim::MIN_BLOCK;   // picture: its art's size (assets)
    if (b.r.w < minSide || b.r.h < minSide) return say(c.why, c.whyCap, "%s: block %d: too small", c.label, bi);
    if (b.type == B_LIST) {
        if (!(seen & K_EMPTY_Y2)) b.list.empty2Y = 0xFF;
        return listRules(c, b, bi, seen);
    }
    if (b.type == B_PARA) return paraRules(c, b, bi, seen);
    if (b.textX != 0xFF && b.textX >= b.r.w) return say(c.why, c.whyCap, "%s: block %d: text_x outside the block", c.label, bi);
    // Stage 2 minor folded in (plan decision 15): text_y and the underline's x,w must fit the block (the 5x7's line).
    if (b.textY != 0xFF && b.textY + Font5x7H * (b.fit ? b.fit : b.scale) > b.r.h)
        return say(c.why, c.whyCap, "%s: block %d: text_y outside the block", c.label, bi);
    if (b.ulW && b.ulX + b.ulW > b.r.w) return say(c.why, c.whyCap, "%s: block %d: underline outside the block", c.label, bi);
    if (b.type == B_GROUP) {                       // children: relative -> absolute, and inside the group
        for (int k = bi + 1; k < n; ++k) {
            Block& ch = c.out.blocks[c.first + k];
            if (ch.r.x + ch.r.w > b.r.w || ch.r.y + ch.r.h > b.r.h) {
                if (c.d) c.d->w.failChild = (int16_t)(k - bi - 1);
                return say(c.why, c.whyCap, "%s: block %d: outside its group", c.label, k);
            }
            ch.r.x = (int16_t)(ch.r.x + b.r.x);
            ch.r.y = (int16_t)(ch.r.y + b.r.y);
            ch.group = (int16_t)at;
            if (ch.type == B_ALERT && ch.alertX < c.out.nAlertX && c.out.alertX[ch.alertX].words)   // its placed lines move with it
                for (AlertLine& l : c.out.alertX[ch.alertX].line) { l.r.x = (int16_t)(l.r.x + b.r.x); l.r.y = (int16_t)(l.r.y + b.r.y); }
        }
    }
    return true;
}

bool overlaps(const Rect16& a, const Rect16& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

// Draft mode: one top-level item of a file's "blocks" (its index: item) at blocks[c.first + n]. Kept: its blocks' origins
// are recorded (a screen's; a set's blocks are moved and cleared later, so they carry none) and true. Failing a rule (the
// item is valid JSON): recorded, everything it wrote to the Theme (blocks, strings, cells, alertX slots) undone, the item skipped and true.
// A syntax error: recorded once, the partial item undone and false (the file ends, keeping the blocks before it).
// Out of line so the Reader copy (the mark) is on the draft path's stack only.
__attribute__((noinline)) bool draftItem(Ctx& c, v2json::Reader& r, int& n, int item) {
    const v2json::Reader mark = r;
    const int at = n;
    const uint16_t strings = c.out.nStrings, cells = c.out.nCells;
    const uint8_t alertXs = c.out.nAlertX;
    c.d->w.failKey[0] = 0;
    c.d->w.failChild = -1;
    c.d->w.included = false;
    if (parseBlock(c, r, n, false)) {
        for (int j = at; !c.isSet && j < n; ++j)
            c.d->origin[c.first + j] = c.d->w.included || j == at ? Origin{(int16_t)item, -1} : Origin{(int16_t)item, (int16_t)(j - at - 1)};
        return true;
    }
    note(*c.d, c.why, c.path, c.d->w.screen, item, c.d->w.failChild, c.d->w.failKey);
    memset(c.out.blocks + c.first + at, 0, (size_t)(n - at) * sizeof c.out.blocks[0]);
    n = at;
    memset(c.out.strings + strings, 0, (size_t)(c.out.nStrings - strings));
    c.out.nStrings = strings;
    const int cellEnd = c.out.nCells < v2lim::MAX_CELLS ? c.out.nCells + 1 : v2lim::MAX_CELLS;   // readCells fills cells[nCells] first
    memset(c.out.cells + cells, 0, (size_t)(cellEnd - cells) * sizeof c.out.cells[0]);
    c.out.nCells = cells;
    memset(c.out.alertX + alertXs, 0, (size_t)(c.out.nAlertX - alertXs) * sizeof c.out.alertX[0]);   // layer 2: a dropped alert's slot
    c.out.nAlertX = alertXs;
    const bool syntax = !r.ok();
    r = mark;
    if (r.skip()) return true;                     // valid JSON (a wrong type or a too-long string counts): carry on
    if (!syntax) {                                 // a rule failed first; the syntax error later in the item is its own problem
        jsonFail(c.why, c.whyCap, c.path, r);
        note(*c.d, c.why, c.path, c.d->w.screen, item, -1, "");
    }
    return false;
}

// One screen or set file: {"bg"?: colour, "engine"?: "scan", "blocks": [...]} into blocks[c.first ...]; n = how many.
// bg and engine: screens only (null for a set).
bool blockFile(Ctx& c, const char* text, size_t len, int& n, Color* bg, uint8_t* engine) {
    v2json::Reader r(text, len);
    char key[32];
    bool sawBlocks = false, sawBg = false, sawEngine = false;
    n = 0;
    // Draft mode: a key's problem is recorded and the value skipped; a bad block is dropped (draftItem); a syntax error
    // ends the file, keeping the blocks before it.
    if (!r.objectBegin()) return jsonFail(c.why, c.whyCap, c.path, r) || caught(c, -1, -1, "");
    while (r.nextKey(key, sizeof key)) {
        const bool isBg = bg && !strcmp(key, "bg"), isEngine = engine && !strcmp(key, "engine");
        if (strcmp(key, "blocks") && !isBg && !isEngine) {
            say(c.why, c.whyCap, "%s: unknown key \"%s\"", c.path, key);
            if (!caught(c, -1, -1, key)) return false;
            r.skip();
            continue;
        }
        bool& seen = isBg ? sawBg : isEngine ? sawEngine : sawBlocks;
        if (seen) {
            say(c.why, c.whyCap, "%s: key \"%s\" twice", c.path, key);
            if (!caught(c, -1, -1, key)) return false;
            r.skip();
            continue;
        }
        seen = true;
        if (isEngine) {
            char v[16];
            if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r) || caught(c, -1, -1, key);
            static const ScreenKind kEngines[] = {C_SCAN, C_CODEX, C_ECHOES, C_OMENS, C_FILES, C_MESH, C_DOMAIN,   // 4b: omens, files; 5: mesh, domain
                                               C_MENU, C_DETAIL, C_ATTUNE, C_ASPECT};                             // 6a: menu, detail; 6b: attune, aspect
            ScreenKind e = C_N;
            for (ScreenKind k : kEngines) if (!strcmp(v, kKinds[k])) e = k;
            if (e == C_N) {
                say(c.why, c.whyCap, "%s: bad engine \"%s\" %s", c.label, v, kEngineList);
                if (!caught(c, -1, -1, key)) return false;
                continue;
            }
            *engine = e;
            continue;
        }
        if (isBg) {
            char v[16];
            if (!r.str(v, sizeof v)) return jsonFail(c.why, c.whyCap, c.path, r) || caught(c, -1, -1, key);
            if (!colourFrom(v, *bg)) {
                say(c.why, c.whyCap, "%s: bad colour \"%s\"", c.label, v);
                if (!caught(c, -1, -1, key)) return false;
            }
            continue;
        }
        if (!r.arrayBegin()) return jsonFail(c.why, c.whyCap, c.path, r) || caught(c, -1, -1, key);
        for (int item = 0; r.nextItem(); ++item) {
            if (c.d) {
                if (!draftItem(c, r, n, item)) return true;
                continue;
            }
            if (!parseBlock(c, r, n, false)) return false;
        }
        if (!r.ok()) return jsonFail(c.why, c.whyCap, c.path, r) || caught(c, -1, -1, key);
    }
    if (!r.ok() || !r.end()) return jsonFail(c.why, c.whyCap, c.path, r) || caught(c, -1, -1, "");
    if (!sawBlocks || n == 0) return say(c.why, c.whyCap, "%s: no blocks", c.label) || caught(c, -1, -1, "");
    return true;
}

int listOf(const Theme& t, int s) {   // the screen-relative index of the screen's list, or -1
    const Screen& sc = t.screens[s];
    for (int i = 0; i < sc.n; ++i) if (t.blocks[sc.first + i].type == B_LIST) return i;
    return -1;
}

// The exclusive views a tap block can show in (stage 6b plan decision 4), as a mask over the engine's views (bit i: views[i]).
// Walks the block then its group (as v2draw::shownUnder) and keeps only the views every "when" on the way allows: "V" or a
// mode inside V (viewOf) allows V alone; "!V" every view but V; any other "when" (a negated card mode, a mode with no view)
// says nothing of the view. A block shows only when all of them hold, so it can never show in a view outside the mask.
uint32_t tapViews(const Theme& t, int bi, const v2data::Mode* views, int nViews) {
    uint32_t mask = (1u << nViews) - 1;
    for (int guard = 0; bi >= 0 && bi < t.nBlocks && guard < 2; ++guard) {   // the block, then its group (groups do not nest)
        const Block& b = t.blocks[bi];
        const v2data::Mode v = v2data::viewOf((v2data::Mode)b.mode);
        for (int i = 0; v != v2data::M_NONE && i < nViews; ++i) {
            if (views[i] != v) continue;
            if (!b.modeNot) mask &= 1u << i;
            else if (b.mode == v) mask &= ~(1u << i);
        }
        bi = b.group;
    }
    return mask;
}

// The engine's exclusive views on screen sc (stage 6b plan decision 4), or 0 when it has fewer than two (every tap block
// counts: today's total).
int tapViewList(const Screen& sc, v2data::Mode (&views)[8]) {
    int nViews = 0;
    for (int m = v2data::M_NONE + 1; sc.engine < C_N && m < v2data::M_N && nViews < 8; ++m)
        if (v2data::viewOf((v2data::Mode)m) == m && v2data::engineOf((v2data::Mode)m) == sc.engine) views[nViews++] = (v2data::Mode)m;
    return nViews < 2 ? 0 : nViews;
}
// One block's tap rules (i: screen-relative); it is counted into taps, holds and perView first (only the totals read them).
bool tapBlock(const Theme& t, int s, int i, int& taps, int& holds, int (&perView)[8], const v2data::Mode* views, int nViews,
              char* why, size_t whyCap) {
    const Screen& sc = t.screens[s];
    const Block& b = t.blocks[sc.first + i];
    const bool tap = b.tap.kind || b.hold.kind;
    if (tap && b.type != B_LIST) {     // a list's rows are not in the hit list (the runner routes presses on it)
        ++taps;
        const uint32_t in = nViews ? tapViews(t, sc.first + i, views, nViews) : 0;
        for (int v = 0; v < nViews; ++v) perView[v] += (in >> v) & 1u;
    }
    holds += b.hold.kind != 0;
    if (b.type != B_LIST && (b.tap.kind == v2nav::ACT_OPEN_ROW || b.hold.kind == v2nav::ACT_OPEN_ROW))
        return say(why, whyCap, "screen \"%s\": block %d: open needs a list", sc.id, i);
    if (b.type != B_LIST && (b.tap.kind == v2nav::ACT_SELECT || b.hold.kind == v2nav::ACT_SELECT))
        return say(why, whyCap, "screen \"%s\": block %d: select needs a list", sc.id, i);
    if ((b.tap.kind == v2nav::ACT_PAGE || b.hold.kind == v2nav::ACT_PAGE) && listOf(t, s) < 0)
        return say(why, whyCap, "screen \"%s\": block %d: page needs a list", sc.id, i);
    if (b.type == B_LIST) {   // the list owns every press on it (plan decision 5): no tap block over it
        for (int j = 0; j < sc.n; ++j) {
            const Block& o = t.blocks[sc.first + j];
            if (j != i && (o.tap.kind || o.hold.kind) && overlaps(o.r, b.r))
                return say(why, whyCap, "screen \"%s\": block %d: list overlaps block %d's tap", sc.id, i, j);
        }
    }
    if (b.type == B_BUTTON && !b.tap.kind) return say(why, whyCap, "screen \"%s\": a button needs on_tap", sc.id);
    if (tap && (b.r.w < v2lim::MIN_TAP || b.r.h < v2lim::MIN_TAP)) return say(why, whyCap, "screen \"%s\": block %d: taps need 44x44", sc.id, i);
    const Action both[2] = {b.tap, b.hold};
    for (const Action& a : both) {
        const int to = v2nav::target(t, s, a);
        if (a.kind == v2nav::ACT_GO && to >= 0 && t.wraps(to) == C_DETAIL)   // stage 6a: the engine Detail too
            return say(why, whyCap, "screen \"%s\": block %d: go:detail needs a row (stage 4)", sc.id, i);
    }
    if (tap && b.group >= 0) {
        const Block& g = t.blocks[b.group];
        if (g.tap.kind || g.hold.kind) return say(why, whyCap, "screen \"%s\": a group with on_tap cannot hold taps", sc.id);
    }
    return true;
}
// The screen's totals: one on_hold, then at most MAX_TAPS (per view: the most that can show together).
bool tapTotals(const Theme& t, int s, int taps, int holds, const int (&perView)[8], int nViews, char* why, size_t whyCap) {
    const Screen& sc = t.screens[s];
    if (holds > 1) return say(why, whyCap, "screen \"%s\": more than one on_hold", sc.id);
    if (nViews) {   // the most taps that can show together
        taps = 0;
        for (int v = 0; v < nViews; ++v) taps = perView[v] > taps ? perView[v] : taps;
    }
    if (taps > v2lim::MAX_TAPS) return say(why, whyCap, "screen \"%s\": too many taps", sc.id);
    return true;
}
// The tap rules of one loaded screen (plan decision 8), run after every screen is read: each block in order, then the
// totals. Stage 6b (plan decision 4): on an engine screen with two or more exclusive views, the taps are counted per view
// (the most in any one view must fit).
bool tapRules(const Theme& t, int s, char* why, size_t whyCap) {
    v2data::Mode views[8];   // the engine's exclusive views (none off an engine screen)
    const int nViews = tapViewList(t.screens[s], views);
    int taps = 0, holds = 0, perView[8] = {};
    for (int i = 0; i < t.screens[s].n; ++i)
        if (!tapBlock(t, s, i, taps, holds, perView, views, nViews, why, whyCap)) return false;
    return tapTotals(t, s, taps, holds, perView, nViews, why, whyCap);
}
// Draft mode (plan decision 1): every block's first tap problem recorded at its origin in the screen's file, then each
// total that fails (both, when there are two holds and too many taps). Nothing is dropped.
__attribute__((noinline)) void draftTaps(const Theme& t, Draft& d, int s, char* why, size_t whyCap) {
    char path[32];
    snprintf(path, sizeof path, "screens/%.15s.json", t.screens[s].id);
    v2data::Mode views[8];
    const int nViews = tapViewList(t.screens[s], views);
    int taps = 0, holds = 0, perView[8] = {};
    for (int i = 0; i < t.screens[s].n; ++i)
        if (!tapBlock(t, s, i, taps, holds, perView, views, nViews, why, whyCap)) {
            const Origin o = d.origin[t.screens[s].first + i];
            note(d, why, path, s, o.item, o.child, "");
        }
    if (!tapTotals(t, s, taps, holds, perView, nViews, why, whyCap)) {
        note(d, why, path, s, -1, -1, "");
        if (holds > 1 && !tapTotals(t, s, taps, 0, perView, nViews, why, whyCap)) note(d, why, path, s, -1, -1, "");
    }
}
// Draft mode: every screen not reachable from start, in manifest order, in strict's words, at its file.
__attribute__((noinline)) void draftReach(const Theme& t, Draft& d, char* why, size_t whyCap) {
    bool seen[v2lim::MAX_SCREENS];
    v2nav::reachable(t, seen);
    for (int i = 0; i < t.nScreens; ++i) {
        if (seen[i]) continue;
        char path[32];
        snprintf(path, sizeof path, "screens/%.15s.json", t.screens[i].id);
        say(why, whyCap, "screen \"%s\" cannot be reached from \"%s\"", t.screens[i].id, t.screens[t.start].id);
        note(d, why, path, i, -1, -1, "");
    }
}

// The whole-set rule, per loaded screen: each engine screen once (a plain screen wraps none).
bool engineOnce(Ctx& c, const Screen& sc, bool (&used)[C_N]) {
    if (sc.engine >= C_N) return true;
    if (used[sc.engine]) return say(c.why, c.whyCap, "engine screen \"%s\" twice", kKinds[sc.engine]);
    used[sc.engine] = true;
    return true;
}

}  // namespace

void alertMinSize(int& w, int& h, bool high) { scanr::alertWordsMin(w, h, high); }

const char* kindName(ScreenKind c) { return c < C_N ? kKinds[c] : ""; }

bool kindFrom(const char* name, ScreenKind& out) {
    for (int i = 0; i < C_N; ++i) if (!strcmp(name, kKinds[i])) { out = (ScreenKind)i; return true; }
    return false;
}

bool screenHasAlert(const Theme& t, int screen) {
    if (screen < 0 || screen >= t.nScreens) return false;
    const Screen& sc = t.screens[screen];
    for (int i = 0; i < sc.n; ++i) if (t.blocks[sc.first + i].type == B_ALERT) return true;
    return false;
}

int Theme::screenFor(ScreenKind c) const {
    for (int i = 0; i < nScreens; ++i) if (wraps(i) == (int)c) return i;
    return -1;
}

bool colourFrom(const char* s, Color& out) {
    if (!strncmp(s, "mix:", 4)) {   // mix:<role>,<role>,<n>/<d>, 1 <= n < d <= 8
        char a[16], b[16];
        const char* p = s + 4;
        const char* comma = strchr(p, ',');
        if (!comma || comma - p >= (long)sizeof a) return false;
        memcpy(a, p, (size_t)(comma - p)); a[comma - p] = 0;
        p = comma + 1;
        comma = strchr(p, ',');
        if (!comma || comma - p >= (long)sizeof b) return false;
        memcpy(b, p, (size_t)(comma - p)); b[comma - p] = 0;
        p = comma + 1;
        if (!(p[0] >= '1' && p[0] <= '8') || p[1] != '/' || !(p[2] >= '1' && p[2] <= '8') || p[3]) return false;
        const int n = p[0] - '0', d = p[2] - '0';
        const int ra = pick(a, kRoles, 20), rb = pick(b, kRoles, 20);
        if (ra < 0 || rb < 0 || n >= d) return false;
        out = Color{3, (uint16_t)(ra | rb << 5 | n << 10 | (d - 1) << 13)};
        return true;
    }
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

// Draft mode: a manifest problem (its line already in why) is recorded and the load carries on (true); load() stops.
bool kept(Draft* d, const char* why, const char* key) {
    if (!d) return false;
    note(*d, why, "theme.json", -1, -1, -1, key);
    return true;
}

bool listed(const char (*names)[v2lim::MAX_FILE + 1], int count, const char* v) {
    for (int i = 0; i < count; ++i) if (!strcmp(names[i], v)) return true;
    return false;
}

// A manifest list of file names ("art", "fonts", "videos") into names[]; ext ".art"/".fnt"/".vid". Draft mode: a bad name is recorded and
// left out; false only on a syntax error.
bool fileList(v2json::Reader& r, char (*names)[v2lim::MAX_FILE + 1], uint8_t& count, int max, const char* ext, const char* kind,
              const char* tooMany, char* why, size_t whyCap, Draft* d, const char* key) {
    if (!r.arrayBegin()) return jsonFail(why, whyCap, "theme.json", r);
    while (r.nextItem()) {
        char v[32];
        if (!r.str(v, sizeof v)) return jsonFail(why, whyCap, "theme.json", r);
        if (!fileNameOk(v, ext)) {
            say(why, whyCap, "bad %s file \"%s\"", kind, v);
            if (!kept(d, why, key)) return false;
            continue;
        }
        if (listed(names, count, v)) {
            say(why, whyCap, "%s \"%s\" listed twice", kind, v);
            if (!kept(d, why, key)) return false;
            continue;
        }
        if (count >= max) {
            say(why, whyCap, "%s", tooMany);
            if (!kept(d, why, key)) return false;
            continue;
        }
        snprintf(names[count++], v2lim::MAX_FILE + 1, "%.23s", v);   // fileNameOk: <= MAX_FILE
    }
    return r.ok() || jsonFail(why, whyCap, "theme.json", r);
}

// load() with d == nullptr; loadDraft() with its Draft. Every draft catch point is behind `if (d)` (or kept()/caught(),
// which return false without one), so load() runs today's checks in today's order.
bool loadImpl(const Source& src, Theme& out, char* scratch, size_t scratchCap, char* why, size_t whyCap, Draft* dArg) {
#if UV2_DRAFT
    Draft* d = dArg;
#else
    (void)dArg;
    constexpr Draft* d = nullptr;                      // firmware: draft branches fold away
#endif
    memset(&out, 0, sizeof out);
    if (why && whyCap) why[0] = 0;
    if (!scratch || scratchCap < v2lim::MAX_SCREEN_FILE || scratchCap < v2lim::MAX_SET_FILE) {
        say(why, whyCap, "loader scratch too small");
        if (d) note(*d, why, "", -1, -1, -1, "");
        return false;
    }

    // --- manifest ---
    long n = 0;
    if (!readFile(src, "theme.json", scratch, v2lim::MAX_MANIFEST, n, why, whyCap)) {
        if (d) note(*d, why, "theme.json", -1, -1, -1, "");
        return false;
    }
    v2json::Reader r(scratch, (size_t)n);
    char key[32], start[32] = "", board[32] = "", name[32] = "", author[32] = "", menu[32] = "";
    long format = 0;
    bool sawFormat = false, sawBoard = false, sawName = false, sawAuthor = false, sawStart = false, sawScreens = false;
    bool sawSets = false, sawMenu = false, sawArt = false, sawFonts = false, sawVideos = false;
    if (!r.objectBegin()) {
        jsonFail(why, whyCap, "theme.json", r);
        if (d) note(*d, why, "theme.json", -1, -1, -1, "");
        return false;
    }
    while (r.nextKey(key, sizeof key)) {
        bool* seen = !strcmp(key, "format") ? &sawFormat : !strcmp(key, "board") ? &sawBoard
                   : !strcmp(key, "name") ? &sawName : !strcmp(key, "author") ? &sawAuthor
                   : !strcmp(key, "start") ? &sawStart : !strcmp(key, "screens") ? &sawScreens
                   : !strcmp(key, "sets") ? &sawSets : !strcmp(key, "menu") ? &sawMenu
                   : !strcmp(key, "art") ? &sawArt : !strcmp(key, "fonts") ? &sawFonts
                   : !strcmp(key, "videos") ? &sawVideos : nullptr;
        if (!seen) {
            say(why, whyCap, "unknown key \"%s\"", key);
            if (!kept(d, why, key)) return false;
            r.skip();
            continue;
        }
        if (*seen) {
            say(why, whyCap, "key \"%s\" twice", key);
            if (!kept(d, why, key)) return false;
            r.skip();
            continue;
        }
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
            if (!fileList(r, out.art, out.nArt, v2lim::MAX_ART_FILES, ".art", "art", "too many art files", why, whyCap, d, key)) {
                if (!d) return false;
                if (!r.ok()) { note(*d, why, "theme.json", -1, -1, -1, key); d->w.ended = true; break; }
            }
        } else if (seen == &sawFonts) {
            if (!fileList(r, out.fonts, out.nFonts, v2lim::MAX_FONT_FILES, ".fnt", "font", "too many fonts", why, whyCap, d, key)) {
                if (!d) return false;
                if (!r.ok()) { note(*d, why, "theme.json", -1, -1, -1, key); d->w.ended = true; break; }
            }
        } else if (seen == &sawVideos) {   // 2.0 alerts, layer 2 (plan decision 1)
            if (!fileList(r, out.videos, out.nVideos, v2lim::MAX_VIDEO_FILES, ".vid", "video", "too many videos", why, whyCap, d, key)) {
                if (!d) return false;
                if (!r.ok()) { note(*d, why, "theme.json", -1, -1, -1, key); d->w.ended = true; break; }
            }
        } else if (seen == &sawSets) {
            if (!r.arrayBegin()) {
                jsonFail(why, whyCap, "theme.json", r);
                if (!d) return false;
                note(*d, why, "theme.json", -1, -1, -1, key); d->w.ended = true; break;
            }
            while (r.nextItem()) {
                char id[32];
                if (!r.str(id, sizeof id)) break;                  // ok = r.ok() below: the syntax error
                if (!idOk(id)) {
                    say(why, whyCap, "bad set id \"%s\"", id);
                    if (!kept(d, why, key)) return false;
                    continue;
                }
                bool twice = false;
                for (int i = 0; i < out.nSets; ++i) twice = twice || !strcmp(out.sets[i], id);
                if (twice) {
                    say(why, whyCap, "set \"%s\" listed twice", id);
                    if (!kept(d, why, key)) return false;
                    continue;
                }
                if (out.nSets >= v2lim::MAX_SETS) {
                    say(why, whyCap, "too many sets");
                    if (!kept(d, why, key)) return false;
                    continue;
                }
                snprintf(out.sets[out.nSets++], sizeof out.sets[0], "%.15s", id);   // idOk: <= MAX_ID
            }
            ok = r.ok();
        } else {
            if (!r.arrayBegin()) {
                jsonFail(why, whyCap, "theme.json", r);
                if (!d) return false;
                note(*d, why, "theme.json", -1, -1, -1, key); d->w.ended = true; break;
            }
            while (r.nextItem()) {
                char id[32];
                if (!r.str(id, sizeof id)) break;                  // ok = r.ok() below: the syntax error
                if (!idOk(id)) {
                    say(why, whyCap, "bad screen id \"%s\"", id);
                    if (!kept(d, why, key)) return false;
                    continue;
                }
                bool twice = false;
                for (int i = 0; i < out.nScreens; ++i) twice = twice || !strcmp(out.screens[i].id, id);
                if (twice) {
                    say(why, whyCap, "screen \"%s\" listed twice", id);
                    if (!kept(d, why, key)) return false;
                    continue;
                }
                if (out.nScreens >= v2lim::MAX_SCREENS) {
                    say(why, whyCap, "too many screens");
                    if (!kept(d, why, key)) return false;
                    continue;
                }
                snprintf(out.screens[out.nScreens++].id, sizeof out.screens[0].id, "%.15s", id);   // idOk: <= MAX_ID
            }
            ok = r.ok();
        }
        if (!ok) {
            jsonFail(why, whyCap, "theme.json", r);
            if (!d) return false;
            note(*d, why, "theme.json", -1, -1, -1, key); d->w.ended = true;
            // draft: a half-read value is not used
            if (seen == &sawName) name[0] = 0;
            else if (seen == &sawAuthor) author[0] = 0;
            else if (seen == &sawStart) start[0] = 0;
            else if (seen == &sawMenu) { menu[0] = 0; sawMenu = false; }
            break;
        }
    }
    if (!(d && d->w.ended) && (!r.ok() || !r.end())) {
        jsonFail(why, whyCap, "theme.json", r);
        if (!kept(d, why, "")) return false;
        d->w.ended = true;
    }
    // Draft defaults when a check fails: no name or author, start 0, menu as if not given. After a syntax error (ended)
    // the checks only set those defaults: the keys after it were never read, so their problems would not be real.
    auto checked = [&](const char* k) { return (d && d->w.ended) || kept(d, why, k); };   // load(): no d, so false
    if (!sawFormat || format != 2) { say(why, whyCap, "format must be 2"); if (!checked("format")) return false; }
    if (!sawBoard || strcmp(board, "waveshare35")) { say(why, whyCap, "board must be waveshare35"); if (!checked("board")) return false; }
    if (!sawName) { say(why, whyCap, "missing \"name\""); if (!checked("name")) return false; }
    if (!sawStart) { say(why, whyCap, "missing \"start\""); if (!checked("start")) return false; }
    if (!sawScreens) { say(why, whyCap, "missing \"screens\""); if (!checked("screens")) return false; }
    // (load() has stopped by here without a name or start, so sawName / sawStart below only matter in draft mode.)
    if (sawName && !nameOk(name)) { say(why, whyCap, "bad name"); if (!checked("name")) return false; name[0] = 0; }
    if (sawAuthor && !authorOk(author)) { say(why, whyCap, "bad author"); if (!checked("author")) return false; author[0] = 0; }
    int st = -1, mn = -1;
    for (int i = 0; i < out.nScreens; ++i) {
        if (!strcmp(out.screens[i].id, start)) st = i;
        if (sawMenu && !strcmp(out.screens[i].id, menu)) mn = i;
    }
    if (sawStart && st < 0) { say(why, whyCap, "start screen \"%s\" not listed", start); if (!checked("start")) return false; }
    if (sawMenu && mn < 0) { say(why, whyCap, "menu screen \"%s\" not listed", menu); if (!checked("menu")) return false; sawMenu = false; }
    if (st < 0) st = 0;                                // draft only: load() has stopped
    snprintf(out.name, sizeof out.name, "%.20s", name);          // nameOk: <= MAX_NAME
    snprintf(out.author, sizeof out.author, "%.24s", author);    // authorOk: <= MAX_AUTHOR
    out.start = (uint8_t)st;
    if (d && !out.nScreens) return false;              // nothing to draw; the reason is already d->p[0]

    // --- set files, in manifest order: parsed to blocks[0..), then moved to the top of blocks[] ---
    Ctx c{out, "", "", true, 0, v2lim::MAX_BLOCKS, {}, {}, why, whyCap, {}, {}, {}};
#if UV2_DRAFT
    c.d = d;
#endif
    for (int i = 0; i < out.nScreens; ++i) c.ids[i] = out.screens[i].id;
    int setTotal = 0;
    for (int i = 0; i < out.nSets; ++i) {
        char path[48];
        snprintf(path, sizeof path, "sets/%s.json", out.sets[i]);
        c.path = path;
        if (!readFile(src, path, scratch, v2lim::MAX_SET_FILE, n, why, whyCap)) {
            if (!caught(c, -1, -1, "")) return false;
            c.setFirst[i] = setTotal;                  // draft: the set has no blocks
            c.setN[i] = 0;
            continue;
        }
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
        c.path = path;
        if (d) d->w.screen = (int8_t)i;
        if (!readFile(src, path, scratch, v2lim::MAX_SCREEN_FILE, n, why, whyCap)) {
            if (!caught(c, -1, -1, "")) return false;
            sc.first = out.nBlocks;                    // draft: the screen has no blocks
            sc.n = 0;
            sc.bg = Color{1, 0};
            sc.engine = C_N;
            continue;
        }
        snprintf(c.label, sizeof c.label, "screen \"%.15s\"", sc.id);
        c.first = out.nBlocks;
        sc.bg = Color{1, 0};                           // void
        sc.engine = C_N;
        int k = 0;
        if (!blockFile(c, scratch, (size_t)n, k, &sc.bg, &sc.engine)) return false;
        sc.first = out.nBlocks;
        sc.n = (uint8_t)k;
        out.nBlocks = (uint16_t)(out.nBlocks + k);
        if (!d) {
            if (!engineOnce(c, sc, used) || !engineRules(c, sc)) return false;
        } else {                                       // draft: engine-once listed (the screen kept), then draftEngine
            if (!engineOnce(c, sc, used)) caught(c, -1, -1, "engine");
            draftEngine(c, sc);
        }
    }
    if (setTotal) memset(out.blocks + c.cap, 0, (size_t)setTotal * sizeof out.blocks[0]);
    for (int k = 0; k < C_N; ++k)
        if (!used[k]) {
            say(why, whyCap, "engine screen \"%s\" missing", kKinds[k]);
            if (!d) return false;
            note(*d, why, "", -1, -1, -1, "");         // draft: each one, naming no file (a screen to add, or an engine key)
        }
    out.menu = (uint8_t)(sawMenu ? mn : out.screenFor(C_MENU));
    // --- navigation: tap rules per screen in manifest order, then reachability ---
    // (draft: menu is 0xFF, no screen, when the menu engine screen is missing and no "menu" key names one)
    if (d) {                                           // draft: every problem listed, nothing dropped
        for (int i = 0; i < out.nScreens; ++i) draftTaps(out, *d, i, why, whyCap);
        draftReach(out, *d, why, whyCap);
        return true;
    }
    for (int i = 0; i < out.nScreens; ++i)
        if (!tapRules(out, i, why, whyCap)) return false;
    const int lost = v2nav::unreachable(out);
    if (lost >= 0)
        return say(why, whyCap, "screen \"%s\" cannot be reached from \"%s\"", out.screens[lost].id, out.screens[out.start].id);
    return true;
}

}  // namespace

bool load(const Source& src, Theme& out, char* scratch, size_t scratchCap, char* why, size_t whyCap) {
    return loadImpl(src, out, scratch, scratchCap, why, whyCap, nullptr);
}

#if UV2_DRAFT
bool loadDraft(const Source& src, Theme& out, char* scratch, size_t scratchCap, Draft& d) {
    d.n = 0;
    d.more = false;
    for (Origin& o : d.origin) o = Origin{-1, -1};
    d.w = DraftWork{};
    char why[sizeof d.p[0].reason];                    // here, not in loadImpl: load() keeps today's stack
    return loadImpl(src, out, scratch, scratchCap, why, sizeof why, &d);
}
#endif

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
