// ui/v2/meter.h -- HOST AND WASM ONLY: never include this from device/ or compile it into the firmware (as ui/meter.h).
// The v2 meter (Designer 2.0): what a screen of a 2.0 theme costs through the runner's loop (ui/v2/loop.h, the one copy the
// benches share), relative to the built-in theme's own cost. The gate is relative: both budgets are the built-in theme's cost
// +15%. The cost unit is composed pixels weighted per block type (meter_weights.inc, fitted to Waveshare timings by
// tools/meterfit_v2.py: one meter unit = 0.22 us on the board, docs/v2/format.md "The speed meter"), not milliseconds. The cost is the dot product of a frame's counts
// (Features) with the weights (Weights); the counts are doubles (host/wasm only, so v2-nofloat-check skips this file).
#pragma once
#include "loop.h"
#include "../../sim/v2_samples.h"
#include <memory>
#include <vector>
#include <stdint.h>
#include <stdio.h>

namespace v2meter {

constexpr int PASSES = 120, STEP_MS = 33, BUDGET_PCT = 115, AMBER_PCT = 90;

using v2theme::B_TOUCHPAD;
#include "meter_weights.inc"

struct Cost { uint32_t entry, slow, avg; };  // frame 0's cost; the largest, and the mean, cost of frames 1..end (avg over those that composed something, else 0)
struct Budget { uint32_t entry, avg, slow; };   // slow is information only: judge() does not gate on it
enum Status { GREEN, AMBER, RED };

namespace detail {

inline uint64_t overlap(const uieng::Rect& g, const v2theme::Rect16& b) {
    const int x0 = g.x > b.x ? g.x : b.x, x1 = g.x + g.w < b.x + b.w ? g.x + g.w : b.x + b.w;
    const int y0 = g.y > b.y ? g.y : b.y, y1 = g.y + g.h < b.y + b.h ? g.y + g.h : b.y + b.h;
    return x1 > x0 && y1 > y0 ? (uint64_t)(x1 - x0) * (uint64_t)(y1 - y0) : 0;
}

// A text, value (show == SH_TEXT) or button block is charged for its ink (the label's extent, v2draw::inkRect: the one copy of
// draw's placement) at the type weight, not for its box; a block with a bg also pays its box at kWeightBg (the fill; the same
// weight the background pays, the only measured fill figure). `ink[k]` is block k's ink rect in this frame (w or h 0: none).
// Every other block pays its rect. `ink` may be null (every block pays its rect).
// One frame's cost has three parts, /1000: per composed region its area at the background weight plus, for every block of the
// screen, the block's area inside the region at the block type's weight; kWeightFrame once per frame that composed anything;
// and the pass term, kWeightPass per compose call plus kPass[type] per block per call whose strip it overlaps (detail::passes).
// Rows (n = 0) are the full-width span the slices covered.
inline bool textLike(const v2theme::Block& b) { return b.type == v2theme::B_TEXT || b.type == v2theme::B_BUTTON || (b.type == v2theme::B_VALUE && b.show == v2theme::SH_TEXT); }

// The compose calls v2frame::slice (ui/v2/frame.h) makes for this shape: per 16-row strip of [y0,y1), one per region that
// meets the strip with a non-empty column span (clipped to [0,W)), or one full-width call in rows mode (n == 0). `touch`
// (nullable; t.screens[screen].n entries, overwritten) gets per block the calls whose rect overlaps the block's box (the touch
// test in v2draw::compose).
inline uint32_t passes(const v2loop::Shape& sh, const v2theme::Theme& t, int screen, uint32_t* touch) {
    const v2theme::Screen& sc = t.screens[screen];
    if (touch) for (int k = 0; k < sc.n; ++k) touch[k] = 0;
    uint32_t calls = 0;
    auto call = [&](int lo, int hi, int sy, int sh16) {
        ++calls;
        if (!touch) return;
        for (int k = 0; k < sc.n; ++k) {
            const v2theme::Rect16& r = t.blocks[sc.first + k].r;
            if (r.y >= sy + sh16 || r.y + r.h <= sy || r.x >= hi || r.x + r.w <= lo) continue;
            ++touch[k];
        }
    };
    for (int sy = sh.y0; sy < sh.y1; sy += 16) {
        const int h = (sy + 16 > sh.y1) ? (sh.y1 - sy) : 16;
        if (sh.n > 0) {
            for (int i = 0; i < sh.n; ++i) {
                const uieng::Rect& g = sh.r[i];
                if (g.y >= sy + h || g.y + g.h <= sy) continue;
                const int lo = g.x < 0 ? 0 : g.x, hi = g.x + g.w > v2loop::W ? v2loop::W : g.x + g.w;
                if (hi <= lo) continue;
                call(lo, hi, sy, h);
            }
        } else call(0, v2loop::W, sy, h);
    }
    return calls;
}

// The pixel weight of a block: kWeightX2[type] when its text scale is >= 2, else kWeight[type] (a glyph pixel of a scale-2 block is a
// filled 2x2 square, which costs less per screen pixel than a scale-1 one; kWeightX2 = kWeight where not measured). Known limit: a block
// with "fit" set picks its scale per line at draw time (scanr::fitScale), which is not modelled: it keeps kWeight. The tables are
// parameters so a test can give them different values.
inline uint16_t blockWeight(const v2theme::Block& b, const uint16_t* w1 = kWeight, const uint16_t* w2 = kWeightX2) {
    if (b.type == v2theme::B_ALERT) return 0;   // the alert block: charged by alertEstimate (below), not per frame
    if (b.type == v2theme::B_SEAL) return kWeightSeal;   // GRIMOIRE: the seal, one weight (no text scale), counted in Features::sealPx
    if (b.type == v2theme::B_EM3) return kWeightEm3[b.part];   // EM3RITUS: a living part, counted in Features::em3Px
    return (b.scale >= 2 && !b.fit) ? w2[b.type] : w1[b.type];
}

}  // namespace detail

// The counts behind a frame's cost (the meter is their dot product with the weights, dot1000). px1/px2 are pixels charged at
// kWeight / kWeightX2 (a block of scale >= 2 that is not "fit"); a text-like block's bg box pixels count in bgPx, as does the
// composed area. `touch` is per block type the sum of the compose calls that touch a block of that type. Sums of frames are
// plain additions; runFeatures averages them.
struct Features {
    double bgPx = 0, frames = 0, passes = 0, sealPx = 0, em3Px[5] = {};   // sealPx: B_SEAL block pixels, charged at kWeightSeal (no pass term: not fitted)
    double px1[B_TOUCHPAD + 1] = {}, px2[B_TOUCHPAD + 1] = {}, touch[B_TOUCHPAD + 1] = {};
};

// Copies of the six weight tables (meter_weights.inc), so a fit or a test can give them other values.
struct Weights {
    uint16_t w1[B_TOUCHPAD + 1], w2[B_TOUCHPAD + 1], bg, frame, seal, em3[5];
    uint32_t pass, kpass[B_TOUCHPAD + 1];
    static Weights current() {
        Weights w;
        for (int i = 0; i <= B_TOUCHPAD; ++i) { w.w1[i] = kWeight[i]; w.w2[i] = kWeightX2[i]; w.kpass[i] = kPass[i]; }
        w.bg = kWeightBg; w.seal = kWeightSeal; for (int i = 0; i < 5; ++i) w.em3[i] = kWeightEm3[i]; w.frame = kWeightFrame; w.pass = kWeightPass;
        return w;
    }
};

namespace detail {

// Adds one frame's counts for the screen (frames += 1 when it composed anything). `fit` blocks count at scale 1 (blockWeight).
inline void frameFeatures(const v2loop::Shape& sh, const v2theme::Theme& t, int screen, const v2theme::Rect16* ink, Features& add) {
    uieng::Rect rows{0, sh.y0, v2loop::W, sh.y1 - sh.y0};
    const uieng::Rect* rg = sh.n ? sh.r : &rows;
    const int n = sh.n ? sh.n : (sh.y1 > sh.y0 ? 1 : 0);
    const v2theme::Screen& sc = t.screens[screen];
    for (int i = 0; i < n; ++i) {
        const uieng::Rect g = rg[i];
        if (g.w <= 0 || g.h <= 0) continue;
        add.bgPx += (double)((uint64_t)g.w * (uint64_t)g.h);
        for (int k = 0; k < sc.n; ++k) {
            const v2theme::Block& b = t.blocks[sc.first + k];
            if (b.type == v2theme::B_ALERT) continue;   // the alert block (2.0 alerts): charged by alertEstimate, not in the scan frame
            if (b.type == v2theme::B_SEAL) { add.sealPx += (double)overlap(g, b.r); continue; }   // GRIMOIRE: the seal paints its whole square
            if (b.type == v2theme::B_EM3) { add.em3Px[b.part] += (double)overlap(g, b.r); continue; }
            double* px = (b.scale >= 2 && !b.fit) ? add.px2 : add.px1;
            if (ink && textLike(b)) {
                px[b.type] += (double)overlap(g, ink[k]);
                if (b.bg.kind) add.bgPx += (double)overlap(g, b.r);
            } else px[b.type] += (double)overlap(g, b.r);
        }
    }
    if (n > 0) add.frames += 1;
    uint32_t touch[v2lim::MAX_BLOCKS_PER_SCREEN] = {};   // a screen has at most this many blocks (the loader's limit)
    add.passes += (double)passes(sh, t, screen, touch);
    for (int k = 0; k < sc.n; ++k)
        if (t.blocks[sc.first + k].type <= B_TOUCHPAD) add.touch[t.blocks[sc.first + k].type] += (double)touch[k];   // as above
}

// The pixel part of the cost (everything but the pass term), thousandths of a meter unit.
inline uint64_t dotPixel1000(const Features& f, const Weights& w) {
    double s = f.bgPx * w.bg + f.frames * w.frame * 1000.0 + f.sealPx * w.seal;
    for (int i = 0; i < 5; ++i) s += f.em3Px[i] * w.em3[i];
    for (int i = 0; i <= B_TOUCHPAD; ++i) s += f.px1[i] * w.w1[i] + f.px2[i] * w.w2[i];
    return (uint64_t)(s + 0.5);
}
// The pass term, in meter units (one unit = 0.22 us on the Waveshare).
inline uint64_t dotPass(const Features& f, const Weights& w) {
    double s = f.passes * w.pass;
    for (int i = 0; i <= B_TOUCHPAD; ++i) s += f.touch[i] * w.kpass[i];
    return (uint64_t)(s + 0.5);
}
// The cost in thousandths of a meter unit: the dot product of the counts with the weights.
inline uint64_t dot1000(const Features& f, const Weights& w) { return dotPixel1000(f, w) + dotPass(f, w) * 1000; }

// The pass term of a frame in meter units (0.22 us each): kWeightPass per compose call plus kPass[type] per block per call
// that touches it.
inline uint64_t passCost(const v2loop::Shape& sh, const v2theme::Theme& t, int screen) {
    Features f;
    frameFeatures(sh, t, screen, nullptr, f);
    return dotPass(f, Weights::current());
}

// The pixel part of a frame (everything but the pass term), in thousandths of a meter unit (frameCost divides by 1000).
inline uint64_t pixelCost(const v2loop::Shape& sh, const v2theme::Theme& t, int screen, const v2theme::Rect16* ink = nullptr) {
    Features f;
    frameFeatures(sh, t, screen, ink, f);
    return dotPixel1000(f, Weights::current());
}

inline uint32_t frameCost(const v2loop::Shape& sh, const v2theme::Theme& t, int screen, const v2theme::Rect16* ink = nullptr) {
    Features f;
    frameFeatures(sh, t, screen, ink, f);
    uint64_t sum = dot1000(f, Weights::current());
    sum /= 1000;
    return sum > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)sum;
}

// Each block of `screen`'s ink rect as the runner's state shows it now (draw's own placement); a block that is not
// text-like gets its rect.
inline void inkOf(const v2theme::Theme& t, int screen, const v2run::Runner& r, std::vector<v2theme::Rect16>& out) {
    const v2theme::Screen& sc = t.screens[screen];
    for (int k = 0; k < sc.n; ++k) {
        v2theme::Rect16 q = t.blocks[sc.first + k].r;
        if (!v2draw::inkRect(t, sc.first + k, r.state(k), q)) q = t.blocks[sc.first + k].r;
        out.push_back(q);
    }
}

}  // namespace detail

