// One sample scene of every engine kind plus the chrome, assembled from the sim fixtures for the designer's viewer (the
// bridge compiles this into the wasm) and for host tests. Fixture headers and ui/ code only: no host I/O.
#pragma once
#include "../ui/v2/data.h"
#include "../ui/v2/draw.h"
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

namespace v2sample {

struct Set {
    scanr::ScanScene scan; codr::CodexScene codex; domr::DomainScene domain; menr::MenuScene menu; mshr::MeshScene mesh;
    omnr::OmenScene omens; echr::EchoScene echoes; atnr::AttuneScene attune; aspr::AspectScene aspect;
    detr::DetailScene detail; flsr::FilesScene files;
    scanr::ChromeState chrome;     // the chrome every screen shows (the Scan scene's, as the device takes the shown screen's)
    uint32_t now = 5000;           // the millis the scenes were built at
    int omenOffset = 0;            // State::omenScroll
};

inline Set demo(uint8_t palette, uint32_t now = 5000) {
    Set s;
    s.scan = scanfix::demo(palette, now);
    s.codex = codfix::demo(palette, codr::F_WIFI, now);
    s.domain = domfix::demo(palette, true, now);
    s.menu = menfix::demo(palette, false, now);
    s.mesh = mshfix::demo(palette, false, now);
    s.omens = omnfix::demo(palette, false, now);
    s.echoes = echfix::demo(palette, false, now);
    s.attune = atnfix::demo(palette, now);
    s.aspect = aspfix::demo(palette, true, now);
    s.detail = detfix::demo(palette, true, now);
    s.files = flsfix::demo(palette, now);
    s.now = now;
    s.chrome = v2draw::chromeOf(s.scan);
    return s;
}

// Device Live::ctx() (device/v2dev.cpp): the chrome, the engine scenes (each served on its own engine screen only: the
// device's snapshot sets one), and omenOffset; the runner adds the picker and the context. `engine` is a v2theme::ScreenKind,
// or -1 for a plain block screen (no scene is served).
inline v2data::Ctx ctx(const Set& s, int engine) {
    v2data::Ctx d;
    d.chrome = &s.chrome;
    d.omenOffset = s.omenOffset;
    switch (engine) {
    case v2theme::C_SCAN:   d.sc.scan = &s.scan; break;
    case v2theme::C_CODEX:  d.sc.codex = &s.codex; break;
    case v2theme::C_DOMAIN: d.sc.domain = &s.domain; break;
    case v2theme::C_MENU:   d.sc.menu = &s.menu; break;
    case v2theme::C_MESH:   d.sc.mesh = &s.mesh; break;
    case v2theme::C_OMENS:  d.sc.omens = &s.omens; break;
    case v2theme::C_ECHOES: d.sc.echoes = &s.echoes; break;
    case v2theme::C_ATTUNE: d.sc.attune = &s.attune; break;
    case v2theme::C_ASPECT: d.sc.aspect = &s.aspect; break;
    case v2theme::C_DETAIL: d.sc.detail = &s.detail; break;
    case v2theme::C_FILES:  d.sc.files = &s.files; break;
    default: break;
    }
    return d;
}

}  // namespace v2sample
