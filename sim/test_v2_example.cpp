// Host test: the stage-2 example theme (docs/v2/examples/blocks-demo) loads from a folder through
// the loader and the asset loader, its plain block "about" screen is reachable, and drawn whole
// from its blocks it shows no v1 chrome: the header rows differ from the v1 frame on every engine screen.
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
    expect(about >= 0 && T.screens[about].engine == C_N && v2nav::unreachable(T) == -1, "example_about: a plain block screen, reachable");
    bool menuLinks = false;
    const int menu = T.screenFor(C_MENU);
    for (int i = 0; i < T.screens[menu].n; ++i) menuLinks |= v2nav::target(T, menu, T.blocks[T.screens[menu].first + i].tap) == about;
    expect(menuLinks && T.menu == menu, "example_about: MENU has a go:about button; menu is the engine menu");
    bool all = true;
    for (int c = 0; c < C_N; ++c) {
        const int s = T.screenFor((ScreenKind)c);
        const auto v1 = v2frames::frame(nullptr, -1, (ScreenKind)c, pal::TH_UMBRAVOX, L.view);
        const auto v2 = v2frames::frame(&T, s, (ScreenKind)c, pal::TH_UMBRAVOX, L.view);
        bool differs = false;
        for (int i = 0; i < 480 * 44 && !differs; ++i) differs = v1[i] != v2[i];
        if (!differs) printf("    %s: header rows equal v1's\n", kindName((ScreenKind)c));
        all &= differs;
    }
    expect(all, "example_hides_v1_chrome: rows 0..43 differ from the v1 frame on every engine screen");
    bool inside = true;
    for (int i = 0; i < T.nBlocks; ++i) { const Rect16& r = T.blocks[i].r; inside &= r.x >= 0 && r.y >= 0 && r.x + r.w <= 480 && r.y + r.h <= 320; }
    const auto ab = v2frames::frame(&T, about, C_SCAN, pal::TH_UMBRAVOX, L.view);
    expect(inside && ab.size() == 480u * 320u, "example_inside_panel: every block inside 480x320");
    // Stage 3: the demo's Scan is an engine screen with a moved, smaller radar, drawn whole from its blocks.
    const int scan = T.screenFor(C_SCAN);
    int radar = -1;
    for (int i = 0; i < T.screens[scan].n; ++i) if (T.blocks[T.screens[scan].first + i].type == B_RADAR) radar = T.screens[scan].first + i;
    const uieng::Rect br = uieng::builtinScan(480, 320).radar;
    expect(T.screens[scan].engine == C_SCAN && radar >= 0 &&
           !(T.blocks[radar].r.x == br.x && T.blocks[radar].r.y == br.y && T.blocks[radar].r.w == br.w),
           "example_scan_engine: an engine screen whose radar is not at the built-in rect");
    {   const auto f = v2frames::frame(&T, scan, C_SCAN, pal::TH_UMBRAVOX, L.view);
        const uint16_t bg = v2draw::colour(T.screens[scan].bg, pal::VOID);
        int stray = 0, drawn = 0;
        for (int y = 0; y < 320; ++y) for (int x = 0; x < 480; ++x) {
            bool in = false;
            for (int i = 0; i < T.screens[scan].n && !in; ++i) { const Rect16& r = T.blocks[T.screens[scan].first + i].r; in = x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }
            const uint16_t p = f[(size_t)y * 480 + x];
            if (!in) stray += p != bg;
            else if (radar >= 0) { const Rect16& r = T.blocks[radar].r; drawn += x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h && p != bg; }
        }
        expect(stray == 0 && drawn > 1000, "example_scan_engine: nothing outside the blocks' rects differs from bg; the radar draws (" + std::to_string(stray) + " stray, " + std::to_string(drawn) + " radar px)");
    }
    // Stage 4: the demo's Codex is an engine screen with a five-row list (44 px rows: they open a row), one-line names
    // and the meter moved left; drawn with five rows, nothing outside its blocks differs from bg, and rows open Detail.
    {   const int cx = T.screenFor(C_CODEX);
        const Block* list = nullptr;
        for (int i = 0; i < T.screens[cx].n; ++i) if (T.blocks[T.screens[cx].first + i].type == B_LIST) list = &T.blocks[T.screens[cx].first + i];
        expect(T.screens[cx].engine == C_CODEX && list && list->r.h / list->rowH == 5 && list->tap.kind == v2nav::ACT_OPEN_ROW &&
               v2nav::target(T, cx, list->tap) == T.screenFor(C_DETAIL), "example_codex_list: an engine Codex, a 5-row list whose rows open Detail");
        if (list) {
            codr::CodexRow rows[5];
            char keys[5][8], names[5][12];
            for (int i = 0; i < 5; ++i) { snprintf(keys[i], 8, "w:%d", i); snprintf(names[i], 12, "NET %d", i); rows[i] = codr::CodexRow{keys[i], names[i], (uint8_t)(i % 3), -50 - 8 * i, (uint8_t)(i + 1), i == 2}; }
            codr::CodexScene sc = codfix::demo(pal::TH_UMBRAVOX);
            sc.rows = rows; sc.nRows = 5; sc.pageHi = 5;
            const scanr::ChromeState cs = v2draw::chromeOf(sc);
            v2data::Ctx d{&cs, {}, nullptr};
            d.sc.codex = &sc; d.listRows = 5;
            v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
            for (int i = 0; i < T.screens[cx].n; ++i) v2draw::stateOf(T, cx, T.screens[cx].first + i, d, st[i]);
            std::vector<uint16_t> f((size_t)480 * 320), buf((size_t)480 * 16);
            for (int y = 0; y < 320; y += 16) { scanr::S s(buf.data(), 480, y, 16); v2draw::compose(s, T, cx, st, d, L.view, v2draw::Ring{false, 0, 0, 0}); memcpy(f.data() + (size_t)y * 480, buf.data(), buf.size() * 2); }
            const uint16_t bg = v2draw::colour(T.screens[cx].bg, pal::VOID);
            int stray = 0, swatches = 0;
            for (int y = 0; y < 320; ++y) for (int x = 0; x < 480; ++x) {
                bool in = false;
                for (int i = 0; i < T.screens[cx].n && !in; ++i) { const Rect16& r = T.blocks[T.screens[cx].first + i].r; in = x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }
                stray += !in && f[(size_t)y * 480 + x] != bg;
            }
            for (int i = 0; i < 5; ++i) swatches += f[(size_t)(list->r.y + i * list->rowH + 4) * 480 + list->r.x] == domr::bandColor(rows[i].band);
            expect(stray == 0 && swatches == 5, "example_codex_list: five rows drawn (" + std::to_string(swatches) + " band swatches), " + std::to_string(stray) + " stray px");
        }
    }
    // Stage 4b: the demo's Omens and Files are engine screens with a look of their own (compact 44 px rows; Omens' age placed
    // by "before"; Files with a 4 px scrollbar); in every mode they draw only inside their blocks' rects, and each mode
    // draws something the other does not.
    for (const ScreenKind cl : {C_OMENS, C_FILES}) {
        const int sx = T.screenFor(cl);
        const char* nm = kindName(cl);
        const Block* list = nullptr; bool hasPara = false, hasModeBlock = false, bar4 = false, before = false;
        for (int i = 0; i < T.screens[sx].n; ++i) {
            const Block& b = T.blocks[T.screens[sx].first + i];
            if (b.type == B_LIST) { list = &b; bar4 = b.list.bar.on && b.list.bar.w == 4;
                for (int k = 0; k < b.nCells; ++k) before |= T.cells[b.firstCell + k].before != 0xFF; }
            hasPara |= b.type == B_PARA;
            hasModeBlock |= b.mode != v2data::M_NONE;
        }
        expect(T.screens[sx].engine == cl && list && hasPara && hasModeBlock && (cl == C_OMENS ? before : bar4),
               std::string("example_") + nm + "_engine: an engine screen with a list, a para and a mode; " + (cl == C_OMENS ? "age by before" : "4 px scrollbar"));
        std::vector<uint16_t> fr[2];
        bool clean = true;
        for (int mode = 0; mode < 2; ++mode) {
            fr[mode] = v2frames::frame(&T, sx, cl, pal::TH_UMBRAVOX, L.view, mode);
            const uint16_t bg = v2draw::colour(T.screens[sx].bg, pal::VOID);
            int stray = 0, drawn = 0;
            for (int y = 44; y < 274; ++y) for (int x = 0; x < 480; ++x) {   // the body band: the header and footer are the set's
                bool in = false;
                for (int i = 0; i < T.screens[sx].n && !in; ++i) { const Rect16& r = T.blocks[T.screens[sx].first + i].r; in = x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }
                const uint16_t p = fr[mode][(size_t)y * 480 + x];
                stray += !in && p != bg;
                drawn += p != bg;
            }
            printf("    %s mode %d: %d stray, %d drawn px\n", nm, mode, stray, drawn);
            clean &= stray == 0 && drawn > 2000;
        }
        int diff = 0; for (size_t i = 0; i < fr[0].size(); ++i) diff += fr[0][i] != fr[1][i];
        expect(clean && diff > 2000, std::string("example_") + nm + "_modes: both modes draw inside the blocks' rects and differ (" + std::to_string(diff) + " px)");
    }
    // Final review issue 2: the demo's Domain map has a radius other than v1's 65, so the owner's hand check (d) exercises the
    // map block's radius (v2dev::mapRadius) on the board, and the map sits inside the body.
    {
        const int dx = T.screenFor(C_DOMAIN);
        const Block* map = nullptr;
        for (int i = 0; dx >= 0 && i < T.screens[dx].n; ++i) if (T.blocks[T.screens[dx].first + i].type == B_MAP) map = &T.blocks[T.screens[dx].first + i];
        const int r = map ? domr::radarGeom(uieng::Rect{map->r.x, map->r.y, map->r.w, map->r.h}).r : 0;
        expect(map && r != 65 && r == 51, "example_domain_map: the demo's map radius is " + std::to_string(r) + " (not v1's 65)");
    }
    // Stage 6c: the classic block is retired, so the demo's last classic (Echoes) is an engine screen.
    {   int ex = -1;
        for (int i = 0; i < T.nScreens; ++i) if (!strcmp(T.screens[i].id, "echoes")) ex = i;
        expect(ex >= 0 && T.screens[ex].engine == C_ECHOES, "example_echoes_engine: the demo's echoes is an engine screen");
    }
    bool every = true;
    for (int s = 0; s < T.nScreens; ++s) {
        const int w = T.wraps(s);
        const auto f = v2frames::frame(&T, s, w >= 0 ? (ScreenKind)w : C_SCAN, pal::TH_UMBRAVOX, L.view);
        int lit = 0; for (uint16_t p : f) lit += p != 0;
        every &= f.size() == 480u * 320u && lit > 0;
    }
    expect(every, "example_every_screen_renders");
    // Designer 2.0 stage (c1): the plain blank theme loads strictly, every screen reachable, eight distinct Menu buttons.
    {   v2frames::Dir bdir{(slash == std::string::npos ? std::string(".") : self.substr(0, slash)) + "/../docs/v2/examples/blank"};
        Theme B;
        char bwhy[96] = "";
        const bool bok = load(v2frames::dirSource(bdir), B, scratch.data(), scratch.size(), bwhy, sizeof bwhy);
        expect(bok, std::string("blank_loads: strict (") + bwhy + ")");
        if (bok) {
            expect(!strcmp(B.name, "BLANK") && v2nav::unreachable(B) == -1, "blank_loads: name, every screen reachable");
            expect(B.nScreens == 11 && B.start == B.screenFor(C_SCAN) && B.menu == B.screenFor(C_MENU), "blank_shape: 11 engine screens, start scan, menu menu");
            int seen[16], n = 0; bool distinct = true;
            const int m = B.menu;
            for (int i = 0; i < B.screens[m].n; ++i) {
                const Block& b = B.blocks[B.screens[m].first + i];
                if (b.type != B_BUTTON || b.tap.kind != v2nav::ACT_GO) continue;   // the bar's BACK is not a go: button
                const int t = v2nav::target(B, m, b.tap);
                for (int k = 0; k < n; ++k) distinct &= seen[k] != t;
                distinct &= t >= 0 && t != m && b.r.w >= 44 && b.r.h >= 44;
                if (n < 16) seen[n++] = t;
            }
            expect(n == 8 && distinct, "blank_menu: eight buttons, each leads to a different screen, each at least 44x44");
        }
    }
    // 2.0 alerts, layer 2: the alert-video example (a MED card and a HIGH full-screen video block, tools/video2radar.py --rect)
    // loads strictly, its two videos parse at the blocks' halved rects, and its videos stay inside the 400 KB budget.
    {   v2frames::Dir vdir{(slash == std::string::npos ? std::string(".") : self.substr(0, slash)) + "/../docs/v2/examples/alert-video"};
        Theme V;
        char vwhy[96] = "";
        const v2theme::Source vsrc = v2frames::dirSource(vdir);
        const bool vok = load(vsrc, V, scratch.data(), scratch.size(), vwhy, sizeof vwhy);
        expect(vok, std::string("alert_video_loads: strict (") + vwhy + ")");
        if (vok) {
            v2assets::Loaded VL;
            const bool aok = v2assets::load(vsrc, V, VL, &malloc, &free, vwhy, sizeof vwhy);
            expect(aok, std::string("alert_video_loads: assets (") + vwhy + ")");
            expect(V.nVideos == 2 && V.nAlertX == 3, "alert_video_shape: two videos, three video alert blocks (LOW, MED, HIGH)");
            if (aok) {
                const scanr::RadarVideo* card = VL.view.video[0];
                const scanr::RadarVideo* full = VL.view.video[1];
                expect(card && full && card->w == 144 && card->h == 114 && full->w == 240 && full->h == 160 && card->frames >= 1 && full->frames >= 1,
                       "alert_video_frames: card 144x114, full 240x160");
                expect(card && full && (size_t)card->frames * ((card->w * card->h + 1) / 2) + (size_t)full->frames * ((full->w * full->h + 1) / 2) <= 400u * 1024u,
                       "alert_video_size: the videos together are at most 400 KB");
                v2assets::release(VL, &free);
            }
        }
    }
    v2assets::release(L, &free);
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
