// nav.h -- UMBRAVOX 2.0 navigation: the fixed action list a block's on_tap/on_hold names, the
// screen an action opens, the edges today's (classic) screen bodies provide, and the
// reachability check the loader runs (docs/v2/format.md, "Actions"). Data, not scripting:
// an action is one of these strings, never an expression.
#pragma once
#include <stdio.h>
#include <string.h>
#include "theme.h"

namespace v2nav {

enum ActionKind : uint8_t { ACT_NONE, ACT_GO, ACT_BACK, ACT_MENU, ACT_MARK_POI, ACT_REC_START, ACT_REC_STOP, ACT_REC_TOGGLE,
                            ACT_BRIDGE_ON, ACT_BRIDGE_OFF, ACT_BRIDGE_TOGGLE, ACT_OPEN_GPS, ACT_OPEN_POWER, ACT_OPEN_BRIDGE,
                            // stage 3: today's Scan taps (filter arg 0 wifi, 1 wifi5, 2 ble = uieng::Band; 3 located, stage 4) and the theme picker
                            ACT_FILTER, ACT_OPEN_THREAT, ACT_THEME_PREV, ACT_THEME_NEXT, ACT_THEME_USE,
                            // stage 4: a list row opens its detail; the screen's list pages (arg 0 prev, 1 next)
                            ACT_OPEN_ROW, ACT_PAGE,
                            // stage 4b (plan decision 8): Omens' and Files' taps (their engine screen only) and the Files row action
                            ACT_ALERT_TEST, ACT_ALERT_CLOSE, ACT_FILES_REFRESH, ACT_FILES_DELETE, ACT_FILES_YES, ACT_FILES_NO, ACT_SELECT,
                            // stage 5 (plan decisions 6, 7): Mesh's commands (arg = kMeshActs index; the Mesh engine screen only),
                            // Domain's range step (arg 0 -, 1 +; the Domain engine screen only), and FLEET SETTINGS (Attune on its
                            // NODES tab, as v1's node-tune; any screen)
                            ACT_MESH, ACT_RANGE, ACT_OPEN_FLEET,
                            // stage 6a (plan Names): Detail's MORE and client paging (arg = kDetailActs index; the Detail engine screen only)
                            ACT_DETAIL,
                            // stage 6b (plan Names, decision 9): Attune's tabs, cards and editor (arg = kSettingsActs index; the Attune engine screen only)
                            ACT_SETTINGS,
                            // stage 6b (plan Names, decision 9): Aspect's tabs, cards and editor (arg = kDisplayActs index; the Aspect engine screen only)
                            ACT_DISPLAY };

// Stage 5: ACT_MESH's args in order (plan decision 7) and ACT_RANGE's.
inline constexpr const char* kMeshActs[] = {"mesh:prev", "mesh:next", "mesh:scanning", "mesh:connection", "mesh:network", "mesh:enroll", "mesh:reset"};
inline constexpr int kNMeshActs = sizeof kMeshActs / sizeof kMeshActs[0];
inline constexpr const char* kRangeActs[] = {"range:-", "range:+"};
// Stage 6a: ACT_DETAIL's args in order.
inline constexpr const char* kDetailActs[] = {"detail:more", "client:prev", "client:next"};
inline constexpr int kNDetailActs = sizeof kDetailActs / sizeof kDetailActs[0];
// Stage 6b: ACT_SETTINGS's args in order (tab 0..4, card 0..3, then the editor's four).
inline constexpr const char* kSettingsActs[] = {"settings:tab=0", "settings:tab=1", "settings:tab=2", "settings:tab=3", "settings:tab=4",
                                                "settings:card=0", "settings:card=1", "settings:card=2", "settings:card=3",
                                                "settings:minus", "settings:plus", "settings:default", "settings:done"};
inline constexpr int kNSettingsActs = sizeof kSettingsActs / sizeof kSettingsActs[0];
// Stage 6b: ACT_DISPLAY's args in order (tab 0..2, card 0..3, then the editor's four).
inline constexpr const char* kDisplayActs[] = {"display:tab=0", "display:tab=1", "display:tab=2",
                                               "display:card=0", "display:card=1", "display:card=2", "display:card=3",
                                               "display:minus", "display:plus", "display:default", "display:done"};
inline constexpr int kNDisplayActs = sizeof kDisplayActs / sizeof kDisplayActs[0];

// Stage 4b: the screen-bound actions' names and the engine screen each needs (C_N: any screen). Stage 5: Mesh's and
// Domain's, named by their arg. Stage 6a: Detail's, named by their arg. Stage 6b: Attune's and Aspect's, named by their arg.
inline const char* actionName(uint8_t kind, uint8_t arg = 0) {
    static const char* const k[] = {"alert.test", "alert.close", "files.refresh", "files.delete", "files.yes", "files.no"};
    if (kind == ACT_MESH) return arg < kNMeshActs ? kMeshActs[arg] : "";
    if (kind == ACT_RANGE) return arg < 2 ? kRangeActs[arg] : "";
    if (kind == ACT_DETAIL) return arg < kNDetailActs ? kDetailActs[arg] : "";
    if (kind == ACT_SETTINGS) return arg < kNSettingsActs ? kSettingsActs[arg] : "";
    if (kind == ACT_DISPLAY) return arg < kNDisplayActs ? kDisplayActs[arg] : "";
    return kind >= ACT_ALERT_TEST && kind <= ACT_FILES_NO ? k[kind - ACT_ALERT_TEST] : "";
}
inline v2theme::ScreenKind actionEngine(uint8_t kind) {
    if (kind == ACT_ALERT_TEST || kind == ACT_ALERT_CLOSE) return v2theme::C_OMENS;
    if (kind >= ACT_FILES_REFRESH && kind <= ACT_FILES_NO) return v2theme::C_FILES;
    if (kind == ACT_MESH) return v2theme::C_MESH;
    if (kind == ACT_RANGE) return v2theme::C_DOMAIN;
    if (kind == ACT_DETAIL) return v2theme::C_DETAIL;
    if (kind == ACT_SETTINGS) return v2theme::C_ATTUNE;
    if (kind == ACT_DISPLAY) return v2theme::C_ASPECT;
    return v2theme::C_N;
}

// s -> out. ids: the theme's screen ids (ACT_GO's arg is the index). On false, why holds the reason
// without the screen/block prefix ("unknown action \"x\"", "go to unknown screen \"x\"").
inline bool parseAction(const char* s, const char* const* ids, int nIds, v2theme::Action& out, char* why, size_t cap) {
    static const char* const kFixed[] = {"back", "menu", "mark_poi", "record.start", "record.stop", "record.toggle",
                                         "set:bridge=on", "set:bridge=off", "set:bridge=toggle", "open:gps", "open:power", "open:bridge"};
    for (int i = 0; i < (int)(sizeof kFixed / sizeof kFixed[0]); ++i)
        if (!strcmp(s, kFixed[i])) { out = v2theme::Action{(uint8_t)(ACT_BACK + i), 0}; return true; }
    static const char* const kMore[] = {"open:threat", "theme.prev", "theme.next", "theme.use"};
    for (int i = 0; i < (int)(sizeof kMore / sizeof kMore[0]); ++i)
        if (!strcmp(s, kMore[i])) { out = v2theme::Action{(uint8_t)(ACT_OPEN_THREAT + i), 0}; return true; }
    static const char* const kFilter[] = {"filter:wifi", "filter:wifi5", "filter:ble", "filter:located"};
    for (int i = 0; i < 4; ++i)
        if (!strcmp(s, kFilter[i])) { out = v2theme::Action{ACT_FILTER, (uint8_t)i}; return true; }
    for (int i = ACT_ALERT_TEST; i <= ACT_FILES_NO; ++i)
        if (!strcmp(s, actionName((uint8_t)i))) { out = v2theme::Action{(uint8_t)i, 0}; return true; }
    if (!strcmp(s, "open")) { out = v2theme::Action{ACT_OPEN_ROW, 0}; return true; }
    if (!strcmp(s, "select")) { out = v2theme::Action{ACT_SELECT, 0}; return true; }
    if (!strcmp(s, "page:prev")) { out = v2theme::Action{ACT_PAGE, 0}; return true; }
    if (!strcmp(s, "page:next")) { out = v2theme::Action{ACT_PAGE, 1}; return true; }
    for (int i = 0; i < kNMeshActs; ++i)
        if (!strcmp(s, kMeshActs[i])) { out = v2theme::Action{ACT_MESH, (uint8_t)i}; return true; }
    for (int i = 0; i < 2; ++i)
        if (!strcmp(s, kRangeActs[i])) { out = v2theme::Action{ACT_RANGE, (uint8_t)i}; return true; }
    for (int i = 0; i < kNDetailActs; ++i)
        if (!strcmp(s, kDetailActs[i])) { out = v2theme::Action{ACT_DETAIL, (uint8_t)i}; return true; }
    for (int i = 0; i < kNSettingsActs; ++i)
        if (!strcmp(s, kSettingsActs[i])) { out = v2theme::Action{ACT_SETTINGS, (uint8_t)i}; return true; }
    for (int i = 0; i < kNDisplayActs; ++i)
        if (!strcmp(s, kDisplayActs[i])) { out = v2theme::Action{ACT_DISPLAY, (uint8_t)i}; return true; }
    if (!strcmp(s, "open:fleet")) { out = v2theme::Action{ACT_OPEN_FLEET, 0}; return true; }
    if (!strncmp(s, "go:", 3)) {
        for (int i = 0; i < nIds; ++i)
            if (!strcmp(s + 3, ids[i])) { out = v2theme::Action{ACT_GO, (uint8_t)i}; return true; }
        if (why && cap) snprintf(why, cap, "go to unknown screen \"%.28s\"", s + 3);
        return false;
    }
    if (why && cap) snprintf(why, cap, "unknown action \"%.31s\"", s);
    return false;
}

constexpr uint16_t classicBit(v2theme::ScreenKind c) { return (uint16_t)(1u << c); }

// Bit c set: today's BODY of that classic screen can open classic c (Nav, CodexFilter, OpenLocatedCodex,
// OpenMesh, Open*Detail hits; the header/footer chrome is not counted). sim/test_v2_nav checks it against
// the v1 hit functions.
using namespace v2theme;
inline constexpr uint16_t kClassicEdges[C_N] = {
    /* scan   */ classicBit(C_CODEX) | classicBit(C_DETAIL),
    /* domain */ classicBit(C_CODEX) | classicBit(C_DETAIL),
    /* codex  */ classicBit(C_CODEX) | classicBit(C_DETAIL),
    /* menu   */ classicBit(C_MESH) | classicBit(C_OMENS) | classicBit(C_ECHOES) | classicBit(C_ATTUNE) | classicBit(C_ASPECT) | classicBit(C_FILES),
    /* mesh   */ classicBit(C_ATTUNE),
    /* omens  */ 0,
    /* echoes */ 0,
    /* attune */ 0,
    /* aspect */ 0,
    /* detail */ 0,
    /* files  */ 0,
};
// The most hits today's BODY adds to the hit list on that classic screen (items inside rows 44..273, the
// fullest fixture context); a screen with classic c may hold MAX_TAPS - kBodyHits[c] tap blocks
// (uieng::HitList holds 22). sim/test_v2_nav checks it against the v1 hit functions.
inline constexpr uint8_t kBodyHits[C_N] = {
    /* scan   */ 4, /* domain */ 6, /* codex  */ 9, /* menu   */ 6, /* mesh   */ 6, /* omens  */ 6,
    /* echoes */ 2, /* attune */ 8, /* aspect */ 7, /* detail */ 4, /* files  */ 6,
};
// A full-panel classic also draws today's header and footer, with their taps: MENU, NODES and the tabs.
inline constexpr uint16_t kChromeEdges = classicBit(C_SCAN) | classicBit(C_DOMAIN) | classicBit(C_CODEX) | classicBit(C_MENU) | classicBit(C_MESH);

// The screen an action opens (go, menu, filter, a row's open, alert.test, open:fleet), else -1. Omens' open shows the alert's detail
// on Omens itself (v1 AlertOpen); alert.test moves to Scan (v1 AlertTest).
inline int target(const v2theme::Theme& t, int screen, const v2theme::Action& a) {
    if (a.kind == ACT_GO) return a.arg < t.nScreens ? a.arg : -1;
    if (a.kind == ACT_MENU) return t.menu < t.nScreens ? t.menu : -1;
    if (a.kind == ACT_FILTER) return t.screenFor(v2theme::C_CODEX);
    if (a.kind == ACT_OPEN_ROW) return t.wraps(screen) == v2theme::C_OMENS ? -1 : t.screenFor(v2theme::C_DETAIL);
    if (a.kind == ACT_ALERT_TEST) return t.screenFor(v2theme::C_SCAN);
    if (a.kind == ACT_OPEN_FLEET) return t.screenFor(v2theme::C_ATTUNE);
    return -1;
}

// The first screen (manifest order) not reachable from start through go/menu/filter actions and the classic
// edges, or -1. An engine screen has no classic block: only its blocks' actions lead anywhere (stage 6a: an engine Menu's
// six tile buttons, go:echoes ... go:aspect, are its only edges to those screens; sim/test_v2_nav reach_engine_menu).
inline int unreachable(const v2theme::Theme& t) {
    bool seen[v2lim::MAX_SCREENS] = {};
    int queue[v2lim::MAX_SCREENS], head = 0, tail = 0;
    seen[t.start] = true;
    queue[tail++] = t.start;
    while (head < tail) {
        const int s = queue[head++];
        const v2theme::Screen& sc = t.screens[s];
        auto visit = [&](int to) { if (to >= 0 && to < t.nScreens && !seen[to]) { seen[to] = true; queue[tail++] = to; } };
        for (int i = 0; i < sc.n; ++i) {
            const v2theme::Block& b = t.blocks[sc.first + i];
            visit(target(t, s, b.tap));
            visit(target(t, s, b.hold));
        }
        const int cb = t.classicBlock(s);
        if (cb >= 0) {
            const v2theme::Block& b = t.blocks[cb];
            uint16_t edges = kClassicEdges[b.classic];
            if (b.r.h == v2lim::PANEL_H) edges |= kChromeEdges;
            for (int c = 0; c < C_N; ++c) if (edges & (1u << c)) visit(t.screenFor((v2theme::ScreenKind)c));
        }
    }
    for (int i = 0; i < t.nScreens; ++i) if (!seen[i]) return i;
    return -1;
}

}  // namespace v2nav
