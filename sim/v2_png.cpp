// v2_png -- render one screen of a format-2 theme folder to a PNG with the sim fixtures, for the
// owner to preview a theme (drawn through the device's loader, asset loader and over()).
//   ./v2_png <themeDir> <screenId> <out.png> [--theme N] [--mode]   N: built-in palette (default 0, UMBRAVOX); --mode: Omens' detail / Files' confirm on
// Output belongs in private/renders/ (not tracked).
#include "v2_frames.h"
#include "png_writer.h"
#include "../ui/v2/view.h"
#include "../ui/v2/builtin.h"
#include <cstdlib>

int main(int argc, char** argv) {
    if (argc < 4) { fprintf(stderr, "usage: %s <themeDir> <screenId> <out.png> [--theme N]\n", argv[0]); return 2; }
    int palette = 0;
    int mode = 0;
    const char* when = nullptr;   // --when <mode>: an em3 theme's screen with that mode on
    for (int i = 4; i + 1 < argc; ++i) if (!strcmp(argv[i], "--when")) when = argv[i + 1];
    for (int i = 4; i < argc; ++i) if (!strcmp(argv[i], "--mode")) mode = 1;
    for (int i = 4; i + 1 < argc; ++i) if (!strcmp(argv[i], "--theme")) palette = atoi(argv[i + 1]);
    if (palette < 0 || palette >= pal::TH_COUNT) { fprintf(stderr, "--theme: 0..%d\n", pal::TH_COUNT - 1); return 2; }
    pal::setTheme((uint8_t)palette);
    static v2theme::Theme t;
    v2frames::Dir dir{argv[1]};
    const v2theme::Source src = v2frames::dirSource(dir);
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    char why[96] = "";
    if (!v2theme::load(src, t, scratch.data(), scratch.size(), why, sizeof why)) { fprintf(stderr, "refused: %s\n", why); return 1; }
    v2assets::Loaded assets;
    if (!v2assets::load(src, t, assets, &malloc, &free, why, sizeof why)) { fprintf(stderr, "refused: %s\n", why); return 1; }
    int screen = -1;
    for (int i = 0; i < t.nScreens; ++i) if (!strcmp(t.screens[i].id, argv[2])) screen = i;
    if (screen < 0) { fprintf(stderr, "no screen \"%s\"\n", argv[2]); v2assets::release(assets, &free); return 1; }
    // an engine screen reads its own fixture; a plain block screen reads Scan's chrome state
    const v2theme::ScreenKind c = t.wraps(screen) >= 0 ? (v2theme::ScreenKind)t.wraps(screen) : v2theme::C_SCAN;
    std::vector<uint16_t> fb;
    if (v2sample::hasEm3(t)) {   // living parts draw from the runner's state: through the designer's viewer
        static v2theme::Theme built; v2builtin::load(built, scratch.data(), scratch.size());
        std::unique_ptr<v2sample::Set> s(new v2sample::Set(v2sample::demoFor(t, (uint8_t)palette)));
        for (int m = 1; m < v2data::M_N; ++m) if (when && !strcmp(when, v2data::modeName((v2data::Mode)m))) v2sample::withMode(*s, (v2data::Mode)m);
        fb.assign((size_t)v2frames::W * v2frames::H, 0); v2view::draw(t, built, screen, *s, fb.data(), &assets.view);
    } else fb = v2frames::frame(&t, screen, c, (uint8_t)palette, assets.view, mode);
    const bool ok = png::write(argv[3], fb.data(), v2frames::W, v2frames::H, 1);
    v2assets::release(assets, &free);
    if (!ok) { fprintf(stderr, "could not write %s\n", argv[3]); return 1; }
    printf("%s: %s/%s (%s)\n", argv[3], t.name, argv[2], t.wraps(screen) >= 0 ? "engine" : "block screen");
    return 0;
}
