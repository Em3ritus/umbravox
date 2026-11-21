// Host test for ui/v2/gesture.h (the list press tracker) and the runner's list routing (ui/v2/runner.h/.cpp): drag by
// whole rows, tap on lift, the way out never fired by a drag, keys copied at touch-down. The escape Detector is
// sampled on the same inputs as the runner, as device/v2dev.cpp does. ASan/UBSan.
#include "../ui/v2/gesture.h"
#include "../ui/v2/runner.h"
#include "../ui/v2/builtin.h"
#include "codex_fixture.h"
#include "v2_list_fixture.h"
#include "v2_omens_files_fixture.h"
#include "v2_mesh_domain_fixture.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using v2touch::ListGesture;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

// ---- the tracker alone ----
static void tap_within_slop() {
    ListGesture g; g.press(100, 100, 1, "k");
    const bool a = g.sample(true, 106, 106, 1) == ListGesture::EV_NONE && g.sample(true, 94, 94, 1) == ListGesture::EV_NONE;
    expect(a && g.sample(false, 94, 94, 1) == ListGesture::EV_TAP && !g.active() && g.row() == 1 && !strcmp(g.key(), "k"), "tap_within_slop: moves of 6 px, a tap on lift");
}
static void jitter_then_back_is_not_tap() {
    ListGesture g; g.press(100, 100, 1, "k");
    g.sample(true, 107, 100, 1); g.sample(true, 100, 100, 1);
    expect(g.sample(false, 100, 100, 1) == ListGesture::EV_GONE && !g.dragging(), "jitter_then_back_is_not_tap: out 7 px and back: no tap, no drag");
    ListGesture h; h.press(100, 100, 1, "k");
    h.sample(true, 100, 107, 1);
    const bool drag = h.dragging();
    h.sample(true, 100, 100, 1);
    expect(drag && h.sample(false, 100, 100, 1) == ListGesture::EV_GONE, "jitter_then_back_is_not_tap: 7 px down and back is a drag, no tap");
}
static void drag_rows() {
    ListGesture g; g.press(100, 200, 0, "k");
    const ListGesture::Ev e = g.sample(true, 100, 100, 1);
    const int up = g.takeRows(44), again = g.takeRows(44);
    g.sample(true, 100, 200, 1);
    const int down = g.takeRows(44);
    expect(e == ListGesture::EV_DRAG && up == 2 && again == 0, "drag_rows: 100 px up -> 2 rows (" + std::to_string(up) + "), 12 px kept");
    expect(down == -2, "drag_rows: 100 px down -> -2 rows (" + std::to_string(down) + "; 12 - 100 = -88)");
    expect(g.sample(false, 100, 200, 1) == ListGesture::EV_GONE, "drag_rows: a drag's lift taps nothing");
}
static void direction_constant() {
    expect(v2touch::FOLLOW_FINGER && v2touch::SLOP_PX == 6, "direction_constant: the content follows the finger; slop 6");
    ListGesture g; g.press(100, 100, 0, "k"); g.sample(true, 100, 56, 1);
    expect(g.takeRows(44) == (v2touch::FOLLOW_FINGER ? 1 : -1), "direction_constant: finger up 44 px shows the next row");
}
static void unsampled_tap() {
    ListGesture g; g.press(50, 150, 2, "row2");
    expect(g.sample(false, -1, -1, 0) == ListGesture::EV_TAP && g.row() == 2 && !strcmp(g.key(), "row2"), "unsampled_tap: queued press, no down sample: a tap");
}
static void fast_double_tap_tracker() {
    ListGesture g; g.press(50, 150, 1, "a");
    g.sample(true, 50, 150, 7);
    expect(g.sample(true, 52, 190, 8) == ListGesture::EV_TAP && !g.active() && !strcmp(g.key(), "a"), "fast_double_tap: a new touch-down between samples ends the first press as a tap");
}
static void key_copied() {
    char k[20] = "w:aa";
    ListGesture g; g.press(1, 1, 0, k);
    strcpy(k, "w:bb");
    ListGesture h; h.press(1, 1, -1, nullptr);
    expect(!strcmp(g.key(), "w:aa") && h.key()[0] == 0, "key_snapshot: the key is copied at touch-down (null -> empty)");
}
static void clamp_scroll() {
    using v2touch::clampScroll;
    expect(clampScroll(14, 3, 0, 5) == 5 && clampScroll(14, 3, 0, 20) == 11 && clampScroll(14, 3, 2, -2) == 0, "clamp_scroll: [0, total - shown]");
    expect(clampScroll(14, 3, 12, 13) == 12 && clampScroll(14, 3, 12, 10) == 10 && clampScroll(14, 3, 12, 12) == 12, "clamp_scroll: never forward from a short last page");
    expect(clampScroll(2, 3, 0, 1) == 0 && clampScroll(0, 3, 0, -1) == 0, "clamp_scroll: a list shorter than the window stays at 0");
}

// ---- through the runner ----
static v2theme::Theme builtin, T;
struct RH {
    v2run::Runner r;
    codr::CodexScene sc = codfix::demo(pal::TH_UMBRAVOX);
    codr::CodexRow rows[3];
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    uint32_t now = 10000, downs = 0;
    bool escaped = false;
    RH() {
        for (int i = 0; i < 3; ++i) rows[i] = codfix::ROWS[i];
        sc.rows = rows;
        r.begin(&T, &builtin);
        r.go(T.screenFor(v2theme::C_CODEX));
    }
    v2data::Ctx c() { v2data::Ctx d{&chrome, {}, nullptr}; d.sc.codex = &sc; return d; }
    bool press(int x, int y) { ++downs; return r.listPress(x, y, c()); }
    // One loop pass: the way out sampled, then the runner (as v2dev::tick and the snapshot hook).
    void pass(bool down, int x, int y, uint32_t dt = 20) {
        now += dt;
        if (esc.sample(down, x, y, now, downs)) { r.escape(); escaped = true; }
        r.present(c(), now, down, x, y, false, esc, downs);
    }
    bool tap(uieng::Hit& h) { return r.takeListTap(c(), h); }
    int scroll() { const int d = r.takeScroll(); sc.pageLo += d; sc.pageHi += d; return d; }   // the device re-projects
};
static int rowY(int row) { return 96 + row * 44 + 20; }

