// Host test for ui/v2/gesture.h (the list press tracker) and the runner's list routing (ui/v2/runner.h/.cpp): drag by
// whole rows, tap on lift, the way out never fired by a drag, keys copied at touch-down. The escape Detector is
// sampled on the same inputs as the runner, as device/v2dev.cpp does. ASan/UBSan.
#include "../ui/v2/gesture.h"
#include "../ui/v2/runner.h"
#include "../ui/v2/builtin.h"
#include "codex_fixture.h"
#include "v2_list_fixture.h"
#include "v2_omens_files_fixture.h"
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
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
