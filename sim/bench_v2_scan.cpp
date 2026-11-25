// Host speed gate (not part of `test`; `make -C sim bench` runs it): the built-in 2.0 Scan, drawn from blocks by
// the runner, against v1's Scan engine over the same scripted 300-frame live Scan (sweep turning, counts changing
// every 10th frame, a contact appearing and going, the fx history ticking), on three palettes, with a PSRAM-like
// panel mirror (framepresent::Frame, valid after the first frame), exactly as the board composes:
//   v1: Engine::commit + scanframe::slice
//   v2: Engine::commit (the scene and fx history; its schedule drained without drawing) + Runner::present + v2frame::slice
// in the board's loop shape (ui/v2/loop.h).
// Exit 1 when v2 composes more pixels than v1 in total or in any frame, or its median per-frame time is over 1.08x
// v1's (best of 3 runs). Plan decision 14.
#include "../ui/v2/runner.h"
#include "../ui/v2/frame.h"
#include "../ui/v2/builtin.h"
#include "../ui/frame_present.h"
#include "../ui/scan_frame.h"
#include "scan_fixture.h"
#include "../ui/v2/loop.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <memory>
#include <vector>

constexpr int W = 480, H = 320, FRAMES = 300;

struct Stage {
    framepresent::Frame& f;
    void full(int sy, const uint16_t* b, int sh) { f.stage(sy, b, sh); }
    void window(int sy, const uint16_t* b, int sh, int lo, int bw) { f.stageWindow(sy, b, sh, lo, bw); }
    void region(int sy, const uint16_t* b, int sh, int lo, int bw, int id) { f.stageRegion(sy, b, sh, lo, bw, id); }
};

// Frame i of the scripted Scan into the engine's back buffer.
static void fill(scanpres::SceneStore& st, uint8_t theme, int i) {
    const uint32_t now = 5000 + 16 * (uint32_t)i;
    st.begin(theme, now); st.animate(true); st.sweep(ui::SW_RADAR); st.fx(true);
    st.gps({true, 3, 12, 500}); st.status(3, true, 78, scanr::Rec::Off);
    st.counts(1665 + 3 * (i / 10), 418 + (i / 40), 2903 + (i / 20));
    st.channel("CH 06", "2.4 GHz");
    for (int k = 0; k < 21; k++) st.setChannel(k, scanfix::CHANNELS[k]);
    for (int k = 0; k < 6; k++) st.addBlip(scanfix::BLIPS[k].bearing, scanfix::BLIPS[k].dist, scanfix::BLIPS[k].band, scanfix::BLIPS[k].lastSeen);
    if (i >= 50 && i < 200) st.addBlip(77, 60, 1, 5000 + 16 * 50);
}

struct Run { std::vector<uint32_t> drawn, us; };
using Clock = std::chrono::steady_clock;
static uint32_t usSince(Clock::time_point t) { return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - t).count(); }

// Both run the board's loop shape (ui/v2/loop.h, stage-3 minor M7): a snapshot only while no frame is pending, then one
// 4-strip slice per pass. One entry per snapshot; the first (the entry repaint) is left out.
static Run runV1(uint8_t theme) {
    Run out;
    std::vector<uint16_t> front(W * H), back(W * H), buf(W * 16);
    framepresent::Frame f; f.begin(front.data(), back.data(), W, H);
    Stage stage{f};
    std::unique_ptr<scanpres::Engine> e(new scanpres::Engine());
    e->reset(W, H); e->enter();
    int i = 0;
    uint32_t px = 0, us = 0;
    while (i <= FRAMES || e->pending()) {
        const auto t0 = Clock::now();
        if (!e->pending()) {
            if (i > FRAMES) break;
            fill(e->back(), theme, i++);
            e->commit();
            if (!e->pending()) { if (i > 1) { out.drawn.push_back(0); out.us.push_back(usSince(t0)); } continue; }
        }
        uimeter::Count n;
        const auto sl = e->nextSlice(4);
        if (sl.y1 > sl.y0) scanframe::slice(*e, e->scene(), W, H, sl.y0, sl.y1, buf.data(), f.valid(), stage, n);
        if (sl.done) f.present(false, [](uieng::Rect, const uint16_t*, int) {}, 0, H);
        px += n.drawn; us += usSince(t0);
        if (sl.done) { if (i > 1) { out.drawn.push_back(px); out.us.push_back(us); } px = us = 0; }
    }
    return out;
}

