// alert_fx.h -- an alert video's transitions (2.0 alerts, layer 2; spec docs/superpowers/specs/2026-12-05-alert-video-transitions-design.md).
//
// The names are what an alert block's "in" and "out" keys accept (ui/v2/loader.cpp reads them through fxFrom); the values
// are what v2theme::AlertX::fxIn / fxOut hold. The names come first and need nothing; the drawing core follows them.
// Integer only (the C5 has no FPU): no float, no sin/cos (scanr::isin / icos).
#pragma once
#include <stdint.h>
#include <string.h>

namespace alertfx {

// FX_CUT: no transition (the video simply appears or goes); its length is ignored. The order is the loader's name order.
enum Fx : uint8_t { FX_CUT, FX_BLEED, FX_RUNERAIN, FX_HEXDECODE, FX_CASCADE, FX_SIGIL, FX_TUBE, FX_POSSESSION, FX_BURN,
                    FX_INVOCATION, FX_GIBSON, FX_N };

inline constexpr const char* kFxNames[FX_N] = {"cut", "bleed", "runerain", "hexdecode", "cascade", "sigil", "tube",
                                               "possession", "burn", "invocation", "gibson"};

// The key's name for f; "" for FX_N or any value out of range.
inline const char* fxName(Fx f) { return (unsigned)f < (unsigned)FX_N ? kFxNames[f] : ""; }

// The transition a name stands for (exact, lower case). False, out unchanged, for any other text.
inline bool fxFrom(const char* name, Fx& out) {
    if (!name) return false;
    for (int i = 0; i < FX_N; ++i)
        if (!strcmp(name, kFxNames[i])) { out = (Fx)i; return true; }
    return false;
}

}  // namespace alertfx

// --- the drawing core ------------------------------------------------------------------------------------------------
#include "scan_render.h"
#include "palette.h"
#include "canvas.h"

