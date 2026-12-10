// withMode: change a v2sample::Set (sim/v2_samples.h) so one screen mode is on, for the designer's preview of a screen in a
// chosen mode and for host tests. Only scene fields change, through the fixtures' own variants; what each mode reads is
// ui/v2/draw.cpp modeOn (meshMode, detailMode, attuneMode, aspectMode). No host I/O.
#pragma once
#include "v2_samples.h"

#include <cstdio>

namespace v2sample {

// Mesh node rows whose diagnostics are known and fresh (the fixture's own rows have none, so they read as stale).
inline const mshr::MeshNode* freshNodes() {
    static mshr::MeshNode n[4];
    static bool made = false;
    if (!made) {
        for (int i = 0; i < 4; ++i) {
            n[i] = mshfix::NODES[i];
            n[i].diag.known = true; n[i].diag.hasReport = true; n[i].diag.ageS = 2; n[i].diag.reportAgeS = 2;
            n[i].diag.dwellMs = 220; n[i].diag.depth = 1; n[i].diag.capacity = 16; n[i].diag.peak = 3;
            n[i].diag.assignedCount = 2; n[i].diag.assignedChannels[0] = 1; n[i].diag.assignedChannels[1] = 6;
        }
        made = true;
    }
    return n;
}

// True when `m` is a real mode and its scene was changed so modeOn(m, ctx(s, engineOf(m))) holds; false (s untouched) for
// M_NONE and anything past M_N. Each case starts from the fixture's own demo for that scene, so the result does not depend
// on what s held before.
// The words a real alert carries (ui/project.h fills them from the engine), so a theme's placed alert lines show in the
// designer's previews (the static one here, Try it's fireAlert).
inline void alertWords(scanr::AlertScene& a) {
    a.threat = ui::TH_DRONE;
    std::snprintf(a.label, sizeof a.label, "%s", ui::threatName(ui::TH_DRONE));
    std::snprintf(a.why, sizeof a.why, "%s", "DRONEID");
    std::snprintf(a.name, sizeof a.name, "%s", "AA:BB:CC:DD");
}

inline bool withMode(Set& s, v2data::Mode m) {
    using namespace v2data;
    if (m <= M_NONE || m >= M_N) return false;
    const uint32_t now = s.now;
    switch (m) {
    case M_OMENS_DETAIL: s.omens.detail = "FLOCK-CAM: a Flock Safety camera was heard on 2.4 GHz channel 6 for the third time today."; break;
    case M_FILES_CONFIRM: s.files = flsfix::confirm(s.files.theme, now); break;
    case M_MESH_HANDHELD: case M_MESH_NODE: case M_MESH_NODE_OK: case M_MESH_NODE_STALE: case M_MESH_NETWORK:
    case M_MESH_SCANNING: case M_MESH_CONNECTION: case M_MESH_PAIRING: {
        s.mesh = mshfix::demo(s.mesh.theme, false, now);
        if (m == M_MESH_NODE_OK) s.mesh.rows = freshNodes();   // the others read the fixture's rows (no diagnostics: stale)
        switch (m) {
        case M_MESH_HANDHELD: s.mesh.page = 0; break;
        case M_MESH_NETWORK: s.mesh.page = uieng::MESH_NETWORK_PAGE; break;
        case M_MESH_CONNECTION: s.mesh.page = 2; break;
        case M_MESH_PAIRING: s.mesh.page = uieng::MESH_NETWORK_PAGE; s.mesh.enrollSecs = 45; break;
        default: s.mesh.page = 1; break;   // scanning, node, node_ok, node_stale
        }
        break;
    }
    case M_DOMAIN_EMPTY: s.domain = domfix::demo(s.domain.theme, false, now); break;
    case M_MENU_BRAND: s.menu = menfix::demo(s.menu.theme, false, now); break;
    case M_MENU_PLAIN: s.menu = menfix::demo(s.menu.theme, true, now); break;
    case M_DETAIL_GONE: s.detail = detfix::demo(s.detail.theme, false, now); break;
    case M_DETAIL_PAGE0: case M_DETAIL_PAGE1: case M_DETAIL_PAGE2: case M_DETAIL_BLE: case M_DETAIL_LOCATED:
    case M_DETAIL_C_UNAVAIL: case M_DETAIL_C_NONE: case M_DETAIL_C_DROPS: case M_DETAIL_C_PREV: case M_DETAIL_C_NEXT:
    case M_DETAIL_CLIENT0: case M_DETAIL_CLIENT1: {
        s.detail = detfix::demo(s.detail.theme, true, now);
        detr::DetailScene& d = s.detail;
        if (m == M_DETAIL_PAGE1) d.page = 1;
        else if (m == M_DETAIL_BLE) d.band = ui::BAND_BLE;
        else if (m == M_DETAIL_LOCATED) { d.located = true; d.lat7 = 515074000; d.lon7 = -1278000; }
        else if (m >= M_DETAIL_PAGE2 && m != M_DETAIL_BLE && m != M_DETAIL_LOCATED) {
            d.page = 2;
            if (m == M_DETAIL_C_NONE) { d.clients.available = true; d.clients.total = 0; }
            if (m == M_DETAIL_C_DROPS) { d.clients.drops = 3; }
            if (m == M_DETAIL_CLIENT0 || m == M_DETAIL_CLIENT1) {
                d.clients.available = true; d.clients.total = 2; d.clients.count = m == M_DETAIL_CLIENT0 ? 1 : 2;
            }
        }
        break;
    }
    case M_ATTUNE_CARDS: case M_ATTUNE_C0_ON: case M_ATTUNE_C1_ON: case M_ATTUNE_C2_ON: case M_ATTUNE_C3_ON:
    case M_ATTUNE_C0_LIVE: case M_ATTUNE_C1_LIVE: case M_ATTUNE_C2_LIVE: case M_ATTUNE_C3_LIVE:
        s.attune = atnfix::demo(s.attune.theme, now);   // tab 0, no editor: four cards, ids 0-3, each with a tap
        break;
    case M_ATTUNE_EDITOR: s.attune = atnfix::demo(s.attune.theme, now); s.attune.control.view.editor = 0; break;
    case M_ASPECT_CARDS: case M_ASPECT_EDITOR: case M_ASPECT_PAD:
    case M_ASPECT_C0_ENABLED: case M_ASPECT_C1_ENABLED: case M_ASPECT_C2_ENABLED: case M_ASPECT_C3_ENABLED:
    case M_ASPECT_C0_TAP: case M_ASPECT_C1_TAP: case M_ASPECT_C2_TAP: case M_ASPECT_C3_TAP:
        s.aspect = aspfix::demo(s.aspect.theme, true, now);
        if (m == M_ASPECT_EDITOR) s.aspect.control.editor = 0;
        else if (m == M_ASPECT_PAD) s.aspect.control.editor = 4;
        else s.aspect.control.tab = 2;   // the appearance tab: all four cards enabled and tapped (tabs 0 and 1 have dead slots)
        break;
    case M_SCAN_ALERT: case M_SCAN_ALERT_LOW: case M_SCAN_ALERT_MED: case M_SCAN_ALERT_HIGH:
        s.scan = scanfix::demo(s.scan.theme, now);
        s.scan.alert.active = true;   // the scene a shown (not dismissed) alert gives; the any-level mode reads MED
        s.scan.alert.conf = m == M_SCAN_ALERT_LOW ? ui::CONF_LOW : m == M_SCAN_ALERT_HIGH ? ui::CONF_HIGH : ui::CONF_MED;
        alertWords(s.scan.alert);
        break;
    default: return false;
    }
    return true;
}

}  // namespace v2sample
