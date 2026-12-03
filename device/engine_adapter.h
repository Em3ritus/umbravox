// Shared native UI device adapter for Waveshare and NM-CYD-C5 engine targets.
// Every screen uses layout(W,H), full-panel hit geometry and bounded rendering.
// Legacy targets without UMBRAVOX_SCAN_ENGINE retain their canvas renderer.
// Physical display, GPS, backlight and touch controllers remain board-specific.
#pragma once
#include <stdint.h>
#include "../ui/model.h"
#include "../ui/nav.h"
#include "../ui/scan_render.h"     // scanr::GnssFix, scanr::Rec
#include "../ui/scan_present.h"    // scanpres::PresentMetrics

class Arduino_TFT;
namespace codr { struct CodexScene; }
namespace echr { struct EchoScene; }
#if defined(UMBRAVOX_V2)
#include "../ui/v2/data.h"         // v2data::Scenes (V2Hooks::snapshot)
#endif

#include "../ui/alert_repeat.h"

namespace engineadapter {

void begin(Arduino_TFT* gfx, int W, int H);

// ui::Screen <-> uinav::Screen (as an int), the mapping the adapter uses itself. For the 2.0 runner (device/v2dev.cpp).
uint8_t uiScreenOf(int navScreen);
int navScreenOf(uint8_t uiScreen);

// Transition events for the CURRENT screen. uiScreen is a ui::Screen; enter()
// makes it current, forces a full native repaint and gates touch until done.
void enter(uint8_t uiScreen);
void wake();
void themeChanged();
void cancelInput();
void invalidatePanel();
void leave();                      // left the engine (to legacy/animation): clear panel

bool acceptsTouch();
bool pending();

// Project live ui::State into the current screen's Store and commit the stable
// snapshot (fills back buffer, diffs, invalidates changed bands, swaps in).
void snapshot(const ui::Nav& nav, const ui::State& s, const scanr::GnssFix& gps,
              scanr::Rec rec, bool hasCell, int batt, uint32_t now, bool pmuOk, bool charging);

// Render at most budgetStrips strips of the current screen; true when a full
// frame just completed.
bool service(int budgetStrips);

// Drain retained press events against the current screen's hit geometry, in panel
// coordinates. Routes through uinav::Router and writes the result back into
// nav + set + the request flags the device loop already consumes. Returns true
// when the screen changed.
bool dispatchTouch(ui::Nav& nav, ui::Settings& set, const ui::State& s);

// Alert repeats (ui/alert_repeat.h). The table lives in PSRAM past the back frame (the ws-c5-35-engine .dram0.bss is
// at its cap); null when there is no PSRAM frame, and then every alert shows as before. A tap-dismiss starts that
// device's cooldown here. A new alert episode clears tap-dismiss, so a drone that never leaves still shows its
// 20-min re-alert after an earlier tap.
alertrepeat::Table* alertRepeatTable();
void alertNewEpisode();

void serviceSettings(); // apply staged hardware settings outside the input-dispatch stack

void sampleCapture(uint32_t capFrames, uint32_t capUniq, uint32_t bleReports);
const scanpres::PresentMetrics& metrics();
void clearMetrics();

// FRAMELOG (plan 5c, the designer's speed meter calibration): one record per finished SCAN frame. Off by default;
// the accumulators live in PSRAM next to the back frame (no internal RAM). Unavailable without the PSRAM frames.
struct FrameRec { uint32_t drawn, pushed, us, gapMs; int8_t alert; uint32_t composeUs; int8_t screen; bool v2; };   // alert: shown conf, -1 none; screen: uinav::Screen; v2: a v2-owned frame (the [fv2] line)
void frameLog(bool on);            // no effect without the PSRAM frames (frameLogOn() stays false)
bool frameLogOn();
bool takeFrame(FrameRec& out);     // true once per finished frame while on (Scan frames, and v2-owned frames on any screen)
void v2Redraw(bool on, int y0 = 0, int y1 = 0, int x0 = 0, int x1 = 0, int parts = 1);   // bench only (off at boot, not saved): repaint the v2-owned screen again as soon as a frame finishes; y1 > y0: only rows y0..y1-1 (a band; x1 > x0: only its columns x0..x1-1, a rect), else the whole screen
bool v2RedrawOn();
void v2Sweep(bool animate);   // bench only (on at boot, not saved): false freezes the Scan radar sweep so its rect repaints are the same pixels

#if defined(UMBRAVOX_V2)
// The 2.0 runner's hooks (device/v2dev.cpp). Blocks draw over each v1 strip (the fallback) before it is staged; the runner's
// own dirty rows are composed in service(); its hits join the screen's list, and a committed "v2" hit is translated
// before the router sees it. v1Chrome: today's chrome must show (the Scan alert takeover, or a v1 layout pack).
// Every screen is drawn whole by the runner outside the fallback: the v1 engine keeps committing (scene, fx
// history, touch gate) but its schedule is drained without drawing, and service() composes the runner's regions
// (compose, regions).
// Stage 4: an engine Codex/Echoes is projected with the runner's listRows(); a queued press on its list is the runner's
// (listPress), its row taps (takeListTap) take the same path as a hit and its drags move nav.scroll (takeScroll);
// "v2-page" pages by listRows(); touch waits for the runner's entry frame (entryShown, stage-3 minor M6).
// Stage 4b: the same for an engine Omens/Files (listRows() also while the list is hidden by its mode); AlertPage pages
// an open detail by the para block (paraLines, paraCols); a Files row tap selects by v2run::fileSelectIndex.
// Stage 5: an engine Mesh/Domain is served to the runner (Scenes::mesh/domain); Domain is projected with the theme's
// list rows and its map block's radius (mapRadius).
// Stage 6a: an engine Menu/Detail is served to the runner too (Scenes::menu/detail); their projections are v1's.
struct V2Hooks {
    // after every snapshot(); scenes: each engine screen's served scene, on that screen only (null elsewhere)
    // omenOffset: State::omenScroll (omens.rows' page offset)
    void (*snapshot)(const scanr::ChromeState& c, const v2data::Scenes& scenes, int omenOffset, bool v1Chrome);
    void (*over)(scanr::S& s, bool v1Chrome);                        // after the v1 composeStrip (the fallback), before staging
    bool (*pending)();
    scanpres::StripScheduler::Slice (*nextSlice)(int budget);        // the runner's dirty rows
    void (*hits)(uieng::HitList& h, bool v1Chrome);                  // after scanpres::recordingHits
    bool (*tap)(int payload, uieng::Hit& out, bool& moved);          // a committed "v2" hit; false: no v1 hit; moved: the runner changed screen
    bool (*hold)(bool v1Chrome, uieng::Hit& out);                    // replaces the fixed bridge-hold hit
    bool (*engine)();                                                // the current screen stands for a v1 screen it draws itself
    int (*regions)(uieng::Rect* out, int cap);                       // the runner's column regions (0: whole rows)
    void (*compose)(scanr::S& s);                                    // one strip (or region) of a screen the runner draws
    bool (*listPress)(int x, int y);                                 // a queued press landed on the screen's list: the runner's
    int (*takeScroll)();                                             // list rows to scroll (signed, clamped)
    bool (*takeListTap)(uieng::Hit& out);                            // a row tapped on lift: OpenDeviceDetail with its key
    int (*listRows)();                                               // the list's visible rows on a screen the runner owns, else 0
    bool (*entryShown)();                                            // the runner's entry frame was handed out
    int (*paraLines)();                                              // the shown para block's lines per page (Omens' detail), else 0
    int (*paraCols)();                                               // its columns, else 0
    int (*mapRadius)();                                              // stage 5: the shown map block's radius (Domain), else 0
    void (*invalidate)();                                            // stage 6b: repaint the whole screen (a palette change)
    bool (*padRect)(uieng::Rect& out);                               // stage 6b: Aspect's touch-test rect when the runner owns the screen
                                                                     // (its touchpad block's, or zero: none); false keeps out (l.pad)
    void (*invalidateRect)(int x0, int y0, int x1, int y1, int parts);          // bench: repaint columns x0..x1-1 of rows y0..y1-1 only (V2REDRAW 1 y0 y1 [x0 x1 [n]]; n equal column regions)
    bool (*alertBlocks)();                                           // 2.0 alerts: the runner is on its Scan screen and it has an alert block (it draws
                                                                     // the alert itself); false keeps today's v1 takeover (the fallback)
};
void setV2(const V2Hooks* h);   // nullptr: today's behaviour
#endif

}  // namespace engineadapter
