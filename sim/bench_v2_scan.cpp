// Host speed gate (not part of `test`; `make -C sim bench` runs it): the built-in 2.0 Scan, drawn from blocks by
// the runner, against v1's Scan engine over the same scripted 300-frame live Scan (sweep turning, counts changing
// every 10th frame, a contact appearing and going, the fx history ticking), on three palettes, with a PSRAM-like
// panel mirror (framepresent::Frame, valid after the first frame), exactly as the board composes:
//   v1: Engine::commit + scanframe::slice
//   v2: Engine::commit (the scene and fx history; its schedule drained without drawing) + Runner::present + v2frame::slice
// Exit 1 when v2 composes more pixels than v1 in total or in any frame, or its median per-frame time is over 1.08x
// v1's (best of 3 runs). Plan decision 14.
#include "../ui/v2/runner.h"
#include "../ui/v2/frame.h"
#include "../ui/v2/builtin.h"
#include "../ui/frame_present.h"
#include "../ui/scan_frame.h"
#include "scan_fixture.h"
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

static Run runV1(uint8_t theme) {
    Run out;
    std::vector<uint16_t> front(W * H), back(W * H), buf(W * 16);
    framepresent::Frame f; f.begin(front.data(), back.data(), W, H);
    Stage stage{f};
    std::unique_ptr<scanpres::Engine> e(new scanpres::Engine());
    e->reset(W, H); e->enter();
    for (int i = 0; i <= FRAMES; ++i) {
        const auto t0 = Clock::now();
        fill(e->back(), theme, i);
        e->commit();
        uimeter::Count n;
        while (e->pending()) {
            const auto sl = e->nextSlice(4);
            if (sl.y1 > sl.y0) scanframe::slice(*e, e->scene(), W, H, sl.y0, sl.y1, buf.data(), f.valid(), stage, n);
            if (sl.done) f.present(false, [](uieng::Rect, const uint16_t*, int) {}, 0, H);
        }
        if (i) { out.drawn.push_back(n.drawn); out.us.push_back(usSince(t0)); }   // frame 0 is the entry repaint
    }
    return out;
}

static Run runV2(uint8_t theme, const v2theme::Theme& builtin) {
    Run out;
    std::vector<uint16_t> front(W * H), back(W * H), buf(W * 16);
    framepresent::Frame f; f.begin(front.data(), back.data(), W, H);
    Stage stage{f};
    std::unique_ptr<scanpres::Engine> e(new scanpres::Engine());
    std::unique_ptr<v2run::Runner> r(new v2run::Runner());
    e->reset(W, H); e->enter();
    r->begin(&builtin, &builtin);
    const v2esc::Detector esc;
    scanr::ChromeState chrome;
    for (int i = 0; i <= FRAMES; ++i) {
        const auto t0 = Clock::now();
        fill(e->back(), theme, i);
        e->commit();
        while (e->pending()) e->nextSlice(H / 16);          // the v1 schedule is drained without drawing (plan decision 2)
        chrome = v2draw::chromeOf(e->scene());
        const v2data::Ctx d{&chrome, &e->scene(), nullptr};
        r->present(d, e->scene().now, false, -1, -1, false, esc);
        uimeter::Count n;
        uieng::Rect rg[v2run::Runner::MAX_REGIONS];
        const int nr = r->regions(rg, v2run::Runner::MAX_REGIONS);
        auto compose = [&](scanr::S& s) { r->compose(s, d); };
        while (r->pending()) {
            const auto sl = r->nextSlice(4);
            if (sl.y1 > sl.y0) v2frame::slice(rg, nr, W, sl.y0, sl.y1, buf.data(), f.valid(), stage, compose, n);
            if (sl.done) f.present(false, [](uieng::Rect, const uint16_t*, int) {}, 0, H);
        }
        if (i) { out.drawn.push_back(n.drawn); out.us.push_back(usSince(t0)); }
    }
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