// The board's Scan changes while it runs: the channel hops, the counts climb and the spectrum moves, so their rects are
// repainted as well as the radar. The goldens' sample set stays static; this varies a copy for the meter's feed only. Pass k is
// at k * STEP_MS: STEP_MS 33 is the board's ~30 fps (private/logs/v2live-cal-2026-12-02.csv, 40 s single-block runs on the
// Waveshare: radar alone 31 fps, built-in Scan 28 fps). PASSES 120 is a ~4 s window: 360 (12 s) made the designer, which meters
// every screen on each edit, ~3x slower (blocks-demo 2.6 s per edit in wasm). The rates are the same 40 s runs in a
// busy RF environment (the worst case for a performance gate), per simulated second, so they do not depend on STEP_MS:
//  - Channel: the label repainted 3.4/s (not the firmware's 220 ms dwell, device/capture.cpp:46): a hop every CHAN_MS, walking
//    the 13 + 8 channels in order (ui/model.h CHAN24, CHAN5).
//  - Counts: the Wi-Fi count repainted 2.0/s. 5 GHz and BLE were not measured: they are assumed to rise at the same rate.
//  - Spectrum: repainted 2.4/s: one bar changes every SPECTRUM_MS (the block repaints whole: the runner hashes every bar).
constexpr int CHAN_MS = 294, COUNT_MS = 500, SPECTRUM_MS = 417;
inline void liveScene(v2sample::Set& s, int k) {
    static char names[21][8];
    static bool init = false;
    if (!init) {
        for (int i = 0; i < 13; ++i) snprintf(names[i], sizeof names[i], "CH %02d", i + 1);
        static const int c5[8] = {36, 40, 44, 48, 149, 153, 157, 161};
        for (int i = 0; i < 8; ++i) snprintf(names[13 + i], sizeof names[13 + i], "CH %02d", c5[i]);
        init = true;
    }
    const int ms = k * STEP_MS, hop = (ms / CHAN_MS + 5) % 21;   // starts on CH 06, as the sample does
    s.scan.ch = names[hop];
    s.scan.chBand = hop < 13 ? "2.4 GHz" : "5 GHz";
    const long n = ms / COUNT_MS;
    s.scan.wifi += n; s.scan.g5 += n; s.scan.ble += n;
    // The seal (GRIMOIRE): a live seal, as on the board with nodes in range (a node list), not the seeking one that never repaints:
    // the meter charges the worst case, the seal repainting every tick. Nothing but a seal block reads the list.
    static const scanr::SealNode kNodes[6] = {{{0x10, 0x20, 1}, true, 2}, {{0x10, 0x20, 2}, true, 2}, {{0x10, 0x20, 3}, true, 2},
                                              {{0x10, 0x20, 4}, false, 2}, {{0x10, 0x20, 5}, true, 2}, {{0x10, 0x20, 6}, true, 2}};
    s.scan.sealNodes = kNodes; s.scan.nSealNodes = 6;
    // Spectrum: change m (1, 2, ...) moves bar m % N by 37 (mod 101; 37 is coprime with 101, so every change is a new value).
    // Rebuilt from the fixture on every call (never written), so a pass depends on k alone.
    static int bars[scanr::kChannels];
    const int nb = s.scan.nChannels;
    if (!s.scan.channels || nb <= 0 || nb > scanr::kChannels) return;
    const int m = ms / SPECTRUM_MS;
    for (int i = 0; i < nb; ++i) {
        const int changes = m >= i ? (m - i) / nb + (i > 0 ? 1 : 0) : 0;   // count of m' in [1, m] with m' % nb == i
        bars[i] = (s.scan.channels[i] + 37 * changes) % 101;
    }
    s.scan.channels = bars;
}

