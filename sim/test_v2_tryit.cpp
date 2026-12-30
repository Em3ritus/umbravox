// Host test for ui/v2/tryit.h (the designer's Try it driver): scripted touch samples, fed through the same press queue,
// list gesture, way out and router order as the board, reach the screens the runner tests expect; a device action is
// announced and changes nothing. ASan/UBSan.
#include "../ui/v2/tryit.h"
#include "../ui/v2/view.h"
#include "../ui/v2/builtin.h"
#include "v2_frames.h"
#include "v2_min_fixture.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
using v2try::Driver;
using v2try::Result;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

static v2theme::Theme B, EX;
static v2assets::Loaded EXA;
static bool haveEx = false;

struct Pt { int x, y; };
static Pt centre(const v2theme::Rect16& r) { return Pt{r.x + r.w / 2, r.y + r.h / 2}; }
static bool inside(const v2theme::Rect16& r, int x, int y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

// The topmost block on screen s with a tap or hold at (x,y) (the runner's hit list is topmost first: the last block wins), or -1.
static int topAt(const v2theme::Theme& t, int s, int x, int y) {
    const v2theme::Screen& sc = t.screens[s];
    for (int i = sc.n - 1; i >= 0; --i) {
        const v2theme::Block& b = t.blocks[sc.first + i];
        if ((b.tap.kind || b.hold.kind) && inside(b.r, x, y)) return i;
    }
    return -1;
}
// The first block on screen s whose tap is `kind` (and, for go, leads to `to`; -1: any), or -1.
static int blockWith(const v2theme::Theme& t, int s, uint8_t kind, int to = -1) {
    const v2theme::Screen& sc = t.screens[s];
    for (int i = 0; i < sc.n; ++i) {
        const v2theme::Block& b = t.blocks[sc.first + i];
        if (b.tap.kind == kind && (to < 0 || v2nav::target(t, s, b.tap) == to)) return i;
    }
    return -1;
}
static const v2theme::Block& blk(const v2theme::Theme& t, int s, int i) { return t.blocks[t.screens[s].first + i]; }
// A point on screen s that no tap, hold or list block covers.
static Pt blank(const v2theme::Theme& t, int s) {
    for (int y = 60; y < 270; y += 7)
        for (int x = 20; x < 460; x += 7) {
            bool hit = false;
            const v2theme::Screen& sc = t.screens[s];
            for (int i = 0; i < sc.n && !hit; ++i) {
                const v2theme::Block& b = t.blocks[sc.first + i];
                hit = (b.tap.kind || b.hold.kind || b.type == v2theme::B_LIST) && inside(b.r, x - 20, y - 20);
                hit |= (b.tap.kind || b.hold.kind || b.type == v2theme::B_LIST) && inside(b.r, x + 20, y + 20);
                hit |= (b.tap.kind || b.hold.kind || b.type == v2theme::B_LIST) && inside(b.r, x, y);
            }
            if (!hit) return Pt{x, y};
        }
    return Pt{-1, -1};
}

struct Rig {
    std::unique_ptr<Driver> d{new Driver()};
    uint32_t now = 1000;
    explicit Rig(const v2theme::Theme* t = &B, const v2draw::Assets* a = nullptr) { d->begin(t, &B, a, pal::TH_UMBRAVOX); }
    // A tap: down, then up 80 ms later at the same point; the first result that is not R_NONE.
    Result tap(int x, int y) {
        const Result a = d->step(now, true, x, y);
        now += 80;
        const Result b = d->step(now, false, x, y);
        now += 120;
        return a != v2try::R_NONE ? a : b;
    }
    Result tap(const Pt& p) { return tap(p.x, p.y); }
};

static void starts_on_start() {
    Rig r;
    const uint16_t* f = r.d->frame();
    bool varied = false;
    for (int i = 1; f && i < 480 * 320 && !varied; ++i) varied = f[i] != f[0];
    expect(r.d->screen() == B.start && f && varied && r.d->onBuiltin(), "starts_on_start: the built-in's start screen, a frame that is not one colour");
}

static void tap_follows_theme() {
    const int scan = B.start, menu = B.screenFor(v2theme::C_MENU);
    const int mb = blockWith(B, scan, v2nav::ACT_MENU);
    {   Rig r;
        const Result res = mb >= 0 ? r.tap(centre(blk(B, scan, mb).r)) : v2try::R_NONE;
        expect(res == v2try::R_MOVED && r.d->screen() == menu, "tap_follows_theme: Scan's MENU block moves to the menu screen");
    }
    int n = 0;
    bool all = true;
    for (int i = 0; i < B.screens[menu].n; ++i) {
        const v2theme::Block& b = blk(B, menu, i);
        if (b.tap.kind != v2nav::ACT_GO) continue;
        const Pt p = centre(b.r);
        if (topAt(B, menu, p.x, p.y) != i) continue;   // covered by a block above it
        const int to = v2nav::target(B, menu, b.tap);
        Rig r;
        r.tap(centre(blk(B, scan, mb).r));
        const Result res = r.tap(p);
        const bool ok = res == v2try::R_MOVED && r.d->screen() == to;
        if (!ok) printf("    menu block %d (go %s): result %d, screen %d, want %d\n", i, B.screens[to].id, (int)res, r.d->screen(), to);
        all &= ok; ++n;
    }
    expect(all && n >= 6, "tap_follows_theme: every menu go: block reaches its screen (" + std::to_string(n) + ")");
}

// Menu, then THEMES (a block screen with a back block): back() returns to the menu.
static void back_returns() {
    Rig r;
    const int menu = B.screenFor(v2theme::C_MENU);
    int themes = -1;
    for (int i = 0; i < B.nScreens; ++i) if (!strcmp(B.screens[i].id, "themes")) themes = i;
    r.tap(centre(blk(B, B.start, blockWith(B, B.start, v2nav::ACT_MENU)).r));
    const int go = blockWith(B, menu, v2nav::ACT_GO, themes);
    if (go >= 0) r.tap(centre(blk(B, menu, go).r));
    const bool moved = r.d->screen() == themes && r.d->canBack();
    r.d->back();
    expect(moved && r.d->screen() == menu, "back_returns: back() on THEMES (its back block) returns to the menu");
}

// To the built-in Codex by the bars' go:codex block.
static bool toCodex(Rig& r) {
    const int cx = B.screenFor(v2theme::C_CODEX);
    const int b = blockWith(B, B.start, v2nav::ACT_GO, cx);
    return b >= 0 && r.tap(centre(blk(B, B.start, b).r)) == v2try::R_MOVED && r.d->screen() == cx;
}
static const v2theme::Block* listOf(const v2theme::Theme& t, int s) {
    for (int i = 0; i < t.screens[s].n; ++i) if (blk(t, s, i).type == v2theme::B_LIST) return &blk(t, s, i);
    return nullptr;
}

static void list_drag_scrolls() {
    Rig r;
    const bool there = toCodex(r);
    const v2theme::Block* l = listOf(B, r.d->screen());
    const int first = r.d->firstRow();
    const int x = l ? l->r.x + 150 : 0, y0 = l ? l->r.y + l->r.h - 20 : 0;
    bool quiet = r.d->step(r.now, true, x, y0) == v2try::R_NONE;
    for (int i = 1; i <= 35; ++i) { r.now += 20; quiet &= r.d->step(r.now, true, x, y0 - 4 * i) == v2try::R_NONE; }
    r.now += 20;
    quiet &= r.d->step(r.now, false, x, y0 - 140) == v2try::R_NONE;
    r.now += 20;
    quiet &= r.d->step(r.now, false, -1, -1) == v2try::R_NONE;
    const int after = r.d->firstRow();
    expect(there && l && quiet && after == first + 3 && r.d->screen() == B.screenFor(v2theme::C_CODEX),
           "list_drag_scrolls: a 140 px drag up on Codex scrolls 3 rows (" + std::to_string(first) + " -> " + std::to_string(after) + "), no tap, no move");
}

static void row_tap_opens_detail() {
    Rig r;
    const bool there = toCodex(r);
    const v2theme::Block* l = listOf(B, r.d->screen());
    const Result res = l ? r.tap(l->r.x + 100, l->r.y + l->rowH / 2) : v2try::R_NONE;
    expect(there && res == v2try::R_MOVED && B.wraps(r.d->screen()) == v2theme::C_DETAIL, "row_tap_opens_detail: a Codex row tap moves to Detail");
}

static void hold_ring_then_way_out() {
    const v2theme::Theme* t = haveEx ? &EX : &B;
    Rig r(t, haveEx ? &EXA.view : nullptr);
    const Pt p = blank(*t, t->start);
    const uint32_t t0 = r.now;
    bool early = false, at900 = true, at1100 = false, fired = false, firedAt3000 = false;
    for (uint32_t ms = 0; ms <= 3000; ms += 20) {
        const Result res = r.d->step(t0 + ms, true, p.x, p.y);
        if (ms < 3000 && res != v2try::R_NONE) early = true;
        if (ms == 900) at900 = r.d->ringShown();
        if (ms == 1100) at1100 = r.d->ringShown();
        if (res == v2try::R_MOVED) { fired = true; firedAt3000 = ms == 3000; }
    }
    expect(p.x >= 0 && !at900 && at1100, "hold_ring_then_way_out: the ring is hidden at 900 ms and shown at 1100 ms of a still hold");
    expect(!early && fired && firedAt3000 && r.d->onBuiltin() && r.d->screen() == B.screenFor(v2theme::C_MENU),
           std::string("hold_ring_then_way_out: at 3000 ms the way out moves to the built-in menu (") + (haveEx ? "from the example theme" : "built-in") + ")");
}

// A still hold on a blank point keeps the ring through 4 px of drift and hides it on the lift. Then on a Codex row, where a
// lift within v2touch::SLOP_PX taps the row: 4 px of drift still taps it (Detail), 8 px sideways is no tap (no drag either,
// so the way out stays armed and the ring shows).
static void hold_drift_no_tap() {
    {   Rig r;
        const Pt p = blank(B, B.start);
        const int start = r.d->screen();
        bool calm = true, ringMid = false;
        for (uint32_t ms = 0; ms <= 2000; ms += 20) {
            const int dx = (ms / 20) % 2 ? 4 : 0, dy = (ms / 40) % 2 ? 4 : 0;
            calm &= r.d->step(r.now + ms, true, p.x + dx, p.y + dy) == v2try::R_NONE;
            if (ms == 1500) ringMid = r.d->ringShown();
        }
        calm &= r.d->step(r.now + 2020, false, -1, -1) == v2try::R_NONE;
        expect(p.x >= 0 && calm && ringMid && !r.d->ringShown() && r.d->screen() == start,
               "hold_drift_no_tap: a 2 s hold with 4 px drift on a blank point: no move, the ring hidden after the lift");
    }
    for (int drift : {4, 8}) {
        Rig r;
        const bool there = toCodex(r);
        const v2theme::Block* l = listOf(B, r.d->screen());
        const int x = l ? l->r.x + 100 : 0, y = l ? l->r.y + l->rowH / 2 : 0;
        bool calm = true, ringMid = false;
        for (uint32_t ms = 0; ms <= 2000; ms += 20) {
            calm &= r.d->step(r.now + ms, true, x + ((ms / 20) % 2 ? drift : 0), y) == v2try::R_NONE;
            if (ms == 1500) ringMid = r.d->ringShown();
        }
        const Result lift = r.d->step(r.now + 2020, false, -1, -1);
        if (drift == 4)
            expect(there && l && calm && lift == v2try::R_MOVED && B.wraps(r.d->screen()) == v2theme::C_DETAIL,
                   "hold_drift_no_tap: a 2 s hold on a Codex row with 4 px drift is a row tap on the lift (within the slop)");
        else
            expect(there && l && calm && ringMid && lift == v2try::R_NONE && !r.d->ringShown() && r.d->screen() == B.screenFor(v2theme::C_CODEX),
                   "hold_drift_no_tap: 8 px sideways drift on a Codex row: no tap on the lift, the ring shown then hidden");
    }
}

// Paging Try it carries out (the list offset) is not a device action: R_NONE, the first row moves by a page.
static void paging_is_not_device() {
    Rig r;
    const bool there = toCodex(r);
    const int cx = r.d->screen(), first = r.d->firstRow();
    int nb = -1;
    for (int i = 0; i < B.screens[cx].n; ++i) if (blk(B, cx, i).tap.kind == v2nav::ACT_PAGE && blk(B, cx, i).tap.arg) nb = i;
    const Result res = nb >= 0 ? r.tap(centre(blk(B, cx, nb).r)) : v2try::R_DEVICE;
    expect(there && res == v2try::R_NONE && r.d->firstRow() > first && r.d->screen() == cx,
           "paging_is_not_device: Codex page:next pages the list (" + std::to_string(first) + " -> " + std::to_string(r.d->firstRow()) + ") and is R_NONE");
}

// back() is the screen's back block: none on the built-in Scan (canBack false, back() does nothing); the example's About
// returns to the menu; Detail's BACK is v1's Back (the router returns to Codex with its list offset).
static void back_block_only() {
    {   Rig r;
        const int s = r.d->screen();
        const bool can = r.d->canBack();
        r.d->back();
        expect(!can && r.d->screen() == s, "back_block_only: the built-in Scan has no back block: canBack false, back() stays");
    }
    if (haveEx) {
        Rig r(&EX, &EXA.view);
        int about = -1;
        for (int i = 0; i < EX.nScreens; ++i) if (!strcmp(EX.screens[i].id, "about")) about = i;
        const int menu = EX.screenFor(v2theme::C_MENU);
        r.tap(centre(blk(EX, EX.start, blockWith(EX, EX.start, v2nav::ACT_MENU)).r));
        r.tap(centre(blk(EX, menu, blockWith(EX, menu, v2nav::ACT_GO, about)).r));
        const bool at = r.d->screen() == about, can = r.d->canBack();
        r.d->back();
        expect(at && can && r.d->screen() == menu, "back_block_only: the example's About back block returns to the menu");
    } else expect(false, "back_block_only: blocks-demo loads");
    {   Rig r;
        const bool there = toCodex(r);
        const int cx = r.d->screen();
        int nb = -1;
        for (int i = 0; i < B.screens[cx].n; ++i) if (blk(B, cx, i).tap.kind == v2nav::ACT_PAGE && blk(B, cx, i).tap.arg) nb = i;
        if (nb >= 0) r.tap(centre(blk(B, cx, nb).r));
        const int paged = r.d->firstRow();
        const v2theme::Block* l = listOf(B, cx);
        if (l) r.tap(l->r.x + 100, l->r.y + l->rowH / 2);
        const bool detail = B.wraps(r.d->screen()) == v2theme::C_DETAIL, can = r.d->canBack();
        r.d->back();
        expect(there && paged > 0 && detail && can && r.d->screen() == cx && r.d->firstRow() == paged,
               "back_block_only: Detail's back returns to Codex at the same list offset (" + std::to_string(paged) + ")");
    }
}

static void device_action_announced() {
    Rig r;
    const int menu = B.screenFor(v2theme::C_MENU), attune = B.screenFor(v2theme::C_ATTUNE);
    r.tap(centre(blk(B, B.start, blockWith(B, B.start, v2nav::ACT_MENU)).r));
    const int go = blockWith(B, menu, v2nav::ACT_GO, attune);
    const bool there = go >= 0 && r.tap(centre(blk(B, menu, go).r)) == v2try::R_MOVED && r.d->screen() == attune;
    // A settings card shown in the sample's cards view (the topmost tap block at its centre is a settings:* one).
    Pt p{-1, -1};
    for (int i = 0; i < B.screens[attune].n && p.x < 0; ++i) {
        const v2theme::Block& b = blk(B, attune, i);
        if (b.tap.kind != v2nav::ACT_SETTINGS || b.tap.arg < settingsctl::TABS || b.tap.arg >= settingsctl::TABS + 4) continue;
        const Pt c = centre(b.r);
        if (topAt(B, attune, c.x, c.y) == i) p = c;
    }
    std::vector<uint16_t> before(r.d->frame(), r.d->frame() + 480 * 320);
    const Result res = p.x >= 0 ? r.tap(p) : v2try::R_NONE;
    const char* note = r.d->lastNote();
    const bool same = !memcmp(before.data(), r.d->frame(), before.size() * 2);
    expect(there && res == v2try::R_DEVICE && r.d->screen() == attune, "device_action_announced: a settings card on Attune is a device action, no move");
    expect(note && note[0] && strncmp(note, "use ", 4) != 0, std::string("device_action_announced: a plain note (\"") + (note ? note : "") + "\")");
    expect(same, "device_action_announced: the frame is byte-equal to the one before the tap (no state change)");
}

static void no_press_carries_over() {
    Rig r;
    const int cx = B.screenFor(v2theme::C_CODEX);
    // Scan's 5 GHz count opens Codex on touch-down; Codex's list lies under the same point.
    int b = -1;
    for (int i = 0; i < B.screens[B.start].n; ++i)
        if (blk(B, B.start, i).tap.kind == v2nav::ACT_FILTER && blk(B, B.start, i).tap.arg == 1) b = i;
    const Pt p = b >= 0 ? centre(blk(B, B.start, b).r) : Pt{-1, -1};
    const v2theme::Block* l = listOf(B, cx);
    const Result first = r.d->step(r.now, true, p.x, p.y);
    const uieng::Action a0 = r.d->lastHit().action;
    const Result up = r.d->step(r.now, false, p.x, p.y);
    const Result again = r.d->step(r.now, true, p.x, p.y);   // the same ms, the same point, on the new screen
    expect(b >= 0 && l && inside(l->r, p.x, p.y) && first == v2try::R_MOVED && r.d->screen() == cx && a0 == uieng::Action::CodexFilter,
           "no_press_carries_over: Scan's 5 GHz count moves to Codex on touch-down");
    expect(up == v2try::R_NONE && again == v2try::R_NONE && r.d->screen() == cx,
           "no_press_carries_over: a press at the old point on the new screen does not fire the old screen's hit");
    r.now += 80;
    const Result lift = r.d->step(r.now, false, p.x, p.y);
    expect(lift == v2try::R_MOVED && B.wraps(r.d->screen()) == v2theme::C_DETAIL, "no_press_carries_over: its lift is the new screen's row tap (Detail)");
}

// The header's bridge chip is the press queue's hold rect: a quick tap there fires on lift (set:bridge=toggle, a device
// action), a 600 ms hold fires its on_hold (open:bridge: Attune, a move).
static void bridge_chip_tap_and_hold() {
    int b = -1;
    for (int i = 0; i < B.screens[B.start].n; ++i) if (blk(B, B.start, i).hold.kind == v2nav::ACT_OPEN_BRIDGE) b = i;
    const Pt p = b >= 0 ? centre(blk(B, B.start, b).r) : Pt{-1, -1};
    {   Rig r;
        const Result down = r.d->step(r.now, true, p.x, p.y);
        const Result up = r.d->step(r.now + 80, false, p.x, p.y);
        expect(b >= 0 && down == v2try::R_NONE && up == v2try::R_DEVICE && !strcmp(r.d->lastNote(), "turn the phone bridge on or off"),
               "bridge_chip_tap_and_hold: a quick tap fires on lift as the bridge toggle (a device action)");
    }
    {   Rig r;
        bool early = false, moved = false;
        for (uint32_t ms = 0; ms <= 700; ms += 20) {
            const Result res = r.d->step(r.now + ms, true, p.x, p.y);
            if (ms < 600 && res != v2try::R_NONE) early = true;
            moved |= res == v2try::R_MOVED;
        }
        const Result up = r.d->step(r.now + 720, false, p.x, p.y);
        expect(b >= 0 && !early && moved && up == v2try::R_NONE && r.d->screen() == B.screenFor(v2theme::C_ATTUNE),
               "bridge_chip_tap_and_hold: a 600 ms hold opens Attune, the lift taps nothing");
    }
}

static void every_action_has_a_note() {
    bool all = true;
    for (int a = 0; a <= (int)uieng::Action::AlertSkipOut; ++a) {
        const uieng::Hit h{"x", {}, (uieng::Action)a, 0, nullptr, ""};
        const char* n = v2try::noteFor(h);
        if (!n || !n[0] || !strcmp(n, "use x")) { all = false; printf("    action %d has no note\n", a); }
    }
    const uieng::Hit odd{"odd-slot", {}, (uieng::Action)999, 0, nullptr, ""};
    expect(all, "every_action_has_a_note: every uieng::Action has its own line");
    expect(!strcmp(v2try::noteFor(odd), "use odd-slot"), "every_action_has_a_note: an unknown one falls back to \"use <slot>\"");
}

// Every go: block on every screen reachable by go:/menu blocks from the example's start, tapped on a fresh driver that
// replays the way there, reaches its target.
static void example_theme_walks() {
    if (!haveEx) { expect(false, "example_theme_walks: blocks-demo loads"); return; }
    struct Way { int screen; std::vector<Pt> taps; };
    std::vector<Way> todo{{EX.start, {}}};
    std::vector<bool> seen(EX.nScreens, false);
    seen[EX.start] = true;
    int tried = 0;
    bool all = true;
    while (!todo.empty()) {
        const Way w = todo.back();
        todo.pop_back();
        for (int i = 0; i < EX.screens[w.screen].n; ++i) {
            const v2theme::Block& b = blk(EX, w.screen, i);
            if (b.tap.kind != v2nav::ACT_GO && b.tap.kind != v2nav::ACT_MENU) continue;
            const Pt p = centre(b.r);
            if (topAt(EX, w.screen, p.x, p.y) != i) continue;
            Rig r(&EX, &EXA.view);
            for (const Pt& q : w.taps) r.tap(q);
            if (r.d->screen() != w.screen) { all = false; printf("    replay to %s failed\n", EX.screens[w.screen].id); continue; }
            r.tap(p);
            const int to = v2nav::target(EX, w.screen, b.tap);
            if (b.tap.kind == v2nav::ACT_GO) {
                ++tried;
                if (r.d->screen() != to) { all = false; printf("    %s block %d: at %s, want %s\n", EX.screens[w.screen].id, i, EX.screens[r.d->screen()].id, EX.screens[to].id); }
            }
            const int at = r.d->screen();
            if (!seen[at]) { seen[at] = true; Way n = w; n.taps.push_back(p); n.screen = at; todo.push_back(n); }
        }
    }
    expect(all && tried >= 10, "example_theme_walks: every go: block of blocks-demo reaches its target (" + std::to_string(tried) + " taps)");
}

// alerts-v2 task 7: the designer's fire-alert control. A fired alert switches the scan alert modes on in the sample scene
// (HIGH replaces the screen), grows older with the clock (the rite animates), and an out-of-range level turns it off.
static void fire_alert_switches_modes() {
    printf("fire alert\n");
    Driver d;
    d.begin(&B, &B, nullptr, pal::TH_UMBRAVOX);
    expect(d.screen() == B.start, "starts on the start screen");
    d.step(1000, false, -1, -1);
    const std::vector<uint16_t> calm(d.frame(), d.frame() + 480 * 320);
    d.fireAlert(2, 1000);
    d.step(1100, false, -1, -1);
    const std::vector<uint16_t> young(d.frame(), d.frame() + 480 * 320);
    d.step(6000, false, -1, -1);
    const std::vector<uint16_t> old(d.frame(), d.frame() + 480 * 320);
    expect(young != calm, "a HIGH alert changes the frame");
    expect(old != young, "the rite animates as the alert ages");
    d.fireAlert(-1, 6100);
    d.step(6200, false, -1, -1);
    expect(std::vector<uint16_t>(d.frame(), d.frame() + 480 * 320) != old, "off takes the alert down");
    d.fireAlert(0, 6300);
    d.step(6400, false, -1, -1);
    const std::vector<uint16_t> low(d.frame(), d.frame() + 480 * 320);
    d.fireAlert(2, 6300);
    d.step(6400, false, -1, -1);
    expect(low != std::vector<uint16_t>(d.frame(), d.frame() + 480 * 320), "LOW and HIGH differ");
    d.restart();
    d.step(7000, false, -1, -1);
    expect(d.frame()[0] == calm[0], "a restart puts the calm scene back");
}

static void tap_dismisses_alert() {
    printf("tap dismisses alert\n");
    Rig r;
    r.d->step(r.now, false, -1, -1);
    r.d->fireAlert(2, r.now);
    r.now += 3000;
    r.d->step(r.now, false, -1, -1);
    r.now += 100;
    const std::vector<uint16_t> up(r.d->frame(), r.d->frame() + 480 * 320);
    expect(r.d->alertOn(), "tap_dismisses_alert: a fired HIGH alert is on");
    const Result res = r.tap(240, 160);
    r.d->step(r.now, false, -1, -1);
    expect(!r.d->alertOn(), "tap_dismisses_alert: a tap on the alert takes it down (as the board's alert gate)");
    expect(res != v2try::R_DEVICE, "tap_dismisses_alert: not announced as a board-only action");
    expect(r.d->screen() == B.start, "tap_dismisses_alert: the screen stays");
    Rig calm;   // the same steps with no alert fired
    calm.d->step(calm.now, false, -1, -1);
    calm.now += 3000;
    calm.d->step(calm.now, false, -1, -1);
    calm.now += 100;
    calm.tap(240, 160);
    calm.d->step(calm.now, false, -1, -1);
    (void)up;
    expect(!memcmp(r.d->frame(), calm.d->frame(), 480 * 320 * 2), "tap_dismisses_alert: the frame is the calm scene's");
}

// Check 7: a Scan screen with no alert block shows a fired alert as the board does, with v1's takeover (the fallback,
// spec loader rule 3), and a tap on it dismisses it there too.
static v2theme::Theme NOALERT;
static void no_block_falls_back_to_v1() {
    printf("no alert block: v1 takeover\n");
    v2min::Files f = v2min::files("{\"format\":2,\"board\":\"waveshare35\",\"name\":\"NOALERT\",\"author\":\"Em3ritus\",\"start\":\"scan\",\"screens\":[" + v2min::ids() + "]}");
    static std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    char why[96] = {0};
    if (!v2theme::load(v2theme::Source{&v2min::readMem, &f, nullptr}, NOALERT, scratch.data(), scratch.size(), why, sizeof why)) {
        expect(false, std::string("no_block_falls_back_to_v1: the minimal theme loads: ") + why); return;
    }
    expect(!v2theme::screenHasAlert(NOALERT, NOALERT.screenFor(v2theme::C_SCAN)), "no_block_falls_back_to_v1: its Scan has no alert block");
    for (int level : {2, 0}) {
        const std::string L = level == 2 ? " (HIGH)" : " (LOW)";
        Rig r(&NOALERT), calm(&NOALERT);
        for (Rig* x : {&r, &calm}) x->d->step(x->now, false, -1, -1);
        r.d->fireAlert(level, r.now);
        for (Rig* x : {&r, &calm}) { x->now += 3000; x->d->step(x->now, false, -1, -1); }
        expect(r.d->screen() == NOALERT.screenFor(v2theme::C_SCAN), "no_block_falls_back_to_v1: on Scan" + L);
        expect(memcmp(r.d->frame(), calm.d->frame(), 480 * 320 * 2) != 0, "no_block_falls_back_to_v1: the alert is drawn (v1's takeover)" + L);
        // HIGH covers the whole panel; LOW/MED the hero (the built-in look has no card): its centre is a dismiss target either way.
        const uieng::Rect hero = uieng::scan(480, 320).hero;
        const int tx = level == 2 ? 240 : hero.x + hero.w / 2, ty = level == 2 ? 160 : hero.y + hero.h / 2;
        const Result res = r.tap(tx, ty);
        expect(!r.d->alertOn() && res != v2try::R_DEVICE, "no_block_falls_back_to_v1: a tap on the takeover dismisses it" + L);
    }
}

// Review fix 1 (Try it): fireAlert's age saturates at 0xFFFF ms; a held HIGH video alert keeps playing its video past it.
static v2theme::Theme VIDALERT;
static void video_runs_past_age_cap_tryit() {
    printf("video past the age cap\n");
    v2min::Files f = v2min::files("{\"format\":2,\"board\":\"waveshare35\",\"name\":\"VID\",\"author\":\"Em3ritus\",\"start\":\"scan\",\"videos\":[\"hi.vid\"],\"screens\":[" + v2min::ids() + "]}");
    f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[" + v2min::scanGo() +
        ",{\"type\":\"alert\",\"rect\":[0,0,480,320],\"video\":\"hi.vid\",\"in\":\"bleed\",\"in_ms\":1000,\"when\":\"scan.alert\"}]}";
    static std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    char why[96] = {0};
    if (!v2theme::load(v2theme::Source{&v2min::readMem, &f, nullptr}, VIDALERT, scratch.data(), scratch.size(), why, sizeof why)) {
        expect(false, std::string("video_runs_past_age_cap_tryit: theme loads: ") + why); return;
    }
    static std::vector<uint8_t> px((size_t)(240 * 160 / 2) * 3);
    for (size_t i = 0; i < px.size(); ++i) px[i] = (uint8_t)(i * 29 + i / 61);
    static const scanr::RadarVideo vid{240, 160, 3, 10, px.data()};
    static v2draw::Assets as = {}; as.video[0] = &vid;
    Rig r(&VIDALERT, &as);
    r.d->step(r.now, false, -1, -1);
    r.d->fireAlert(2, r.now);
    r.d->step(r.now + 70000, false, -1, -1);
    const std::vector<uint16_t> a(r.d->frame(), r.d->frame() + 480 * 320);
    r.d->step(r.now + 70100, false, -1, -1);
    expect(r.d->alertOn() && memcmp(a.data(), r.d->frame(), 480 * 320 * 2) != 0, "video_runs_past_age_cap_tryit: past 65535 ms the video still moves");
}

// alerts layer 2, Task 10: Try it's Fire alert timeline. dismiss(now) takes the fired alert down as a tap on it does, so the
// runner plays the out; Try it's frames are the static preview's (v2view::drawAlert) at the same alert ages (one timeline), and
// after the out the never-fired rig's. The alert-video example: HIGH full screen, Bleed in 1500 ms, Gibson out 1000 ms.
static v2theme::Theme AV;
static v2assets::Loaded AVA;
static bool haveAV = false;
static bool sameFrame(const uint16_t* a, const std::vector<uint16_t>& b) { return !memcmp(a, b.data(), 480 * 320 * 2); }
static void dismiss_plays_out() {
    printf("dismiss plays the out\n");
    if (!haveAV) { expect(false, "dismiss_plays_out: the alert-video example loads"); return; }
    const int scr = AV.screenFor(v2theme::C_SCAN);
    const std::unique_ptr<v2sample::Set> s(new v2sample::Set(v2sample::demo(pal::TH_UMBRAVOX)));
    std::vector<uint16_t> want(480 * 320);
    const uint32_t inMs = 1500, outMs = 1000, outAt = inMs + 2000;
    Rig r(&AV, &AVA.view), calm(&AV, &AVA.view), tapped(&AV, &AVA.view);
    expect(r.d->dismiss(r.now) == v2try::R_NONE && !r.d->alertOn(), "dismiss_plays_out: with no alert up, dismiss does nothing");
    const uint32_t t0 = r.now + 40;
    r.d->fireAlert(2, t0);
    tapped.d->fireAlert(2, t0);
    int bad = 0;
    std::string first;
    auto check = [&](uint32_t ms, int32_t out, const char* what) {
        pal::setTheme(pal::TH_UMBRAVOX);
        const bool ok = v2view::drawAlert(AV, B, scr, *s, 2, ms, out, want.data(), &AVA.view) && sameFrame(r.d->frame(), want);
        if (!ok && !bad++) first = std::string(what) + " at ms " + std::to_string(ms);
    };
    for (uint32_t ms = 0; ms <= outAt; ms += 40) {
        r.d->step(t0 + ms, false, -1, -1); tapped.d->step(t0 + ms, false, -1, -1); calm.d->step(t0 + ms, false, -1, -1);
        check(ms, -1, ms < inMs ? "the in" : "the hold");
    }
    r.d->step(t0 + outAt, false, -1, -1); tapped.d->step(t0 + outAt, false, -1, -1);   // the last shown frame, at the dismiss
    expect(r.d->alertOn(), "dismiss_plays_out: the alert is up before the dismiss");
    const v2try::Result res = r.d->dismiss(t0 + outAt);
    expect(!r.d->alertOn() && res != v2try::R_DEVICE, "dismiss_plays_out: dismiss takes the alert down, not a board-only action");
    tapped.d->step(t0 + outAt, true, 240, 160);   // a tap on the HIGH block, at the same time
    expect(!tapped.d->alertOn(), "dismiss_plays_out: a tap on the alert takes it down too");
    bool outShown = false, sameAsTap = true;
    for (uint32_t ms = outAt + 40; ms <= outAt + outMs + 200; ms += 40) {
        r.d->step(t0 + ms, false, -1, -1); tapped.d->step(t0 + ms, false, 240, 160); calm.d->step(t0 + ms, false, -1, -1);
        check(ms, (int32_t)outAt, "the out");
        const bool asCalm = !memcmp(r.d->frame(), calm.d->frame(), 480 * 320 * 2);
        if (ms < outAt + outMs - 40) outShown |= !asCalm;
        if (ms == outAt + outMs + 200) expect(asCalm, "dismiss_plays_out: after the out the frame is the never-fired one");
        sameAsTap &= !memcmp(r.d->frame(), tapped.d->frame(), 480 * 320 * 2);
    }
    expect(bad == 0, "dismiss_plays_out: every frame (in, hold, out) equals the static preview's drawAlert at the same age" + (bad ? " (first differs: " + first + ")" : std::string()));
    expect(outShown, "dismiss_plays_out: the out is drawn (the frame is not the never-fired one during it)");
    expect(sameAsTap, "dismiss_plays_out: the out after dismiss equals the out after a tap on the alert");
}

// GRIMOIRE: a theme with a seal block is awake in the sample (its nodes are the header's count) and moves with the clock, as on
// the board; only the seal's square changes. A theme without one stays still.
static void try_seal_lives(const v2theme::Theme& g, const v2assets::Loaded& ga) {
    const v2sample::Set s = v2sample::demoFor(g, pal::TH_GRIMOIRE);
    expect(s.scan.sealNodes && s.scan.nSealNodes == s.scan.nodes, "try_seal: the sample lists as many seal nodes as its header counts");
    expect(!v2sample::demoFor(B, pal::TH_UMBRAVOX).scan.sealNodes && v2sample::demoFor(B, pal::TH_UMBRAVOX).scan.nodes == 3, "try_seal: a theme without a seal keeps the plain sample");
    const v2theme::Screen& sc = g.screens[g.start];
    int k = -1;
    for (int i = 0; i < sc.n; ++i) if (g.blocks[sc.first + i].type == v2theme::B_SEAL) k = i;
    expect(k >= 0, "try_seal: GRIMOIRE's start screen has a seal block");
    if (k < 0) return;
    const v2theme::Rect16 r = g.blocks[sc.first + k].r;
    const v2draw::Assets a = ga.view;
    std::unique_ptr<Driver> d(new Driver());
    d->begin(&g, &B, &a, pal::TH_GRIMOIRE);
    d->step(60000, false, -1, -1);
    std::vector<uint16_t> last(d->frame(), d->frame() + 480 * 320);
    int moved = 0; bool outside = true;
    for (int i = 1; i <= 20; ++i) {
        d->step(60000 + i * 100, false, -1, -1);
        const uint16_t* f = d->frame();
        bool in = false;
        for (int y = 0; y < 320; ++y) for (int x = 0; x < 480; ++x) if (f[y * 480 + x] != last[y * 480 + x]) { if (inside(r, x, y)) in = true; else outside = false; }
        moved += in;
        last.assign(f, f + 480 * 320);
    }
    expect(moved >= 19, "try_seal: the seal moves at 10 Hz (" + std::to_string(moved) + " of 20)");
    expect(outside, "try_seal: nothing outside the seal's square changes");
    std::unique_ptr<Driver> b(new Driver());
    b->begin(&B, &B, nullptr, pal::TH_UMBRAVOX);
    b->step(60000, false, -1, -1);
    std::vector<uint16_t> still(b->frame(), b->frame() + 480 * 320);
    b->step(63000, false, -1, -1);
    expect(memcmp(still.data(), b->frame(), 480 * 320 * 2) == 0, "try_seal: the built-in Scan, with no seal, stays as it was");
}

int main(int, char** argv) {
    pal::setTheme(pal::TH_UMBRAVOX);
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    if (!v2builtin::load(B, scratch.data(), scratch.size())) { printf("built-in theme failed to load\n"); return 1; }
    std::string self = argv[0];
    const size_t slash = self.rfind('/');
    v2frames::Dir dir{(slash == std::string::npos ? std::string(".") : self.substr(0, slash)) + "/../docs/v2/examples/blocks-demo"};
    char why[96] = "";
    const v2theme::Source src = v2frames::dirSource(dir);
    haveEx = v2theme::load(src, EX, scratch.data(), scratch.size(), why, sizeof why) && v2assets::load(src, EX, EXA, &malloc, &free, why, sizeof why);
    if (!haveEx) printf("  blocks-demo: %s\n", why);
    {
        static v2theme::Theme G; static v2assets::Loaded GA;
        v2frames::Dir gDir{(slash == std::string::npos ? std::string(".") : self.substr(0, slash)) + "/../docs/v2/examples/grimoire"};
        const v2theme::Source gs = v2frames::dirSource(gDir);
        const bool ok = v2theme::load(gs, G, scratch.data(), scratch.size(), why, sizeof why) && v2assets::load(gs, G, GA, &malloc, &free, why, sizeof why);
        expect(ok, "grimoire loads");
        if (ok) try_seal_lives(G, GA);
        v2assets::release(GA, &free);
    }
    v2frames::Dir avDir{(slash == std::string::npos ? std::string(".") : self.substr(0, slash)) + "/../docs/v2/examples/alert-video"};
    const v2theme::Source avSrc = v2frames::dirSource(avDir);
    haveAV = v2theme::load(avSrc, AV, scratch.data(), scratch.size(), why, sizeof why) && v2assets::load(avSrc, AV, AVA, &malloc, &free, why, sizeof why);
    if (!haveAV) printf("  alert-video: %s\n", why);

    starts_on_start();
    tap_follows_theme();
    back_returns();
    list_drag_scrolls();
    row_tap_opens_detail();
    hold_ring_then_way_out();
    hold_drift_no_tap();
    paging_is_not_device();
    back_block_only();
    device_action_announced();
    no_press_carries_over();
    bridge_chip_tap_and_hold();
    every_action_has_a_note();
    example_theme_walks();
    fire_alert_switches_modes();
    tap_dismisses_alert();
    no_block_falls_back_to_v1(); video_runs_past_age_cap_tryit();
    dismiss_plays_out();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
