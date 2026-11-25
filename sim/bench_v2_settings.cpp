// Host speed gate for Attune and Aspect (stage 6b Task 13; not part of `test`, `make -C sim bench` runs it after
// bench_v2_menu_detail): the built-in 2.0 Attune and Aspect engine screens (controls on), drawn from blocks by the runner,
// against v1's atnr / aspr composeStrip over the whole panel for the same scenes, on three palettes. A case is a list of
// scenes, one per frame: ENTRY re-enters the screen each frame (the runner is sent away and back); STEP and FLIP present
// the next scene in place (a stepping value, a moving press, a tab switch, a card <-> editor flip). The board's loop
// (ui/v2/loop.h, one 4-strip slice per pass) composes v2.
//   v1: composeStrip over 16-row strips of the whole panel
//   v2: Runner::present + v2frame::slice
// Exit 1 when v2 composes more pixels in total than v1, or the median over 7 interleaved repeats of its per-repeat time ratio (10-frame samples) is over 1.08x v1.
#include "../ui/v2/runner.h"
#include "../ui/v2/frame.h"
#include "../ui/v2/builtin.h"
#include "../ui/attune_render.h"
#include "../ui/aspect_render.h"
#include "v2_settings_fixture.h"
#include "../ui/v2/loop.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

constexpr int W = 480, H = 320, FRAMES = 200, REPEATS = 7, GROUP = 10;
using Clock = std::chrono::steady_clock;
static uint32_t usSince(Clock::time_point t) { return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - t).count(); }

struct Run { std::vector<uint32_t> drawn, us; };

// One case: its scenes (one per frame, cycled) and how the frame starts.
struct Case {
    std::string name;
    bool attune, entry;
    std::vector<atnr::AttuneScene> at;
    std::vector<aspr::AspectScene> as;
    size_t n() const { return attune ? at.size() : as.size(); }
    v2theme::ScreenKind screen() const { return attune ? v2theme::C_ATTUNE : v2theme::C_ASPECT; }
};

static Run runV1(const Case& c) {
    Run out;
    std::vector<uint16_t> buf(W * 16);
    for (int i = 0; i < FRAMES; ++i) {
        const size_t k = (size_t)(i + 1) % c.n();
        const auto t0 = Clock::now();
        uint32_t px = 0;
        for (int y = 0; y < H; y += 16) {
            scanr::S s(buf.data(), W, y, 16);
            if (c.attune) atnr::composeStrip(s, W, H, c.at[k]); else aspr::composeStrip(s, W, H, c.as[k]);
            px += (uint32_t)W * (uint32_t)s.h;
        }
        out.us.push_back(usSince(t0)); out.drawn.push_back(px);
    }
    return out;
}

struct Feed {
    const Case& c;
    int screen, away;
    v2esc::Detector esc;
    scanr::ChromeState chrome;
    size_t k = 0;
    int i = 0;
    bool present(v2run::Runner& r) {
        if (i >= FRAMES + 1) return false;
        if (c.entry && i > 0) { r.go(away); r.go(screen); }   // the screen's entry: every frame repaints the whole panel
        k = (size_t)i % c.n();
        ++i;
        const v2data::Ctx d = ctx();
        bool down = false; int x = -1, y = -1;
        if (!c.attune) { const auto& cs = c.as[k].control; down = cs.down; x = cs.x; y = cs.y; }
        r.present(d, 5000, down, x, y, false, esc, 0);
        return true;
    }
    v2data::Ctx ctx() {
        v2data::Ctx d{nullptr, {}, nullptr};
        if (c.attune) { chrome = v2draw::chromeOf(c.at[k]); d.sc.attune = &c.at[k]; }
        else { chrome = v2draw::chromeOf(c.as[k]); d.sc.aspect = &c.as[k]; }
        d.chrome = &chrome;
        return d;
    }
};

static Run runV2(const Case& c, const v2theme::Theme& builtin) {
    Run out;
    std::unique_ptr<v2run::Runner> r(new v2run::Runner());
    r->begin(&builtin, &builtin);
    r->go(builtin.screenFor(c.screen()));
    Feed feed{c, builtin.screenFor(c.screen()), builtin.screenFor(v2theme::C_MENU), {}, {}, 0, 0};
    const v2loop::Stats st = v2loop::run(*r, feed, (FRAMES + 2) * 30, 4);
    for (size_t k = 1; k < st.frames.size(); ++k) { out.drawn.push_back(st.frames[k].px); out.us.push_back(st.frames[k].us); }
    return out;
}

// A sample is GROUP consecutive drawn frames summed (about 2 ms of work for the card cases, not one 200 us frame): the median
// of those samples, in us per GROUP frames.
static uint32_t median(const Run& r) {
    std::vector<uint32_t> v;
    for (size_t i = 0; i < r.us.size(); ++i) if (r.drawn[i]) v.push_back(r.us[i]);
    std::vector<uint32_t> g;
    for (size_t i = 0; i + GROUP <= v.size(); i += GROUP) { uint32_t t = 0; for (int k = 0; k < GROUP; ++k) t += v[i + (size_t)k]; g.push_back(t); }
    std::sort(g.begin(), g.end());
    return g.empty() ? 0 : g[g.size() / 2];
}
static uint64_t total(const std::vector<uint32_t>& v) { uint64_t s = 0; for (uint32_t x : v) s += x; return s; }

// BENCH_PCT (default 108) is the allowed v2 time as a percentage of v1's; the gate's RED check lowers it.
static int limitPct() { const char* e = getenv("BENCH_PCT"); return e ? atoi(e) : 108; }

