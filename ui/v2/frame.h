// frame.h -- the 2.0 runner's slice loop, shared by the board (device/engine_adapter.cpp) and the host speed gate
// (sim/bench_v2_scan.cpp): which parts of the rows [y0,y1) are composed for the pending frame, and how many pixels.
//
// The shape of scanframe::slice (ui/scan_frame.h) without the radar window: for each 16-row strip, the runner's
// column REGIONS that touch it (v2run::Runner::regions, a screen with no classic block), else the whole strip.
// Regions are valid only against a panel mirror (`mirrorValid`): without one the whole strip is repainted.
//
// Stage receives what was composed:
//   full(sy, buf, sh)                    the whole width of rows [sy, sy+sh)
//   region(sy, buf, sh, lo, w, id)       one region's columns, packed in buf; id = its index in rg
// compose(S&) composes one strip (or one region of it) of the current screen.
#pragma once
#include "../scan_frame.h"

namespace v2frame {

// The adapter's "a frame is pending" (device/main.cpp snapshots, and so presents, only when it is false). owned: the
// runner draws the whole screen (no classic block, not the v1-chrome fallback), its v1 engine drained after each commit.
inline bool framePending(bool owned, bool v1Pending, bool runnerPending) { return owned ? runnerPending : v1Pending; }

template <class Stage, class Compose>
void slice(const uieng::Rect* rg, int nr, int W, int y0, int y1, uint16_t* buf, bool mirrorValid, Stage& stage,
           Compose& compose, uimeter::Count& n) {
    for (int sy = y0; sy < y1; sy += 16) {
        const int sh = (sy + 16 > y1) ? (y1 - sy) : 16;
        if (nr > 0 && mirrorValid) {
            for (int i = 0; i < nr; ++i) {
                if (rg[i].y >= sy + sh || rg[i].y + rg[i].h <= sy) continue;
                const int lo = rg[i].x < 0 ? 0 : rg[i].x, hi = rg[i].x + rg[i].w > W ? W : rg[i].x + rg[i].w;
                if (hi <= lo) continue;
                scanr::S s{buf, W, sy, sh, lo, hi};   // buf holds just this region's columns, packed
                compose(s);
                n.drawn += (uint32_t)(hi - lo) * (uint32_t)sh;
                stage.region(sy, buf, sh, lo, hi - lo, i);
            }
        } else {
            scanr::S s{buf, W, sy, sh};
            compose(s);
            n.drawn += (uint32_t)W * (uint32_t)sh;
            stage.full(sy, buf, sh);
        }
    }
}

}  // namespace v2frame
