// Host test: the built-in 2.0 theme (classic bodies + the header and footer rebuilt from blocks,
// ui/v2/builtin/sets/bars.json) draws pixel-identical to v1.4 (the 480-wide entries of
// sim/engine_pixels.inc), across chrome states, and falls back to v1 chrome under an alert or a
// v1 layout pack (plan decisions 2-3). Frames are composed in 16-row strips as on the device:
// the classic's composeStrip, then v2draw::over.
#include "../ui/v2/compose.h"
#include "../ui/v2/builtin.h"
#include "../ui/themelayout.h"
#include "../ui/scan_render.h"
#include "../ui/codex_render.h"
#include "../ui/domain_render.h"
#include "../ui/menu_render.h"
#include "../ui/mesh_render.h"
#include "../ui/omens_render.h"
#include "../ui/echoes_render.h"
#include "../ui/attune_render.h"
#include "../ui/aspect_render.h"
#include "../ui/detail_render.h"
#include "../ui/files_render.h"
#include "scan_fixture.h"
#include "codex_fixture.h"
#include "domain_fixture.h"
#include "menu_fixture.h"
#include "mesh_fixture.h"
#include "omens_fixture.h"
#include "echoes_fixture.h"
#include "attune_fixture.h"
#include "aspect_fixture.h"
#include "detail_fixture.h"
#include "files_fixture.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace v2theme;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

struct Golden { int theme, screen, W; uint32_t hash; };
#include "engine_pixels.inc"

constexpr int W = 480, H = 320, STRIP = 16;
// engine_pixels.inc's screen order -> the classic each draws.
static const Classic kOrder[11] = {C_SCAN, C_CODEX, C_DOMAIN, C_MENU, C_MESH, C_OMENS, C_ECHOES, C_ATTUNE, C_ASPECT, C_DETAIL, C_FILES};

using Fb = std::vector<uint16_t>;
static uint32_t fnv(const Fb& fb) {
    uint32_t h = 2166136261u;
    for (uint16_t v : fb) { h = (h ^ (v & 0xFF)) * 16777619u; h = (h ^ (v >> 8)) * 16777619u; }
    return h;
}

static Theme builtin;
static const v2draw::Assets kNoAssets = {};
static const v2draw::Ring kNoRing = {false, 0, 0, 0};

// One frame: the scene's own composeStrip per strip, then (v2) over() with the theme screen for its classic.
template <class Scene, class Compose>
static Fb frame(const Scene& sc, Compose compose, Classic cl, const Theme* t, bool v1Chrome) {
    Fb fb((size_t)W * H, 0);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
    const scanr::ChromeState c = v2draw::chromeOf(sc);
    int screen = -1;
    if (t) {
        screen = t->screenFor(cl);
        for (int i = 0; i < t->screens[screen].n; ++i) v2draw::stateOf(*t, screen, t->screens[screen].first + i, v2data::Ctx{&c, nullptr, nullptr}, st[i]);
    }
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(buf.data(), W, y, STRIP);
        compose(s, W, H, sc);
        if (t) v2draw::over(s, *t, screen, st, v2data::Ctx{&c, nullptr, nullptr}, kNoAssets, kNoRing, v1Chrome);
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}