namespace alertfx {

// Named colour slots per transition (Ink::c indexes). Each transition has its own numbering from 0.
namespace ink {
enum { BLEED_BLOOD, BLEED_CLOT, BLEED_GLOSS };
enum { RUNERAIN_RUNE, RUNERAIN_HEAD };
enum { HEXDECODE_DIGIT, HEXDECODE_LIT };
enum { CASCADE_EDGE };
enum { SIGIL_FIRE, SIGIL_CORE, SIGIL_GLOW };
enum { TUBE_LINE, TUBE_GLOW };                         // line and dot share TUBE_LINE
enum { POSSESSION_STATIC_DIM, POSSESSION_STATIC_TEXT, POSSESSION_TEAR };
enum { BURN_EDGE, BURN_GLOW, BURN_ASH };
enum { INVOCATION_CIRCLE, INVOCATION_RUNES, INVOCATION_FLAME, INVOCATION_SMOKE, INVOCATION_HELL_A, INVOCATION_HELL_B };   // flames and embers share FLAME
enum { GIBSON_NEON0, GIBSON_NEON1, GIBSON_NEON2, GIBSON_NEON3, GIBSON_NEON4, GIBSON_GRID, GIBSON_PAGER, GIBSON_SCREEN, GIBSON_LED };
}  // namespace ink

struct Ink { uint16_t c[16]; };

// The colours a transition draws in, from the theme's palette roles now (call per frame: the palette can change).
// `conf` is reserved (the draw confidence/intensity a later task may pass); no transition reads it yet.
inline Ink inkFor(Fx f, uint8_t conf) {
    (void)conf;
    Ink k; memset(&k, 0, sizeof k);
    typedef ui::Canvas C;
    switch (f) {
    case FX_BLEED:      k.c[ink::BLEED_BLOOD] = pal::RED; k.c[ink::BLEED_CLOT] = C::mix(pal::RED, pal::VOID, 1, 2);
                        k.c[ink::BLEED_GLOSS] = C::mix(pal::RED, pal::BRIGHT, 1, 3); break;
    case FX_RUNERAIN:   k.c[ink::RUNERAIN_RUNE] = pal::SWEEP; k.c[ink::RUNERAIN_HEAD] = pal::SWEEP_HI; break;
    case FX_HEXDECODE:  k.c[ink::HEXDECODE_DIGIT] = pal::LIVE; k.c[ink::HEXDECODE_LIT] = pal::LIVE_HI; break;
    case FX_CASCADE:    k.c[ink::CASCADE_EDGE] = pal::EDGE_LIT; break;
    case FX_SIGIL:      k.c[ink::SIGIL_FIRE] = pal::AMBER; k.c[ink::SIGIL_CORE] = pal::RED; k.c[ink::SIGIL_GLOW] = pal::WITCH_HI; break;
    case FX_TUBE:       k.c[ink::TUBE_LINE] = pal::BRIGHT; k.c[ink::TUBE_GLOW] = pal::ICE; break;
    case FX_POSSESSION: k.c[ink::POSSESSION_STATIC_DIM] = pal::DIM; k.c[ink::POSSESSION_STATIC_TEXT] = pal::TEXT;
                        k.c[ink::POSSESSION_TEAR] = pal::MAGENTA; break;
    case FX_BURN:       k.c[ink::BURN_EDGE] = pal::AMBER; k.c[ink::BURN_GLOW] = pal::RED; k.c[ink::BURN_ASH] = pal::DIM; break;
    case FX_INVOCATION: k.c[ink::INVOCATION_CIRCLE] = pal::RED; k.c[ink::INVOCATION_RUNES] = pal::WITCH_HI;
                        k.c[ink::INVOCATION_FLAME] = pal::AMBER; k.c[ink::INVOCATION_SMOKE] = pal::DIM;
                        k.c[ink::INVOCATION_HELL_A] = pal::RED; k.c[ink::INVOCATION_HELL_B] = pal::AMBER; break;
    case FX_GIBSON:     k.c[ink::GIBSON_NEON0] = pal::ICE; k.c[ink::GIBSON_NEON1] = pal::MAGENTA; k.c[ink::GIBSON_NEON2] = pal::GREEN;
                        k.c[ink::GIBSON_NEON3] = pal::AMBER; k.c[ink::GIBSON_NEON4] = pal::WITCH; k.c[ink::GIBSON_GRID] = pal::SWEEP;
                        k.c[ink::GIBSON_PAGER] = pal::AMBER; k.c[ink::GIBSON_SCREEN] = pal::GREEN; k.c[ink::GIBSON_LED] = pal::RED; break;
    default: break;
    }
    return k;
}

// One transition frame. `t` is progress 0..1024 (in: 0 = nothing shown, 1024 = the video; out: 0 = the video, 1024 =
// nothing); `ms` is the time elapsed in this transition (for fixed-time events such as the pager); `seed` is the alert's.
struct Play {
    uieng::Rect area; const scanr::RadarVideo* v; uint32_t videoMs; Fx fx; bool out; int t; uint32_t ms; uint32_t seed;
};

// THE CONTRACT every transition keeps: draw writes only pixels inside both the surface's slice (rows y0..y0+h, columns
// lo..hi) and p.area, and the pixel it gives at (x, y) depends on Play alone, never on the slice bounds. So drawing in
// strips or column windows gives the whole frame (sim/test_alert_fx.cpp holds every transition to it). Integer only.
template <class S>
inline void drawCut(S& s, const Play& p) {
    const bool showVideo = p.out ? p.t <= 0 : p.t >= 1024;
    if (showVideo && p.v) scanr::videoRectInto(s, *p.v, p.videoMs, p.area);
    else scanr::box(s, p.area.x, p.area.y, p.area.w, p.area.h, pal::VOID);
}

template <class S>
inline void draw(S& s, const Play& p) {
    switch (p.fx) {
    default: drawCut(s, p); break;      // each transition task adds its case; any not built yet falls back to a cut
    }
}

}  // namespace alertfx
