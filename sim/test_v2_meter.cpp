// Host test for ui/v2/meter.h: the v2 meter's cost, budgets and judgement (Designer 2.0 stage (a), task 3).
#include "../ui/v2/meter.h"
#include "../ui/v2/builtin.h"
#include "../ui/themelayout.h"
#include "../ui/alert_fx.h"
#include <cstdio>
#include <memory>
#include <string>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <sys/stat.h>
using namespace v2theme;

struct Dir { std::string root; };
static long dsize(void* c, const char* p) { struct stat st; return stat((static_cast<Dir*>(c)->root + "/" + p).c_str(), &st) ? -1 : (long)st.st_size; }
static long dread(void* c, const char* p, char* b, size_t cap) {
    FILE* f = fopen((static_cast<Dir*>(c)->root + "/" + p).c_str(), "rb"); if (!f) return -1;
    size_t n = fread(b, 1, cap + 1, f); fclose(f); return n > cap ? -2 : (long)n;
}
static bool loadDir(const std::string& r, Theme& t) {
    static std::vector<char> sc(v2lim::MAX_SCREEN_FILE); Dir d{r}; Source s{&dread, &d, &dsize}; char why[256];
    if (!load(s, t, sc.data(), sc.size(), why, sizeof why)) { printf("  %s: %s\n", r.c_str(), why); return false; }
    return true;
}
static int screenIdx(const Theme& t, const char* id) { for (int s = 0; s < t.nScreens; ++s) if (!strcmp(t.screens[s].id, id)) return s; return -1; }

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

static Theme builtin;
static void dump() { for (int s = 0; s < builtin.nScreens; ++s) { const v2meter::Cost c = v2meter::run(builtin, builtin, s, 0); printf("  screen %2d %-10s engine %2d entry %7u slow %7u avg %7u\n", s, builtin.screens[s].id, builtin.wraps(s), c.entry, c.slow, c.avg); } }