namespace detail {
// The meter's walk of one screen: PASSES presents, the frame shapes, and per present every block's ink rect (frame i's are
// ink[i * per, (i + 1) * per)). False when the screen does not exist.
inline bool walk(const v2theme::Theme& t, const v2theme::Theme& builtin, int screen, uint8_t palette, const v2draw::Assets* assets,
                 std::vector<v2loop::Shape>& shapes, std::vector<v2theme::Rect16>& inkOut, int alertLevel = -1) {
    if (screen < 0 || screen >= t.nScreens) return false;
    std::unique_ptr<v2run::Runner> r(new v2run::Runner());
    std::unique_ptr<v2sample::Set> set(new v2sample::Set(v2sample::demo(palette)));
    r->begin(&t, &builtin);
    if (assets) r->setAssets(assets);   // the device's runner draws the SD theme's pictures and fonts: the meter counts them
    r->go(screen);
    const int engine = t.wraps(screen);
    if (v2sample::hasEm3(t)) { liveScene(*set, 0); r->settleEm3(v2sample::ctx(*set, engine), 5000); }   // the start-up plays once: not a screen's running cost
    struct Feed {
        v2run::Runner* r; v2sample::Set* set; uint8_t pal; int engine; const v2theme::Theme* t; int screen; int alertLevel; int k = 0; v2esc::Detector esc;
        std::vector<v2theme::Rect16> ink;   // per present: every block's ink rect (frame i = present i: a frame finishes in its pass)
        bool present(v2run::Runner&) {
            if (k >= PASSES) return false;
            const uint32_t now = 5000 + (uint32_t)k * STEP_MS;
            *set = v2sample::demo(pal, now);
            liveScene(*set, k);
            if (alertLevel >= 0) { set->scan.alert.active = true; set->scan.alert.conf = (uint8_t)alertLevel; }   // scan.alert + .low/.med/.high on
            set->scan.animateSweep = true;   // the live board's Scan sweeps; the sample set is static (its goldens stay as they are)
            ++k;
            r->present(v2sample::ctx(*set, engine), now, false, 0, 0, false, esc, 0);
            detail::inkOf(*t, screen, *r, ink);
            return true;
        }
        v2data::Ctx ctx() { return v2sample::ctx(*set, engine); }
    } feed{r.get(), set.get(), palette, engine, &t, screen, alertLevel};
    // Budget 20 strips: a frame finishes in the pass it is presented in (the cost does not depend on the slice size).
    const v2loop::Stats st = v2loop::run(*r, feed, PASSES, v2loop::H / 16);
    shapes = st.shapes;
    inkOut = std::move(feed.ink);
    return true;
}
}  // namespace detail

