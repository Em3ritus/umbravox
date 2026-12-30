// theme.h -- the parsed form of an UMBRAVOX 2.0 (format 2) theme, and its loader.
//
// A theme is a folder: theme.json (the manifest) and screens/<id>.json, one per
// screen (docs/v2/format.md). load() reads them through a Source, validates
// everything and fills one compact Theme (PSRAM on the device). It runs once at
// boot; nothing parses JSON per frame. Untrusted input: any problem refuses the
// whole theme with a one-line reason, and the device uses the built-in theme.
//
// Block types: text, value, picture, button and group are the stage-2 blocks; count, badge, channel, radar and
// spectrum are Scan's parts, allowed only on a screen with "engine": "scan" (stage 3; docs/v2/format.md).
// Stage 4: list draws a list source's visible rows through a row
// template (cells in Theme::cells), on the codex or echoes engine screen. Shared chrome sets are copied into screens at load.
// Stage 4b: "omens" and "files" engine screens; para draws a para source's firmware multi-line text, paged; any block
// may name a screen mode ("when"), shown only while the mode is on (or off, "!"). Stage 5: "mesh" and "domain" engine
// screens; map draws Domain's map (v1's domr::drawMap) in its rect, on the domain engine screen only; para "fit": true.
// Stage 6a: "menu" and "detail" engine screens; chart draws Detail's RSSI
// history (v1's detr::drawChart) in its rect, on the detail engine screen only; a value's "clip"; the "band" ink.
// Stage 6c: the loader refuses the retired "classic" block; each screen is an engine screen (ScreenKind, in
// uinav::Screen order; ui/v2/runner.h asserts the match) or a plain block screen.
// 2.0 alerts: alert draws the alert takeover in its rect, on the scan engine screen only, while its "when" (one of the four
// scan.alert modes) is on; "rite" or "clip" (a listed picture), not both.
// 2.0 alerts, layer 2: or "video" (a listed video, played 2x: its frames are the rect halved), with "in"/"out" transitions
// (alertfx::Fx, ui/alert_fx.h) and their lengths "in_ms"/"out_ms"; such a block holds a Theme::alertX slot. Its "words"
// place the five alert lines (eye, name, why, device, conf), each in a rect with an optional font and plate.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "limits.h"

// Draft mode (loadDraft and its work) is compiled in for the host tests and the designer's WebAssembly and out of the
// firmware, which never calls it. Override with -DUV2_DRAFT=0/1.
#ifndef UV2_DRAFT
#ifdef ESP_PLATFORM
#define UV2_DRAFT 0
#else
#define UV2_DRAFT 1
#endif
#endif

