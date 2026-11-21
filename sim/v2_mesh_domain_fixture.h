// The Mesh and Domain states stage 5 draws and tests (plan Tasks 3, 6, 7): built from mesh_fixture.h and domain_fixture.h,
// one function per screen, one enum value per state. Scenes point at function-local statics, so a scene is valid for the
// life of the program and the next call for the same state rewrites the same storage.
#pragma once
#include "mesh_fixture.h"
#include "domain_fixture.h"
#include <cstring>

namespace v2md {

// Mesh pages (page numbers: 0 handheld, 2n-1 node n scanning, 2n node n connection, 255 network).
// Handheld: valid local diagnostics; none (LOCAL DIAGNOSTICS UNAVAILABLE); a coordinator and no nodes (4 nodes via coord, 1
// node via coord, none counted); a node pages scanning / connection with fresh known telemetry, with stale telemetry, with
// unknown telemetry; the longest node lines (ten 3-digit channels, 32-bit counters); the last of 16 nodes; the network page
// with the window closed (NET 2), closed and open (NET OPEN), open (PAIR 120S), open at the longest count (PAIR 255S).
// The enroll window open off the network page (final review item 7; mesh.pairing is on, and v1 draws no countdown there):
// the handheld, coord-only (no nodes), a node scanning, a stale node's connection page.
enum MeshState { MS_HANDHELD, MS_HANDHELD_NODIAG, MS_COORD_NODES, MS_COORD_ONE, MS_COORD_NONE,
                 MS_SCAN_FRESH, MS_SCAN_STALE, MS_SCAN_UNKNOWN, MS_CONN_FRESH, MS_CONN_STALE, MS_CONN_UNKNOWN, MS_CONN_NOREPORT,
                 MS_SCAN_LONGEST, MS_CONN_LONGEST, MS_NODE16_SCAN, MS_NODE16_CONN,
                 MS_NET_CLOSED, MS_NET_OPEN_ID0, MS_NET_OPEN, MS_NET_OPEN_255, MS_NET_PAIRING_ID0,
                 MS_HANDHELD_PAIRING, MS_COORD_PAIRING, MS_SCAN_PAIRING, MS_CONN_STALE_PAIRING, MS_N };
inline const char* meshName(MeshState s) {
    static const char* const k[MS_N] = {"handheld", "handheld_nodiag", "coord_nodes", "coord_one", "coord_none",
                                        "scan_fresh", "scan_stale", "scan_unknown", "conn_fresh", "conn_stale", "conn_unknown", "conn_noreport",
                                        "scan_longest", "conn_longest", "node16_scan", "node16_conn",
                                        "net_closed", "net_open_id0", "net_open", "net_open_255", "net_pairing_id0",
                                        "handheld_pairing", "coord_pairing", "scan_pairing", "conn_stale_pairing"};
    return s < MS_N ? k[s] : "";
}

inline ui::NodeDiagnostics knownDiag(uint32_t ageS) {
    ui::NodeDiagnostics d;
    d.known = true; d.active = true; d.camp = true; d.hasReport = true; d.reportAgeS = 2;
    d.assignedCount = 3; d.assignedChannels[0] = 1; d.assignedChannels[1] = 6; d.assignedChannels[2] = 11;
    d.profile = 0; d.dwellMs = 220; d.depth = 3; d.capacity = 16; d.peak = 9; d.drops = 4; d.sendFailed = 2; d.reportRejected = 1;
    d.scanFailed = 5; d.ageS = ageS;
    return d;
}

inline mshr::MeshScene mesh(MeshState st, uint8_t theme = 0, uint32_t now = 5000) {
    static mshr::MeshNode nodes[ui::MAX_NODE_ROWS];
    mshr::MeshScene s = mshfix::demo(theme, false, now);
    s.rows = nodes; s.nRows = 2;
    for (int i = 0; i < ui::MAX_NODE_ROWS; ++i) {
        nodes[i] = mshr::MeshNode{{0x10, 0xAA, (uint8_t)(1 + i)}, (uint32_t)(3 + i), (uint8_t)(i * 3), true, knownDiag(3)};
    }
    s.targetDwell = 220; s.targetProfile = 0; s.targetActive = true;     // node 0's APPLIED active matches the target
    s.local.valid = true; s.local.active = true; s.local.dwellMs = 220; s.local.started = 120; s.local.completed = 118;
    s.local.failed = 1; s.local.omitted = 2; s.local.bridgeMode = 1; s.local.connected = true; s.local.bridgeQueued = 3;
    s.local.rxDrops = 4; s.local.txRetries = 5;
    s.page = 0;
    switch (st) {
    case MS_HANDHELD: break;
    case MS_HANDHELD_NODIAG: s.local = ui::LocalDiagnostics{}; break;
    case MS_COORD_NODES: s.rows = nullptr; s.nRows = 0; s.meshCoords = 2; s.coordNodes = 4; break;
    case MS_COORD_ONE: s.rows = nullptr; s.nRows = 0; s.meshCoords = 1; s.coordNodes = 1; break;
    case MS_COORD_NONE: s.rows = nullptr; s.nRows = 0; s.meshCoords = 1; s.coordNodes = 0; break;
    case MS_SCAN_FRESH: s.page = 1; break;
    case MS_SCAN_STALE: s.page = 1; nodes[0].diag = knownDiag(14); break;
    case MS_SCAN_UNKNOWN: s.page = 1; nodes[0].diag = ui::NodeDiagnostics{}; break;
    case MS_CONN_FRESH: s.page = 2; break;
    case MS_CONN_STALE: s.page = 2; nodes[0].diag = knownDiag(14); break;
    case MS_CONN_UNKNOWN: s.page = 2; nodes[0].diag = ui::NodeDiagnostics{}; break;
    case MS_CONN_NOREPORT: s.page = 2; nodes[0].diag.hasReport = false; break;
    case MS_SCAN_LONGEST: case MS_CONN_LONGEST: {
        ui::NodeDiagnostics d = knownDiag(10);        // ageS 10: stale by the amber rule
        d.assignedCount = 10;
        for (int i = 0; i < 10; ++i) d.assignedChannels[i] = (uint8_t)(149 + i);   // 5 GHz channels are 3 digits
        d.dwellMs = 65535; d.depth = 65535; d.capacity = 65535; d.peak = 65535;
        d.drops = d.sendFailed = d.reportRejected = d.scanFailed = 4294967295u;
        d.reportAgeS = 4294967295u; d.ageS = 10;
        nodes[0].diag = d; nodes[0].ageS = 4294967295u; nodes[0].lossPct = 255;
        s.page = st == MS_SCAN_LONGEST ? 1 : 2; s.targetDwell = 65535;
        break;
    }
    case MS_NODE16_SCAN: s.nRows = ui::MAX_NODE_ROWS; s.page = 2 * ui::MAX_NODE_ROWS - 1; break;
    case MS_NODE16_CONN: s.nRows = ui::MAX_NODE_ROWS; s.page = 2 * ui::MAX_NODE_ROWS; break;
    case MS_NET_CLOSED: s.page = 255; s.netId = 2; s.enrollSecs = 0; break;
    case MS_NET_OPEN_ID0: s.page = 255; s.netId = 0; s.enrollSecs = 0; break;
    case MS_NET_OPEN: s.page = 255; s.netId = 2; s.enrollSecs = 120; break;
    case MS_NET_OPEN_255: s.page = 255; s.netId = 255; s.enrollSecs = 255; break;
    case MS_NET_PAIRING_ID0: s.page = 255; s.netId = 0; s.enrollSecs = 9; break;
    case MS_HANDHELD_PAIRING: s.netId = 2; s.enrollSecs = 120; break;
    case MS_COORD_PAIRING: s.rows = nullptr; s.nRows = 0; s.meshCoords = 1; s.coordNodes = 0; s.netId = 2; s.enrollSecs = 120; break;
    case MS_SCAN_PAIRING: s.page = 1; s.netId = 2; s.enrollSecs = 120; break;
    case MS_CONN_STALE_PAIRING: s.page = 2; nodes[0].diag = knownDiag(14); s.netId = 2; s.enrollSecs = 120; break;
    default: break;
    }
    return s;
}

// Domain: a fresh fix, 3 rows (2.4G, 5G, BLE); the demo's 2 rows; a stale fix; no fix; no located rows; two rows with long
// names (the second line); a hidden name; located APs but none in range.
enum DomainState { DS_ROWS3, DS_DEMO2, DS_STALE, DS_NO_FIX, DS_EMPTY, DS_LONG_NAMES, DS_HIDDEN, DS_NONE_IN_RANGE, DS_ONE_ROW, DS_FIX_NO_ROWS, DS_NO_FIX_EMPTY,
                   DS_RANGE0, DS_RANGE1, DS_RANGE2, DS_RANGE3, DS_RANGE4, DS_RANGE5, DS_RANGE6, DS_RANGE7, DS_N };
inline const char* domainName(DomainState s) {
    static const char* const k[DS_N] = {"rows3", "demo2", "stale", "no_fix", "empty", "long_names", "hidden", "none_in_range", "one_row", "fix_no_rows", "no_fix_empty",
                                          "range0", "range1", "range2", "range3", "range4", "range5", "range6", "range7"};
    return s < DS_N ? k[s] : "";
}

inline domr::DomainScene domain(DomainState st, uint8_t theme = 0, uint32_t now = 5000) {
    static domr::DomRow rows3[3] = {
        {"w:aabbccddeeff", "FLOCK-CAM", 0, -52, 6, "AA:BB:CC:DD:EE:FF"},
        {"w:112233445566", "ROUTER-5G", 1, -67, 44, "11:22:33:44:55:66"},
        {"b:665544332211", "TILE-TAG", 2, -80, 0, "66:55:44:33:22:11"},
    };
    static domr::DomRow longRows[2] = {
        {"w:aabbccddeeff", "A VERY LONG ACCESS POINT NAME THAT WRAPS", 0, -52, 11, "AA:BB:CC:DD:EE:FF"},
        {"w:112233445566", "NO-SPACES-IN-THIS-ONE-AT-ALL-ABCDEFGHIJ", 1, -99, 165, "11:22:33:44:55:66"},
    };
    static domr::DomRow hidden[1] = {{"w:aabbccddeeff", "<HIDDEN>", 0, -70, 1, "AA:BB:CC:DD:EE:FF"}};
    domr::DomainScene s = domfix::demo(theme, true, now);
    switch (st) {
    case DS_ROWS3: s.rows = rows3; s.nRows = 3; s.pageLo = 1; s.pageHi = 3; s.listTotal = 9; break;
    case DS_DEMO2: break;
    case DS_STALE: s.gps = {true, 3, 12, 9000}; s.nDots = 0; s.nTrack = 0; s.plotShown = 0; s.plotBeyond = 0; break;
    case DS_NO_FIX: s.gps = {false, 0, 0, 0}; s.nDots = 0; s.nTrack = 0; s.plotShown = 0; s.plotBeyond = 0; break;
    case DS_EMPTY: s.rows = nullptr; s.nRows = 0; s.pageLo = s.pageHi = s.listTotal = 0; s.nDots = 0; s.nTrack = 0; s.plotShown = s.plotTotal = s.plotBeyond = 0; break;
    case DS_LONG_NAMES: s.rows = longRows; s.nRows = 2; s.pageLo = 1; s.pageHi = 2; s.listTotal = 2; break;
    case DS_HIDDEN: s.rows = hidden; s.nRows = 1; s.pageLo = 1; s.pageHi = 1; s.listTotal = 1; break;
    case DS_NONE_IN_RANGE: s.nDots = 0; s.nTrack = 0; s.plotShown = 0; s.plotBeyond = 9; break;
    case DS_ONE_ROW: s.rows = rows3; s.nRows = 1; s.pageLo = 1; s.pageHi = 1; s.listTotal = 1; break;
    case DS_FIX_NO_ROWS: s.rows = nullptr; s.nRows = 0; s.pageLo = s.pageHi = 0; s.listTotal = 9; break;
    case DS_NO_FIX_EMPTY: s.gps = {false, 0, 0, 0}; s.rows = nullptr; s.nRows = 0; s.pageLo = s.pageHi = s.listTotal = 0; s.nDots = 0; s.nTrack = 0; s.plotShown = s.plotTotal = s.plotBeyond = 0; break;
    default:
        if (st >= DS_RANGE0 && st <= DS_RANGE7) { s.rangeM = domr::rangeAt(st - DS_RANGE0); s.rows = rows3; s.nRows = 3; s.pageLo = 1; s.pageHi = 3; s.listTotal = 9; }
        break;
    }
    return s;
}

}  // namespace v2md