// The v2 feed: the device's snapshot on Scan (commit, the v1 schedule drained without drawing, then present).
struct V2Feed {
    scanpres::Engine& e;
    v2esc::Detector esc;
    scanr::ChromeState chrome;
    uint8_t theme;
    int i = 0;
    bool present(v2run::Runner& r) {
        if (i > FRAMES) return false;
        fill(e.back(), theme, i++);
        e.commit();
        while (e.pending()) e.nextSlice(H / 16);
        r.present(ctx(), e.scene().now, false, -1, -1, false, esc);
        return true;
    }
    v2data::Ctx ctx() { chrome = v2draw::chromeOf(e.scene()); return v2data::Ctx{&chrome, {&e.scene()}, nullptr}; }
};

static Run runV2(uint8_t theme, const v2theme::Theme& builtin) {
    Run out;
    std::unique_ptr<scanpres::Engine> e(new scanpres::Engine());
    std::unique_ptr<v2run::Runner> r(new v2run::Runner());
    e->reset(W, H); e->enter();
    r->begin(&builtin, &builtin);
    V2Feed feed{*e, {}, {}, theme};
    const v2loop::Stats st = v2loop::run(*r, feed, (FRAMES + 2) * 30, 4);
    for (size_t k = 1; k < st.frames.size(); ++k) { out.drawn.push_back(st.frames[k].px); out.us.push_back(st.frames[k].us); }
    return out;
}

static uint32_t median(std::vector<uint32_t> v) { std::sort(v.begin(), v.end()); return v[v.size() / 2]; }
static uint64_t total(const std::vector<uint32_t>& v) { uint64_t s = 0; for (uint32_t x : v) s += x; return s; }

int main() {
    static v2theme::Theme builtin;
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    if (!v2builtin::load(builtin, scratch.data(), scratch.size())) { printf("bench_v2_scan: built-in theme did not load\n"); return 1; }
    bool ok = true;
    printf("bench_v2_scan: %d live Scan frames, PSRAM mirror; drawn px and median us per frame (best of 3)\n", FRAMES);
    printf("  %-14s %-3s %10s %8s %8s\n", "palette", "", "drawn", "max", "med us");
    for (uint8_t theme : {(uint8_t)pal::TH_UMBRAVOX, (uint8_t)pal::TH_BAPH0MAU5, (uint8_t)pal::TH_COSMICMUFFIN}) {
        pal::setTheme(theme);
        Run a = runV1(theme), b = runV2(theme, builtin);
        uint32_t ma = median(a.us), mb = median(b.us);
        for (int k = 1; k < 3; ++k) {                       // best of 3 runs for the times (the pixel counts are the same)
            ma = std::min(ma, median(runV1(theme).us));
            mb = std::min(mb, median(runV2(theme, builtin).us));
        }
        const uint64_t ta = total(a.drawn), tb = total(b.drawn);
        int worse = 0;
        if (a.drawn.size() != b.drawn.size()) { printf("  frame counts differ: v1 %zu, v2 %zu\n", a.drawn.size(), b.drawn.size()); worse = 1; }
        for (size_t i = 0; i < a.drawn.size() && i < b.drawn.size(); ++i) worse += b.drawn[i] > a.drawn[i];
        const bool pass = tb <= ta && worse == 0 && (uint64_t)mb * 100 <= (uint64_t)ma * 108;
        printf("  %-14s v1  %10llu %8u %8u\n", pal::header(theme), (unsigned long long)ta, *std::max_element(a.drawn.begin(), a.drawn.end()), ma);
        printf("  %-14s v2  %10llu %8u %8u   %s (frames over v1: %d, time %u%%)\n", "", (unsigned long long)tb,
               *std::max_element(b.drawn.begin(), b.drawn.end()), mb, pass ? "ok" : "FAIL", worse, ma ? mb * 100 / ma : 0);
        ok &= pass;
    }
    printf("bench_v2_scan: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