namespace v2theme {

enum ScreenKind : uint8_t { C_SCAN, C_DOMAIN, C_CODEX, C_MENU, C_MESH, C_OMENS, C_ECHOES, C_ATTUNE, C_ASPECT, C_DETAIL, C_FILES, C_N };
const char* kindName(ScreenKind c);                 // "scan" ... "files"; "" for C_N
bool kindFrom(const char* name, ScreenKind& out);
// The engines a screen's "engine" key accepts, as the loader's bad-engine refusal lists them (one text: tests read it too).
inline constexpr char kEngineList[] = "(scan,codex,echoes,omens,files,mesh,domain,menu,detail,attune,aspect)";

// B_NONE (0) is never loaded: the retired classic slot, kept so block type numbers stay as before 6c.
enum BlockType : uint8_t { B_NONE,
                           B_TEXT, B_VALUE, B_PICTURE, B_BUTTON, B_GROUP,
                           B_COUNT, B_BADGE, B_CHANNEL, B_RADAR, B_SPECTRUM,     // stage 3: Scan's parts (engine screen only)
                           B_LIST,                                              // stage 4: a list source's rows
                           B_PARA,                                              // stage 4b: a para source's lines, paged
                           B_MAP,                                               // stage 5: Domain's map (domain screen only)
                           B_CHART,                                             // stage 6a: Detail's chart (detail screen only)
                           B_TOUCHPAD,                                          // stage 6b: Aspect's touch-test pad (aspect screen only)
                           B_ALERT,                                             // 2.0 alerts: the alert takeover (scan screen only)
                           B_SEAL,                                              // GRIMOIRE: the live seal (scan screen only)
                           B_EM3 };                                             // EM3RITUS: a living part (Block::part, a v2em3::Part)
// An alert block's rite when the theme names none: today's choice (the Aspect theme and its alert style, scanr::riteFor).
// Any other value is a scanr::Rite (ui/scan_alert.h; this header does not include it).
constexpr uint8_t kRiteTheme = 0xFF;
// The smallest rect an alert block may have: what the words need (the eye, the threat name, three detail lines) in the
// LOW/MED layout, or with high the HIGH layout (a block whose when can be on at HIGH: scan.alert, scan.alert.high; ruling
// R3), from the drawing's own metrics (scanr::alertWordsMin in ui/scan_alert.h). Defined in loader.cpp.
void alertMinSize(int& w, int& h, bool high);

struct Rect16 { int16_t x, y, w, h; };
// 2.0 alerts, layer 2: an alert block's placed words, one line each (font 0xFF = the built-in 5x7, else Theme::fonts), and
// its video and transitions (video 0xFF none, else Theme::videos; fxIn/fxOut alertfx::Fx; inMs/outMs 100..3000; words: the
// five lines are placed, else layer 1's layout). Only an alert block with a video or words has one (Block::alertX).
enum AlertLineId : uint8_t { AW_EYE, AW_NAME, AW_WHY, AW_DEVICE, AW_CONF, AW_N };
// The "words" keys of the lines, in AlertLineId order. A line's rect is in its block's space (a group child's: the group's,
// made the screen's with the block's); the eye is a rune and draws in no font.
constexpr const char* kAlertLineName[AW_N] = {"eye", "name", "why", "device", "conf"};
struct AlertLine { Rect16 r; uint8_t font; bool plate; };
struct AlertX { uint8_t video, fxIn, fxOut; uint16_t inMs, outMs; bool words; AlertLine line[AW_N]; };
// kind 0 none, 1 role (themepack::Role), 2 RGB565 (as uieng::ColorRef), 3 mix (stage 4: "mix:a,b,n/d" = Canvas::mix of two
// roles, v = a | b << 5 | n << 10 | (d - 1) << 13), 4 the row's colour (a cell only: "band" on Codex = domr::bandColor,
// "conf" on Omens = v1's confidence colour; stage 4b), 5 the Detail scene's band colour (stage 6a, plan decision 3: "band" as a
// block's ink, on the detail engine screen only; domr::bandColor of the scene's band).
struct __attribute__((packed)) Color { uint8_t kind; uint16_t v; };   // packed (3 bytes): the Theme stays within 64 KB
enum Align : uint8_t { AL_LEFT, AL_CENTER, AL_RIGHT };
enum VAlign : uint8_t { VA_TOP, VA_MIDDLE, VA_BOTTOM };
enum Show : uint8_t { SH_TEXT, SH_TITLE, SH_BATTERY, SH_SD, SH_POI, SH_REC };
enum Icon : uint8_t { IC_NONE, IC_MENU };
enum UnderWhen : uint8_t { UW_NEVER, UW_ALWAYS, UW_ON, UW_SELECTED };
enum Tone : uint8_t { T_NEUTRAL, T_GOOD, T_WARN, T_OFF, T_ON, T_ALERT, T_N };
struct Action { uint8_t kind; uint8_t arg; };        // kinds: v2nav::ActionKind; 0 = none
struct Look { Color bg, ink, edge; };                // a button's pressed/selected/disabled look; kind 0 = the normal one
struct Frame9 { uint8_t art; uint8_t slice[4]; };    // art 0xFF = none; slice l,t,r,b

// One block. r is absolute (group children resolved). str indexes Theme::strings (text, a value's template,
// a button's label; 0xFFFF none). group: the theme-wide block index of the group holding it, or -1.
// font 0xFF = the built-in 5x7, else an index into Theme::fonts; art (picture) indexes Theme::art.
// The underline is 2 px at r.y + ulY: label-wide under the label, or at r.x + ulX, ulW wide when ulW > 0.
struct Block {
    BlockType type; Rect16 r; int16_t group; uint16_t str;
    uint8_t source, show, icon, font, scale, fit;
    Align align; VAlign valign; uint8_t art;
    Color bg, ink;
    uint8_t textY;                                   // text_y: the text's top from r.y (overrides valign); 0xFF none
    int8_t ulY; uint8_t ulX; uint16_t ulW; Color ulInk; UnderWhen ulWhen;   // ulW 0: label-wide at the label's x
    Frame9 frame; Action tap, hold;
    Color accent;                                    // count: the accent bar (default magenta / ice / green by source)
    // Stage 4. textX: the text's left from r.x (overrides align); 0xFF none. A button's 1 px edge and its disabled look
    // (its action can do nothing now). A list: row_h, its cells Theme::cells[firstCell .. +nCells); its empty-list
    // words' top from r.y is textY (0xFF: the middle).
    uint8_t textX;
    // A value's tones, a button's looks, a list's extensions and a para's keys never meet (each key is allowed on one
    // type only): they share the bytes, so the Theme stays within 64 KB (sim/test_v2_loader theme_size).
    union {
        // value: its tones; clip (stage 6a, plan decision 1): before fit, a text longer than clip chars becomes its first
        // clip - 3 chars and "..." (0: none; else 4..95).
        struct { Color tone[T_N]; uint8_t clip; } value;
        struct { Look pressed, selected, disabled; Color edge; };   // button
        // list (stage 4b, plan decisions 5, 7): the empty words' second line top from r.y (0xFF none) and ink (kind 0:
        // the block's ink); the scrollbar: its left is x px from the list's right edge, w 1..4 wide, the list's height.
        struct { uint8_t empty2Y; Color ink2; struct { int8_t x; uint8_t w; Color track, thumb; bool on; } bar; } list;
        // para (stage 4b, plan decision 2): line height 8..64, lines per page 1..16, the text's left from r.x (and right
        // margin); each line is aligned on its own by the block's align (left by default for a para) between the margins.
        // Stage 5 (plan decision 5): fit ("fit": true): each line at scanr::fitScale(line, r.w - 2 * textX, scale).
        struct { uint8_t lineH, lines, textX; bool fit; } para;
        // map (stage 5, plan decision 9): its inks ("inks": {...}), each defaulting to v1's: the panel, its frame, the
        // lattice, the rings and crosshair (edgeLit), the range label (text) and the N and counts (dim).
        struct { Color panel, edge, grid, ring, text, dim; } map;
        // chart (stage 6a, plan decision 4): its inks ("inks": {...}), each defaulting to v1's: the panel, its frame and
        // reference lines (edge), and NO HISTORY (text). The bars are the scene's band colour.
        struct { Color panel, edge, text; } chart;
        // touchpad (stage 6b, plan Names): its inks ("inks": {...}), each defaulting to v1's (aspr::drawPad): the frame (edge),
        // the crosshair (witchHi) and the touch dots (green).
        struct { Color edge, cross, dot; } pad;
        // seal (GRIMOIRE): its inks ("inks": {...}), each defaulting to v2seal::defaultInks: ground void, bone bone, ember
        // liveHi, blood sweep, ash dim, violet witch.
        struct { Color ground, bone, ember, blood, ash, violet; } seal;
    };
    uint8_t rowH, nCells;
    uint16_t firstCell;
    uint8_t mode;                                    // stage 4b: v2data::Mode ("when"); v2data::M_NONE (0) = always shown
    bool modeNot;                                    // "!": shown while the mode is off
    // 2.0 alerts: an alert block's rite (kRiteTheme, else a scanr::Rite value); its clip is art (the picture index, 0xFF none).
    uint8_t rite;
    uint8_t alertX;                                  // layer 2: its Theme::alertX slot, 0xFF none (any block but an alert with video/words)
    uint8_t part;                                    // em3: its v2em3::Part
};
// One cell of a list's row template, placed relative to the row. field / when: an index into the list source's fields
// (v2data::fieldName), 0xFF none. when: drawn only when that field reads non-empty / true (whenNot: empty / false).
// skipFirst: not on the first visible row (dividers). text: scale or fit, wrap 1..2 lines (split by domr::nameBreak),
// align; meter: lit ink, off. before (text only; a text field of the same source, 0xFF none): right-aligned to end gap
// px (0..32, default 8) left of where that field's right-aligned text starts in the same rect (stage 4b, decision 6).
// EM3RITUS: tally: a meter of six marks (bar, bar, dot) for a signal; sigil: the small sigil, burning as strong as the row's
// confidence. font: the cell's Theme::fonts index (0xFF: the list's). fade: an Echoes name dims as it ages.
enum CellKind : uint8_t { CK_TEXT, CK_BOX, CK_FRAME, CK_METER, CK_TALLY, CK_SIGIL };
struct Cell { CellKind kind; uint8_t field, when; bool skipFirst; Rect16 r; uint8_t scale, fit, wrap; Align align; Color ink, off;
              bool whenNot; uint8_t before, gap, font; bool fade; };
// blocks[first .. first+n). engine: C_N (a plain block screen), or the ScreenKind an engine screen stands for ("engine":
// "scan" ... "files", kEngineList).
struct Screen { char id[v2lim::MAX_ID + 1]; uint16_t first; uint8_t n; Color bg; uint8_t engine; };

struct Theme {
    char name[v2lim::MAX_NAME + 1];
    char author[v2lim::MAX_AUTHOR + 1];
    uint8_t nScreens, start;
    uint16_t nBlocks;
    Screen screens[v2lim::MAX_SCREENS];
    Block blocks[v2lim::MAX_BLOCKS];
    char strings[v2lim::MAX_STRINGS];
    uint16_t nStrings;
    uint8_t menu, nArt, nFonts, nSets;
    char sets[v2lim::MAX_SETS][v2lim::MAX_ID + 1];  // set ids (their blocks are copied into screens at load)
    char art[v2lim::MAX_ART_FILES][v2lim::MAX_FILE + 1];
    char fonts[v2lim::MAX_FONT_FILES][v2lim::MAX_FILE + 1];
    char videos[v2lim::MAX_VIDEO_FILES][v2lim::MAX_FILE + 1];   // 2.0 alerts, layer 2: "videos" (video/<name>.vid)
    uint8_t nVideos, nAlertX;
    AlertX alertX[v2lim::MAX_ALERT_X];             // alert blocks with a video or words (Block::alertX)
    Cell cells[v2lim::MAX_CELLS];                   // list row templates (stage 4)
    uint16_t nCells;
    int screenFor(ScreenKind c) const;              // the screen that wraps c (wraps(i) == c), or -1
    int wraps(int s) const {                        // the ScreenKind a screen stands for (its engine), or -1
        return s >= 0 && s < nScreens && screens[s].engine < C_N ? screens[s].engine : -1;
    }
    const char* str(uint16_t i) const { return i < nStrings ? strings + i : ""; }
};

// 2.0 alerts: screen `screen` holds an alert block (its groups' children included). A Scan screen without one keeps
// today's v1 takeover (spec loader rule 3); false for an out-of-range screen.
bool screenHasAlert(const Theme& t, int screen);

// A colour: a v1 role name ("void" ... "red", themepack::ROLE_KEYS), "#rrggbb" or "mix:<role>,<role>,<n>/<d>"
// (1 <= n < d <= 8). "band" (a cell's, or a block's ink) is read by the loader, not here.
bool colourFrom(const char* s, Color& out);

// Reads a theme-relative file ("theme.json", "sets/<id>.json", "screens/<id>.json") into buf.
// Returns the bytes read, -1 when the file is missing, -2 when it is larger than cap.
using ReadFn = long (*)(void* ctx, const char* path, char* buf, size_t cap);
// A file's size in bytes, or -1 when it is missing (art, fonts and videos are measured before they are read).
using SizeFn = long (*)(void* ctx, const char* path);
struct Source { ReadFn read; void* ctx; SizeFn size; };   // size: nullptr for the built-in theme (it has no assets)

// scratchCap must be at least v2lim::MAX_SCREEN_FILE. out is fully rewritten.
// On false, why holds one NUL-terminated line (truncated to whyCap).
bool load(const Source& src, Theme& out, char* scratch, size_t scratchCap, char* why, size_t whyCap);

// Draft mode (the web designer only; nothing on the device calls it). The same rules in the same code as load(), but
// each problem is recorded and the load carries on. Only load() decides whether a theme is accepted.
constexpr int kMaxProblems = 64;
struct Problem {
    char file[32];      // "theme.json", "screens/<id>.json", "sets/<id>.json", "art/<f>" ; "" when the reason names no file
    int8_t screen;      // Theme screen index, -1 for the manifest and sets
    int16_t item;       // top-level index in the file's "blocks" array, -1 for a file- or theme-level problem
    int16_t child;      // index inside that item's group, -1 otherwise
    char key[16];       // the key being read when the rule failed; "" for rules checked after a block's keys
    char reason[160];   // exactly the line strict load would give
};
struct Origin { int16_t item, child; };   // per Theme block: where it came from in its file (-1, -1 for none)
// The loader's working state during a draft load (not for the caller). It lives here, not in the loader's per-file
// context, so load() pays nothing on the stack for draft mode.
struct DraftWork {
    int8_t screen = -1;       // the file's Theme screen index (-1 for a set)
    int16_t failChild = -1;   // the child (index in its group) a block rule failed in, or -1
    bool included = false;    // the item just parsed was an include (its copies' origin)
    bool ended = false;       // a syntax error ended the manifest (already recorded)
    char failKey[16] = {};    // the key being read when a block rule failed
};
struct Draft { Problem p[kMaxProblems]; uint8_t n; bool more; Origin origin[v2lim::MAX_BLOCKS]; DraftWork w; };
// Checks every rule load() checks, in the same order, records each problem instead of stopping, and fills out with
// everything that can be drawn. True when out is drawable (theme.json read as an object and at least one screen listed);
// false otherwise, with the reason in d.p[0]. Never decides acceptance: only load() does.
#if UV2_DRAFT
bool loadDraft(const Source& src, Theme& out, char* scratch, size_t scratchCap, Draft& d);
#endif

// The manifest's top-level "format" integer; 0 when absent or unreadable.
int formatOf(const char* json, size_t n);

}  // namespace v2theme
