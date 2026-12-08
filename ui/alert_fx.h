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
#include "runes.h"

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
// `len` is the transition's length in ms (in_ms / out_ms); 0 = work it out from t and ms.
struct Play {
    uieng::Rect area; const scanr::RadarVideo* v; uint32_t videoMs; Fx fx; bool out; int t; uint32_t ms; uint32_t seed;
    uint32_t len = 0;
};

// Provisional density caps (plan decision 8; Task 5 tunes them on the board).
constexpr int kBleedDrips = 24, kBleedDripCols = 16;   // drips; the most 2x2 cell columns one drip spans
// A drip is at most 20 px wide at a 480-wide area (5..20 px scaled by area.w / 480), so with its tip (radius w/2 + 2)
// it spans at most 14 cell columns; kBleedDripCols clamps silently, so it holds only while no area is wider than 480.
static_assert(scanr::Compositor::MAXW <= 480 && 2 * (20 / 2 + 2) / 2 + 2 <= kBleedDripCols, "Bleed's drip column clamp assumes areas up to 480 wide");
constexpr int kGibsonTowers = 28;
// The hold (Task 4 ruling 2): how long Bleed's splatter takes to dry and shrink away over the video once the in has ended.
constexpr uint32_t kHoldDryMs = 1500;
#if !defined(ARDUINO)
namespace dbg { inline uint32_t dripTests = 0; }       // host only: Bleed's per-frame drip tests (sim/test_alert_fx.cpp)
#endif

// THE CONTRACT every transition keeps: draw writes only pixels inside both the surface's slice (rows y0..y0+h, columns
// lo..hi) and p.area, and the pixel it gives at (x, y) depends on Play alone, never on the slice bounds. So drawing in
// strips or column windows gives the whole frame (sim/test_alert_fx.cpp holds every transition to it). Integer only.
template <class S>
inline void drawCut(S& s, const Play& p) {
    const bool showVideo = p.out ? p.t <= 0 : p.t >= 1024;
    if (showVideo && p.v) scanr::videoRectInto(s, *p.v, p.videoMs, p.area);
    else scanr::box(s, p.area.x, p.area.y, p.area.w, p.area.h, pal::VOID);
}

// --- shared helpers (integer only) -----------------------------------------------------------------------------------
namespace fxi {
inline int imin(int a, int b) { return a < b ? a : b; }
inline int imax(int a, int b) { return a > b ? a : b; }
inline int clamp1k(int v) { return v < 0 ? 0 : v > 1024 ? 1024 : v; }
inline int h10(uint32_t seed, uint32_t i) { return int(scanr::anoise(seed, i) & 1023); }   // 0..1023
// Smooth value noise over x (scale `sc`), 0..1023.
inline int vnoise(int x, int sc, uint32_t seed) {
    const int g = x >= 0 ? x / sc : -((-x + sc - 1) / sc);
    const int f = (x - g * sc) * 1024 / sc, u = f * f / 1024 * (3072 - 2 * f) / 1024;
    const int a = h10(seed, (uint32_t)g), b = h10(seed, (uint32_t)(g + 1));
    return a + (b - a) * u / 1024;
}
// vnoise along increasing x with the lattice hashes kept between calls (a memo: the same values as vnoise).
struct VNoise {
    int sc; uint32_t seed; int g = -0x7FFFFFFF, a = 0, b = 0;
    VNoise(int s, uint32_t sd) : sc(s), seed(sd) {}
    int at(int x) {
        const int gg = x >= 0 ? x / sc : -((-x + sc - 1) / sc);
        if (gg != g) { a = gg == g + 1 ? b : h10(seed, (uint32_t)gg); b = h10(seed, (uint32_t)(gg + 1)); g = gg; }
        const int f = (x - g * sc) * 1024 / sc, u = f * f / 1024 * (3072 - 2 * f) / 1024;
        return a + (b - a) * u / 1024;
    }
};
inline constexpr uint8_t kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
inline int bayer(int x, int y) { return kBayer[((y & 3) << 2) | (x & 3)]; }   // 0..15
// s narrowed to the rect (same buffer and stride; every primitive then clips to both). False if they do not meet.
inline bool clipTo(const scanr::S& s, const uieng::Rect& a, scanr::S& c) {
    const int x0 = imax(s.lo, a.x), x1 = imin(s.hi, a.x + a.w), y0 = imax(s.y0, a.y), y1 = imin(s.y0 + s.h, a.y + a.h);
    if (x0 >= x1 || y0 >= y1) return false;
    c = s; c.px = s.px + (y0 - s.y0) * s.stride + (x0 - s.lo); c.y0 = y0; c.h = y1 - y0; c.lo = x0; c.hi = x1;
    return true;
}
// The video's 16 colours as videoRectInto takes them.
inline void videoLut(const scanr::RadarVideo& v, uint16_t lut[16]) {
    for (int g = 0; g < 16; g++)
        lut[g] = v.pal ? (uint16_t)(v.pal[2 * g] | (v.pal[2 * g + 1] << 8)) : ui::Canvas::mix(pal::VOID, pal::BRIGHT, g, 15);
}
inline uint8_t vpx(const uint8_t* fr, int vw, int sx, int sy) {
    const size_t i = (size_t)sy * vw + sx; const uint8_t b = fr[i >> 1]; return (i & 1) ? (b & 15) : (b >> 4);
}
// The video scaled into (rx,ry,rw,rh) through `lut` (any size; the 2x case is videoRectInto's). Each pixel depends on
// x and y alone, so strips agree.
inline void videoScaled(scanr::S& c, const scanr::RadarVideo& v, uint32_t ms, int rx, int ry, int rw, int rh, const uint16_t lut[16]) {
    if (rw <= 0 || rh <= 0) return;
    const uint8_t* fr = v.px + (size_t)scanr::videoFrame(v, ms) * size_t((v.w * v.h + 1) / 2);
    const int x0 = imax(rx, c.lo), x1 = imin(rx + rw, c.hi), y0 = imax(ry, c.y0), y1 = imin(ry + rh, c.y0 + c.h);
    if (x0 >= x1 || y0 >= y1) return;
    const uint32_t stx = (uint32_t)(((uint32_t)v.w << 16) / (uint32_t)rw), sty = (uint32_t)(((uint32_t)v.h << 16) / (uint32_t)rh);
    for (int y = y0; y < y1; y++) {
        const int sy = imin(v.h - 1, (int)(((uint64_t)(y - ry) * sty) >> 16));
        uint16_t* row = c.px + (y - c.y0) * c.stride - c.lo;
        uint32_t acc = (uint32_t)((uint64_t)(x0 - rx) * stx);
        for (int x = x0; x < x1; x++, acc += stx) row[x] = lut[vpx(fr, v.w, imin(v.w - 1, (int)(acc >> 16)), sy)];
    }
}
// A line drawn row by row (one span per row), so a strip draws exactly its own rows of it.
inline void rline(scanr::S& c, int ax, int ay, int bx, int by, uint16_t col) {
    if (ay > by) { int t = ax; ax = bx; bx = t; t = ay; ay = by; by = t; }
    if (ay == by) { scanr::box(c, imin(ax, bx), ay, (ax > bx ? ax - bx : bx - ax) + 1, 1, col); return; }
    const int ya = imax(ay, c.y0), yb = imin(by, c.y0 + c.h - 1), dy = by - ay, dx = bx - ax;
    for (int y = ya; y <= yb; y++) {
        const int xa = ax + dx * (y - ay) / dy, xb = y < by ? ax + dx * (y + 1 - ay) / dy : xa;
        int lo = imin(xa, xb), hi = imax(xa, xb); if (hi > lo) hi--;
        scanr::box(c, lo, y, hi - lo + 1, 1, col);
    }
}
inline void ellipse(scanr::S& c, int cx, int cy, int rx, int ry, uint16_t col) {
    if (rx < 0 || ry < 0) return;
    if (ry == 0) { scanr::box(c, cx - rx, cy, 2 * rx + 1, 1, col); return; }
    const int y0 = imax(cy - ry, c.y0), y1 = imin(cy + ry, c.y0 + c.h - 1);
    for (int y = y0; y <= y1; y++) { const int dy = y - cy, half = rx * scanr::isqrt(ry * ry - dy * dy) / ry; scanr::box(c, cx - half, y, 2 * half + 1, 1, col); }
}
// The transition's length in ms: Play::len, else from t and ms, else the in's default.
inline uint32_t lenOf(const Play& p) {
    const uint32_t l = p.len ? p.len : p.t > 0 ? (uint32_t)((uint64_t)p.ms * 1024u / (uint32_t)p.t) : 1200u;
    return l ? l : 1200u;
}
// The end frames every transition shares: the video (in end, out start) or black (out end). True if drawn.
inline bool ends(scanr::S& s, const Play& p) {
    const bool video = p.out ? p.t <= 0 : p.t >= 1024, black = p.out && p.t >= 1024;
    if (!video && !black) return false;
    if (video && p.v) scanr::videoRectInto(s, *p.v, p.videoMs, p.area);
    else scanr::box(s, p.area.x, p.area.y, p.area.w, p.area.h, pal::VOID);
    return true;
}
}  // namespace fxi