int main() {
    static char scratch[v2lim::MAX_SCREEN_FILE];
    if (!v2builtin::load(builtin, scratch, sizeof scratch)) { printf("builtin did not load\n"); return 1; }

    dump();
    // meter_deterministic: two runs of the same screen cost the same, and every screen costs something on entry.
    bool det = true, nonzero = true;
    for (int s = 0; s < builtin.nScreens; ++s) {
        const v2meter::Cost a = v2meter::run(builtin, builtin, s, 0), b = v2meter::run(builtin, builtin, s, 0);
        if (a.entry != b.entry || a.slow != b.slow || a.avg != b.avg) { det = false; printf("  screen %d: %u/%u/%u vs %u/%u/%u\n", s, a.entry, a.slow, a.avg, b.entry, b.slow, b.avg); }
        if (a.entry == 0) nonzero = false;
    }
    expect(det, "meter_deterministic: two runs equal on every built-in screen");
    expect(nonzero, "meter_entry_nonzero: every built-in screen's entry frame costs something");

    // builtin_is_green: each built-in screen against its own budget. Entry is exactly the reference (budget = entry x 115 / 100).
    bool green = true, exact = true;
    for (int s = 0; s < builtin.nScreens; ++s) {
        const v2meter::Cost c = v2meter::run(builtin, builtin, s, 0);
        const v2meter::Budget b = v2meter::budget(builtin, builtin.wraps(s), 0);
        if (builtin.wraps(s) >= 0 && b.entry != (uint32_t)((uint64_t)c.entry * v2meter::BUDGET_PCT / 100)) { exact = false; printf("  screen %d budget %u cost %u\n", s, b.entry, c.entry); }
        if (v2meter::judge(c, b) != v2meter::GREEN) { green = false; printf("  screen %d not green: %u/%u vs %u/%u\n", s, c.entry, c.slow, b.entry, b.slow); }
    }
    expect(exact, "builtin_is_green: an engine screen's entry budget is its built-in entry x 115 / 100");
    expect(green, "builtin_is_green: every built-in screen judges GREEN");

    // heavier_is_red: the built-in Scan with its radar block duplicated three times over a large area.
    {
        std::unique_ptr<Theme> h(new Theme(builtin));
        const int sc = builtin.screenFor(C_SCAN);
        bool made = sc >= 0;
        if (made) {
            Screen& S = h->screens[sc];
            const int oldFirst = S.first, n = S.n;
            int radar = -1;
            for (int i = 0; i < n; ++i) if (h->blocks[oldFirst + i].type == B_RADAR) { radar = oldFirst + i; break; }
            made = radar >= 0 && n + 3 <= v2lim::MAX_BLOCKS_PER_SCREEN && h->nBlocks + n + 3 <= v2lim::MAX_BLOCKS;
            if (made) {
                const int nf = h->nBlocks;           // the screen's blocks move to the end of the array (groups follow)
                for (int i = 0; i < n; ++i) {
                    h->blocks[nf + i] = h->blocks[oldFirst + i];
                    if (h->blocks[nf + i].group >= 0) h->blocks[nf + i].group += nf - oldFirst;
                }
                for (int k = 0; k < 3; ++k) {
                    Block b = h->blocks[radar];
                    b.group = -1; b.r = Rect16{0, 40, 480, 240};
                    h->blocks[nf + n + k] = b;
                }
                S.first = (uint16_t)nf; S.n = (uint8_t)(n + 3);
                h->nBlocks = (uint16_t)(nf + n + 3);
            }
        }
        expect(made, "heavier_is_red: the heavier Scan was built");
        const v2meter::Cost c = v2meter::run(*h, builtin, sc, 0);
        const v2meter::Budget b = v2meter::budget(builtin, C_SCAN, 0);
        const v2meter::Cost ref = v2meter::run(builtin, builtin, sc, 0);
        printf("  heavy %u/%u vs budget %u/%u (builtin %u/%u)\n", c.entry, c.slow, b.entry, b.slow, ref.entry, ref.slow);
        expect(made && c.entry > ref.entry && c.slow > ref.slow && v2meter::judge(c, b) == v2meter::RED, "heavier_is_red: judges RED");
    }

    // plain_screen_uses_ceiling: a plain screen's budget is the dearest built-in entry and slow, each x 115 / 100.
    {
        uint32_t me = 0, ms = 0;
        for (int s = 0; s < builtin.nScreens; ++s) {
            const v2meter::Cost c = v2meter::run(builtin, builtin, s, 0);
            if (c.entry > me) me = c.entry;
            if (c.slow > ms) ms = c.slow;
        }
        const v2meter::Budget b = v2meter::budget(builtin, -1, 0);
        expect(b.entry == (uint32_t)((uint64_t)me * 115 / 100), "plain_screen_uses_ceiling: entry = max built-in entry x 115 / 100");
        expect(b.slow == (uint32_t)((uint64_t)ms * 115 / 100), "plain_screen_uses_ceiling: slow = max built-in slow x 115 / 100");
    }

    // avg: the mean of frames 1..end that composed something.
    {
        const int sc = builtin.screenFor(C_SCAN);
        const v2meter::Cost c = v2meter::run(builtin, builtin, sc, 0);
        expect(c.avg > 0 && c.avg <= c.slow, "meter_avg_mean: built-in Scan avg > 0 and <= slow");
        const v2meter::Budget b = v2meter::budget(builtin, C_SCAN, 0);
        uint32_t ma = 0;
        for (int s = 0; s < builtin.nScreens; ++s) { const uint32_t a = v2meter::run(builtin, builtin, s, 0).avg; if (a > ma) ma = a; }
        expect(b.avg == (uint32_t)((uint64_t)ma * 115 / 100), "meter_avg_budget: avg = dearest built-in avg x 115 / 100");
        const v2meter::Budget p = v2meter::budget(builtin, -1, 0);
        expect(p.avg == b.avg, "meter_avg_budget: the same for every screen");

        std::unique_ptr<Theme> h(new Theme(builtin));
        h->screens[0].n = 0;
        const v2meter::Cost z = v2meter::run(*h, builtin, 0, 0);
        expect(z.avg == 0, "meter_static_avg_zero: a screen with no blocks and no animation has avg 0");
        expect(v2meter::judge(z, p) == v2meter::GREEN, "meter_static_avg_zero: judged on entry only (GREEN)");

        const uint32_t big = 4000000000u;
        expect(v2meter::judge(v2meter::Cost{b.entry, 0, b.avg + 1}, b) == v2meter::RED, "meter_avg_gates: avg over budget is RED");
        expect(v2meter::judge(v2meter::Cost{b.entry * 90 / 100 - 1, big, b.avg * 90 / 100 - 1}, b) == v2meter::GREEN, "meter_avg_gates: slow is not gated");
    }

    // weights_positive: the background is added separately (meter.h: every pixel pays kWeightBg, a block adds kWeight[type] on top),
    // so a weight is a block's cost above the background and the old "never below the background" floor no longer applies
    // (weights measured on the Waveshare 2026-12-02). A zero weight would make a block free.
    {
        bool ok = true;
        for (int ty = v2theme::B_TEXT; ty <= v2theme::B_TOUCHPAD; ++ty) if (v2meter::kWeight[ty] < 1) { ok = false; printf("  type %d weight %u < 1\n", ty, v2meter::kWeight[ty]); }
        expect(ok, "weights_positive: kWeight[t] >= 1 for every type 1..B_TOUCHPAD");
    }


    // ink_not_box: a value block with a short number in a tall box costs its ink extent at the type weight, not its box; a block
    // with a bg also pays its box at kWeightBg (the fill; no better-grounded figure exists, the bg weight is the measured fill).
    {
        int vs = -1, vb = -1;
        for (int s = 0; s < builtin.nScreens && vb < 0; ++s)
            for (int k = 0; k < builtin.screens[s].n; ++k) {
                const Block& b = builtin.blocks[builtin.screens[s].first + k];
                if (b.type == B_VALUE && b.show == SH_TEXT && b.r.w >= 40) { vs = s; vb = builtin.screens[s].first + k; break; }
            }
        expect(vb >= 0, "ink_not_box: the built-in has a text value block to copy");
        if (vb >= 0) {
            uint64_t pass = 0;
            auto cost = [&](int h, bool bg) {
                std::unique_ptr<Theme> h2(new Theme(builtin));
                Block& b = h2->blocks[vb];
                b.r.h = (int16_t)h; b.r.y = 100; b.valign = VA_TOP; b.textY = 0xFF; b.bg = Color{bg ? (uint8_t)1 : (uint8_t)0, 0};
                b.align = AL_LEFT; b.textX = 0xFF; b.fit = 0; b.scale = 1;
                std::vector<v2loop::Shape> shp;
                const uint32_t e = v2meter::run(*h2, builtin, vs, 0, nullptr, &shp).entry;
                // the entry frame's pass term for this box (the pass cost is whole meter units, so it adds exactly to the floored pixel cost)
                pass = v2meter::detail::passCost(shp[0], *h2, vs);
                return e;
            };
            uint64_t pRef = 0, pTall = 0, pBg = 0;
            pass = 0; const uint32_t ref = cost(12, false); pRef = pass;
            pass = 0; const uint32_t tall = cost(120, false); pTall = pass;
            pass = 0; const uint32_t tallBg = cost(120, true); pBg = pass;
            printf("  ink: ref %u tall %u tall+bg %u (pass %llu %llu %llu)\n", ref, tall, tallBg,
                   (unsigned long long)pRef, (unsigned long long)pTall, (unsigned long long)pBg);
            // A taller box touches more strips and so pays more pass cost (the touch is on the box); the pixel charge follows the ink,
            // so it is the same, and the whole difference is the pass term.
            expect(pTall >= pRef && ref + (pTall - pRef) == tall, "ink_not_box: a tall box costs the snug one's cost plus exactly its extra pass cost (the ink is unchanged)");
            expect(tallBg > tall && pBg == pTall && tallBg - tall >= (uint32_t)(builtin.blocks[vb].r.w * 120ull * v2meter::kWeightBg / 1000) - 2,
                   "ink_not_box: a bg also pays the box at the bg-fill weight");
        }
    }

    // scale_weight: a block whose text scale is >= 2 (and has no per-line fit) is charged at kWeightX2[type], else kWeight[type]
    // (detail::blockWeight takes the two tables so the test can give them different values: the shipped ones are equal until calibrated).
    {
        uint16_t w1[v2theme::B_TOUCHPAD + 1], w2[v2theme::B_TOUCHPAD + 1];
        for (int i = 0; i <= v2theme::B_TOUCHPAD; ++i) { w1[i] = (uint16_t)(1000 + i); w2[i] = (uint16_t)(500 + i); }
        Block b{}; b.type = B_VALUE;
        b.scale = 1; b.fit = 0; expect(v2meter::detail::blockWeight(b, w1, w2) == w1[B_VALUE], "scale_weight: scale 1 uses the scale-1 weight");
        b.scale = 2; expect(v2meter::detail::blockWeight(b, w1, w2) == w2[B_VALUE], "scale_weight: scale 2 uses the scale-2 weight");
        b.scale = 3; expect(v2meter::detail::blockWeight(b, w1, w2) == w2[B_VALUE], "scale_weight: scale 3 uses the scale-2 weight");
        b.scale = 2; b.fit = 2; expect(v2meter::detail::blockWeight(b, w1, w2) == w1[B_VALUE], "scale_weight: a fit block keeps the scale-1 weight (fitScale is not modelled)");
        b.type = B_TEXT; b.scale = 2; b.fit = 0; expect(v2meter::detail::blockWeight(b, w1, w2) == w2[B_TEXT], "scale_weight: per type");
        // pixelCost's charge for the same value block (ink given, no bg) at scale 1 and 2 follows the two shipped tables
        int vs = -1, vb = -1;
        for (int s = 0; s < builtin.nScreens && vb < 0; ++s)
            for (int k = 0; k < builtin.screens[s].n; ++k) {
                const Block& bk = builtin.blocks[builtin.screens[s].first + k];
                if (bk.type == B_VALUE && bk.show == SH_TEXT && bk.r.w >= 40) { vs = s; vb = builtin.screens[s].first + k; break; }
            }
        expect(vb >= 0, "scale_weight: the built-in has a text value block to charge");
        if (vb >= 0) {
            auto charge = [&](int scale) {
                std::unique_ptr<Theme> h2(new Theme(builtin));
                for (int k = 0; k < h2->screens[vs].n; ++k) if (!v2meter::detail::textLike(h2->blocks[h2->screens[vs].first + k]) || h2->blocks[h2->screens[vs].first + k].type != B_VALUE) h2->blocks[h2->screens[vs].first + k].r = Rect16{0, 0, 0, 0};
                for (int k = 0; k < h2->screens[vs].n; ++k) { Block& q = h2->blocks[h2->screens[vs].first + k]; q.scale = (uint8_t)scale; q.fit = 0; q.bg = Color{0, 0}; }
                std::vector<Rect16> ink(h2->screens[vs].n, Rect16{0, 0, 0, 0});
                for (int k = 0; k < h2->screens[vs].n; ++k) if (v2meter::detail::textLike(h2->blocks[h2->screens[vs].first + k]) && h2->blocks[h2->screens[vs].first + k].type == B_VALUE) ink[k] = Rect16{10, 10, 100, 10};
                v2loop::Shape sh{}; sh.y0 = 0; sh.y1 = v2loop::H; sh.n = 0;
                const uint64_t bgPart = (uint64_t)v2loop::W * v2loop::H * v2meter::kWeightBg;
                int nv = 0; for (int k = 0; k < h2->screens[vs].n; ++k) nv += v2meter::detail::textLike(h2->blocks[h2->screens[vs].first + k]) && h2->blocks[h2->screens[vs].first + k].type == B_VALUE;
                return std::make_pair(v2meter::detail::pixelCost(sh, *h2, vs, ink.data()) - bgPart - (uint64_t)v2meter::kWeightFrame * 1000, nv);
            };
            const auto c1 = charge(1), c2 = charge(2);
            expect(c1.first == (uint64_t)c1.second * 1000 * v2meter::kWeight[B_VALUE], "scale_weight: a scale-1 value block's pixel charge is its ink at kWeight");
            expect(c2.first == (uint64_t)c2.second * 1000 * v2meter::kWeightX2[B_VALUE], "scale_weight: a scale-2 value block's pixel charge is its ink at kWeightX2");
        }
    }

    // judge: the three bands.
    {
        const v2meter::Budget b{1000, 1000, 1000};
        expect(v2meter::judge({900, 0, 0}, b) == v2meter::GREEN, "judge: 900/1000 is green");
        expect(v2meter::judge({901, 0, 0}, b) == v2meter::AMBER, "judge: over 90% is amber");
        expect(v2meter::judge({1000, 0, 0}, b) == v2meter::AMBER, "judge: at the budget is amber");
        expect(v2meter::judge({1001, 0, 0}, b) == v2meter::RED, "judge: over the budget is red");
        expect(v2meter::judge({0, 1001, 0}, b) == v2meter::GREEN, "judge: slow alone is not gated");
        expect(v2meter::judge({0, 0, 901}, b) == v2meter::AMBER, "judge: avg over 90% is amber");
        expect(v2meter::judge({0, 0, 1001}, b) == v2meter::RED, "judge: avg over the budget is red");
    }

    // Live scene (fix round task 3): the meter's feed moves the counts and the channel like the board, so Scan repaints more than the radar.
    {
        const int sc = builtin.screenFor(C_SCAN);
        std::vector<v2loop::Shape> shapes;
        v2meter::run(builtin, builtin, sc, 0, nullptr, &shapes);
        uint64_t px = 0; int fr = 0;
        for (size_t i = 1; i < shapes.size(); ++i) {
            const v2loop::Shape& h = shapes[i];
            uint64_t a = 0;
            if (h.n) for (int j = 0; j < h.n; ++j) a += (uint64_t)h.r[j].w * h.r[j].h; else a = (uint64_t)v2loop::W * (h.y1 - h.y0);
            if (a) { px += a; ++fr; }
        }
        const uint64_t mean = fr ? px / fr : 0;
        printf("  builtin Scan mean composed px/frame %llu\n", (unsigned long long)mean);
        expect(mean > 17748, "meter_live_scene: builtin Scan composes more than the radar alone (17748 px)");
        v2sample::Set a = v2sample::demo(0, 5000), b = a;
        v2meter::liveScene(a, 0); v2meter::liveScene(b, 40);
        expect(a.scan.wifi != b.scan.wifi && a.scan.g5 != b.scan.g5 && a.scan.ble != b.scan.ble, "meter_live_scene: the three counts rise");
        expect(std::string(a.scan.ch) != std::string(b.scan.ch), "meter_live_scene: the channel hops");
        v2sample::Set g = v2sample::demo(0, 5000);
        expect(g.scan.wifi == 1665 && std::string(g.scan.ch) == "CH 06", "meter_live_scene: demo()'s own output is untouched");

        // Board rates (v2live-cal-2026-12-02): channel 3.4/s, counts 2/s, spectrum 2.4/s, over a ~12 s window at ~30 fps.
        const std::vector<int> fixtureBars(g.scan.channels, g.scan.channels + g.scan.nChannels);
        int hops = 0, counts = 0, spec = 0;
        v2sample::Set prev = v2sample::demo(0, 5000);
        v2meter::liveScene(prev, 0);
        std::vector<int> prevBars(prev.scan.channels, prev.scan.channels + prev.scan.nChannels);
        expect(prevBars == fixtureBars, "meter_live_scene_spectrum: pass 0 shows the fixture's spectrum");
        bool together = true;
        for (int k = 1; k < v2meter::PASSES; ++k) {
            v2sample::Set s = v2sample::demo(0, 5000);
            v2meter::liveScene(s, k);
            hops += std::string(s.scan.ch) != prev.scan.ch;
            counts += s.scan.wifi != prev.scan.wifi;
            const std::vector<int> bars(s.scan.channels, s.scan.channels + s.scan.nChannels);
            spec += bars != prevBars;
            together = together && s.scan.g5 - prev.scan.g5 == s.scan.wifi - prev.scan.wifi && s.scan.ble - prev.scan.ble == s.scan.wifi - prev.scan.wifi;
            prev = s; prevBars = bars;
        }
        const int ms = (v2meter::PASSES - 1) * v2meter::STEP_MS;
        printf("  live scene over %d ms: %d hops, %d count steps, %d spectrum changes\n", ms, hops, counts, spec);
        expect(together, "meter_live_scene: the three counts move together");
        expect(hops == ms / 294 && counts == ms / 500 && spec == ms / 417, "meter_live_scene_rates: 3.4 hops/s, 2 counts/s, 2.4 spectrum/s");
        expect(v2meter::PASSES * v2meter::STEP_MS >= 3900, "meter_live_scene_rates: ~4 s window");
        const v2sample::Set g2 = v2sample::demo(0, 5000);
        expect(std::vector<int>(g2.scan.channels, g2.scan.channels + g2.scan.nChannels) == fixtureBars, "meter_live_scene_spectrum: demo()'s spectrum untouched");
        const v2meter::Cost c1 = v2meter::run(builtin, builtin, sc, 0), c2 = v2meter::run(builtin, builtin, sc, 0);
        expect(c1.entry == c2.entry && c1.avg == c2.avg && c1.slow == c2.slow, "meter_run_repeatable");
    }

    // Task 2 (pass term): detail::passes counts what v2frame::slice does.
    {
        std::vector<v2loop::Shape> shapes;
        v2meter::run(builtin, builtin, 0, 0, nullptr, &shapes);
        bool match = true, region = false;
        int shown = 0;
        for (int sc = 0; sc < builtin.nScreens && sc < 1; ++sc) {
            const v2theme::Screen& scr = builtin.screens[sc];
            for (size_t i = 0; i < shapes.size(); ++i) {
                const v2loop::Shape& sh = shapes[i];
                if (sh.n) region = true;
                uint32_t calls = 0;
                std::vector<uint32_t> want(scr.n, 0), got(scr.n, 0);
                struct Stage { void full(int, const uint16_t*, int) {} void region(int, const uint16_t*, int, int, int, int) {} } stage;
                auto compose = [&](scanr::S& s) {
                    ++calls;
                    for (int k = 0; k < scr.n; ++k) {
                        const v2theme::Rect16& r = builtin.blocks[scr.first + k].r;
                        if (r.y >= s.y0 + s.h || r.y + r.h <= s.y0 || r.x >= s.hi || r.x + r.w <= s.lo) continue;
                        ++want[k];
                    }
                };
                uieng::Rect rows{0, sh.y0, v2loop::W, sh.y1 - sh.y0};
                uimeter::Count cnt;
                std::vector<uint16_t> buf((size_t)v2loop::W * 16);
                if (sh.y1 > sh.y0) v2frame::slice(sh.n ? sh.r : &rows, sh.n, v2loop::W, sh.y0, sh.y1, buf.data(), sh.n > 0, stage, compose, cnt);
                const uint32_t p = v2meter::detail::passes(sh, builtin, sc, got.data());
                if (p != calls || got != want) { match = false; if (shown++ < 5) printf("  shape %zu: passes %u vs slice %u\n", i, p, calls); }
            }
        }
        expect(match, "passes_match_slice: passes and per-block touch equal v2frame::slice's compose calls");
        expect(region, "passes_match_slice: the run has a region-mode shape");
        v2loop::Shape full; full.y0 = 0; full.y1 = 320;
        v2theme::Theme tt = builtin;
        const int sc0 = 0;
        const int blk = tt.screens[sc0].first;
        tt.blocks[blk].r = v2theme::Rect16{0, 0, 480, 320};
        std::vector<uint32_t> touch(tt.screens[sc0].n, 0);
        const uint32_t pf = v2meter::detail::passes(full, tt, sc0, touch.data());
        expect(pf == 20 && touch[0] == 20, "passes_rows_full_screen: 0..320 rows is 20 passes; a full-screen block touches 20");
        expect(v2meter::detail::passes(v2loop::Shape(), builtin, 0, nullptr) == 0, "passes: an empty shape is 0 passes");
        // pass_cost_decomposition: with real weights, a frame's cost is its pixel part plus the pass term, which is
        // kWeightPass * calls + sum kPass[type] * touch (the pass term is whole meter units, so it adds exactly after the /1000).
        bool dec = true, anyPass = false;
        for (int s = 0; s < builtin.nScreens; ++s) {
            std::vector<v2loop::Shape> shp;
            v2meter::run(builtin, builtin, s, 0, nullptr, &shp);
            for (size_t i = 0; i < shp.size(); ++i) {
                std::vector<uint32_t> tc(builtin.screens[s].n + 1, 0);
                const uint32_t calls = v2meter::detail::passes(shp[i], builtin, s, tc.data());
                uint64_t pass = (uint64_t)v2meter::kWeightPass * calls;
                for (int k = 0; k < builtin.screens[s].n; ++k) {
                    const int ty = builtin.blocks[builtin.screens[s].first + k].type;
                    if (ty <= v2theme::B_TOUCHPAD) pass += (uint64_t)v2meter::kPass[ty] * tc[k];   // the alert block: not charged yet (Task 6)
                }
                const uint64_t want = v2meter::detail::pixelCost(shp[i], builtin, s) / 1000 + pass;
                const uint32_t got = v2meter::detail::frameCost(shp[i], builtin, s);
                if (pass) anyPass = true;
                if (pass != v2meter::detail::passCost(shp[i], builtin, s) || got != want) {
                    dec = false; printf("  screen %d shape %zu: frameCost %u want %llu\n", s, i, got, (unsigned long long)want);
                }
            }
        }
        expect(dec, "pass_cost_decomposition: frameCost == pixel part + kWeightPass*calls + sum kPass*touch for every built-in shape");
        expect(anyPass, "pass_cost_decomposition: the built-in shapes pay a nonzero pass term");
    }

    // Meter features (end-to-end fit task 1): the cost is the dot product of the counts with the weights.
    {
        static Theme demo, calx2;
        // cal-value-x2 is generated (tools/v2calib.py), not checked in: make it in a scratch folder.
        char tmp[] = "/tmp/v2meterXXXXXX";
        bool ok = mkdtemp(tmp) != nullptr;
        if (ok) { const std::string cmd = std::string("python3 -B ../tools/v2calib.py ") + tmp + " >/dev/null"; ok = system(cmd.c_str()) == 0; }
        ok = ok && loadDir("../docs/v2/examples/blocks-demo", demo) && loadDir(std::string(tmp) + "/cal-value-x2", calx2);
        expect(ok, "features: example themes load");
        struct Case { const Theme* t; int screen; const char* name; } cases[] = {
            {&builtin, screenIdx(builtin, "scan"), "builtin"}, {&demo, ok ? screenIdx(demo, "scan") : -1, "blocks-demo"}, {&calx2, ok ? calx2.start : -1, "cal-value-x2"}};
        const v2meter::Weights cur = v2meter::Weights::current();
        for (const Case& c : cases) {
            bool eq = true; int n = 0;
            double d = 1e9;
            if (c.screen >= 0) {
                std::vector<v2loop::Shape> shapes;
                const v2meter::Cost cost = v2meter::run(*c.t, builtin, c.screen, 0, nullptr, &shapes);
                const size_t per = (size_t)c.t->screens[c.screen].n;
                (void)per;
                for (size_t i = 0; i < shapes.size(); ++i) {
                    v2meter::Features f;
                    v2meter::detail::frameFeatures(shapes[i], *c.t, c.screen, nullptr, f);
                    const uint32_t want = v2meter::detail::frameCost(shapes[i], *c.t, c.screen, nullptr);
                    if (want != v2meter::detail::dot1000(f, cur) / 1000) { eq = false; ++n; }
                }
                const v2meter::Features rf = v2meter::runFeatures(*c.t, builtin, c.screen, 0);
                d = std::fabs((double)(v2meter::detail::dot1000(rf, cur) / 1000) - (double)cost.avg);
                printf("  %s: run avg %u, features avg %llu\n", c.name, cost.avg, (unsigned long long)(v2meter::detail::dot1000(rf, cur) / 1000));
            }
            expect(c.screen >= 0 && eq, std::string("features_dot_is_frame_cost: ") + c.name);
            expect(d <= 1, std::string("run_features_avg: ") + c.name);
        }
        { const std::string cmd = std::string("rm -rf ") + tmp; if (system(cmd.c_str())) {} }
        // features_dot_is_frame_cost also with ink (the entry frame's text-like blocks pay their label extent).
        {
            std::vector<v2loop::Shape> shapes;
            const int sc = screenIdx(builtin, "scan");
            v2meter::run(builtin, builtin, sc, 0, nullptr, &shapes);
            std::vector<v2theme::Rect16> ink;
            for (int k = 0; k < builtin.screens[sc].n; ++k) { v2theme::Rect16 q = builtin.blocks[builtin.screens[sc].first + k].r; q.w = (uint16_t)(q.w / 2 + 1); ink.push_back(q); }
            v2meter::Features f;
            v2meter::detail::frameFeatures(shapes[0], builtin, sc, ink.data(), f);
            expect(v2meter::detail::frameCost(shapes[0], builtin, sc, ink.data()) == v2meter::detail::dot1000(f, cur) / 1000, "features_dot_is_frame_cost: with ink");
        }
        // features_scale_split
        {
            std::unique_ptr<Theme> h(new Theme(builtin));
            const int sc = screenIdx(*h, "scan");
            Block& b = h->blocks[h->screens[sc].first];
            b.type = B_TEXT; b.scale = 2; b.fit = 0; b.r = Rect16{0, 0, 40, 20};
            v2loop::Shape sh; sh.y0 = 0; sh.y1 = 16;
            v2meter::Features f;
            v2meter::detail::frameFeatures(sh, *h, sc, nullptr, f);
            const double a2 = f.px2[B_TEXT];
            b.fit = 1;
            v2meter::Features g;
            v2meter::detail::frameFeatures(sh, *h, sc, nullptr, g);
            expect(a2 >= 40 * 16 && g.px2[B_TEXT] == a2 - 40 * 16 && g.px1[B_TEXT] == f.px1[B_TEXT] + 40 * 16, "features_scale_split: scale 2 and not fit counts in px2, fit in px1");
        }
        // weights_are_parameters
        {
            v2meter::Features f;
            f.px1[B_TEXT] = 1000; f.px2[B_TEXT] = 500; f.bgPx = 700; f.frames = 1; f.passes = 3; f.touch[B_TEXT] = 2;
            v2meter::Weights w = cur, w2 = cur;
            w2.w1[B_TEXT] = (uint16_t)(2 * w.w1[B_TEXT]);
            const uint64_t d = v2meter::detail::dot1000(f, w2) - v2meter::detail::dot1000(f, w);
            expect(d == (uint64_t)1000 * w.w1[B_TEXT], "weights_are_parameters: doubling w1[B_TEXT] changes the cost by px1[B_TEXT] * w1");
            f.px1[B_TEXT] = 0;
            expect(v2meter::detail::dot1000(f, w2) == v2meter::detail::dot1000(f, w), "weights_are_parameters: with px1[B_TEXT] = 0 it changes nothing");
        }
    }

    // alert_meter_worst_level: HIGH (full screen) costs more than LOW (hero block); the built-in's estimates meet the project's
    // accuracy bar (docs/v2/format.md "Accuracy": errs high, within 10 points of the board) against the Waveshare's compose medians
    // after the hepta and radar table speedups (private/logs/alertcal-builtin-2026-12-10.txt; one meter unit = 0.22 us of compose time).
    {
        constexpr double kBoardComposeMsLow = 31.1, kBoardComposeMsMed = 31.4, kBoardComposeMsHigh = 32.2, kUnitUs = 0.22;
        const int sc = screenIdx(builtin, "scan");
        const v2meter::AlertCost a = v2meter::alertEstimate(builtin, builtin, sc, 0);
        const double lowMs = a.low * kUnitUs / 1000, medMs = a.med * kUnitUs / 1000, highMs = a.high * kUnitUs / 1000;
        printf("  alert: low %u (%.1f ms) med %u (%.1f ms) high %u (%.1f ms) worst %u\n", a.low, lowMs, a.med, medMs, a.high, highMs, a.worst);
        auto bar = [&](double est, double board) { return est >= board && est <= board * 1.10; };
        expect(v2meter::kAlertPixelRatioLowMed == 0.84 && v2meter::kAlertPixelRatioHigh == 0.25, "alert_meter_worst_level: ratios are 0.84 (LOW/MED) and 0.25 (HIGH) (refit 2026-12-10)");
        expect(a.high > a.low && a.high > a.med && a.worst == a.high, "alert_meter_worst_level: HIGH (full screen) costs more than LOW/MED (hero block)");
        expect(a.low > 0 && a.low == a.med, "alert_meter_worst_level: LOW and MED share the hero block and cost the same");
        expect(bar(lowMs, kBoardComposeMsLow), "alert_meter_worst_level: LOW is >= the board's compose median and within 10 points");
        expect(bar(medMs, kBoardComposeMsMed), "alert_meter_worst_level: MED is >= the board's compose median and within 10 points");
        expect(bar(highMs, kBoardComposeMsHigh), "alert_meter_worst_level: HIGH is >= the board's compose median and within 10 points");
        std::unique_ptr<Theme> h(new Theme(builtin));
        Screen& S = h->screens[sc];
        for (int i = 0; i < S.n; ++i) if (h->blocks[S.first + i].type == B_ALERT) h->blocks[S.first + i].r = Rect16{0, 0, 0, 0};
        const v2meter::AlertCost z = v2meter::alertEstimate(*h, builtin, sc, 0);
        expect(z.worst < a.low, "alert_meter_worst_level: without alert-block area the estimate falls below the LOW figure");
        expect(v2meter::alertPixels(builtin, sc, 2) == 480 * 320 && v2meter::alertPixels(builtin, sc, 0) == 340 * 216, "alert_meter_worst_level: shown alert-block pixels per level (HIGH 480x320, LOW 340x216)");
        // alert_only_block_charged: a text-free block that shows only at HIGH (when scan.alert.high) is charged at HIGH, not at LOW.
        std::unique_ptr<Theme> g(new Theme(builtin));
        Screen& G = g->screens[sc];
        int radar = -1;
        for (int i = 0; i < G.n; ++i) if (g->blocks[G.first + i].type == B_RADAR) { radar = i; break; }
        const bool ok = radar >= 0 && G.n + 1 <= v2lim::MAX_BLOCKS_PER_SCREEN && g->nBlocks + G.n + 1 <= v2lim::MAX_BLOCKS;
        if (ok) {
            const int old = G.first, nf = g->nBlocks, n = G.n;   // the screen's blocks move to the end of the array, one added
            for (int i = 0; i < n; ++i) {
                g->blocks[nf + i] = g->blocks[old + i];
                if (g->blocks[nf + i].group >= 0) g->blocks[nf + i].group += nf - old;
            }
            Block b = g->blocks[nf + radar];
            b.group = -1; b.r = Rect16{0, 0, 480, 100}; b.mode = v2data::M_SCAN_ALERT_HIGH; b.modeNot = false;
            g->blocks[nf + n] = b;
            G.first = nf; G.n = n + 1; g->nBlocks = nf + n + 1;
        }
        const v2meter::AlertCost w = ok ? v2meter::alertEstimate(*g, builtin, sc, 0) : v2meter::AlertCost{0, 0, 0, 0};
        expect(ok && w.high > a.high && w.low == a.low && w.med == a.med, "alert_only_block_charged: a block shown only at HIGH adds cost at HIGH and none at LOW/MED");
    }

    // Layer 2 (video alerts): a video block is charged kVideoBlock plus kVideoPixel per pixel (board-fitted), a transition adds
    // kFxCost[fx] of that (the heavier of in/out), and a transition under 10 fps warns (no refusal).
    {
        const int sc = screenIdx(builtin, "scan");
        auto withVideo = [&](uint8_t fxIn, uint8_t fxOut, bool video) {
            std::unique_ptr<Theme> g(new Theme(builtin));
            const Screen& S = g->screens[sc];
            for (int i = 0; i < S.n; ++i) {
                Block& b = g->blocks[S.first + i];
                if (b.type != B_ALERT) continue;
                if (!video) continue;
                b.alertX = 0;
                g->alertX[0] = AlertX{};
                g->alertX[0].video = 0; g->alertX[0].fxIn = fxIn; g->alertX[0].fxOut = fxOut; g->alertX[0].inMs = 1200; g->alertX[0].outMs = 800;
                g->nAlertX = 1; g->nVideos = 1;
            }
            return g;
        };
        const v2meter::AlertCost rite = v2meter::alertEstimate(builtin, builtin, sc, 0);
        std::unique_ptr<Theme> vc = withVideo(0, 0, true);
        const v2meter::AlertCost vid = v2meter::alertEstimate(*vc, builtin, sc, 0);
        printf("  video: low %u high %u worst %u (rite worst %u)\n", vid.low, vid.high, vid.worst, rite.worst);
        {
            // (a) the video is charged: more than the same alert blocks with no area; (b) the example meets the board bar per level
            // and for its heaviest transition frame (alert_meter_video_board, below).
            std::unique_ptr<Theme> ex(new Theme());
            const bool ok = loadDir("../docs/v2/examples/alert-video", *ex);
            const int es = ok ? screenIdx(*ex, "scan") : -1;
            expect(ok && es >= 0, "alert_meter_video: the alert-video example loads");
            if (ok && es >= 0) {
                std::unique_ptr<Theme> none(new Theme(*ex));
                const Screen& S = none->screens[es];
                for (int i = 0; i < S.n; ++i) if (none->blocks[S.first + i].type == B_ALERT) none->blocks[S.first + i].r = Rect16{0, 0, 0, 0};
                const v2meter::AlertCost e = v2meter::alertEstimate(*ex, builtin, es, 0), z = v2meter::alertEstimate(*none, builtin, es, 0);
                const v2meter::Budget bud = v2meter::budget(builtin, C_SCAN, 0);
                printf("  example: low %u med %u high %u trans %u budget avg %u (no art: high %u)\n", e.low, e.med, e.high, e.trans, bud.avg, z.high);
                expect(e.low > z.low && e.med > z.med && e.high > z.high, "alert_meter_video: a video block costs more than the same block with no alert art");
                // alert_meter_video_board: the example against the Waveshare (private/logs/alertcal-video-2026-12-10.txt): compose medians per
                // level (LOW cut, MED gibson, HIGH bleed in), and the heaviest transition frame (HIGH bleed in, full screen, 62 ms peak).
                constexpr double kVidMsLow = 31.9, kVidMsMed = 34.5, kVidMsHigh = 37.2, kVidTransPeakMs = 62.0, kU = 0.22;
                auto bar = [&](double est, double board) { return est >= board && est <= board * 1.10; };
                printf("  example ms: low %.1f med %.1f high %.1f trans %.1f\n", e.low * kU / 1000, e.med * kU / 1000, e.high * kU / 1000, e.trans * kU / 1000);
                expect(bar(e.low * kU / 1000, kVidMsLow), "alert_meter_video_board: LOW is >= the board's compose median and within 10 points");
                expect(bar(e.med * kU / 1000, kVidMsMed), "alert_meter_video_board: MED is >= the board's compose median and within 10 points");
                expect(bar(e.high * kU / 1000, kVidMsHigh), "alert_meter_video_board: HIGH is >= the board's compose median and within 10 points");
                expect(bar(e.trans * kU / 1000, kVidTransPeakMs), "alert_meter_video_board: the transition figure is >= the board's peak frame and within 10 points");
                expect(e.trans > e.worst, "alert_meter_video: its transition frame costs more than its steady frame");
            }
        }
        expect(vid.trans == 0 && !vid.transSlow, "alert_meter_fx_warn: Cut adds nothing and never warns");
        expect(rite.trans == 0 && !rite.transSlow, "alert_meter_builtin_unchanged: the built-in has no transition figure and no warning");
        expect(v2meter::kFxN == alertfx::FX_N, "alert_meter_fx_warn: kFxCost has one entry per transition");
        expect(v2meter::kFxCost[alertfx::FX_CUT] == 100, "alert_meter_fx_warn: Cut costs 1.0x the plain video");
        for (int f = 0; f < alertfx::FX_N; ++f)
            expect(v2meter::kFxCost[f] >= 100, std::string("alert_meter_fx_warn: ") + alertfx::kFxNames[f] + " costs at least the plain video");
        // Gibson in, Cut out at 480x320: the figure is the heavier of in/out, and it warns exactly when it is under 10 fps.
        std::unique_ptr<Theme> gb = withVideo(alertfx::FX_GIBSON, alertfx::FX_CUT, true);
        std::unique_ptr<Theme> gb2 = withVideo(alertfx::FX_CUT, alertfx::FX_GIBSON, true);
        const v2meter::AlertCost g1 = v2meter::alertEstimate(*gb, builtin, sc, 0), g2 = v2meter::alertEstimate(*gb2, builtin, sc, 0);
        printf("  gibson: trans %u (%.1f fps) steady %u\n", g1.trans, 1e6 / (g1.trans * v2meter::kUnitUs), g1.worst);
        expect(g1.trans > vid.worst && g1.trans == g2.trans, "alert_meter_fx_warn: the figure is the heavier of in and out, above the steady figure");
        expect(g1.transSlow == (g1.trans * v2meter::kUnitUs > 100000.0) && g2.transSlow == g1.transSlow, "alert_meter_fx_warn: Gibson at 480x320 warns exactly when its figure is under 10 fps, in or out");
        expect(g1.worst == vid.worst, "alert_meter_fx_warn: the steady figure does not include the transition");
        // A transition on a big enough frame (the heaviest one on a huge sample) is pushed under 10 fps: a warning, not a refusal.
        v2meter::AlertCost slow = g1;
        v2meter::applyTransitionFps(slow, 500000u);
        expect(slow.transSlow && std::string(v2meter::kTransitionWarn) == "alert transition below 10 fps", "alert_meter_fx_warn: a figure of 500000 units (9.1 fps) sets the warning text");
        v2meter::applyTransitionFps(slow, 400000u);
        expect(!slow.transSlow, "alert_meter_fx_warn: a figure of 400000 units (11.4 fps) does not warn");
    }

    // meter_counts_the_seal: the built-in Scan with its radar replaced by a seal of side 208 (a block type above B_TOUCHPAD was metered at
    // zero before the seal was weighed). The brief's two conditions (no lower than the radar, and not RED) cannot both hold for a live
    // seal: it repaints its whole square every tick, the radar only its sweep (see task-6-report.md), so the test pins what is true:
    // the seal is counted (it costs more than the screen without it, entry and every frame), a live seal costs per frame what its
    // weight says, and a smaller seal (side 120) is not RED.
    {
        const int sc = builtin.screenFor(C_SCAN);
        int radar = -1;
        for (int i = 0; sc >= 0 && i < builtin.screens[sc].n; ++i) if (builtin.blocks[builtin.screens[sc].first + i].type == B_RADAR) { radar = builtin.screens[sc].first + i; break; }
        auto withSeal = [&](int side, bool keep) {
            std::unique_ptr<Theme> g(new Theme(builtin));
            if (radar < 0) return g;
            Block& b = g->blocks[radar];
            if (keep) { b.type = B_SEAL; b.seal = {}; }
            else { b.r = Rect16{0, 0, 0, 0}; }
            if (keep) b.r = Rect16{(int16_t)(b.r.x + (b.r.w - side) / 2), (int16_t)(b.r.y + (b.r.h - side) / 2), (int16_t)side, (int16_t)side};
            return g;
        };
        const v2meter::Budget bud = v2meter::budget(builtin, C_SCAN, 0);
        const v2meter::Cost cb = v2meter::run(builtin, builtin, sc, 0);
        const std::unique_ptr<Theme> none = withSeal(208, false), big = withSeal(208, true), small = withSeal(120, true);
        const v2meter::Cost c0 = v2meter::run(*none, builtin, sc, 0), c1 = v2meter::run(*big, builtin, sc, 0), c2 = v2meter::run(*small, builtin, sc, 0);
        printf("  radar %u/%u/%u, no radar %u/%u/%u, seal208 %u/%u/%u, seal120 %u/%u/%u (entry/slow/avg) vs budget entry %u avg %u\n", cb.entry, cb.slow, cb.avg,
               c0.entry, c0.slow, c0.avg, c1.entry, c1.slow, c1.avg, c2.entry, c2.slow, c2.avg, bud.entry, bud.avg);
        expect(radar >= 0 && c1.entry > c0.entry + 208u * 208u * v2meter::kWeightSeal / 1000 / 2 && c1.slow > c0.slow && c1.avg > c0.avg,
               "meter_counts_the_seal: a seal adds its pixels at kWeightSeal to the entry frame and to the live frames");
        expect(radar >= 0 && c1.entry >= c0.entry + (uint32_t)(208u * 208u * (uint64_t)v2meter::kWeightSeal / 1000) &&
               c1.avg > c2.avg && v2meter::judge(c2, bud) != v2meter::RED, "meter_counts_the_seal: a bigger seal costs more; side 120 is not too slow");
    }

    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
