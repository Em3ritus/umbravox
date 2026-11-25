// v2_frames.h -- host helpers for format-2 themes: a directory Source (fopen, size-checked) and a
// full 480x320 frame of one theme screen with the sim fixtures (the classic's composeStrip, then
// v2draw::over, in 16-row strips as on the device). Used by test_v2_example and v2_png.
#pragma once
#include "../ui/v2/compose.h"
#include "../ui/v2/assets.h"
#include "../ui/v2/picker.h"
#include <type_traits>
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
#include "v2_omens_files_fixture.h"
#include <sys/stat.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace v2frames {

constexpr int W = 480, H = 320, STRIP = 16;

struct Dir { std::string root; };
inline long dirSize(void* ctx, const char* path) {
    const std::string full = static_cast<const Dir*>(ctx)->root + "/" + path;
    struct stat st;
    if (stat(full.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return -1;
    return (long)st.st_size;
}
inline long dirRead(void* ctx, const char* path, char* buf, size_t cap) {
    const long n = dirSize(ctx, path);
    if (n < 0) return -1;
    if ((size_t)n > cap) return -2;            // measured first: never reads past cap
    FILE* f = fopen((static_cast<const Dir*>(ctx)->root + "/" + path).c_str(), "rb");
    if (!f) return -1;
    const size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    return got == (size_t)n ? n : -3;
}
inline v2theme::Source dirSource(Dir& d) { return v2theme::Source{&dirRead, &d, &dirSize}; }

// f(scene, composeStrip, classic) with the fixture scene of classic c.
template <class F> void withScene(v2theme::ScreenKind c, uint8_t theme, F f) {
    using namespace v2theme;
    switch (c) {
    case C_SCAN: f(scanfix::demo(theme), [](scanr::S& s, int w, int h, const scanr::ScanScene& x) { scanr::composeStrip(s, w, h, x); }); break;
    case C_CODEX: f(codfix::demo(theme), [](scanr::S& s, int w, int h, const codr::CodexScene& x) { codr::composeStrip(s, w, h, x); }); break;
    case C_DOMAIN: f(domfix::demo(theme, true), [](scanr::S& s, int w, int h, const domr::DomainScene& x) { domr::composeStrip(s, w, h, x); }); break;
    case C_MENU: f(menfix::demo(theme), [](scanr::S& s, int w, int h, const menr::MenuScene& x) { menr::composeStrip(s, w, h, x); }); break;
    case C_MESH: f(mshfix::demo(theme), [](scanr::S& s, int w, int h, const mshr::MeshScene& x) { mshr::composeStrip(s, w, h, x); }); break;
    case C_OMENS: f(omnfix::demo(theme), [](scanr::S& s, int w, int h, const omnr::OmenScene& x) { omnr::composeStrip(s, w, h, x); }); break;
    case C_ECHOES: f(echfix::demo(theme), [](scanr::S& s, int w, int h, const echr::EchoScene& x) { echr::composeStrip(s, w, h, x); }); break;
    case C_ATTUNE: f(atnfix::demo(theme, W, H), [](scanr::S& s, int w, int h, const atnr::AttuneScene& x) { atnr::composeStrip(s, w, h, x); }); break;
    case C_ASPECT: f(aspfix::demo(theme), [](scanr::S& s, int w, int h, const aspr::AspectScene& x) { aspr::composeStrip(s, w, h, x); }); break;
    case C_DETAIL: f(detfix::demo(theme), [](scanr::S& s, int w, int h, const detr::DetailScene& x) { detr::composeStrip(s, w, h, x); }); break;
    default: f(flsfix::demo(theme), [](scanr::S& s, int w, int h, const flsr::FilesScene& x) { flsr::composeStrip(s, w, h, x); }); break;
    }
}

// The frame of theme screen `screen` (t null: the v1 frame of classic c). A screen with no classic block is composed
// whole from its blocks (v2draw::compose) with classic c's fixture: an engine Scan, Codex or Echoes screen reads that
// fixture's scene; the themes.* sources read a picker with the built-in theme configured and no folders.
// mode 1: the screen's mode on (Omens: the alert detail; Files: the delete confirm); no effect on other screens.
inline std::vector<uint16_t> frame(const v2theme::Theme* t, int screen, v2theme::ScreenKind c, uint8_t theme, const v2draw::Assets& a, int mode = 0) {
    std::vector<uint16_t> fb((size_t)W * H, 0);
    const bool blockOnly = t && t->classicBlock(screen) < 0;
    withScene(c, theme, [&](const auto& sc0, auto compose) {
        auto sc = sc0;                                  // a copy: a mode edits it
        if constexpr (std::is_same_v<std::decay_t<decltype(sc)>, omnr::OmenScene>) { if (mode) sc.detail = v2omf::longDetail(); }
        if constexpr (std::is_same_v<std::decay_t<decltype(sc)>, flsr::FilesScene>) { if (mode) sc = flsfix::confirm(theme); }
        std::vector<uint16_t> buf((size_t)W * STRIP);
        v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
        const scanr::ChromeState cs = v2draw::chromeOf(sc);
        static v2pick::Picker pick;
        pick.reset("", true);
        const scanr::ScanScene* scan = nullptr;
        if constexpr (std::is_same_v<std::decay_t<decltype(sc)>, scanr::ScanScene>) scan = &sc;
        v2data::Ctx d{&cs, {scan}, &pick};
        if constexpr (std::is_same_v<std::decay_t<decltype(sc)>, codr::CodexScene>) d.sc.codex = &sc;   // stage 4: the list screens
        if constexpr (std::is_same_v<std::decay_t<decltype(sc)>, echr::EchoScene>) d.sc.echoes = &sc;
        if constexpr (std::is_same_v<std::decay_t<decltype(sc)>, omnr::OmenScene>) d.sc.omens = &sc;   // stage 4b
        if constexpr (std::is_same_v<std::decay_t<decltype(sc)>, flsr::FilesScene>) d.sc.files = &sc;
        if (t) for (int i = 0; i < t->screens[screen].n; ++i)
            if (t->blocks[t->screens[screen].first + i].type == v2theme::B_LIST) d.listRows = t->blocks[t->screens[screen].first + i].r.h / t->blocks[t->screens[screen].first + i].rowH;
        if (t) for (int i = 0; i < t->screens[screen].n; ++i) v2draw::stateOf(*t, screen, t->screens[screen].first + i, d, st[i]);
        const v2draw::Ring ring{false, 0, 0, 0};
        for (int y = 0; y < H; y += STRIP) {
            scanr::S s(buf.data(), W, y, STRIP);
            if (blockOnly) {
                v2draw::compose(s, *t, screen, st, d, a, ring);
            } else {
                compose(s, W, H, sc);
                if (t) v2draw::over(s, *t, screen, st, d, a, ring, false);
            }
            memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
        }
    });
    return fb;
}

}  // namespace v2frames