// --- Bleed (prototype bleed-v3.html) ---------------------------------------------------------------------------------
// In: a wet front pours down the block with the picture left behind it; drips of mixed widths run ahead with swollen
// round tips and a glossy edge, leave thin trails, and shed falling drops; splatter lands and darkens with ms; blood pools
// along the bottom (trails and pool soak away in the last tenth; the splatter stays to the end and the hold overlay dries it). Out: a
// second, heavier pour drowns the picture, the drowned part darkening to black (all of it in the last fifth). The reveal is a per-2x2-cell class
// (video, a blood shade, black); each cell is tested only against the one drip span its column holds (built per column
// from the drips that cover it), so the per-frame cost is cells + drips x columns.
namespace bleed {
struct Drip { int cx, w, r, rr, f0, ty, by; };
enum : uint8_t { C_VIDEO, C_VOID, C_RAMP0, C_GLOSS = C_RAMP0 + 8, C_DROWN0, C_TRAIL = C_DROWN0 + 4, C_POOL, C_POOL_EDGE, C_N };
inline int ky(int n, int ah) { return n * ah / 320; }
// The pour's front (rows from the area's top) at area column x for progress q.
inline int front(int x, int q, int aw, int ah, fxi::VNoise& n40, fxi::VNoise& n11) {
    const int xn = x * 480 / (aw > 0 ? aw : 1);
    const int span = ah + ky(140, ah);
    return q * span / 1024 - ky(70, ah) + ky(12 * n40.at(xn) + 5 * n11.at(xn), ah) / 1024;
}
inline int front(int x, int q, uint32_t seed, int aw, int ah) { fxi::VNoise a(40, seed), b(11, seed + 1); return front(x, q, aw, ah, a, b); }
inline Drip drip(uint32_t seed, int k, int q, int aw, int ah) {
    Drip d;
    d.cx = fxi::h10(seed, (uint32_t)(k * 3 + 1)) * aw / 1024;
    d.w = fxi::imax(3, (5 + fxi::h10(seed, (uint32_t)(k * 5 + 2)) * 16 / 1024) * aw / 480);
    d.r = fxi::imax(1, d.w / 2); d.rr = d.r + 2;
    const int sp = 307 + fxi::h10(seed, (uint32_t)(k * 7 + 3)) * 717 / 1024;
    d.f0 = front(d.cx, q, seed, aw, ah);
    const int run = fxi::imin(1024, q * 1434 / 1024);
    d.ty = d.f0 + (int)((int64_t)run * ky(192, ah) * sp / (1024 * 1024));   // 0.6 H
    d.by = d.ty - d.r - 1;
    return d;
}
// The in's splatter: flung on as the front passes (progress q), darkening with its age in ms (ms: time since the in began,
// L: the in's length). dryMs < 0: during the in, at full size up to t=1024 (so the hold takes over without a jump); else the
// hold's overlay dryMs after the in ended: the same spots, drying through darker shades and shrinking away by kHoldDryMs.
inline void splatter(scanr::S& c, const uieng::Rect& a, uint32_t seed, int q, uint32_t L, uint32_t ms, int dryMs) {
    using namespace fxi;
    const int aw = a.w, ah = a.h;
    const Ink k = inkFor(FX_BLEED, 0);
    const uint16_t blood = k.c[ink::BLEED_BLOOD], clot = k.c[ink::BLEED_CLOT], mid = ui::Canvas::mix(clot, blood, 1, 2);
    const uint16_t dry[4] = {0, clot, ui::Canvas::mix(clot, pal::VOID, 1, 2), ui::Canvas::mix(clot, pal::VOID, 3, 4)};
    const int scale = dryMs < 0 ? 1024 : (int)(((int64_t)kHoldDryMs - dryMs) * 1024 / (int)kHoldDryMs), step = dryMs <= 0 ? 0 : imin(3, dryMs * 4 / (int)kHoldDryMs);
    if (scale <= 0) return;
    for (int i = 0; i < 28; i++) {
        const int sy = h10(seed + 21, (uint32_t)(i * 23 + 2)) * ah * 9 / 10240;
        if (a.y + sy + 24 < c.y0 || a.y + sy - 24 >= c.y0 + c.h) continue;   // spot and satellites stay within 2r + 12 <= 24 rows
        const int sx = h10(seed + 21, (uint32_t)(i * 19 + 1)) * aw / 1024;
        const int show = sy * 1024 / imax(1, ah + ky(140, ah)) + 82;
        if (q < show) continue;
        int r = (1536 + h10(seed + 21, (uint32_t)(i * 29 + 3)) * 5) / 1024 * aw / 480;
        r = r * scale / 1024; if (r <= 0 && scale < 1024) continue;
        const int age = (int)ms - (int)((uint32_t)show * L / 1024u);
        const uint16_t sc = step ? dry[step] : age < 250 ? blood : age < 800 ? mid : clot;
        ellipse(c, a.x + sx, a.y + sy, r, r, sc);
        for (int j = 0; j < 3; j++) {
            const int an = h10(seed + 22, (uint32_t)(i * 31 + j)), dd = r + 2 + h10(seed + 23, (uint32_t)(i * 37 + j)) * 6 / 1024;
            const int sr = h10(seed + 24, (uint32_t)(i * 41 + j)) * 2 / 1024 * scale / 1024;
            ellipse(c, a.x + sx + scanr::icos(an) * dd / 1024, a.y + sy + scanr::isin(an) * dd / 1024, sr, sr, sc);
        }
    }
}
}  // namespace bleed