static void slow_drag_never_escapes() {
    RH h; h.press(200, rowY(2));
    int moved = 0;
    for (int t = 0; t < 200; ++t) { h.pass(true, 200, rowY(2) - t); moved += h.scroll(); }   // 1 px per 20 ms for 4 s
    h.pass(false, -1, -1);
    uieng::Hit hit{};
    expect(moved == 4 && !h.escaped && !h.tap(hit), "slow_drag_never_escapes: 199 px up -> 4 rows (" + std::to_string(moved) + "), no escape, no tap");
}
static void still_hold_escapes_no_tap() {
    RH h; h.press(200, rowY(0));
    for (int t = 0; t < 160; ++t) h.pass(true, 200, rowY(0));
    h.pass(false, -1, -1);
    uieng::Hit hit{};
    expect(h.escaped && !h.tap(hit) && h.r.screen() == builtin.screenFor(v2theme::C_MENU), "still_hold_escapes_no_tap: 3 s still on a row: the way out, the lift taps nothing");
}
static void unsampled_tap_opens_row() {
    RH h;
    const bool mine = h.press(200, rowY(2));
    h.pass(false, -1, -1);
    uieng::Hit hit{}, again{};
    const bool one = h.tap(hit);
    expect(mine && one && !h.tap(again) && hit.action == uieng::Action::OpenDeviceDetail && hit.payload == 2 && !strcmp(hit.key, codfix::KEYS[2]) &&
           !strcmp(hit.slot, "v2-row"), "unsampled_tap_opens_row: one OpenDeviceDetail, row 2, its key, exactly once");
}
static void fast_double_tap() {
    RH h;
    h.press(200, rowY(0)); h.pass(true, 200, rowY(0));
    h.press(200, rowY(1)); h.pass(true, 200, rowY(1));
    uieng::Hit a{}, b{};
    const bool first = h.tap(a);
    h.pass(false, -1, -1);
    const bool second = h.tap(b);
    expect(first && second && a.payload == 0 && b.payload == 1, "fast_double_tap: the first press ends as a tap on row 0, the second on row 1");
}
static void key_snapshot() {
    RH h;
    h.press(200, rowY(0)); h.pass(true, 200, rowY(0));
    std::swap(h.rows[0], h.rows[2]);              // the list reorders under the finger
    h.pass(false, -1, -1);
    uieng::Hit hit{};
    expect(h.tap(hit) && !strcmp(hit.key, codfix::KEYS[0]), "key_snapshot: the key pressed opens, even after a reorder");
}
static void screen_change_cancels() {
    RH h;
    h.press(200, rowY(0)); h.pass(true, 200, rowY(0));
    h.r.go(T.screenFor(v2theme::C_MENU));
    h.pass(false, -1, -1);
    uieng::Hit hit{};
    expect(!h.tap(hit), "screen_change_cancels: go between press and lift: nothing");
}
static void press_outside_list() {
    RH h;
    expect(!h.press(200, 60) && !h.press(420, 150), "press_outside_list: listPress is false off the list");
    uieng::HitList hl;
    h.r.hits(hl, false);
    bool listHit = false;
    for (int i = 0; i < hl.count; ++i) listHit |= hl.items[i].rect.x == 8 && hl.items[i].rect.y == 96 && hl.items[i].rect.w == 380;
    expect(!listHit && hl.count == 1, "press_outside_list: the list is not in the hit list (the filter button is)");
    v2run::Runner fb; fb.begin(&T, &builtin); fb.go(T.screenFor(v2theme::C_CODEX));
    v2data::Ctx d = h.c();
    fb.present(d, 1, false, -1, -1, true, h.esc, 0);
    expect(!fb.listPress(200, rowY(0), d), "press_outside_list: in the v1-chrome fallback the list owns no press");
}
static void drag_leaves_list() {
    RH h; h.press(200, rowY(0));
    int moved = 0;
    for (int y = rowY(0); y > 10; y -= 5) { h.pass(true, 200, y); moved += h.scroll(); }
    h.pass(false, -1, -1);
    uieng::Hit hit{};
    expect(moved >= 2 && !h.tap(hit), "drag_leaves_list: past the list's top it still scrolls (" + std::to_string(moved) + "), the lift taps nothing");
}
static void scroll_clamps() {
    RH h;   // offset 0, 14 in the list, 3 shown: at most 11
    h.press(200, rowY(2));
    int moved = 0;
    for (int k = 0; k < 4; ++k) { h.pass(true, 200, rowY(2) - 150 * (k + 1)); moved += h.scroll(); }   // 600 px: 13 rows wanted
    h.pass(false, -1, -1);
    expect(moved == 11, "scroll_clamps: a long drag stops at total - shown (" + std::to_string(moved) + ")");
}
static int blockOf(const v2theme::Theme& t, int s, uint8_t kind, uint8_t arg) {
    const v2theme::Screen& sc = t.screens[s];
    for (int i = 0; i < sc.n; ++i) if (t.blocks[sc.first + i].tap.kind == kind && t.blocks[sc.first + i].tap.arg == arg) return i;
    return -1;
}
static void filter_sets_context() {
    RH h;
    uieng::Hit hit{};
    const int b = blockOf(T, h.r.screen(), v2nav::ACT_FILTER, 2);
    expect(b >= 0 && h.r.tap(b, h.c(), hit) && h.r.context().filter == 2, "filter_sets_context: filter:ble sets the context's filter");
}
static void context_follows_scene_filter() {
    RH h;
    h.sc.filter = codr::F_LOCATED;
    h.pass(false, -1, -1);
    expect(h.r.context().filter == codr::F_LOCATED, "context_follows_scene_filter: the scene's filter overwrites it at each present");
}
static void open_sets_selected() {
    RH h;
    expect(!h.r.context().hasSel, "open_sets_selected: no selection at first");
    h.press(200, rowY(1)); h.pass(false, -1, -1);
    uieng::Hit hit{};
    h.tap(hit);
    const v2ctx::Context& c = h.r.context();
    expect(c.hasSel && !strcmp(c.selKey, codfix::KEYS[1]) && !strcmp(c.selName, "cafe-guest") && c.selBand == 1 && c.selKind == v2data::S_CODEX_ROWS,
           "open_sets_selected: key, name, band of the opened row");
    expect(h.r.listRows() == 3, "open_sets_selected: listRows is the list's 3 visible rows");
}