// Screen `screen` of `t` (`builtin`: the fallback the runner escapes to) through PASSES presents of the sample scene at
// pass k = v2sample::demo(palette, 5000 + k * STEP_MS) (Scan moves, clocks tick). A screen that does not exist costs 0.
inline Cost run(const v2theme::Theme& t, const v2theme::Theme& builtin, int screen, uint8_t palette,
                const v2draw::Assets* assets = nullptr, std::vector<v2loop::Shape>* shapesOut = nullptr, int alertLevel = -1) {
    Cost c{0, 0, 0};
    std::vector<v2loop::Shape> shapes;
    std::vector<v2theme::Rect16> ink;
    if (!detail::walk(t, builtin, screen, palette, assets, shapes, ink, alertLevel)) return c;
    if (shapesOut) *shapesOut = shapes;
    const size_t per = (size_t)t.screens[screen].n;
    uint64_t total = 0, frames = 0;
    for (size_t i = 0; i < shapes.size(); ++i) {
        const uint32_t f = detail::frameCost(shapes[i], t, screen, (i + 1) * per <= ink.size() ? ink.data() + i * per : nullptr);
        if (i == 0) { c.entry = f; continue; }
        if (f > c.slow) c.slow = f;
        if (f > 0) { total += f; ++frames; }
    }
    c.avg = frames ? (uint32_t)(total / frames) : 0;
    return c;
}