inline void drawBleed(scanr::S& s, const Play& p) {
    using namespace fxi; using bleed::ky;
    if (ends(s, p)) return;
    scanr::S c(nullptr, 0, 0, 0);
    if (!clipTo(s, p.area, c)) return;
    const uieng::Rect& a = p.area;
    const int aw = a.w, ah = a.h, q = clamp1k(p.t);
    const bool out = p.out;
    const uint32_t seed = p.seed * 2654435761u + (out ? 0x5bd1e995u : 0x1b873593u);
    const Ink k = inkFor(FX_BLEED, 0);
    const uint16_t blood = k.c[ink::BLEED_BLOOD], clot = k.c[ink::BLEED_CLOT], gloss = k.c[ink::BLEED_GLOSS];
    // the cell classes' colours (a fade on the palette, never per pixel)
    uint16_t col[bleed::C_N];
    col[bleed::C_VIDEO] = pal::VOID; col[bleed::C_VOID] = pal::VOID; col[bleed::C_GLOSS] = gloss;
    const uint16_t dark = ui::Canvas::mix(clot, pal::VOID, 1, 2);
    for (int i = 0; i < 8; i++) col[bleed::C_RAMP0 + i] = i < 4 ? ui::Canvas::mix(dark, clot, i, 4) : ui::Canvas::mix(clot, blood, i - 3, 4);
    for (int i = 0; i < 4; i++) col[bleed::C_DROWN0 + i] = ui::Canvas::mix(clot, pal::VOID, i, 3);
    col[bleed::C_TRAIL] = col[bleed::C_RAMP0 + 4]; col[bleed::C_POOL] = ui::Canvas::mix(clot, pal::VOID, 1, 3); col[bleed::C_POOL_EDGE] = col[bleed::C_RAMP0 + 6];
    const int sheet = ky(out ? 22 : 28, ah), endFade = q > 920 && !out ? (1024 - q) * 1024 / 104 : 1024;
    bleed::Drip dr[kBleedDrips];
    for (int i = 0; i < kBleedDrips; i++) dr[i] = bleed::drip(seed, i, q, aw, ah);
    uint16_t lut[16]; const uint8_t* fr = nullptr;
    if (p.v) { videoLut(*p.v, lut); fr = p.v->px + (size_t)scanr::videoFrame(*p.v, p.videoMs) * size_t((p.v->w * p.v->h + 1) / 2); }
    // pool (in only): rises once the drips reach the bottom, sinks away at the very end
    const int poolFr = out ? 0 : clamp1k((q - 563) * 1024 / 461);
    const int poolH = ky(6 + poolFr * 16 / 1024, ah);

    const int cy0 = (c.y0 - a.y) >> 1, cy1 = (c.y0 + c.h - 1 - a.y) >> 1;
    const int cxa = (c.lo - a.x) >> 1, cxb = (c.hi - 1 - a.x) >> 1;
    constexpr int CH = 64;
    for (int cc = cxa; cc <= cxb; cc += CH) {
        const int ce = imin(cxb, cc + CH - 1), n = ce - cc + 1;
        int16_t fcol[CH], top[CH], bot[CH], dby[CH], body[CH], dx2[CH], rr2[CH], pool[CH];
        uint8_t gl[CH], trail[CH];
        // the slice's cell centres reach down to row yhi (area rows); the pool cannot reach above ah - poolH - waves.
        // (No drip cull by rows: a column keeps the deepest drip's span and shading, so every drip must be seen.)
        const int yhi = 2 * cy1 + 1;
        const bool poolHere = poolFr > 0 && yhi >= ah - poolH - ky(7, ah) - 2;
        VNoise n40(40, seed), n11(11, seed + 1), n30(30, seed + 12);
        for (int i = 0; i < n; i++) {
            const int x = 2 * (cc + i) + 1;
            fcol[i] = (int16_t)bleed::front(x, q, aw, ah, n40, n11);
            top[i] = 0x7FFF; bot[i] = -0x7FFF; trail[i] = 0; gl[i] = 0;
            if (poolHere) {
                const int xn = x * 480 / (aw > 0 ? aw : 1);
                const int wave = ky(4 * n30.at(xn), ah) / 1024 + ky(3 * scanr::isin(xn * 1024 / 107 + (int)(p.ms * 326 / 1000)), ah) / 1024;
                const int ph = (poolH + wave) * endFade / 1024;
                pool[i] = (int16_t)(ph > 0 ? ah - ph : 0x7FFF);   // a drained pool is none (an odd area's last cell row is at yc = ah)
            } else pool[i] = 0x7FFF;
        }
        for (int di = 0; di < kBleedDrips; di++) {
            const bleed::Drip& d = dr[di];
            if (d.ty <= d.f0) continue;
            if (d.w * 480 >= 9 * aw && (d.cx >> 1) >= cc && (d.cx >> 1) <= ce) trail[(d.cx >> 1) - cc] = 1;
            const int c0 = imax(cc, (d.cx - d.rr) >> 1), c1 = imin(ce, imin((d.cx + d.rr) >> 1, ((d.cx - d.rr) >> 1) + kBleedDripCols - 1));
            for (int ci = c0; ci <= c1; ci++) {
#if !defined(ARDUINO)
                ++dbg::dripTests;
#endif
                const int i = ci - cc, dx = 2 * ci + 1 - d.cx, adx = dx < 0 ? -dx : dx;
                if (adx > d.rr) continue;
                const int hc = scanr::isqrt(d.rr * d.rr - adx * adx);
                int tp;
                if (adx * 1024 <= 410 * d.r) tp = d.f0 - 2;
                else if (adx * 4 <= d.r * 3) tp = d.f0 - 2 + ky(30, ah) * (adx * 1024 / d.r - 410) / 358;
                else tp = d.by - hc;
                tp = imin(tp, d.by - hc);
                const int bt = d.by + hc;
                if (bt < tp) continue;
                if (bt > bot[i]) {
                    bot[i] = (int16_t)bt; dby[i] = (int16_t)d.by; dx2[i] = (int16_t)(dx * dx); rr2[i] = (int16_t)(d.rr * d.rr);
                    body[i] = (int16_t)(adx * 4 <= d.r * 3 ? 330 + 400 * (d.r * 3 - adx * 4) / (d.r * 3) : 0);
                    gl[i] = ((d.cx - d.r / 2) >> 1) == ci;
                }
                if (tp < top[i]) top[i] = (int16_t)tp;
            }
        }
        uint8_t cls[CH];
        for (int cy = cy0; cy <= cy1; cy++) {
            const int yc = 2 * cy + 1;
            for (int i = 0; i < n; i++) {
                const int ci = cc + i, f = fcol[i];
#if !defined(ARDUINO)
                ++dbg::dripTests;
#endif
                int b = -1; bool g = false;
                if (yc >= pool[i]) { cls[i] = yc < pool[i] + ky(3, ah) + 1 ? bleed::C_POOL_EDGE : bleed::C_POOL; continue; }
                if (out && yc < f - sheet) {   // drowned: clot darkening to black with the distance above the front
                    const int dd = imax(clamp1k((f - sheet - yc) * 1024 / imax(1, ky(240, ah))), clamp1k((q - 800) * 1024 / 224)) * 3;
                    int lv = dd >> 10; if ((dd & 1023) > bayer(ci, cy) * 64 + 32) lv++;
                    cls[i] = (uint8_t)(bleed::C_DROWN0 + imin(3, lv)); continue;
                }
                if (yc < f && yc >= f - sheet) b = 200 + 640 * (yc - (f - sheet)) / imax(1, sheet);
                if (yc >= top[i] && yc <= bot[i]) {
                    int bb;
                    if (yc < dby[i]) { bb = body[i]; g = gl[i]; }
                    else { const int e = dx2[i] + (yc - dby[i]) * (yc - dby[i]); bb = 420 + 560 * imax(0, rr2[i] - e) / imax(1, rr2[i]); g = gl[i] && yc < dby[i] + 2; }
                    if (bb > b) b = bb;
                }
                if (b >= 0) {
                    if (g) { cls[i] = bleed::C_GLOSS; continue; }
                    const int nz = (int)(scanr::anoise(seed + 9, (uint32_t)(ci * 7919 + cy)) & 255);
                    const int sh = b * (768 + nz) / 1024;
                    cls[i] = (uint8_t)(bleed::C_RAMP0 + imin(7, imax(0, sh * 8 / 1024)));
                } else if (out || yc < f - sheet) {   // the picture: behind the in's front, ahead of the out's
                    cls[i] = bleed::C_VIDEO;
                    if (!out && trail[i]) {
                        const int up = (f - sheet - yc) * 1024 / imax(1, ky(200, ah));
                        const int dens = up < 1024 ? 512 * (1024 - up) / 1024 * endFade / 1024 : 0;
                        if (dens > bayer(ci, cy) * 64 + 32) cls[i] = bleed::C_TRAIL;
                    }
                } else cls[i] = bleed::C_VOID;
            }
            // write the cell row's one or two pixel rows inside the slice
            const int ya = imax(c.y0, a.y + 2 * cy), yb = imin(c.y0 + c.h, a.y + 2 * cy + 2);
            const int xa = imax(c.lo, a.x + 2 * cc), xb = imin(c.hi, a.x + 2 * ce + 2);
            const bool vrow = fr && cy < p.v->h;
            for (int y = ya; y < yb; y++) {
                uint16_t* row = c.px + (y - c.y0) * c.stride - c.lo;
                for (int x = xa; x < xb; x++) {
                    const int ci = (x - a.x) >> 1; const uint8_t k2 = cls[ci - cc];
                    if (k2 != bleed::C_VIDEO) row[x] = col[k2];
                    else if (!fr) row[x] = pal::VOID;
                    else if (vrow && ci < p.v->w) row[x] = lut[vpx(fr, p.v->w, ci, cy)];
                }
            }
        }
    }
    // drops break off the longest tips and fall
    for (int i = 0; i < kBleedDrips; i += 2) {
        const bleed::Drip& d = dr[i];
        const int sq = q - 307 - h10(seed, (uint32_t)(i + 9)) * 307 / 1024;
        if (sq <= 0 || d.ty <= d.f0) continue;
        const int y = d.ty + (int)((int64_t)sq * sq * ky(1400, ah) / (1024 * 1024));
        if (y > ah + 10) continue;
        const int rx = d.w * 3 / 10 + 1, ry = d.w * 42 / 100 + 2;
        ellipse(c, a.x + d.cx, a.y + y, rx, ry, col[bleed::C_RAMP0 + 6]);
        scanr::box(c, a.x + d.cx - 1, a.y + y - 2, 1, 2, gloss);
    }
    // splatter (in): flung on as the front passes, darkening with its age in ms; full size to the end (the hold dries it)
    if (!out) bleed::splatter(c, a, seed, q, lenOf(p), p.ms, -1);
}