// ---- stage 4b: Omens' and Files' rows (plan decisions 1, 3, 8; review focus 2, 3) ----
static v2theme::Theme OF;
// One engine screen of OF, its scene, and the device's state the scene is projected from (Omens' offset).
struct OFH {
    v2run::Runner r;
    omnr::OmenScene om = v2omf::omens(v2omf::O_LIST3);
    flsr::FilesScene fs = v2omf::files(v2omf::F_LIST3);
    bool files;
    int omenOff = 0;
    v2esc::Detector esc;
    uint32_t now = 10000, downs = 0;
    explicit OFH(bool onFiles) : files(onFiles) {
        r.begin(&OF, &builtin);
        r.go(OF.screenFor(files ? v2theme::C_FILES : v2theme::C_OMENS));
        pass(false, -1, -1);
    }
    v2data::Ctx c() { v2data::Ctx d{}; if (files) d.sc.files = &fs; else { d.sc.omens = &om; d.omenOffset = omenOff; } return d; }
    bool press(int x, int y) { ++downs; return r.listPress(x, y, c()); }
    void pass(bool down, int x, int y) { now += 20; r.present(c(), now, down, x, y, false, esc, downs); }
    bool tap(uieng::Hit& h) { return r.takeListTap(c(), h); }
    // The screen's "v2" hit on block b (screen-relative) as the hit list holds it now, or -1 (not in the list).
    int payloadOf(int b) {
        uieng::HitList hl; r.hits(hl, false);
        for (int i = 0; i < hl.count; ++i) if (!strcmp(hl.items[i].slot, "v2") && (hl.items[i].payload & 0xFF) == b) return hl.items[i].payload;
        return -1;
    }
};
static int omenY(int row) { return 84 + row * 44 + 20; }
static int fileY(int row) { return 52 + row * 44 + 20; }
// The block on OF's screen s whose on_tap is kind (arg) and whose "when" is mode (negated or not).
static int ofBlock(int s, uint8_t kind, uint8_t arg, bool modeOn) {
    const v2theme::Screen& sc = OF.screens[s];
    for (int i = 0; i < sc.n; ++i) {
        const v2theme::Block& b = OF.blocks[sc.first + i];
        if (b.tap.kind == kind && b.tap.arg == arg && b.mode != v2data::M_NONE && b.modeNot != modeOn) return i;
    }
    return -1;
}