// Calls f(scene, composeStrip, classic) with the fixture scene of engine screen `screen` (kOrder index).
template <class F> static void withScene(int screen, uint8_t theme, F f) {
    switch (screen) {
    case 0: f(scanfix::demo(theme), [](scanr::S& s, int w, int h, const scanr::ScanScene& x) { scanr::composeStrip(s, w, h, x); }, C_SCAN); break;
    case 1: f(codfix::demo(theme), [](scanr::S& s, int w, int h, const codr::CodexScene& x) { codr::composeStrip(s, w, h, x); }, C_CODEX); break;
    case 2: f(domfix::demo(theme, true), [](scanr::S& s, int w, int h, const domr::DomainScene& x) { domr::composeStrip(s, w, h, x); }, C_DOMAIN); break;
    case 3: f(menfix::demo(theme), [](scanr::S& s, int w, int h, const menr::MenuScene& x) { menr::composeStrip(s, w, h, x); }, C_MENU); break;
    case 4: f(mshfix::demo(theme), [](scanr::S& s, int w, int h, const mshr::MeshScene& x) { mshr::composeStrip(s, w, h, x); }, C_MESH); break;
    case 5: f(omnfix::demo(theme), [](scanr::S& s, int w, int h, const omnr::OmenScene& x) { omnr::composeStrip(s, w, h, x); }, C_OMENS); break;
    case 6: f(echfix::demo(theme), [](scanr::S& s, int w, int h, const echr::EchoScene& x) { echr::composeStrip(s, w, h, x); }, C_ECHOES); break;
    case 7: f(atnfix::demo(theme, W, H), [](scanr::S& s, int w, int h, const atnr::AttuneScene& x) { atnr::composeStrip(s, w, h, x); }, C_ATTUNE); break;
    case 8: f(aspfix::demo(theme), [](scanr::S& s, int w, int h, const aspr::AspectScene& x) { aspr::composeStrip(s, w, h, x); }, C_ASPECT); break;
    case 9: f(detfix::demo(theme), [](scanr::S& s, int w, int h, const detr::DetailScene& x) { detr::composeStrip(s, w, h, x); }, C_DETAIL); break;
    default: f(flsfix::demo(theme), [](scanr::S& s, int w, int h, const flsr::FilesScene& x) { flsr::composeStrip(s, w, h, x); }, C_FILES); break;
    }
}

static void firstDiff(const Fb& a, const Fb& b, const char* what) {
    int n = 0, fx = -1, fy = -1, y0 = H, y1 = -1;
    for (int i = 0; i < W * H; ++i)
        if (a[i] != b[i]) { if (!n) { fx = i % W; fy = i / W; } ++n; if (i / W < y0) y0 = i / W; if (i / W > y1) y1 = i / W; }
    if (n) printf("    %s: %d px differ, first (%d,%d) v1 %04x v2 %04x, rows %d..%d\n", what, n, fx, fy, a[fy * W + fx], b[fy * W + fx], y0, y1);
}

static void builtin_matches_v14() {
    int n = 0, same = 0;
    for (const Golden& g : GOLDEN) {
        if (g.W != W) continue;
        pal::setTheme((uint8_t)g.theme);
        ++n;
        withScene(g.screen, (uint8_t)g.theme, [&](const auto& sc, auto compose, Classic cl) {
            const Fb v2 = frame(sc, compose, cl, &builtin, false);
            if (fnv(v2) == g.hash) { ++same; return; }
            const Fb v1 = frame(sc, compose, cl, nullptr, false);
            char what[64];
            snprintf(what, sizeof what, "theme %d %s", g.theme, classicName(cl));
            printf("    %s: v1 frame hash %s the golden\n", what, fnv(v1) == g.hash ? "matches" : "DOES NOT match");
            firstDiff(v1, v2, what);
        });
    }
    expect(n == pal::TH_COUNT * 11 && same == n, "builtin_matches_v14: " + std::to_string(same) + "/" + std::to_string(n) + " images hash to engine_pixels.inc");
}