static bool gate(const Case& c, uint8_t theme, const v2theme::Theme& builtin) {
    // v1 and v2 interleaved, REPEATS times. Each repeat gives one ratio (v2 median sample over v1's, both timed back to back
    // under the same conditions); the gate is the median of those ratios, so one lucky or unlucky run of either side cannot
    // decide it. The times printed are the minimum of each side's samples.
    Run a, b;
    uint32_t ma = 0, mb = 0;
    std::vector<uint32_t> ratio;   // per-mille
    for (int k = 0; k < REPEATS; ++k) {
        Run ra = runV1(c), rb = runV2(c, builtin);
        const uint32_t x = median(ra), y = median(rb);
        ratio.push_back(x ? (uint32_t)((uint64_t)y * 1000 / x) : 0);
        if (k == 0) { a = ra; b = rb; ma = x; mb = y; } else { ma = std::min(ma, x); mb = std::min(mb, y); }
    }
    std::sort(ratio.begin(), ratio.end());
    const uint32_t mr = ratio[ratio.size() / 2];
    const uint64_t ta = total(a.drawn), tb = total(b.drawn);
    const bool pass = !b.drawn.empty() && tb <= ta && mr <= (uint32_t)limitPct() * 10;
    printf("  %-20s %-14s v1 %9llu px min %6u us | v2 %9llu px min %6u us  frames %zu/%zu  %s (time %u%%)\n", c.name.c_str(), pal::header(theme),
           (unsigned long long)ta, ma, (unsigned long long)tb, mb, a.drawn.size(), b.drawn.size(), pass ? "ok" : "FAIL", mr / 10);
    return pass;
}

static const settingsctl::Data& astate(const char* name) {
    for (const auto& s : v2sf::states()) if (s.name == name) return s.d;
    fprintf(stderr, "bench_v2_settings: no Attune state %s\n", name); exit(2);
}
static const aspr::AspectScene& sstate(const char* name) {
    for (const auto& s : v2sf::aspectStates()) if (s.name == name) return s.sc;
    fprintf(stderr, "bench_v2_settings: no Aspect state %s\n", name); exit(2);
}

static std::vector<Case> makeCases(uint8_t th) {
    std::vector<Case> v;
    auto at = [&](const char* n, bool entry, std::vector<settingsctl::Data> ds) {
        Case c{n, true, entry, {}, {}};
        for (auto& d : ds) c.at.push_back(v2sf::scene(d, th));
        v.push_back(std::move(c));
    };
    auto as = [&](const char* n, bool entry, std::vector<aspr::AspectScene> ss) {
        Case c{n, false, entry, {}, {}};
        for (auto& s : ss) { s.theme = th; c.as.push_back(s); }
        v.push_back(std::move(c));
    };
    at("ATTUNE-CARDS", true, {astate("discovery_active")});
    at("ATTUNE-EDITOR7", true, {astate("editor7")});
    at("ATTUNE-TABSWITCH", false, {v2sf::base(0), v2sf::base(1), v2sf::base(2), v2sf::base(3), v2sf::base(4)});
    at("ATTUNE-FLIP", false, {v2sf::base(3), astate("editor8")});
    as("ASPECT-CARDS", true, {sstate("tab2")});
    {   // editor 0 stepping: the brightness value steps 10..100 and back, one step per frame
        std::vector<aspr::AspectScene> ss;
        for (int b = 10; b <= 100; b += 10) { auto s = v2sf::aspectBase(0, 0); s.brightness = (uint8_t)b; ss.push_back(s); }
        for (int b = 90; b >= 20; b -= 10) { auto s = v2sf::aspectBase(0, 0); s.brightness = (uint8_t)b; ss.push_back(s); }
        as("ASPECT-EDITOR0-STEP", false, ss);
    }
    {   // the pad with a press moving across it, the trail growing to 32 dots and then sliding
        std::vector<aspr::AspectScene> ss;
        for (int i = 0; i < 48; ++i) {
            auto s = v2sf::aspectBase(1, 4);
            s.control.down = true;
            s.control.count = i + 1 < 32 ? i + 1 : 32;
            for (int j = 0; j < s.control.count; ++j) {
                const int t = i - s.control.count + 1 + j;
                s.control.trail[j] = {int16_t(20 + t * 8), int16_t(100 + (t % 24) * 4), j == 0};
            }
            s.control.x = 20 + i * 8; s.control.y = 100 + (i % 24) * 4;
            ss.push_back(s);
        }
        as("ASPECT-PAD-32", false, ss);
    }
    as("ASPECT-TABSWITCH", false, {v2sf::aspectBase(0), v2sf::aspectBase(1), v2sf::aspectBase(2)});
    as("ASPECT-FLIP", false, {v2sf::aspectBase(2), v2sf::aspectBase(2, 8)});
    return v;
}

int main() {
    static v2theme::Theme builtin;
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    if (!v2builtin::load(builtin, scratch.data(), scratch.size())) { printf("bench_v2_settings: built-in theme did not load\n"); return 1; }
    printf("bench_v2_settings: %d frames per case (controls on, the board's loop shape); drawn px and us per 10 frames (gate: median of 7 interleaved per-run ratios; shown: minimums)\n", FRAMES);
    bool ok = true;
    for (uint8_t theme : {(uint8_t)pal::TH_UMBRAVOX, (uint8_t)pal::TH_BAPH0MAU5, (uint8_t)pal::TH_COSMICMUFFIN}) {
        pal::setTheme(theme);
        for (const Case& c : makeCases(theme)) ok &= gate(c, theme, builtin);
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    printf("bench_v2_settings: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