// --- Gibson (prototype gibson-v2.html; a Hackers homage, no text) ----------------------------------------------------
// In: a neon grid fades up, a city of towers of flickering data cells rises (kGibsonTowers, sparser than the
// prototype's 130), the camera dives through it, and light floods out of the vanishing point onto the picture, which
// grows from it to fill the block. Out: the camera pulls back, the picture shrinks into the vanishing point and the
// towers stream away into the dark. The geometry is the prototype's 480x320 frame (proto px, x16 fixed point) mapped
// onto the block; the flood is a mix of the frame's few colours toward the light, never a per-pixel blend.
namespace gibson {
constexpr int GVX = 240, GHZ = 120, GF = 260, GZ = 640;      // (G: ESP-IDF defines HZ) vanishing point, focal length, the city's depth (wraps)
struct Tower { int x, z, w, h, c, rise; };
inline Tower tower(uint32_t seed, int k) {
    Tower t; const int side = (k & 1) ? 1 : -1;
    t.w = 18 + fxi::h10(seed, (uint32_t)(k * 7 + 3)) * 38 / 1024;
    t.x = side * (40 + t.w / 2 + fxi::h10(seed, (uint32_t)(k * 3 + 1)) * 230 / 1024);
    t.z = 20 + fxi::h10(seed, (uint32_t)(k * 5 + 2)) * (GZ - 20) / 1024;
    t.h = 70 + fxi::h10(seed, (uint32_t)(k * 11 + 4)) * 320 / 1024;
    t.c = fxi::h10(seed, (uint32_t)(k * 13 + 5)) * 5 / 1024;
    t.rise = fxi::h10(seed, (uint32_t)(k + 90));
    return t;
}
inline int camIn(int q) { return 900 * (q * scanr::isqrt(q * 1024) / 1024) / 1024; }   // 900 q^1.5
inline int camOut(int q) {                                                              // 900 (1 - q^0.75)
    const int a = scanr::isqrt(q * 1024), b = scanr::isqrt(a * 1024);
    return 900 - 900 * (a * b / 1024) / 1024;
}
// The pager's window in in-elapsed ms: 600..930, clamped inside the in's length (plan decision 8).
inline void pagerWindow(uint32_t L, int& start, int& end) {
    end = fxi::imin(930, (int)(L * 93 / 100)); start = end > 330 ? end - 330 : 0;
}
// The pager's body in proto px x16 (centre x, bottom y, w, h). False when it is not shown.
inline bool pagerGeom(const Play& p, int& cx16, int& yb16, int& w16, int& h16) {
    if (p.out || p.fx != FX_GIBSON) return false;
    const uint32_t L = fxi::lenOf(p); int st, en; pagerWindow(L, st, en);
    if ((int)p.ms < st || (int)p.ms > en) return false;
    const int qEnd = fxi::clamp1k((int)((uint32_t)en * 1024u / (L ? L : 1))), dz = camIn(qEnd) + 90 - camIn(fxi::clamp1k(p.t));
    if (dz < 6) return false;
    cx16 = GVX * 16 - 22 * GF * 16 / dz; yb16 = GHZ * 16 + 60 * GF * 16 / dz; w16 = 14 * GF * 16 / dz; h16 = 8 * GF * 16 / dz;
    return true;
}
inline int mapX(const uieng::Rect& a, int x16) { x16 = fxi::imax(-200000, fxi::imin(200000, x16)); return a.x + (int)((int64_t)x16 * a.w / (480 * 16)); }
inline int mapY(const uieng::Rect& a, int y16) { y16 = fxi::imax(-200000, fxi::imin(200000, y16)); return a.y + (int)((int64_t)y16 * a.h / (320 * 16)); }
}  // namespace gibson

// The pager easter egg shows for in-elapsed 600..930 ms (clamped inside a shorter in), never on the way out.
inline bool gibsonPagerShown(const Play& p) { int a, b, c, d; return gibson::pagerGeom(p, a, b, c, d); }
// Where the pager's body is drawn on screen (false when it is not shown).
inline bool gibsonPagerBox(const Play& p, uieng::Rect& r) {
    int cx, yb, w, h; if (!gibson::pagerGeom(p, cx, yb, w, h)) return false;
    const int x0 = gibson::mapX(p.area, cx - w / 2), x1 = gibson::mapX(p.area, cx + w / 2);
    const int y0 = gibson::mapY(p.area, yb - h), y1 = gibson::mapY(p.area, yb);
    r = uieng::Rect{x0, y0, fxi::imax(1, x1 - x0), fxi::imax(1, y1 - y0)};
    return true;
}