// The same walk as run(): the features of frames 1..end summed, divided by the number of frames that composed anything (the
// mean frame run() averages the cost of). Zero when the screen does not exist or nothing composed.
inline Features runFeatures(const v2theme::Theme& t, const v2theme::Theme& builtin, int screen, uint8_t palette) {
    Features sum;
    std::vector<v2loop::Shape> shapes;
    std::vector<v2theme::Rect16> ink;
    if (!detail::walk(t, builtin, screen, palette, nullptr, shapes, ink)) return sum;
    const size_t per = (size_t)t.screens[screen].n;
    for (size_t i = 1; i < shapes.size(); ++i)
        detail::frameFeatures(shapes[i], t, screen, (i + 1) * per <= ink.size() ? ink.data() + i * per : nullptr, sum);
    const double n = sum.frames;
    if (n <= 0) return sum;
    sum.bgPx /= n; sum.passes /= n; sum.sealPx /= n;
    for (double& e : sum.em3Px) e /= n;
    for (int i = 0; i <= B_TOUCHPAD; ++i) { sum.px1[i] /= n; sum.px2[i] /= n; sum.touch[i] /= n; }
    sum.frames = 1;
    return sum;
}

// The budget for a screen standing for `engine` (a v2theme::ScreenKind), or -1 for a plain block screen. An engine screen's
// entry is the built-in's same engine screen's entry +15%; a plain screen's is the dearest built-in entry +15%. Avg, for
// every screen, is the dearest built-in avg +15% (the gated figure for animation). Slow, the dearest built-in slow +15%, is
// reported only: it is not judged.
inline Budget budget(const v2theme::Theme& builtin, int engine, uint8_t palette) {
    uint32_t maxEntry = 0, maxSlow = 0, maxAvg = 0, own = 0;
    const int ownScreen = engine >= 0 ? builtin.screenFor((v2theme::ScreenKind)engine) : -1;
    for (int s = 0; s < builtin.nScreens; ++s) {
        const Cost c = run(builtin, builtin, s, palette);
        if (c.entry > maxEntry) maxEntry = c.entry;
        if (c.slow > maxSlow) maxSlow = c.slow;
        if (c.avg > maxAvg) maxAvg = c.avg;
        if (s == ownScreen) own = c.entry;
    }
    const uint32_t e = ownScreen >= 0 ? own : maxEntry;
    return Budget{(uint32_t)((uint64_t)e * BUDGET_PCT / 100), (uint32_t)((uint64_t)maxAvg * BUDGET_PCT / 100),
                  (uint32_t)((uint64_t)maxSlow * BUDGET_PCT / 100)};
}

