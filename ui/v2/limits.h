// limits.h -- fixed limits for UMBRAVOX 2.0 theme files (docs/v2/format.md).
//
// PROVISIONAL (stage 1): chosen to be comfortably inside PSRAM and the loader's
// one scratch buffer. They are replaced by measured numbers once real blocks
// exist (spec: "limits ... chosen from PSRAM and speed measurements"), and the
// submission pipeline will read the same values.
#pragma once

namespace v2lim {
constexpr int PANEL_W = 480;                 // Waveshare 3.5" landscape
constexpr int PANEL_H = 320;
constexpr unsigned MAX_MANIFEST = 8192;      // theme.json bytes
constexpr unsigned MAX_SCREEN_FILE = 16384;  // screens/<id>.json bytes (also the loader's scratch size)
constexpr int MAX_SCREENS = 32;
constexpr int MAX_BLOCKS_PER_SCREEN = 96;   // stage 6b: Attune and Aspect as blocks (was 64)
constexpr int MAX_BLOCKS = 1024;             // per theme (stage 6b; was 512). Theme and the runner state live in PSRAM
constexpr int MAX_ID = 15;                   // screen id chars: [a-z0-9_]
constexpr int MAX_NAME = 20;                 // as v1 (limits.json MAX_NAME)
constexpr int MAX_AUTHOR = 24;               // as v1 (limits.json MAX_AUTHOR)
// Stage 2 (plan decision 13), also provisional.
constexpr int MAX_STRINGS = 8192;            // string pool per theme (texts, templates, labels, each + NUL)
constexpr int MAX_TEXT = 31;                 // one string's characters (printable ASCII)
constexpr int MAX_SETS = 4;
constexpr unsigned MAX_SET_FILE = 16384;     // sets/<id>.json bytes
constexpr int MAX_ART_FILES = 16;
constexpr int MAX_FONT_FILES = 4;
constexpr int MAX_FILE = 23;                 // art/font/video file name chars: [a-z0-9_-]{1,19} + ".art"/".fnt"/".vid"
constexpr int HISTORY = 8;                   // back stack depth
constexpr int MIN_TAP = 44;                  // a block with on_tap/on_hold
constexpr int MAX_TAPS = 22;                 // tap blocks on every screen (uieng::HitList holds 22); stage 6b (plan
                                             // decision 4): on an engine screen with exclusive views (v2data::viewOf),
                                             // the most in any one view
// Stage 3: the radar block is square, radius 24..102 (today's limits: fr = (side - 5) / 2).
constexpr int MIN_RADAR_BOX = 53;
constexpr int MAX_RADAR_BOX = 209;
constexpr int MIN_SEAL_BOX = 120;            // GRIMOIRE: a seal block's side (square), as v2seal::MIN_SIDE..MAX_SIDE
constexpr int MAX_SEAL_BOX = 300;
constexpr int MIN_BLOCK = 8;                 // other blocks' minimum w and h (group 1x1; picture = its art)
// Stage 4: list row templates (plan decision 10).
constexpr int MAX_CELLS = 256;               // cells per theme (Theme::cells)
constexpr int MAX_ROW_CELLS = 12;            // cells per list
constexpr int MIN_ROW_H = 12;
constexpr int MAX_ROW_H = 160;
constexpr int MAX_LIST_ROWS = 8;             // visible rows (at most the source's window too)
// Stage 4b (plan decisions 2, 6, 7).
constexpr int MIN_LINE_H = 8;                // a para block's line height
constexpr int MAX_LINE_H = 64;
constexpr int MAX_PARA_LINES = 16;           // a para block's lines per page
constexpr int MAX_CELL_GAP = 32;             // a cell's "gap" before another field
constexpr int MAX_SCROLLBAR_W = 4;
// Stage 5 (plan decision 9): the map block's size. The narrowest v1 map is 104 wide (uieng::domain below 352 px of
// body). Height: domr::radarGeom gives r = min(w, h - 28) / 2 - 5; at h 80 that is 21 (rings 7/14/21), the GPS and
// NO LOCATIONS words (rows cy + 12 to cy + 20) still end above the range label (h - 10), which needs h > 60, and v1's
// smallest map is 88 tall (CYD 320x240). The most: the body (464 x 216, uieng::chrome at 480x320).
constexpr int MIN_MAP_W = 104;
constexpr int MIN_MAP_H = 80;
constexpr int MAX_MAP_W = 464;
constexpr int MAX_MAP_H = 216;
// Stage 6a (plan decisions 1, 4): the chart block's least height (v1's narrow-panel spark is 16 tall: uieng::detail) and a
// value's clip (a char count; clip - 3 chars then "...").
constexpr int MIN_CHART_H = 16;
constexpr int MIN_CLIP = 4;
constexpr int MAX_CLIP = 95;
// Stage 6b (plan Names): the touchpad block's least size.
constexpr int MIN_PAD_W = 64;
constexpr int MIN_PAD_H = 64;
// 2.0 alerts, layer 2 (plan decisions 1, 2, 4): an alert block's video (video/<name>.vid, listed in "videos"), all of a
// theme's videos together in bytes (measured on the Waveshare 2026-12-09: free PSRAM with a pack's radar clip and alert sound
// loaded, less a 1 MiB margin, rounded down to 64 KiB; docs/design-notes.md), the alert blocks
// with a video or words (each holds a Theme::alertX slot), and a transition's length in ms.
constexpr int MAX_VIDEO_FILES = 4;
constexpr unsigned MAX_VIDEO_TOTAL = 393216;
constexpr int MAX_ALERT_X = 8;
constexpr int MIN_FX_MS = 100;
constexpr int MAX_FX_MS = 3000;
}  // namespace v2lim
