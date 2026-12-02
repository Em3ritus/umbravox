// ui/v2/meter.h -- HOST AND WASM ONLY: never include this from device/ or compile it into the firmware (as ui/meter.h).
// The v2 meter (Designer 2.0): what a screen of a 2.0 theme costs through the runner's loop (ui/v2/loop.h, the one copy the
// benches share), relative to the built-in theme's own cost. The gate is relative: both budgets are the built-in theme's cost
// +15%, so it needs no board calibration. The cost unit is composed pixels weighted per block type (meter_weights.inc, from
// `make -C sim bench`: host ns per pixel, a text pixel = 1000), not milliseconds. Integer only.
#pragma once
#include "loop.h"
#include "../../sim/v2_samples.h"
#include <memory>
#include <vector>
#include <stdint.h>
#include <stdio.h>

namespace v2meter {

constexpr int PASSES = 120, STEP_MS = 100, BUDGET_PCT = 115, AMBER_PCT = 90;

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
    return (b.scale >= 2 && !b.fit) ? w2[b.type] : w1[b.type];
}

// The pass term of a frame in meter units (microseconds): kWeightPass per compose call plus kPass[type] per block per call
// that touches it.
inline uint64_t passCost(const v2loop::Shape& sh, const v2theme::Theme& t, int screen) {
    const v2theme::Screen& sc = t.screens[screen];
    uint32_t touch[v2lim::MAX_BLOCKS_PER_SCREEN] = {};   // a screen has at most this many blocks (the loader's limit)
    const uint32_t calls = passes(sh, t, screen, touch);
    uint64_t pass = (uint64_t)kWeightPass * calls;
    for (int k = 0; k < sc.n; ++k) pass += (uint64_t)kPass[t.blocks[sc.first + k].type] * touch[k];
    return pass;
}

// The pixel part of a frame (everything but the pass term), in thousandths of a meter unit (frameCost divides by 1000).
inline uint64_t pixelCost(const v2loop::Shape& sh, const v2theme::Theme& t, int screen, const v2theme::Rect16* ink = nullptr) {
    uieng::Rect rows{0, sh.y0, v2loop::W, sh.y1 - sh.y0};
    const uieng::Rect* rg = sh.n ? sh.r : &rows;
    const int n = sh.n ? sh.n : (sh.y1 > sh.y0 ? 1 : 0);
    const v2theme::Screen& sc = t.screens[screen];
    uint64_t sum = 0;
    for (int i = 0; i < n; ++i) {
        const uieng::Rect g = rg[i];
        if (g.w <= 0 || g.h <= 0) continue;
        sum += (uint64_t)g.w * (uint64_t)g.h * kWeightBg;
        for (int k = 0; k < sc.n; ++k) {
            const v2theme::Block& b = t.blocks[sc.first + k];
            if (ink && textLike(b)) {
                sum += overlap(g, ink[k]) * blockWeight(b);
                if (b.bg.kind) sum += overlap(g, b.r) * kWeightBg;
            } else sum += overlap(g, b.r) * blockWeight(b);
        }
    }
    if (n > 0) sum += (uint64_t)kWeightFrame * 1000;   // once per frame that composed anything (0 until validation says partial frames need it)
    return sum;
}