inline Status judge(const Cost& c, const Budget& b) {
    if (c.entry > b.entry || c.avg > b.avg) return RED;
    const uint64_t ae = (uint64_t)b.entry * AMBER_PCT / 100, aa = (uint64_t)b.avg * AMBER_PCT / 100;
    if (c.entry > ae || c.avg > aa) return AMBER;
    return GREEN;
}

// ---- The alert estimate (alerts-v2) ----
// An alert pixel costs more than a scan pixel (docs/design-notes.md "meter": 2 to 2.5x on the v1 fit). The v2 alert block is an
// estimate from per-level ratios, not a refit (spec "Meter"), shown labelled "~". Ruling R7: calibrated against the Waveshare's
// compose medians on the built-in theme in Task 5 (private/logs/bootprobe-alerts-v2-2026-12-02.txt): LOW/MED redraw many cheap
// pixels dearly (4.2; the board needs >= 4.03), HIGH redraws fewer, cheaper ones (2.2: R7 said 2.5, but the raised-alert walk now also charges HIGH's full-screen compose, which made 2.5 +16%). Both err high by design (the project's
// accuracy bar, docs/v2/format.md "Accuracy"). Calibrated on one theme: a third-party alert block is an estimate.
// Refit 2026-12-10 after the hepta and radar table speedups (board 31.1/31.4/32.2 ms LOW/MED/HIGH, private/logs/alertcal-builtin-2026-12-10.txt):
// an alert pixel is now cheaper than a scan pixel; estimates 33.0/33.0/34.0 ms (+6/+5/+6%).
constexpr double kAlertPixelRatioLowMed = 0.84, kAlertPixelRatioHigh = 0.25;
inline double alertPixelRatio(int lv) { return lv >= 2 ? kAlertPixelRatioHigh : kAlertPixelRatioLowMed; }