static void omen_row_opens_by_id() {
    OFH h(false);
    const bool mine = h.press(200, omenY(1));
    h.pass(true, 200, omenY(1));
    uieng::Hit hit{};
    const bool early = h.tap(hit);
    h.pass(false, -1, -1);
    const bool one = h.tap(hit);
    expect(mine && !early && one && hit.action == uieng::Action::AlertOpen && hit.payload == 1 && hit.key && !strcmp(hit.key, "2") && !strcmp(hit.slot, "v2-row"),
           "omen_row_opens_by_id: row 1 -> AlertOpen, payload 1, key \"2\" (the alert id), on lift");
    expect(h.r.screen() == OF.screenFor(v2theme::C_OMENS) && !h.r.context().hasSel, "omen_row_opens_by_id: the runner stays on Omens; the Codex selection is untouched");
    OFH t(false);
    t.om = v2omf::omens(v2omf::O_TEST_FIRST);
    t.pass(false, -1, -1);
    t.press(200, omenY(0)); t.pass(false, -1, -1);
    uieng::Hit th{};
    expect(t.tap(th) && th.action == uieng::Action::AlertOpen && !strcmp(th.key, "7"), "omen_row_opens_by_id: the test row opens by its id \"7\"");
}
static void file_row_selects_on_lift() {
    OFH h(true);
    h.press(200, fileY(1));
    h.pass(true, 200, fileY(1));
    uieng::Hit hit{};
    const bool early = h.tap(hit);
    h.pass(false, -1, -1);
    const bool one = h.tap(hit);
    expect(!early && one && hit.action == uieng::Action::FileSelect && hit.payload == 1 && hit.key && !strcmp(hit.key, "1") &&
           v2run::fileSelectIndex(hit, 0, 3) == 1, "file_row_selects_on_lift: row 1 -> FileSelect payload 1, key \"1\", on lift; the device selects 1");
    OFH n(true);
    n.fs = v2omf::files(v2omf::F_NINE_AT_6);
    n.pass(false, -1, -1);
    n.press(200, fileY(2)); n.pass(false, -1, -1);
    uieng::Hit nh{};
    expect(n.tap(nh) && nh.payload == 2 && !strcmp(nh.key, "8") && v2run::fileSelectIndex(nh, 6, 9) == 8,
           "file_row_selects_on_lift: 9 files at offset 6, row 2 -> key \"8\", the device selects 8");
}
static void select_after_page() {
    OFH h(true);
    h.fs.total = 9;
    h.pass(false, -1, -1);
    h.press(200, fileY(1)); h.pass(true, 200, fileY(1));
    h.fs.firstIndex = 3;                          // the device paged between touch-down and lift
    h.pass(true, 200, fileY(1));
    h.pass(false, -1, -1);
    uieng::Hit hit{};
    const bool got = h.tap(hit);
    expect(got && hit.action == uieng::Action::FileSelect && v2run::fileSelectIndex(hit, 3, 9) < 0 && v2run::fileSelectIndex(hit, 0, 9) == 1, "select_after_page: a page between down and lift: the lift's FileSelect (key 1) selects nothing at offset 3");
}
static void select_after_shrink() {
    OFH h(true);
    h.fs = v2omf::files(v2omf::F_NINE_AT_6);
    h.pass(false, -1, -1);
    h.press(200, fileY(2)); h.pass(true, 200, fileY(2));
    h.fs.total = 7; h.fs.nRows = 1;               // a rescan: 7 files, row 8 gone; the offset is still 6
    h.pass(true, 200, fileY(2));
    h.pass(false, -1, -1);
    uieng::Hit hit{};
    const bool got = h.tap(hit);
    expect(got && !strcmp(hit.key, "8") && v2run::fileSelectIndex(hit, 6, 7) < 0, "select_after_shrink: filesN drops to 7 under index 8: the lift's FileSelect selects nothing");
    uieng::Hit bad{"v2-row", {}, uieng::Action::FileSelect, 1, "x1", ""}, none{"v2-row", {}, uieng::Action::FileSelect, 1, nullptr, ""};
    uieng::Hit big{"v2-row", {}, uieng::Action::FileSelect, 1, "99999999999", ""}, neg{"v2-row", {}, uieng::Action::FileSelect, -1, "0", ""};
    expect(v2run::fileSelectIndex(bad, 0, 9) < 0 && v2run::fileSelectIndex(none, 0, 9) < 0 && v2run::fileSelectIndex(big, 0, 9) < 0 &&
           v2run::fileSelectIndex(neg, 1, 9) < 0, "select_after_shrink: a malformed, missing, huge key or a negative payload selects nothing");
}
static void mode_flip_cancels_press() {
    OFH h(false);
    h.press(200, omenY(0)); h.pass(true, 200, omenY(0));
    h.om = v2omf::omens(v2omf::O_DETAIL_P1);    // the detail opens under the finger
    h.pass(true, 200, omenY(0));
    h.pass(false, -1, -1);
    uieng::Hit hit{};
    expect(!h.tap(hit) && !h.press(200, omenY(0)), "mode_flip_cancels_press: a list press ends with the mode flip; the hidden list takes no new press");
    OFH f(true);
    const int del = ofBlock(f.r.screen(), v2nav::ACT_FILES_DELETE, 0, false), yes = ofBlock(f.r.screen(), v2nav::ACT_FILES_YES, 0, true);
    const int pDel = f.payloadOf(del);
    f.fs = v2omf::files(v2omf::F_CONFIRM64);     // DELETE committed: the confirm appears where the finger is
    f.pass(true, 420, 240);
    uieng::Hit o{};
    const bool stale = f.r.tapHit(pDel, f.c(), o);
    const int pYes = f.payloadOf(yes);
    f.pass(false, -1, -1);
    const bool fresh = pYes >= 0 && f.r.tapHit(pYes, f.c(), o) && o.action == uieng::Action::FileConfirmYes;
    expect(pDel >= 0 && !stale && fresh, "mode_flip_cancels_press: a DELETE hit taken before the confirm does nothing; YES from the new hit list does");
    f.fs = v2omf::files(v2omf::F_LIST3);
    f.pass(false, -1, -1);
    const int pYesOld = pYes;
    f.fs = v2omf::files(v2omf::F_CONFIRM64);
    f.pass(false, -1, -1);
    expect(!f.r.tapHit(pYesOld, f.c(), o), "mode_flip_cancels_press: confirm -> list -> confirm: a YES hit from the first confirm does nothing");
}