inline void drawGibson(scanr::S& s, const Play& p) {
    using namespace fxi; using namespace gibson;
    typedef ui::Canvas C;
    if (ends(s, p)) return;
    scanr::S c(nullptr, 0, 0, 0);
    if (!clipTo(s, p.area, c)) return;
    const uieng::Rect& a = p.area;
    const int q = clamp1k(p.t); const bool out = p.out;
    int cam, alpha, rise, fl = 0, shrink = 0;
    if (!out) { cam = camIn(q); alpha = clamp1k(q * 1024 / 154); rise = clamp1k(q * 1024 / 358); fl = clamp1k((q - 737) * 1024 / 287); }
    else { cam = camOut(q); alpha = 1024 - clamp1k((q - 819) * 1024 / 205); rise = 1024; shrink = 1024 - clamp1k(q * 1024 / 768); }
    const int fa = out ? 0 : scanr::isin(fl / 2) * 717 / 1024;     // the light flood: sin(fl pi) x 0.7
    const Ink k = inkFor(FX_GIBSON, 0);
    const uint16_t flood = C::mix(k.c[ink::GIBSON_NEON0], pal::BRIGHT, 1, 2);
    auto lit = [&](uint16_t col) { return fa > 0 ? C::mix(col, flood, fa, 1024) : col; };
    // depth-fade levels of each neon (and its dark tint) and of the grid, mixed only when a strip first needs one
    uint16_t neonT[5][9], tintT[5][9], gridT[9]; uint64_t haveN = 0, haveT = 0; uint16_t haveG = 0;
    auto neonL = [&](int i, int l) { const uint64_t b = 1ull << (i * 9 + l);
        if (!(haveN & b)) { neonT[i][l] = lit(C::mix(pal::VOID, k.c[ink::GIBSON_NEON0 + i], l, 8)); haveN |= b; } return neonT[i][l]; };
    auto tint = [&](int i, int l) { const uint64_t b = 1ull << (i * 9 + l);
        if (!(haveT & b)) { tintT[i][l] = lit(C::mix(pal::VOID, k.c[ink::GIBSON_NEON0 + i], l * 3, 8 * 16)); haveT |= b; } return tintT[i][l]; };
    auto gridL = [&](int l) { if (!(haveG & (1u << l))) { gridT[l] = lit(C::mix(pal::VOID, k.c[ink::GIBSON_GRID], l, 8)); haveG |= (uint16_t)(1u << l); } return gridT[l]; };
    // the slice's rows in proto px x16, with a margin for the mapping's rounding (a culled shape must miss the slice)
    const int top16 = (c.y0 - a.y) * 320 * 16 / a.h - 48, bot16 = (c.y0 + c.h - a.y) * 320 * 16 / a.h + 48;
    scanr::box(c, a.x, a.y, a.w, a.h, lit(pal::VOID));
    // the grid floor: rows rushing toward the camera, and the lines into the vanishing point
    for (int gz = (cam + 39) / 40 * 40; gz < cam + 1000; gz += 40) {
        const int dz = gz - cam; if (dz < 4) continue;
        const int y16 = GHZ * 16 + 60 * GF * 16 / dz; if (y16 >= 320 * 16) continue;
        const int lv = (alpha * clamp1k(1024 - dz * 1024 / 1000) / 1024 * 8 + 512) / 1024;
        if (lv > 0) scanr::box(c, a.x, mapY(a, y16), a.w, 1, gridL(lv));
    }
    {
        const int lv = (alpha * 6 / 10 * 8 + 512) / 1024;
        if (lv > 0) for (int gx = -1200; gx <= 1200; gx += 60)
            rline(c, mapX(a, GVX * 16 + gx * GF * 16 / 1000), mapY(a, GHZ * 16 + 60 * GF * 16 / 1000),
                  mapX(a, GVX * 16 + gx * (320 - GHZ) * 16 / 60), mapY(a, 320 * 16), gridL(lv));
    }
    // the towers, far to near
    Tower tw[kGibsonTowers];
    int ord[kGibsonTowers], dzs[kGibsonTowers], nv = 0;
    for (int i = 0; i < kGibsonTowers; i++) {
        const Tower& t = tw[i] = tower(p.seed * 2654435761u + 77u, i);
        const int dz = ((t.z - cam) % GZ + GZ) % GZ; if (dz <= 8) continue;
        int j = nv++; while (j > 0 && dzs[j - 1] < dz) { dzs[j] = dzs[j - 1]; ord[j] = ord[j - 1]; j--; }
        dzs[j] = dz; ord[j] = i;
    }
    const int flick = (int)(p.ms * 6 / 1000);
    for (int n = 0; n < nv; n++) {
        const int i = ord[n], dz = dzs[n];
        const Tower& t = tw[i];
        const int ht = t.h * clamp1k(rise * 1434 / 1024 - t.rise * 410 / 1024) / 1024;
        const int x016 = GVX * 16 + (t.x - t.w / 2) * GF * 16 / dz, x116 = GVX * 16 + (t.x + t.w / 2) * GF * 16 / dz;
        const int yb16 = GHZ * 16 + 60 * GF * 16 / dz, yt16 = yb16 - ht * GF * 16 / dz;
        if (x116 < 0 || x016 > 480 * 16 || ht <= 1) continue;
        const int fade = alpha * clamp1k((1024 - dz * 1024 / GZ) * 16 / 10) / 1024 * clamp1k(dz * 1024 / 40) / 1024;
        const int lv = (fade * 8 + 512) / 1024; if (lv <= 0) continue;
        const int X0 = mapX(a, x016), X1 = imax(X0 + 1, mapX(a, x116)), YT = mapY(a, yt16), YB = imax(YT + 1, mapY(a, yb16));
        // the depth edge's far end, between the tower and the vanishing point (its top is above YT for a tower lower
        // than the eye, so the edge's own rows count in the cull)
        const int dz2 = dz + t.w, ex16 = GVX * 16 + (t.x > 0 ? t.x - t.w / 2 : t.x + t.w / 2) * GF * 16 / dz2;
        const int eb16 = GHZ * 16 + 60 * GF * 16 / dz2, et16 = eb16 - ht * GF * 16 / dz2;
        const int sx = t.x > 0 ? X0 : X1 - 1, ex = mapX(a, ex16), ET = mapY(a, et16);
        // cull: everything this tower draws lies in rows min(YT-1, ET, top data row)..YB and columns
        // min(X0-1, ex)..max(X1, ex) (the top row of data cells can stand up to one cell above YT)
        const int cw16 = (x116 - x016) / 6, ch16 = imax(16, 8 * GF * 16 / dz);
        const int top = imin(imin(YT - 1, ET), mapY(a, yt16 - ch16) - 1);
        if (YB < c.y0 || top >= c.y0 + c.h || imax(X1, ex) < c.lo || imin(X0 - 1, ex) >= c.hi) continue;
        const uint16_t nc = neonL(t.c, lv);
        scanr::box(c, X0, YT, X1 - X0, YB - YT, tint(t.c, lv));
        // data cells: lit windows flickering in rows; only the rows that can reach the slice
        const int rlo = imax(0, (yb16 - bot16) / ch16 - 2), rhi = (yb16 - top16) / ch16 + 1;
        for (int r = rlo; r <= rhi && r * ch16 < yb16 - yt16 - 16 && r < 48; r++) for (int cc = 0; cc < 5; cc++) {
            if (h10(p.seed + (uint32_t)i * 97u, (uint32_t)(r * 13 + cc * 7 + flick + (r + cc) * 3 / 10)) <= 563) continue;
            const int fx16 = x016 + cw16 / 2 + cc * cw16, fy16 = yb16 - (r + 1) * ch16 + ch16 / 5;
            const int bx = mapX(a, fx16), by = mapY(a, fy16);
            scanr::box(c, bx, by, imax(1, mapX(a, fx16 + cw16 * 6 / 10) - bx), imax(1, mapY(a, fy16 + ch16 * 6 / 10) - by), nc);
        }
        if (lv >= 3) scanr::frame(c, X0 - 1, YT - 1, X1 - X0 + 2, YB - YT + 2, neonL(t.c, lv / 3));   // the glow
        scanr::frame(c, X0, YT, X1 - X0, YB - YT, nc);
        // the depth edges toward the vanishing point
        rline(c, sx, YT, ex, mapY(a, et16), nc);
        rline(c, ex, mapY(a, et16), ex, mapY(a, eb16), nc);
        rline(c, sx, YB - 1, ex, mapY(a, eb16), nc);
    }
    // the pager, on the grid floor for a third of a second of the dive
    { int cx16, yb16, w16, h16;
      if (pagerGeom(p, cx16, yb16, w16, h16)) {
        uieng::Rect r; gibsonPagerBox(p, r);
        const int bx = r.x, by = r.y, bw = r.w, bh = r.h;
        const uint16_t body = lit(k.c[ink::GIBSON_PAGER]), scr = k.c[ink::GIBSON_SCREEN], led = k.c[ink::GIBSON_LED];
        if (bw >= 4 && bh >= 3) { scanr::box(c, bx + 1, by, bw - 2, 1, body); scanr::box(c, bx, by + 1, bw, bh - 2, body); scanr::box(c, bx + 1, by + bh - 1, bw - 2, 1, body); }
        else scanr::box(c, bx, by, bw, bh, body);
        const int sx = bx + bw / 10, sy = by + bh * 18 / 100, sw = imax(1, bw * 55 / 100), sh = imax(1, bh * 42 / 100);
        scanr::box(c, sx, sy, sw, sh, lit(C::mix(scr, pal::VOID, 13, 16)));
        if ((p.ms * 4 / 1000) & 1) {
            scanr::box(c, sx + imax(1, sw / 10), sy + sh / 5, imax(1, sw * 3 / 4), imax(1, sh / 4), lit(scr));
            scanr::box(c, sx + imax(1, sw / 10), sy + sh * 3 / 5, imax(1, sw * 45 / 100), imax(1, sh / 5), lit(scr));
        }
        for (int b = 0; b < 3; b++) scanr::box(c, bx + bw * 70 / 100, by + bh * (20 + b * 22) / 100, imax(1, bw * 18 / 100), imax(1, bh * 14 / 100), lit(C::mix(body, pal::VOID, 1, 2)));
        scanr::box(c, bx + bw * 5 / 100, by + bh * 72 / 100, imax(1, bw * 8 / 100), imax(1, bh * 12 / 100), lit(((p.ms * 6 / 1000) & 1) ? led : C::mix(led, pal::VOID, 2, 3)));
      } }
    // the picture: grows out of the vanishing point in the flood (in), shrinks back into it (out)
    const int grow = out ? shrink : fl;
    if (grow > 0 && p.v) {
        const int g2 = grow * grow / 1024, w = a.w * g2 / 1024, h = a.h * g2 / 1024;
        if (w > 0 && h > 0) {
            const int cy = mapY(a, (GHZ + 20) * 16 + 20 * 16 * grow / 1024);
            const int rx = a.x + a.w / 2 - w / 2, ry = cy - h / 2;
            const uint16_t glow = lit(out ? k.c[ink::GIBSON_NEON0] : flood);
            scanr::frame(c, rx - 2, ry - 2, w + 4, h + 4, lit(C::mix(glow, pal::VOID, 1, 2)));
            scanr::frame(c, rx - 1, ry - 1, w + 2, h + 2, glow);
            uint16_t lut[16]; videoLut(*p.v, lut);
            for (int g = 0; g < 16; g++) lut[g] = lit(lut[g]);
            videoScaled(c, *p.v, p.videoMs, rx, ry, w, h, lut);
        }
    }
}