// The estimate per alert level (mean frame while that level's alert shows, meter units) and the worst of them.
// Layer 2 adds `trans`, the heaviest per-level frame while a transition plays (the heavier of a block's in/out), and `transSlow`:
// that frame is under 10 fps, a warning and never a refusal (kTransitionWarn). Both are 0/false with no video block.
struct AlertCost { uint32_t low, med, high, worst; uint32_t trans = 0; bool transSlow = false; };

// ---- Video alerts and transitions (alerts-l2). One unit = 0.22 us on the Waveshare (tools/meterfit_v2.py).
// Board fit 2026-12-10 on docs/v2/examples/alert-video (private/logs/alertcal-video-2026-12-10.txt: compose medians 31.9/34.5/37.2 ms for
// the 288x228 card at LOW/MED and the 480x320 video at HIGH; scan with no alert 5.2 ms). The board's cost barely grows with the area
// (+5 ms for 2.3x the pixels): a shown video block costs kVideoBlock units (~25 ms, cause not yet profiled) plus kVideoPixel1000 per
// 1000 px of its rect. Its rect is charged only as video, never also as composed scan pixels. Estimates 34.8/34.8/39.3 ms (+9/+1/+6%).
constexpr uint32_t kVideoBlock = 114500;
constexpr uint16_t kVideoPixel1000 = 232;
constexpr double kUnitUs = 0.22;
constexpr int kFxN = 11;   // alertfx::FX_N (the test checks it)
// A transition frame's cost over the plain video's (kVideoBlock + its pixels), in percent, per alertfx::Fx (cut, bleed, runerain, hexdecode,
// cascade, sigil, tube, possession, burn, invocation, gibson): the host's worst-strip ratios from sim/bench_alert_fx (16-row strips) rounded
// UP to 0.1, except bleed, board-fitted (full-screen bleed in peaks at 62 ms over a 37 ms steady frame: 180 gives 65.7 ms). Gibson's board
// peak on the card (~45 ms over 34) is under its 170. The other eight are not board-checked.
constexpr uint16_t kFxCost[kFxN] = {100, 180, 140, 120, 190, 240, 140, 200, 150, 270, 170};
constexpr const char* kTransitionWarn = "alert transition below 10 fps";
// Sets the warning from a transition frame of `units`: under 10 fps (100000 us) it warns.
inline void applyTransitionFps(AlertCost& c, uint32_t units) {
    c.trans = units;
    c.transSlow = units > 0 && (double)units * kUnitUs > 100000.0;
}

namespace detail {
// Whether block `k` of the theme shows at alert level `lv` (0 LOW, 1 MED, 2 HIGH; the alert is up; -1: no alert): its own "when" and every
// group above it. A mode that is not an alert mode is taken as shown (the meter does not model it).
inline bool shownAtLevel(const v2theme::Theme& t, int k, int lv) {
    for (int guard = 0; k >= 0 && guard < v2lim::MAX_BLOCKS_PER_SCREEN; ++guard) {
        const v2theme::Block& b = t.blocks[k];
        const v2data::Mode m = (v2data::Mode)b.mode;
        if (m >= v2data::M_SCAN_ALERT && m <= v2data::M_SCAN_ALERT_HIGH) {
            const bool on = lv >= 0 && (m == v2data::M_SCAN_ALERT || (int)(m - v2data::M_SCAN_ALERT_LOW) == lv);
            if (on == b.modeNot) return false;
        }
        k = b.group;
    }
    return true;
}
}  // namespace detail

// The pixels of the alert blocks of `screen` that show at level `lv` (clipped to the screen).
inline uint64_t alertPixels(const v2theme::Theme& t, int screen, int lv) {
    uint64_t px = 0;
    if (screen < 0 || screen >= t.nScreens) return 0;
    const v2theme::Screen& sc = t.screens[screen];
    const v2theme::Rect16 full{0, 0, (int16_t)v2loop::W, (int16_t)v2loop::H};
    for (int k = 0; k < sc.n; ++k) {
        const v2theme::Block& b = t.blocks[sc.first + k];
        if (b.type == v2theme::B_ALERT && detail::shownAtLevel(t, sc.first + k, lv)) {
            const uieng::Rect g{b.r.x, b.r.y, b.r.w, b.r.h};
            px += detail::overlap(g, full);
        }
    }
    return px;
}