// ---- stage 5: Mesh's and Domain's taps (plan decisions 6-8; review focus 1-4) ----
static v2theme::Theme MD5, DM5;
// Mesh: v1's command rects, NETWORK and ENROLL in the same rect (ENROLL appears where the finger is, review focus 2), plus a
// SCANNING and an ENROLL with no "when" (a theme that shows them on every page: they reach only what v1's hits reach).
static std::string meshTouchBlocks() {
    const std::string N = ",\"when\":\"mesh.node\"}", W = ",\"when\":\"mesh.network\"}", NW = ",\"when\":\"!mesh.network\"}";
    return "{\"type\":\"button\",\"rect\":[8,52,44,44],\"label\":\"<\",\"on_tap\":\"mesh:prev\"},"
           "{\"type\":\"button\",\"rect\":[428,52,44,44],\"label\":\">\",\"on_tap\":\"mesh:next\"},"
           "{\"type\":\"value\",\"rect\":[56,60,300,10],\"source\":\"mesh.title\"},"
           "{\"type\":\"para\",\"rect\":[8,100,464,56],\"source\":\"mesh.lines\",\"scale\":1,\"text_x\":4,\"line_h\":12,\"lines\":4" + N +
           ",{\"type\":\"button\",\"rect\":[8,224,116,44],\"label\":\"SCANNING\",\"on_tap\":\"mesh:scanning\"" + N +
           ",{\"type\":\"button\",\"rect\":[128,224,116,44],\"label\":\"CONNECTION\",\"on_tap\":\"mesh:connection\"" + N +
           ",{\"type\":\"button\",\"rect\":[248,224,104,44],\"label\":\"FLEET\",\"on_tap\":\"open:fleet\"}"
           ",{\"type\":\"button\",\"rect\":[356,224,116,44],\"label\":\"NETWORK\",\"on_tap\":\"mesh:network\"" + NW +
           ",{\"type\":\"button\",\"rect\":[356,224,116,44],\"label\":\"ENROLL\",\"on_tap\":\"mesh:enroll\"" + W +
           ",{\"type\":\"button\",\"rect\":[244,160,116,44],\"label\":\"RESET\",\"on_tap\":\"mesh:reset\"" + W +
           ",{\"type\":\"button\",\"rect\":[356,272,116,44],\"label\":\"BACK\",\"on_tap\":\"mesh:network\"" + W +
           ",{\"type\":\"button\",\"rect\":[8,160,116,44],\"label\":\"SCAN*\",\"on_tap\":\"mesh:scanning\"}"
           ",{\"type\":\"button\",\"rect\":[128,160,112,44],\"label\":\"ENROLL*\",\"on_tap\":\"mesh:enroll\"}";
}
static std::string domainTouchBlocks() {
    return "{\"type\":\"list\",\"rect\":[8,96,312,168],\"source\":\"domain.rows\",\"row_h\":56,\"on_tap\":\"open\",\"rows\":"
           "[{\"kind\":\"text\",\"rect\":[8,4,290,7],\"field\":\"label\"}]},"
           "{\"type\":\"map\",\"rect\":[328,52,144,168]},"
           "{\"type\":\"value\",\"rect\":[372,230,56,10],\"source\":\"domain.range\"},"
           "{\"type\":\"button\",\"rect\":[328,224,44,44],\"label\":\"IN\",\"on_tap\":\"range:-\"},"
           "{\"type\":\"button\",\"rect\":[428,224,44,44],\"label\":\"OUT\",\"on_tap\":\"range:+\"}";
}
// The device's Mesh and Domain state the scenes are projected from, applied as engine_adapter.cpp applies a hit (MeshPage:
// meshNavigate over the node count; the router's enroll / reset requests; RangeStep: rangeIndexStep).
struct MDH {
    v2run::Runner r;
    bool domain;
    mshr::MeshScene ms = v2md::mesh(v2md::MS_HANDHELD);
    domr::DomainScene ds = v2md::domain(v2md::DS_ROWS3);
    int page = 0, rangeIdx = 4;   // 250 M
    bool enroll = false, reset = false;
    v2esc::Detector esc;
    uint32_t now = 10000, downs = 0;
    explicit MDH(bool onDomain) : domain(onDomain) {
        const v2theme::Theme& t = domain ? DM5 : MD5;
        r.begin(&t, &builtin);
        r.go(t.screenFor(domain ? v2theme::C_DOMAIN : v2theme::C_MESH));
        sync();
        pass(false, -1, -1);
    }
    void sync() { ms.page = (uint8_t)page; ds.rangeM = domr::rangeAt(rangeIdx); }
    v2data::Ctx c() { v2data::Ctx d{}; if (domain) d.sc.domain = &ds; else d.sc.mesh = &ms; return d; }
    bool press(int x, int y) { ++downs; return r.listPress(x, y, c()); }
    void pass(bool down, int x, int y) { now += 20; r.present(c(), now, down, x, y, false, esc, downs); }
    bool tap(uieng::Hit& h) { return r.takeListTap(c(), h); }
    // The topmost "v2" hit at (x,y) in the hit list as it is now, or -1.
    int payloadAt(int x, int y) {
        uieng::HitList hl; r.hits(hl, false);
        for (int i = 0; i < hl.count; ++i) {
            const uieng::Rect& q = hl.items[i].rect;
            if (!strcmp(hl.items[i].slot, "v2") && x >= q.x && x < q.x + q.w && y >= q.y && y < q.y + q.h) return hl.items[i].payload;
        }
        return -1;
    }
    // Commit the tap at (x,y): the runner's hit, applied to the device state; false = nothing fired.
    bool fire(int x, int y, uieng::Hit& out) {
        const int p = payloadAt(x, y);
        if (p < 0 || !r.tapHit(p, c(), out)) return false;
        uinav::Router rt;
        const uinav::Requests rq = rt.dispatch(out);
        if (out.action == uieng::Action::MeshPage) page = uieng::meshNavigate(page, ms.nRows, out.payload);
        if (out.action == uieng::Action::RangeStep) rangeIdx = domr::rangeIndexStep(rangeIdx, out.payload);
        enroll |= rq.meshEnroll; reset |= rq.meshReset;
        sync();
        return true;
    }
    int block(v2data::Src src) const {
        const v2theme::Theme& t = domain ? DM5 : MD5;
        const v2theme::Screen& sc = t.screens[r.screen()];
        for (int i = 0; i < sc.n; ++i) if (t.blocks[sc.first + i].source == src && t.blocks[sc.first + i].type != v2theme::B_BUTTON) return i;
        return -1;
    }
};
// The rect's centre of the v1 Mesh hit named slot (uieng::meshHits at page/nodes), or false when v1 lists none there.
static bool v1MeshHit(int page, int nodes, const char* slot, uieng::Hit& out) {
    const uieng::HitList h = uieng::meshHits(480, 320, page, nodes);
    for (int i = 0; i < h.count; ++i) if (!strcmp(h.items[i].slot, slot)) { out = h.items[i]; return true; }
    return false;
}