// --- Rune rain, Hex decode, Cascade, Tube (prototype transitions.html) -----------------------------------------------
// Each is drawn row by row from the area's own coordinates (columns of 12 px, cells of 16 px), so a strip draws exactly its
// own rows. Any fade is a colour mixed once on the 16-entry palette side, never a per-pixel blend.
namespace fxi {
// One row of the video through `lut` at area-relative source row `ry` (real px), columns x0..x1 (panel x), into `row`
// (already offset so row[x] is column x). Past the clip's edge (an odd area): black.
inline void vrow(uint16_t* row, const uint8_t* fr, const scanr::RadarVideo& v, int ax, int ry, int x0, int x1, const uint16_t lut[16]) {
    const int sy = ry >> 1;
    if (sy < 0 || sy >= v.h) { for (int x = x0; x < x1; x++) row[x] = pal::VOID; return; }
    for (int x = x0; x < x1; x++) { const int sx = (x - ax) >> 1; row[x] = sx < v.w ? lut[vpx(fr, v.w, sx, sy)] : (uint16_t)pal::VOID; }
}
inline const uint8_t* vframe(const scanr::RadarVideo& v, uint32_t ms) { return v.px + (size_t)scanr::videoFrame(v, ms) * size_t((v.w * v.h + 1) / 2); }
// The clip with the in's progress `q`, or the out run backwards: the prototypes' p (0 = nothing, 1024 = the picture).
inline int pOf(const Play& p) { const int q = clamp1k(p.t); return p.out ? 1024 - q : q; }
inline int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
}  // namespace fxi

namespace runerain {
constexpr int kColW = 12, kStep = 7, kTrail = 4, kMaxCols = 48;   // a column is 12 px (6 cells); glyphs 10 px every 14 rows
// The head's row in cells for column noise n (0..1023) at progress q: the heads fall at different speeds and the last one
// clears the bottom (plus its trail) exactly at q = 1024.
inline int head(int q, int n, int ch) { return (q * ((19 * ch) / 10 + 12) - n * ((9 * ch) / 10)) / 1024; }
}  // namespace runerain