inline uint32_t frameCost(const v2loop::Shape& sh, const v2theme::Theme& t, int screen, const v2theme::Rect16* ink = nullptr) {
    uint64_t sum = pixelCost(sh, t, screen, ink) + passCost(sh, t, screen) * 1000;   // pass cost is in meter units, like kWeightFrame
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

// The board's Scan changes while it runs: the channel hops and the counts climb, so their rects are repainted as well as the
// radar. The goldens' sample set stays static; this varies a copy for the meter's feed only. Pass k is at k * STEP_MS.
//  - Channel: one hop per dwell. The firmware dwells dwellMs = 220 ms per channel (device/capture.cpp:46, the default; the hop
//    is tested at capture.cpp:765 `nowMs - hopAt < dwellMs`; prefs "dwell" can change it) and walks the 13 + 8 channels in
//    order (ui/model.h CHAN24, CHAN5), skipping none by default, so the label changes every 220 ms.
//  - Counts: nothing in the firmware or in private/logs/ bounds the rate (the logs carry boot, heap and frame timings, not
//    per-band discovery rates; capture admits a new device whenever one is heard), so this is a stated assumption: one new
//    signal per band every 2 s. Wi-Fi, 5 GHz and BLE each rise by 1 on that period.
constexpr int DWELL_MS = 220, COUNT_PERIOD_MS = 2000;
inline void liveScene(v2sample::Set& s, int k) {
    static char names[21][8];
    static bool init = false;
    if (!init) {
        for (int i = 0; i < 13; ++i) snprintf(names[i], sizeof names[i], "CH %02d", i + 1);
        static const int c5[8] = {36, 40, 44, 48, 149, 153, 157, 161};
        for (int i = 0; i < 8; ++i) snprintf(names[13 + i], sizeof names[13 + i], "CH %02d", c5[i]);
        init = true;
    }
    const int ms = k * STEP_MS, hop = (ms / DWELL_MS + 5) % 21;   // starts on CH 06, as the sample does
    s.scan.ch = names[hop];
    s.scan.chBand = hop < 13 ? "2.4 GHz" : "5 GHz";
    const long n = ms / COUNT_PERIOD_MS;
    s.scan.wifi += n; s.scan.g5 += n; s.scan.ble += n;
}

// Screen `screen` of `t` (`builtin`: the fallback the runner escapes to) through PASSES presents of the sample scene at
// pass k = v2sample::demo(palette, 5000 + k * STEP_MS) (Scan moves, clocks tick). A screen that does not exist costs 0.
inline Cost run(const v2theme::Theme& t, const v2theme::Theme& builtin, int screen, uint8_t palette,
                const v2draw::Assets* assets = nullptr, std::vector<v2loop::Shape>* shapesOut = nullptr) {
    Cost c{0, 0, 0};
    if (screen < 0 || screen >= t.nScreens) return c;
    std::unique_ptr<v2run::Runner> r(new v2run::Runner());
    std::unique_ptr<v2sample::Set> set(new v2sample::Set(v2sample::demo(palette)));
    r->begin(&t, &builtin);
    if (assets) r->setAssets(assets);   // the device's runner draws the SD theme's pictures and fonts: the meter counts them
    r->go(screen);
    const int engine = t.wraps(screen);
    struct Feed {
        v2run::Runner* r; v2sample::Set* set; uint8_t pal; int engine; const v2theme::Theme* t; int screen; int k = 0; v2esc::Detector esc;
        std::vector<v2theme::Rect16> ink;   // per present: every block's ink rect (frame i = present i: a frame finishes in its pass)
        bool present(v2run::Runner&) {
            if (k >= PASSES) return false;
            const uint32_t now = 5000 + (uint32_t)k * STEP_MS;
            *set = v2sample::demo(pal, now);
            liveScene(*set, k);
            set->scan.animateSweep = true;   // the live board's Scan sweeps; the sample set is static (its goldens stay as they are)
            ++k;
            r->present(v2sample::ctx(*set, engine), now, false, 0, 0, false, esc, 0);
            detail::inkOf(*t, screen, *r, ink);
            return true;
        }
        v2data::Ctx ctx() { return v2sample::ctx(*set, engine); }
    } feed{r.get(), set.get(), palette, engine, &t, screen};
    const size_t per = (size_t)t.screens[screen].n;
    // Budget 20 strips: a frame finishes in the pass it is presented in (the cost does not depend on the slice size).
    const v2loop::Stats st = v2loop::run(*r, feed, PASSES, v2loop::H / 16);
    if (shapesOut) *shapesOut = st.shapes;
    uint64_t total = 0, frames = 0;
    for (size_t i = 0; i < st.shapes.size(); ++i) {
        const uint32_t f = detail::frameCost(st.shapes[i], t, screen, (i + 1) * per <= feed.ink.size() ? feed.ink.data() + i * per : nullptr);
        if (i == 0) { c.entry = f; continue; }
        if (f > c.slow) c.slow = f;
        if (f > 0) { total += f; ++frames; }
    }
    c.avg = frames ? (uint32_t)(total / frames) : 0;
    return c;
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

}  // namespace v2meter
