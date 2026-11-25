// Host test for ui/v2/view.h and sim/v2_samples.h: one screen of the built-in 2.0 theme drawn through the runner from the
// sample set (Designer 2.0 stage (a), task 2).
#include "../ui/v2/view.h"
#include "../ui/v2/builtin.h"
#include "../ui/themelayout.h"
#include <cstdio>
#include <string>
#include <vector>
using namespace v2theme;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

constexpr int W = 480, H = 320;
static Theme builtin;

static uint32_t fnv(const uint16_t* p) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < W * H; ++i) { h = (h ^ (p[i] & 0xFF)) * 16777619u; h = (h ^ (p[i] >> 8)) * 16777619u; }
    return h;
}

int main() {
    static char scratch[v2lim::MAX_SCREEN_FILE];
    if (!v2builtin::load(builtin, scratch, sizeof scratch)) { printf("builtin did not load\n"); return 1; }
    const v2sample::Set set = v2sample::demo(0);
    std::vector<uint16_t> a((size_t)W * H), b((size_t)W * H);

    bool all = builtin.nScreens == 12, varied = true;
    for (int i = 0; i < builtin.nScreens; ++i) {
        const bool ok = v2view::draw(builtin, builtin, i, set, a.data());
        all &= ok;
        bool same = true;
        for (size_t k = 1; k < a.size(); ++k) if (a[k] != a[0]) { same = false; break; }
        if (!ok || same) { varied = false; printf("  screen %d ok=%d single-colour=%d\n", i, ok, same); }
    }
    expect(all, "view_draws_every_builtin_screen: 12 screens, every draw true");
    expect(varied, "view_draws_every_builtin_screen: no frame is a single colour");
    expect(!v2view::draw(builtin, builtin, builtin.nScreens, set, a.data()) && !v2view::draw(builtin, builtin, -1, set, a.data()), "view_bad_screen: false");

    bool det = true;
    for (int i = 0; i < builtin.nScreens; ++i) {
        v2view::draw(builtin, builtin, i, set, a.data());
        v2view::draw(builtin, builtin, i, set, b.data());
        if (a != b) { det = false; printf("  screen %d differs\n", i); }
    }
    expect(det, "view_is_deterministic: two draws of each screen are byte-equal");

    // The spike's path: v2draw::compose over the Scan screen's panel, whole, in 16-row strips.
    const int scr = builtin.screenFor(C_SCAN);
    std::vector<uint16_t> ref((size_t)W * H), buf((size_t)W * 16);
    {
        const v2data::Ctx d = v2sample::ctx(set, C_SCAN);
        v2data::Ctx d0 = d;
        for (int i = 0; i < builtin.screens[scr].n; ++i) {
            const Block& bl = builtin.blocks[builtin.screens[scr].first + i];
            if (bl.type == B_LIST) d0.listRows = bl.r.h / bl.rowH;
        }
        v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
        for (int i = 0; i < builtin.screens[scr].n; ++i) v2draw::stateOf(builtin, scr, builtin.screens[scr].first + i, d0, st[i]);
        const v2draw::Assets none = {};
        const v2draw::Ring noRing = {false, 0, 0, 0};
        for (int y = 0; y < H; y += 16) {
            scanr::S s(buf.data(), W, y, 16);
            v2draw::compose(s, builtin, scr, st, d, none, noRing);
            memcpy(ref.data() + (size_t)y * W, buf.data(), buf.size() * 2);
        }
    }
    v2view::draw(builtin, builtin, scr, set, a.data());
    printf("  scan fnv %08x (compose %08x)\n", fnv(a.data()), fnv(ref.data()));
    expect(a == ref, "view_scan_matches_compose: the runner's Scan frame equals compose");
    expect(fnv(ref.data()) == 0x823f096fu, "view_scan_matches_compose: palette 0 hash 823f096f");

    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