// Columns of the board's own runes fall; the picture is left in their wake (in), or is eaten from the top (out).
inline void drawRuneRain(scanr::S& s, const Play& p) {
    using namespace fxi; using namespace runerain;
    if (ends(s, p)) return;
    scanr::S c(nullptr, 0, 0, 0);
    if (!clipTo(s, p.area, c)) return;
    const uieng::Rect& a = p.area;
    const int q = clamp1k(p.t), ch = (a.h + 1) / 2;
    const int ncol = imin(kMaxCols, ((a.w + 1) / 2 + 5) / 6);
    const uint32_t seed = p.seed * 2654435761u + 0x2545f491u;
    const Ink k = inkFor(FX_RUNERAIN, 0);
    typedef ui::Canvas C;
    const uint16_t trail[kTrail] = {k.c[ink::RUNERAIN_HEAD], k.c[ink::RUNERAIN_RUNE], C::mix(pal::VOID, k.c[ink::RUNERAIN_RUNE], 3, 4), C::mix(pal::VOID, k.c[ink::RUNERAIN_RUNE], 1, 2)};
    int hd[kMaxCols];
    for (int i = 0; i < ncol; i++) hd[i] = head(q, h10(seed, (uint32_t)(i + 9)), ch);
    uint16_t lut[16] = {0}; const uint8_t* fr = nullptr;
    if (p.v) { videoLut(*p.v, lut); fr = vframe(*p.v, p.videoMs); }
    const int y0 = c.y0, y1 = c.y0 + c.h;
    for (int y = y0; y < y1; y++) {
        const int cy = (y - a.y) >> 1;
        uint16_t* row = c.px + (y - c.y0) * c.stride - c.lo;
        const int ia = (c.lo - a.x) / kColW, ib = (c.hi - 1 - a.x) / kColW;
        for (int i = ia; i <= ib && i < ncol; i++) {
            const int xa = imax(c.lo, a.x + i * kColW), xb = imin(c.hi, a.x + (i + 1) * kColW);
            const bool vid = p.out ? cy >= hd[i] : cy < hd[i] - 12;
            if (vid && fr) vrow(row, fr, *p.v, a.x, y - a.y, xa, xb, lut);
            else for (int x = xa; x < xb; x++) row[x] = pal::VOID;
        }
    }
    if (q <= 0 || q >= 1024) return;
    const int phase = (int)(p.ms / 167u);                                   // the glyphs flicker six times a second
    for (int i = 0; i < ncol; i++) {
        const int gx = a.x + i * kColW + 1;
        if (gx >= c.hi || gx + 10 <= c.lo) continue;
        for (int kk = kTrail - 1; kk >= 0; kk--) {                          // the head last, on top
            const int gy = floorDiv(hd[i] - kk * kStep, kStep) * kStep;
            if (gy < -6 || gy >= ch) continue;
            const int py = a.y + gy * 2;
            if (py >= y1 || py + 10 <= y0) continue;
            const uint8_t* g = ui::runeBits((i * 5 + kk + phase) % ui::RUNE_N);
            for (int j = 0; j < ui::RUNE_S; j++) for (int b = 0; b < ui::RUNE_S;) {
                if (!((g[j] >> (ui::RUNE_S - 1 - b)) & 1)) { b++; continue; }
                int n = 1; while (b + n < ui::RUNE_S && ((g[j] >> (ui::RUNE_S - 1 - (b + n))) & 1)) n++;
                scanr::box(c, gx + b * 2, py + j * 2, n * 2, 2, trail[kk]); b += n;
            }
        }
    }
}

namespace hexdecode {
constexpr int kCell = 16;
// 3x5 hex digits, one nibble row each (bit 2 = left).
inline constexpr uint8_t kDigits[16][5] = {{7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},{7,4,7,1,7},{7,4,7,5,7},{7,1,1,2,2},
                                           {7,5,7,5,7},{7,5,7,1,7},{2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},{7,4,6,4,4}};
inline void digit(scanr::S& c, int x, int y, int d, uint16_t col) {   // 6 x 10 px
    for (int j = 0; j < 5; j++) for (int b = 0; b < 3;) {
        if (!((kDigits[d][j] >> (2 - b)) & 1)) { b++; continue; }
        int n = 1; while (b + n < 3 && ((kDigits[d][j] >> (2 - (b + n))) & 1)) n++;
        scanr::box(c, x + b * 2, y + j * 2, n * 2, 2, col); b += n;
    }
}
}  // namespace hexdecode

// The picture is stored as hex: 16 px cells scramble in as flickering digits (brighter just before they resolve) and
// resolve into the picture in a random order; out runs it backwards.
inline void drawHexDecode(scanr::S& s, const Play& p) {
    using namespace fxi; using namespace hexdecode;
    if (ends(s, p)) return;
    scanr::S c(nullptr, 0, 0, 0);
    if (!clipTo(s, p.area, c)) return;
    const uieng::Rect& a = p.area;
    const int pr = pOf(p);
    const uint32_t seed = p.seed * 2654435761u + 0x7f4a7c15u, tick = (p.ms / 100u) * 0x9E3779B1u;
    const Ink k = inkFor(FX_HEXDECODE, 0);
    typedef ui::Canvas C;
    const uint16_t litEdge = C::mix(k.c[ink::HEXDECODE_LIT], pal::VOID, 1, 2);
    uint16_t lut[16] = {0}; const uint8_t* fr = nullptr;
    if (p.v) { videoLut(*p.v, lut); fr = vframe(*p.v, p.videoMs); }
    const int cya = (c.y0 - a.y) / kCell, cyb = (c.y0 + c.h - 1 - a.y) / kCell, cxa = (c.lo - a.x) / kCell, cxb = (c.hi - 1 - a.x) / kCell;
    for (int cy = cya; cy <= cyb; cy++) for (int cx = cxa; cx <= cxb; cx++) {
        const int th = h10(seed, (uint32_t)(cx * 131 + cy * 7 + 3)) * 614 / 1024;     // 0..614
        const int x0 = imax(c.lo, a.x + cx * kCell), x1 = imin(c.hi, a.x + (cx + 1) * kCell);
        const int y0 = imax(c.y0, a.y + cy * kCell), y1 = imin(c.y0 + c.h, a.y + (cy + 1) * kCell);
        const bool vid = pr > th + 205, digits = !vid && pr > th / 2, lit = pr > th;
        for (int y = y0; y < y1; y++) {
            uint16_t* row = c.px + (y - c.y0) * c.stride - c.lo;
            if (vid && fr) vrow(row, fr, *p.v, a.x, y - a.y, x0, x1, lut);
            else for (int x = x0; x < x1; x++) row[x] = pal::VOID;
        }
        if (!digits) continue;
        const int ox = a.x + cx * kCell, oy = a.y + cy * kCell;
        const uint32_t b = scanr::anoise(seed ^ tick, (uint32_t)(cx * 131 + cy * 7)) & 255;
        const uint16_t col = lit ? k.c[ink::HEXDECODE_LIT] : k.c[ink::HEXDECODE_DIGIT];
        if (lit) scanr::frame(c, ox, oy, kCell, kCell, litEdge);
        digit(c, ox + 1, oy + 3, (int)(b >> 4), col); digit(c, ox + 9, oy + 3, (int)(b & 15), col);
    }
}

namespace cascade {
constexpr int kBlock = 16, kSpan = 410;      // 16 px chunks; each takes 0.4 of the transition to land
}  // namespace cascade