static void mesh_actions_navigate() {
    using A = uieng::Action;
    struct Cmd { const char* name; int x, y; const char* v1slot; };
    const Cmd cmds[] = {{"mesh:prev", 30, 74, "node-previous"}, {"mesh:next", 450, 74, "mesh-page"}, {"mesh:scanning", 60, 246, "node-scanning"},
                        {"mesh:connection", 180, 246, "node-connection"}, {"mesh:network", 410, 246, "node-network"},
                        {"mesh:enroll", 410, 246, "enroll"}, {"mesh:reset", 300, 182, "reset"}};
    const int pages[] = {0, 1, 2, 3, 4, 255, 9};   // handheld, node 1 and 2 scanning / connection, network, and a page past the nodes
    int bad = 0, checked = 0;
    for (int nodes : {0, 2}) for (int p0 : pages) for (const Cmd& k : cmds) {
        MDH h(false);
        h.ms = v2md::mesh(nodes ? v2md::MS_HANDHELD : v2md::MS_COORD_NONE);
        h.page = p0; h.sync(); h.pass(false, -1, -1);
        uieng::Hit want{}, got{};
        const bool v1 = v1MeshHit(p0, nodes, k.v1slot, want);
        const bool netPage = uieng::meshPage(p0, nodes) == uieng::MESH_NETWORK_PAGE;
        const bool v2 = !strcmp(k.name, "mesh:network") && netPage ? h.fire(410, 294, got) : h.fire(k.x, k.y, got);   // BACK: NETWORK on the network page
        // Where v1 lists the hit, the action fires as v1's (same action, payload, slot) and lands on meshNavigate's page;
        // where v1 does not, no command of that name fires (ENROLL's rect holds NETWORK off the network page: skip it).
        bool ok;
        if (v1) ok = v2 && got.action == want.action && got.payload == want.payload && !strcmp(got.slot, want.slot) &&
                     (want.action != A::MeshPage || h.page == uieng::meshNavigate(p0, nodes, want.payload)) &&
                     h.enroll == (want.action == A::MeshEnroll) && h.reset == (want.action == A::MeshResetNet);
        else ok = !v2 || strcmp(got.slot, k.v1slot);
        ++checked;
        if (!ok) { ++bad; printf("    %s at page %d, %d nodes: v1 %d, v2 %d (action %d payload %d)\n", k.name, p0, nodes, v1, v2, (int)got.action, got.payload); }
    }
    expect(bad == 0 && checked == 2 * 7 * 7, "mesh_actions_navigate: each mesh:* command over 7 pages x {0, 2} nodes is v1's hit (meshNavigate's page, "
           "enroll / reset requests) or nothing where v1 has none (" + std::to_string(bad) + " of " + std::to_string(checked) + " differ)");
    // The SCAN* / ENROLL* blocks with no "when": they reach only what v1 reaches on that page.
    MDH n(false);
    n.page = 255; n.sync(); n.pass(false, -1, -1);
    uieng::Hit o{};
    const bool scanOnNet = n.fire(60, 182, o);
    const bool enrollOnNet = n.fire(184, 182, o) && o.action == A::MeshEnroll && n.enroll;
    n.page = 1; n.enroll = false; n.sync(); n.pass(false, -1, -1);
    const bool enrollOnNode = n.fire(184, 182, o);
    const bool scanOnNode = n.fire(60, 182, o) && o.action == A::MeshPage && o.payload == 2;
    n.page = 0; n.sync(); n.pass(false, -1, -1);
    const bool scanOnHand = n.fire(60, 182, o);
    expect(!scanOnNet && enrollOnNet && !enrollOnNode && !n.enroll && scanOnNode && !scanOnHand,
           "mesh_actions_navigate: an always-shown mesh:scanning fires on a node page only, mesh:enroll on the network page only");
}

static void open_fleet() {
    MDH h(false);
    uieng::Hit o{}, want{};
    const bool fired = h.fire(300, 246, o);
    const bool v1 = v1MeshHit(0, 2, "node-tune", want);
    expect(fired && v1 && o.action == want.action && o.payload == want.payload && !strcmp(o.slot, want.slot),
           "open_fleet: open:fleet is v1's node-tune hit (Nav Attune, slot \"node-tune\": the adapter's ATTUNE > NODES tab)");
    uinav::Router rt;
    rt.dispatch(o);
    const bool follows = rt.screen() == uinav::Screen::Attune && h.r.follow(rt.screen());
    expect(follows && h.r.screen() == MD5.screenFor(v2theme::C_ATTUNE), "open_fleet: the router moves to Attune and the runner follows it to the attune screen");
}

static void mesh_node_vanishes() {
    using A = uieng::Action;
    MDH h(false);
    h.page = 4; h.sync(); h.pass(false, -1, -1);   // node 2, connection
    const int title = h.block(v2data::S_MESH_TITLE), lines = h.block(v2data::S_MESH_LINES);
    const int pScan = h.payloadAt(60, 246);
    const bool onNode = pScan >= 0 && strstr(h.r.state(title).text, "NODE") != nullptr;
    int y0 = 320, y1 = 0;
    while (h.r.pending()) { const auto sl = h.r.nextSlice(1000); if (sl.done) break; }
    h.ms.nRows = 1;                                 // node 2 drops off; the device's page is still 4
    h.pass(false, -1, -1);
    const bool clamped = !strcmp(h.r.state(title).text, "THIS HANDHELD") && h.payloadAt(60, 246) < 0;
    while (h.r.pending()) { const auto sl = h.r.nextSlice(1000); y0 = std::min(y0, sl.y0); y1 = std::max(y1, sl.y1); if (sl.done) break; }
    expect(onNode && clamped && y0 <= 100 && y1 >= 156, "mesh_node_vanishes: node 2 drops under its page: the page clamps to the handheld (v1 meshPage), "
           "the node modes go, the node lines' rect repaints (rows " + std::to_string(y0) + "-" + std::to_string(y1) + ")");
    uieng::Hit o{};
    expect(!h.r.tapHit(pScan, h.c(), o), "mesh_node_vanishes: a SCANNING hit taken on the node page does nothing after the clamp");
    expect(h.fire(450, 74, o) && o.action == A::MeshPage && h.page == uieng::meshNavigate(4, 1, 1) && h.page == 1,
           "mesh_node_vanishes: NEXT from the clamped page goes to node 1 (meshNavigate from page 4 over 1 node)");
    h.ms = v2md::mesh(v2md::MS_COORD_NONE);         // MESHDEMO 0: no nodes at all
    h.page = 2; h.sync(); h.pass(false, -1, -1);
    expect(!strcmp(h.r.state(title).text, "THIS HANDHELD") && lines >= 0 && !v2draw::shownUnder(MD5, MD5.screens[h.r.screen()].first + lines, v2draw::modeBits(h.c())),
           "mesh_node_vanishes: with no nodes a node page shows the handheld; no node lines are shown");
}