static void chrome_states_match_v1() {
    int badge = -1;
    for (int t = 0; t < pal::TH_COUNT; ++t) if (pal::diamondBadge((uint8_t)t)) { badge = t; break; }
    const int themes[] = {pal::TH_UMBRAVOX, pal::TH_BAPH0MAU5, pal::TH_COSMICMUFFIN, badge};
    int cases = 0, same = 0;
    for (int theme : themes) {
        if (theme < 0) continue;
        pal::setTheme((uint8_t)theme);
        for (int screen : {0, 3}) {
            withScene(screen, (uint8_t)theme, [&](const auto& base, auto compose, Classic cl) {
                using Scene = std::decay_t<decltype(base)>;
                std::vector<std::pair<std::string, Scene>> v;
                auto add = [&](const char* name, auto mut) { Scene s = base; mut(s); v.push_back({name, s}); };
                add("gps acq", [](Scene& s) { s.gps = scanr::GnssFix{}; });
                add("gps stale", [](Scene& s) { s.gps.valid = true; s.gps.mode = 3; s.gps.ageMs = 60000; });
                add("gps 2D", [](Scene& s) { s.gps.valid = true; s.gps.mode = 2; s.gps.ageMs = 0; });
                add("gps 3D", [](Scene& s) { s.gps.valid = true; s.gps.mode = 3; s.gps.ageMs = 0; });
                add("batt no pmu", [](Scene& s) { s.pmuOk = false; });
                add("batt no cell", [](Scene& s) { s.pmuOk = true; s.hasCell = false; });
                add("batt 15", [](Scene& s) { s.pmuOk = true; s.hasCell = true; s.battPct = 15; s.charging = false; });
                add("batt 50 charging", [](Scene& s) { s.pmuOk = true; s.hasCell = true; s.battPct = 50; s.charging = true; });
                add("batt 100", [](Scene& s) { s.pmuOk = true; s.hasCell = true; s.battPct = 100; s.charging = false; });
                for (scanr::Rec r : {scanr::Rec::Off, scanr::Rec::On, scanr::Rec::NoCard, scanr::Rec::Saving, scanr::Rec::Incomplete})
                    add("rec", [r](Scene& s) { s.rec = r; });
                for (ui::PoiStatus p : {ui::PoiStatus::Ready, ui::PoiStatus::Saving, ui::PoiStatus::Saved, ui::PoiStatus::NoFix, ui::PoiStatus::NoCard, ui::PoiStatus::WriteError})
                    add("poi", [p](Scene& s) { s.poi = p; });
                for (ui::StorageState d : {ui::StorageState::Missing, ui::StorageState::Ready, ui::StorageState::Error})
                    add("sd", [d](Scene& s) { s.sd = d; });
                add("bridge off", [](Scene& s) { s.bridgeOn = false; });
                add("bridge on", [](Scene& s) { s.bridgeOn = true; });
                for (int nodes : {0, 12, 99999}) add("nodes", [nodes](Scene& s) { s.nodes = nodes; });
                for (auto& kv : v) {
                    ++cases;
                    const Fb a = frame(kv.second, compose, cl, nullptr, false), b = frame(kv.second, compose, cl, &builtin, false);
                    if (a == b) { ++same; continue; }
                    char what[96];
                    snprintf(what, sizeof what, "theme %d %s %s", theme, classicName(cl), kv.first.c_str());
                    firstDiff(a, b, what);
                }
            });
        }
    }
    expect(cases > 0 && same == cases, "chrome_states_match_v1: " + std::to_string(same) + "/" + std::to_string(cases) + " chrome states equal v1");
}

static scanr::AlertScene alert(uint8_t conf) {
    scanr::AlertScene a; a.active = true; a.threat = 2; a.conf = conf; a.age = 3000;
    snprintf(a.label, sizeof a.label, "DRONE"); snprintf(a.name, sizeof a.name, "AA:BB:CC:DD"); snprintf(a.why, sizeof a.why, "DRONEID");
    return a;
}

static Theme moved;   // the built-in with its header blocks moved down to the footer rows
static Theme bare;    // the built-in screens with their classic body only

static void alert_frame_is_v1() {
    pal::setTheme(pal::TH_UMBRAVOX);
    const auto compose = [](scanr::S& s, int w, int h, const scanr::ScanScene& x) { scanr::composeStrip(s, w, h, x); };
    for (uint8_t conf : {(uint8_t)ui::CONF_LOW, (uint8_t)ui::CONF_HIGH}) {
        scanr::ScanScene sc = scanfix::demo(pal::TH_UMBRAVOX);
        sc.alert = alert(conf);
        const bool v1Chrome = v2draw::v1ChromeFor(true, false);
        const Fb v1 = frame(sc, compose, C_SCAN, nullptr, false);
        const Fb b = frame(sc, compose, C_SCAN, &builtin, v1Chrome), m = frame(sc, compose, C_SCAN, &moved, v1Chrome);
        firstDiff(v1, m, "alert, moved header");
        expect(v1Chrome && v1 == b && v1 == m, std::string("alert_frame_is_v1: ") + (conf == ui::CONF_HIGH ? "HIGH" : "LOW") + " alert frame is v1's (built-in and moved header)");
        const Fb notFallback = frame(sc, compose, C_SCAN, &moved, false);
        expect(notFallback != v1, "alert_frame_is_v1: without the fallback the moved header would show (the test can fail)");
    }
}

