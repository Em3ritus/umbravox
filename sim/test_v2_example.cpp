// Host test: the stage-2 example theme (docs/v2/examples/blocks-demo) loads from a folder through
// the loader and the asset loader, its block-only "about" screen is reachable, and drawn with
// over() it shows no v1 chrome: the header rows differ from the v1 frame on every classic screen.
#include "v2_frames.h"
#include <cstdlib>
using namespace v2theme;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

static Theme T;

int main(int, char** argv) {
    pal::setTheme(pal::TH_UMBRAVOX);
    std::string self = argv[0];                       // the demo is found from this binary's folder (sim/)
    const size_t slash = self.rfind('/');
    v2frames::Dir dir{(slash == std::string::npos ? std::string(".") : self.substr(0, slash)) + "/../docs/v2/examples/blocks-demo"};
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    char why[96] = "";
    const v2theme::Source src = v2frames::dirSource(dir);
    const bool ok = load(src, T, scratch.data(), scratch.size(), why, sizeof why);
    expect(ok, std::string("example_loads: blocks-demo (") + why + ")");
    if (!ok) { printf("%d/%d checks passed\n", checks - fails, checks); return 1; }
    v2assets::Loaded L;
    expect(v2assets::load(src, T, L, &malloc, &free, why, sizeof why), std::string("example_loads: assets (") + why + ")");
    expect(!strcmp(T.name, "BLOCKS DEMO") && T.screenFor(C_SCAN) >= 0, "example_loads: name, scan");
    int about = -1;
    for (int i = 0; i < T.nScreens; ++i) if (!strcmp(T.screens[i].id, "about")) about = i;
    expect(about >= 0 && T.classicBlock(about) < 0 && v2nav::unreachable(T) == -1, "example_about: block-only and reachable");
    bool menuLinks = false;
    const int menu = T.screenFor(C_MENU);
    for (int i = 0; i < T.screens[menu].n; ++i) menuLinks |= v2nav::target(T, menu, T.blocks[T.screens[menu].first + i].tap) == about;
    expect(menuLinks && T.menu == menu, "example_about: MENU has a go:about button; menu is the classic menu");
    bool all = true;
    for (int c = 0; c < C_N; ++c) {
        const int s = T.screenFor((Classic)c);
        const auto v1 = v2frames::frame(nullptr, -1, (Classic)c, pal::TH_UMBRAVOX, L.view);
        const auto v2 = v2frames::frame(&T, s, (Classic)c, pal::TH_UMBRAVOX, L.view);
        bool differs = false;
        for (int i = 0; i < 480 * 44 && !differs; ++i) differs = v1[i] != v2[i];
        if (!differs) printf("    %s: header rows equal v1's\n", classicName((Classic)c));
        all &= differs;
    }
    expect(all, "example_hides_v1_chrome: rows 0..43 differ from the v1 frame on every classic screen");
    bool inside = true;
    for (int i = 0; i < T.nBlocks; ++i) { const Rect16& r = T.blocks[i].r; inside &= r.x >= 0 && r.y >= 0 && r.x + r.w <= 480 && r.y + r.h <= 320; }
    const auto ab = v2frames::frame(&T, about, C_SCAN, pal::TH_UMBRAVOX, L.view);
    expect(inside && ab.size() == 480u * 320u, "example_inside_panel: every block inside 480x320");
    v2assets::release(L, &free);
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
