// Host test: the built-in 2.0 theme (every screen an engine screen drawn whole from its blocks, the header and footer
// from ui/v2/builtin/sets/bars.json) draws pixel-identical to v1.4 (the 480-wide entries of sim/engine_pixels.inc),
// across chrome states, and falls back to v1 chrome under an alert or a v1 layout pack (plan decisions 2-3). Frames are
// composed in 16-row strips as on the device: v2draw::compose, or in the fallback v1's composeStrip then v2draw::over.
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
#include "fontfix.h"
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
#include "../ui/v2/runner.h"
#include "../ui/v2/seance.h"
#include "v2_omens_files_fixture.h"
#include "v2_mesh_domain_fixture.h"
#include "v2_menu_detail_fixture.h"
#include "../ui/v2/loop.h"
#include "v2_settings_fixture.h"
#include "v2_min_fixture.h"
#include "artfix.h"
#include <cstdio>
#include <memory>
#include <set>
#include <map>
#include <type_traits>
#include <cstring>
#include <string>
#include <vector>
using namespace v2theme;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

struct Golden { int theme, screen, W; uint32_t hash; };
#include "engine_pixels.inc"

constexpr int W = 480, H = 320, STRIP = 16;
// engine_pixels.inc's screen order -> the engine screen each draws.
static const ScreenKind kOrder[11] = {C_SCAN, C_CODEX, C_DOMAIN, C_MENU, C_MESH, C_OMENS, C_ECHOES, C_ATTUNE, C_ASPECT, C_DETAIL, C_FILES};

using Fb = std::vector<uint16_t>;
static uint32_t fnv(const Fb& fb) {
    uint32_t h = 2166136261u;
    for (uint16_t v : fb) { h = (h ^ (v & 0xFF)) * 16777619u; h = (h ^ (v >> 8)) * 16777619u; }
    return h;
}

static Theme builtin;
static const v2draw::Assets kNoAssets = {};
static const v2draw::Ring kNoRing = {false, 0, 0, 0};

// One frame: v1 (t null), the theme screen for engine screen cl composed whole, or (v1Chrome) the scene's own composeStrip
// per strip with over()'s ring.
template <class Scene, class Compose>
static Fb frame(const Scene& sc, Compose compose, ScreenKind cl, const Theme* t, bool v1Chrome, const v2draw::Assets& assets = kNoAssets) {
    Fb fb((size_t)W * H, 0);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
    const scanr::ChromeState c = v2draw::chromeOf(sc);
    int screen = -1;
    if (t) {
        screen = t->screenFor(cl);
        const scanr::ScanScene* sp = nullptr;
        if constexpr (std::is_same_v<Scene, scanr::ScanScene>) sp = &sc;
        v2data::Ctx d0{&c, {sp}, nullptr};
        for (int i = 0; i < t->screens[screen].n; ++i) {   // as the runner: the screen's list's visible rows
            const Block& b = t->blocks[t->screens[screen].first + i];
            if (b.type == B_LIST) d0.listRows = b.r.h / b.rowH;
        }
        if constexpr (std::is_same_v<Scene, codr::CodexScene>) d0.sc.codex = &sc;
        if constexpr (std::is_same_v<Scene, echr::EchoScene>) d0.sc.echoes = &sc;
        if constexpr (std::is_same_v<Scene, omnr::OmenScene>) d0.sc.omens = &sc;
        if constexpr (std::is_same_v<Scene, flsr::FilesScene>) d0.sc.files = &sc;
        if constexpr (std::is_same_v<Scene, mshr::MeshScene>) d0.sc.mesh = &sc;
        if constexpr (std::is_same_v<Scene, domr::DomainScene>) d0.sc.domain = &sc;
        if constexpr (std::is_same_v<Scene, menr::MenuScene>) d0.sc.menu = &sc;
        if constexpr (std::is_same_v<Scene, detr::DetailScene>) d0.sc.detail = &sc;
        for (int i = 0; i < t->screens[screen].n; ++i) v2draw::stateOf(*t, screen, t->screens[screen].first + i, d0, st[i]);
    }
    const scanr::ScanScene* scan = nullptr;
    if constexpr (std::is_same_v<Scene, scanr::ScanScene>) scan = &sc;
    v2data::Ctx d{&c, {scan}, nullptr};
    if constexpr (std::is_same_v<Scene, codr::CodexScene>) d.sc.codex = &sc;
    if constexpr (std::is_same_v<Scene, echr::EchoScene>) d.sc.echoes = &sc;
    if constexpr (std::is_same_v<Scene, omnr::OmenScene>) d.sc.omens = &sc;
    if constexpr (std::is_same_v<Scene, flsr::FilesScene>) d.sc.files = &sc;
    if constexpr (std::is_same_v<Scene, mshr::MeshScene>) d.sc.mesh = &sc;
    if constexpr (std::is_same_v<Scene, domr::DomainScene>) d.sc.domain = &sc;
    if constexpr (std::is_same_v<Scene, menr::MenuScene>) d.sc.menu = &sc;
    if constexpr (std::is_same_v<Scene, detr::DetailScene>) d.sc.detail = &sc;
    // A theme screen is composed whole from its blocks; in the v1-chrome fallback the device draws today's whole screen
    // and only the ring over it (plan decision 3).
    const bool whole = t && !v1Chrome;
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(buf.data(), W, y, STRIP);
        if (whole) {
            v2draw::compose(s, *t, screen, st, d, assets, kNoRing);
        } else {
            compose(s, W, H, sc);
            if (t) v2draw::over(s, *t, screen, st, d, kNoAssets, kNoRing, v1Chrome);
        }
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}

