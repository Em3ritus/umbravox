// One sample scene of every engine kind plus the chrome, assembled from the sim fixtures for the designer's viewer (the
// bridge compiles this into the wasm) and for host tests. Fixture headers and ui/ code only: no host I/O.
#pragma once
#include "../ui/v2/data.h"
#include "../ui/v2/draw.h"
#include "../ui/v2/lists.h"
#include "../ui/v2/picker.h"
#include "../ui/v2/context.h"
#include <string.h>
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
    v2pick::Picker picker;         // the themes.* sources: BUILT-IN and sample folders, the cursor on the second entry
    v2ctx::Context context = {};   // the screen context: the first Codex row opened (selected.name / selected.band)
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
    // The picker as the device fills it (device/v2dev.cpp listThemes: reset, add each folder, sort).
    s.picker.reset("", true);
    for (const char* f : {"zulu-theme", "aurora", "Long_Folder_Name_For_Wrapping"}) s.picker.add(f);
    s.picker.sort();
    s.picker.step(1);
    // The selection as a Codex row tap leaves it (runner.cpp takeListTap): kind, band, key and name of row 0.
    v2data::Ctx d; d.chrome = &s.chrome; d.sc.codex = &s.codex;
    int band = 0, n = 0;
    char t[8];
    s.context.filter = s.codex.filter;
    v2list::field(v2data::S_CODEX_ROWS, d, 0, v2data::CF_NAME, s.context.selName, sizeof s.context.selName, n);
    v2list::field(v2data::S_CODEX_ROWS, d, 0, v2data::CF_BAND, t, sizeof t, band);
    s.context.selBand = (uint8_t)band;
    s.context.selKind = v2data::S_CODEX_ROWS;
    v2list::keyText(v2data::S_CODEX_ROWS, d, 0, s.context.selKey, sizeof s.context.selKey);
    s.context.hasSel = s.context.selName[0] != 0;
    s.chrome = v2draw::chromeOf(s.scan);
    return s;
}

// GRIMOIRE: the sample for a theme with a seal block: a full cluster in range, listed for the seal and counted in the header, so
// the seal is awake in the designer's previews. A theme without a seal keeps demo()'s scene.
constexpr int SEAL_NODES = 12;
inline bool hasSeal(const v2theme::Theme& t) {
    for (int k = 0; k < t.nScreens; ++k)
        for (int i = 0; i < t.screens[k].n; ++i) if (t.blocks[t.screens[k].first + i].type == v2theme::B_SEAL || t.blocks[t.screens[k].first + i].type == v2theme::B_EM3) return true;
    return false;
}
inline bool hasEm3(const v2theme::Theme& t) { for (int i = 0; i < t.nBlocks; ++i) if (t.blocks[i].type == v2theme::B_EM3) return true; return false; }
inline Set demoFor(const v2theme::Theme& t, uint8_t palette, uint32_t now = 5000) {
    Set s = demo(palette, now);
    if (!hasSeal(t)) return s;
    static const struct Rows {
        scanr::SealNode n[SEAL_NODES];
        Rows() { for (int i = 0; i < SEAL_NODES; ++i) n[i] = scanr::SealNode{{0x10, 0x20, (uint8_t)(i + 1)}, true, 1}; }
    } rows;
    static const struct Mesh {   // the same twelve on the Nodes screen, one of them gone quiet
        mshr::MeshNode n[SEAL_NODES];
        Mesh() {
            static const uint8_t kCh[4][3] = {{1, 36, 149}, {6, 40, 153}, {11, 44, 157}, {3, 48, 161}};
            for (int i = 0; i < SEAL_NODES; ++i) {
                n[i] = mshr::MeshNode{}; n[i].id[0] = 0x10; n[i].id[1] = 0x20; n[i].id[2] = (uint8_t)(i + 1);
                n[i].live = i != 8; n[i].ageS = i == 8 ? 340 : 1 + i % 3; n[i].lossPct = (uint8_t)(i % 5); n[i].recs = 1204u + 311u * (uint32_t)i;
                n[i].diag.known = true; n[i].diag.assignedCount = 3; for (int c = 0; c < 3; ++c) n[i].diag.assignedChannels[c] = kCh[i % 4][c];
            }
        }
    } mesh;
    if (hasEm3(t)) { s.mesh.rows = mesh.n; s.mesh.nRows = SEAL_NODES; s.mesh.nodes = SEAL_NODES - 1; snprintf(s.scan.find, sizeof s.scan.find, "2.4G CAFE-GUEST -46 DBM"); s.scan.findSeq = 1; }
    s.scan.sealNodes = rows.n; s.scan.nSealNodes = SEAL_NODES; s.scan.nodes = SEAL_NODES;
    s.chrome = v2draw::chromeOf(s.scan);
    return s;
}

// Device Live::ctx() (device/v2dev.cpp): the chrome, the engine scenes (each served on its own engine screen only: the
// device's snapshot sets one), and omenOffset; the picker and the screen context are the sample's (see Set). `engine` is a v2theme::ScreenKind,
// or -1 for a plain block screen (no scene is served).
inline v2data::Ctx ctx(const Set& s, int engine) {
    v2data::Ctx d;
    d.chrome = &s.chrome;
    d.omenOffset = s.omenOffset;
    d.pick = &s.picker;      // the device fills the runner's own picker and context; the runner's ctx_ is private, so they ride in Ctx
    d.ctx = &s.context;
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