static void mesh_mode_flip_cancels_press() {
    using A = uieng::Action;
    MDH h(false);
    h.page = 1; h.sync(); h.pass(false, -1, -1);
    const int pNet = h.payloadAt(410, 246);
    h.pass(true, 410, 246);
    uieng::Hit o{};
    const bool net = h.r.tapHit(pNet, h.c(), o) && o.action == A::MeshPage && o.payload == 4;
    h.page = uieng::meshNavigate(h.page, h.ms.nRows, 4); h.sync();   // NETWORK committed: ENROLL appears where the finger is
    h.pass(true, 410, 246);
    const bool again = h.r.tapHit(pNet, h.c(), o);
    h.pass(false, -1, -1);
    expect(net && h.page == 255 && !again && !h.enroll, "mesh_mode_flip_cancels_press: the NETWORK hit fires once; replayed after the flip it does nothing (no enroll)");
    const int pEnroll = h.payloadAt(410, 246);
    expect(pEnroll >= 0 && pEnroll != pNet && h.fire(410, 246, o) && o.action == A::MeshEnroll && h.enroll,
           "mesh_mode_flip_cancels_press: ENROLL fires only from a new press on the new hit list");
}

static void domain_open_after_reorder() {
    using A = uieng::Action;
    auto rowY = [](int row) { return 96 + row * 56 + 28; };
    MDH h(true);
    const bool mine = h.press(100, rowY(1));
    h.pass(true, 100, rowY(1));
    static domr::DomRow swapped[3];
    swapped[0] = h.ds.rows[1]; swapped[1] = h.ds.rows[0]; swapped[2] = h.ds.rows[2];   // a rescan reorders the list under the finger
    h.ds.rows = swapped;
    h.pass(false, -1, -1);
    uieng::Hit o{};
    const bool got = h.tap(o);
    expect(mine && got && o.action == A::OpenDeviceDetail && o.key && !strcmp(o.key, "w:112233445566") && !strcmp(o.slot, "v2-row"),
           "domain_open_after_reorder: the lift opens the row it went down on (ROUTER-5G) by key, not the row now under the finger");
    expect(h.r.context().hasSel && !strcmp(h.r.context().selName, "ROUTER-5G") && h.r.context().selBand == 1 && h.r.context().selKind == v2data::S_DOMAIN_ROWS,
           "domain_open_after_reorder: the selection names the opened row (selected.name / selected.band on Detail)");
    MDH s(true);
    s.press(100, rowY(2)); s.pass(true, 100, rowY(2));
    s.ds.nRows = 1;                                  // the list shrinks under the finger
    s.pass(false, -1, -1);
    uieng::Hit k{};
    expect(s.tap(k) && k.key && !strcmp(k.key, "b:665544332211"), "domain_open_after_reorder: a shrink keeps the key it went down on (Detail resolves it, or shows nothing)");
    MDH e(true);
    e.ds = v2md::domain(v2md::DS_DEMO2);
    e.pass(false, -1, -1);
    e.press(100, rowY(2)); e.pass(true, 100, rowY(2)); e.pass(false, -1, -1);
    uieng::Hit n{};
    expect(!e.tap(n), "domain_open_after_reorder: a press below the rows opens nothing");
}

static void range_clamps() {
    using A = uieng::Action;
    for (int end = 0; end < 2; ++end) {
        MDH h(true);
        h.rangeIdx = end ? domr::kNRanges - 1 : 0; h.sync();
        h.pass(false, -1, -1);
        while (h.r.pending()) { const auto sl = h.r.nextSlice(1000); if (sl.done) break; }
        const int vb = h.block(v2data::S_DOMAIN_RANGE);
        char label[32]; snprintf(label, sizeof label, "%s", h.r.state(vb).text);
        const int bx = end ? 450 : 350;
        h.pass(true, bx, 246);                       // the press look (the button's own rows, once)
        while (h.r.pending()) { const auto sl = h.r.nextSlice(1000); if (sl.done) break; }
        uieng::Hit o{};
        const bool fired = h.fire(bx, 246, o) && o.action == A::RangeStep && o.payload == (end ? 1 : -1) && !strcmp(o.slot, end ? "range-plus" : "range-minus");
        const bool same = h.rangeIdx == (end ? domr::kNRanges - 1 : 0);
        h.pass(false, -1, -1);                       // the lift: the button's look comes back
        while (h.r.pending()) { const auto sl = h.r.nextSlice(1000); if (sl.done) break; }
        int storm = 0;
        for (int i = 0; i < 5; ++i) { h.pass(false, -1, -1); storm += h.r.pending(); }
        char want[16]; snprintf(want, sizeof want, "%dM", domr::rangeAt(end ? domr::kNRanges - 1 : 0));
        expect(fired && same && !strcmp(label, want) && !strcmp(h.r.state(vb).text, want) && storm == 0,
               std::string("range_clamps: ") + (end ? "+ at the largest" : "- at the smallest") + " is v1's RangeStep, clamps (rangeIndexStep), the label stays " + want +
               ", and no frame follows (" + std::to_string(storm) + " pending)");
    }
    MDH m(true);
    uieng::Hit o{};
    const bool up = m.fire(450, 246, o) && m.rangeIdx == 5;
    m.pass(false, -1, -1);
    expect(up && !strcmp(m.r.state(m.block(v2data::S_DOMAIN_RANGE)).text, "500M"), "range_clamps: + from 250M steps to 500M");
}