// Calls f(scene, composeStrip, kind) with the fixture scene of engine screen `screen` (kOrder index).
template <class F> static void withScene(int screen, uint8_t theme, F f) {
    switch (screen) {
    case 0: f(scanfix::demo(theme), [](scanr::S& s, int w, int h, const scanr::ScanScene& x) { scanr::composeStrip(s, w, h, x); }, C_SCAN); break;
    case 1: f(codfix::demo(theme), [](scanr::S& s, int w, int h, const codr::CodexScene& x) { codr::composeStrip(s, w, h, x); }, C_CODEX); break;
    case 2: f(domfix::demo(theme, true), [](scanr::S& s, int w, int h, const domr::DomainScene& x) { domr::composeStrip(s, w, h, x); }, C_DOMAIN); break;
    case 3: f(menfix::demo(theme), [](scanr::S& s, int w, int h, const menr::MenuScene& x) { menr::composeStrip(s, w, h, x); }, C_MENU); break;
    case 4: f(mshfix::demo(theme), [](scanr::S& s, int w, int h, const mshr::MeshScene& x) { mshr::composeStrip(s, w, h, x); }, C_MESH); break;
    case 5: f(omnfix::demo(theme), [](scanr::S& s, int w, int h, const omnr::OmenScene& x) { omnr::composeStrip(s, w, h, x); }, C_OMENS); break;
    case 6: f(echfix::demo(theme), [](scanr::S& s, int w, int h, const echr::EchoScene& x) { echr::composeStrip(s, w, h, x); }, C_ECHOES); break;
    case 7: f(atnfix::demo(theme), [](scanr::S& s, int w, int h, const atnr::AttuneScene& x) { atnr::composeStrip(s, w, h, x); }, C_ATTUNE); break;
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

// MENU's one listed difference (plan decision 6, docs/v2/format.md): THEMES replaces the palette title in x 44..207,
// rows 0..43. Every other pixel of MENU, and every other screen, is v1.4's.
static bool inListed(int i) { const int x = i % W, y = i / W; return x >= 44 && x < 208 && y < 44; }
static int diffOutsideListed(const Fb& a, const Fb& b) { int n = 0; for (int i = 0; i < W * H; ++i) n += a[i] != b[i] && !inListed(i); return n; }

static void builtin_matches_v14() {
    int n = 0, same = 0;
    for (const Golden& g : GOLDEN) {
        if (g.W != W || g.screen == 3 || g.screen == 7 || g.screen == 8) continue;   // MENU: menu_listed_difference; ATTUNE, ASPECT: *_matches_v1 (decision 2)
        pal::setTheme((uint8_t)g.theme);
        ++n;
        withScene(g.screen, (uint8_t)g.theme, [&](const auto& sc, auto compose, ScreenKind cl) {
            const Fb v2 = frame(sc, compose, cl, &builtin, false);
            if (fnv(v2) == g.hash) { ++same; return; }
            const Fb v1 = frame(sc, compose, cl, nullptr, false);
            char what[64];
            snprintf(what, sizeof what, "theme %d %s", g.theme, kindName(cl));
            printf("    %s: v1 frame hash %s the golden\n", what, fnv(v1) == g.hash ? "matches" : "DOES NOT match");
            firstDiff(v1, v2, what);
        });
    }
    expect(n == pal::TH_COUNT * 8 && same == n, "builtin_matches_v14: " + std::to_string(same) + "/" + std::to_string(n) + " images hash to engine_pixels.inc");
}

// Stage 4b Task 6: the built-in Omens, drawn whole from its blocks, equals v1's composeStrip over the whole panel in
// every fixture state on every palette.
static Fb omensBlocksFrame(const omnr::OmenScene& sc, int offset) {
    Fb fb((size_t)W * H, 0);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
    const scanr::ChromeState c = v2draw::chromeOf(sc);
    const int screen = builtin.screenFor(C_OMENS);
    v2data::Ctx d{&c, {nullptr}, nullptr};
    d.sc.omens = &sc; d.omenOffset = offset;
    for (int i = 0; i < builtin.screens[screen].n; ++i) {
        const Block& b = builtin.blocks[builtin.screens[screen].first + i];
        if (b.type == B_LIST) d.listRows = b.r.h / b.rowH;
        if (b.type == B_PARA) { d.paraLines = b.para.lines; d.paraCols = v2draw::paraCols(b); }
    }
    for (int i = 0; i < builtin.screens[screen].n; ++i) v2draw::stateOf(builtin, screen, builtin.screens[screen].first + i, d, st[i]);
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(buf.data(), W, y, STRIP);
        v2draw::compose(s, builtin, screen, st, d, kNoAssets, kNoRing);
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
static void omens_matches_v1() {
    int n = 0, same = 0;
    for (int th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme((uint8_t)th);
        for (int k = 0; k < v2omf::O_N; ++k) {
            const v2omf::OmensState os = (v2omf::OmensState)k;
            const omnr::OmenScene sc = v2omf::omens(os, (uint8_t)th);
            Fb v1((size_t)W * H);
            std::vector<uint16_t> buf((size_t)W * STRIP);
            for (int y = 0; y < H; y += STRIP) { scanr::S s(buf.data(), W, y, STRIP); omnr::composeStrip(s, W, H, sc); memcpy(v1.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
            const Fb v2 = omensBlocksFrame(sc, v2omf::omensOffset(os));
            ++n;
            if (v1 == v2) { ++same; continue; }
            char what[64]; snprintf(what, sizeof what, "omens theme %d %s", th, v2omf::omensName(os));
            firstDiff(v1, v2, what);
        }
    }
    expect(n == pal::TH_COUNT * v2omf::O_N && same == n, "omens_matches_v1: " + std::to_string(same) + "/" + std::to_string(n) + " states x palettes equal composeStrip");
}

// Stage 4b Task 7: the built-in Files, drawn whole from its blocks, equals v1's composeStrip over the whole panel in
// every fixture state on every palette.
static Fb filesBlocksFrame(const flsr::FilesScene& sc) {
    Fb fb((size_t)W * H, 0);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
    const scanr::ChromeState c = v2draw::chromeOf(sc);
    const int screen = builtin.screenFor(C_FILES);
    v2data::Ctx d{&c, {nullptr}, nullptr};
    d.sc.files = &sc;
    for (int i = 0; i < builtin.screens[screen].n; ++i) {
        const Block& b = builtin.blocks[builtin.screens[screen].first + i];
        if (b.type == B_LIST) d.listRows = b.r.h / b.rowH;
        if (b.type == B_PARA) { d.paraLines = b.para.lines; d.paraCols = v2draw::paraCols(b); }
    }
    for (int i = 0; i < builtin.screens[screen].n; ++i) v2draw::stateOf(builtin, screen, builtin.screens[screen].first + i, d, st[i]);
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(buf.data(), W, y, STRIP);
        v2draw::compose(s, builtin, screen, st, d, kNoAssets, kNoRing);
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
static void files_matches_v1() {
    int n = 0, same = 0;
    for (int th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme((uint8_t)th);
        for (int k = 0; k < v2omf::F_N; ++k) {
            const v2omf::FilesState fs = (v2omf::FilesState)k;
            const flsr::FilesScene sc = v2omf::files(fs, (uint8_t)th);
            Fb v1((size_t)W * H);
            std::vector<uint16_t> buf((size_t)W * STRIP);
            for (int y = 0; y < H; y += STRIP) { scanr::S s(buf.data(), W, y, STRIP); flsr::composeStrip(s, W, H, sc); memcpy(v1.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
            const Fb v2 = filesBlocksFrame(sc);
            ++n;
            if (v1 == v2) { ++same; continue; }
            char what[64]; snprintf(what, sizeof what, "files theme %d %s", th, v2omf::filesName(fs));
            firstDiff(v1, v2, what);
        }
    }
    expect(n == pal::TH_COUNT * v2omf::F_N && same == n, "files_matches_v1: " + std::to_string(same) + "/" + std::to_string(n) + " states x palettes equal composeStrip");
}

// Stage 5 Task 6: the built-in Mesh, drawn whole from its blocks, equals v1's composeStrip over the whole panel in every
// fixture page state on every palette.
static Fb meshBlocksFrame(const mshr::MeshScene& sc) {
    Fb fb((size_t)W * H, 0);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
    const scanr::ChromeState c = v2draw::chromeOf(sc);
    const int screen = builtin.screenFor(C_MESH);
    mshr::PageText pt; mshr::pageText(sc, pt);
    v2data::Ctx d{&c, {nullptr}, nullptr};
    d.sc.mesh = &sc; d.mpage = &pt;
    for (int i = 0; i < builtin.screens[screen].n; ++i) v2draw::stateOf(builtin, screen, builtin.screens[screen].first + i, d, st[i]);
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(buf.data(), W, y, STRIP);
        v2draw::compose(s, builtin, screen, st, d, kNoAssets, kNoRing);
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
static void mesh_matches_v1() {
    int n = 0, same = 0;
    expect(builtin.screens[builtin.screenFor(C_MESH)].engine == C_MESH, "mesh_matches_v1: Mesh is an engine screen");
    for (int th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme((uint8_t)th);
        for (int k = 0; k < v2md::MS_N; ++k) {
            const v2md::MeshState ms = (v2md::MeshState)k;
            const mshr::MeshScene sc = v2md::mesh(ms, (uint8_t)th);
            Fb v1((size_t)W * H);
            std::vector<uint16_t> buf((size_t)W * STRIP);
            for (int y = 0; y < H; y += STRIP) { scanr::S s(buf.data(), W, y, STRIP); mshr::composeStrip(s, W, H, sc); memcpy(v1.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
            const Fb v2 = meshBlocksFrame(sc);
            ++n;
            if (v1 == v2) { ++same; continue; }
            char what[64]; snprintf(what, sizeof what, "mesh theme %d %s", th, v2md::meshName(ms));
            firstDiff(v1, v2, what);
        }
    }
    expect(n == pal::TH_COUNT * v2md::MS_N && same == n, "mesh_matches_v1: " + std::to_string(same) + "/" + std::to_string(n) + " states x palettes equal composeStrip");
}

// Stage 5 Task 7: the built-in Domain, drawn whole from its blocks, equals v1's composeStrip over the whole panel in every
// fixture state (no fix, a fix with 0, 1 and 3 rows, each range) on every palette.
static Fb domainBlocksFrame(const domr::DomainScene& sc) {
    Fb fb((size_t)W * H, 0);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
    const scanr::ChromeState c = v2draw::chromeOf(sc);
    const int screen = builtin.screenFor(C_DOMAIN);
    v2data::Ctx d{&c, {nullptr}, nullptr};
    d.sc.domain = &sc;
    for (int i = 0; i < builtin.screens[screen].n; ++i) v2draw::stateOf(builtin, screen, builtin.screens[screen].first + i, d, st[i]);
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(buf.data(), W, y, STRIP);
        v2draw::compose(s, builtin, screen, st, d, kNoAssets, kNoRing);
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
static void domain_matches_v1() {
    int n = 0, same = 0;
    expect(builtin.screens[builtin.screenFor(C_DOMAIN)].engine == C_DOMAIN, "domain_matches_v1: Domain is an engine screen");
    for (int th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme((uint8_t)th);
        for (int k = 0; k < v2md::DS_N; ++k) {
            const v2md::DomainState ds = (v2md::DomainState)k;
            const domr::DomainScene sc = v2md::domain(ds, (uint8_t)th);
            Fb v1((size_t)W * H);
            std::vector<uint16_t> buf((size_t)W * STRIP);
            for (int y = 0; y < H; y += STRIP) { scanr::S s(buf.data(), W, y, STRIP); domr::composeStrip(s, W, H, sc); memcpy(v1.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
            const Fb v2 = domainBlocksFrame(sc);
            ++n;
            if (v1 == v2) { ++same; continue; }
            char what[64]; snprintf(what, sizeof what, "domain theme %d %s", th, v2md::domainName(ds));
            firstDiff(v1, v2, what);
        }
    }
    expect(n == pal::TH_COUNT * v2md::DS_N && same == n, "domain_matches_v1: " + std::to_string(same) + "/" + std::to_string(n) + " states x palettes equal composeStrip");
}

// Stage 4b Task 8: a mode flip repaints only the blocks the flip turns on or off (the speed gate holds it to v1's body
// band). Driven through the board's loop: after every frame the panel mirror (the PSRAM frame, built from regions and
// strips) equals the whole-panel draw of that state.
struct FlipFeed {
    v2run::Runner* r;
    std::vector<omnr::OmenScene> om; std::vector<flsr::FilesScene> fl; std::vector<int> off;
    v2loop::Mirror* mirror = nullptr;
    scanr::ChromeState chrome;
    int i = 0, bad = 0, checked = 0, last = 0;
    v2esc::Detector esc;
    bool files() const { return !fl.empty(); }
    size_t n() const { return files() ? fl.size() : om.size(); }
    bool present(v2run::Runner& run) {
        if (i > 0 && i != last && mirror->valid) {
            last = i;   // the previous state's frame has finished
            const Fb want = files() ? filesBlocksFrame(fl[i - 1]) : omensBlocksFrame(om[i - 1], off[i - 1]);
            ++checked;
            if (memcmp(want.data(), mirror->px.data(), want.size() * 2) != 0) ++bad;
        }
        if ((size_t)i >= n()) return false;
        chrome = files() ? v2draw::chromeOf(fl[i]) : v2draw::chromeOf(om[i]);
        ++i;
        run.present(ctx(), 5000, false, -1, -1, false, esc, 0);
        return true;
    }
    v2data::Ctx ctx() {
        const size_t k = (size_t)(i ? i - 1 : 0);
        v2data::Ctx d{&chrome, {}, nullptr};
        if (files()) d.sc.files = &fl[k]; else { d.sc.omens = &om[k]; d.omenOffset = off[k]; }
        return d;
    }
};
static void mode_flip_pixels() {
    int bad = 0, checked = 0;
    for (int th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme((uint8_t)th);
        {
            FlipFeed f; v2loop::Mirror m; f.mirror = &m;
            const v2omf::OmensState seq[] = {v2omf::O_LIST3, v2omf::O_DETAIL_P1, v2omf::O_DETAIL_P2, v2omf::O_DETAIL_P1, v2omf::O_LIST3, v2omf::O_DETAIL_ONE, v2omf::O_TOTAL9, v2omf::O_LIST3};
            for (auto st : seq) { f.om.push_back(v2omf::omens(st, (uint8_t)th)); f.off.push_back(v2omf::omensOffset(st)); }
            std::unique_ptr<v2run::Runner> r(new v2run::Runner()); f.r = r.get();
            r->begin(&builtin, &builtin); r->go(builtin.screenFor(C_OMENS));
            v2loop::run(*r, f, 400, 4, &m);
            bad += f.bad; checked += f.checked;
        }
        {
            FlipFeed f; v2loop::Mirror m; f.mirror = &m;
            const v2omf::FilesState seq[] = {v2omf::F_LIST3, v2omf::F_CONFIRM64, v2omf::F_LIST3, v2omf::F_ACTIVE_SEL, v2omf::F_CONFIRM64, v2omf::F_NO_SEL};
            for (auto st : seq) f.fl.push_back(v2omf::files(st, (uint8_t)th));
            std::unique_ptr<v2run::Runner> r(new v2run::Runner()); f.r = r.get();
            r->begin(&builtin, &builtin); r->go(builtin.screenFor(C_FILES));
            v2loop::run(*r, f, 400, 4, &m);
            bad += f.bad; checked += f.checked;
        }
    }
    expect(bad == 0 && checked == pal::TH_COUNT * 14, "mode_flip_pixels: " + std::to_string(checked) + " frames across detail/confirm flips, " + std::to_string(bad) + " differ from the whole-panel draw");
}

// Stage 6a Task 6: the built-in Menu, drawn whole from its blocks, equals v1's composeStrip over the whole panel in both
// label sets (brand, plain) on every palette, but for the one listed difference (THEMES in x 44..207, rows 0..43).
static Fb menuBlocksFrame(const menr::MenuScene& sc) {
    Fb fb((size_t)W * H, 0);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
    const scanr::ChromeState c = v2draw::chromeOf(sc);
    const int screen = builtin.screenFor(C_MENU);
    v2data::Ctx d{&c, {nullptr}, nullptr};
    d.sc.menu = &sc;
    for (int i = 0; i < builtin.screens[screen].n; ++i) v2draw::stateOf(builtin, screen, builtin.screens[screen].first + i, d, st[i]);
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(buf.data(), W, y, STRIP);
        v2draw::compose(s, builtin, screen, st, d, kNoAssets, kNoRing);
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
static Fb menuV1Frame(const menr::MenuScene& sc) {
    Fb v1((size_t)W * H);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    for (int y = 0; y < H; y += STRIP) { scanr::S s(buf.data(), W, y, STRIP); menr::composeStrip(s, W, H, sc); memcpy(v1.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
    return v1;
}
static void menu_matches_v1() {
    int n = 0, same = 0, inside = 0;
    const int scr = builtin.screenFor(C_MENU);
    expect(builtin.screens[scr].engine == C_MENU, "menu_matches_v1: Menu is an engine screen");
    for (int th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme((uint8_t)th);
        for (int plain = 0; plain < 2; ++plain) {
            const menr::MenuScene sc = menfix::demo((uint8_t)th, plain != 0);
            const Fb v1 = menuV1Frame(sc), v2 = menuBlocksFrame(sc);
            ++n;
            int in = 0; for (int i = 0; i < W * H; ++i) in += v1[i] != v2[i] && inListed(i);
            inside += in > 0;
            if (diffOutsideListed(v1, v2) == 0) { ++same; continue; }
            char what[64]; snprintf(what, sizeof what, "menu theme %d %s", th, plain ? "plain" : "brand");
            firstDiff(v1, v2, what);
        }
    }
    expect(n == pal::TH_COUNT * 2 && same == n && inside == n, "menu_matches_v1: " + std::to_string(same) + "/" + std::to_string(n) + " label sets x palettes equal composeStrip but for THEMES");
    int taps = 0, bodyTaps = 0;
    for (int i = 0; i < builtin.screens[scr].n; ++i) {
        const Block& b = builtin.blocks[builtin.screens[scr].first + i];
        if (b.tap.kind) { ++taps; bodyTaps += b.r.y >= 44 && b.r.y < 274; }
    }
    expect(bodyTaps == 6 && taps <= v2lim::MAX_TAPS, "menu_matches_v1: six tile taps in the body, taps within MAX_TAPS (" + std::to_string(taps) + ")");
    // Each v1 tile hit (the six cells follow the chrome hits) is re-made by exactly one go: block with v1's rect and Nav target.
    const uieng::HitList v1h = uieng::menuHits(W, H);
    int tilesOk = 0;
    for (int i = 0; i < 6; ++i) {
        const uieng::Hit& want = v1h.items[v1h.count - 6 + i];
        int found = 0, match = 0;
        for (int k = 0; k < builtin.screens[scr].n; ++k) {
            const Block& b = builtin.blocks[builtin.screens[scr].first + k];
            if (b.tap.kind != v2nav::ACT_GO || b.r.x != want.rect.x || b.r.y != want.rect.y || b.r.w != want.rect.w || b.r.h != want.rect.h) continue;
            ++found;
            const int to = b.tap.arg < builtin.nScreens ? builtin.wraps(b.tap.arg) : -1;
            match += want.action == uieng::Action::Nav && to == want.payload;
        }
        tilesOk += found == 1 && match == 1;
    }
    expect(tilesOk == 6, "menu_matches_v1: each of the six v1 tile hits is one go: block with v1's rect and Nav target (" + std::to_string(tilesOk) + "/6)");
    // THEMES has no v1 hit: one go:themes block over the listed difference's rect (x 44..207, rows 0..43).
    int themes = 0;
    for (int k = 0; k < builtin.screens[scr].n; ++k) {
        const Block& b = builtin.blocks[builtin.screens[scr].first + k];
        if (b.tap.kind == v2nav::ACT_GO && b.tap.arg < builtin.nScreens && !strcmp(builtin.screens[b.tap.arg].id, "themes") && b.r.x == 44 && b.r.y == 0 && b.r.w == 164 && b.r.h == 44) ++themes;
    }
    expect(themes == 1, "menu_matches_v1: THEMES is one go:themes block over x 44..207, rows 0..43 (" + std::to_string(themes) + ")");
}

// Review Focus 3: LABELS flipped on Aspect, then back to Menu: the other label set shows on the first frame, with no
// pixels left from the old words. Through the board's loop, the mirror equals the whole-panel draw after every frame.
struct MenuFlipFeed {
    std::vector<menr::MenuScene> sc;
    v2loop::Mirror* mirror = nullptr;
    scanr::ChromeState chrome;
    int i = 0, bad = 0, checked = 0, last = 0;
    v2esc::Detector esc;
    bool present(v2run::Runner& run) {
        if (i > 0 && i != last && mirror->valid) {
            last = i;
            const Fb want = menuBlocksFrame(sc[i - 1]);
            ++checked;
            if (memcmp(want.data(), mirror->px.data(), want.size() * 2) != 0) ++bad;
        }
        if ((size_t)i >= sc.size()) return false;
        chrome = v2draw::chromeOf(sc[i]);
        ++i;
        run.present(ctx(), 5000, false, -1, -1, false, esc, 0);
        return true;
    }
    v2data::Ctx ctx() {
        v2data::Ctx d{&chrome, {}, nullptr};
        d.sc.menu = &sc[(size_t)(i ? i - 1 : 0)];
        return d;
    }
};
static void menu_label_flip() {
    int bad = 0, checked = 0;
    for (int th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme((uint8_t)th);
        MenuFlipFeed f; v2loop::Mirror m; f.mirror = &m;
        for (int plain : {0, 1, 0, 1, 1, 0}) f.sc.push_back(menfix::demo((uint8_t)th, plain != 0));
        std::unique_ptr<v2run::Runner> r(new v2run::Runner());
        r->begin(&builtin, &builtin); r->go(builtin.screenFor(C_MENU));
        v2loop::run(*r, f, 400, 4, &m);
        bad += f.bad; checked += f.checked;
    }
    expect(bad == 0 && checked == pal::TH_COUNT * 6, "menu_label_flip: " + std::to_string(checked) + " frames across label flips, " + std::to_string(bad) + " differ from the whole-panel draw");
}

// Stage 6a Task 7: the built-in Detail, drawn whole from its blocks, equals v1's composeStrip over the whole panel in every
// Detail fixture state (pages, GONE, open auth, threats, history, clients, the longest strings) on every palette.
static Fb detailBlocksFrame(const detr::DetailScene& sc) {
    Fb fb((size_t)W * H, 0);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
    const scanr::ChromeState c = v2draw::chromeOf(sc);
    const int screen = builtin.screenFor(C_DETAIL);
    v2data::Ctx d{&c, {nullptr}, nullptr};
    d.sc.detail = &sc;
    for (int i = 0; i < builtin.screens[screen].n; ++i) v2draw::stateOf(builtin, screen, builtin.screens[screen].first + i, d, st[i]);
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(buf.data(), W, y, STRIP);
        v2draw::compose(s, builtin, screen, st, d, kNoAssets, kNoRing);
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
static void detail_matches_v1() {
    int n = 0, same = 0;
    const int scr = builtin.screenFor(C_DETAIL);
    expect(builtin.screens[scr].engine == C_DETAIL, "detail_matches_v1: Detail is an engine screen");
    for (int th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme((uint8_t)th);
        for (int k = 0; k < v2mdx::DT_N; ++k) {
            const v2mdx::DetailState ds = (v2mdx::DetailState)k;
            const detr::DetailScene sc = v2mdx::detail(ds, (uint8_t)th);
            Fb v1((size_t)W * H);
            std::vector<uint16_t> buf((size_t)W * STRIP);
            for (int y = 0; y < H; y += STRIP) { scanr::S s(buf.data(), W, y, STRIP); detr::composeStrip(s, W, H, sc); memcpy(v1.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
            const Fb v2 = detailBlocksFrame(sc);
            ++n;
            if (v1 == v2) { ++same; continue; }
            char what[64]; snprintf(what, sizeof what, "detail theme %d %s", th, v2mdx::detailName(ds));
            firstDiff(v1, v2, what);
        }
    }
    expect(n == pal::TH_COUNT * v2mdx::DT_N && same == n, "detail_matches_v1: " + std::to_string(same) + "/" + std::to_string(n) + " states x palettes equal composeStrip");
    int taps = 0, detailTaps = 0, backs = 0;
    for (int i = 0; i < builtin.screens[scr].n; ++i) {
        const Block& b = builtin.blocks[builtin.screens[scr].first + i];
        if (!b.tap.kind) continue;
        ++taps;
        detailTaps += b.tap.kind == v2nav::ACT_DETAIL;
        backs += b.tap.kind == v2nav::ACT_BACK;
    }
    expect(backs == 1 && detailTaps == 3 && taps <= v2lim::MAX_TAPS, "detail_matches_v1: BACK, MORE, prev, next once each, taps within MAX_TAPS (" + std::to_string(taps) + ")");
    // Each tap once by name, with v1's rect where v1 has the hit (detailHits with the clients page: back, detail-page, client-prev, client-next).
    const uieng::HitList v1h = uieng::detailHits(W, H, true);
    struct Want { const char* slot; uint8_t kind; const char* act; };
    const Want ws[4] = {{"back", v2nav::ACT_BACK, nullptr}, {"detail-page", v2nav::ACT_DETAIL, "detail:more"}, {"client-prev", v2nav::ACT_DETAIL, "client:prev"}, {"client-next", v2nav::ACT_DETAIL, "client:next"}};
    int tapsOk = 0;
    for (const Want& w : ws) {
        const uieng::Hit* want = nullptr;
        for (int i = 0; i < v1h.count; ++i) if (!strcmp(v1h.items[i].slot, w.slot)) want = &v1h.items[i];
        int found = 0, rectOk = 0;
        for (int k = 0; k < builtin.screens[scr].n; ++k) {
            const Block& b = builtin.blocks[builtin.screens[scr].first + k];
            if (b.tap.kind != w.kind || (w.act && strcmp(v2nav::actionName(b.tap.kind, b.tap.arg), w.act))) continue;
            ++found;
            rectOk += want && b.r.x == want->rect.x && b.r.y == want->rect.y && b.r.w == want->rect.w && b.r.h == want->rect.h;
        }
        tapsOk += found == 1 && rectOk == 1;
    }
    expect(tapsOk == 4, "detail_matches_v1: BACK, detail:more, client:prev, client:next once each with v1's rects (" + std::to_string(tapsOk) + "/4)");
}

// Stage 6b Task 6: the built-in Attune, drawn whole from its blocks, equals v1's composeStrip with controls set (the live half
// the device draws) over the whole panel in every Attune fixture state on every palette.
static Fb attuneBlocksFrame(const atnr::AttuneScene& sc) {
    Fb fb((size_t)W * H, 0);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
    const scanr::ChromeState c = v2draw::chromeOf(sc);
    const int screen = builtin.screenFor(C_ATTUNE);
    settingsctl::Text tx; settingsctl::text(sc.control, tx);
    v2data::Ctx d{&c, {nullptr}, nullptr};
    d.sc.attune = &sc; d.stext = &tx;
    for (int i = 0; i < builtin.screens[screen].n; ++i) v2draw::stateOf(builtin, screen, builtin.screens[screen].first + i, d, st[i]);
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(buf.data(), W, y, STRIP);
        v2draw::compose(s, builtin, screen, st, d, kNoAssets, kNoRing);
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
static void attune_matches_v1() {
    int n = 0, same = 0;
    const int scr = builtin.screenFor(C_ATTUNE);
    expect(builtin.screens[scr].engine == C_ATTUNE, "attune_matches_v1: Attune is an engine screen");
    for (int th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme((uint8_t)th);
        for (const auto& stt : v2sf::states()) {
            const atnr::AttuneScene sc = v2sf::scene(stt.d, (uint8_t)th);
            Fb v1((size_t)W * H);
            std::vector<uint16_t> buf((size_t)W * STRIP);
            for (int y = 0; y < H; y += STRIP) { scanr::S s(buf.data(), W, y, STRIP); atnr::composeStrip(s, W, H, sc); memcpy(v1.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
            const Fb v2 = attuneBlocksFrame(sc);
            ++n;
            if (v1 == v2) { ++same; continue; }
            char what[96]; snprintf(what, sizeof what, "attune theme %d %s", th, stt.name.c_str());
            firstDiff(v1, v2, what);
        }
    }
    expect(n == pal::TH_COUNT * (int)v2sf::states().size() && same == n, "attune_matches_v1: " + std::to_string(same) + "/" + std::to_string(n) + " states x palettes equal composeStrip (controls)");
    printf("    attune screen: %d blocks; theme: %d blocks\n", builtin.screens[scr].n, builtin.nBlocks);
}

// Stage 6b Task 12: the built-in Aspect, drawn whole from its blocks, equals v1's composeStrip with controls set (the live half
// the device draws) over the whole panel in every Aspect fixture state on every palette.
static Fb aspectBlocksFrame(const aspr::AspectScene& sc) {
    Fb fb((size_t)W * H, 0);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
    const scanr::ChromeState c = v2draw::chromeOf(sc);
    const int screen = builtin.screenFor(C_ASPECT);
    aspr::ControlText tx; aspr::controlText(sc, tx);
    v2data::Ctx d{&c, {nullptr}, nullptr};
    d.sc.aspect = &sc; d.atext = &tx;
    for (int i = 0; i < builtin.screens[screen].n; ++i) v2draw::stateOf(builtin, screen, builtin.screens[screen].first + i, d, st[i]);
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(buf.data(), W, y, STRIP);
        v2draw::compose(s, builtin, screen, st, d, kNoAssets, kNoRing);
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
static Fb aspectV1Frame(const aspr::AspectScene& sc) {
    Fb v1((size_t)W * H);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    for (int y = 0; y < H; y += STRIP) { scanr::S s(buf.data(), W, y, STRIP); aspr::composeStrip(s, W, H, sc); memcpy(v1.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
    return v1;
}
static void aspect_matches_v1() {
    int n = 0, same = 0;
    const int scr = builtin.screenFor(C_ASPECT);
    expect(builtin.screens[scr].engine == C_ASPECT, "aspect_matches_v1: Aspect is an engine screen");
    for (int th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme((uint8_t)th);
        for (const auto& stt : v2sf::aspectStates()) {
            aspr::AspectScene sc = stt.sc; sc.theme = (uint8_t)th;
            const Fb v1 = aspectV1Frame(sc), v2 = aspectBlocksFrame(sc);
            ++n;
            if (v1 == v2) { ++same; continue; }
            char what[96]; snprintf(what, sizeof what, "aspect theme %d %s", th, stt.name.c_str());
            firstDiff(v1, v2, what);
        }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    expect(n == pal::TH_COUNT * (int)v2sf::aspectStates().size() && same == n, "aspect_matches_v1: " + std::to_string(same) + "/" + std::to_string(n) + " states x palettes equal composeStrip (controls)");
    printf("    aspect screen: %d blocks; theme: %d blocks; sizeof(Theme) %zu\n", builtin.screens[scr].n, builtin.nBlocks, sizeof(Theme));
}

// Review Focus 1: a THEME step across COSMICMUFFIN in the Aspect THEME editor flips alertLive while the editor is open; after
// DONE the ALERT STYLE card's ink, underline and tap follow on the first frame, in the new palette (and back again). Through
// the board's loop: after every frame the mirror equals v1's whole-panel draw of that scene, and the card 2 tap is listed
// exactly when alertLive is.
struct AlertFlipFeed {
    struct Step { aspr::AspectScene sc; uint8_t palette; };
    std::vector<Step> steps;
    v2loop::Mirror* mirror = nullptr;
    scanr::ChromeState chrome;
    int i = 0, last = 0, bad = 0, checked = 0, tapBad = 0;
    v2esc::Detector esc;
    bool present(v2run::Runner& run) {
        if (i > 0 && i != last && mirror->valid) {
            last = i;
            const Step& p = steps[(size_t)i - 1];
            const Fb want = aspectV1Frame(p.sc);
            ++checked;
            if (memcmp(want.data(), mirror->px.data(), want.size() * 2) != 0) { ++bad; firstDiff(want, mirror->px, ("aspect_alert_live_flip step " + std::to_string(i - 1)).c_str()); }
            if (p.sc.control.editor < 0) {   // the cards: is ALERT STYLE (slot 2, payload 20) a listed tap?
                uieng::HitList h; run.hits(h, false);
                bool card2 = false;
                for (int k = 0; k < h.count; ++k) {   // body taps only: a bar's go/menu tap would move the runner
                    uieng::Hit o{};
                    if (h.items[k].rect.y >= 44 && h.items[k].rect.y < 274 && !strcmp(h.items[k].slot, "v2") && run.tapHit(h.items[k].payload, ctx(), o) && o.payload == 20 && !strcmp(o.slot, "control-2")) card2 = true;
                }
                if (card2 != p.sc.alertLive) ++tapBad;
            }
        }
        if ((size_t)i >= steps.size()) return false;
        pal::setTheme(steps[(size_t)i].palette);
        chrome = v2draw::chromeOf(steps[(size_t)i].sc);
        ++i;
        run.present(ctx(), 5000 + 20 * (uint32_t)i, false, -1, -1, false, esc, 0);
        return true;
    }
    v2data::Ctx ctx() {
        v2data::Ctx d{&chrome, {}, nullptr};
        d.sc.aspect = &steps[(size_t)(i ? i - 1 : 0)].sc;
        return d;
    }
};
static void aspect_alert_live_flip() {
    auto step = [](int editor, bool live, uint8_t th) {
        aspr::AspectScene s = v2sf::aspectBase(2, editor, live);
        s.theme = th; s.themeName = th == pal::TH_COSMICMUFFIN ? "COSMICMUFFIN" : "UMBRAVOX";
        return AlertFlipFeed::Step{s, th};
    };
    AlertFlipFeed f; v2loop::Mirror m; f.mirror = &m;
    f.steps = {step(-1, false, pal::TH_UMBRAVOX), step(8, false, pal::TH_UMBRAVOX), step(8, true, pal::TH_COSMICMUFFIN),
               step(-1, true, pal::TH_COSMICMUFFIN),                                   // DONE: the card is live on the first frame
               step(8, true, pal::TH_COSMICMUFFIN), step(8, false, pal::TH_UMBRAVOX), step(-1, false, pal::TH_UMBRAVOX)};
    std::unique_ptr<v2run::Runner> r(new v2run::Runner());
    r->begin(&builtin, &builtin); r->go(builtin.screenFor(C_ASPECT));
    v2loop::run(*r, f, 400, 4, &m);
    pal::setTheme(pal::TH_UMBRAVOX);
    expect(f.checked == (int)f.steps.size() && f.bad == 0 && f.tapBad == 0,
           "aspect_alert_live_flip: " + std::to_string(f.checked) + " frames across the THEME step and DONE, " + std::to_string(f.bad) +
           " differ from v1's whole panel, " + std::to_string(f.tapBad) + " with ALERT STYLE's tap not following alertLive");
}

static void menu_listed_difference() {
    int n = 0, ok = 0, inside = 0;
    for (const Golden& g : GOLDEN) {
        if (g.W != W || g.screen != 3) continue;
        pal::setTheme((uint8_t)g.theme);
        ++n;
        withScene(3, (uint8_t)g.theme, [&](const auto& sc, auto compose, ScreenKind cl) {
            const Fb v1 = frame(sc, compose, cl, nullptr, false), v2 = frame(sc, compose, cl, &builtin, false);
            const int out = diffOutsideListed(v1, v2);
            int in = 0; for (int i = 0; i < W * H; ++i) in += v1[i] != v2[i] && inListed(i);
            if (out) printf("    theme %d MENU: %d px differ outside x 44..207, rows 0..43\n", g.theme, out);
            ok += out == 0 && fnv(v1) == g.hash;
            inside += in > 0;
        });
    }
    expect(n == pal::TH_COUNT && ok == n && inside == n,
           "menu_listed_difference: " + std::to_string(ok) + "/" + std::to_string(n) + " MENU frames differ from v1.4 only in the THEMES cell (and do differ there)");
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
            withScene(screen, (uint8_t)theme, [&](const auto& base, auto compose, ScreenKind cl) {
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
                    if (cl == C_MENU ? diffOutsideListed(a, b) == 0 : a == b) { ++same; continue; }
                    char what[96];
                    snprintf(what, sizeof what, "theme %d %s %s", theme, kindName(cl), kv.first.c_str());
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

static const auto kScanComposeV1 = [](scanr::S& s, int w, int h, const scanr::ScanScene& x) { scanr::composeStrip(s, w, h, x); };

// alerts-v2 Task 5: the built-in Scan draws its alerts from its alert blocks (no v1-chrome fallback), and the frame is
// v1's takeover frame at LOW, MED and HIGH, at several ages, in every palette. A theme with no alert block on its Scan
// keeps the fallback (spec loader rule 3): its alert frame is v1's through over().
static Theme noAlert;   // the minimal set: a Scan with no alert block
static std::vector<char> noAlertScratch(v2lim::MAX_SCREEN_FILE);
// The named exception (alerts-v2 Task 5, for the owner to rule): v1's card on the built-in Waveshare is drawn unclipped
// (drawAlertCard keeps today's bytes), so the ward's opening burst (palette UMBRAVOX, LOW and MED, ages 0..5 ms) lights
// these pixels just outside the hero (rows 49..51 above it, 268..271 below it, columns 275..313). The alert block draws
// clipped to its rect, so there the blocks leave the screen's void. Every other pixel, palette, level and age is equal.
constexpr int kWardStrayAges = 6;
struct StrayPx { int16_t age, x, y; };
static const StrayPx kWardStray[] = {
    {0, 294, 49}, {0, 285, 50}, {0, 294, 50}, {0, 303, 50}, {0, 275, 51}, {0, 294, 51}, {0, 313, 51},
    {0, 275, 269}, {0, 313, 269}, {0, 285, 270}, {0, 303, 270}, {0, 294, 271},
    {1, 294, 50}, {1, 285, 51}, {1, 294, 51}, {1, 303, 51}, {1, 275, 268}, {1, 313, 268}, {1, 285, 269}, {1, 303, 269}, {1, 294, 270},
    {2, 294, 51}, {2, 285, 268}, {2, 303, 268}, {2, 294, 269},
    {3, 294, 51}, {3, 285, 268}, {3, 303, 268}, {3, 294, 269},
    {4, 294, 268}, {5, 294, 268},
};
// The two frames differ in exactly age's listed pixels, each outside the hero, with the screen's void in the blocks' frame.
static bool onlyWardStray(const Fb& v1, const Fb& b, int age) {
    const uieng::Rect hero = uieng::scan(W, H).hero;
    int listed = 0;
    for (const StrayPx& p : kWardStray) {
        if (p.age != age) continue;
        ++listed;
        const size_t i = (size_t)p.y * W + p.x;
        const bool inHero = p.x >= hero.x && p.x < hero.x + hero.w && p.y >= hero.y && p.y < hero.y + hero.h;
        if (inHero || v1[i] == b[i] || b[i] != pal::VOID) return false;
    }
    int diff = 0;
    for (size_t i = 0; i < v1.size(); ++i) diff += v1[i] != b[i];
    return listed > 0 && diff == listed;
}

static void alert_frame_from_blocks() {
    const int scan = builtin.screenFor(C_SCAN);
    const bool blocks = v2theme::screenHasAlert(builtin, scan);
    expect(blocks && !v2draw::v1ChromeFor(true, blocks, false) && v2draw::v1ChromeFor(true, blocks, true),
           "alert_frame_from_blocks: the built-in Scan has an alert block, so an alert is no fallback (a v1 layout still is)");
    int n = 0, same = 0, stray = 0, strayBad = 0;
    for (int th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme((uint8_t)th);
        for (uint8_t conf : {(uint8_t)ui::CONF_LOW, (uint8_t)ui::CONF_MED, (uint8_t)ui::CONF_HIGH})
            for (int age : {0, 1, 2, 3, 4, 5, 6, 60, 150, 400, 900, 3000}) {
                scanr::ScanScene sc = scanfix::demo((uint8_t)th);
                sc.alert = alert(conf); sc.alert.age = (uint16_t)age;
                const Fb v1 = frame(sc, kScanComposeV1, C_SCAN, nullptr, false), b = frame(sc, kScanComposeV1, C_SCAN, &builtin, false);
                ++n;
                if (v1 == b) { ++same; continue; }
                if (th == pal::TH_UMBRAVOX && conf != ui::CONF_HIGH && age < kWardStrayAges) {   // the named exception below
                    ++stray;
                    strayBad += !onlyWardStray(v1, b, age);
                    continue;
                }
                printf("  palette %d conf %d age %d:", th, conf, age); firstDiff(v1, b, "alert from blocks");
            }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    expect(n == pal::TH_COUNT * 36 && same + stray == n && stray == 2 * kWardStrayAges && strayBad == 0,
           "alert_frame_from_blocks: " + std::to_string(same) + "/" + std::to_string(n) + " built-in alert frames (LOW/MED/HIGH x ages 0..3000 x palettes) from blocks equal v1's frame; " +
           std::to_string(stray) + " (UMBRAVOX's ward, LOW/MED, ages 0..5) differ only in v1's opening-frame stray pixels outside the hero (" +
           std::to_string(strayBad) + " differ elsewhere)");
    // The fallback: a Scan with no alert block.
    v2min::Files f = v2min::files("{\"format\":2,\"board\":\"waveshare35\",\"name\":\"NOALERT\",\"author\":\"Em3ritus\",\"start\":\"scan\",\"screens\":[" + v2min::ids() + "]}");
    char why[96] = {0};
    if (!v2theme::load(v2theme::Source{&v2min::readMem, &f, nullptr}, noAlert, noAlertScratch.data(), noAlertScratch.size(), why, sizeof why)) {
        expect(false, std::string("alert_frame_from_blocks: the minimal theme loads: ") + why); return;
    }
    const bool fb = v2draw::v1ChromeFor(true, v2theme::screenHasAlert(noAlert, noAlert.screenFor(C_SCAN)), false);
    scanr::ScanScene sc = scanfix::demo(pal::TH_UMBRAVOX);
    sc.alert = alert(ui::CONF_LOW);
    const Fb v1 = frame(sc, kScanComposeV1, C_SCAN, nullptr, false), m = frame(sc, kScanComposeV1, C_SCAN, &noAlert, fb);
    firstDiff(v1, m, "alert, no alert block");
    expect(fb && v1 == m && frame(sc, kScanComposeV1, C_SCAN, &noAlert, false) != v1,
           "alert_frame_from_blocks: a Scan with no alert block falls back to v1's alert frame (and would differ without it)");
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
        withScene(screen, pal::TH_UMBRAVOX, [&](const auto& sc, auto compose, ScreenKind cl) {
            const bool v1Chrome = v2draw::v1ChromeFor(false, false, uieng::activeLayout() != nullptr);
            const Fb a = frame(sc, compose, cl, nullptr, false), b = frame(sc, compose, cl, &builtin, v1Chrome);
            firstDiff(a, b, kindName(cl));
            all &= v1Chrome && a == b;
        });
        uieng::activeLayout() = nullptr;
    }
    expect(all, "v1_layout_falls_back: with a v1 layout pack active the frame is v1's");
}

// Stage 6c pin (review focus 4): the v1-pending path goes through over(), and over(..., false) is compose(): every built-in screen (themes with Scan's fixture), palettes 0 and 1, the whole panel.
static void over_equals_compose() {
    int n = 0, same = 0;
    for (int th = 0; th < 2; ++th) {
        pal::setTheme((uint8_t)th);
        for (int screen = 0; screen < builtin.nScreens; ++screen) {
            const int w = builtin.wraps(screen);
            int k = 0;
            for (int i = 0; i < 11; ++i) if (kOrder[i] == w) k = i;
            withScene(k, (uint8_t)th, [&](const auto& sc, auto, ScreenKind) {
                using Scene = std::decay_t<decltype(sc)>;
                const scanr::ChromeState c = v2draw::chromeOf(sc);
                v2data::Ctx d{&c, {nullptr}, nullptr};
                if constexpr (std::is_same_v<Scene, scanr::ScanScene>) d.sc.scan = &sc;
                if constexpr (std::is_same_v<Scene, codr::CodexScene>) d.sc.codex = &sc;
                if constexpr (std::is_same_v<Scene, echr::EchoScene>) d.sc.echoes = &sc;
                if constexpr (std::is_same_v<Scene, omnr::OmenScene>) d.sc.omens = &sc;
                if constexpr (std::is_same_v<Scene, flsr::FilesScene>) d.sc.files = &sc;
                if constexpr (std::is_same_v<Scene, mshr::MeshScene>) d.sc.mesh = &sc;
                if constexpr (std::is_same_v<Scene, domr::DomainScene>) d.sc.domain = &sc;
                if constexpr (std::is_same_v<Scene, menr::MenuScene>) d.sc.menu = &sc;
                if constexpr (std::is_same_v<Scene, detr::DetailScene>) d.sc.detail = &sc;
                if constexpr (std::is_same_v<Scene, atnr::AttuneScene>) d.sc.attune = &sc;
                if constexpr (std::is_same_v<Scene, aspr::AspectScene>) d.sc.aspect = &sc;
                const Screen& scr = builtin.screens[screen];
                for (int i = 0; i < scr.n; ++i) {
                    const Block& b = builtin.blocks[scr.first + i];
                    if (b.type == B_LIST) d.listRows = b.r.h / b.rowH;
                    if (b.type == B_PARA) { d.paraLines = b.para.lines; d.paraCols = v2draw::paraCols(b); }
                }
                v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
                for (int i = 0; i < scr.n; ++i) v2draw::stateOf(builtin, screen, scr.first + i, d, st[i]);
                Fb a((size_t)W * H, 0), b((size_t)W * H, 0);
                std::vector<uint16_t> buf((size_t)W * STRIP);
                for (int y = 0; y < H; y += STRIP) {
                    scanr::S s(buf.data(), W, y, STRIP);
                    std::fill(buf.begin(), buf.end(), 0x1234);
                    v2draw::over(s, builtin, screen, st, d, kNoAssets, kNoRing, false);
                    memcpy(a.data() + (size_t)y * W, buf.data(), buf.size() * 2);
                    std::fill(buf.begin(), buf.end(), 0x4321);
                    v2draw::compose(s, builtin, screen, st, d, kNoAssets, kNoRing);
                    memcpy(b.data() + (size_t)y * W, buf.data(), buf.size() * 2);
                }
                ++n;
                if (a == b) ++same; else firstDiff(b, a, builtin.screens[screen].id);
            });
        }
    }
    expect(n == 2 * builtin.nScreens && same == n, "over_equals_compose: over(false) == compose on " + std::to_string(same) + "/" + std::to_string(n) + " built-in screens x palettes 0,1");
}

// ---- stage 3: the built-in Scan made of blocks ----
static void builtin_no_classic_scan() {
    const int s = builtin.screenFor(C_SCAN);
    expect(s >= 0 && builtin.wraps(s) == C_SCAN && builtin.screens[s].engine == C_SCAN,
           "builtin_no_classic_scan: Scan is an engine screen");
}

static void fillFx(scanr::ScanScene& sc) {
    sc.fx.on = true;
    for (int k = 0; k < 3; ++k) for (int i = 0; i < scanr::kSpark; ++i) sc.fx.spark[k][i] = (uint8_t)((i * 7 + k * 5) % 13);
    for (int i = 0; i < 21; ++i) sc.fx.peak[i] = (uint8_t)((i * 37) % 101);
}
static void scan_live_matches_v1() {
    static std::vector<uint8_t> px;
    const int VW = 102, VH = 102, VF = 4, stride = (VW * VH + 1) / 2;
    px.assign((size_t)stride * VF, 0);
    for (size_t i = 0; i < px.size(); ++i) px[i] = (uint8_t)(i * 37 + i / 97);
    static const scanr::RadarVideo video{VW, VH, VF, 12, px.data()};
    const auto compose = [](scanr::S& s, int w, int h, const scanr::ScanScene& x) { scanr::composeStrip(s, w, h, x); };
    int cases = 0, same = 0;
    for (int t = 0; t < pal::TH_COUNT; ++t) {
        pal::setTheme((uint8_t)t);
        std::vector<std::pair<std::string, scanr::ScanScene>> v;
        for (int sw = 0; sw < ui::SW_COUNT; ++sw)
            for (uint32_t now : {5000u, 5333u}) {
                scanr::ScanScene sc = scanfix::demo((uint8_t)t, now);
                sc.animateSweep = true; sc.sweep = (uint8_t)sw;
                v.push_back({"sweep " + std::to_string(sw), sc});
            }
        { scanr::ScanScene sc = scanfix::demo((uint8_t)t, 7250); sc.animateSweep = true; fillFx(sc); v.push_back({"fx", sc}); }
        { scanr::ScanScene sc = scanfix::demo((uint8_t)t, 6100); sc.animateSweep = true; sc.video = &video; v.push_back({"video", sc}); }
        for (auto& kv : v) {
            ++cases;
            const Fb a = frame(kv.second, compose, C_SCAN, nullptr, false), b = frame(kv.second, compose, C_SCAN, &builtin, false);
            if (a == b) { ++same; continue; }
            char what[64];
            snprintf(what, sizeof what, "theme %d %s", t, kv.first.c_str());
            firstDiff(a, b, what);
        }
    }
    expect(cases > 0 && same == cases, "scan_live_matches_v1: " + std::to_string(same) + "/" + std::to_string(cases) + " live Scan frames equal v1");
}

// The built-in Scan's hit rects equal today's scanHits as a set, and the body's taps do what today's do.
static void scan_hits_match_v1() {
    uieng::HitCtx ctx; ctx.matchKey = "m";
    const uieng::HitList v1 = uieng::scanHits(W, H, ctx);
    v2run::Runner r; r.begin(&builtin, &builtin);
    uieng::HitList h = v1;
    r.hits(h, false);
    auto key = [](const uieng::Rect& q) { return std::to_string(q.x) + "," + std::to_string(q.y) + "," + std::to_string(q.w) + "," + std::to_string(q.h); };
    std::set<std::string> a, b;
    for (int i = 0; i < v1.count; ++i) a.insert(key(v1.items[i].rect));
    bool allV2 = true;
    for (int i = 0; i < h.count; ++i) {
        uieng::Rect q = h.items[i].rect;
        if (q.x == 0 && q.y == 0 && q.w == 45 && q.h == 44) q.w = 44;   // stage 2's bars: the MENU button is 45 wide (it covers today's 44)
        b.insert(key(q)); allV2 &= !strcmp(h.items[i].slot, "v2");
    }
    for (const std::string& k : a) if (!b.count(k)) printf("    v1 rect %s missing\n", k.c_str());
    for (const std::string& k : b) if (!a.count(k)) printf("    v2 rect %s extra\n", k.c_str());
    expect(allV2 && a == b && h.count == v1.count, "scan_hits_match_v1: the hit rects equal scanHits' as a set (" + std::to_string(h.count) + ")");
    // The body's four taps: each tile's block filters Codex to its band, the hero's top band opens the threat.
    const v2theme::Screen& sc = builtin.screens[r.screen()];
    int matched = 0;
    for (int i = 0; i < v1.count; ++i) {
        const uieng::Hit& v = v1.items[i];
        if (v.action != uieng::Action::CodexFilter && v.action != uieng::Action::OpenThreatDetail) continue;
        for (int k = 0; k < sc.n; ++k) {
            const v2theme::Block& bl = builtin.blocks[sc.first + k];
            if (bl.r.x != v.rect.x || bl.r.y != v.rect.y || bl.r.w != v.rect.w || bl.r.h != v.rect.h) continue;
            const bool ok = v.action == uieng::Action::CodexFilter ? bl.tap.kind == v2nav::ACT_FILTER && bl.tap.arg == v.payload
                                                                    : bl.tap.kind == v2nav::ACT_OPEN_THREAT;
            matched += ok;
        }
    }
    expect(matched == 4, "scan_hits_match_v1: the 3 tiles filter:* and the threat band open:threat (" + std::to_string(matched) + "/4)");
}

// alerts-v2 Task 5 fix round 1: the built-in's alert taps now come from the runner's blocks, not v1's takeover hit
// context. At LOW, MED and HIGH, a press at representative points resolves (first match, as inputevents::PendingHit) to
// the same action and payload as v1's scanHits with ctx.alertTakeover (1 = the hero, 2 = the whole screen) and
// matchKey "alert" (as the device sets them while an alert is active): inside the card, its corners, just outside it,
// the tiles, header and footer, and anywhere at HIGH. A runner "v2" hit is resolved through tapHit to its v1 hit.
static void alert_hits_match_v1() {
    struct Res { int action = -1, payload = 0; };
    auto first = [](const uieng::HitList& h, int x, int y) -> const uieng::Hit* {
        for (int i = 0; i < h.count; ++i) { const uieng::Rect& r = h.items[i].rect; if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return &h.items[i]; }
        return nullptr;
    };
    static const int pts[][2] = {
        {294, 160}, {124, 52}, {463, 267}, {124, 267}, {463, 52},   // inside the card (LOW/MED: the hero), its four corners
        {123, 160}, {294, 51}, {294, 268}, {464, 160}, {470, 60},   // just outside it: left gap, above, below, right, right margin
        {20, 60}, {60, 160}, {100, 260},                            // the three count tiles
        {20, 20}, {230, 20}, {290, 20}, {340, 20}, {400, 20}, {450, 20},   // header: MENU, GPS, NODES, BRIDGE, SD, power
        {40, 300}, {140, 300}, {240, 300}, {330, 300}, {430, 300},  // footer: SCAN, DOMAIN, CODEX, POI, REC/STOP
        {0, 0}, {479, 319}, {240, 47}, {8, 140}};                   // screen corners, the header/hero gap, the left margin
    const int np = (int)(sizeof pts / sizeof pts[0]);
    int n = 0, same = 0;
    for (uint8_t conf : {(uint8_t)ui::CONF_LOW, (uint8_t)ui::CONF_MED, (uint8_t)ui::CONF_HIGH}) {
        scanr::ScanScene sc = scanfix::demo(pal::TH_UMBRAVOX);
        sc.alert = alert(conf); sc.alert.age = 900;
        const scanr::ChromeState chrome = v2draw::chromeOf(sc);
        const v2data::Ctx c{&chrome, {&sc}, nullptr};
        uieng::HitCtx hc; hc.matchKey = "alert"; hc.alertTakeover = conf == ui::CONF_HIGH ? 2 : 1;   // device: alertShown, no theme card
        const uieng::HitList v1 = uieng::scanHits(W, H, hc);
        for (int p = 0; p < np; ++p) {
            const int x = pts[p][0], y = pts[p][1];
            std::unique_ptr<v2run::Runner> r(new v2run::Runner());   // fresh per press: a go/menu tap moves the runner
            r->begin(&builtin, &builtin); r->go(builtin.screenFor(C_SCAN));
            v2esc::Detector esc;
            r->present(c, 5000, false, -1, -1, false, esc, 0);
            uieng::HitList h = uieng::scanHits(W, H, uieng::HitCtx{});   // what the device hands the runner (dropped by hits())
            r->hits(h, false);
            Res a, b;
            if (const uieng::Hit* v = first(v1, x, y)) { a.action = (int)v->action; a.payload = v->payload; }
            if (const uieng::Hit* v = first(h, x, y)) {
                if (!strcmp(v->slot, "v2")) { uieng::Hit out{}; if (r->tapHit(v->payload, c, out)) { b.action = (int)out.action; b.payload = out.payload; } }
                else { b.action = (int)v->action; b.payload = v->payload; }
            }
            // MENU: the bars' button is 45 wide where v1's cell is 44 (scan_hits_match_v1): x 44 is not sampled.
            // NODES: v1's OpenMesh and the bars' go:mesh (Nav Mesh) both open Mesh (router.h); not an alert difference.
            if (a.action == (int)uieng::Action::OpenMesh) { a.action = (int)uieng::Action::Nav; a.payload = (int)uieng::ScreenId::Mesh; }
            ++n;
            if (a.action == b.action && a.payload == b.payload) ++same;
            else printf("    conf %d (%d,%d): v1 action %d payload %d, blocks action %d payload %d\n", conf, x, y, a.action, a.payload, b.action, b.payload);
        }
    }
    expect(n == 3 * np && same == n, "alert_hits_match_v1: " + std::to_string(same) + "/" + std::to_string(n) +
           " presses at LOW/MED/HIGH resolve as v1's takeover hit context (card, its edges, outside it, tiles, header, footer, anywhere at HIGH)");
}

// ---- stage 4: Codex and Echoes from list blocks ----
static void codex_live_matches_v1() {
    const auto compose = [](scanr::S& s, int w, int h, const codr::CodexScene& x) { codr::composeStrip(s, w, h, x); };
    codr::CodexRow rows[3] = {{"w:1", "MY VERY LONG NETWORK NAME HERE", 0, -50, 1, false},
                              {"w:2", "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123", 1, -70, 149, true}, {"b:3", "", 2, -95, 0, false}};
    int cases = 0, same = 0;
    for (int t = 0; t < pal::TH_COUNT; ++t) {
        pal::setTheme((uint8_t)t);
        std::vector<std::pair<std::string, codr::CodexScene>> v;
        for (uint8_t f = 0; f < 4; ++f) v.push_back({"filter " + std::to_string(f), codfix::demo((uint8_t)t, f)});
        { codr::CodexScene sc = codfix::demo((uint8_t)t); sc.nRows = 0; sc.listTotal = 0; sc.pageLo = sc.pageHi = 0; v.push_back({"empty", sc}); }
        { codr::CodexScene sc = codfix::demo((uint8_t)t); sc.nRows = 1; sc.listTotal = 1; sc.pageHi = 1; v.push_back({"one row", sc}); }
        { codr::CodexScene sc = codfix::demo((uint8_t)t); sc.pageLo = 4; sc.pageHi = 6; v.push_back({"middle page", sc}); }
        { codr::CodexScene sc = codfix::demo((uint8_t)t); sc.pageLo = 13; sc.pageHi = 14; sc.nRows = 2; v.push_back({"short last page", sc}); }
        { codr::CodexScene sc = codfix::demo((uint8_t)t); sc.rows = rows; v.push_back({"long names, threat, hidden BLE", sc}); }
        for (auto& kv : v) {
            ++cases;
            const Fb a = frame(kv.second, compose, C_CODEX, nullptr, false), b = frame(kv.second, compose, C_CODEX, &builtin, false);
            if (a == b) { ++same; continue; }
            firstDiff(a, b, ("theme " + std::to_string(t) + " " + kv.first).c_str());
        }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    expect(same == cases, "codex_live_matches_v1: " + std::to_string(same) + "/" + std::to_string(cases) + " Codex frames equal v1 composeStrip");
}
static void echoes_live_matches_v1() {
    const auto compose = [](scanr::S& s, int w, int h, const echr::EchoScene& x) { echr::composeStrip(s, w, h, x); };
    echr::EchoRow rows[2] = {};
    rows[0] = echr::EchoRow{"", "02:00:00:00:00:01", true, 4000000000u, -100, 165, 4000000000u, true, "SEEN WITH AP 00:11:22:33:44:55"};
    rows[1] = echr::EchoRow{"A-VERY-LONG-REQUESTED-NETWORK-NAME", "A0:A1:A2:A3:A4:A5", false, 12, -61, 6, 3, false, ""};
    int cases = 0, same = 0;
    for (int t = 0; t < pal::TH_COUNT; ++t) {
        pal::setTheme((uint8_t)t);
        std::vector<std::pair<std::string, echr::EchoScene>> v;
        v.push_back({"demo", echfix::demo((uint8_t)t)});
        v.push_back({"none heard", echfix::demo((uint8_t)t, true)});
        { echr::EchoScene sc = echfix::demo((uint8_t)t, true); sc.available = false; v.push_back({"unavailable", sc}); }
        { echr::EchoScene sc = echfix::demo((uint8_t)t); sc.nRows = 2; sc.offset = 4; sc.drops = 3; v.push_back({"page 5-6, drops", sc}); }
        { echr::EchoScene sc = echfix::demo((uint8_t)t); sc.rows = rows; sc.nRows = 2; sc.clients = 0; sc.total = 2; sc.evicted = 9; v.push_back({"wildcard, long stats", sc}); }
        { echr::EchoScene sc = echfix::demo((uint8_t)t); sc.clients = 0; v.push_back({"total, no clients", sc}); }
        for (auto& kv : v) {
            ++cases;
            const Fb a = frame(kv.second, compose, C_ECHOES, nullptr, false), b = frame(kv.second, compose, C_ECHOES, &builtin, false);
            if (a == b) { ++same; continue; }
            firstDiff(a, b, ("theme " + std::to_string(t) + " " + kv.first).c_str());
        }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    expect(same == cases, "echoes_live_matches_v1: " + std::to_string(same) + "/" + std::to_string(cases) + " Echoes frames equal v1 composeStrip");
}
// The runner's tap blocks plus the list rows (through listPress + lift) equal uieng::codexHits as a set, translated.
static void codex_hits_match_v1() {
    uieng::HitCtx ctx;
    ctx.rowKeys = codfix::KEYS; ctx.nRowKeys = 3;
    const uieng::HitList v1 = uieng::codexHits(W, H, ctx);
    v2run::Runner r; r.begin(&builtin, &builtin);
    r.go(builtin.screenFor(C_CODEX));
    codr::CodexScene sc = codfix::demo(pal::TH_UMBRAVOX);
    scanr::ChromeState c = v2draw::chromeOf(sc);
    v2data::Ctx d{&c, {}, nullptr}; d.sc.codex = &sc;
    v2esc::Detector esc;
    r.present(d, sc.now, false, -1, -1, false, esc, 0);
    uieng::HitList h = v1;
    r.hits(h, false);
    auto key = [](const uieng::Rect& q) { return std::to_string(q.x) + "," + std::to_string(q.y) + "," + std::to_string(q.w) + "," + std::to_string(q.h); };
    std::map<std::string, std::string> a, b;   // rect -> action/payload
    auto what = [](const uieng::Hit& x) { return std::to_string((int)x.action) + "/" + std::to_string(x.payload) + "/" + (x.key ? x.key : ""); };
    for (int i = 0; i < v1.count; ++i) a[key(v1.items[i].rect)] = what(v1.items[i]);
    const v2theme::Screen& s = builtin.screens[r.screen()];
    for (int i = 0; i < h.count; ++i) {
        uieng::Rect q = h.items[i].rect;
        uieng::Hit out{};
        v2run::Runner r2; r2.begin(&builtin, &builtin); r2.go(builtin.screenFor(C_CODEX)); r2.present(d, sc.now, false, -1, -1, false, esc, 0);
        const bool acts = r2.tapHit(h.items[i].payload, d, out);
        if (q.x == 0 && q.y == 0 && q.w == 45 && q.h == 44) q.w = 44;   // stage 2's bars: the MENU button is 45 wide
        // the chrome translates to Nav / record / bridge hits stage 2 already checked; the body ones are checked here
        b[key(q)] = acts && q.y >= 44 && q.y < 274 ? what(out) : a.count(key(q)) ? a[key(q)] : "?";
    }
    (void)s;
    for (int row = 0; row < 3; ++row) {
        v2run::Runner r2; r2.begin(&builtin, &builtin); r2.go(builtin.screenFor(C_CODEX)); r2.present(d, sc.now, false, -1, -1, false, esc, 0);
        const uieng::Rect q = uieng::codex(W, H).rows[row];
        uieng::Hit out{};
        const bool mine = r2.listPress(q.x + q.w / 2, q.y + q.h / 2, d);
        r2.present(d, sc.now, false, -1, -1, false, esc, 1);
        if (mine && r2.takeListTap(d, out)) b[key(out.rect)] = what(out);
    }
    int diffs = 0;
    for (auto& kv : a) if (!b.count(kv.first) || b[kv.first] != kv.second) { ++diffs; printf("    v1 %s %s, v2 %s\n", kv.first.c_str(), kv.second.c_str(), b.count(kv.first) ? b[kv.first].c_str() : "missing"); }
    for (auto& kv : b) if (!a.count(kv.first)) { ++diffs; printf("    v2 extra %s %s\n", kv.first.c_str(), kv.second.c_str()); }
    expect(diffs == 0 && a.size() == b.size(), "codex_hits_match_v1: the runner's taps and rows equal codexHits as a set, same actions (" + std::to_string(b.size()) + ")");
}

// alerts-v2 Task 3: the alert block draws drawAlertTakeover in its rect. The theme: the minimal set's Scan with a group
// "!scan.alert.high" holding an alert block "scan.alert" at the LOW card rect, then a full-screen block "scan.alert.high".
static Theme alertT;
static std::vector<char> alertScratch(v2lim::MAX_SCREEN_FILE);
static bool loadAlertTheme(Theme& t, const std::string& extra) {
    const uieng::Rect c = scanr::alertCardRect(W, H, ui::CONF_LOW);
    auto r = [](int x, int y, int w, int h) { return "[" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(w) + "," + std::to_string(h) + "]"; };
    v2min::Files f = v2min::files("{\"format\":2,\"board\":\"waveshare35\",\"name\":\"ALERT\",\"author\":\"Em3ritus\",\"start\":\"scan\",\"screens\":[" + v2min::ids() + "]}");
    f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[" + v2min::scanGo() +
        ",{\"type\":\"group\",\"rect\":" + r(c.x, c.y, c.w, c.h) + ",\"when\":\"!scan.alert.high\",\"blocks\":[{\"type\":\"alert\",\"rect\":" + r(0, 0, c.w, c.h) +
        extra + ",\"when\":\"scan.alert\"}]},{\"type\":\"alert\",\"rect\":" + r(0, 0, W, H) + extra + ",\"when\":\"scan.alert.high\"}]}";
    char why[96] = {0};
    const bool ok = v2theme::load(v2theme::Source{&v2min::readMem, &f, nullptr}, t, alertScratch.data(), alertScratch.size(), why, sizeof why);
    if (!ok) printf("  alert theme refused: %s\n", why);
    return ok;
}
// v1's takeover alone, drawn into a blank panel strip by strip.
static Fb takeoverFrame(const scanr::ScanScene& sc, const uieng::Rect& area, int rite = -1, const artpack::Art* clip = nullptr) {
    Fb fb((size_t)W * H, 0);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    for (int y = 0; y < H; y += STRIP) {
        std::fill(buf.begin(), buf.end(), 0);
        scanr::S s(buf.data(), W, y, STRIP);
        scanr::drawAlertTakeover(s, sc, area, rite, clip);
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
static int diffIn(const Fb& a, const Fb& b, const uieng::Rect& r) {
    int n = 0;
    for (int y = r.y; y < r.y + r.h; ++y) for (int x = r.x; x < r.x + r.w; ++x) n += a[(size_t)y * W + x] != b[(size_t)y * W + x];
    return n;
}
static uieng::Rect alertArea(uint8_t conf) { return conf == ui::CONF_HIGH ? uieng::Rect{0, 0, W, H} : scanr::alertCardRect(W, H, ui::CONF_LOW); }
static const auto kScanCompose = [](scanr::S& s, int w, int h, const scanr::ScanScene& x) { scanr::composeStrip(s, w, h, x); };

// GRIMOIRE: the seance block draws v2seance::draw in its rect, at every level.
static void alert_block_seance() {
    if (!loadAlertTheme(alertT, ",\"rite\":\"seance\"")) { expect(false, "alert_block_seance: theme loads"); return; }
    pal::setTheme(pal::TH_GRIMOIRE); int n = 0, same = 0;
    for (uint8_t conf : {(uint8_t)ui::CONF_LOW, (uint8_t)ui::CONF_MED, (uint8_t)ui::CONF_HIGH}) for (int age : {0, 700, 2000, 5000}) {
        scanr::ScanScene sc = scanfix::demo(pal::TH_GRIMOIRE); sc.alert = alert(conf); sc.alert.age = (uint16_t)age;
        const uieng::Rect area = alertArea(conf); Fb want((size_t)W * H, 0); scanr::S s(want.data(), W, 0, H);
        { scanr::FontScope fs(nullptr, area); v2seance::draw(s, area, sc.alert, scanr::alertEdge(conf)); }
        ++n; same += diffIn(frame(sc, kScanCompose, C_SCAN, &alertT, false), want, area) == 0;
    }
    expect(n == 12 && same == n, "alert_block_seance: " + std::to_string(same) + "/" + std::to_string(n) + " frames equal v2seance::draw");
}
static void alert_block_matches_takeover() {
    if (!loadAlertTheme(alertT, "")) { expect(false, "alert_block_matches_takeover: theme loads"); return; }
    int n = 0, same = 0;
    for (int th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme((uint8_t)th);
        for (uint8_t conf : {(uint8_t)ui::CONF_LOW, (uint8_t)ui::CONF_MED, (uint8_t)ui::CONF_HIGH})
            for (int age : {0, 150, 900, 3000}) {
                scanr::ScanScene sc = scanfix::demo((uint8_t)th);
                sc.alert = alert(conf); sc.alert.age = (uint16_t)age;
                const uieng::Rect area = alertArea(conf);
                const Fb blocks = frame(sc, kScanCompose, C_SCAN, &alertT, false), want = takeoverFrame(sc, area);
                ++n;
                const int d = diffIn(blocks, want, area);
                if (d == 0) ++same;
                else printf("  palette %d conf %d age %d: %d px differ in the rect\n", th, conf, age, d);
            }
    }
    expect(n == pal::TH_COUNT * 12 && same == n, "alert_block_matches_takeover: " + std::to_string(same) + "/" + std::to_string(n) +
           " LOW/MED/HIGH x ages 0,150,900,3000 x palettes equal drawAlertTakeover in the block's rect");
}

static void alert_block_rite_override() {
    static Theme t;
    if (!loadAlertTheme(t, ",\"rite\":\"lockon\"")) { expect(false, "alert_block_rite_override: theme loads"); return; }
    pal::setTheme(pal::TH_UMBRAVOX);   // its own rite is the ward: lockon is an override
    int n = 0, same = 0, notWard = 0;
    for (uint8_t conf : {(uint8_t)ui::CONF_LOW, (uint8_t)ui::CONF_MED, (uint8_t)ui::CONF_HIGH})
        for (int age : {150, 900, 3000}) {
            scanr::ScanScene sc = scanfix::demo(pal::TH_UMBRAVOX);
            sc.alert = alert(conf); sc.alert.age = (uint16_t)age;
            const uieng::Rect area = alertArea(conf);
            const Fb blocks = frame(sc, kScanCompose, C_SCAN, &t, false);
            ++n;
            same += diffIn(blocks, takeoverFrame(sc, area, scanr::RITE_LOCKON), area) == 0;
            notWard += diffIn(blocks, takeoverFrame(sc, area), area) != 0;
        }
    expect(n == 9 && same == n && notWard == n, "alert_block_rite_override: rite lockon equals drawAlertTakeover(..., RITE_LOCKON) in " + std::to_string(same) + "/" +
           std::to_string(n) + " frames, and differs from the palette's ward in " + std::to_string(notWard));
}

// The clip plays the picture in place of the rite, at alertClipRect's placement (the block's art is the picture's index).
static void alert_block_clip() {
    static Theme t;
    if (!loadAlertTheme(t, "")) { expect(false, "alert_block_clip: theme loads"); return; }
    for (int i = 0; i < t.nBlocks; ++i) if (t.blocks[i].type == B_ALERT) t.blocks[i].art = 0;
    static const std::vector<uint8_t> bytes = artfix::make(80, 60, 3, false);
    static artpack::Art art; const char* why = nullptr;
    if (!artpack::parse(bytes.data(), bytes.size(), art, &why)) { expect(false, "alert_block_clip: fixture parses"); return; }
    v2draw::Assets a = kNoAssets; a.art[0] = &art;
    pal::setTheme(pal::TH_UMBRAVOX);
    int n = 0, same = 0, notRite = 0;
    for (uint8_t conf : {(uint8_t)ui::CONF_LOW, (uint8_t)ui::CONF_HIGH})
        for (int age : {150, 900, 3000}) {
            scanr::ScanScene sc = scanfix::demo(pal::TH_UMBRAVOX);
            sc.alert = alert(conf); sc.alert.age = (uint16_t)age;
            const uieng::Rect area = alertArea(conf);
            const Fb blocks = frame(sc, kScanCompose, C_SCAN, &t, false, a);
            ++n;
            same += diffIn(blocks, takeoverFrame(sc, area, -1, &art), area) == 0;
            notRite += diffIn(blocks, takeoverFrame(sc, area), area) != 0;
        }
    expect(n == 6 && same == n && notRite == n, "alert_block_clip: the clip equals drawAlertTakeover(..., clip) in " + std::to_string(same) + "/" + std::to_string(n) +
           " frames, and differs from the rite in " + std::to_string(notRite));
}

// Review Focus 3: through the board's loop (regions and strips into the panel mirror), no alert, MED, HIGH, MED, none:
// after each frame the mirror equals that state's fresh whole-panel frame (a level flip leaves nothing of the last level).
struct AlertFeed {
    v2run::Runner* r;
    std::vector<scanr::ScanScene> sc;
    v2loop::Mirror* mirror = nullptr;
    scanr::ChromeState chrome;
    int i = 0, bad = 0, checked = 0, last = 0;
    v2esc::Detector esc;
    bool present(v2run::Runner& run) {
        if (i > 0 && i != last && mirror->valid) {
            last = i;
            const Fb want = frame(sc[i - 1], kScanCompose, C_SCAN, &alertT, false);
            ++checked;
            if (memcmp(want.data(), mirror->px.data(), want.size() * 2) != 0) { ++bad; firstDiff(want, mirror->px, ("alert_block_level_flip state " + std::to_string(i - 1)).c_str()); }
        }
        if ((size_t)i >= sc.size()) return false;
        chrome = v2draw::chromeOf(sc[i]);
        ++i;
        run.present(ctx(), 5000, false, -1, -1, false, esc, 0);
        return true;
    }
    v2data::Ctx ctx() { return v2data::Ctx{&chrome, {&sc[(size_t)(i ? i - 1 : 0)]}, nullptr}; }
};
static void alert_block_level_flip() {
    if (!loadAlertTheme(alertT, "")) { expect(false, "alert_block_level_flip: theme loads"); return; }
    pal::setTheme(pal::TH_UMBRAVOX);
    AlertFeed f; v2loop::Mirror m; f.mirror = &m;
    const int conf[] = {-1, ui::CONF_MED, ui::CONF_HIGH, ui::CONF_MED, -1};
    for (int c : conf) {
        scanr::ScanScene sc = scanfix::demo(pal::TH_UMBRAVOX);
        if (c >= 0) { sc.alert = alert((uint8_t)c); sc.alert.age = 900; }
        f.sc.push_back(sc);
    }
    std::unique_ptr<v2run::Runner> r(new v2run::Runner()); f.r = r.get();
    r->begin(&alertT, &builtin); r->go(alertT.screenFor(C_SCAN));
    v2loop::run(*r, f, 400, 4, &m);
    expect(f.bad == 0 && f.checked == 5, "alert_block_level_flip: " + std::to_string(f.checked) + " frames (none, MED, HIGH, MED, none), " +
           std::to_string(f.bad) + " differ from a fresh whole-panel frame");
}

// alerts layer 2, Task 4: a video alert block. In (age < in_ms): alertfx::draw (in) alone, no word pixel; from in_ms: the
// video, Bleed's hold overlay over it, then layer 1's words with their outline (age - in_ms), and at HIGH the alarm border.
struct VidFix {
    std::vector<uint8_t> px, pal; scanr::RadarVideo v;
    VidFix(int w, int h) {
        px.assign((size_t)((w * h + 1) / 2) * 3, 0);
        for (size_t i = 0; i < px.size(); ++i) px[i] = (uint8_t)(i * 29 + i / 61);
        for (int g = 0; g < 16; g++) { const uint16_t c = (uint16_t)(0x0841 * (g + 1) + 0x2000); pal.push_back(c & 255); pal.push_back(c >> 8); }
        v = scanr::RadarVideo{w, h, 3, 10, px.data(), pal.data()};
    }
};
static Theme vidT;
static bool loadVideoAlertTheme(Theme& t, int inMs) {
    const uieng::Rect c = scanr::alertCardRect(W, H, ui::CONF_LOW);
    auto r = [](int x, int y, int w, int h) { return "[" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(w) + "," + std::to_string(h) + "]"; };
    const std::string fx = ",\"in\":\"bleed\",\"in_ms\":" + std::to_string(inMs) + ",\"out\":\"bleed\",\"out_ms\":800";
    v2min::Files f = v2min::files("{\"format\":2,\"board\":\"waveshare35\",\"name\":\"ALERT\",\"author\":\"Em3ritus\",\"start\":\"scan\",\"videos\":[\"lo.vid\",\"hi.vid\"],\"screens\":[" + v2min::ids() + "]}");
    f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[" + v2min::scanGo() +
        ",{\"type\":\"group\",\"rect\":" + r(c.x, c.y, c.w, c.h) + ",\"when\":\"!scan.alert.high\",\"blocks\":[{\"type\":\"alert\",\"rect\":" + r(0, 0, c.w, c.h) +
        ",\"video\":\"lo.vid\"" + fx + ",\"when\":\"scan.alert\"}]},{\"type\":\"alert\",\"rect\":" + r(0, 0, W, H) + ",\"video\":\"hi.vid\"" + fx + ",\"when\":\"scan.alert.high\"}]}";
    char why[96] = {0};
    const bool ok = v2theme::load(v2theme::Source{&v2min::readMem, &f, nullptr}, t, alertScratch.data(), alertScratch.size(), why, sizeof why);
    if (!ok) printf("  video alert theme refused: %s\n", why);
    return ok;
}
static int alertBlockAt(const Theme& t, const uieng::Rect& area) {
    for (int i = 0; i < t.nBlocks; ++i) if (t.blocks[i].type == B_ALERT && t.blocks[i].r.w == area.w && t.blocks[i].r.h == area.h) return i;
    return -1;
}
// What the block should show at scene age `age`, built from the parts, strip by strip, clipped to the block's rect.
static Fb videoAlertWant(const scanr::ScanScene& sc, const uieng::Rect& area, const scanr::RadarVideo& v, int bi, int inMs, bool overlay, bool words) {
    Fb fb((size_t)W * H, 0);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    const int age = sc.alert.age;
    const uint32_t seed = v2draw::alertSeed(sc.alert, bi);
    const bool hi = scanr::alertLevel(sc.alert) == 2;
    const uint16_t edge = scanr::alertEdge(sc.alert.conf);
    for (int y = 0; y < H; y += STRIP) {
        std::fill(buf.begin(), buf.end(), 0);
        scanr::S s0(buf.data(), W, y, STRIP);
        scanr::S s = v2draw::clipTo(s0, v2theme::Rect16{(int16_t)area.x, (int16_t)area.y, (int16_t)area.w, (int16_t)area.h});
        if (s.h > 0) {
            if (age < inMs) {
                alertfx::draw(s, alertfx::Play{area, &v, (uint32_t)age, alertfx::FX_BLEED, false, age * 1024 / inMs, (uint32_t)age, seed, (uint32_t)inMs});
            } else {
                scanr::videoRectInto(s, v, (uint32_t)age, area);
                if (overlay) alertfx::holdOverlay(s, alertfx::Play{area, &v, (uint32_t)age, alertfx::FX_BLEED, false, 1024, (uint32_t)(age - inMs), seed, (uint32_t)inMs});
                scanr::Rc r{s, area.x, area.y, area.w, area.h};
                if (words) scanr::alertText(r, sc.alert, edge, age - inMs, scanr::beatFor(hi), true);
                if (hi) scanr::alertAlarm(r, edge, age);
            }
        }
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
static void video_block_in_hold() {
    const int inMs = 1000;
    if (!loadVideoAlertTheme(vidT, inMs)) { expect(false, "video_block_in_hold: theme loads"); return; }
    pal::setTheme(pal::TH_UMBRAVOX);
    const uieng::Rect lo = scanr::alertCardRect(W, H, ui::CONF_LOW), hiR{0, 0, W, H};
    static const VidFix vLo(lo.w / 2, lo.h / 2), vHi(W / 2, H / 2);
    v2draw::Assets as = kNoAssets; as.video[0] = &vLo.v; as.video[1] = &vHi.v;
    const int bLo = alertBlockAt(vidT, lo), bHi = alertBlockAt(vidT, hiR);
    expect(bLo >= 0 && bHi >= 0 && vidT.blocks[bLo].alertX != 0xFF && vidT.blocks[bHi].alertX != 0xFF, "video_block_in_hold: both alert blocks hold a video");
    if (bLo < 0 || bHi < 0) return;
    for (uint8_t conf : {(uint8_t)ui::CONF_MED, (uint8_t)ui::CONF_HIGH}) {
        const bool hi = conf == ui::CONF_HIGH;
        const uieng::Rect area = hi ? hiR : lo;
        const scanr::RadarVideo& v = hi ? vHi.v : vLo.v;
        const int bi = hi ? bHi : bLo;
        const std::string tag = hi ? "HIGH" : "MED";
        auto at = [&](int age) { scanr::ScanScene sc = scanfix::demo(pal::TH_UMBRAVOX); sc.alert = alert(conf); sc.alert.age = (uint16_t)age; return sc; };
        for (int age : {0, inMs / 2, inMs - 1}) {   // the in alone: no word pixel before in_ms
            const scanr::ScanScene sc = at(age);
            const int d = diffIn(frame(sc, kScanCompose, C_SCAN, &vidT, false, as), videoAlertWant(sc, area, v, bi, inMs, true, true), area);
            expect(d == 0, "video_block_in_hold " + tag + " age " + std::to_string(age) + ": alertfx::draw (in) at t " + std::to_string(age * 1024 / inMs) + " alone (" + std::to_string(d) + " px differ)");
        }
        for (int age : {inMs, inMs + 700, inMs + 3000}) {   // the hold: video, overlay, words, alarm
            const scanr::ScanScene sc = at(age);
            const Fb got = frame(sc, kScanCompose, C_SCAN, &vidT, false, as);
            const int d = diffIn(got, videoAlertWant(sc, area, v, bi, inMs, true, true), area);
            expect(d == 0, "video_block_in_hold " + tag + " age " + std::to_string(age) + ": video + words (" + std::to_string(d) + " px differ)");
            expect(diffIn(got, videoAlertWant(sc, area, v, bi, inMs, true, false), area) > 0, "video_block_in_hold " + tag + " age " + std::to_string(age) + ": the words are there");
        }
        {   // the overlay is gone by kHoldDryMs; the words carry a dark outline (the video's palette has no VOID)
            const scanr::ScanScene sc = at(inMs + (int)alertfx::kHoldDryMs);
            const Fb got = frame(sc, kScanCompose, C_SCAN, &vidT, false, as);
            expect(diffIn(got, videoAlertWant(sc, area, v, bi, inMs, false, true), area) == 0, "video_block_in_hold " + tag + ": from kHoldDryMs, plain video + words");
            int dark = 0;
            for (int y = area.y; y < area.y + area.h; ++y) for (int x = area.x; x < area.x + area.w; ++x) dark += got[(size_t)y * W + x] == pal::VOID;
            expect(dark > 0, "video_block_in_hold " + tag + ": the words' outline (" + std::to_string(dark) + " VOID px)");
        }
    }
}

// alerts layer 2, Task 8: placed words. A full-screen video block (cut in, so the hold from age 0) of all-white frames,
// text and bright set white (the worst case: white words over a white picture); five placed lines, name in a theme font,
// why on a plate. The words alone are drawn by alertTextPlaced into a sentinel buffer to find the word pixels.
static Theme wordsT;
static const v2theme::Rect16 kLines[v2theme::AW_N] = {{224, 150, 32, 32}, {40, 200, 400, 36}, {40, 240, 400, 16}, {40, 286, 400, 14}, {40, 262, 400, 20}};
static bool loadWordsTheme(Theme& t, const v2theme::Rect16* kLines = ::kLines) {
    auto r = [](const v2theme::Rect16& q) { return "[" + std::to_string(q.x) + "," + std::to_string(q.y) + "," + std::to_string(q.w) + "," + std::to_string(q.h) + "]"; };
    v2min::Files f = v2min::files("{\"format\":2,\"board\":\"waveshare35\",\"name\":\"ALERT\",\"author\":\"Em3ritus\",\"start\":\"scan\",\"videos\":[\"w.vid\"],\"fonts\":[\"grim.fnt\"],\"screens\":[" + v2min::ids() + "]}");
    f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[" + v2min::scanGo() + ",{\"type\":\"alert\",\"rect\":[0,0," + std::to_string(W) + "," + std::to_string(H) +
        "],\"video\":\"w.vid\",\"in\":\"cut\",\"when\":\"scan.alert\",\"words\":{\"eye\":{\"rect\":" + r(kLines[v2theme::AW_EYE]) + "},\"name\":{\"rect\":" + r(kLines[v2theme::AW_NAME]) +
        ",\"font\":\"grim.fnt\"},\"why\":{\"rect\":" + r(kLines[v2theme::AW_WHY]) + ",\"plate\":true},\"device\":{\"rect\":" + r(kLines[v2theme::AW_DEVICE]) +
        "},\"conf\":{\"rect\":" + r(kLines[v2theme::AW_CONF]) + "}}}]}";
    char why[96] = {0};
    const bool ok = v2theme::load(v2theme::Source{&v2min::readMem, &f, nullptr}, t, alertScratch.data(), alertScratch.size(), why, sizeof why);
    if (!ok) printf("  words theme refused: %s\n", why);
    return ok;
}
struct WordsFix {
    std::vector<uint8_t> px, pal, fb; scanr::RadarVideo v; fontpack::Font font;
    WordsFix() {
        px.assign((size_t)(W / 2 * H / 2 + 1) / 2 * 2, 0);   // two frames, every pixel colour 0
        for (int g = 0; g < 16; g++) { pal.push_back(0xFF); pal.push_back(0xFF); }   // every colour white
        v = scanr::RadarVideo{W / 2, H / 2, 2, 10, px.data(), pal.data()};
        fb = fontfix::make();
        const char* r = nullptr;
        fontpack::parse(fb.data(), fb.size(), font, &r);
    }
};
static constexpr uint16_t kSentinel = 0x1234;
// The words alone (age is the scene's: cut has no in), on a sentinel ground: a pixel neither the sentinel nor VOID is a word pixel.
static Fb wordsAlone(const scanr::AlertScene& al, const v2theme::AlertX& x, const fontpack::Font* const* fonts) {
    Fb fb((size_t)W * H, kSentinel);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    const bool hi = scanr::alertLevel(al) == 2;
    for (int y = 0; y < H; y += STRIP) {
        std::fill(buf.begin(), buf.end(), kSentinel);
        scanr::S s(buf.data(), W, y, STRIP);
        scanr::alertTextPlaced(s, al, scanr::alertEdge(al.conf), (int)al.age, scanr::beatFor(hi), x.line, fonts);
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
static bool inLine(int x, int y, int line) { const v2theme::Rect16& q = kLines[line]; return x >= q.x && x < q.x + q.w && y >= q.y && y < q.y + q.h; }
static bool inAnyLine(int x, int y) { for (int i = 0; i < v2theme::AW_N; ++i) if (inLine(x, y, i)) return true; return false; }

static void placed_words() {
    if (!loadWordsTheme(wordsT)) { expect(false, "placed_words: theme loads"); return; }
    const int bi = alertBlockAt(wordsT, uieng::Rect{0, 0, W, H});
    if (bi < 0 || wordsT.blocks[bi].alertX >= wordsT.nAlertX || !wordsT.alertX[wordsT.blocks[bi].alertX].words) { expect(false, "placed_words: the block has words"); return; }
    const v2theme::AlertX& x = wordsT.alertX[wordsT.blocks[bi].alertX];
    pal::setTheme(pal::TH_UMBRAVOX);
    const uint16_t keepText = pal::TEXT, keepBright = pal::BRIGHT;
    pal::TEXT = pal::BRIGHT = 0xFFFF;
    static const WordsFix fix;
    v2draw::Assets as = kNoAssets; as.video[0] = &fix.v; as.font[0] = &fix.font;
    for (int age : {350, 3000}) {   // mid-resolve (runes in the name) and settled
        scanr::ScanScene sc = scanfix::demo(pal::TH_UMBRAVOX);
        sc.alert = alert(ui::CONF_MED); sc.alert.age = (uint16_t)age;
        snprintf(sc.alert.label, sizeof sc.alert.label, "DRONE AA");   // the fixture font draws only A and a
        const std::string tag = " age " + std::to_string(age);
        const Fb got = frame(sc, kScanCompose, C_SCAN, &wordsT, false, as);
        const Fb ink = wordsAlone(sc.alert, x, as.font);
        auto word = [&](int px, int py) { const uint16_t c = ink[(size_t)py * W + px]; return c != kSentinel && c != pal::VOID; };
        int words = 0, wrong = 0, bare = 0, outside = 0, unplated = 0, lines = 0;
        bool lineHas[v2theme::AW_N] = {};
        for (int py = 0; py < H; ++py) for (int px = 0; px < W; ++px) {
            const uint16_t g = got[(size_t)py * W + px];
            if (word(px, py)) {
                ++words;
                if (g != ink[(size_t)py * W + px]) ++wrong;
                for (int i = 0; i < v2theme::AW_N; ++i) if (inLine(px, py, i)) lineHas[i] = true;
                continue;
            }
            bool touches = false;   // a non-word pixel 8-next to a word pixel: the outline's
            for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx)
                if ((dx || dy) && px + dx >= 0 && px + dx < W && py + dy >= 0 && py + dy < H && word(px + dx, py + dy)) touches = true;
            if (touches && g != pal::VOID) ++bare;
            if (g != 0xFFFF && !inAnyLine(px, py)) ++outside;
            if (inLine(px, py, v2theme::AW_WHY) && g != pal::VOID) ++unplated;
        }
        for (bool b : lineHas) lines += b;
        const int wantLines = age < 1000 ? 2 : v2theme::AW_N;   // mid-resolve: the eye and the name; the details follow the name
        expect(words > 0 && lines == wantLines && wrong == 0, "words_outlined" + tag + ": " + std::to_string(words) + " word px in " + std::to_string(lines) + "/" +
               std::to_string(wantLines) + " lines, drawn as alertTextPlaced draws them (" + std::to_string(wrong) + " differ)");
        expect(bare == 0, "words_outlined" + tag + ": every word pixel's outside neighbours are VOID over the white video (" + std::to_string(bare) + " are not)");
        expect(unplated == 0, "words_plate" + tag + ": why's rect is VOID but for its words (" + std::to_string(unplated) + " px not)");
        expect(outside == 0, "words_placed_where_asked" + tag + ": nothing but the video outside the five line rects (" + std::to_string(outside) + " px)");
    }
    pal::TEXT = keepText; pal::BRIGHT = keepBright;
}

// Final review M1: at HIGH the alarm (a 4 px border, corner brackets 10..44 px in) is drawn under the placed words, so a line
// that touches the block's edge keeps every word pixel. The eye's rune is put at the top-left corner, across the border and
// the bracket; the alarm alone is drawn into a sentinel buffer to prove the rune and the alarm really overlap.
static void alarm_under_words() {
    Theme t;
    v2theme::Rect16 lines[v2theme::AW_N]; for (int i = 0; i < v2theme::AW_N; ++i) lines[i] = kLines[i];
    lines[v2theme::AW_EYE] = {2, 2, 32, 32};
    if (!loadWordsTheme(t, lines)) { expect(false, "alarm_under_words: theme loads"); return; }
    const int bi = alertBlockAt(t, uieng::Rect{0, 0, W, H});
    if (bi < 0 || !t.alertX[t.blocks[bi].alertX].words) { expect(false, "alarm_under_words: the block has words"); return; }
    const v2theme::AlertX& x = t.alertX[t.blocks[bi].alertX];
    pal::setTheme(pal::TH_UMBRAVOX);
    static const WordsFix fix;
    v2draw::Assets as = kNoAssets; as.video[0] = &fix.v; as.font[0] = &fix.font;
    scanr::ScanScene sc = scanfix::demo(pal::TH_UMBRAVOX);
    sc.alert = alert(ui::CONF_HIGH); sc.alert.age = 3000;
    expect(scanr::alertLevel(sc.alert) == 2, "alarm_under_words: the scene is HIGH");
    const Fb got = frame(sc, kScanCompose, C_SCAN, &t, false, as);
    const Fb ink = wordsAlone(sc.alert, x, as.font);
    Fb alarm((size_t)W * H, kSentinel);
    std::vector<uint16_t> buf((size_t)W * STRIP);
    for (int y = 0; y < H; y += STRIP) {
        std::fill(buf.begin(), buf.end(), kSentinel);
        scanr::S s(buf.data(), W, y, STRIP);
        scanr::Rc r{s, 0, 0, W, H};
        scanr::alertAlarm(r, scanr::alertEdge(sc.alert.conf), (int)sc.alert.age);
        memcpy(alarm.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    int words = 0, wrong = 0, both = 0;
    for (int py = 0; py < H; ++py) for (int px = 0; px < W; ++px) {
        const size_t i = (size_t)py * W + px;
        if (ink[i] == kSentinel || ink[i] == pal::VOID) continue;
        ++words;
        if (got[i] != ink[i]) ++wrong;
        if (alarm[i] != kSentinel) ++both;
    }
    expect(words > 0 && both > 0, "alarm_under_words: the rune and the alarm overlap (" + std::to_string(both) + " of " + std::to_string(words) + " word px)");
    expect(wrong == 0, "alarm_under_words: every word pixel is the word's, the alarm is under it (" + std::to_string(wrong) + " px differ)");
}

int main() {
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    if (!v2builtin::load(builtin, scratch.data(), scratch.size())) { printf("  FAIL builtin load\n"); return 1; }
    builtin_no_classic_scan(); over_equals_compose(); builtin_matches_v14(); omens_matches_v1(); files_matches_v1(); mesh_matches_v1(); domain_matches_v1(); mode_flip_pixels(); menu_listed_difference(); menu_matches_v1(); menu_label_flip(); detail_matches_v1(); attune_matches_v1(); aspect_matches_v1(); aspect_alert_live_flip(); chrome_states_match_v1(); scan_live_matches_v1(); scan_hits_match_v1(); alert_frame_from_blocks(); alert_hits_match_v1(); v1_layout_falls_back();
    codex_live_matches_v1(); echoes_live_matches_v1(); codex_hits_match_v1();
    alert_block_matches_takeover(); alert_block_seance(); alert_block_rite_override(); alert_block_clip(); alert_block_level_flip();
    video_block_in_hold();
    placed_words();
    alarm_under_words();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
