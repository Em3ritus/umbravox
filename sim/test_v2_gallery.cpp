// Host test: the gallery themes the designer offers as starting points (docs/v2/examples/slick, cvlt, cosmic-muffin, grimoire).
// Each loads through the device's strict loader and asset loader, reaches every screen, keeps every block inside the
// panel, is never called too slow by the meter (under its own palette and UMBRAVOX's), and looks unlike the built-in:
// its Scan and its header rows differ from the built-in's frame under the same palette.
#include "v2_frames.h"
#include "../ui/v2/meter.h"
#include <cstdlib>
using namespace v2theme;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

static bool loadDir(const std::string& root, Theme& t, v2assets::Loaded* L) {
    static std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    v2frames::Dir dir{root};
    const Source src = v2frames::dirSource(dir);
    char why[96] = "";
    if (!load(src, t, scratch.data(), scratch.size(), why, sizeof why)) { printf("    %s: %s\n", root.c_str(), why); return false; }
    if (L && !v2assets::load(src, t, *L, &malloc, &free, why, sizeof why)) { printf("    %s assets: %s\n", root.c_str(), why); return false; }
    return true;
}

static Theme builtin, T;

int main(int, char** argv) {
    std::string self = argv[0];
    const size_t slash = self.rfind('/');
    const std::string here = slash == std::string::npos ? std::string(".") : self.substr(0, slash);
    if (!loadDir(here + "/../ui/v2/builtin", builtin, nullptr)) { printf("built-in refused\n"); return 1; }
    struct G { const char* folder; const char* name; uint8_t palette; };
    const G gallery[] = {{"slick", "SLICK", pal::TH_SLICK}, {"cvlt", "CVLT OF BAPH0MAU5", pal::TH_BAPH0MAU5},
                         {"cosmic-muffin", "COSMIC MUFFIN", pal::TH_COSMICMUFFIN}, {"grimoire", "GRIMOIRE", pal::TH_GRIMOIRE}, {"em3ritus", "EM3RITUS", pal::TH_GRIMOIRE}};
    const size_t nGallery = sizeof gallery / sizeof gallery[0];
    std::vector<std::vector<uint16_t>> scans;
    for (const G& g : gallery) {
        const std::string f = g.folder;
        pal::setTheme(g.palette);
        v2assets::Loaded L;
        const bool ok = loadDir(here + "/../docs/v2/examples/" + f, T, &L);
        expect(ok, f + ": the strict loader and the asset loader take it");
        if (!ok) continue;
        expect(!strcmp(T.name, g.name), f + ": named " + g.name);
        expect(v2nav::unreachable(T) == -1, f + ": every screen reachable");
        bool inside = true;
        for (int i = 0; i < T.nBlocks; ++i) { const Rect16& r = T.blocks[i].r; inside &= r.x >= 0 && r.y >= 0 && r.x + r.w <= 480 && r.y + r.h <= 320; }
        expect(inside, f + ": every block inside 480x320");
        for (const uint8_t p : {g.palette, (uint8_t)pal::TH_UMBRAVOX}) {
            bool noRed = true;
            for (int s = 0; s < T.nScreens; ++s) {
                const v2meter::Cost c = v2meter::run(T, builtin, s, p, &L.view);
                const v2meter::Budget b = v2meter::budget(builtin, T.wraps(s), p);
                if (v2meter::judge(c, b) == v2meter::RED) { noRed = false; printf("    %s palette %d: entry %u avg %u vs %u/%u\n", T.screens[s].id, p, c.entry, c.avg, b.entry, b.avg); }
            }
            expect(noRed, f + ": no screen too slow under palette " + std::to_string(p));
        }
        {   // its Codex changes its own filter and pages its own list, as the built-in Codex does
            const int cx = T.screenFor(C_CODEX);
            unsigned filt = 0, page = 0;
            for (int i = T.screens[cx].first; cx >= 0 && i < T.screens[cx].first + T.screens[cx].n; ++i) {
                const Action a = T.blocks[i].tap;
                if (a.kind == v2nav::ACT_FILTER && a.arg < 4) filt |= 1u << a.arg;
                if (a.kind == v2nav::ACT_PAGE && a.arg < 2) page |= 1u << a.arg;
            }
            expect(filt == 15 && page == 3, f + ": Codex taps filter:wifi|wifi5|ble|located and page:prev|next");
        }
        const int scan = T.screenFor(C_SCAN), bscan = builtin.screenFor(C_SCAN);
        const auto mine = v2frames::frame(&T, scan, C_SCAN, g.palette, L.view);
        const auto base = v2frames::frame(&builtin, bscan, C_SCAN, g.palette, L.view);
        size_t diff = 0, headDiff = 0;
        for (size_t i = 0; i < mine.size(); ++i) if (mine[i] != base[i]) { ++diff; if (i < 480u * 44u) ++headDiff; }
        expect(diff > 480u * 320u / 5, f + ": Scan differs from the built-in's on over a fifth of the panel (" + std::to_string(diff) + " px)");
        expect(headDiff > 1000, f + ": the header differs from the built-in's, more than a 1000 px (moved text is ~2000; a copy is 0) (" + std::to_string(headDiff) + " px)");
        scans.push_back(mine);
        v2assets::release(L, &free);
    }
    // They must also differ from each other, drawn under one palette.
    pal::setTheme(pal::TH_UMBRAVOX);
    std::vector<std::vector<uint16_t>> same;
    for (const G& g : gallery) {
        v2assets::Loaded L;
        static Theme U;
        if (!loadDir(here + "/../docs/v2/examples/" + g.folder, U, &L)) continue;
        same.push_back(v2frames::frame(&U, U.screenFor(C_SCAN), C_SCAN, pal::TH_UMBRAVOX, L.view));
        v2assets::release(L, &free);
    }
    bool distinct = same.size() == nGallery;
    for (size_t a = 0; distinct && a < same.size(); ++a)
        for (size_t b = a + 1; b < same.size(); ++b) {
            size_t d = 0;
            for (size_t i = 0; i < same[a].size(); ++i) d += same[a][i] != same[b][i];
            if (d <= 480u * 320u / 5) { distinct = false; printf("    %s and %s differ on %zu px\n", gallery[a].folder, gallery[b].folder, d); }
        }
    expect(distinct, "the gallery Scans differ from each other on over a fifth of the panel, under one palette");
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
