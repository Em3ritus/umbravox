// draw.h -- drawing UMBRAVOX 2.0 blocks into a strip (docs/v2/format.md, "Blocks").
//
// Every block draws through clipTo(strip, its rect), so nothing it draws lands outside its rect
// (the per-block present step pushes only changed blocks' rows; a pixel outside would go stale).
// Colours are resolved at draw time (a role through today's palette, so palette packs still
// recolour). Integer maths only: the C5 has no FPU (`make -C sim v2-nofloat-check`).
//
// The firmware indicators (a value block's `show`) draw exactly what v1.4's drawChrome draws for
// that piece, at the same offsets from the block's rect, so the built-in header and footer
// rebuilt from blocks are pixel-identical.
#pragma once
#include <stdint.h>
#include "em3.h"
#include "theme.h"
#include "data.h"
#include "../scan_render.h"
#include "../alert_fx.h"

namespace seal { struct State; }   // ../seal_present.h (the Grimoire seal's state machine)

namespace v2draw {

// What the runner's present step computed for one block (values are formatted there, once).
// motion: what the block moves on its own (a radar's sweep), signed apart from sig; at: the clock its pixels were drawn at.
// disabled: a button whose action can do nothing now (stage 4: page:prev at the top, page:next at the end).
// text: 95 chars (stage 6a): a clip of at most MAX_CLIP 95, and an unclipped line keeps more than the 80 chars of the 480-px
// panel at scale 1, so a Detail line is never cut before it leaves the panel. The runner's 64 states are in PSRAM (v2dev Live).
constexpr int TEXT_CAP = v2lim::MAX_CLIP + 1;
// videoClock/videoMs (2.0 alerts, layer 2): a video alert block's video clock, set by the runner (it runs on, uncapped, past the
// scene's alert age, which saturates); with videoClock false the block's video runs on the alert's age.
// seal (GRIMOIRE): a seal block's state, the runner's one seal::State (fed once per present); null draws nothing.
struct BlockState { uint32_t sig; char text[TEXT_CAP]; uint8_t tone; bool pressed, selected, on, disabled; uint8_t frame; uint32_t motion, at;
                    bool videoClock; uint32_t videoMs; const seal::State* seal; const v2em3::Look* em3; };
// video (2.0 alerts, layer 2): Theme::videos' parsed frames, null for one no alert block names (never read).
struct Assets { const artpack::Art* art[v2lim::MAX_ART_FILES]; const fontpack::Font* font[v2lim::MAX_FONT_FILES];
                const scanr::RadarVideo* video[v2lim::MAX_VIDEO_FILES]; };

// The same buffer narrowed to the rows and columns of r (stride kept); empty (h 0) when disjoint.
scanr::S clipTo(const scanr::S& s, const v2theme::Rect16& r);

uint16_t colour(const v2theme::Color& c, uint16_t fallback);   // kinds 1-3 (a row's band, kind 4, and the Detail band, kind 5, read as fallback here)
// colour(), and kind 5 ("band", stage 6a plan decision 3): domr::bandColor of the Detail scene's band (no scene: fallback).
uint16_t colour(const v2theme::Color& c, uint16_t fallback, const v2data::Ctx& d);

// Stage 4b (plan decision 1): the screen modes on now, bit m for v2data::Mode m (M_NONE's bit always set).
uint64_t modeBits(const v2data::Ctx& d);
// Whether block `block` (theme-wide index) shows under those modes: its own "when" and every enclosing group's (a hidden
// group hides everything under it). A hidden block draws nothing.
bool shownUnder(const v2theme::Theme& t, int block, uint64_t modes);
inline bool shown(const v2theme::Theme& t, int block, const v2data::Ctx& d) { return shownUnder(t, block, modeBits(d)); }

// A para block (plan decision 2): the para source's lines on the page the scene shows, `lines` of them, line_h apart,
// from (r.x + text_x, r.y), in its ink (default text) and scale; columns = (w - 2 * text_x) / (6 * scale). Clipped to r.
// The page is the scene's (v2data::paraLine: Omens' detailPage clamped as v1), not a parameter.
int paraCols(const v2theme::Block& b);
void para(scanr::S& s, const v2theme::Block& b, const v2data::Ctx& d);

// A text, value (show == SH_TEXT) or button block's label, and where drawBlock puts it (one copy, shared with the v2 meter).
const char* labelOf(const v2theme::Theme& t, const v2theme::Block& b, const BlockState& st);
struct LabelBox { int scale, tw, lh, x, y; };
LabelBox labelBox(const v2theme::Block& b, const char* label);
// The ink rect of those blocks (the label's extent clipped to the block's rect; w or h 0 when there is no label): true for
// them, false for every other block (the meter charges those by their rect).
bool inkRect(const v2theme::Theme& t, int block, const BlockState& st, v2theme::Rect16& out);

// d: what the block's sources and Scan parts read (v2data::Ctx). A block hidden by its mode (shown()) draws nothing.
void drawBlock(scanr::S& s, const v2theme::Theme& t, int block, const BlockState& st, const v2data::Ctx& d, const Assets& a);
// The same, with the screen's modes already worked out (modeBits(d)): compose works them out once per strip.
void drawBlock(scanr::S& s, const v2theme::Theme& t, int block, const BlockState& st, const v2data::Ctx& d, const Assets& a,
               uint64_t modes);

// 2.0 alerts, layer 2: a video alert block (spec "Timing"). Its seed is stable for the alert (its threat and the block,
// theme-wide index), never the time, so a frame redrawn in strips or later at the same age is the same. A cut ignores its
// length: an in or out of length 0 (the in is over at once; the out does not linger).
inline uint32_t alertSeed(const scanr::AlertScene& a, int block) { return ((uint32_t)a.threat + 1u) * 2654435761u ^ ((uint32_t)block + 1u) * 0x85EBCA6Bu; }
inline uint32_t alertInLen(const v2theme::AlertX& x) { return x.fxIn == alertfx::FX_CUT ? 0u : x.inMs; }
inline uint32_t alertOutLen(const v2theme::AlertX& x) { return x.fxOut == alertfx::FX_CUT ? 0u : x.outMs; }
// The in's progress at scene age `age`, 0..1024 (1024: the hold).
inline int alertInProgress(const v2theme::AlertX& x, uint32_t age) {
    const uint32_t L = alertInLen(x);
    return !L || age >= L ? 1024 : (int)(age * 1024u / L);
}
// Block b's layer 2 keys when it is an alert block with a video, else null (a rite or clip block: layer 1).
inline const v2theme::AlertX* alertVideoX(const v2theme::Theme& t, const v2theme::Block& b) {
    return b.type == v2theme::B_ALERT && b.alertX < t.nAlertX && t.alertX[b.alertX].video != 0xFF ? &t.alertX[b.alertX] : nullptr;
}
// The video alert block at the alert's age: while the in plays, alertfx::draw (in) alone (the words never half-transitioned);
// then the video (looping from the in's start), the transition's hold overlay, the words (x.words: in their placed rects,
// scanr::alertTextPlaced with the theme's fonts; else layer 1's layout, outlined; their own reveal from age - in), and at
// HIGH layer 1's alarm border. v: the block's video, null when not loaded (black); videoMs: its clock (BlockState::videoMs,
// or the age); the in's progress, the overlay and the words run on the age. fonts: Assets::font (a null entry: the 5x7).
void alertVideoBlock(scanr::S& s, const scanr::AlertScene& al, const uieng::Rect& area, const v2theme::AlertX& x,
                     const scanr::RadarVideo* v, uint32_t seed, uint32_t videoMs, const fontpack::Font* const* fonts);

// The way-out feedback: a ring under the finger, filling clockwise from 12 o'clock in 16 steps.
struct Ring { bool on; int16_t x, y; uint8_t step; };   // step 0..16
constexpr int RING_R = 22, RING_THICK = 4, RING_STEPS = 16;
v2theme::Rect16 ringRect(int x, int y);                 // 45x45 around (x,y), clamped inside the panel
void drawRing(scanr::S& s, const Ring& r);
int turn(int dx, int dy);                               // 0..1023 clockwise from 12 o'clock (screen y down)

// The chrome state every *_render.h passes to scanr::drawChrome, from a screen's scene.
template <class Scene> scanr::ChromeState chromeOf(const Scene& sc) {
    scanr::ChromeState c{sc.gps, sc.nodes, sc.hasCell, sc.battPct, sc.rec, sc.theme, sc.bridgeOn, sc.pmuOk, sc.charging, sc.poi, sc.sd};
    return c;
}

}  // namespace v2draw
