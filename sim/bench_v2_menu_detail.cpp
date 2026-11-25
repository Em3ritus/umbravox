// Host speed gate for Menu and Detail (stage 6a Task 8; not part of `test`, `make -C sim bench` runs it after
// bench_v2_lists): the built-in 2.0 Menu (brand and plain labels) and Detail (page 0 with the 28-sample chart, page 1,
// page 2 with 2 clients), drawn from blocks by the runner, against v1's composeStrip over the whole panel for the same
// scene, on three palettes. Neither screen has an engine, so a frame is the screen's entry: the runner is sent away and
// back, presents, and the board's loop (ui/v2/loop.h, one 4-strip slice per pass) composes it.
//   v1: composeStrip over 16-row strips of the whole panel
//   v2: Runner::present + v2frame::slice
// Exit 1 when v2 composes more pixels in total than v1, or its median time per frame is over 1.08x v1's (best of 3).
#include "../ui/v2/runner.h"
#include "../ui/v2/frame.h"
#include "../ui/v2/builtin.h"
#include "../ui/menu_render.h"
#include "../ui/detail_render.h"
#include "v2_menu_detail_fixture.h"
#include "../ui/v2/loop.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <memory>
#include <vector>

constexpr int W = 480, H = 320, FRAMES = 100;
using Clock = std::chrono::steady_clock;
static uint32_t usSince(Clock::time_point t) { return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - t).count(); }

struct Run { std::vector<uint32_t> drawn, us; };

// One case: the scene of the screen, and how each side draws it.
struct Case {
    const char* name;
    v2theme::ScreenKind screen;
    menr::MenuScene menu;
    detr::DetailScene detail;
    bool isMenu;
};

static Run runV1(const Case& c) {
    Run out;
    std::vector<uint16_t> buf(W * 16);
    for (int i = 0; i < FRAMES; ++i) {
        const auto t0 = Clock::now();
        uint32_t px = 0;
        for (int y = 0; y < H; y += 16) {
            scanr::S s(buf.data(), W, y, 16);
            if (c.isMenu) menr::composeStrip(s, W, H, c.menu); else detr::composeStrip(s, W, H, c.detail);
            px += (uint32_t)W * (uint32_t)s.h;
        }
        out.us.push_back(usSince(t0)); out.drawn.push_back(px);
    }
    return out;
}

struct Feed {
    const Case& c;
    v2run::Runner* r0 = nullptr;
    int screen, away;
    v2esc::Detector esc;
    scanr::ChromeState chrome;
    int i = 0;
    bool present(v2run::Runner& r) {
        if (i >= FRAMES + 1) return false;
        if (i > 0) { r.go(away); r.go(screen); }   // the screen's entry: every frame repaints the whole panel
        ++i;
        r.present(ctx(), 5000, false, -1, -1, false, esc, 0);
        return true;
    }
    v2data::Ctx ctx() {
        chrome = c.isMenu ? v2draw::chromeOf(c.menu) : v2draw::chromeOf(c.detail);
        v2data::Ctx d{&chrome, {}, nullptr};
        if (c.isMenu) d.sc.menu = &c.menu; else d.sc.detail = &c.detail;
        return d;
    }
};

static Run runV2(const Case& c, const v2theme::Theme& builtin) {
    Run out;
    std::unique_ptr<v2run::Runner> r(new v2run::Runner());
    r->begin(&builtin, &builtin);
    r->go(builtin.screenFor(c.screen));
    Feed feed{c, nullptr, builtin.screenFor(c.screen), builtin.screenFor(c.isMenu ? v2theme::C_ECHOES : v2theme::C_MENU), {}, {}, 0};
    const v2loop::Stats st = v2loop::run(*r, feed, (FRAMES + 2) * 30, 4);
    for (size_t k = 1; k < st.frames.size(); ++k) { out.drawn.push_back(st.frames[k].px); out.us.push_back(st.frames[k].us); }
    return out;
}

static uint32_t median(const Run& r) {
    std::vector<uint32_t> v;
    for (size_t i = 0; i < r.us.size(); ++i) if (r.drawn[i]) v.push_back(r.us[i]);
    std::sort(v.begin(), v.end());
    return v.empty() ? 0 : v[v.size() / 2];
}
static uint64_t total(const std::vector<uint32_t>& v) { uint64_t s = 0; for (uint32_t x : v) s += x; return s; }

// BENCH_PCT (default 108) is the allowed v2 time as a percentage of v1's; the gate's RED check lowers it.
static int limitPct() { const char* e = getenv("BENCH_PCT"); return e ? atoi(e) : 108; }

static bool gate(const Case& c, uint8_t theme, const v2theme::Theme& builtin) {
    Run a = runV1(c), b = runV2(c, builtin);
    uint32_t ma = median(a), mb = median(b);
    for (int k = 1; k < 3; ++k) { ma = std::min(ma, median(runV1(c))); mb = std::min(mb, median(runV2(c, builtin))); }
    const uint64_t ta = total(a.drawn), tb = total(b.drawn);
    const bool pass = !b.drawn.empty() && tb <= ta && (uint64_t)mb * 100 <= (uint64_t)ma * (uint64_t)limitPct();
    printf("  %-9s %-14s v1 %9llu px med %5u us | v2 %9llu px med %5u us  frames %zu/%zu  %s (time %u%%)\n", c.name, pal::header(theme),
           (unsigned long long)ta, ma, (unsigned long long)tb, mb, a.drawn.size(), b.drawn.size(), pass ? "ok" : "FAIL", ma ? mb * 100 / ma : 0);
    return pass;
}

int main() {
    static v2theme::Theme builtin;
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    if (!v2builtin::load(builtin, scratch.data(), scratch.size())) { printf("bench_v2_menu_detail: built-in theme did not load\n"); return 1; }
    printf("bench_v2_menu_detail: %d frames per case (the screen's entry, the board's loop shape); drawn px and median us per frame (best of 3)\n", FRAMES);
    bool ok = true;
    for (uint8_t theme : {(uint8_t)pal::TH_UMBRAVOX, (uint8_t)pal::TH_BAPH0MAU5, (uint8_t)pal::TH_COSMICMUFFIN}) {
        pal::setTheme(theme);
        const Case cases[] = {
            {"MENU", v2theme::C_MENU, v2mdx::menu(v2mdx::MN_BRAND, theme), {}, true},
            {"MENUPLAIN", v2theme::C_MENU, v2mdx::menu(v2mdx::MN_PLAIN, theme), {}, true},
            {"DETAIL0", v2theme::C_DETAIL, {}, v2mdx::detail(v2mdx::DT_HIST28, theme), false},
            {"DETAIL1", v2theme::C_DETAIL, {}, v2mdx::detail(v2mdx::DT_WIFI_P1, theme), false},
            {"DETAIL2", v2theme::C_DETAIL, {}, v2mdx::detail(v2mdx::DT_WIFI_P2, theme), false},
        };
        for (const Case& c : cases) ok &= gate(c, theme, builtin);
    }
    printf("bench_v2_menu_detail: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