static uieng::ChromeOverride ov;
static uieng::LayoutOverride lo;
static bool buildLayout() {   // as sim/test_engine_pixels.cpp: footer pieces moved up under the header, wordmark hidden
    std::string pieces = "\"wordmark\":\"hidden\"";
    const themelayout::Piece nav[5] = {themelayout::P_NAV_SCAN, themelayout::P_NAV_DOMAIN, themelayout::P_NAV_CODEX, themelayout::P_NAV_POI, themelayout::P_STOP};
    for (int i = 0; i < 5; i++) {
        uieng::Rect r = themelayout::defaultRect(themelayout::Board(0), nav[i]); r.y = 44;
        char rj[64]; snprintf(rj, sizeof rj, "[%d,%d,%d,%d]", r.x, r.y, r.w, r.h);
        pieces += std::string(",\"") + themelayout::PIECE_NAME[nav[i]] + "\":" + rj;
    }
    const std::string s = "{\"format\":1,\"waveshare\":{" + pieces + "}}";
    themelayout::Layout L; char why[96];
    const bool ok = themelayout::parse(s.data(), s.size(), L, why, sizeof why) && themelayout::resolve(L, themelayout::Board(0), ov, why, sizeof why);
    if (!ok) printf("    layout: %s\n", why);
    lo.board[0] = &ov; lo.board[1] = nullptr;
    return ok;
}

static void v1_layout_falls_back() {
    if (!buildLayout()) { expect(false, "v1_layout_falls_back: test layout resolves"); return; }
    bool all = true;
    for (int screen : {0, 1, 3}) {
        pal::setTheme(pal::TH_UMBRAVOX);
        uieng::activeLayout() = &lo;
        withScene(screen, pal::TH_UMBRAVOX, [&](const auto& sc, auto compose, Classic cl) {
            const bool v1Chrome = v2draw::v1ChromeFor(false, uieng::activeLayout() != nullptr);
            const Fb a = frame(sc, compose, cl, nullptr, false), b = frame(sc, compose, cl, &builtin, v1Chrome);
            firstDiff(a, b, classicName(cl));
            all &= v1Chrome && a == b;
        });
        uieng::activeLayout() = nullptr;
    }
    expect(all, "v1_layout_falls_back: with a v1 layout pack active the frame is v1's");
}

static void other_theme_hides_v1_chrome() {
    bool all = true;
    pal::setTheme(pal::TH_UMBRAVOX);
    for (int screen = 0; screen < 11; ++screen)
        withScene(screen, pal::TH_UMBRAVOX, [&](const auto& sc, auto compose, Classic cl) {
            const Fb b = frame(sc, compose, cl, &bare, false);
            int bad = 0;
            for (int y = 0; y < H; ++y) {
                if (y >= 44 && y < 274) continue;
                for (int x = 0; x < W; ++x) bad += b[(size_t)y * W + x] != pal::VOID;
            }
            if (bad) printf("    %s: %d non-void px outside the body\n", classicName(cl), bad);
            all &= bad == 0;
        });
    expect(all, "other_theme_hides_v1_chrome: rows 0..43 and 274..319 are void on every screen");
}

int main() {
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    if (!v2builtin::load(builtin, scratch.data(), scratch.size())) { printf("  FAIL builtin load\n"); return 1; }
    expect(builtin.classicBlock(builtin.screenFor(C_SCAN)) >= 0 && builtin.blocks[builtin.classicBlock(builtin.screenFor(C_SCAN))].r.h == 230,
           "builtin: scan's classic is the body band");
    moved = builtin;
    for (int i = 0; i < moved.nBlocks; ++i) if (moved.blocks[i].type != B_CLASSIC && moved.blocks[i].r.y < 44) moved.blocks[i].r.y = (int16_t)(moved.blocks[i].r.y + 276);
    bare = builtin;
    for (int i = 0; i < bare.nScreens; ++i) bare.screens[i].n = 1;
    builtin_matches_v14(); chrome_states_match_v1(); alert_frame_is_v1(); v1_layout_falls_back(); other_theme_hides_v1_chrome();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