// The cost of `screen` (a Scan screen) while an alert shows, per level: the screen's mean frame with the blocks that level hides
// taken out, plus the alert block's pixels at the per-level ratio (alertPixelRatio) x one scan pixel (the screen's own mean cost per composed pixel,
// frame and pass terms left out), per frame while shown. Zero for a screen that does not exist.
inline AlertCost alertEstimate(const v2theme::Theme& t, const v2theme::Theme& builtin, int screen, uint8_t palette) {
    AlertCost out{0, 0, 0, 0};
    if (screen < 0 || screen >= t.nScreens) return out;
    // One scan pixel: the screen with no alert up (blocks that show only during an alert, and the alert blocks, left out).
    std::unique_ptr<v2theme::Theme> h(new v2theme::Theme());
    *h = t;
    const v2theme::Screen& sc = t.screens[screen];
    for (int k = 0; k < sc.n; ++k)
        if (!detail::shownAtLevel(t, sc.first + k, -1)) h->blocks[sc.first + k].r = v2theme::Rect16{0, 0, 0, 0};
    const Features f = runFeatures(*h, builtin, screen, palette);
    const double scanPx1000 = f.bgPx > 0 ? (double)(detail::dotPixel1000(f, Weights::current()) - (uint64_t)(Weights::current().frame * 1000.0 * f.frames)) / f.bgPx : 0;
    uint32_t* dst[3] = {&out.low, &out.med, &out.high};
    for (int lv = 0; lv < 3; ++lv) {
        *h = t;
        for (int k = 0; k < sc.n; ++k) {
            const v2theme::Block& b = t.blocks[sc.first + k];
            // A video block is opaque and redraws its whole rect itself: its area is charged once, as video (below), not also as composed pixels.
            const bool video = b.type == v2theme::B_ALERT && b.alertX < t.nAlertX && t.alertX[b.alertX].video != 0xFF;
            if (video || !detail::shownAtLevel(t, sc.first + k, lv)) h->blocks[sc.first + k].r = v2theme::Rect16{0, 0, 0, 0};
        }
        const uint64_t base = run(*h, builtin, screen, palette, nullptr, nullptr, lv).avg;   // with the alert raised: its other blocks show
        // A rite or clip block: the per-level ratio (layer 1). A video block draws no rite: it is charged kVideoBlock plus kVideoPixel per
        // pixel of its whole rect INSTEAD; its transition frame adds kFxCost of the heavier of in/out on that.
        double add = 0, fxAdd = 0;
        const v2theme::Rect16 full{0, 0, (int16_t)v2loop::W, (int16_t)v2loop::H};
        for (int k = 0; k < sc.n; ++k) {
            const v2theme::Block& b = t.blocks[sc.first + k];
            if (b.type != v2theme::B_ALERT || !detail::shownAtLevel(t, sc.first + k, lv)) continue;
            const uint64_t px = detail::overlap(uieng::Rect{b.r.x, b.r.y, b.r.w, b.r.h}, full);
            const bool video = b.alertX < t.nAlertX && t.alertX[b.alertX].video != 0xFF;
            if (!video) { add += px * alertPixelRatio(lv) * scanPx1000 / 1000.0; continue; }
            const v2theme::AlertX& x = t.alertX[b.alertX];
            const unsigned fi = x.fxIn < kFxN ? x.fxIn : 0, fo = x.fxOut < kFxN ? x.fxOut : 0;
            const unsigned worstPct = kFxCost[fi] > kFxCost[fo] ? kFxCost[fi] : kFxCost[fo];
            const double v = kVideoBlock + px * (double)kVideoPixel1000 / 1000.0;
            add += v;
            fxAdd += v * (worstPct - 100) / 100.0;
        }
        const uint64_t sum = base + (uint64_t)(add + 0.5);
        if (fxAdd > 0) {
            const uint64_t tr = sum + (uint64_t)(fxAdd + 0.5);
            const uint32_t t32 = tr > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)tr;
            if (t32 > out.trans) out.trans = t32;
        }
        *dst[lv] = sum > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)sum;
        if (*dst[lv] > out.worst) out.worst = *dst[lv];
    }
    applyTransitionFps(out, out.trans);
    return out;
}

}  // namespace v2meter
