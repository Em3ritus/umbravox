// Host test for ui/v2/meter.h: the v2 meter's cost, budgets and judgement (Designer 2.0 stage (a), task 3).
#include "../ui/v2/meter.h"
#include "../ui/v2/builtin.h"
#include "../ui/themelayout.h"
#include <cstdio>
#include <memory>
#include <string>
using namespace v2theme;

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
                for (int k = 0; k < builtin.screens[s].n; ++k) pass += (uint64_t)v2meter::kPass[builtin.blocks[builtin.screens[s].first + k].type] * tc[k];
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

    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