// Stage 5 Task 7 fix: the built-in Domain's body taps (header, range, rows) equal uieng::domainHits as the device builds its
// context (engine_adapter.cpp: hasFix = rows exist, rowKeys = the rows' keys; matchKey is never set for Domain), as a set of
// rect + action + payload + key, in every fixture state. v1 gates row hits on that hasFix, not on the GPS fix: historic located
// rows stay tappable without a fix, and with no rows (fix or not) there is no row hit.
static void builtin_domain_hits_match_v1() {
    using v2md::DomainState;
    int bad = 0, states = 0;
    auto desc = [](const uieng::Hit& h) {
        char b[160]; snprintf(b, sizeof b, "%d,%d,%d,%d a%d p%d k%s", h.rect.x, h.rect.y, h.rect.w, h.rect.h, (int)h.action, h.payload, h.key ? h.key : "-");
        return std::string(b);
    };
    for (int k = 0; k < v2md::DS_N; ++k) {
        domr::DomainScene sc = v2md::domain((DomainState)k);
        const char* keys[8]; for (int i = 0; i < sc.nRows && i < 8; ++i) keys[i] = sc.rows[i].key;
        uieng::HitCtx ctx;
        ctx.hasFix = sc.nRows > 0; ctx.rowKeys = keys; ctx.nRowKeys = sc.nRows; ctx.matchKey = nullptr;
        const uieng::HitList v1 = uieng::domainHits(480, 320, ctx);
        std::vector<std::string> a, b;
        for (int i = 0; i < v1.count; ++i) if (v1.items[i].rect.y >= 52 && v1.items[i].rect.y < 268) a.push_back(desc(v1.items[i]));
        v2run::Runner r; r.begin(&builtin, &builtin); r.go(builtin.screenFor(v2theme::C_DOMAIN));
        v2esc::Detector esc; uint32_t now = 10000, downs = 0;
        v2data::Ctx d{}; d.sc.domain = &sc;
        r.present(d, now, false, -1, -1, false, esc, downs);
        uieng::HitList h; r.hits(h, false);
        for (int i = 0; i < h.count; ++i) {   // the blocks' taps in the body (the list's rows go through the lift below)
            const uieng::Rect q = h.items[i].rect; uieng::Hit out{};
            if (q.y < 52 || q.y >= 268 || strcmp(h.items[i].slot, "v2") || !r.tapHit(h.items[i].payload, d, out)) continue;
            out.rect = q; b.push_back(desc(out));
        }
        for (int row = 0; row < 3; ++row) {
            v2run::Runner r2; r2.begin(&builtin, &builtin); r2.go(builtin.screenFor(v2theme::C_DOMAIN));
            now = 10000; downs = 0; r2.present(d, now, false, -1, -1, false, esc, downs);
            const int y = 96 + row * 56 + 28;
            ++downs; r2.listPress(100, y, d);
            now += 20; r2.present(d, now, true, 100, y, false, esc, downs);
            now += 20; r2.present(d, now, false, -1, -1, false, esc, downs);
            uieng::Hit out{};
            if (r2.takeListTap(d, out)) b.push_back(desc(out));
        }
        std::sort(a.begin(), a.end()); std::sort(b.begin(), b.end());
        ++states;
        if (a != b) {
            ++bad;
            printf("    state %s: v1 %zu hits, v2 %zu\n", v2md::domainName((DomainState)k), a.size(), b.size());
            for (auto& x : a) if (!std::binary_search(b.begin(), b.end(), x)) printf("      only v1: %s\n", x.c_str());
            for (auto& x : b) if (!std::binary_search(a.begin(), a.end(), x)) printf("      only v2: %s\n", x.c_str());
        }
    }
    expect(bad == 0, "builtin_domain_hits_match_v1: taps equal domainHits in " + std::to_string(states) + " states (no fix, fix with 0/1/3 rows, ranges, matchKey null)");
}

int main() {
    pal::setTheme(pal::TH_UMBRAVOX);
    tap_within_slop(); jitter_then_back_is_not_tap(); drag_rows(); direction_constant(); unsampled_tap(); fast_double_tap_tracker(); key_copied(); clamp_scroll();
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    if (!v2builtin::load(builtin, scratch.data(), scratch.size())) { printf("  FAIL builtin\n"); return 1; }
    char why[96];
    const std::string filter = "{\"type\":\"button\",\"rect\":[240,52,116,44],\"label\":\"BLE\",\"on_tap\":\"filter:ble\"}";
    if (!v2lfix::load(T, v2lfix::codexList() + "," + filter, v2lfix::echoList(), why)) { printf("  FAIL theme: %s\n", why); return 1; }
    slow_drag_never_escapes(); still_hold_escapes_no_tap(); unsampled_tap_opens_row(); fast_double_tap(); key_snapshot(); screen_change_cancels();
    press_outside_list(); drag_leaves_list(); scroll_clamps(); filter_sets_context(); context_follows_scene_filter(); open_sets_selected();
    if (!v2lfix::loadEngines(OF, {{"omens", v2omf::omensTouchBlocks()}, {"files", v2omf::filesTouchBlocks()}}, why)) { printf("  FAIL omens/files theme: %s\n", why); return 1; }
    omen_row_opens_by_id(); file_row_selects_on_lift(); select_after_page(); select_after_shrink(); mode_flip_cancels_press();
    if (!v2lfix::loadEngines(MD5, {{"mesh", meshTouchBlocks()}}, why)) { printf("  FAIL mesh theme: %s\n", why); return 1; }
    if (!v2lfix::loadEngines(DM5, {{"domain", domainTouchBlocks()}}, why)) { printf("  FAIL domain theme: %s\n", why); return 1; }
    mesh_actions_navigate(); open_fleet(); mesh_node_vanishes(); mesh_mode_flip_cancels_press(); domain_open_after_reorder(); range_clamps(); builtin_domain_hits_match_v1();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