// The picture is built (in) or torn down (out) from 16 px chunks that drop through the dark with a lit edge, the bottom row
// first, in a ragged order; settled chunks are plain picture.
inline void drawCascade(scanr::S& s, const Play& p) {
    using namespace fxi; using namespace cascade;
    if (ends(s, p)) return;
    scanr::S c(nullptr, 0, 0, 0);
    if (!clipTo(s, p.area, c)) return;
    const uieng::Rect& a = p.area;
    const int q = clamp1k(p.t), nbx = (a.w + kBlock - 1) / kBlock, nby = (a.h + kBlock - 1) / kBlock;
    const int rowStep = nby > 1 ? (1024 - kSpan - kSpan) / (nby - 1) : 0, D = a.h + kBlock;
    const uint32_t seed = p.seed * 2654435761u + 0x3c6ef372u;
    const Ink k = inkFor(FX_CASCADE, 0);
    uint16_t lut[16] = {0}; const uint8_t* fr = nullptr;
    if (p.v) { videoLut(*p.v, lut); fr = vframe(*p.v, p.videoMs); }
    const int y0 = c.y0, y1 = c.y0 + c.h;
    scanr::box(c, c.lo, c.y0, c.hi - c.lo, c.h, pal::VOID);
    for (int by = 0; by < nby; by++) {
        const int base = a.y + by * kBlock;
        if (base - D >= y1 && !p.out) continue;                  // cannot reach this strip (lands no lower than base, starts above)
        if (base + kBlock + D <= y0 && p.out) continue;
        for (int bx = 0; bx < nbx; bx++) {
            const int xa = imax(c.lo, a.x + bx * kBlock), xb = imin(c.hi, a.x + (bx + 1) * kBlock);
            if (xa >= xb) continue;
            const int st = h10(seed, (uint32_t)(bx * 37 + by * 1009 + 7)) * kSpan / 1024 + (nby - 1 - by) * rowStep;
            const int l = clamp1k((q - st) * 1024 / kSpan);
            int oy;
            if (!p.out) { if (l <= 0) continue; const int inv = 1024 - l; oy = -(inv * inv / 1024) * D / 1024; }
            else { if (l >= 1024) continue; oy = (l * l / 1024) * D / 1024; }
            const int ty = base + oy, ya = imax(y0, ty), yb = imin(y1, ty + kBlock);
            if (ya >= yb) continue;
            const int bw = imin(kBlock, a.w - bx * kBlock);
            for (int y = ya; y < yb; y++) {
                const int ry = y - oy - a.y;                      // the source row inside the area
                if (ry < by * kBlock || ry >= by * kBlock + kBlock || ry >= a.h) { continue; }
                uint16_t* row = c.px + (y - c.y0) * c.stride - c.lo;
                if (fr) vrow(row, fr, *p.v, a.x, ry, xa, xb, lut);
            }
            if (l > 0 && l < 1024) scanr::frame(c, a.x + bx * kBlock, ty, bw, imin(kBlock, a.h - by * kBlock), k.c[ink::CASCADE_EDGE]);
        }
    }
}

namespace tube {
constexpr int kDotP = 80, kLineP = 358;     // progress where the dot becomes a line, and where the picture starts to open
}  // namespace tube

// A power-down tube: a dot flares, stretches into a line, and the picture opens out of it, scanlined, with a glowing rim;
// out is the same run backwards (the picture closes to a line, the line shrinks to a dot, the dot goes out).
inline void drawTube(scanr::S& s, const Play& p) {
    using namespace fxi; using namespace tube;
    if (ends(s, p)) return;
    scanr::S c(nullptr, 0, 0, 0);
    if (!clipTo(s, p.area, c)) return;
    const uieng::Rect& a = p.area;
    typedef ui::Canvas C;
    const int pr = pOf(p), sc = imax(1, a.h / 160), lineH = 2 * sc, cyc = a.y + a.h / 2, cxc = a.x + a.w / 2;
    const Ink k = inkFor(FX_TUBE, 0);
    const uint16_t line = k.c[ink::TUBE_LINE], glow = k.c[ink::TUBE_GLOW];
    scanr::box(c, c.lo, c.y0, c.hi - c.lo, c.h, pal::VOID);
    if (pr <= 0) return;
    if (pr < kLineP) {
        const int dotR = imin(pr, kDotP) * (3 * sc) / kDotP;
        const int hw = imax(dotR, (a.w / 2) * imax(0, pr - kDotP) / (kLineP - kDotP));
        if (hw <= 0 && pr < 16) return;
        const uint16_t halo = C::mix(pal::VOID, glow, 1, 2);
        scanr::box(c, cxc - hw - sc, cyc - lineH / 2 - sc, 2 * hw + 2 * sc, lineH + 2 * sc, halo);       // bloom around the line
        if (dotR > 0 && hw <= dotR + sc) { ellipse(c, cxc, cyc, dotR + 2 * sc, dotR + 2 * sc, halo); ellipse(c, cxc, cyc, dotR, dotR, glow); }
        scanr::box(c, cxc - hw, cyc - lineH / 2, 2 * hw, lineH, line);
        if (dotR > 0 && hw <= dotR + sc) ellipse(c, cxc, cyc, imax(0, dotR - sc), imax(0, dotR - sc), line);
        return;
    }
    const int u = (pr - kLineP) * 1024 / (1024 - kLineP), ue = u * (2048 - u) / 1024;      // eased open
    const int hh = imax(lineH, a.h * ue / 1024), top = cyc - hh / 2;
    uint16_t lut[16] = {0}, dim[16] = {0};
    if (p.v) { videoLut(*p.v, lut); for (int g = 0; g < 16; g++) dim[g] = C::mix(lut[g], pal::VOID, 1, 4); }
    const uint8_t* fr = p.v ? vframe(*p.v, p.videoMs) : nullptr;
    const int ya = imax(c.y0, top), yb = imin(c.y0 + c.h, top + hh);
    if (fr && p.v->w > 0) {
        const uint32_t stx = ((uint32_t)p.v->w << 16) / (uint32_t)a.w, sty = ((uint32_t)p.v->h << 16) / (uint32_t)hh;
        for (int y = ya; y < yb; y++) {
            const int sy = imin(p.v->h - 1, (int)(((uint64_t)(y - top) * sty) >> 16));
            const uint16_t* L = ((y - a.y) % 3 == 0) ? dim : lut;               // a scanline every third row
            uint16_t* row = c.px + (y - c.y0) * c.stride - c.lo;
            uint32_t acc = (uint32_t)((uint64_t)(c.lo - a.x) * stx);
            for (int x = c.lo; x < c.hi; x++, acc += stx) row[x] = L[vpx(fr, p.v->w, imin(p.v->w - 1, (int)(acc >> 16)), sy)];
        }
    }
    if (pr < 970) {                                                             // the glowing rim, burning out as the tube opens
        const uint16_t rim = C::mix(line, glow, imin(pr, 970) - kLineP, 970 - kLineP);
        const uint16_t halo = C::mix(pal::VOID, glow, 1, 2);
        scanr::box(c, a.x, top, a.w, lineH, rim); scanr::box(c, a.x, top + hh - lineH, a.w, lineH, rim);
        scanr::box(c, a.x, top - sc * 2, a.w, sc * 2, halo); scanr::box(c, a.x, top + hh, a.w, sc * 2, halo);
    }
}

// --- the hold (Task 4 ruling 2) ---------------------------------------------------------------------------------------
// The in ends on the plain video; during the first kHoldDryMs of the hold a transition may lay something over it. Bleed:
// a few of the in's splatter spots (the same places) drying dark and shrinking away, in four shades on the palette (no per-
// pixel blend). Every other transition: nothing. p.ms is the time since the hold began; from kHoldDryMs on, nothing.
// Drawn over the video, before the words. Pure function of Play, strip-safe (the same contract as draw).
inline void holdBleed(scanr::S& s, const Play& p) {
    if (p.ms >= kHoldDryMs) return;
    scanr::S c(nullptr, 0, 0, 0);
    if (!fxi::clipTo(s, p.area, c)) return;
    const uint32_t L = fxi::lenOf(p);
    bleed::splatter(c, p.area, p.seed * 2654435761u + 0x1b873593u, 1024, L, L + p.ms, (int)p.ms);   // the in's seed: the in's spots
}
template <class S>
inline void holdOverlay(S& s, const Play& p) {
    if (p.fx == FX_BLEED) holdBleed(s, p);
}

template <class S>
inline void draw(S& s, const Play& p) {
    switch (p.fx) {
    case FX_BLEED:  drawBleed(s, p); break;
    case FX_GIBSON: drawGibson(s, p); break;
    case FX_RUNERAIN:  drawRuneRain(s, p); break;
    case FX_HEXDECODE: drawHexDecode(s, p); break;
    case FX_CASCADE:   drawCascade(s, p); break;
    case FX_TUBE:      drawTube(s, p); break;
    default: drawCut(s, p); break;      // each transition task adds its case; any not built yet falls back to a cut
    }
}

}  // namespace alertfx
