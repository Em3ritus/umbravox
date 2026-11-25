// ui/v2/loop.h -- HOST AND WASM ONLY: never include this from device/ or compile it into the firmware (as ui/meter.h).
// The one copy of the runner loop: the board's loop shape for host tests and benches (stage-3 minor M7): device/main.cpp snapshots (and so
// presents) only while no frame is pending, then serves one slice of at most `budget` strips per pass. On a screen the
// runner owns, "pending" is the runner's frame (v2frame::framePending); each slice reads the runner's regions as
// engineadapter::v2Compose does and composes through v2frame::slice into a panel mirror (the PSRAM frame), valid once a
// frame has finished.
//
// Feed: bool present(v2run::Runner&)   the snapshot: advance the scene one step, then Runner::present (false: no more)
//       v2data::Ctx ctx()              what compose reads (the device's Live::ctx(): the LAST snapshot's scene)
#pragma once
#include "runner.h"
#include "frame.h"
#include <string.h>
#include <chrono>
#include <vector>

namespace v2loop {

constexpr int W = 480, H = 320;

// One present's frame: composed pixels, the most regions a slice used (0: rows), the passes' time (present + slices).
// A present that marked nothing is a frame of 0 px (frames stay one per present).
struct Frame { uint32_t px; int regions; uint32_t us; };
// What a finished frame composed (read-only, for the meter): the regions its first slice used, or n = 0 for rows: then
// `rows` is the span (y0, y1) of every slice's strips at full width. A frame that marked nothing has n = 0 and an empty span.
struct Shape { int n = 0; uieng::Rect r[v2run::Runner::MAX_REGIONS]; int y0 = 0, y1 = 0; };
struct Stats {
    std::vector<Frame> frames;                 // finished frames, in order
    std::vector<Shape> shapes;                 // shapes[i] is frames[i]'s
    uint64_t px = 0;                           // composed pixels in all passes (an unfinished frame too)
    int presents = 0;
};
struct Mirror { std::vector<uint16_t> px = std::vector<uint16_t>((size_t)W * H, 0); bool valid = false; };

template <class Feed>
Stats run(v2run::Runner& r, Feed& feed, int passes, int budget, Mirror* m = nullptr) {
    Mirror own;
    Mirror& mr = m ? *m : own;
    Stats st;
    std::vector<uint16_t> buf((size_t)W * 16);
    struct Stage {
        Mirror& m;
        void full(int sy, const uint16_t* b, int sh) { memcpy(m.px.data() + (size_t)sy * W, b, (size_t)W * sh * 2); }
        void region(int sy, const uint16_t* b, int sh, int lo, int w, int) {
            for (int y = 0; y < sh; ++y) memcpy(m.px.data() + (size_t)(sy + y) * W + lo, b + (size_t)y * w, (size_t)w * 2);
        }
    } stage{mr};
    uint32_t framePx = 0, frameUs = 0;
    int frameRegions = 0;
    Shape shape;
    bool shaped = false;
    using Clock = std::chrono::steady_clock;
    for (int pass = 0; pass < passes; ++pass) {
        const auto t0 = Clock::now();
        auto took = [&t0]() { return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - t0).count(); };
        if (!v2frame::framePending(true, false, r.pending())) {
            if (!feed.present(r)) continue;          // the feed has nothing more to show
            ++st.presents;
            if (!r.pending()) { st.frames.push_back(Frame{0, 0, took()}); st.shapes.emplace_back(); continue; }
        }
        if (!r.pending()) continue;
        uieng::Rect rg[v2run::Runner::MAX_REGIONS];
        const int nr = r.regions(rg, v2run::Runner::MAX_REGIONS);
        const auto sl = r.nextSlice(budget);
        const v2data::Ctx d = feed.ctx();
        auto compose = [&](scanr::S& s) { r.compose(s, d); };
        uimeter::Count n;
        if (sl.y1 > sl.y0) v2frame::slice(rg, nr, W, sl.y0, sl.y1, buf.data(), mr.valid, stage, compose, n);
        framePx += n.drawn;
        st.px += n.drawn;
        if (nr > frameRegions) frameRegions = nr;
        if (!shaped) { shape.n = nr; for (int i = 0; i < nr; ++i) shape.r[i] = rg[i]; shape.y0 = sl.y0; shaped = true; }
        if (sl.y1 > shape.y1) shape.y1 = sl.y1;
        frameUs += took();
        if (sl.done) {
            st.frames.push_back(Frame{framePx, frameRegions, frameUs});
            st.shapes.push_back(shape);
            shape = Shape(); shaped = false;
            framePx = 0; frameRegions = 0; frameUs = 0;
            mr.valid = true;
        }
    }
    return st;
}

}  // namespace v2loop
