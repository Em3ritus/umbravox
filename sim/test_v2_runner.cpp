// Host test for ui/v2/runner.h, ui/v2/escape.h and ui/v2/boot_choice.h: which theme
// screen is current, the firmware-owned way out (a still 3 s hold), and which theme
// a boot loads. Built with ASan/UBSan.
#include "../ui/v2/runner.h"
#include "../ui/v2/frame.h"
#include "../ui/v2/escape.h"
#include "../ui/v2/boot_choice.h"
#include "../ui/v2/loop.h"
#include "../ui/v2/builtin.h"
#include "../ui/v2/seal_block.h"
#include "../ui/v2/seance.h"
#include "../ui/input_events.h"
#include "../ui/scan_render.h"
#include "../ui/menu_render.h"
#include "../ui/project.h"
#include "scan_fixture.h"
#include "artfix.h"
#include "menu_fixture.h"
#include "codex_fixture.h"
#include "echoes_fixture.h"
#include "v2_list_fixture.h"
#include "v2_omens_files_fixture.h"
#include "v2_mesh_domain_fixture.h"
#include "../ui/echoes_render.h"
#include "../ui/codex_render.h"
#include "detail_fixture.h"
#include "v2_menu_detail_fixture.h"
#include "v2_settings_fixture.h"
#include "../device/clients.h"
#include <algorithm>
#include <map>
#include <memory>
#include <random>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using uinav::Screen;

static int fails = 0, checks = 0;
static void expect(bool c, const char* m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m); } else printf("  ok   %s\n", m); }
static void expect(bool c, const std::string& m) { expect(c, m.c_str()); }

static v2theme::Theme builtin, sd;

// An "SD" theme: the built-in one with another start screen.
static void makeSd(const char* start) {
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    v2builtin::load(sd, scratch.data(), scratch.size());
    for (int i = 0; i < sd.nScreens; ++i) if (!strcmp(sd.screens[i].id, start)) sd.start = (uint8_t)i;
}

static const uieng::Hit* slot(const uieng::HitList& h, const char* s) { for (int i = 0; i < h.count; i++) if (!strcmp(h.items[i].slot, s)) return &h.items[i]; return nullptr; }

static void runner_tests() {
    makeSd("files");
    v2run::Runner r;
    r.begin(&sd, &builtin);
    expect(!r.onBuiltin() && r.v1Screen() == Screen::Files && &r.theme() == &sd, "runner_starts_at_start: files");

    uinav::Router router;
    router.dispatch(*slot(uieng::scanHits(480, 320, uieng::HitCtx{}), "nav-menu"));
    r.follow(router.screen());
    expect(r.v1Screen() == Screen::Menu && r.screen() == sd.screenFor(v2theme::C_MENU), "runner_follows_router: menu");
    r.follow(Screen::Detail);
    expect(r.v1Screen() == Screen::Detail, "runner_follows_router: detail");

    r.escape();
    expect(r.onBuiltin() && r.v1Screen() == Screen::Menu && &r.theme() == &builtin, "escape_goes_to_builtin_menu");
    r.escape();
    expect(r.onBuiltin() && r.v1Screen() == Screen::Menu, "escape_goes_to_builtin_menu: twice stays");

    v2run::Runner b;
    b.begin(&builtin, &builtin);
    expect(b.onBuiltin() && b.v1Screen() == Screen::Scan, "runner_on_builtin: starts at scan");
}

static void escape_tests() {
    {   v2esc::Detector d; bool early = false, fired = false, again = false;
        for (uint32_t t = 0; t <= 2980; t += 20) early |= d.sample(true, 100, 100, t);
        fired = d.sample(true, 100, 100, 3000);
        for (uint32_t t = 3020; t <= 6000; t += 20) again |= d.sample(true, 100, 100, t);
        expect(!early && fired && !again, "escape_fires_at_3000: once, at 3000");
        d.sample(false, -1, -1, 6020);
        bool second = false;
        for (uint32_t t = 7000; t <= 10000; t += 20) second |= d.sample(true, 300, 200, t);
        expect(second, "escape_fires_at_3000: a new press fires again"); }
    {   v2esc::Detector d; bool f = false;
        for (uint32_t t = 0; t <= 3000; t += 20) f |= d.sample(true, t < 1000 ? 100 : 116, t < 1000 ? 100 : 84, t);
        expect(f, "escape_slop: 16 px keeps it armed"); }
    {   v2esc::Detector d; bool f = false;
        for (uint32_t t = 0; t <= 4000; t += 20) f |= d.sample(true, t < 1000 ? 100 : 117, 100, t);
        expect(!f, "escape_slop: 17 px disarms while held");
        d.sample(false, -1, -1, 4020);
        for (uint32_t t = 5000; t <= 8000; t += 20) f |= d.sample(true, 117, 100, t);
        expect(f, "escape_slop: lift re-arms"); }
    {   v2esc::Detector d; bool f = false;
        for (uint32_t t = 0; t <= 4000; t += 20) f |= d.sample(t % 200 != 100, 100, 100, t);   // brief lifts
        expect(!f, "escape_lift: a lift restarts the count"); }
    {   v2esc::Detector d; const uint32_t s = 0xFFFFF000u; bool early = false;
        for (uint32_t k = 0; k < 2980; k += 20) early |= d.sample(true, 50, 50, s + k);
        expect(!early && d.sample(true, 50, 50, s + 3000), "escape_wrap: millis() wrap"); }
    {   // Fast taps on one spot, sampled once per loop pass: the loop may see "down" every time, but the
        // sampler task counted a new touch-down for each tap, and each one restarts the 3 s.
        v2esc::Detector d; bool f = false; uint32_t downs = 1;
        for (uint32_t t = 0; t <= 6000; t += 40) { if (t % 200 == 0) ++downs; f |= d.sample(true, 240, 160, t, downs); }
        expect(!f, "escape_fast_taps: repeated taps never add up to a hold");
        for (uint32_t t = 6040; t <= 9040; t += 40) f |= d.sample(true, 240, 160, t, downs);
        expect(f, "escape_fast_taps: then a real 3 s hold still fires"); }
    {   v2esc::Detector d; v2run::Runner r; r.begin(&builtin, &builtin); bool f = false;
        for (uint32_t t = 0; t <= 3000; t += 20) { if (t == 600) r.follow(Screen::Attune); f |= d.sample(true, 10, 10, t); }
        expect(f, "escape_survives_screen_change: the bridge hold's jump does not reset it"); }
    {   v2esc::Detector d; d.sample(true, 10, 10, 0); d.reset(); bool f = false;
        for (uint32_t t = 20; t <= 3000; t += 20) f |= d.sample(true, 10, 10, t);
        expect(!f, "escape_reset: reset disarms until lift"); }
    {   inputevents::PressQueue q; inputevents::Press p;
        q.sample(true, 200, 150, q.epoch(), 0);           // touch-down: the button under the finger fires (today's rule)
        expect(q.pop(p), "escape_after_navigate_no_click_through: touch-down tap delivered");
        q.navigate();                                     // the escape changes screen (touch::newScreen)
        q.sample(true, 200, 150, q.epoch(), 3000);        // still held on the menu
        q.sample(false, -1, -1, q.epoch(), 3100);         // lifted
        expect(!q.pop(p), "escape_after_navigate_no_click_through: nothing on the menu"); }
}

static void boot_choice_tests() {
    auto c = v2boot::choose(nullptr, 0, nullptr);
    expect(!c.loadSd && !c.why[0], "boot_choice_absent: built-in, no reason");
    const char* t = "mytheme\r\n  ";
    c = v2boot::choose(t, strlen(t), nullptr);
    expect(c.loadSd && !strcmp(c.folder, "mytheme") && !c.why[0], "boot_choice_trim: CRLF + spaces trimmed");
    c = v2boot::choose(" \r\n", 3, "");
    expect(!c.loadSd && !c.why[0], "boot_choice_blank: built-in, no reason");
    c = v2boot::choose("bad/name", 8, nullptr);
    expect(!c.loadSd && !strcmp(c.why, "v2.txt: bad folder name"), "boot_choice_bad_name");
    const std::string longName(32, 'a');
    c = v2boot::choose(longName.data(), longName.size(), nullptr);
    expect(!c.loadSd && !strcmp(c.why, "v2.txt: bad folder name"), "boot_choice_32_chars");
    c = v2boot::choose("two\nlines", 9, nullptr);
    expect(!c.loadSd && !strcmp(c.why, "v2.txt: bad folder name"), "boot_choice_two_lines");
    c = v2boot::choose("mytheme", 7, "mytheme");
    expect(!c.loadSd && !strcmp(c.why, "mytheme: skipped, a reset happened while loading it"), "boot_choice_guard");
    c = v2boot::choose("other", 5, "mytheme");
    expect(!c.loadSd && !strcmp(c.why, "mytheme: skipped, a reset happened while loading it"), "boot_choice_guard_other_name: still built-in once");
}

// ---- stage 2: present step, hits, actions, history, ring ----

using Files = std::map<std::string, std::string>;
static long readMem(void* ctx, const char* path, char* buf, size_t cap) {
    const Files& f = *static_cast<const Files*>(ctx);
    auto it = f.find(path);
    if (it == f.end()) return -1;
    if (it->second.size() > cap) return -2;
    memcpy(buf, it->second.data(), it->second.size());
    return (long)it->second.size();
}
static std::string btn(int x, int y, const char* label, const char* tap) {
    return std::string("{\"type\":\"button\",\"rect\":[") + std::to_string(x) + "," + std::to_string(y) + ",96,44],\"label\":\"" + label + "\",\"on_tap\":\"" + tap + "\"}";
}
// The built-in files, the menu with an ABOUT button added, and block-only "about" and "many" (22 taps, reached from about).
static v2theme::Theme blocks;
static bool makeBlocks() {
    Files f;
    const v2theme::Source b = v2builtin::source();
    std::vector<char> buf(v2lim::MAX_SCREEN_FILE);
    const char* ids[] = {"scan", "domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "detail", "files", "themes"};
    auto get = [&](const std::string& path) { const long n = b.read(b.ctx, path.c_str(), buf.data(), buf.size()); return std::string(buf.data(), n > 0 ? (size_t)n : 0); };
    f["theme.json"] = get("theme.json");
    f["sets/bars.json"] = get("sets/bars.json");
    for (const char* id : ids) f[std::string("screens/") + id + ".json"] = get(std::string("screens/") + id + ".json");
    std::string& m = f["theme.json"];
    m.replace(m.find("\"themes\"]"), 9, "\"themes\", \"about\", \"many\"]");
    {   // the built-in engine menu (tiles, the bars, THEMES) plus an ABOUT button
        std::string& menu = f["screens/menu.json"];
        const size_t end = menu.rfind(']');
        menu.insert(end, "," + btn(288, 276, "ABOUT", "go:about") + "\n  ");
    }
    f["screens/about.json"] = "{\"bg\":\"panel\",\"blocks\":[{\"type\":\"text\",\"rect\":[0,0,480,44],\"text\":\"ABOUT\"}," +
        btn(0, 276, "SCAN", "go:scan") + "," + btn(96, 276, "BACK", "back") + "," + btn(192, 276, "MANY", "go:many") + "," + btn(288, 276, "MENU", "menu") + "]}";
    std::string many;
    for (int i = 0; i < 22; ++i) many += std::string(i ? "," : "") + "{\"type\":\"button\",\"rect\":[" + std::to_string((i % 10) * 48) + "," + std::to_string((i / 10) * 50) + ",48,44],\"label\":\"B\",\"on_tap\":\"back\"}";
    f["screens/many.json"] = "{\"blocks\":[" + many + "]}";
    char why[96] = "";
    const bool ok = v2theme::load(v2theme::Source{&readMem, &f}, blocks, buf.data(), buf.size(), why, sizeof why);
    if (!ok) printf("    blocks theme: %s\n", why);
    return ok;
}
static int idx(const v2theme::Theme& t, const char* id) { for (int i = 0; i < t.nScreens; ++i) if (!strcmp(t.screens[i].id, id)) return i; return -1; }
static int blockAt(const v2run::Runner& r, const char* label) {   // a screen-relative block index by its string
    const v2theme::Theme& t = r.theme(); const v2theme::Screen& sc = t.screens[r.screen()];
    for (int i = 0; i < sc.n; ++i) if (!strcmp(t.str(t.blocks[sc.first + i].str), label)) return i;
    return -1;
}

constexpr int W = 480, H = 320;
static scanr::ChromeState chromeOfScan(const scanr::ScanScene& sc) { return v2draw::chromeOf(sc); }
static v2data::Ctx cx(const scanr::ChromeState& c) { return v2data::Ctx{&c, {}, nullptr}; }

struct Harness {
    v2run::Runner r;
    scanr::ScanScene scan = scanfix::demo(pal::TH_UMBRAVOX);
    menr::MenuScene menu = menfix::demo(pal::TH_UMBRAVOX);
    std::vector<uint16_t> inc = std::vector<uint16_t>((size_t)W * H, 0);
    scanr::ChromeState chrome;
    v2data::Ctx c() { chrome = chromeOfScan(scan); return v2data::Ctx{&chrome, {&scan}, nullptr}; }
    void rows(std::vector<uint16_t>& fb, int y0, int y1, bool v1Chrome) {
        std::vector<uint16_t> buf((size_t)W * 16);
        for (int y = y0; y < y1; y += 16) {
            const int h = y + 16 > y1 ? y1 - y : 16;
            scanr::S s(buf.data(), W, y, h);
            if (!v1Chrome) {
                r.compose(s, c());              // every screen is composed whole from its blocks
            } else {                            // the fallback: today's whole screen (an engine screen's), then the ring
                if (r.engine()) {
                    if (r.v1Screen() == Screen::Menu) menr::composeStrip(s, W, H, menu); else scanr::composeStrip(s, W, H, scan);
                }
                r.over(s, c(), v1Chrome);
            }
            memcpy(fb.data() + (size_t)y * W, buf.data(), (size_t)W * h * 2);
        }
    }
    std::vector<uint16_t> full(bool v1Chrome = false) { std::vector<uint16_t> fb((size_t)W * H, 0); rows(fb, 0, H, v1Chrome); return fb; }
    void drain(bool v1Chrome = false) { while (r.pending()) { const auto sl = r.nextSlice(4); rows(inc, sl.y0, sl.y1, v1Chrome); } }
};

static void present_marks_changed_rows() {
    Harness h; h.r.begin(&builtin, &builtin);
    v2esc::Detector esc;
    h.r.present(h.c(), 5000, false, -1, -1, false, esc);
    h.drain();
    h.r.present(h.c(), 5016, false, -1, -1, false, esc);
    expect(!h.r.pending(), "present_marks_changed_rows: no change -> not pending");
    h.scan.battPct = h.scan.battPct == 50 ? 51 : 50; h.scan.pmuOk = h.scan.hasCell = true;
    h.r.present(h.c(), 5032, false, -1, -1, false, esc);
    const auto sl = h.r.nextSlice(100);
    expect(h.r.pending() == false && sl.y0 == 0 && sl.y1 == 48, ("present_marks_changed_rows: battery -> rows 0..47 (" + std::to_string(sl.y0) + ".." + std::to_string(sl.y1) + ")").c_str());
}

// Bench band (V2REDRAW 1 y0 y1): invalidateRows marks only rows y0..y1-1, the frame composes those strips and nothing else.
static void invalidate_rows_composes_only_the_band() {
    Harness h; h.r.begin(&builtin, &builtin);
    v2esc::Detector esc;
    h.r.present(h.c(), 5000, false, -1, -1, false, esc);
    h.drain();
    h.r.present(h.c(), 5016, false, -1, -1, false, esc);
    expect(!h.r.pending(), "invalidate_rows: settled, nothing pending");
    h.r.invalidateRows(120, 200);
    h.r.present(h.c(), 5032, false, -1, -1, false, esc);
    expect(h.r.pending(), "invalidate_rows: the band makes a frame pending");
    const auto sl = h.r.nextSlice(100);
    // 16-row strips: rows 120..199 sit in strips 112..208
    expect(!h.r.pending() && sl.y0 == 112 && sl.y1 == 208, ("invalidate_rows: composes only strips 112..208 (" + std::to_string(sl.y0) + ".." + std::to_string(sl.y1) + ")").c_str());
}

// Bench rect (V2REDRAW 1 y0 y1 x0 x1): invalidateRect marks one column region; the frame composes it as that region
// (not the full-width rows) over the strips it meets.
static void invalidate_rect_composes_one_region() {
    Harness h; h.r.begin(&builtin, &builtin);
    v2esc::Detector esc;
    h.r.present(h.c(), 5000, false, -1, -1, false, esc);
    h.drain();
    expect(!h.r.pending(), "invalidate_rect: drained, nothing pending");
    // As the board's V2REDRAW does it: marked the moment the frame finishes, before the next present (the runner still
    // remembers the last present as pending then).
    h.r.invalidateRect(100, 120, 60, 80);
    h.r.present(h.c(), 5032, false, -1, -1, false, esc);
    expect(h.r.pending(), "invalidate_rect: the rect makes a frame pending");
    uieng::Rect rg[v2run::Runner::MAX_REGIONS];
    const int n = h.r.regions(rg, v2run::Runner::MAX_REGIONS);
    expect(n == 1 && rg[0].x == 100 && rg[0].y == 120 && rg[0].w == 60 && rg[0].h == 80,
           ("invalidate_rect: one region 100,120 60x80 (n " + std::to_string(n) + ")").c_str());
    const auto sl = h.r.nextSlice(100);
    expect(!h.r.pending() && sl.y0 == 112 && sl.y1 == 208, ("invalidate_rect: strips 112..208 (" + std::to_string(sl.y0) + ".." + std::to_string(sl.y1) + ")").c_str());
}

static void invalidate_rect_parts_are_regions() {
    Harness h; h.r.begin(&builtin, &builtin);
    v2esc::Detector esc;
    h.r.present(h.c(), 5000, false, -1, -1, false, esc);
    h.drain();
    h.r.invalidateRect(100, 120, 80, 80, 8);
    h.r.present(h.c(), 5032, false, -1, -1, false, esc);
    uieng::Rect rg[v2run::Runner::MAX_REGIONS];
    const int n = h.r.regions(rg, v2run::Runner::MAX_REGIONS);
    bool ok = n == 8;
    for (int i = 0; ok && i < 8; ++i) ok = rg[i].x == 100 + 10 * i && rg[i].y == 120 && rg[i].w == 10 && rg[i].h == 80;
    expect(ok, ("invalidate_rect parts: 8 column regions 10x80 (n " + std::to_string(n) + ")").c_str());
    const auto sl = h.r.nextSlice(100);
    expect(sl.y0 == 112 && sl.y1 == 208, ("invalidate_rect parts: strips 112..208 (" + std::to_string(sl.y0) + ".." + std::to_string(sl.y1) + ")").c_str());
}

static void incremental_equals_full() {
    Harness h; h.r.begin(&builtin, &builtin);
    v2esc::Detector esc;
    std::mt19937 rng(20261120);
    uint32_t now = 5000, downs = 0;
    bool all = true;
    int pressX = -1, pressY = -1, holdLeft = 0, fired = 0;
    h.r.present(h.c(), now, false, -1, -1, false, esc);
    h.drain();
    for (int step = 0; step < 40; ++step) {
        const int k = (int)(rng() % 9);
        bool down = false;
        if (holdLeft > 0) { down = true; --holdLeft; }
        else if (k == 0) { h.scan.gps.valid = !h.scan.gps.valid; h.scan.gps.mode = 3; }
        else if (k == 1) { h.scan.battPct = (int)(rng() % 101); h.scan.charging = rng() % 2; }
        else if (k == 2) { h.scan.rec = (scanr::Rec)(rng() % 5); }
        else if (k == 3) { h.scan.poi = (ui::PoiStatus)(rng() % 6); }
        else if (k == 4) { h.scan.bridgeOn = !h.scan.bridgeOn; h.scan.nodes = (int)(rng() % 100000); }
        else if (k == 5) { down = true; pressX = 240; pressY = 298; ++downs; }               // a press on the CODEX tab, lifted next step
        else if (k == 6 && step < 20) { down = true; pressX = 100; pressY = 150; ++downs; holdLeft = 3; }   // a still hold, lifted at step 8
        else if (k == 7) { h.scan.sd = (ui::StorageState)(rng() % 3); }
        else { h.scan.theme = (uint8_t)(rng() % pal::TH_COUNT); pal::setTheme(h.scan.theme); h.menu.theme = h.scan.theme; h.r.invalidateAll(); }
        now += down && pressX == 100 ? 500 : 40;   // the still hold: 4 x 500 ms reaches the ring's step 8, then lifts
        if (esc.sample(down, pressX, pressY, now, downs)) { h.r.escape(); ++fired; }
        h.r.present(h.c(), now, down, pressX, pressY, false, esc);
        if (h.r.takeChanged()) h.r.invalidateAll();
        h.drain();
        if (h.inc != h.full()) { all = false; printf("    step %d (k %d): incremental != full\n", step, k); break; }
    }
    // A hold that fires: still for 3 s on the body.
    esc.sample(false, -1, -1, now, downs);
    ++downs;
    for (uint32_t t = 0; t <= 3100 && all; t += 125) {
        now += 125;
        if (esc.sample(true, 300, 150, now, downs)) { h.r.escape(); ++fired; }
        h.r.present(h.c(), now, true, 300, 150, false, esc);
        if (h.r.takeChanged()) h.r.invalidateAll();
        h.drain();
        if (h.inc != h.full()) { all = false; printf("    hold t %u: incremental != full\n", t); }
    }
    expect(all && fired >= 1, ("incremental_equals_full: 40 random steps and a firing hold (fired " + std::to_string(fired) + ")").c_str());
}

static void selected_follows_screen() {
    Harness h; h.r.begin(&builtin, &builtin);
    v2esc::Detector esc;
    h.r.go(builtin.screenFor(v2theme::C_MENU));
    h.r.present(h.c(), 1, false, -1, -1, false, esc);
    const int menuBtn = blockAt(h.r, "MENU"), scanTab = blockAt(h.r, "SCAN");
    expect(menuBtn >= 0 && h.r.state(menuBtn).selected && !h.r.state(scanTab).selected, "selected_follows_screen: on menu the MENU button is selected");
    h.r.go(builtin.screenFor(v2theme::C_SCAN));
    h.r.present(h.c(), 2, false, -1, -1, false, esc);
    const int scanTab2 = blockAt(h.r, "SCAN"), menuBtn2 = blockAt(h.r, "MENU");   // Scan's blocks come before the bars (stage 3)
    expect(h.r.state(scanTab2).selected && !h.r.state(menuBtn2).selected, "selected_follows_screen: after go(scan) SCAN is, MENU is not");
}

static void pressed_flash() {
    Harness h; h.r.begin(&builtin, &builtin);
    v2esc::Detector esc;
    const int codex = blockAt(h.r, "CODEX");
    h.r.present(h.c(), 1, true, 230, 300, false, esc);
    expect(h.r.state(codex).pressed, "pressed_flash: finger down inside CODEX -> pressed");
    h.r.present(h.c(), 2, false, -1, -1, false, esc);
    expect(!h.r.state(codex).pressed, "pressed_flash: lift -> not");
}

// The v1-chrome fallback (an alert takeover, a v1 layout pack): hits() leaves v1's own list as it is, on an engine screen too.
static void hits_fallback_untouched() {
    v2run::Runner r; r.begin(&builtin, &builtin);
    r.go(builtin.screenFor(v2theme::C_SCAN));
    uieng::HitList v1;
    for (int i = 0; i < 5; ++i) v1.add("v1", uieng::Rect{i * 50, 50, 44, 44}, uieng::Action::Nav, i, nullptr, "");
    uieng::HitList h = v1;
    r.hits(h, true);
    expect(r.engine() && h.count == 5 && !memcmp(&h.items[0], &v1.items[0], sizeof(uieng::Hit) * 5),
           "hits_fallback_untouched: v1 chrome on an engine screen leaves the 5 v1 hits unchanged");
}

// Stage 6c pin (plan decision 5): no screen keeps v1 hits; hits() leaves only the shown tap blocks, topmost first.
static void hits_block_taps_only() {
    v2run::Runner r; r.begin(&builtin, &builtin);
    const int scan = builtin.screenFor(v2theme::C_SCAN);
    r.go(scan);
    uieng::HitList h;
    for (int i = 0; i < 5; ++i) h.add("v1", uieng::Rect{i * 50, 50, 44, 44}, uieng::Action::Nav, i, nullptr, "");
    r.hits(h, false);
    const v2theme::Screen& sc = builtin.screens[scan];
    int taps = 0;
    for (int i = 0; i < sc.n; ++i) {
        const v2theme::Block& b = builtin.blocks[sc.first + i];
        taps += (b.tap.kind || b.hold.kind) && b.type != v2theme::B_LIST && v2draw::shownUnder(builtin, sc.first + i, 1);
    }
    bool allV2 = true;
    for (int i = 0; i < h.count; ++i) allV2 &= !strcmp(h.items[i].slot, "v2") && h.items[i].action == uieng::Action::OrientToggle;
    expect(taps > 0 && h.count == taps && allV2,
           ("hits_block_taps_only: built-in Scan, 5 v1 hits in -> only its " + std::to_string(taps) + " v2 tap blocks (" + std::to_string(h.count) + ")").c_str());
}

// Stage 6c pin (review focus 5): a plain block screen leaves the router on the v1 screen it came from.
static void v1_screen_stays_on_plain_screen() {
    {   v2run::Runner r; r.begin(&builtin, &builtin);
        r.follow(Screen::Codex);
        const bool onCodex = r.v1Screen() == Screen::Codex;
        r.go(idx(builtin, "themes"));
        const bool stays = r.v1Screen() == Screen::Codex && r.screen() == idx(builtin, "themes");
        r.go(builtin.screenFor(v2theme::C_SCAN));
        expect(onCodex && stays && r.v1Screen() == Screen::Scan, "v1_screen_stays_on_plain_screen: built-in codex -> themes stays Codex, scan -> Scan"); }
    {   v2run::Runner r; r.begin(&blocks, &builtin);
        r.follow(Screen::Codex);
        const bool onCodex = r.v1Screen() == Screen::Codex;
        r.go(idx(blocks, "about"));
        const bool stays = r.v1Screen() == Screen::Codex && r.screen() == idx(blocks, "about");
        r.go(blocks.screenFor(v2theme::C_SCAN));
        expect(onCodex && stays && r.v1Screen() == Screen::Scan, "v1_screen_stays_on_plain_screen: blocks codex -> about stays Codex, scan -> Scan"); }
}

static void hits_never_overflow() {
    v2run::Runner r; r.begin(&blocks, &builtin);
    uieng::HitList full;
    for (int i = 0; i < 22; ++i) full.add("x", uieng::Rect{0, 50, 10, 10}, uieng::Action::Nav, 0, nullptr, "");
    r.go(idx(blocks, "many"));
    uieng::HitList h = full; r.hits(h, false);
    expect(h.count == 22, ("hits_never_overflow: block-only screen with 22 taps -> 22 (" + std::to_string(h.count) + ")").c_str());
}

static void tap_translation() {
    v2run::Runner r; r.begin(&builtin, &builtin);
    const int scan = builtin.screenFor(v2theme::C_SCAN);
    const v2theme::Screen& sc = builtin.screens[scan];
    auto find = [&](uint8_t kind) { for (int i = 0; i < sc.n; ++i) if (builtin.blocks[sc.first + i].tap.kind == kind) return i; return -1; };
    auto findHold = [&]() { for (int i = 0; i < sc.n; ++i) if (builtin.blocks[sc.first + i].hold.kind) return i; return -1; };
    scanr::ChromeState c; uieng::Hit o{};
    using A = uieng::Action;
    expect(r.tap(find(v2nav::ACT_MENU), cx(c), o) && o.action == A::Nav && o.payload == 3, "tap_translation: menu -> Nav 3");
    r.go(scan);
    expect(r.tap(find(v2nav::ACT_MARK_POI), cx(c), o) && o.action == A::MarkPoi, "tap_translation: mark_poi -> MarkPoi");
    expect(r.tap(find(v2nav::ACT_REC_TOGGLE), cx(c), o) && o.action == A::ToggleLogging, "tap_translation: record.toggle -> ToggleLogging");
    c.rec = scanr::Rec::Saving;
    expect(!r.tap(find(v2nav::ACT_REC_TOGGLE), cx(c), o), "tap_translation: record.* while saving -> nothing");
    c.rec = scanr::Rec::Off;
    expect(r.tap(find(v2nav::ACT_BRIDGE_TOGGLE), cx(c), o) && o.action == A::SettingStep && o.payload == 9, "tap_translation: set:bridge=toggle -> SettingStep 9");
    expect(r.tap(find(v2nav::ACT_OPEN_GPS), cx(c), o) && o.action == A::OpenGps, "tap_translation: open:gps -> OpenGps");
    expect(r.tap(find(v2nav::ACT_OPEN_POWER), cx(c), o) && o.action == A::PowerDetail, "tap_translation: open:power -> PowerDetail");
    expect(r.hold(cx(c), false, o) && o.action == A::Nav && o.payload == (int)uieng::ScreenId::Attune && !strcmp(o.slot, "bridge-hold"), "tap_translation: on_hold open:bridge -> Nav Attune");
    const v2theme::Rect16 hr = r.holdRect(false), br = builtin.blocks[sc.first + findHold()].r;
    expect(hr.x == br.x && hr.w == br.w, "tap_translation: holdRect is the on_hold block");
    // Synthetic actions on a copy of the built-in.
    static v2theme::Theme t2; t2 = builtin;
    v2run::Runner q; q.begin(&t2, &builtin); q.go(scan);
    v2theme::Block& b = t2.blocks[sc.first + find(v2nav::ACT_MARK_POI)];
    struct Row { uint8_t kind; scanr::Rec rec; bool bridge; bool want; A action; int payload; const char* name; };
    const Row rows[] = {
        {v2nav::ACT_REC_START, scanr::Rec::Off, false, true, A::ToggleLogging, 0, "record.start while off"},
        {v2nav::ACT_REC_START, scanr::Rec::On, false, false, A::ToggleLogging, 0, "record.start while on -> nothing"},
        {v2nav::ACT_REC_STOP, scanr::Rec::On, false, true, A::ToggleLogging, 0, "record.stop while on"},
        {v2nav::ACT_REC_STOP, scanr::Rec::Off, false, false, A::ToggleLogging, 0, "record.stop while off -> nothing"},
        {v2nav::ACT_REC_STOP, scanr::Rec::Saving, false, false, A::ToggleLogging, 0, "record.stop while saving -> nothing"},
        {v2nav::ACT_BRIDGE_ON, scanr::Rec::Off, true, false, A::SettingStep, 9, "set:bridge=on while on -> nothing"},
        {v2nav::ACT_BRIDGE_ON, scanr::Rec::Off, false, true, A::SettingStep, 9, "set:bridge=on while off"},
        {v2nav::ACT_BRIDGE_OFF, scanr::Rec::Off, true, true, A::SettingStep, 9, "set:bridge=off while on"},
        {v2nav::ACT_BRIDGE_OFF, scanr::Rec::Off, false, false, A::SettingStep, 9, "set:bridge=off while off -> nothing"},
        {v2nav::ACT_OPEN_BRIDGE, scanr::Rec::Off, false, true, A::Nav, (int)uieng::ScreenId::Attune, "open:bridge"},
    };
    for (const Row& w : rows) {
        b.tap = v2theme::Action{w.kind, 0};
        scanr::ChromeState cc; cc.rec = w.rec; cc.bridgeOn = w.bridge;
        uieng::Hit hh{};
        const bool real = q.tap((int)(&b - &t2.blocks[sc.first]), cx(cc), hh);
        expect(real == w.want && (!real || (hh.action == w.action && hh.payload == w.payload)), std::string("tap_translation: ").append(w.name).c_str());
    }
    b.tap = v2theme::Action{v2nav::ACT_GO, (uint8_t)t2.screenFor(v2theme::C_FILES)};
    expect(q.tap((int)(&b - &t2.blocks[sc.first]), cx(c), o) && o.action == A::Nav && o.payload == 10 && !strcmp(o.slot, "v2-go") && q.screen() == t2.screenFor(v2theme::C_FILES),
           "tap_translation: go:files -> Nav 10, the runner moves");
    q.go(t2.screenFor(v2theme::C_DETAIL));
    const v2theme::Screen& ds = t2.screens[q.screen()];
    t2.blocks[ds.first + 1].tap = v2theme::Action{v2nav::ACT_BACK, 0};
    expect(q.tap(1, cx(c), o) && o.action == A::Back, "tap_translation: back on the engine Detail -> v1 Back");
}

static void history_back() {
    const int scan = blocks.screenFor(v2theme::C_SCAN), menu = blocks.screenFor(v2theme::C_MENU), about = idx(blocks, "about");
    scanr::ChromeState c; uieng::Hit o{};
    v2run::Runner q; q.begin(&blocks, &builtin);
    q.go(menu); q.go(about);
    const bool hit = q.tap(blockAt(q, "BACK"), cx(c), o);
    expect(q.screen() == menu && hit && o.action == uieng::Action::Nav && o.payload == 3, "history_back: scan -> menu -> about -> back -> menu (Nav 3)");
    q.back();
    expect(q.screen() == scan, "history_back: back -> scan");
    q.back();
    expect(q.screen() == scan && scan == blocks.start, "history_back: back with an empty history -> the start screen");
    v2run::Runner z; z.begin(&blocks, &builtin);
    for (int i = 0; i < 9; ++i) z.go(i % 2 ? about : menu);   // 9 pushes: scan, then menu/about; the oldest (scan) drops
    int pops = 0; while (pops < 20) { const int before = z.screen(); z.back(); ++pops; if (z.screen() == scan && before != scan) break; }
    expect(pops == 9, ("history_back: 9 pushes keep the last 8, then the start (" + std::to_string(pops) + " backs)").c_str());
}

static void go_block_only_and_back() {
    v2run::Runner r; r.begin(&blocks, &builtin);
    scanr::ChromeState c; uieng::Hit o{};
    r.takeChanged();
    r.go(blocks.screenFor(v2theme::C_MENU)); r.takeChanged();
    const int about = blockAt(r, "ABOUT");
    expect(!r.tap(about, cx(c), o) && r.takeChanged() && !r.engine(), "go_block_only_and_back: go:about -> no v1 hit, changed, a plain block screen");
    expect(!r.takeChanged(), "go_block_only_and_back: takeChanged is true once");
    expect(r.tap(blockAt(r, "SCAN"), cx(c), o) && o.action == uieng::Action::Nav && o.payload == 0 && r.takeChanged() && r.screen() == blocks.screenFor(v2theme::C_SCAN),
           "go_block_only_and_back: go:scan -> Nav 0 and changed again");
    expect(!r.follow(Screen::Scan), "go_block_only_and_back: following the router's Scan changes nothing");
    expect(r.follow(Screen::Codex) && r.takeChanged(), "go_block_only_and_back: follow is true on a real change");
}

static void alert_hits_pass_through() {
    v2run::Runner r; r.begin(&builtin, &builtin);
    uieng::HitCtx ctx; ctx.alertTakeover = 2;
    const uieng::HitList v1 = uieng::scanHits(480, 320, ctx);
    uieng::HitList h = v1;
    r.hits(h, true);
    expect(h.count == 1 && v1.count == 1 && !strcmp(h.items[0].slot, "alert"), "alert_hits_pass_through: the one full-screen alert hit");
    const uieng::Rect br = uieng::chrome(480, 320).bridge;
    const v2theme::Rect16 hr = r.holdRect(true);
    expect(hr.x == br.x && hr.y == br.y && hr.w == br.w && hr.h == br.h, "alert_hits_pass_through: holdRect(true) is the v1 bridge chip");
}

static void ring_from_1000() {
    Harness h; h.r.begin(&builtin, &builtin);
    h.r.go(builtin.screenFor(v2theme::C_MENU));   // a still screen: the built-in Scan's radar repaints as its contacts age (stage 3)
    v2esc::Detector esc;
    h.r.present(h.c(), 0, false, -1, -1, false, esc); h.drain();
    esc.sample(false, -1, -1, 0, 0);
    bool early = false;
    uint32_t t = 0;                                   // the finger goes down at 0
    for (; t < 1000; t += 10) { esc.sample(true, 240, 160, t, 1); h.r.present(h.c(), t, true, 240, 160, false, esc); early |= h.r.pending(); h.drain(); }
    expect(!early, "ring_from_1000: no ring rows before 1000 ms");
    esc.sample(true, 240, 160, 1000, 1); h.r.present(h.c(), 1000, true, 240, 160, false, esc);
    const auto sl = h.r.nextSlice(100);
    const v2theme::Rect16 rr = v2draw::ringRect(240, 160);
    if (sl.y0 != 128 || sl.y1 != 192) printf("    ring slice %d..%d\n", sl.y0, sl.y1);
    expect(sl.y0 == rr.y / 16 * 16 && sl.y1 >= rr.y + rr.h && sl.y1 - rr.y - rr.h < 16, "ring_from_1000: at 1000 the ring rect's rows");
    h.rows(h.inc, sl.y0, sl.y1, false);
    esc.sample(true, 240, 160, 1100, 1); h.r.present(h.c(), 1100, true, 240, 160, false, esc);
    const bool mid = h.r.pending();
    esc.sample(true, 240, 160, 1125, 1); h.r.present(h.c(), 1125, true, 240, 160, false, esc);
    expect(!mid && h.r.pending(), "ring_from_1000: the step changes at 1125, not 1100");
    h.drain();
    esc.sample(false, -1, -1, 2000, 1); h.r.present(h.c(), 2000, false, -1, -1, false, esc);
    expect(h.r.pending(), "ring_from_1000: lift -> the ring rows once more");
    h.drain();
    const auto f = h.full();
    int ring = 0;
    for (int y = rr.y; y < rr.y + rr.h; ++y) for (int x = rr.x; x < rr.x + rr.w; ++x) ring += f[(size_t)y * W + x] == pal::WITCH_HI;
    expect(ring == 0 && h.inc == f, "ring_from_1000: the next full frame has no ring pixels");
}

// Final review, Important 1: a "v2" hit taken from one screen's list must not act on another screen's block.
static void stale_tap_refused() {
    v2run::Runner r; r.begin(&blocks, &builtin);
    r.go(blocks.screenFor(v2theme::C_MENU));
    uieng::HitList h; r.hits(h, false);
    int about = -1;
    for (int i = 0; i < h.count; ++i) if (!strcmp(h.items[i].slot, "v2") && (h.items[i].payload & 0xFF) == blockAt(r, "ABOUT")) about = h.items[i].payload;
    scanr::ChromeState c; uieng::Hit o{};
    expect(about >= 0 && !r.tapHit(about, cx(c), o) && !r.engine(), "stale_tap_refused: a menu hit taken on menu acts (go:about)");
    expect(!r.tapHit(about, cx(c), o) && r.screen() == idx(blocks, "about"), "stale_tap_refused: the same menu hit on about does nothing");
}

// ---- stage 3: the Scan present step, regions, translation ----

// The built-in files with scan.json replaced (an engine screen), loaded into t.
static bool loadWithScan(v2theme::Theme& t, const std::string& scanJson, const std::string& manifestKeys = "") {
    Files f;
    const v2theme::Source b = v2builtin::source();
    std::vector<char> buf(v2lim::MAX_SCREEN_FILE);
    const char* ids[] = {"scan", "domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "detail", "files", "themes"};
    auto get = [&](const std::string& path) { const long n = b.read(b.ctx, path.c_str(), buf.data(), buf.size()); return std::string(buf.data(), n > 0 ? (size_t)n : 0); };
    f["theme.json"] = get("theme.json");
    if (!manifestKeys.empty()) f["theme.json"].insert(f["theme.json"].find('{') + 1, manifestKeys + ",");
    f["sets/bars.json"] = get("sets/bars.json");
    for (const char* id : ids) f[std::string("screens/") + id + ".json"] = get(std::string("screens/") + id + ".json");
    f["screens/scan.json"] = scanJson;
    char why[96] = "";
    const bool ok = v2theme::load(v2theme::Source{&readMem, &f}, t, buf.data(), buf.size(), why, sizeof why);
    if (!ok) printf("    scan theme: %s\n", why);
    return ok;
}
// A theme that moves and shrinks the radar: a 101 px radar at the left, the tiles on the right.
static const char* kMovedScan = "{\"engine\":\"scan\",\"blocks\":["
    "{\"type\":\"count\",\"rect\":[364,52,100,68],\"source\":\"wifi.count\",\"on_tap\":\"filter:wifi\"},"
    "{\"type\":\"count\",\"rect\":[364,124,100,68],\"source\":\"wifi5.count\",\"on_tap\":\"filter:wifi5\"},"
    "{\"type\":\"count\",\"rect\":[364,196,100,68],\"source\":\"ble.count\",\"on_tap\":\"filter:ble\"},"
    "{\"type\":\"radar\",\"rect\":[8,60,101,101]},"
    "{\"type\":\"channel\",\"rect\":[120,52,100,24]},{\"type\":\"badge\",\"rect\":[120,100,62,62]},"
    "{\"type\":\"spectrum\",\"rect\":[200,194,66,74]},{\"include\":\"bars\"}]}";
static v2theme::Theme moved, many14, overlap14;

// The Scan harness: the runner on an engine screen; the incremental frame is built only from the regions (or rows)
// each present step hands out, exactly as the device's slice loop does.
struct ScanH {
    v2run::Runner r;
    scanr::ScanScene scan = scanfix::demo(pal::TH_UMBRAVOX);
    scanr::ChromeState chrome;
    scanr::FieldBlip blips[8] = {};
    std::vector<uint16_t> inc = std::vector<uint16_t>((size_t)W * H, 0);
    v2esc::Detector esc;
    explicit ScanH(const v2theme::Theme& t) {
        r.begin(&t, &builtin);
        for (int i = 0; i < 6; ++i) blips[i] = scanfix::BLIPS[i];
        scan.blips = blips; scan.animateSweep = true; scan.sweep = ui::SW_RADAR;
    }
    v2data::Ctx c() { chrome = chromeOfScan(scan); return v2data::Ctx{&chrome, {&scan}, nullptr}; }
    void present(bool v1 = false) { r.present(c(), scan.now, false, -1, -1, v1, esc); }
    std::vector<uint16_t> full() {
        std::vector<uint16_t> fb((size_t)W * H, 0), buf((size_t)W * 16);
        for (int y = 0; y < H; y += 16) { scanr::S s(buf.data(), W, y, 16); r.compose(s, c()); memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
        return fb;
    }
    void drain() {
        std::vector<uint16_t> buf((size_t)W * 16);
        uieng::Rect rg[12];
        const int nr = r.regions(rg, 12);
        while (r.pending()) {
            const auto sl = r.nextSlice(4);
            for (int sy = sl.y0; sy < sl.y1; sy += 16) {
                const int sh = sy + 16 > sl.y1 ? sl.y1 - sy : 16;
                if (nr > 0) {
                    for (int i = 0; i < nr; ++i) {
                        if (rg[i].y >= sy + sh || rg[i].y + rg[i].h <= sy) continue;
                        const int lo = std::max(0, rg[i].x), hi = std::min(W, rg[i].x + rg[i].w);
                        scanr::S s(buf.data(), W, sy, sh, lo, hi);
                        r.compose(s, c());
                        for (int y = 0; y < sh; ++y) memcpy(inc.data() + (size_t)(sy + y) * W + lo, buf.data() + (size_t)y * (hi - lo), (size_t)(hi - lo) * 2);
                    }
                } else {
                    scanr::S s(buf.data(), W, sy, sh);
                    r.compose(s, c());
                    memcpy(inc.data() + (size_t)sy * W, buf.data(), (size_t)W * sh * 2);
                }
            }
        }
    }
    // Frame i of the scripted live Scan: the sweep turns, counts change every 10th frame, a contact appears at 50 and
    // goes at 200, the fx history moves every second, the sweep style changes at 150 and back at 160.
    void step(int i) {
        scan.now = 5000 + 16 * (uint32_t)i;
        if (i % 10 == 0) { scan.wifi += 3; if (i % 20 == 0) scan.ble += 1; }
        scan.nBlips = i >= 50 && i < 200 ? 7 : 6;
        blips[6] = scanr::FieldBlip{77, 60, 1, 5000 + 16 * 50};
        scan.fx.on = true;
        const int sec = (int)(scan.now / 1000);
        for (int k = 0; k < 3; ++k) for (int j = 0; j < scanr::kSpark; ++j) scan.fx.spark[k][j] = (uint8_t)((j + sec + k) % 9);
        for (int j = 0; j < 21; ++j) scan.fx.peak[j] = (uint8_t)((j * 13 + sec * 7) % 101);
        scan.sweep = i >= 150 && i < 160 ? ui::SW_PULSE : ui::SW_RADAR;
    }
};

static bool run300(const v2theme::Theme& t, const char* name) {
    ScanH h(t);
    h.present(); h.drain();
    int regionFrames = 0;
    for (int i = 1; i <= 300; ++i) {
        h.step(i);
        h.present();
        uieng::Rect rg[12];
        regionFrames += h.r.regions(rg, 12) > 0;
        h.drain();
        if (h.inc != h.full()) { printf("    %s frame %d: incremental != full\n", name, i); return false; }
    }
    printf("    %s: %d of 300 frames used regions\n", name, regionFrames);
    return regionFrames > 200;
}
static void incremental_equals_full_builtin() { expect(run300(builtin, "built-in"), "incremental_equals_full_builtin: 300 live frames, regions only, equal a full compose"); }
static void incremental_equals_full_moved() { expect(run300(moved, "moved"), "incremental_equals_full_moved: the same with a 101 px radar at the left"); }

static uieng::Rect rectOf(const v2theme::Theme& t, int screen, uint8_t type) {
    const v2theme::Screen& sc = t.screens[screen];
    for (int i = 0; i < sc.n; ++i) { const v2theme::Block& b = t.blocks[sc.first + i]; if (b.type == type) return uieng::Rect{b.r.x, b.r.y, b.r.w, b.r.h}; }
    return uieng::Rect{0, 0, 0, 0};
}

static void sweep_only_marks_wedge() {
    bool all = true;
    for (const v2theme::Theme* t : {&builtin, &moved}) {
        ScanH h(*t);
        h.scan.fx.on = false; h.scan.now = 5000;
        h.present(); h.drain();
        h.scan.now = 5016;
        h.present();
        uieng::Rect rg[12], want[6];
        const int n = h.r.regions(rg, 12);
        const int m = scanr::sweepRects(ui::SW_RADAR, rectOf(*t, h.r.screen(), v2theme::B_RADAR), 5000, 5016, want, 6);
        bool same = n == m;
        for (int i = 0; i < n && same; ++i) same = rg[i] == want[i];
        if (!same) printf("    %d regions (want %d): %d,%d %dx%d\n", n, m, rg[0].x, rg[0].y, rg[0].w, rg[0].h);
        const auto sl = h.r.nextSlice(100);
        all &= same && sl.y0 == want[0].y / 16 * 16 && sl.y1 >= want[0].y + want[0].h && !h.r.pending();
    }
    expect(all, "sweep_only_marks_wedge: only the clock moves 16 ms -> the regions are sweepRects' wedge, nothing else");
}

static void counts_mark_tile() {
    ScanH h(builtin);
    h.scan.fx.on = false;
    h.present(); h.drain();
    h.scan.wifi += 1;
    h.present();
    uieng::Rect rg[12];
    const int n = h.r.regions(rg, 12);
    expect(n == 1 && rg[0] == uieng::Rect{16, 52, 100, 68}, "counts_mark_tile: only wifi changes -> one region, the WIFI tile");
}

static void regions_cap() {
    ScanH h(many14);
    h.scan.fx.on = false;
    h.present(); h.drain();
    h.scan.wifi += 1;
    h.present();
    uieng::Rect rg[12];
    const int n = h.r.regions(rg, 12);
    const v2theme::Screen& sc = many14.screens[h.r.screen()];
    int changed = 0, covered = 0;
    for (int i = 0; i < sc.n; ++i) {
        const v2theme::Block& b = many14.blocks[sc.first + i];
        if (!(b.type == v2theme::B_COUNT && b.source == v2data::S_WIFI) && !(b.type == v2theme::B_VALUE && b.source == v2data::S_WIFI)) continue;
        ++changed;
        for (int k = 0; k < n; ++k) if (rg[k].x <= b.r.x && rg[k].y <= b.r.y && rg[k].x + rg[k].w >= b.r.x + b.r.w && rg[k].y + rg[k].h >= b.r.y + b.r.h) { ++covered; break; }
    }
    expect(n == 12 && changed == 15 && covered == changed, ("regions_cap: 15 changed blocks -> 12 regions covering all (" + std::to_string(n) + ", " + std::to_string(covered) + "/" + std::to_string(changed) + ")").c_str());
    h.drain();
    expect(h.inc == h.full(), "regions_cap: the capped frame equals a full compose");
}

static void pending_then_marks_rows() {
    ScanH h(builtin);
    h.scan.fx.on = false;
    h.present(); h.drain();
    h.scan.wifi += 1; h.present();
    uieng::Rect rg[12];
    const bool first = h.r.regions(rg, 12) == 1;
    h.r.nextSlice(1);                       // part of it served
    h.scan.ble += 1; h.present();          // a new change while the frame is pending
    expect(first && h.r.pending() && h.r.regions(rg, 12) == 0, "pending_then_marks_rows: a change while pending -> rows only");
    h.drain();
    expect(h.inc == h.full(), "pending_then_marks_rows: the rows frame equals a full compose");
}

static void fallback_flip_repaints() {
    ScanH h(builtin);
    h.present(); h.drain();
    h.present(true);
    auto sl = h.r.nextSlice(100);
    const bool flip1 = sl.y0 == 0 && sl.y1 == H;
    while (h.r.pending()) h.r.nextSlice(100);
    h.scan.wifi += 5; h.scan.now += 16; h.scan.battPct = h.scan.battPct == 50 ? 51 : 50;
    h.present(true);
    const bool quiet = !h.r.pending();
    h.esc.sample(true, 240, 160, h.scan.now, 1);
    h.esc.sample(true, 240, 160, h.scan.now + 1200, 1);
    h.scan.now += 1200;
    h.r.present(h.c(), h.scan.now, true, 240, 160, true, h.esc);
    sl = h.r.nextSlice(100);
    const v2theme::Rect16 rr = v2draw::ringRect(240, 160);
    const bool ring = sl.y0 == rr.y / 16 * 16 && sl.y1 >= rr.y + rr.h && sl.y1 - (rr.y + rr.h) < 16;
    h.esc.sample(false, -1, -1, h.scan.now, 1);
    h.present(true); while (h.r.pending()) h.r.nextSlice(100);
    h.present(false);
    sl = h.r.nextSlice(100);
    const bool flip2 = sl.y0 == 0 && sl.y1 == H;
    expect(flip1 && quiet && ring && flip2, "fallback_flip_repaints: each flip repaints all; in the fallback only the ring is marked");
}

static void tap_translation_scan() {
    v2run::Runner r; r.begin(&builtin, &builtin);
    const v2theme::Screen& sc = builtin.screens[r.screen()];
    scanr::ChromeState c; uieng::Hit o{};
    bool tiles = true;
    for (int k = 0; k < 3; ++k) {
        int bi = -1;
        for (int i = 0; i < sc.n; ++i) if (builtin.blocks[sc.first + i].tap.kind == v2nav::ACT_FILTER && builtin.blocks[sc.first + i].tap.arg == k) bi = i;
        tiles &= bi >= 0 && r.tap(bi, cx(c), o) && o.action == uieng::Action::CodexFilter && o.payload == k && !strcmp(o.slot, "v2-filter");
    }
    expect(tiles, "tap_translation_scan: filter:wifi|wifi5|ble -> CodexFilter 0|1|2");
    int threat = -1;
    for (int i = 0; i < sc.n; ++i) if (builtin.blocks[sc.first + i].tap.kind == v2nav::ACT_OPEN_THREAT) threat = i;
    o = uieng::Hit{};
    o.key = "stale";
    expect(threat >= 0 && r.tap(threat, cx(c), o) && o.action == uieng::Action::OpenThreatDetail && o.key == nullptr && !strcmp(o.slot, "v2-threat"),
           "tap_translation_scan: open:threat -> OpenThreatDetail with no key (the device attaches the matched one)");
    expect(r.screen() == builtin.screenFor(v2theme::C_SCAN), "tap_translation_scan: the runner stays on Scan");
}

static void back_skips_detail() {
    v2run::Runner r; r.begin(&blocks, &builtin);
    const int scan = blocks.screenFor(v2theme::C_SCAN), detail = blocks.screenFor(v2theme::C_DETAIL);
    r.follow(Screen::Detail);
    const bool onDetail = r.screen() == detail;
    r.go(idx(blocks, "about"));
    r.back();
    const int first = r.screen();
    r.back();
    expect(onDetail && first != detail && first == scan && r.screen() == scan, "back_skips_detail: scan -> detail -> about -> back -> back lands on scan, never detail");
    r.follow(Screen::Detail); r.go(idx(blocks, "about"));
    scanr::ChromeState c; uieng::Hit o{};
    const bool hit = r.tap(blockAt(r, "BACK"), cx(c), o);
    expect(r.screen() == scan && hit && o.action == uieng::Action::Nav && o.payload == 0, "back_skips_detail: a BACK block skips Detail too (Nav 0)");
}

static bool makeStage3() {
    std::string vals;
    for (int i = 0; i < 14; ++i)
        vals += ",{\"type\":\"value\",\"rect\":[" + std::to_string(120 + (i % 7) * 34) + "," + std::to_string(100 + (i / 7) * 24) + ",32,20],\"source\":\"wifi.count\"}";
    std::string m = kMovedScan;
    m.replace(m.find(",{\"include\""), 0, vals);
    return loadWithScan(moved, kMovedScan) && loadWithScan(many14, m);
}

static bool makeOverlap() {   // the moved Scan with 14 overlapping 400 px value blocks, all reading wifi.count
    std::string vals;
    for (int i = 0; i < 14; ++i) vals += ",{\"type\":\"value\",\"rect\":[" + std::to_string(8 + i * 4) + ",200,400,40],\"source\":\"wifi.count\"}";
    std::string m = kMovedScan;
    m.replace(m.find(",{\"include\""), 0, vals);
    return loadWithScan(overlap14, m);
}

// Final review C1: the device loop's shape. main.cpp snapshots (commit + present) only while nothing is pending, then
// services one 4-strip slice per pass; the runner's frames must complete, use regions, and equal a full compose.
static void device_loop_completes_frames() {
    ScanH h(builtin);
    h.scan.fx.on = false;
    std::vector<uint16_t> buf((size_t)W * 16);
    uieng::Rect rg[12];
    int nr = 0, frames = 0, regionFrames = 0, i = 0, longest = 0, since = 0;
    bool same = true;
    for (int pass = 0; pass < 600; ++pass) {
        const bool v1Pending = false;                       // drained after every commit on a screen the runner owns
        if (!v2frame::framePending(true, v1Pending, h.r.pending())) {
            h.step(++i);
            h.scan.fx.on = false;
            h.present();
            nr = h.r.regions(rg, 12);
        }
        if (!h.r.pending()) continue;
        const auto sl = h.r.nextSlice(4);
        auto compose = [&](scanr::S& s) { h.r.compose(s, h.c()); };
        struct St {
            std::vector<uint16_t>& inc;
            void full(int sy, const uint16_t* b, int sh) { memcpy(inc.data() + (size_t)sy * W, b, (size_t)W * sh * 2); }
            void region(int sy, const uint16_t* b, int sh, int lo, int w, int) { for (int y = 0; y < sh; ++y) memcpy(inc.data() + (size_t)(sy + y) * W + lo, b + (size_t)y * w, (size_t)w * 2); }
        } st{h.inc};
        uimeter::Count n;
        if (sl.y1 > sl.y0) v2frame::slice(rg, nr, W, sl.y0, sl.y1, buf.data(), frames > 0, st, compose, n);
        ++since;
        if (sl.done) {
            ++frames; regionFrames += nr > 0; longest = std::max(longest, since); since = 0;
            if (same && h.inc != h.full()) { same = false; printf("    frame %d: incremental != full\n", frames); }
        }
    }
    printf("    %d frames in 600 passes, %d with regions, longest %d passes\n", frames, regionFrames, longest);
    expect(frames >= 100 && regionFrames >= frames - 2 && same, "device_loop_completes_frames: present only between frames, 4 strips a pass: frames finish, use regions, equal a full compose");
}

// Final review I1: on the device present's clock (millis() in the hook) runs a little ahead of the scene's own clock
// (sc.now, what the blocks draw at). A contact that expires between the two must still be repainted.
static void scene_clock_signs() {
    ScanH h(builtin);
    h.scan.fx.on = false; h.scan.animateSweep = false;
    h.scan.nBlips = 7;
    h.blips[6] = scanr::FieldBlip{77, 60, 1, 1000};
    h.scan.now = 1000 + 59995;                               // 59995 ms old: shown
    h.r.present(h.c(), h.scan.now + 10, false, -1, -1, false, h.esc); h.drain();
    h.scan.now = 1000 + 60011;                               // expired at the scene's clock
    h.r.present(h.c(), h.scan.now + 10, false, -1, -1, false, h.esc); h.drain();
    expect(h.inc == h.full(), "scene_clock_signs: a contact expiring between present's clock and the scene's is repainted");
}

// ---- stage 4, Task 1: entry frames, the region cost guard, entryShown (device-loop shape: ui/v2/loop.h) ----

// The Scan feed as the device sees it: compose reads the LAST snapshot's scene (none before the first present on Scan).
struct ScanFeed {
    ScanH& h;
    int i = 0;
    bool presented = false;
    scanr::ChromeState none;
    bool present(v2run::Runner&) { h.step(++i); h.scan.fx.on = false; h.present(); presented = true; return true; }
    v2data::Ctx ctx() { return presented ? h.c() : v2data::Ctx{&none, {}, nullptr}; }
};
static int alignedRows(int y, int h) { const int a = y / 16 * 16, b = std::min(H, (y + h + 15) / 16 * 16); return b - a; }

static void entry_composes_once() {
    ScanH h(builtin);
    const int scan = builtin.screenFor(v2theme::C_SCAN), menu = builtin.screenFor(v2theme::C_MENU);
    h.r.go(menu);
    h.r.present(h.c(), h.scan.now, false, -1, -1, false, h.esc);
    while (h.r.pending()) h.r.nextSlice(100);
    h.r.go(scan);                                         // entering Scan from MENU
    ScanFeed f{h};
    v2loop::Mirror m;
    m.valid = true;                                       // the panel already shows MENU
    const v2loop::Stats st = v2loop::run(h.r, f, 60, 4, &m);
    struct Idle { ScanFeed& f; bool present(v2run::Runner&) { return false; } v2data::Ctx ctx() { return f.ctx(); } } idle{f};
    v2loop::run(h.r, idle, 40, 4, &m);                    // finish the frame in flight
    const uint32_t f1 = st.frames.size() > 0 ? st.frames[0].px : 0, f2 = st.frames.size() > 1 ? st.frames[1].px : 0;
    const uieng::Rect radar = rectOf(builtin, scan, v2theme::B_RADAR);
    const uint32_t radarPx = (uint32_t)radar.w * (uint32_t)alignedRows(radar.y, radar.h);
    printf("    entry: frame 1 %u px, frame 2 %u px (radar %u), %zu frames\n", f1, f2, radarPx, st.frames.size());
    expect(st.frames.size() >= 2 && f1 <= (uint32_t)W * H, "entry_composes_once: frame 1 composes at most the panel");
    expect(st.frames.size() >= 2 && f2 <= radarPx, "entry_composes_once: frame 2 composes only the sweep (inside the radar's rows)");
    uint32_t later = 0;                                    // the steady frames after it (the sweep wedge each time)
    for (size_t k = 2; k < st.frames.size(); ++k) later = std::max(later, st.frames[k].px);
    printf("    steady frames: at most %u px\n", later);
    expect(st.frames.size() > 2 && f2 <= later && (uint64_t)(f1 + f2) * 10 < (uint64_t)W * H * 12,
           "entry_composes_once: frame 2 is a steady frame (no more than any later one); frames 1+2 below 1.2 x the panel");
    expect(m.px == h.full(), "entry_composes_once: the mirror equals a full compose");
}

static void regions_never_cost_more_than_rows() {
    ScanH h(overlap14);
    h.scan.fx.on = false; h.scan.animateSweep = false;
    h.present(); h.drain();
    h.scan.wifi += 1;                                     // 14 overlapping value blocks and the WIFI tile change
    struct Feed { ScanH& h; int n = 0; bool present(v2run::Runner&) { if (n++) return false; h.present(); return true; } v2data::Ctx ctx() { return h.c(); } } f{h};
    v2loop::Mirror m; m.px = h.inc; m.valid = true;
    const v2loop::Stats st = v2loop::run(h.r, f, 40, 4, &m);
    const v2theme::Screen& sc = overlap14.screens[h.r.screen()];
    int y0 = H, y1 = 0;
    for (int i = 0; i < sc.n; ++i) {
        const v2theme::Block& b = overlap14.blocks[sc.first + i];
        if ((b.type == v2theme::B_COUNT || b.type == v2theme::B_VALUE) && b.source == v2data::S_WIFI) { y0 = std::min(y0, (int)b.r.y); y1 = std::max(y1, b.r.y + b.r.h); }
    }
    const uint32_t rows = (uint32_t)W * (uint32_t)alignedRows(y0, y1 - y0);
    const uint32_t px = st.frames.empty() ? 0 : st.frames[0].px;
    printf("    overlapping: %u px composed, rows they span %u px\n", px, rows);
    expect(!st.frames.empty() && px <= rows, "regions_never_cost_more_than_rows: 14 overlapping changed blocks compose at most their full-width rows");
    expect(m.px == h.full(), "regions_never_cost_more_than_rows: the frame equals a full compose");
}

static void entry_shown() {
    ScanH h(builtin);
    const int menu = builtin.screenFor(v2theme::C_MENU);
    h.r.go(menu);
    const bool afterGo = !h.r.entryShown();
    h.present();
    bool before = true;
    while (h.r.pending()) { const auto sl = h.r.nextSlice(4); if (!sl.done) before &= !h.r.entryShown(); }
    const bool shown = h.r.entryShown();
    h.r.go(builtin.screenFor(v2theme::C_SCAN));
    expect(afterGo && before && shown && !h.r.entryShown(), "entry_shown: false after go, true after the frame's last slice, false after the next go");
}

// ---- stage 4, Task 6: the built-in Codex from list blocks: row signatures, paging, filters ----
struct ListH {
    v2run::Runner r;
    codr::CodexRow all[20];
    char keys[20][20], names[20][24];
    codr::CodexScene sc = codfix::demo(pal::TH_UMBRAVOX);
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    std::vector<uint16_t> inc = std::vector<uint16_t>((size_t)W * H, 0);
    int off = 0, total = 14;
    uint32_t now = 5000, downs = 0;
    ListH() {
        for (int i = 0; i < 20; ++i) {
            snprintf(keys[i], 20, "w:%02d", i); snprintf(names[i], 24, i % 5 == 4 ? "" : "NET %d", i);
            all[i] = codr::CodexRow{keys[i], names[i], (uint8_t)(i % 3), -45 - (i * 7) % 50, (uint8_t)(1 + i % 11), i % 7 == 3};
        }
        r.begin(&builtin, &builtin);
        r.go(builtin.screenFor(v2theme::C_CODEX));
    }
    void project() {   // the device: the window from the offset, as many rows as the list shows
        const int rows = r.listRows(), n = std::max(0, std::min(rows, total - off));
        sc.rows = all + off; sc.nRows = n; sc.pageLo = n ? off + 1 : 0; sc.pageHi = n ? off + n : 0; sc.listTotal = total;
    }
    v2data::Ctx c() { chrome = v2draw::chromeOf(sc); v2data::Ctx d{&chrome, {}, nullptr}; d.sc.codex = &sc; return d; }
    void present(bool down = false, int x = -1, int y = -1) { project(); now += 16; sc.now = now; r.present(c(), now, down, x, y, false, esc, downs); }
    std::vector<uint16_t> full() {
        std::vector<uint16_t> fb((size_t)W * H, 0), buf((size_t)W * 16);
        for (int y = 0; y < H; y += 16) { scanr::S s(buf.data(), W, y, 16); r.compose(s, c()); memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
        return fb;
    }
    void drain() {
        std::vector<uint16_t> buf((size_t)W * 16);
        uieng::Rect rg[12];
        const int nr = r.regions(rg, 12);
        while (r.pending()) {
            const auto sl = r.nextSlice(4);
            for (int sy = sl.y0; sy < sl.y1; sy += 16) {
                const int sh = sy + 16 > sl.y1 ? sl.y1 - sy : 16;
                if (nr > 0) {
                    for (int i = 0; i < nr; ++i) {
                        if (rg[i].y >= sy + sh || rg[i].y + rg[i].h <= sy) continue;
                        const int lo = std::max(0, rg[i].x), hi = std::min(W, rg[i].x + rg[i].w);
                        scanr::S s(buf.data(), W, sy, sh, lo, hi);
                        r.compose(s, c());
                        for (int y = 0; y < sh; ++y) memcpy(inc.data() + (size_t)(sy + y) * W + lo, buf.data() + (size_t)y * (hi - lo), (size_t)(hi - lo) * 2);
                    }
                } else {
                    scanr::S s(buf.data(), W, sy, sh);
                    r.compose(s, c());
                    memcpy(inc.data() + (size_t)sy * W, buf.data(), (size_t)W * sh * 2);
                }
            }
        }
    }
    int block(uint8_t kind, uint8_t arg) const {
        const v2theme::Screen& s = builtin.screens[r.screen()];
        for (int i = 0; i < s.n; ++i) { const v2theme::Block& b = builtin.blocks[s.first + i]; if (b.tap.kind == kind && b.tap.arg == arg && b.type == v2theme::B_BUTTON) return i; }
        return -1;
    }
    int value(uint8_t src) const {
        const v2theme::Screen& s = builtin.screens[r.screen()];
        for (int i = 0; i < s.n; ++i) { const v2theme::Block& b = builtin.blocks[s.first + i]; if (b.type == v2theme::B_VALUE && b.source == src) return i; }
        return -1;
    }
    // The device's "v2-page": page by the list's rows (uiproj::pageOffset).
    bool page(int dir) {
        uieng::Hit o{};
        if (!r.tap(block(v2nav::ACT_PAGE, dir > 0 ? 1 : 0), c(), o) || strcmp(o.slot, "v2-page") || o.action != uieng::Action::CodexPage || o.payload != dir) return false;
        const int per = r.listRows();
        off = total <= 0 ? 0 : std::max(0, std::min(off + dir * per, ((total - 1) / per) * per));
        return true;
    }
};

static void incremental_equals_full_lists() {
    ListH h;
    h.present(); h.drain();
    int regionFrames = 0;
    for (int i = 1; i <= 300; ++i) {
        if (i % 7 == 0) h.all[h.off + 1].rssi = h.all[h.off + 1].rssi == -50 ? -80 : -50;    // one row's rssi
        if (i % 23 == 0) h.off = (h.off + 1) % 12;                                          // the offset steps
        if (i % 41 == 0) h.sc.filter = (uint8_t)((h.sc.filter + 1) % 4);                    // the filter changes
        if (i % 60 == 30) h.total = 0;                                                      // empty <-> rows
        if (i % 60 == 45) h.total = 14;
        if (i % 13 == 0) h.all[h.off].label = h.all[h.off].label[0] ? "" : "AGED";         // a row ages / renames
        h.present();
        uieng::Rect rg[12];
        regionFrames += h.r.regions(rg, 12) > 0;
        h.drain();
        if (h.inc != h.full()) { printf("    frame %d: incremental != full\n", i); expect(false, "incremental_equals_full_lists"); return; }
    }
    printf("    %d frames used regions\n", regionFrames);
    expect(regionFrames > 30, "incremental_equals_full_lists: 300 frames (rssi, offset, filter, empty, rename) from regions equal a full compose");
}

static void one_row_marks_row() {
    ListH h;
    h.present(); h.drain();
    h.all[2].rssi = -90;
    h.present();
    uieng::Rect rg[12];
    const int n = h.r.regions(rg, 12);
    const uieng::Rect row2 = uieng::codex(W, H).rows[2];
    printf("    regions: %d\n", n);
    expect(n == 1 && rg[0] == row2, "one_row_marks_row: only row 2's rssi changes -> one region, row 2's rect");
    h.drain();
    expect(h.inc == h.full(), "one_row_marks_row: the frame equals a full compose");
}

static bool agrees(ListH& h, const char* step) {
    h.present(); h.drain();
    const int n = h.sc.nRows;
    char want[16];
    snprintf(want, sizeof want, "%d-%d", n ? h.off + 1 : 0, n ? h.off + n : 0);
    const int range = h.value(v2data::S_CODEX_RANGE), prev = h.block(v2nav::ACT_PAGE, 0), next = h.block(v2nav::ACT_PAGE, 1);
    const bool ok = range >= 0 && !strcmp(h.r.state(range).text, want) && h.r.state(prev).disabled == (h.off == 0) &&
                    h.r.state(next).disabled == (h.off + n >= h.total) && h.inc == h.full();
    if (!ok) printf("    %s: off %d, range \"%s\" (want %s), prev %d next %d\n", step, h.off, range >= 0 ? h.r.state(range).text : "?", want, h.r.state(prev).disabled, h.r.state(next).disabled);
    return ok;
}
static void page_then_drag() {
    ListH h;
    bool ok = agrees(h, "start");
    ok &= h.page(+1) && agrees(h, "NEXT");                         // 4-6
    // drag back one row: the finger moves down 50 px on row 1
    const uieng::Rect r1 = uieng::codex(W, H).rows[1];
    ++h.downs;
    ok &= h.r.listPress(200, r1.y + 10, h.c());
    for (int y = r1.y + 10; y <= r1.y + 60; y += 5) { h.present(true, 200, y); const int d = h.r.takeScroll(); h.off += d; }
    h.present(false); h.off += h.r.takeScroll();
    if (h.off != 2) printf("    drag back: off %d\n", h.off);
    ok &= h.off == 2 && agrees(h, "drag back 1");
    while (h.off + h.sc.nRows < h.total) ok &= h.page(+1) && agrees(h, "NEXT to the end");
    if (h.off != 11) printf("    end: off %d rows %d\n", h.off, h.sc.nRows);
    ok &= h.off == 11 && h.r.state(h.block(v2nav::ACT_PAGE, 1)).disabled;   // 12-14: NEXT looks disabled
    // final review I1: a NEXT that looks disabled does nothing (after a drag v1's pager would move 12-14 to 13-14)
    {   uieng::Hit o{};
        const bool none = !h.r.tap(h.block(v2nav::ACT_PAGE, 1), h.c(), o);
        if (!none) printf("    a disabled NEXT gave a hit\n");
        ok &= none && agrees(h, "NEXT at the end") && h.off == 11 && h.sc.nRows == 3; }
    // a drag forward at the end never moves it (plan decision 2)
    ++h.downs; h.r.listPress(200, r1.y + 30, h.c());
    for (int y = r1.y + 30; y >= r1.y - 30; y -= 5) { h.present(true, 200, y); h.off += h.r.takeScroll(); }
    h.present(false); h.off += h.r.takeScroll();
    ok &= h.off == 11 && agrees(h, "drag forward at the end");
    // open a row, Back from Detail: the same offset and page
    ++h.downs; h.r.listPress(200, r1.y + 20, h.c()); h.present(false);
    uieng::Hit o{};
    ok &= h.r.takeListTap(h.c(), o) && o.action == uieng::Action::OpenDeviceDetail && !strcmp(o.key, h.keys[12]);
    h.r.follow(Screen::Detail);
    h.r.back();
    ok &= h.r.screen() == builtin.screenFor(v2theme::C_CODEX) && agrees(h, "back from detail");
    expect(ok, "page_then_drag: NEXT, drag back 1 row, NEXT to and at the end, Back from Detail: range text, PREV/NEXT disabled and offset agree");
}

// final review I1: PREV at the top does nothing either.
static void disabled_page_does_nothing() {
    ListH h;
    h.present(); h.drain();
    uieng::Hit o{};
    const int prev = h.block(v2nav::ACT_PAGE, 0), next = h.block(v2nav::ACT_PAGE, 1);
    expect(h.r.state(prev).disabled && !h.r.tap(prev, h.c(), o) && !h.r.state(next).disabled && h.r.tap(next, h.c(), o),
           "disabled_page_does_nothing: PREV at the top gives no hit; an enabled NEXT does");
}

// final review I2 (plan Review Focus 4): the total drops below the offset after devices expire.
static void offset_after_shrink() {
    ListH h;
    h.off = 11;
    bool ok = agrees(h, "at 12-14");
    h.total = 8;
    h.off = std::max(0, std::min(h.off, ((h.total - 1) / 3) * 3));   // the device: uiproj::pageOffset(8, 11, 3) = 6
    ok &= h.off == 6 && agrees(h, "shrunk to 8") && h.sc.nRows == 2;
    // a drag forward does not move it; back one row does
    const uieng::Rect r0 = uieng::codex(W, H).rows[0];
    ++h.downs; h.r.listPress(200, r0.y + 10, h.c());
    for (int y = r0.y + 10; y >= r0.y - 40; y -= 5) { h.present(true, 200, y); h.off += h.r.takeScroll(); }
    h.present(false); h.off += h.r.takeScroll();
    ok &= h.off == 6 && agrees(h, "drag forward on 7-8");   // never forward of a short last page
    ++h.downs; h.r.listPress(200, r0.y + 10, h.c());
    for (int y = r0.y + 10; y <= r0.y + 60; y += 5) { h.present(true, 200, y); h.off += h.r.takeScroll(); }
    h.present(false); h.off += h.r.takeScroll();
    ok &= h.off == 5 && agrees(h, "drag back one row");
    h.total = 0; h.off = 0;
    ok &= agrees(h, "all expired") && h.sc.nRows == 0 && h.r.takeScroll() == 0;
    const int prev = h.block(v2nav::ACT_PAGE, 0), next = h.block(v2nav::ACT_PAGE, 1);
    ok &= h.r.state(prev).disabled && h.r.state(next).disabled;
    expect(ok, "offset_after_shrink: rows drawn = rows projected, the range and disabled looks follow, drags clamp, an empty list scrolls 0");
}

static void filter_cells_selected() {
    ListH h;
    bool ok = true;
    for (uint8_t f = 0; f < 4; ++f) {
        h.sc.filter = f;
        h.present(); h.drain();
        int selected = 0, which = -1;
        for (uint8_t k = 0; k < 4; ++k) { const int b = h.block(v2nav::ACT_FILTER, k); if (b >= 0 && h.r.state(b).selected) { ++selected; which = k; } }
        ok &= selected == 1 && which == f;
    }
    expect(ok, "filter_cells_selected: exactly the filter cell of the scene's filter is selected");
    uieng::Hit o{};
    expect(h.r.tap(h.block(v2nav::ACT_FILTER, 3), h.c(), o) && o.action == uieng::Action::OpenLocatedCodex && !strcmp(o.slot, "v2-filter"),
           "filter_cells_selected: filter:located -> OpenLocatedCodex");
}

// Task 9: the device loop's shape (ui/v2/loop.h) on the engine Codex and Echoes: frames finish, use regions, and the
// mirror equals a full compose.
static void device_loop_lists() {
    {   ListH h;
        struct Feed { ListH& h; int i = 0; bool present(v2run::Runner&) { ++i; if (i % 3 == 0) h.all[h.off + (i / 3) % 3].rssi -= 5; if (i % 50 == 0) h.off = (h.off + 1) % 10; h.present(); return true; } v2data::Ctx ctx() { return h.c(); } } f{h};
        v2loop::Mirror m;
        const v2loop::Stats st = v2loop::run(h.r, f, 600, 4, &m);
        struct Idle { Feed& f; bool present(v2run::Runner&) { return false; } v2data::Ctx ctx() { return f.ctx(); } } idle{f};
        v2loop::run(h.r, idle, 40, 4, &m);
        int regions = 0; for (const auto& fr : st.frames) regions += fr.regions > 0;
        printf("    codex: %zu frames, %d with regions\n", st.frames.size(), regions);
        expect(st.frames.size() >= 100 && regions >= 50 && m.px == h.full(), "device_loop_completes_frames: Codex from blocks: frames finish, use regions, equal a full compose");
    }
    {   v2run::Runner r; r.begin(&builtin, &builtin); r.go(builtin.screenFor(v2theme::C_ECHOES));
        echr::EchoRow rows[2] = {};
        rows[0] = echr::EchoRow{"HOTEL-WIFI", "A0:A1:A2:A3:A4:A5", false, 12, -61, 6, 3, false, ""};
        rows[1] = echr::EchoRow{"", "02:00:00:00:00:01", true, 240, -77, 11, 1, true, "SEEN WITH AP 00:11:22:33:44:55"};
        echr::EchoScene sc = echfix::demo(pal::TH_UMBRAVOX);
        sc.rows = rows; sc.nRows = 2;
        scanr::ChromeState chrome;
        v2esc::Detector esc;
        struct Feed { v2run::Runner& r; echr::EchoScene& sc; echr::EchoRow* rows; scanr::ChromeState& ch; v2esc::Detector& esc; int i = 0;
            v2data::Ctx ctx() { ch = v2draw::chromeOf(sc); v2data::Ctx d{&ch, {}, nullptr}; d.sc.echoes = &sc; return d; }
            bool present(v2run::Runner&) { ++i; if (i % 4 == 0) rows[i % 8 == 0].agoS += 1; sc.now += 16; r.present(ctx(), sc.now, false, -1, -1, false, esc, 0); return true; } } f{r, sc, rows, chrome, esc};
        v2loop::Mirror m;
        const v2loop::Stats st = v2loop::run(r, f, 600, 4, &m);
        struct Idle { Feed& f; bool present(v2run::Runner&) { return false; } v2data::Ctx ctx() { return f.ctx(); } } idle{f};
        v2loop::run(r, idle, 40, 4, &m);
        std::vector<uint16_t> full((size_t)W * H), buf((size_t)W * 16);
        for (int y = 0; y < H; y += 16) { scanr::S s(buf.data(), W, y, 16); r.compose(s, f.ctx()); memcpy(full.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
        int regions = 0; for (const auto& fr : st.frames) regions += fr.regions > 0;
        printf("    echoes: %zu frames, %d with regions\n", st.frames.size(), regions);
        expect(st.frames.size() >= 100 && regions >= 50 && m.px == full, "device_loop_completes_frames: Echoes from blocks: frames finish, use regions, equal a full compose");
    }
}

// ---- stage 4b: Omens' and Files' taps (plan decisions 1, 3, 8; review focus 1, 2, 4) ----
static v2theme::Theme OF;
// The device's Omens and Files state the scenes are projected from (as engine_adapter.cpp's AlertPage / AlertClose).
struct OFR {
    v2run::Runner r;
    omnr::OmenScene om = v2omf::omens(v2omf::O_LIST3);
    flsr::FilesScene fs = v2omf::files(v2omf::F_LIST3);
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    bool files;
    int omenOff = 0;
    uint32_t now = 10000;
    explicit OFR(bool onFiles) : files(onFiles) {
        r.begin(&OF, &builtin);
        r.go(OF.screenFor(files ? v2theme::C_FILES : v2theme::C_OMENS));
        present();
    }
    v2data::Ctx c() {
        v2data::Ctx d{&chrome, {}, nullptr};
        if (files) d.sc.files = &fs; else { d.sc.omens = &om; d.omenOffset = omenOff; }
        return d;
    }
    void present() { now += 20; r.present(c(), now, false, -1, -1, false, esc, 0); }
    int block(uint8_t kind, uint8_t arg, bool modeOn) {
        const v2theme::Screen& sc = OF.screens[r.screen()];
        for (int i = 0; i < sc.n; ++i) {
            const v2theme::Block& b = OF.blocks[sc.first + i];
            if (b.tap.kind == kind && b.tap.arg == arg && b.mode != v2data::M_NONE && b.modeNot != modeOn) return i;
        }
        return -1;
    }
    int value(v2data::Src src) {
        const v2theme::Screen& sc = OF.screens[r.screen()];
        for (int i = 0; i < sc.n; ++i) if (OF.blocks[sc.first + i].type == v2theme::B_VALUE && OF.blocks[sc.first + i].source == src) return i;
        return -1;
    }
    bool listed(const uieng::Rect& want) {
        uieng::HitList hl; r.hits(hl, false);
        for (int i = 0; i < hl.count; ++i) if (hl.items[i].rect == want) return true;
        return false;
    }
};

static void hidden_blocks_have_no_taps() {
    using A = uieng::Action;
    OFR f(true);
    const uieng::Rect del{384, 224, 88, 44}, yes{8, 224, 228, 44}, no{244, 224, 228, 44};
    const int bDel = f.block(v2nav::ACT_FILES_DELETE, 0, false), bYes = f.block(v2nav::ACT_FILES_YES, 0, true), bNo = f.block(v2nav::ACT_FILES_NO, 0, true);
    uieng::Hit o{};
    expect(f.listed(del) && !f.listed(yes) && !f.listed(no), "hidden_blocks_have_no_taps: the list mode lists DELETE, not YES / NO");
    expect(f.r.tap(bDel, f.c(), o) && o.action == A::FileDelete, "hidden_blocks_have_no_taps: DELETE with a deletable selection -> FileDelete");
    expect(!f.r.tap(bYes, f.c(), o), "hidden_blocks_have_no_taps: a hidden YES taps nothing");
    f.fs = v2omf::files(v2omf::F_CONFIRM64);
    f.present();
    expect(!f.listed(del) && f.listed(yes) && f.listed(no), "hidden_blocks_have_no_taps: in the confirm DELETE's rect is not listed; YES and NO are");
    expect(!f.r.tap(bDel, f.c(), o), "hidden_blocks_have_no_taps: in the confirm DELETE taps nothing");
    const bool y = f.r.tap(bYes, f.c(), o) && o.action == A::FileConfirmYes;
    const bool n = f.r.tap(bNo, f.c(), o) && o.action == A::FileConfirmNo;
    expect(y && n, "hidden_blocks_have_no_taps: YES -> FileConfirmYes, NO -> FileConfirmNo");
    f.fs = v2omf::files(v2omf::F_NO_SEL);
    f.present();
    expect(f.r.state(bDel).disabled && !f.r.tap(bDel, f.c(), o), "hidden_blocks_have_no_taps: DELETE with nothing deletable looks disabled, taps nothing");
    f.fs = v2omf::files(v2omf::F_LIST3);
    f.present();
    expect(!f.r.state(bDel).disabled, "hidden_blocks_have_no_taps: DELETE with a deletable selection is enabled");
    const int bRef = f.block(v2nav::ACT_FILES_REFRESH, 0, false);
    expect(f.r.tap(bRef, f.c(), o) && o.action == A::FileRefresh, "hidden_blocks_have_no_taps: REFRESH -> FileRefresh");
    // Files' < > follow first > 0 / first + shown < total (decision 8); FilePage +-1.
    f.fs = v2omf::files(v2omf::F_NINE_AT_6);
    f.present();
    const int bPrev = f.block(v2nav::ACT_PAGE, 0, false), bNext = f.block(v2nav::ACT_PAGE, 1, false);
    expect(!f.r.state(bPrev).disabled && f.r.state(bNext).disabled && !f.r.tap(bNext, f.c(), o) && f.r.tap(bPrev, f.c(), o) && o.action == A::FilePage && o.payload == -1,
           "hidden_blocks_have_no_taps: Files at 7-9 / 9: > disabled, < -> FilePage -1");
    // Omens' < > are never disabled (v1 draws them the same), in either mode.
    OFR m(false);
    const int lPrev = m.block(v2nav::ACT_PAGE, 0, false), dPrev = m.block(v2nav::ACT_PAGE, 0, true), dNext = m.block(v2nav::ACT_PAGE, 1, true);
    const bool listPrev = !m.r.state(lPrev).disabled && m.r.tap(lPrev, m.c(), o) && o.action == A::AlertPage && o.payload == -1;
    m.om = v2omf::omens(v2omf::O_DETAIL_ONE);
    m.present();
    expect(listPrev && !m.r.state(dPrev).disabled && !m.r.state(dNext).disabled && !m.r.tap(lPrev, m.c(), o),
           "hidden_blocks_have_no_taps: Omens' < at offset 0 is enabled (AlertPage -1); the detail's pair too; the list's < is hidden in the detail");
}

static void alert_test_moves_to_scan() {
    OFR m(false);
    const int omens = m.r.screen();
    uieng::Hit o{};
    const bool hit = m.r.tap(m.block(v2nav::ACT_ALERT_TEST, 0, false), m.c(), o) && o.action == uieng::Action::AlertTest;
    const bool stays = m.r.screen() == omens;          // the device moves to Scan (v1 AlertTest); the runner follows it
    const bool followed = m.r.follow(Screen::Scan) && m.r.screen() == OF.screenFor(v2theme::C_SCAN);
    m.r.back();
    expect(hit && stays && followed && m.r.screen() == omens && m.r.engine(),
           "alert_test_moves_to_scan: TEST ALERT -> AlertTest; the runner follows the device to Scan; back reaches the theme's Omens");
}

// The device's alert log and the detail copy v1 holds (engine_adapter.cpp alertDetail_, filled by alertlog::find at
// AlertOpen): the detail text is built into the copy; the log's storage is what eviction overwrites.
struct OmenLog {
    char text[3][1100];         // the log's entries (the alert's text as the log holds it)
    char copy[1100];            // the adapter's detail copy (omens_present.h builds up to 1024 B)
    void fill() { for (int i = 0; i < 3; ++i) snprintf(text[i], sizeof text[i], "%s", v2omf::longDetail()); }
    const char* open(int i) { snprintf(copy, sizeof copy, "%s", text[i]); return copy; }
    void evict() { for (auto& t : text) snprintf(t, sizeof t, "%s", "X\nEVICTED"); }   // the slot reused by a newer alert
};
// The para block's lines on the page shown, as the runner's para draws and signs them (paraLine with the block's columns).
static std::string paraPage(OFR& m) {
    const v2theme::Screen& sc = OF.screens[m.r.screen()];
    std::string out;
    for (int i = 0; i < sc.n; ++i) {
        const v2theme::Block& b = OF.blocks[sc.first + i];
        if (b.type != v2theme::B_PARA) continue;
        v2data::Ctx d = m.c(); d.paraLines = b.para.lines;
        char line[96];
        for (int k = 0; k < b.para.lines; ++k) { v2data::paraLine((v2data::Src)b.source, d, v2draw::paraCols(b), k, line, sizeof line); out += line; out += '|'; }
    }
    return out;
}

// Review focus 1: the alert behind an open detail leaves the log. The detail keeps the copy, its text, its page and its
// page count; the list offset the runner hands the device is never moved while the detail is up, and BACK shows the list
// at the device's offset. Control: a detail read straight from the log (no copy) changes on eviction, so the text check
// can fail.
static void detail_survives_evict() {
    static OmenLog log;
    log.fill();
    OFR m(false);
    m.om = v2omf::omens(v2omf::O_DETAIL_P1); m.om.total = 9; m.omenOff = 3;
    m.om.detail = log.open(1);
    m.present();
    const int pg = m.value(v2data::S_OMEN_DPAGE);
    const std::string text0 = paraPage(m);
    const bool before = pg >= 0 && !strcmp(m.r.state(pg).text, "1 / 2") && m.r.paraLines() == 8 && text0.find("FLOCK-CAM") == 0;
    // The log evicts every entry and shrinks to 2 alerts: the offset 3 is now past its end.
    log.evict();
    m.om.rows = nullptr; m.om.nRows = 0; m.om.total = 2;
    m.present();
    const int scrollInDetail = m.r.takeScroll();
    const bool after = !strcmp(m.r.state(pg).text, "1 / 2") && m.r.paraLines() == 8 && paraPage(m) == text0 && scrollInDetail == 0;
    expect(before && after, "detail_survives_evict: evicted under the detail: same text, 1 / 2, 8 lines; the runner moves no offset (past the end) while it is up");
    {   // control: the same eviction under a detail that points into the log shows the eviction
        static OmenLog raw;
        raw.fill();
        OFR c(false);
        c.om = v2omf::omens(v2omf::O_DETAIL_P1); c.om.detail = raw.text[1];
        c.present();
        const std::string t0 = paraPage(c);
        raw.evict();
        c.present();
        expect(paraPage(c) != t0, "detail_survives_evict: control: a detail with no copy changes on eviction (the text check can fail)");
    }
    uieng::Hit o{};
    const bool close = m.r.tap(m.block(v2nav::ACT_ALERT_CLOSE, 0, true), m.c(), o) && o.action == uieng::Action::AlertClose;
    m.om.detail = nullptr;                                 // the device closes the detail; the log holds 2: offset 3 is past the end
    m.present();
    const int back = m.r.takeScroll();
    expect(close && m.r.listRows() == 3 && back == -3, "detail_survives_evict: BACK -> AlertClose; the list again owns the offset: 3 of 2 clamps to 0 (-3) on the list, not before");
}

// page:next in the detail: AlertPage +1 from the detail's own button; the list's twin (hidden) taps nothing; and the
// runner moves no list offset, even with the device's offset past the end, which the list would clamp (control below).
static void page_in_detail() {
    OFR m(false);
    m.om = v2omf::omens(v2omf::O_DETAIL_P1); m.om.total = 9; m.omenOff = 20;
    m.present();
    uieng::Hit o{};
    const bool hit = m.r.tap(m.block(v2nav::ACT_PAGE, 1, true), m.c(), o) && o.action == uieng::Action::AlertPage && o.payload == 1 && !strcmp(o.slot, "v2-page");
    const bool twin = !m.r.tap(m.block(v2nav::ACT_PAGE, 1, false), m.c(), o);
    const int s0 = m.r.takeScroll();
    m.om.detailPage = 1;                                   // the device: AlertPage pages the open detail
    m.present();
    const int s1 = m.r.takeScroll();
    expect(hit && twin && s0 == 0 && s1 == 0, "page_in_detail: > in the detail -> AlertPage +1; the hidden list > taps nothing; no list offset move (offset 20 of 9)");
    OFR l(false);   // control: the list shown with the same offset: the runner does move it (to 6 of 9: -14)
    l.om = v2omf::omens(v2omf::O_TOTAL9); l.omenOff = 20;
    l.present();
    expect(l.r.takeScroll() == -14, "page_in_detail: control: the list shown at offset 20 of 9 clamps it (the offset check can fail)");
}

// The device's AlertPage on an open detail the runner draws (task 10): the page steps and clamps as v1, but over the
// para block's pages (its columns and lines). With v1's 38 columns and 8 lines it equals v1's detailPageCount stepping
// on every page and direction; with 4 lines it reaches further and still clamps; paraCols is the shown para's columns.
static void detail_page_step() {
    const char* text = v2omf::longDetail();
    const int v1Pages = omnr::detailPageCount(480, 320, text);
    bool same = v1Pages >= 2;
    for (int p = 0; p < v1Pages; ++p)
        for (int dir = -1; dir <= 1; dir += 2) {
            int v1 = p + dir; if (v1 < 0) v1 = 0; if (v1 >= v1Pages) v1 = v1Pages > 0 ? v1Pages - 1 : 0;   // engine_adapter AlertPage
            same = same && v2run::alertDetailPage(p, dir, text, 38, 8) == v1;
        }
    expect(same, "detail_page_step: 38 columns, 8 lines: every step equals v1's AlertPage over detailPageCount");
    const int lines = omnr::detailLines(text, 38), pages4 = (lines + 3) / 4;
    expect(v2run::alertDetailPage(pages4 - 2, 1, text, 38, 4) == pages4 - 1 && v2run::alertDetailPage(pages4 - 1, 1, text, 38, 4) == pages4 - 1 &&
           v2run::alertDetailPage(0, -1, text, 38, 4) == 0 && pages4 > v1Pages,
           "detail_page_step: 4 lines per page: more pages, the last clamps, page 0 clamps");
    expect(v2run::alertDetailPage(3, 1, nullptr, 38, 8) == 0 && v2run::alertDetailPage(2, 1, text, 0, 8) == 0 && v2run::alertDetailPage(2, 1, text, 38, 0) == 0,
           "detail_page_step: no text, no columns or no lines: page 0");
    OFR m(false);
    const bool list = m.r.paraCols() == 0;
    m.om = v2omf::omens(v2omf::O_DETAIL_P1);
    m.present();
    expect(list && m.r.paraCols() == 38 && m.r.paraLines() == 8, "detail_page_step: paraCols 0 on the list, 38 with the detail open (and 8 lines)");
}

// The device's projection window (task 10): the shown list's rows, or with the list hidden by its mode (Omens' detail,
// Files' confirm) the rows it shows when it comes back, so the frame after the mode flips back is projected right.
static void window_rows_in_mode() {
    OFR m(false);
    const bool list = m.r.windowRows() == 3 && m.r.listRows() == 3;
    m.om = v2omf::omens(v2omf::O_DETAIL_P1);
    m.present();
    const bool detail = m.r.listRows() == 0 && m.r.windowRows() == 3;
    OFR f(true);
    f.fs = v2omf::files(v2omf::F_CONFIRM64);
    f.present();
    expect(list && detail && f.r.listRows() == 0 && f.r.windowRows() == 3,
           "window_rows_in_mode: Omens' detail and Files' confirm hide the list (listRows 0); windowRows keeps its 3 rows");
}

// ---- stage 5 fix round: one Mesh PageText per present ----
static v2theme::Theme MD;
static std::vector<uint16_t> meshFrame(v2run::Runner& r, const v2data::Ctx& d) {
    std::vector<uint16_t> fb((size_t)480 * 320, 0), buf((size_t)480 * 16);
    for (int y = 0; y < 320; y += 16) { scanr::S s(buf.data(), 480, y, 16); r.compose(s, d); memcpy(fb.data() + (size_t)y * 480, buf.data(), buf.size() * 2); }
    return fb;
}
// ---- stage 6b Task 4: one settingsctl::Text per present ----
static v2theme::Theme AT;
static void attune_text_once() {
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    atnr::AttuneScene sc = v2sf::scene(v2sf::states()[0].d);   // tab 0, DISCOVERY PASSIVE
    v2run::Runner r;
    r.begin(&AT, &builtin);
    r.go(AT.screenFor(v2theme::C_ATTUNE));
    v2data::Ctx d{&chrome, {}, nullptr};
    d.sc.attune = &sc;
    r.present(d, 10020, false, -1, -1, false, esc, 0);
    auto blockOf = [&](v2data::Src src) { const v2theme::Screen& s = AT.screens[r.screen()]; for (int i = 0; i < s.n; ++i) if (AT.blocks[s.first + i].source == src) return i; return -1; };
    const int title = blockOf(v2data::S_ATTUNE_C0_TITLE), value = blockOf(v2data::S_ATTUNE_C0_VALUE);
    expect(title >= 0 && value >= 0 && !strcmp(r.state(title).text, "DISCOVERY") && !strcmp(r.state(value).text, "PASSIVE"),
           "attune_text_once: the values read the cards");
    const std::vector<uint16_t> before = meshFrame(r, d);
    // The scene changes in place with NO present: the compose slices of this frame still read the text formatted at the
    // present (one Text per present, not a formatting per block or per slice).
    sc.control.settings.activeDiscovery = true;
    const std::vector<uint16_t> during = meshFrame(r, d);
    expect(during == before, "attune_text_once: compose after an in-place scene change draws the present's text");
    r.present(d, 10040, false, -1, -1, false, esc, 0);
    expect(!strcmp(r.state(value).text, "ACTIVE") && r.state(value).tone == v2theme::T_WARN, "attune_text_once: the next present formats the new text (amber is warn)");
    expect(meshFrame(r, d) != before, "attune_text_once: and the frame follows it");
    // A caller's own Text wins; a scene-less present clears the runner's copy.
    settingsctl::Text own; settingsctl::text(v2sf::states()[1].d, own);
    snprintf(own.value[0], sizeof own.value[0], "MINE");
    v2data::Ctx d2{&chrome, {}, nullptr};
    d2.sc.attune = &sc; d2.stext = &own;
    r.present(d2, 10060, false, -1, -1, false, esc, 0);
    expect(!strcmp(r.state(value).text, "MINE"), "attune_text_once: a Text the caller hands wins");
    v2data::Ctx d3{&chrome, {}, nullptr};
    r.present(d3, 10080, false, -1, -1, false, esc, 0);
    expect(!strcmp(r.state(value).text, ""), "attune_text_once: no Attune scene: the value reads empty");
}

// ---- stage 6b Task 9: one aspr::ControlText per present ----
static v2theme::Theme AS;
static void aspect_text_once() {
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    aspr::AspectScene sc = v2sf::aspectStates()[0].sc;   // tab 0, BRIGHTNESS 80%
    v2run::Runner r;
    r.begin(&AS, &builtin);
    r.go(AS.screenFor(v2theme::C_ASPECT));
    v2data::Ctx d{&chrome, {}, nullptr};
    d.sc.aspect = &sc;
    r.present(d, 10020, false, -1, -1, false, esc, 0);
    auto blockOf = [&](v2data::Src src) { const v2theme::Screen& s = AS.screens[r.screen()]; for (int i = 0; i < s.n; ++i) if (AS.blocks[s.first + i].source == src) return i; return -1; };
    const int title = blockOf(v2data::S_ASPECT_C0_TITLE), value = blockOf(v2data::S_ASPECT_C0_VALUE);
    expect(title >= 0 && value >= 0 && !strcmp(r.state(title).text, "BRIGHTNESS") && !strcmp(r.state(value).text, "80%"),
           "aspect_text_once: the values read the cards");
    const std::vector<uint16_t> before = meshFrame(r, d);
    sc.brightness = 90;   // in place, NO present: compose still reads the text formatted at the present
    expect(meshFrame(r, d) == before, "aspect_text_once: compose after an in-place scene change draws the present's text");
    r.present(d, 10040, false, -1, -1, false, esc, 0);
    expect(!strcmp(r.state(value).text, "90%"), "aspect_text_once: the next present formats the new text");
    expect(meshFrame(r, d) != before, "aspect_text_once: and the frame follows it");
    aspr::ControlText own; aspr::controlText(v2sf::aspectStates()[1].sc, own);
    snprintf(own.value[0], sizeof own.value[0], "MINE");
    v2data::Ctx d2{&chrome, {}, nullptr};
    d2.sc.aspect = &sc; d2.atext = &own;
    r.present(d2, 10060, false, -1, -1, false, esc, 0);
    expect(!strcmp(r.state(value).text, "MINE"), "aspect_text_once: a ControlText the caller hands wins");
    v2data::Ctx d3{&chrome, {}, nullptr};
    r.present(d3, 10080, false, -1, -1, false, esc, 0);
    expect(!strcmp(r.state(value).text, ""), "aspect_text_once: no Aspect scene: the value reads empty");
}

static void mesh_one_page_text_per_present() {
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    mshr::MeshScene sc = v2md::mesh(v2md::MS_SCAN_FRESH);
    v2run::Runner r;
    r.begin(&MD, &builtin);
    r.go(MD.screenFor(v2theme::C_MESH));
    v2data::Ctx d{&chrome, {}, nullptr};
    d.sc.mesh = &sc;
    r.present(d, 10020, false, -1, -1, false, esc, 0);
    auto blockOf = [&](v2data::Src src) { const v2theme::Screen& s = MD.screens[r.screen()]; for (int i = 0; i < s.n; ++i) if (MD.blocks[s.first + i].source == src) return i; return -1; };
    const int title = blockOf(v2data::S_MESH_TITLE), hint = blockOf(v2data::S_MESH_HINT);
    expect(title >= 0 && !strcmp(r.state(title).text, "NODE 10:AA:01") && !strcmp(r.state(hint).text, "DEVICE 2/3 - SCANNING"),
           "mesh_one_page_text_per_present: the values read the node page");
    const std::vector<uint16_t> before = meshFrame(r, d);
    // The scene changes in place (the page, and the node's telemetry) with NO present: the compose slices of this frame still read
    // the page text formatted at the present, so they draw the page the present signed, not a second formatting of the new scene.
    sc.page = 0; sc.nRows = 0; sc.rows = nullptr;
    const std::vector<uint16_t> during = meshFrame(r, d);
    expect(during == before, "mesh_one_page_text_per_present: compose after an in-place scene change draws the present's page (one pageText per present)");
    r.present(d, 10040, false, -1, -1, false, esc, 0);
    expect(!strcmp(r.state(title).text, "THIS HANDHELD") && !strcmp(r.state(hint).text, "DEVICE 1/1 - LOCAL STATUS"),
           "mesh_one_page_text_per_present: the next present formats the new page");
    const std::vector<uint16_t> after = meshFrame(r, d);
    expect(after != before, "mesh_one_page_text_per_present: and the frame follows it");
    // Modes agree with the sources after the node count changes between presents (a node drops off while its page shows).
    mshr::MeshScene s2 = v2md::mesh(v2md::MS_SCAN_FRESH);
    s2.nRows = 1; s2.page = 3;             // node 1's connection page of a single node: clamps to its page 1... (v1 clamp)
    v2data::Ctx d2{&chrome, {}, nullptr};
    d2.sc.mesh = &s2;
    r.present(d2, 10060, false, -1, -1, false, esc, 0);
    mshr::PageText pt; mshr::pageText(s2, pt);
    expect(!strcmp(r.state(title).text, pt.title) && !strcmp(r.state(hint).text, pt.hint), "mesh_one_page_text_per_present: sources equal pageText of the clamped page");
    // A caller that hands its own PageText wins; and a scene-less present clears the runner's copy.
    v2data::Ctx none{&chrome, {}, nullptr};
    r.present(none, 10080, false, -1, -1, false, esc, 0);
    expect(!strcmp(r.state(title).text, ""), "mesh_one_page_text_per_present: with no Mesh scene the sources read empty");
}

// Stage 6a fix (owner ruling "fix present() cost before merge"): with an idle period set, an idle pass (no finger, nothing new
// to enter) inside the period since the last full present does no work; a touch, a lift, a new touch-down, entering a screen,
// the period running out, and the Scan screen (its sweep moves every pass) always present in full. Period 0: every pass.
static void idle_present_throttled() {
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    mshr::MeshScene sc = v2md::mesh(v2md::MS_SCAN_FRESH);
    v2run::Runner r;
    r.begin(&MD, &builtin);
    r.setIdlePeriod(20);
    r.go(MD.screenFor(v2theme::C_MESH));
    v2data::Ctx d{&chrome, {}, nullptr};
    d.sc.mesh = &sc;
    auto blockOf = [&](v2data::Src src) { const v2theme::Screen& s = MD.screens[r.screen()]; for (int i = 0; i < s.n; ++i) if (MD.blocks[s.first + i].source == src) return i; return -1; };
    const int title = blockOf(v2data::S_MESH_TITLE);
    r.present(d, 10000, false, -1, -1, false, esc, 0);                       // entry: full
    expect(title >= 0 && !strcmp(r.state(title).text, "NODE 10:AA:01"), "idle_present_throttled: the entry present is full");
    while (r.pending()) r.nextSlice(100);
    sc.page = 0; sc.nRows = 0; sc.rows = nullptr;                             // the scene changes: the local page
    r.present(d, 10005, false, -1, -1, false, esc, 0);
    expect(!strcmp(r.state(title).text, "NODE 10:AA:01") && !r.pending(), "idle_present_throttled: an idle pass inside the period does nothing");
    r.present(d, 10020, false, -1, -1, false, esc, 0);
    expect(!strcmp(r.state(title).text, "THIS HANDHELD") && r.pending(), "idle_present_throttled: the period runs out: full");
    while (r.pending()) r.nextSlice(100);
    sc = v2md::mesh(v2md::MS_SCAN_FRESH);
    r.present(d, 10021, true, 5, 300, false, esc, 1);                         // a finger down: full at once
    expect(!strcmp(r.state(title).text, "NODE 10:AA:01"), "idle_present_throttled: a touch presents in full");
    while (r.pending()) r.nextSlice(100);
    sc.page = 0; sc.nRows = 0; sc.rows = nullptr;
    r.present(d, 10022, false, -1, -1, false, esc, 1);                        // the lift: full
    expect(!strcmp(r.state(title).text, "THIS HANDHELD"), "idle_present_throttled: the lift presents in full");
    while (r.pending()) r.nextSlice(100);
    sc = v2md::mesh(v2md::MS_SCAN_FRESH);
    r.present(d, 10023, false, -1, -1, false, esc, 1);
    expect(!strcmp(r.state(title).text, "THIS HANDHELD"), "idle_present_throttled: idle again after the lift");
    r.present(d, 10024, false, -1, -1, false, esc, 2);                        // a tap between samples (touch-down count moved)
    expect(!strcmp(r.state(title).text, "NODE 10:AA:01"), "idle_present_throttled: a touch-down between samples presents in full");
    while (r.pending()) r.nextSlice(100);
    r.go(MD.screenFor(v2theme::C_MESH));                                      // re-entered: full on the next pass
    r.present(d, 10025, false, -1, -1, false, esc, 2);
    expect(r.pending() && !strcmp(r.state(title).text, "NODE 10:AA:01"), "idle_present_throttled: entering presents in full");
    r.present(d, 10026, false, -1, -1, true, esc, 2);                         // the chrome fallback flips on an idle pass
    expect(r.pending(), "idle_present_throttled: a chrome fallback flip presents in full (repaint)");
    while (r.pending()) r.nextSlice(100);
    // Review Should 1: a list press still tracked (dispatched after this pass's sample) ends on the next pass, not 20 ms on.
    {   ListH lh;
        lh.r.setIdlePeriod(1000);
        lh.present();
        while (lh.r.pending()) lh.r.nextSlice(100);
        ++lh.downs;
        lh.present();                                                          // the touch-down count moved: full
        const uieng::Rect r1 = uieng::codex(W, H).rows[1];
        const bool pressed = lh.r.listPress(200, r1.y + 10, lh.c());
        lh.present();                                                          // idle by every other test: the press ends here
        uieng::Hit o{};
        expect(pressed && lh.r.takeListTap(lh.c(), o), "idle_present_throttled: a tracked list press ends at the next pass (its tap)");
    }
    // Scan: its sweep moves every pass, so it is never throttled.
    ScanH h(builtin);
    h.r.setIdlePeriod(20);
    h.r.present(h.c(), h.scan.now, false, -1, -1, false, h.esc); h.drain();
    h.scan.now += 1; h.step(1);
    h.r.present(h.c(), h.scan.now, false, -1, -1, false, h.esc); h.drain();
    expect(h.inc == h.full(), "idle_present_throttled: Scan presents every pass");
}

// ---- stage 5, Task 4: the map block reports a change when its dots, track, range or fix state change (screen_domain.cpp's test) ----
static v2theme::Theme DM;
static void map_block_signs_scene() {
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    domr::DomainScene sc = domfix::demo(pal::TH_UMBRAVOX, true);
    static domr::MapDot dots[6]; memcpy(dots, domfix::DOTS, sizeof dots); sc.dots = dots;
    v2run::Runner r;
    r.begin(&DM, &builtin);
    r.go(DM.screenFor(v2theme::C_DOMAIN));
    v2data::Ctx d{&chrome, {}, nullptr};
    d.sc.domain = &sc;
    uint32_t now = 10000;
    auto step = [&] { now += 20; r.present(d, now, false, -1, -1, false, esc, 0); };
    step();
    const v2theme::Screen& scr = DM.screens[r.screen()];
    int mb = -1; for (int i = 0; i < scr.n; ++i) if (DM.blocks[scr.first + i].type == v2theme::B_MAP) mb = i;
    auto sig = [&] { return r.state(mb).sig; };
    const uint32_t s0 = sig();
    step();
    const bool same = mb >= 0 && sig() == s0;
    auto changes = [&](const char* what, auto&& edit) {
        const uint32_t before = sig();
        edit(); step();
        expect(sig() != before, (std::string("map_block_signs_scene: ") + what + " changes the map signature").c_str());
    };
    changes("a dot moving", [&] { dots[2].dx += 3; });
    changes("a dot's threat", [&] { dots[1].threat = !dots[1].threat; });
    changes("the range", [&] { sc.rangeM = 500; });
    changes("the track", [&] { sc.nTrack = 4; });
    changes("the fix going stale", [&] { sc.gps = {}; });
    const uint32_t b4 = sig();
    sc.listTotal += 1; sc.now += 5000; step();
    expect(same && sig() == b4, "map_block_signs_scene: an unchanged scene, or a list-only change, leaves the signature alone");
}

// ---- stage 6a, Task 4: the chart reports a change when its history (count, any sample) or the band changes; a band-ink
// block when the band changes ----
static v2theme::Theme DC;
static void chart_block_signs_scene() {
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    static int8_t hist[ui::HIST_N];
    for (int i = 0; i < ui::HIST_N; ++i) hist[i] = (int8_t)(-90 + i);
    detr::DetailScene sc = detfix::demo(pal::TH_UMBRAVOX, true, 5000);
    sc.hist = hist; sc.histN = 12; sc.band = ui::BAND_24;
    v2run::Runner r;
    r.begin(&DC, &builtin);
    r.go(DC.screenFor(v2theme::C_DETAIL));
    v2data::Ctx d{&chrome, {}, nullptr};
    d.sc.detail = &sc;
    uint32_t now = 10000;
    auto step = [&] { now += 20; r.present(d, now, false, -1, -1, false, esc, 0); };
    step();
    const v2theme::Screen& scr = DC.screens[r.screen()];
    int cb = -1, tb = -1;
    for (int i = 0; i < scr.n; ++i) {
        if (DC.blocks[scr.first + i].type == v2theme::B_CHART) cb = i;
        if (DC.blocks[scr.first + i].type == v2theme::B_TEXT) tb = i;
    }
    auto sig = [&](int i) { return r.state(i).sig; };
    const uint32_t c0 = sig(cb), t0 = sig(tb);
    step();
    const bool same = cb >= 0 && tb >= 0 && sig(cb) == c0 && sig(tb) == t0;
    auto changes = [&](const char* what, bool text, auto&& edit) {
        const uint32_t bc = sig(cb), bt = sig(tb);
        edit(); step();
        expect(sig(cb) != bc && (!text || sig(tb) != bt), (std::string("chart_block_signs_scene: ") + what + " changes the chart's signature" + (text ? " and the band-ink block's" : "")).c_str());
    };
    changes("histN", false, [&] { sc.histN = 13; });
    changes("the last sample", false, [&] { hist[12] = (int8_t)(hist[12] + 5); });
    changes("an earlier sample (the window shifts at the cap)", false, [&] { hist[3] = (int8_t)(hist[3] - 4); });
    changes("the band", true, [&] { sc.band = ui::BAND_5; });
    changes("no history", false, [&] { sc.histN = 0; sc.hist = nullptr; });
    const uint32_t b4 = sig(cb), t4 = sig(tb);
    sc.now += 5000; sc.rssi -= 3; step();
    expect(same && sig(cb) == b4 && sig(tb) == t4, "chart_block_signs_scene: an unchanged history and band leave both signatures alone");
}

// ---- stage 6a, Task 5: Menu's tiles and Detail's actions (plan Names, Review Focus 1, 2, 5) ----
static std::string rectJson(const uieng::Rect& r) {
    return "[" + std::to_string(r.x) + "," + std::to_string(r.y) + "," + std::to_string(r.w) + "," + std::to_string(r.h) + "]";
}
static std::string tapBlock(const uieng::Rect& r, const char* label, const char* tap, const char* when = nullptr) {
    return std::string("{\"type\":\"button\",\"rect\":") + rectJson(r) + ",\"label\":\"" + label + "\",\"on_tap\":\"" + tap + "\"" +
           (when ? std::string(",\"when\":\"") + when + "\"" : "") + "}";
}
// The built-in files with an engine Menu: the six tiles at v1's cells (go:echoes ... go:aspect, v1's menuHits order) and the
// built-in THEMES button and bars.
static v2theme::Theme EM;
static const char* const kMenuTiles[] = {"echoes", "mesh", "omens", "files", "attune", "aspect"};
static bool makeEngineMenu() {
    Files f;
    const v2theme::Source b = v2builtin::source();
    std::vector<char> buf(v2lim::MAX_SCREEN_FILE);
    const char* ids[] = {"scan", "domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "detail", "files", "themes"};
    auto get = [&](const std::string& path) { const long n = b.read(b.ctx, path.c_str(), buf.data(), buf.size()); return std::string(buf.data(), n > 0 ? (size_t)n : 0); };
    f["theme.json"] = get("theme.json");
    f["sets/bars.json"] = get("sets/bars.json");
    for (const char* id : ids) f[std::string("screens/") + id + ".json"] = get(std::string("screens/") + id + ".json");
    const uieng::MenuLayout m = uieng::menu(W, H);
    std::string blocks = "{\"include\":\"bars\"},{\"type\":\"button\",\"rect\":[44,0,164,44],\"label\":\"THEMES\",\"on_tap\":\"go:themes\"}";
    for (int i = 0; i < 6; ++i) blocks += "," + tapBlock(m.cells[i], kMenuTiles[i], (std::string("go:") + kMenuTiles[i]).c_str());
    f["screens/menu.json"] = "{\"engine\":\"menu\",\"blocks\":[" + blocks + "]}";
    char why[96] = "";
    const bool ok = v2theme::load(v2theme::Source{&readMem, &f}, EM, buf.data(), buf.size(), why, sizeof why);
    if (!ok) printf("    engine menu theme: %s\n", why);
    return ok;
}
static int blockByTap(const v2theme::Theme& t, int screen, uint8_t kind, uint8_t arg) {
    const v2theme::Screen& sc = t.screens[screen];
    for (int i = 0; i < sc.n; ++i) if (t.blocks[sc.first + i].tap.kind == kind && t.blocks[sc.first + i].tap.arg == arg) return i;
    return -1;
}

// Each tile tap is v1's menuHits Nav for its cell (action and payload), and moves the runner to that screen; the router follows
// it there. THEMES still lands on the block-only Themes screen (no v1 hit).
static void menu_tiles_navigate() {
    const uieng::HitList v1 = uieng::menuHits(W, H);
    const int menu = EM.screenFor(v2theme::C_MENU);
    scanr::ChromeState c;
    bool all = menu >= 0 && EM.screens[menu].engine == v2theme::C_MENU && EM.wraps(menu) == v2theme::C_MENU;
    for (int i = 0; i < 6; ++i) {
        v2run::Runner r; r.begin(&EM, &builtin);
        uinav::Router router;
        router.dispatch(*slot(uieng::scanHits(W, H, uieng::HitCtx{}), "nav-menu"));
        r.follow(router.screen());
        const int to = idx(EM, kMenuTiles[i]);
        const uieng::Hit& want = v1.items[v1.count - 6 + i];   // menuHits: the chrome, then the six cells in order
        int b = -1;                                            // the tile at v1's cell (the bars' NODES tab is go:mesh too)
        for (int k = 0; k < EM.screens[menu].n; ++k) {
            const v2theme::Block& q = EM.blocks[EM.screens[menu].first + k];
            if (q.tap.kind == v2nav::ACT_GO && q.tap.arg == to && q.r.x == want.rect.x && q.r.y == want.rect.y && q.r.w == want.rect.w && q.r.h == want.rect.h) b = k;
        }
        uieng::Hit o{};
        const bool hit = r.screen() == menu && b >= 0 && r.tap(b, cx(c), o);
        const bool same = hit && o.action == want.action && o.payload == want.payload;
        if (hit) router.dispatch(o);
        const bool there = r.screen() == to && (int)router.screen() == EM.wraps(to) && !r.follow(router.screen());
        expect(same && there, (std::string("menu_tiles_navigate: the ") + kMenuTiles[i] + " tile is v1's " + want.slot + " Nav and lands on " + kMenuTiles[i]).c_str());
        all &= same && there;
    }
    v2run::Runner r; r.begin(&EM, &builtin);
    r.go(menu);
    uieng::Hit o{};
    const bool hit = r.tap(blockAt(r, "THEMES"), cx(c), o);
    expect(!hit && r.screen() == idx(EM, "themes") && !r.engine(), "menu_tiles_navigate: THEMES still lands on themes (no v1 hit)");
    expect(all, "menu_tiles_navigate: an engine menu");
}

// An engine Detail drawn as v1 lays it out (uieng::detail, detailClients at 480x320): BACK (no when), MORE and the header while
// the device is shown, the chart on pages 0-1 (a group hides it on page 2; it draws nothing while gone), GONE, and on the clients page prev/next and the range.
static v2theme::Theme ED, EDW;
static bool makeEngineDetail() {
    const uieng::DetailLayout L = uieng::detail(W, H);
    const uieng::ClientLayout C = uieng::detailClients(W, H);
    const std::string blocks =
        tapBlock(L.back, "BACK", "back") + "," +
        tapBlock(L.more, "MORE", "detail:more", "!detail.gone") + "," +
        "{\"type\":\"value\",\"rect\":[" + std::to_string(L.header.x) + "," + std::to_string(L.header.y) + "," + std::to_string(L.header.w) +
            ",22],\"source\":\"detail.name\",\"when\":\"!detail.gone\"}," +
        "{\"type\":\"value\",\"rect\":[" + std::to_string(L.stats.x) + "," + std::to_string(L.stats.y) + ",120,20],\"source\":\"detail.page\",\"when\":\"!detail.gone\"}," +
        "{\"type\":\"group\",\"rect\":" + rectJson(L.spark) + ",\"when\":\"!detail.page2\",\"blocks\":[{\"type\":\"chart\",\"rect\":[0,0," +
            std::to_string(L.spark.w) + "," + std::to_string(L.spark.h) + "]}]}," +
        "{\"type\":\"text\",\"rect\":[" + std::to_string(L.stats.x) + "," + std::to_string(L.stats.y + 30) + ",200,20],\"text\":\"GONE\",\"when\":\"detail.gone\"}," +
        tapBlock(C.prev, "<", "client:prev", "detail.clients.prev") + "," +
        tapBlock(C.next, ">", "client:next", "detail.clients.next") + "," +
        "{\"type\":\"value\",\"rect\":[" + std::to_string(C.page.x) + "," + std::to_string(C.page.y) + "," + std::to_string(C.page.w) +
            ",20],\"source\":\"detail.clients.range\",\"when\":\"detail.page2\"}";
    // The same taps with no when: the runner itself refuses what v1 would not offer.
    const std::string bare = tapBlock(L.back, "BACK", "back") + "," + tapBlock(L.more, "MORE", "detail:more") + "," +
                             tapBlock(C.prev, "<", "client:prev") + "," + tapBlock(C.next, ">", "client:next");
    char why[96] = "";
    if (!v2lfix::loadEngines(ED, {{"detail", blocks}}, why)) { printf("    engine detail theme: %s\n", why); return false; }
    if (!v2lfix::loadEngines(EDW, {{"detail", bare}}, why)) { printf("    bare engine detail theme: %s\n", why); return false; }
    return true;
}

// The device side of an engine Detail, as today: nav.detailPage / nav.clientOffset (ui/nav.h), the scene built from them
// (device/main.cpp: on page 2 cap::fillClients through the real client table, device/clients.h, and the clamped offset written
// back), and the hits applied as engine_adapter.cpp does (DetailPage cycles 3 pages, BLE 2; ClientPage steps by detailClients'
// nRows through uiproj::pageOffset; Back through the router).
static const uint8_t kAp[6] = {0x10, 2, 3, 4, 5, 6};   // the AP's BSSID in the client table
struct DetH {
    const v2theme::Theme& t;
    v2run::Runner r;
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    uint32_t now = 10000;
    detr::DetailScene sc{};
    int page = 0, clientOffset = 0;
    bool ble = false, gone = false;
    uint32_t tnow = 6000;                       // the client table's clock
    std::unique_ptr<clients::Table> table{new clients::Table()};
    char lines[ui::CLIENT_ROWS][3][24]{};
    explicit DetH(const v2theme::Theme& th) : t(th) { r.begin(&t, &builtin); r.follow(Screen::Detail); }
    void observe(int i, uint32_t at) {          // client i of the AP heard at `at`
        clients::Event e{};
        memcpy(e.ap, kAp, 6);
        const uint8_t sta[6] = {0x22, 0, 0, 0, 0, (uint8_t)(i + 1)};
        memcpy(e.sta, sta, 6);
        e.at = at; e.channel = 6; e.evidence = clients::DATA;
        table->observe(e);
    }
    void snapshot() {
        sc = v2mdx::detail(gone ? v2mdx::DT_GONE : ble ? v2mdx::DT_BLE_P0 : v2mdx::DT_WIFI_P0);
        sc.page = (uint8_t)page;
        if (page == 2 && !gone && !ble) {           // cap::fillClients(s, nav.clientOffset, nRows, millis())
            ui::ClientList& out = sc.clients;
            out = ui::ClientList{};
            out.available = true;
            const int limit = std::max(1, std::min(uieng::detailClients(W, H).nRows, ui::CLIENT_ROWS));
            clients::Record rows[ui::CLIENT_ROWS];
            int offset = clientOffset;
            out.total = (uint16_t)table->page(kAp, tnow, offset, limit, rows);
            out.offset = (uint16_t)offset;
            out.count = (uint8_t)std::min(limit, int(out.total) - offset);
            clientOffset = out.offset;              // nav.clientOffset = s.clients.offset
            for (int i = 0; i < ui::CLIENT_ROWS; ++i)
                for (int j = 0; j < 3; ++j) {
                    snprintf(lines[i][j], sizeof lines[i][j], i < out.count ? "CLIENT %u LINE %d" : "", unsigned(offset + i + 1), j);
                    sc.clientLines[i][j] = lines[i][j];
                }
        }
    }
    v2data::Ctx ctx() { v2data::Ctx d{&chrome, {}, nullptr}; d.sc.detail = &sc; return d; }
    void present() { snapshot(); now += 20; r.present(ctx(), now, false, -1, -1, false, esc, 0); }
    // A press on block b through the hit list, as the device does: false when it is not listed (hidden) or the runner refuses it.
    bool press(int b, uieng::Hit& out) {
        uieng::HitList h; r.hits(h, false);
        for (int i = 0; i < h.count; ++i)
            if (!strcmp(h.items[i].slot, "v2") && (h.items[i].payload & 0xFF) == b) return r.tapHit(h.items[i].payload, ctx(), out);
        return false;
    }
    bool listed(int b) {
        uieng::HitList h; r.hits(h, false);
        for (int i = 0; i < h.count; ++i) if (!strcmp(h.items[i].slot, "v2") && (h.items[i].payload & 0xFF) == b) return true;
        return false;
    }
    void apply(const uieng::Hit& o) {
        if (o.action == uieng::Action::DetailPage) page = (page + 1) % (sc.band == ui::BAND_BLE ? 2 : 3);
        if (o.action == uieng::Action::ClientPage) {   // uiproj::pageOffset(s.clients.total, s.clients.offset +- per, per)
            const int per = uieng::detailClients(W, H).nRows, total = sc.clients.total;
            const int want = sc.clients.offset + (o.payload < 0 ? -per : per);
            clientOffset = uiproj::pageOffset(total, want, per);
        }
    }
    int block(uint8_t kind, uint8_t arg) const { return blockByTap(t, r.screen(), kind, arg); }
    int value(v2data::Src s) const {
        const v2theme::Screen& q = t.screens[r.screen()];
        for (int i = 0; i < q.n; ++i) if (t.blocks[q.first + i].type == v2theme::B_VALUE && t.blocks[q.first + i].source == s) return i;
        return -1;
    }
    bool mode(v2data::Mode m) { return v2draw::modeBits(ctx()) >> m & 1u; }
};

static bool sameHit(const uieng::Hit& a, const uieng::HitList& v1, const char* slotName) {
    const uieng::Hit* w = slot(v1, slotName);
    return w && !strcmp(a.slot, w->slot) && a.action == w->action && a.payload == w->payload;
}

// MORE is v1's detail-page hit and cycles the pages as v1 (Wi-Fi 3, BLE 2); client prev/next are v1's client-prev / client-next
// and page by detailClients' nRows, stopping at the ends; on the bare theme (no when) the runner refuses paging off the clients
// page, and on a BLE device, as v1 adds those taps only there.
static void detail_actions() {
    const uieng::HitList v1 = uieng::detailHits(W, H, true);
    {   DetH h(ED);
        for (int i = 0; i < 5; ++i) h.observe(i, 1000 + 1000 * (uint32_t)i);
        h.present();
        const int more = h.block(v2nav::ACT_DETAIL, 0), pg = h.value(v2data::S_DETAIL_PAGE);
        std::string seen;
        bool hits = h.r.screen() == ED.screenFor(v2theme::C_DETAIL);
        for (int i = 0; i < 6; ++i) {
            seen += std::string(i ? " " : "") + h.r.state(pg).text;
            uieng::Hit o{};
            const bool ok = h.press(more, o);
            hits &= ok && sameHit(o, v1, "detail-page");
            if (ok) h.apply(o);
            h.present();
        }
        expect(hits && seen == "1/3 2/3 3/3 1/3 2/3 3/3", ("detail_actions: MORE is v1's detail-page and cycles Wi-Fi's 3 pages (" + seen + ")").c_str());
        // Clients: 5 observed, 2 a page. On page 2 now (6 MOREs from page 0 = page 0; two more).
        for (int i = 0; i < 2; ++i) { uieng::Hit o{}; if (h.press(more, o)) h.apply(o); h.present(); }
        const int prev = h.block(v2nav::ACT_DETAIL, 1), next = h.block(v2nav::ACT_DETAIL, 2), range = h.value(v2data::S_DETAIL_CRANGE);
        std::string walk = h.r.state(range).text;
        bool ok = h.page == 2 && h.mode(v2data::M_DETAIL_PAGE2) && h.listed(prev) && h.listed(next);
        const char* steps = "nnnpppp";
        for (const char* s = steps; *s; ++s) {
            uieng::Hit o{};
            const bool tap = h.press(*s == 'n' ? next : prev, o);
            ok &= tap && sameHit(o, v1, *s == 'n' ? "client-next" : "client-prev");
            if (tap) h.apply(o);
            h.present();
            walk += std::string(" ") + *s + " " + h.r.state(range).text;
        }
        expect(ok && walk == "1-2 / 5 OBSERVED n 3-4 / 5 OBSERVED n 5-5 / 5 OBSERVED n 5-5 / 5 OBSERVED p 3-4 / 5 OBSERVED p 1-2 / 5 OBSERVED "
                             "p 1-2 / 5 OBSERVED p 1-2 / 5 OBSERVED",
               ("detail_actions: client prev/next are v1's hits, page by 2 and stop at the ends (" + walk + ")").c_str());
    }
    {   DetH h(ED);
        h.ble = true;
        h.present();
        const int more = h.block(v2nav::ACT_DETAIL, 0), pg = h.value(v2data::S_DETAIL_PAGE);
        std::string seen;
        for (int i = 0; i < 4; ++i) {
            seen += std::string(i ? " " : "") + h.r.state(pg).text;
            uieng::Hit o{};
            if (h.press(more, o)) h.apply(o);
            h.present();
        }
        expect(seen == "1/2 2/2 1/2 2/2", ("detail_actions: a BLE device cycles 2 pages (" + seen + ")").c_str());
    }
    {   DetH h(EDW);
        for (int i = 0; i < 5; ++i) h.observe(i, 1000 + 1000 * (uint32_t)i);
        h.present();
        const int more = h.block(v2nav::ACT_DETAIL, 0), prev = h.block(v2nav::ACT_DETAIL, 1), next = h.block(v2nav::ACT_DETAIL, 2);
        bool ok = true;
        for (int p = 0; p < 2; ++p) {   // pages 0 and 1: the arrows are listed (no when) but do nothing
            uieng::Hit o{};
            ok &= h.listed(next) && !h.press(next, o) && !h.press(prev, o);
            if (h.press(more, o)) h.apply(o);
            h.present();
        }
        uieng::Hit o{};
        ok &= h.page == 2 && h.press(next, o) && o.action == uieng::Action::ClientPage && o.payload == 1;
        expect(ok, "detail_actions: client:prev/next do nothing off the clients page (v1 adds them on page 2 only)");
        DetH b(EDW);
        b.ble = true; b.page = 1;
        b.present();
        expect(!b.press(b.block(v2nav::ACT_DETAIL, 2), o) && !b.press(b.block(v2nav::ACT_DETAIL, 1), o),
               "detail_actions: and on a BLE device (no clients page)");
    }
}

// Review Focus 1: the device goes away while Detail shows. detail.gone turns on; only BACK stays in the hit list; a tap where
// MORE was (its old hit, or MORE with no when) does nothing; the frame equals a fresh compose of GONE (no stale header or chart).
static std::vector<uint16_t> fullFrame(v2run::Runner& r, const v2data::Ctx& d) {
    std::vector<uint16_t> fb((size_t)W * H, 0), buf((size_t)W * 16);
    for (int y = 0; y < H; y += 16) { scanr::S s(buf.data(), W, y, 16); r.compose(s, d); memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
    return fb;
}
static void detail_goes_gone() {
    DetH h(ED);
    struct Feed { DetH& h; int left; bool present(v2run::Runner&) { if (!left) return false; --left; h.present(); return true; } v2data::Ctx ctx() { return h.ctx(); } };
    v2loop::Mirror m;
    Feed f{h, 1};
    v2loop::run(h.r, f, 60, 4, &m);
    const int back = h.block(v2nav::ACT_BACK, 0), more = h.block(v2nav::ACT_DETAIL, 0);
    uieng::HitList before; h.r.hits(before, false);
    int morePayload = -1;
    for (int i = 0; i < before.count; ++i) if ((before.items[i].payload & 0xFF) == more) morePayload = before.items[i].payload;
    const bool shown = m.valid && before.count == 2 && morePayload >= 0 && !h.mode(v2data::M_DETAIL_GONE);
    h.gone = true;                                   // it ages out
    f.left = 1;
    v2loop::run(h.r, f, 60, 4, &m);
    uieng::HitList after; h.r.hits(after, false);
    uieng::Hit o{};
    const bool onlyBack = after.count == 1 && (after.items[0].payload & 0xFF) == back && h.mode(v2data::M_DETAIL_GONE);
    const bool stale = !h.r.tapHit(morePayload, h.ctx(), o) && !h.r.tap(more, h.ctx(), o);
    v2run::Runner fresh; fresh.begin(&ED, &builtin); fresh.follow(Screen::Detail);
    v2esc::Detector esc;
    fresh.present(h.ctx(), 20000, false, -1, -1, false, esc, 0);
    const bool pixels = m.px == fullFrame(fresh, h.ctx()) && m.px != std::vector<uint16_t>(m.px.size(), m.px[0]);
    expect(shown && onlyBack, "detail_goes_gone: detail.gone on, only BACK left in the hit list");
    expect(stale, "detail_goes_gone: MORE's old hit and a tap where MORE was do nothing");
    expect(pixels, "detail_goes_gone: the frame equals a fresh GONE compose (no stale header or chart pixels)");
    uieng::Hit b{};
    expect(h.press(back, b) && b.action == uieng::Action::Back, "detail_goes_gone: BACK still answers (v1 Back)");
    DetH w(EDW);
    w.page = 2; w.gone = true;
    w.present();
    expect(!w.press(w.block(v2nav::ACT_DETAIL, 0), o) && !w.press(w.block(v2nav::ACT_DETAIL, 1), o) && !w.press(w.block(v2nav::ACT_DETAIL, 2), o),
           "detail_goes_gone: with no when, MORE and the arrows do nothing on a gone device");
}

// Review Focus 2: the client list shrinks under its offset on page 2 (clients age out between presents). The offset clamps as
// v1's (device/clients.h Table::page, written back to nav.clientOffset), prev/next follow, and the range line is v1's text.
static void clients_shrink_under_offset() {
    DetH h(ED);
    for (int i = 0; i < 5; ++i) h.observe(i, 1000 + 1000 * (uint32_t)i);
    h.page = 2; h.clientOffset = 4;
    h.present();
    const int prev = h.block(v2nav::ACT_DETAIL, 1), next = h.block(v2nav::ACT_DETAIL, 2), range = h.value(v2data::S_DETAIL_CRANGE);
    const std::string last = h.r.state(range).text;
    h.tnow = clients::RETAIN_MS + 2500;              // the two oldest age out: 3 left, offset 4 is past the end
    h.present();
    detr::DetailText v1t; detr::detailText(h.sc, v1t);
    const std::string shrunk = h.r.state(range).text;
    bool ok = last == "5-5 / 5 OBSERVED" && h.clientOffset == 2 && h.sc.clients.count == 1 && shrunk == "3-3 / 3 OBSERVED" && shrunk == v1t.cRange &&
              h.mode(v2data::M_DETAIL_C_PREV) && h.mode(v2data::M_DETAIL_C_NEXT) && h.mode(v2data::M_DETAIL_CLIENT0) && !h.mode(v2data::M_DETAIL_CLIENT1) &&
              h.listed(prev) && h.listed(next);
    expect(ok, ("clients_shrink_under_offset: the offset clamps 4 -> 2 as v1, one card, range " + shrunk).c_str());
    uieng::Hit o{};
    bool n = h.press(next, o); if (n) h.apply(o); h.present();
    const std::string atEnd = h.r.state(range).text;
    bool p = h.press(prev, o); if (p) h.apply(o); h.present();
    const std::string back = h.r.state(range).text;
    expect(n && p && atEnd == "3-3 / 3 OBSERVED" && back == "1-2 / 3 OBSERVED" && h.mode(v2data::M_DETAIL_CLIENT1),
           ("clients_shrink_under_offset: next stays at the end, prev pages back (" + atEnd + ", " + back + ")").c_str());
    h.clientOffset = 2; h.present();
    h.tnow = clients::RETAIN_MS + 9000;              // all of them age out
    h.present();
    detr::DetailText none; detr::detailText(h.sc, none);
    expect(h.clientOffset == 0 && h.sc.clients.total == 0 && h.mode(v2data::M_DETAIL_C_NONE) && !h.mode(v2data::M_DETAIL_CLIENT0) &&
           !strcmp(h.r.state(range).text, none.cRange) && !strcmp(none.cRange, "0-0 / 0 OBSERVED"),
           ("clients_shrink_under_offset: all aged out: offset 0, NONE OBSERVED, range " + std::string(h.r.state(range).text)).c_str());
}

// Review Focus 5: BACK from an engine Detail opened from Domain, a Scan threat and a Codex row is v1's Back: the router returns to
// the origin with its scope, scroll and range as before, and the runner follows it there; BACK never pops the v2 history itself.
static void detail_back_origins() {
    using A = uieng::Action;
    struct Origin { const char* name; Screen s; A open; };
    const Origin os[] = {{"domain", Screen::Domain, A::OpenDeviceDetail}, {"scan threat", Screen::Scan, A::OpenThreatDetail},
                         {"codex row", Screen::Codex, A::OpenDeviceDetail}};
    for (const Origin& og : os) {
        DetH h(ED);
        uinav::Router router;
        const int range0 = router.rangeIdx();
        router.dispatch(uieng::Hit{"filter", {}, A::CodexFilter, 1, nullptr, ""});   // scope: 5 GHz
        router.setCodexScroll(6);
        router.dispatch(uieng::Hit{"range", {}, A::RangeStep, 1, nullptr, ""});
        router.dispatch(uieng::Hit{"range", {}, A::RangeStep, 1, nullptr, ""});
        if (og.s != Screen::Codex) router.dispatch(uieng::Hit{"nav", {}, A::Nav, (int)og.s, nullptr, ""});
        h.r.follow(router.screen());
        const int origin = h.r.screen();
        const int scope = router.codexScope(), scroll = router.codexScroll(), rangeIdx = router.rangeIdx();
        router.dispatch(uieng::Hit{"row", {}, og.open, 0, "w:aabbccddeeff", ""});
        h.r.follow(router.screen());
        const int detail = h.r.screen();
        h.present();
        uieng::Hit o{};
        const bool tapped = h.press(h.block(v2nav::ACT_BACK, 0), o);
        const bool stays = h.r.screen() == detail && detail == ED.screenFor(v2theme::C_DETAIL);   // the runner waits for the router
        if (tapped) router.dispatch(o);
        h.r.follow(router.screen());
        expect(tapped && o.action == A::Back && stays && router.screen() == og.s && h.r.screen() == origin && ED.wraps(origin) == (int)og.s &&
                   router.codexScope() == scope && scope == 1 && router.codexScroll() == scroll && scroll == 6 && router.rangeIdx() == rangeIdx && rangeIdx != range0,
               (std::string("detail_back_origins: from ") + og.name + ": v1 Back, back to " + og.name + " with scope, scroll and range kept").c_str());
    }
}

// ---- stage 6b, Task 2: a palette change repaints a screen whose blocks all stay unchanged (plan decision 1) ----
static void palette_change_repaints() {
    struct Case { const char* name; const v2theme::Theme* th; v2theme::ScreenKind c; };
    const Case cases[] = {{"Menu", &EM, v2theme::C_MENU}, {"Domain", &DM, v2theme::C_DOMAIN}};
    for (const Case& k : cases) {
        pal::setTheme(0);
        scanr::ChromeState chrome; chrome.theme = 0;
        v2esc::Detector esc;
        menr::MenuScene ms = menfix::demo(0, false, 5000);
        domr::DomainScene ds = domfix::demo(0, true);
        v2run::Runner r; r.begin(k.th, &builtin);
        r.go(k.th->screenFor(k.c));
        auto ctx = [&] { v2data::Ctx d{&chrome, {}, nullptr}; if (k.c == v2theme::C_MENU) d.sc.menu = &ms; else d.sc.domain = &ds; return d; };
        std::vector<uint16_t> inc((size_t)W * H, 0), buf((size_t)W * 16);
        auto drain = [&](std::vector<bool>* rows) {
            while (r.pending()) {
                const auto sl = r.nextSlice(4);
                for (int sy = sl.y0; sy < sl.y1; sy += 16) {
                    const int sh = sy + 16 > sl.y1 ? sl.y1 - sy : 16;
                    scanr::S s(buf.data(), W, sy, sh);
                    r.compose(s, ctx());
                    memcpy(inc.data() + (size_t)sy * W, buf.data(), (size_t)W * sh * 2);
                    if (rows) for (int y = sy; y < sy + sh; ++y) (*rows)[y] = true;
                }
            }
        };
        uint32_t now = 10000;
        r.present(ctx(), now, false, -1, -1, false, esc, 0); drain(nullptr);
        r.present(ctx(), now += 20, false, -1, -1, false, esc, 0);
        expect(!r.pending(), (std::string("palette_change_repaints: ") + k.name + ": settled, nothing pending").c_str());
        pal::setTheme(1); chrome.theme = 1;
        ms = menfix::demo(1, false, 5000); ds = domfix::demo(1, true);
        r.present(ctx(), now += 20, false, -1, -1, false, esc, 0);
        std::vector<bool> rows(H, false);
        drain(&rows);
        bool all = true; for (int y = 0; y < H; ++y) all &= rows[y];
        std::vector<uint16_t> full((size_t)W * H, 0);
        for (int y = 0; y < H; y += 16) { scanr::S s(buf.data(), W, y, 16); r.compose(s, ctx()); memcpy(full.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
        expect(all, (std::string("palette_change_repaints: ") + k.name + ": every row 0..319 is marked").c_str());
        expect(inc == full, (std::string("palette_change_repaints: ") + k.name + ": the repaint equals a full compose in palette 1").c_str());
    }
    pal::setTheme(pal::TH_UMBRAVOX);
}

// The palette repaint through the device's idle gate (task 2 review, Minor 1): with setIdlePeriod(20) a present 1 ms after a
// settled one is skipped, unless the palette id changed; then every row is marked.
static void palette_change_repaints_idle() {
    pal::setTheme(0);
    scanr::ChromeState chrome; chrome.theme = 0;
    v2esc::Detector esc;
    menr::MenuScene ms = menfix::demo(0, false, 5000);
    v2run::Runner r; r.begin(&EM, &builtin);
    r.setIdlePeriod(20);
    r.go(EM.screenFor(v2theme::C_MENU));
    auto ctx = [&] { v2data::Ctx d{&chrome, {}, nullptr}; d.sc.menu = &ms; return d; };
    std::vector<uint16_t> buf((size_t)W * 16);
    auto drain = [&] { while (r.pending()) { const auto sl = r.nextSlice(4); for (int sy = sl.y0; sy < sl.y1; sy += 16) { scanr::S s(buf.data(), W, sy, 16); r.compose(s, ctx()); } } };
    uint32_t now = 10000;
    r.present(ctx(), now, false, -1, -1, false, esc, 0); drain();
    r.present(ctx(), now += 40, false, -1, -1, false, esc, 0); drain();
    r.present(ctx(), now + 1, false, -1, -1, false, esc, 0);
    const bool quiet = !r.pending();
    pal::setTheme(1); chrome.theme = 1; ms = menfix::demo(1, false, 5000);
    r.present(ctx(), now + 1, false, -1, -1, false, esc, 0);
    bool all = r.pending();
    std::vector<bool> rows(H, false);
    while (r.pending()) { const auto sl = r.nextSlice(4); for (int y = sl.y0; y < sl.y1; ++y) rows[y] = true; for (int sy = sl.y0; sy < sl.y1; sy += 16) { scanr::S s(buf.data(), W, sy, 16); r.compose(s, ctx()); } }
    for (int y = 0; y < H; ++y) all = all && rows[y];
    expect(quiet && all, "palette_change_repaints_idle: idle period 20: a present 1 ms later is skipped, but a palette change 1 ms later repaints every row");
    pal::setTheme(pal::TH_UMBRAVOX);
}

// ---- stage 6b Task 5: Attune's actions and the tab look ----
// Engine Attune themes with v1's tab, card and editor rects (settingsctl::tabRect, layout): AW with the built-in's whens
// (tabs under attune.cards, card k under attune.card<k>.live, the editor's four under attune.editor), AB bare (no when: the
// runner itself refuses what v1 would not list).
static v2theme::Theme AW, AB;
static bool makeEngineAttune() {
    const displayctl::Layout l = settingsctl::layout(W, H);
    static const char* const kTabs[] = {"SCANNING", "RECORDING", "ALERTS", "BRIDGE", "NODES"};
    std::string withWhen, bare;
    auto add = [&](const uieng::Rect& r, const char* label, const std::string& tap, const std::string& when) {
        if (!bare.empty()) { withWhen += ","; bare += ","; }
        withWhen += tapBlock(r, label, tap.c_str(), when.c_str());
        bare += tapBlock(r, label, tap.c_str());
    };
    for (int i = 0; i < settingsctl::TABS; ++i) add(settingsctl::tabRect(W, i), kTabs[i], "settings:tab=" + std::to_string(i), "attune.cards");
    for (int k = 0; k < 4; ++k) add(l.cards[k], "CARD", "settings:card=" + std::to_string(k), "attune.card" + std::to_string(k) + ".live");
    add(l.minus, "-", "settings:minus", "attune.editor");
    add(l.plus, "+", "settings:plus", "attune.editor");
    add(l.reset, "DEFAULT", "settings:default", "attune.editor");
    add(l.done, "DONE", "settings:done", "attune.editor");
    char why[96] = "";
    if (!v2lfix::loadEngines(AW, {{"attune", withWhen}}, why)) { printf("    engine attune theme: %s\n", why); return false; }
    if (!v2lfix::loadEngines(AB, {{"attune", bare}}, why)) { printf("    bare attune theme: %s\n", why); return false; }
    return true;
}
struct AtH {
    const v2theme::Theme& t;
    v2run::Runner r;
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    uint32_t now = 10000;
    atnr::AttuneScene sc;
    bool scene = true;
    AtH(const v2theme::Theme& th, const settingsctl::Data& d) : t(th), sc(v2sf::scene(d)) { r.begin(&t, &builtin); r.go(t.screenFor(v2theme::C_ATTUNE)); }
    v2data::Ctx ctx() { v2data::Ctx d{&chrome, {}, nullptr}; if (scene) d.sc.attune = &sc; return d; }
    void present() { now += 20; r.present(ctx(), now, false, -1, -1, false, esc, 0); }
    int block(int arg) const { return blockByTap(t, r.screen(), v2nav::ACT_SETTINGS, (uint8_t)arg); }
    int listedPayload(int b) {   // the "v2" payload of block b in the hit list, -1 when it is not listed
        uieng::HitList h; r.hits(h, false);
        for (int i = 0; i < h.count; ++i) if (!strcmp(h.items[i].slot, "v2") && (h.items[i].payload & 0xFF) == b) return h.items[i].payload;
        return -1;
    }
    bool press(int b, uieng::Hit& out) { const int p = listedPayload(b); return p >= 0 && r.tapHit(p, ctx(), out); }
    // Every settings:* block pressed through the hit list: what each one emits.
    std::vector<uieng::Hit> emitted() {
        std::vector<uieng::Hit> v;
        for (int a = 0; a < v2nav::kNSettingsActs; ++a) { uieng::Hit o{}; if (press(block(a), o)) v.push_back(o); }
        return v;
    }
};
static std::string hitKey(const uieng::Hit& h) {
    return std::string(h.slot ? h.slot : "?") + " a" + std::to_string((int)h.action) + " p" + std::to_string(h.payload) + " " + rectJson(h.rect);
}
// v1's Attune hits for the view, minus the chrome's (the engine screen's bars carry those).
static std::vector<std::string> v1AttuneKeys(const settingsctl::State& v) {
    uieng::HitList chrome; uieng::addChromeHits(chrome, W, H);
    const uieng::HitList all = settingsctl::hits(W, H, v);
    std::vector<std::string> out;
    for (int i = chrome.count; i < all.count; ++i) out.push_back(hitKey(all.items[i]));
    std::sort(out.begin(), out.end());
    return out;
}
static std::vector<std::string> keysOf(const std::vector<uieng::Hit>& v) {
    std::vector<std::string> out;
    for (const auto& h : v) out.push_back(hitKey(h));
    std::sort(out.begin(), out.end());
    return out;
}

// Review focus (taps): every settings:* block in every fixture state emits exactly v1's settingsctl::hits for the view (slot,
// action, payload, rect; none extra, none missing), on the themed screen and on the bare one; NODES is Nav Mesh; PAIRED PHONES
// is 40 on both taps (the arm is the adapter's); no Attune scene: nothing.
static void attune_actions() {
    for (const v2theme::Theme* th : {&AW, &AB}) {
        const char* tn = th == &AW ? "themed" : "bare";
        int bad = 0; std::string first;
        for (const auto& st : v2sf::states()) {
            AtH h(*th, st.d);
            h.present();
            const std::vector<std::string> got = keysOf(h.emitted()), want = v1AttuneKeys(st.d.view);
            if (got != want) {
                if (!bad++) { first = st.name + ": got"; for (auto& k : got) first += " [" + k + "]"; first += " want"; for (auto& k : want) first += " [" + k + "]"; }
            }
        }
        expect(bad == 0, (std::string("attune_actions: ") + tn + ": every state emits v1's hits exactly (" + std::to_string(bad) + " bad; " + first + ")").c_str());
    }
    {   AtH h(AW, v2sf::base(4));
        h.present();
        uieng::Hit o{};
        expect(h.press(h.block(5 + 2), o) && o.action == uieng::Action::Nav && o.payload == (int)uieng::ScreenId::Mesh && !strcmp(o.slot, "setting-card2"),
               "attune_actions: NODES (tab 4, slot 2) is Nav Mesh");
    }
    {   AtH h(AW, v2sf::base(3));
        h.present();
        uieng::Hit a{}, b{};
        const bool one = h.press(h.block(5 + 3), a);
        h.sc.control.forgetArmed = true;   // the adapter arms its ForgetArm on the first 40
        h.present();
        const bool two = h.press(h.block(5 + 3), b);
        expect(one && two && a.action == uieng::Action::SettingsControl && a.payload == settingsctl::FORGET_PHONES &&
               b.action == uieng::Action::SettingsControl && b.payload == settingsctl::FORGET_PHONES,
               "attune_actions: PAIRED PHONES (tab 3, slot 3) is SettingsControl 40 on both taps");
    }
    {   AtH h(AB, v2sf::base(0));
        h.scene = false;
        h.present();
        expect(h.emitted().empty(), "attune_actions: no Attune scene: no settings:* block emits");
        h.scene = true;
        h.sc.control = v2sf::base(0, 3);
        h.present();
        h.scene = false;
        expect(h.emitted().empty(), "attune_actions: no Attune scene (editor buttons too): nothing");
    }
}

// Exactly the scene's (clamped) tab button is selected; no card or editor button is.
static void attune_tab_selected() {
    int bad = 0; std::string first;
    for (const auto& st : v2sf::states()) {
        AtH h(AB, st.d);
        h.present();
        const int tab = std::max(0, std::min(settingsctl::TABS - 1, st.d.view.tab));
        for (int a = 0; a < v2nav::kNSettingsActs; ++a) {
            const bool want = a == tab, got = h.r.state(h.block(a)).selected;
            if (got != want && !bad++) first = st.name + " arg " + std::to_string(a);
        }
    }
    expect(bad == 0, ("attune_tab_selected: exactly the scene's clamped tab is selected (" + std::to_string(bad) + " bad; " + first + ")").c_str());
}

// Review focus 3: tab 7 (out of range) is NODES as v1 clamps: NODES selected, tab 4's cards show and tap (SCAN PROFILE
// opens editor 12, NODES is Nav Mesh, NETWORK has no tap).
static void attune_tab_clamped() {
    AtH h(AW, v2sf::base(7));
    h.present();
    bool sel = h.r.state(h.block(4)).selected;
    for (int i = 0; i < 4; ++i) sel = sel && !h.r.state(h.block(i)).selected;
    const uint64_t m = v2draw::modeBits(h.ctx());
    const bool on = (m >> v2data::M_ATTUNE_C0_ON & 1) && (m >> v2data::M_ATTUNE_C3_ON & 1);
    const bool live = (m >> v2data::M_ATTUNE_C0_LIVE & 1) && (m >> v2data::M_ATTUNE_C2_LIVE & 1) && !(m >> v2data::M_ATTUNE_C3_LIVE & 1);
    uieng::Hit c0{}, c2{}, c3{};
    const bool t0 = h.press(h.block(5), c0), t2 = h.press(h.block(7), c2), t3 = h.press(h.block(8), c3);
    expect(sel && on && live, "attune_tab_clamped: tab 7: NODES is selected and tab 4's cards show (all four on, NETWORK not live)");
    expect(t0 && c0.action == uieng::Action::SettingsControl && c0.payload == 10 + 12 && t2 && c2.action == uieng::Action::Nav &&
           c2.payload == (int)uieng::ScreenId::Mesh && !t3, "attune_tab_clamped: tab 7: SCAN PROFILE opens editor 12, NODES opens Mesh, NETWORK taps nothing");
}

// Review focus 4: a card press taken in the cards view and released after the view flipped to an editor is refused: no
// second editor, no FORGET (40). On the bare theme too (the card is still shown there): the runner refuses it itself.
static void stale_card_tap_after_flip() {
    for (const v2theme::Theme* th : {&AW, &AB}) {
        const char* tn = th == &AW ? "themed" : "bare";
        AtH h(*th, v2sf::base(3));
        h.present();
        const int bridge = h.listedPayload(h.block(5)), phones = h.listedPayload(h.block(8));   // both pressed before the flip
        uieng::Hit o{};
        const bool opened = h.r.tapHit(bridge, h.ctx(), o) && o.action == uieng::Action::SettingsControl && o.payload == 10 + 8;
        if (opened) h.sc.control.view.editor = o.payload - 10;   // the device opens BLE BRIDGE's editor (settingsctl::apply)
        h.present();
        uieng::Hit s{};
        s.payload = -7;
        const bool stale = h.r.tapHit(phones, h.ctx(), s);
        const bool direct = h.r.tap(h.block(8), h.ctx(), s);   // the same card tapped with the current generation
        uieng::Hit again{};
        const bool second = h.r.tap(h.block(6), h.ctx(), again);
        expect(opened && h.sc.control.view.editor == 8 && !stale && !direct && !second && s.payload == -7,
               (std::string("stale_card_tap_after_flip: ") + tn + ": a card pressed in the cards view and released in the editor emits nothing (no 40, no second editor)").c_str());
    }
}

// Stage 6b Task 6: on the built-in Attune (an engine screen), for every fixture state (each tab, each editor id, the clamped
// tabs), the runner's listed body taps resolved through tapHit equal settingsctl::hits' body entries one to one (slot,
// action, payload, rect): every listed body tap is a v2 block and resolves; none on LINK STATUS, NETWORK or an empty slot.
static void attune_taps_match_v1() {
    const int scr = builtin.screenFor(v2theme::C_ATTUNE);
    const bool engine = builtin.screens[scr].engine == v2theme::C_ATTUNE;
    int bad = 0; std::string first;
    for (const auto& st : v2sf::states()) {
        AtH h(builtin, st.d);
        h.present();
        uieng::HitList list; h.r.hits(list, false);
        std::vector<std::string> got;
        for (int i = 0; i < list.count; ++i) {
            const uieng::Hit& it = list.items[i];
            if (it.rect.y < 44 || it.rect.y >= 274) continue;   // the bars' taps (header, footer): checked by stage 2
            uieng::Hit o{};
            if (strcmp(it.slot, "v2")) { got.push_back(std::string("not-v2 ") + it.slot); continue; }
            got.push_back(h.r.tapHit(it.payload, h.ctx(), o) ? hitKey(o) : "unresolved " + rectJson(it.rect));
        }
        std::sort(got.begin(), got.end());
        const std::vector<std::string> want = v1AttuneKeys(st.d.view);
        if (got != want && !bad++) { first = st.name + ": got"; for (auto& k : got) first += " [" + k + "]"; first += " want"; for (auto& k : want) first += " [" + k + "]"; }
    }
    expect(engine && bad == 0, ("attune_taps_match_v1: built-in Attune is an engine screen and every state's body taps equal v1's hits one to one (" +
                                std::to_string(bad) + " bad; " + first + ")").c_str());
}

// ---- stage 6b Task 10: Aspect's actions and the tab look ----
// Engine Aspect themes with v1's tab, card and editor rects (displayctl::layout): SW with whens (tabs under aspect.cards,
// card k under aspect.card<k>.tap, minus/plus under aspect.editor, DEFAULT/DONE under !aspect.cards: the editor and the pad),
// SB bare (no when: the runner itself refuses what v1 would not list).
static v2theme::Theme SW, SB;
static bool makeEngineAspect() {
    const displayctl::Layout l = displayctl::layout(W, H);
    static const char* const kTabs[] = {"DISPLAY", "TOUCH", "APPEARANCE"};
    std::string withWhen, bare;
    auto add = [&](const uieng::Rect& r, const char* label, const std::string& tap, const std::string& when) {
        if (!bare.empty()) { withWhen += ","; bare += ","; }
        withWhen += tapBlock(r, label, tap.c_str(), when.c_str());
        bare += tapBlock(r, label, tap.c_str());
    };
    for (int i = 0; i < 3; ++i) add(l.tabs[i], kTabs[i], "display:tab=" + std::to_string(i), "aspect.cards");
    for (int k = 0; k < 4; ++k) add(l.cards[k], "CARD", "display:card=" + std::to_string(k), "aspect.card" + std::to_string(k) + ".tap");
    add(l.minus, "-", "display:minus", "aspect.editor");
    add(l.plus, "+", "display:plus", "aspect.editor");
    add(l.reset, "DEFAULT", "display:default", "!aspect.cards");
    add(l.done, "DONE", "display:done", "!aspect.cards");
    char why[96] = "";
    if (!v2lfix::loadEngines(SW, {{"aspect", withWhen}}, why)) { printf("    engine aspect theme: %s\n", why); return false; }
    if (!v2lfix::loadEngines(SB, {{"aspect", bare}}, why)) { printf("    bare aspect theme: %s\n", why); return false; }
    return true;
}
struct AsH {
    const v2theme::Theme& t;
    v2run::Runner r;
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    uint32_t now = 10000;
    aspr::AspectScene sc;
    bool scene = true;
    AsH(const v2theme::Theme& th, const aspr::AspectScene& s) : t(th), sc(s) { r.begin(&t, &builtin); r.go(t.screenFor(v2theme::C_ASPECT)); }
    v2data::Ctx ctx() { v2data::Ctx d{&chrome, {}, nullptr}; if (scene) d.sc.aspect = &sc; return d; }
    void present() { now += 20; r.present(ctx(), now, false, -1, -1, false, esc, 0); }
    int block(int arg) const { return blockByTap(t, r.screen(), v2nav::ACT_DISPLAY, (uint8_t)arg); }
    int listedPayload(int b) {
        uieng::HitList h; r.hits(h, false);
        for (int i = 0; i < h.count; ++i) if (!strcmp(h.items[i].slot, "v2") && (h.items[i].payload & 0xFF) == b) return h.items[i].payload;
        return -1;
    }
    bool press(int b, uieng::Hit& out) { const int p = listedPayload(b); return p >= 0 && r.tapHit(p, ctx(), out); }
    std::vector<uieng::Hit> emitted() {
        std::vector<uieng::Hit> v;
        for (int a = 0; a < v2nav::kNDisplayActs; ++a) { uieng::Hit o{}; if (press(block(a), o)) v.push_back(o); }
        return v;
    }
};
// v1's Aspect hits for the scene, minus the chrome's.
static std::vector<std::string> v1AspectKeys(const aspr::AspectScene& s) {
    uieng::HitList chrome; uieng::addChromeHits(chrome, W, H);
    const uieng::HitList all = displayctl::hits(W, H, s.control, s.alertLive);
    std::vector<std::string> out;
    for (int i = chrome.count; i < all.count; ++i) out.push_back(hitKey(all.items[i]));
    std::sort(out.begin(), out.end());
    return out;
}

// Review focus (taps): every display:* block in every fixture state emits exactly v1's displayctl::hits on the bare screen (the
// runner alone); on the themed screen each emitted hit is one v1 lists, and for an in-range tab the whole list; LABELS is 21;
// disabled cards tap nothing; DONE on editor 6 is 33; no Aspect scene: nothing.
static void aspect_actions() {
    for (const v2theme::Theme* th : {&SW, &SB}) {
        const char* tn = th == &SW ? "themed" : "bare";
        int bad = 0; std::string first;
        for (const auto& st : v2sf::aspectStates()) {
            AsH h(*th, st.sc);
            h.present();
            const std::vector<std::string> got = keysOf(h.emitted()), want = v1AspectKeys(st.sc);
            const bool inRange = st.sc.control.tab >= 0 && st.sc.control.tab <= 2;
            const bool ok = th == &SB || inRange ? got == want : std::includes(want.begin(), want.end(), got.begin(), got.end());
            if (!ok && !bad++) { first = st.name + ": got"; for (auto& k : got) first += " [" + k + "]"; first += " want"; for (auto& k : want) first += " [" + k + "]"; }
        }
        expect(bad == 0, (std::string("aspect_actions: ") + tn + ": every state emits v1's hits (" + std::to_string(bad) + " bad; " + first + ")").c_str());
    }
    {   AsH h(SW, v2sf::aspectBase(2));
        h.present();
        uieng::Hit o{};
        expect(h.press(h.block(3 + 3), o) && o.action == uieng::Action::DisplayControl && o.payload == 21 && !strcmp(o.slot, "control-3"),
               "aspect_actions: LABELS (tab 2, slot 3) is DisplayControl 21");
    }
    {   int bad = 0;   // ORIENTATION (0/3), CALIBRATION (1/1), WAKE TOUCH (1/3), SENSITIVITY at FACTORY (1/2), ALERT STYLE without a choice (2/2)
        struct C { int tab, slot, sens; bool live; } cs[] = {{0, 3, 12, true}, {1, 1, 12, true}, {1, 3, 12, true}, {1, 2, -1, true}, {2, 2, 12, false}};
        for (const C& c : cs)
            for (const v2theme::Theme* th : {&SW, &SB}) {
                aspr::AspectScene s = v2sf::aspectBase(c.tab, -1, c.live); s.control.sensitivity = c.sens;
                AsH h(*th, s); h.present();
                uieng::Hit o{};
                if (h.press(h.block(3 + c.slot), o) || h.r.tap(h.block(3 + c.slot), h.ctx(), o)) ++bad;
            }
        expect(bad == 0, "aspect_actions: a disabled card taps nothing (listed or tapped directly), themed and bare");
    }
    {   AsH h(SW, v2sf::aspectBase(1, 6));
        h.present();
        uieng::Hit o{};
        expect(h.press(h.block(10), o) && o.action == uieng::Action::DisplayControl && o.payload == 33 && !strcmp(o.slot, "display-done"),
               "aspect_actions: DONE on editor 6 is DisplayControl 33 (the adapter's pending sensitivity path)");
    }
    {   AsH h(SB, v2sf::aspectBase(0));
        h.scene = false;
        h.present();
        expect(h.emitted().empty(), "aspect_actions: no Aspect scene: no display:* block emits");
        h.scene = true; h.sc = v2sf::aspectBase(0, 1); h.present(); h.scene = false;
        expect(h.emitted().empty(), "aspect_actions: no Aspect scene (editor buttons too): nothing");
    }
}

// Ruling F6: with any editor open (the pad, editor 4, included) no tab or card emits, pressed before the flip or tapped after;
// on the pad minus/plus emit nothing, DEFAULT and DONE do. On the bare theme too: the runner refuses it itself.
static void aspect_editor_open_taps() {
    for (const v2theme::Theme* th : {&SW, &SB})
        for (int e : {0, 4, 6}) {
            const char* tn = th == &SW ? "themed" : "bare";
            AsH h(*th, v2sf::aspectBase(1));
            h.present();
            int pressed[7];
            for (int a = 0; a < 7; ++a) pressed[a] = h.listedPayload(h.block(a));   // all pressed in the cards view
            h.sc.control.editor = e;   // the device opens an editor (displayctl apply)
            h.present();
            int leaks = 0;
            for (int a = 0; a < 7; ++a) {
                uieng::Hit s{}; s.payload = -7;
                if ((pressed[a] >= 0 && h.r.tapHit(pressed[a], h.ctx(), s)) || h.r.tap(h.block(a), h.ctx(), s)) ++leaks;
            }
            uieng::Hit m{}, p{}, df{}, dn{};
            const bool minus = h.r.tap(h.block(7), h.ctx(), m), plus = h.r.tap(h.block(8), h.ctx(), p);
            const bool dflt = h.r.tap(h.block(9), h.ctx(), df), done = h.r.tap(h.block(10), h.ctx(), dn);
            const bool edOk = e == 4 ? !minus && !plus : minus && plus && m.payload == 30 && p.payload == 31;
            expect(leaks == 0 && edOk && dflt && df.payload == 32 && done && dn.payload == 33,
                   (std::string("aspect_editor_open_taps: ") + tn + " editor " + std::to_string(e) +
                    ": no tab or card emits; minus/plus only off the pad; DEFAULT 32 and DONE 33").c_str());
        }
}

// Exactly the scene's tab button is selected (unclamped, as v1 lights i == tab: tab 5 and -2 light none); no card or editor button is.
static void aspect_tab_selected() {
    int bad = 0; std::string first;
    for (const auto& st : v2sf::aspectStates()) {
        AsH h(SB, st.sc);
        h.present();
        for (int a = 0; a < v2nav::kNDisplayActs; ++a) {
            const bool want = a < 3 && a == st.sc.control.tab, got = h.r.state(h.block(a)).selected;
            if (got != want && !bad++) first = st.name + " arg " + std::to_string(a);
        }
    }
    {   AsH h(SB, v2sf::aspectBase(1)); h.scene = false; h.present();
        for (int a = 0; a < 3; ++a) if (h.r.state(h.block(a)).selected && !bad++) first = "no scene arg " + std::to_string(a); }
    expect(bad == 0, ("aspect_tab_selected: exactly the scene's tab is selected (" + std::to_string(bad) + " bad; " + first + ")").c_str());
}

// ---- stage 6b Task 11: the touchpad block and the rect hand-off (plan Decision 8, Review Focus 2) ----
// PD: the pad at v1's rect under aspect.pad, the status line above it, the editor title and a body text that never change;
// PM: the pad moved to a legal 64x64; PB: a 200x100 pad; AS (above): an engine Aspect with no touchpad.
static v2theme::Theme PD, PM, PB;
static const uieng::Rect kStatusR = {8, 62, 464, 10}, kTitleR = {8, 48, 464, 10}, kNoteR = {8, 230, 464, 10};
static bool makeTouchpad() {
    auto padTheme = [](v2theme::Theme& t, const uieng::Rect& pad, const char* label) {
        const std::string b = "{\"type\":\"touchpad\",\"rect\":" + rectJson(pad) + ",\"when\":\"aspect.pad\"},"
                              "{\"type\":\"value\",\"rect\":" + rectJson(kStatusR) + ",\"source\":\"aspect.pad.status\",\"when\":\"aspect.pad\"},"
                              "{\"type\":\"value\",\"rect\":" + rectJson(kTitleR) + ",\"source\":\"aspect.editor.title\"},"
                              "{\"type\":\"text\",\"rect\":" + rectJson(kNoteR) + ",\"text\":\"TOUCH TEST\"}";
        char why[96] = "";
        if (!v2lfix::loadEngines(t, {{"aspect", b}}, why)) { printf("    %s touchpad theme: %s\n", label, why); return false; }
        return true;
    };
    return padTheme(PD, displayctl::layout(W, H).pad, "v1") && padTheme(PM, {300, 120, 64, 64}, "64x64") && padTheme(PB, {40, 110, 200, 100}, "200x100");
}
static uieng::Rect toU(const v2theme::Rect16& r) { return uieng::Rect{r.x, r.y, r.w, r.h}; }

// The runner's touchpadRect() is the block's rect (modes ignored); a dot sampled through it inside the moved rect is kept
// and drawn, one outside (inside v1's l.pad) is not added.
static void touchpad_moved() {
    for (const v2theme::Theme* th : {&PM, &PB}) {
        const char* tn = th == &PM ? "64x64" : "200x100";
        AsH h(*th, v2sf::aspectBase(1, -1));   // the cards: the pad is hidden by its mode, the rect is still the block's
        h.present();
        const v2theme::Rect16 r = h.r.touchpadRect();
        const v2theme::Rect16 want = th == &PM ? v2theme::Rect16{300, 120, 64, 64} : v2theme::Rect16{40, 110, 200, 100};
        expect(r.x == want.x && r.y == want.y && r.w == want.w && r.h == want.h, (std::string("touchpad_moved: ") + tn + ": touchpadRect() is the block's rect, its mode off").c_str());
        h.sc.control.editor = 4;
        const int ix = r.x + r.w / 2, iy = r.y + r.h / 2;
        const int ox = th == &PM ? 100 : 400, oy = 150;   // inside l.pad (8, 80, 464, 140), outside the block
        displayctl::sample(h.sc.control, toU(h.r.touchpadRect()), true, ix, iy);
        displayctl::sample(h.sc.control, toU(h.r.touchpadRect()), false, ix, iy);
        displayctl::sample(h.sc.control, toU(h.r.touchpadRect()), true, ox, oy);
        const bool one = h.sc.control.count == 1 && h.sc.control.trail[0].x == ix && h.sc.control.trail[0].y == iy;
        h.present();
        const std::vector<uint16_t> fb = meshFrame(h.r, h.ctx());
        const bool drawn = fb[(size_t)iy * W + ix] == pal::GREEN && fb[(size_t)oy * W + ox] != pal::GREEN;
        expect(one && drawn, (std::string("touchpad_moved: ") + tn + ": a dot inside the moved rect is kept and drawn, one outside is not added").c_str());
    }
}
// A new dot marks only the pad's rows and the status line's (its X/Y), not the body (title, note).
static void touchpad_marks_pad_only() {
    const uieng::Rect pad = displayctl::layout(W, H).pad;
    AsH h(PD, v2sf::aspectBase(1, 4));
    h.sc.control.down = true; h.sc.control.x = 100; h.sc.control.y = 120; h.sc.control.trail[0] = {100, 120, true}; h.sc.control.count = 1;
    h.present(); while (h.r.pending()) h.r.nextSlice(100);
    h.present();
    const bool quiet = !h.r.pending();
    displayctl::sample(h.sc.control, pad, true, 140, 160);
    h.present();
    uieng::Rect rg[12];
    const int n = h.r.regions(rg, 12);
    bool only = n > 0, padHit = false, statusHit = false;
    for (int i = 0; i < n; ++i) {
        const int y0 = rg[i].y, y1 = rg[i].y + rg[i].h;
        const bool inPad = y0 >= pad.y && y1 <= pad.y + pad.h, inStatus = y0 >= kStatusR.y && y1 <= kStatusR.y + kStatusR.h;
        padHit |= inPad; statusHit |= inStatus;
        if (!inPad && !inStatus) { only = false; printf("    region %d,%d %dx%d is outside the pad and status rows\n", rg[i].x, rg[i].y, rg[i].w, rg[i].h); }
    }
    expect(quiet && only && padHit && statusHit, ("touchpad_marks_pad_only: a new dot marks the pad and the status line only (" + std::to_string(n) + " regions)").c_str());
    while (h.r.pending()) h.r.nextSlice(100);
    h.sc.control.trail[0].x += 2;   // the same count, a dot moved (the ring shifts at 32): still the pad
    h.present();
    const int n2 = h.r.regions(rg, 12);
    bool padOnly = n2 > 0;
    for (int i = 0; i < n2; ++i) padOnly &= rg[i].y >= pad.y && rg[i].y + rg[i].h <= pad.y + pad.h;
    expect(padOnly, "touchpad_marks_pad_only: a moved dot (same count) marks the pad");
}
// The hook's rule (plan Decision 8) as v2run::padRectFor: v2 owns Aspect -> the block rect; an engine Aspect with no
// touchpad -> a zero rect (samples nothing); the fallback, a plain screen or no runner -> false, out keeps l.pad.
static void touchpad_rect_cases() {
    const uieng::Rect l = displayctl::layout(W, H).pad;
    {   AsH h(PM, v2sf::aspectBase(1, 4)); h.present();
        uieng::Rect out = l;
        expect(v2run::padRectFor(&h.r, false, out) && out == uieng::Rect{300, 120, 64, 64}, "touchpad_rect_cases: v2 owns Aspect: the block's rect"); }
    {   AsH h(AS, v2sf::aspectBase(1, 4)); h.present();
        uieng::Rect out = l;
        const bool own = v2run::padRectFor(&h.r, false, out);
        displayctl::State st = h.sc.control; st.count = 0;
        displayctl::sample(st, out, true, l.x + 10, l.y + 10);
        expect(own && out.w == 0 && out.h == 0 && st.count == 0, "touchpad_rect_cases: an engine Aspect with no touchpad: a zero rect, which samples nothing"); }
    {   AsH h(PM, v2sf::aspectBase(1, 4)); h.present();
        uieng::Rect out = l;
        expect(!v2run::padRectFor(&h.r, true, out) && out == l, "touchpad_rect_cases: the fallback (v1 chrome): false, out keeps l.pad"); }
    {   v2run::Runner r; r.begin(&builtin, &builtin); r.go(idx(builtin, "themes"));
        uieng::Rect out = l;
        const bool plain = !r.engine();
        expect(plain && !v2run::padRectFor(&r, false, out) && out == l, "touchpad_rect_cases: the plain themes screen: false, out keeps l.pad"); }
    {   AsH h(PM, v2sf::aspectBase(1, 4)); h.r.go(PM.screenFor(v2theme::C_SCAN)); h.present();
        uieng::Rect out = l;
        expect(!v2run::padRectFor(&h.r, false, out) && out == l, "touchpad_rect_cases: the runner on another screen: false, out keeps l.pad"); }
    {   uieng::Rect out = l;
        expect(!v2run::padRectFor(nullptr, false, out) && out == l, "touchpad_rect_cases: no runner: false, out keeps l.pad"); }
}
// Review focus 2: the THEME step lands on a v1 layout pack mid-edit: the screen falls back to v1 chrome, the pad samples at
// l.pad (a dot outside the moved block, inside l.pad, is kept), and on the way back every block repaints (the whole panel).
static void pad_rect_fallback() {
    const uieng::Rect l = displayctl::layout(W, H).pad;
    AsH h(PM, v2sf::aspectBase(1, 4));
    h.present(); while (h.r.pending()) h.r.nextSlice(100);
    auto padFor = [&](bool v1) { uieng::Rect out = l; v2run::padRectFor(&h.r, v1, out); return out; };
    const bool owned = padFor(false) == uieng::Rect{300, 120, 64, 64};
    h.now += 20; h.r.present(h.ctx(), h.now, false, -1, -1, true, h.esc, 0);   // the fallback (v1Chrome)
    while (h.r.pending()) h.r.nextSlice(100);
    const uieng::Rect fb = padFor(true);
    displayctl::sample(h.sc.control, fb, true, 100, 150);
    const bool v1pad = fb == l && h.sc.control.count == 1;
    h.now += 20; h.r.present(h.ctx(), h.now, false, -1, -1, false, h.esc, 0);   // back to the blocks
    uieng::Rect rg[12];
    const bool rows = h.r.regions(rg, 12) == 0;   // the whole rows, not regions
    const auto sl = h.r.nextSlice(100);
    const bool all = rows && sl.y0 == 0 && sl.y1 == H;
    const bool back = padFor(false) == uieng::Rect{300, 120, 64, 64};
    expect(owned && v1pad && all && back, "pad_rect_fallback: the fallback samples at l.pad; back on the blocks every block repaints and the pad is the block's again");
}

// ---- stage 6b Task 12: the built-in Aspect from blocks ----
// On the built-in Aspect (an engine screen), for every tab (in range and not) x editor (-1..12) x sensitivity (FACTORY, 12) x
// alertLive, the runner's listed body taps resolved through tapHit equal displayctl::hits' body entries one to one (slot,
// action, payload, rect) for an in-range tab; for an out-of-range tab each one is a hit v1 lists (v1 checks the raw tab's
// cells, the blocks the clamped tab's: ruling F6, as aspect_actions). Every listed body tap is a v2 block and resolves; each
// view's list fits uieng::HitList (22).
static void aspect_taps_match_v1() {
    const int scr = builtin.screenFor(v2theme::C_ASPECT);
    const bool engine = builtin.screens[scr].engine == v2theme::C_ASPECT;
    int bad = 0, n = 0, most = 0; std::string first;
    for (int tab : {-2, 0, 1, 2, 5})
        for (int ed = -1; ed <= 12; ++ed)
            for (int sens : {-1, 12})
                for (bool live : {false, true}) {
                    aspr::AspectScene sc = v2sf::aspectBase(tab, ed, live); sc.control.sensitivity = sens;
                    AsH h(builtin, sc);
                    h.present();
                    uieng::HitList list; h.r.hits(list, false);
                    if (list.count > most) most = list.count;
                    std::vector<std::string> got;
                    for (int i = 0; i < list.count; ++i) {
                        const uieng::Hit& it = list.items[i];
                        if (it.rect.y < 44 || it.rect.y >= 274) continue;   // the bars' taps (header, footer): checked by stage 2
                        uieng::Hit o{};
                        if (strcmp(it.slot, "v2")) { got.push_back(std::string("not-v2 ") + it.slot); continue; }
                        got.push_back(h.r.tapHit(it.payload, h.ctx(), o) ? hitKey(o) : "unresolved " + rectJson(it.rect));
                    }
                    std::sort(got.begin(), got.end());
                    const std::vector<std::string> want = v1AspectKeys(sc);
                    const bool inRange = tab >= 0 && tab <= 2;
                    const bool ok = inRange ? got == want : std::includes(want.begin(), want.end(), got.begin(), got.end());
                    ++n;
                    if (!ok && !bad++) { first = "tab " + std::to_string(tab) + " editor " + std::to_string(ed) + " sens " + std::to_string(sens) + " live " + std::to_string(live) + ": got";
                                         for (auto& k : got) first += " [" + k + "]"; first += " want"; for (auto& k : want) first += " [" + k + "]"; }
                }
    for (const auto& st : v2sf::aspectStates()) {   // the fixture states too
        AsH h(builtin, st.sc);
        h.present();
        uieng::HitList list; h.r.hits(list, false);
        std::vector<std::string> got;
        for (int i = 0; i < list.count; ++i) {
            const uieng::Hit& it = list.items[i];
            if (it.rect.y < 44 || it.rect.y >= 274) continue;
            uieng::Hit o{};
            got.push_back(!strcmp(it.slot, "v2") && h.r.tapHit(it.payload, h.ctx(), o) ? hitKey(o) : "bad " + rectJson(it.rect));
        }
        std::sort(got.begin(), got.end());
        const std::vector<std::string> want = v1AspectKeys(st.sc);
        const bool inRange = st.sc.control.tab >= 0 && st.sc.control.tab <= 2;
        const bool ok = inRange ? got == want : std::includes(want.begin(), want.end(), got.begin(), got.end());
        ++n;
        if (!ok && !bad++) { first = st.name + ": got"; for (auto& k : got) first += " [" + k + "]"; first += " want"; for (auto& k : want) first += " [" + k + "]"; }
    }
    printf("    aspect taps: %d states, the most listed %d\n", n, most);
    expect(engine && bad == 0 && most <= 22, ("aspect_taps_match_v1: built-in Aspect is an engine screen and every state's body taps equal v1's hits one to one (" +
                                std::to_string(bad) + " bad; " + first + ")").c_str());
}

// The built-in theme's ways in and out of Attune and Aspect: the Menu tiles reach both (engine screens, the router with them);
// open:fleet (Mesh) gives v1's node-tune hit and open:bridge (the bars' hold on Aspect) bridge-hold, both Nav Attune, and the
// runner follows the router there; MENU from both returns to Menu. The bars carry only MENU (no BACK block on either screen).
static void navigation() {
    using A = uieng::Action;
    scanr::ChromeState c;
    const int menu = builtin.screenFor(v2theme::C_MENU), attune = builtin.screenFor(v2theme::C_ATTUNE), aspect = builtin.screenFor(v2theme::C_ASPECT);
    auto engineScreen = [&](int s) { return s >= 0 && builtin.wraps(s) >= 0; };
    auto pressMenu = [&](v2run::Runner& r, uinav::Router& router) {
        const int b = blockByTap(builtin, r.screen(), v2nav::ACT_MENU, 0);
        uieng::Hit o{};
        if (b < 0 || !r.tap(b, cx(c), o)) return false;
        router.dispatch(o); r.follow(router.screen());
        return r.screen() == menu && router.screen() == uinav::Screen::Menu;
    };
    for (int to : {attune, aspect}) {
        v2run::Runner r; r.begin(&builtin, &builtin);
        uinav::Router router;
        router.dispatch(*slot(uieng::scanHits(W, H, uieng::HitCtx{}), "nav-menu"));
        r.follow(router.screen());
        const int b = blockByTap(builtin, menu, v2nav::ACT_GO, (uint8_t)to);
        uieng::Hit o{};
        const bool hit = r.screen() == menu && b >= 0 && r.tap(b, cx(c), o) && o.action == A::Nav;
        if (hit) router.dispatch(o);
        const bool there = r.screen() == to && (int)router.screen() == builtin.wraps(to) && !r.follow(router.screen()) && engineScreen(to);
        const char* name = to == attune ? "Attune" : "Aspect";
        expect(hit && there, (std::string("navigation: the Menu tile reaches the engine ") + name).c_str());
        expect(pressMenu(r, router), (std::string("navigation: MENU from ") + name + " returns to Menu").c_str());
        int backs = 0;
        for (int i = 0; i < builtin.screens[to].n; ++i) backs += builtin.blocks[builtin.screens[to].first + i].tap.kind == v2nav::ACT_BACK;
        expect(backs == 0, (std::string("navigation: no BACK block on ") + name + " (the bars carry only MENU)").c_str());
    }
    {   v2run::Runner r; r.begin(&builtin, &builtin);
        uinav::Router router;
        const int mesh = builtin.screenFor(v2theme::C_MESH);
        r.go(mesh); router.dispatch(uieng::Hit{"nav", {}, A::Nav, (int)uieng::ScreenId::Mesh, nullptr, ""});
        const int b = blockByTap(builtin, mesh, v2nav::ACT_OPEN_FLEET, 0);
        uieng::Hit o{};
        const bool hit = b >= 0 && r.tap(b, cx(c), o) && o.action == A::Nav && o.payload == (int)uieng::ScreenId::Attune && !strcmp(o.slot, "node-tune");
        if (hit) { router.dispatch(o); r.follow(router.screen()); }
        expect(hit && r.screen() == attune && router.screen() == uinav::Screen::Attune, "navigation: open:fleet on Mesh is v1's node-tune hit and lands on Attune");
    }
    {   v2run::Runner r; r.begin(&builtin, &builtin);
        uinav::Router router;
        r.go(aspect); router.dispatch(uieng::Hit{"nav", {}, A::Nav, (int)uieng::ScreenId::Aspect, nullptr, ""});
        uieng::Hit o{};
        const bool hit = r.hold(cx(c), false, o) && o.action == A::Nav && o.payload == (int)uieng::ScreenId::Attune && !strcmp(o.slot, "bridge-hold");
        if (hit) { router.dispatch(o); r.follow(router.screen()); }
        expect(hit && r.screen() == attune && router.screen() == uinav::Screen::Attune, "navigation: open:bridge (the bars' hold on Aspect) is bridge-hold and lands on Attune");
    }
}

// ---- 2.0 alerts (Task 4): the alert block's repaint and its taps ----
static v2theme::Theme alertTh;
static bool makeAlertTheme(const std::string& rite = "") {
    const uieng::Rect c = scanr::alertCardRect(W, H, ui::CONF_LOW);
    auto r = [](int x, int y, int w, int h) { return "[" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(w) + "," + std::to_string(h) + "]"; };
    // AWAY: always shown, outside the card. OVER: always shown and under the LOW card. UNDER: only while no alert.
    const std::string js = "{\"engine\":\"scan\",\"blocks\":[" + btn(0, 276, "AWAY", "go:menu") + "," +
        "{\"type\":\"button\",\"rect\":" + r(c.x, c.y, 48, 44) + ",\"label\":\"OVER\",\"on_tap\":\"go:menu\"}," +
        "{\"type\":\"button\",\"rect\":" + r(c.x + 60, c.y, 48, 44) + ",\"label\":\"UNDER\",\"on_tap\":\"go:menu\",\"when\":\"!scan.alert\"}," +
        "{\"type\":\"group\",\"rect\":" + r(c.x, c.y, c.w, c.h) + ",\"when\":\"!scan.alert.high\",\"blocks\":[{\"type\":\"alert\",\"rect\":" + r(0, 0, c.w, c.h) + rite + ",\"when\":\"scan.alert\"}]}," +
        "{\"type\":\"alert\",\"rect\":" + r(0, 0, W, H) + rite + ",\"when\":\"scan.alert.high\"}]}";
    return loadWithScan(alertTh, js);
}
static scanr::AlertScene alertOf(uint8_t conf, uint16_t age) {
    scanr::AlertScene a; a.active = true; a.threat = 2; a.conf = conf; a.age = age;
    snprintf(a.label, sizeof a.label, "DRONE"); snprintf(a.name, sizeof a.name, "AA:BB:CC:DD"); snprintf(a.why, sizeof a.why, "DRONEID");
    return a;
}
static const uieng::Hit* firstAt(const uieng::HitList& h, int x, int y) {
    for (int i = 0; i < h.count; ++i) { const uieng::Rect& r = h.items[i].rect; if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return &h.items[i]; }
    return nullptr;
}
static void alert_tap_dismisses() {
    if (!makeAlertTheme()) { expect(false, "alert_tap_dismisses: theme loads"); return; }
    Harness h; h.r.begin(&alertTh, &alertTh); h.r.go(idx(alertTh, "scan"));
    v2esc::Detector esc;
    h.scan.alert = alertOf(ui::CONF_LOW, 3000);
    h.r.present(h.c(), 5000, false, -1, -1, false, esc);
    uieng::HitList hl; h.r.hits(hl, false);
    const uieng::Rect c = scanr::alertCardRect(W, H, ui::CONF_LOW);
    const uieng::Hit* in = firstAt(hl, c.x + 5, c.y + 5);          // over OVER's rect: the alert wins
    const uieng::Hit* mid = firstAt(hl, c.x + c.w / 2, c.y + c.h / 2);
    const uieng::Hit* out = firstAt(hl, 10, 290);                   // AWAY
    expect(in && in->action == uieng::Action::AlertDismiss && mid && mid->action == uieng::Action::AlertDismiss, "alert_tap_dismisses: a tap in the shown alert block -> AlertDismiss, before the block under it");
    expect(out && out->action == uieng::Action::OrientToggle && !strcmp(out->slot, "v2"), "alert_tap_dismisses: outside the card at LOW -> the block there");
    h.scan.alert = alertOf(ui::CONF_MED, 3000);
    h.r.present(h.c(), 5016, false, -1, -1, false, esc);
    hl = uieng::HitList{}; h.r.hits(hl, false);
    expect(firstAt(hl, c.x + 5, c.y + 5) && firstAt(hl, c.x + 5, c.y + 5)->action == uieng::Action::AlertDismiss && firstAt(hl, 10, 290) && firstAt(hl, 10, 290)->action == uieng::Action::OrientToggle,
           "alert_tap_dismisses: the same at MED");
    h.scan.alert = scanr::AlertScene{};
    h.r.present(h.c(), 5032, false, -1, -1, false, esc);
    hl = uieng::HitList{}; h.r.hits(hl, false);
    bool any = false; for (int i = 0; i < hl.count; ++i) any |= hl.items[i].action == uieng::Action::AlertDismiss;
    expect(!any, "alert_tap_dismisses: no alert -> no AlertDismiss target");
}
static void alert_high_tap_anywhere() {
    if (!makeAlertTheme()) { expect(false, "alert_high_tap_anywhere: theme loads"); return; }
    Harness h; h.r.begin(&alertTh, &alertTh); h.r.go(idx(alertTh, "scan"));
    v2esc::Detector esc;
    h.scan.alert = alertOf(ui::CONF_HIGH, 3000);
    h.r.present(h.c(), 5000, false, -1, -1, false, esc);
    uieng::HitList hl; for (int i = 0; i < 5; ++i) hl.add("v1", uieng::Rect{i * 50, 50, 44, 44}, uieng::Action::Nav, i, nullptr, "");
    h.r.hits(hl, false);
    const uieng::Hit* a = firstAt(hl, 10, 290), *b = firstAt(hl, 470, 5), *c = firstAt(hl, 240, 160);
    expect(hl.count == 1 && a && b && c && a == b && a == c && a->action == uieng::Action::AlertDismiss && a->rect.w == W && a->rect.h == H,
           ("alert_high_tap_anywhere: one whole-screen AlertDismiss target replaces all others (" + std::to_string(hl.count) + ")").c_str());
}
static void alert_dirty_settled() {
    if (!makeAlertTheme()) { expect(false, "alert_dirty_settled: theme loads"); return; }
    for (const char* rite : {"", ",\"rite\":\"ward\"", ",\"rite\":\"lockon\""}) {
        if (!makeAlertTheme(rite)) { expect(false, "alert_dirty_settled: theme loads"); return; }
        Harness h; h.r.begin(&alertTh, &alertTh); h.r.go(idx(alertTh, "scan"));
        v2esc::Detector esc;
        const uieng::Rect c = scanr::alertCardRect(W, H, ui::CONF_LOW);
        h.scan.alert = alertOf(ui::CONF_LOW, 100);
        h.r.present(h.c(), 5000, false, -1, -1, false, esc); h.drain();
        // Animating: a new age repaints the whole block.
        h.scan.alert.age = 160;
        h.r.present(h.c(), 5016, false, -1, -1, false, esc);
        uieng::Rect rg[v2run::Runner::MAX_REGIONS]; int n = h.r.regions(rg, v2run::Runner::MAX_REGIONS);
        bool whole = false; for (int i = 0; i < n; ++i) whole |= rg[i].x <= c.x && rg[i].y <= c.y && rg[i].x + rg[i].w >= c.x + c.w && rg[i].y + rg[i].h >= c.y + c.h;
        expect(h.r.pending() && whole, "alert_dirty_settled: an unsettled alert repaints the whole block each frame");
        h.drain();
        h.scan.alert.age = 3000; h.r.present(h.c(), 5032, false, -1, -1, false, esc); h.drain();
        // Settled, next frame: only alertRegions (with the block's effective rite).
        h.scan.alert.age = 3040;
        h.r.present(h.c(), 5048, false, -1, -1, false, esc);
        n = h.r.regions(rg, v2run::Runner::MAX_REGIONS);
        uieng::Rect want[8];
        const int ov = !*rite ? -1 : strstr(rite, "ward") ? (int)scanr::RITE_WARD : (int)scanr::RITE_LOCKON;
        const int nw = scanr::alertRegions(c, h.scan.alert, h.scan.theme, want, 8, ov < 0 ? W : 0, ov);
        bool eq = n == nw; for (int i = 0; eq && i < n; ++i) eq = rg[i].x == want[i].x && rg[i].y == want[i].y && rg[i].w == want[i].w && rg[i].h == want[i].h;
        expect(h.r.pending() && eq, (std::string("alert_dirty_settled: settled -> dirty rects == alertRegions (") + (*rite ? rite : "theme rite") + ", " + std::to_string(n) + " vs " + std::to_string(nw) + ")").c_str());
    }
}
// GRIMOIRE: after its first frame the seance repaints only what moved since the last one; settled, its flames at the seal's tick.
static void alert_seance_settled() {
    if (!makeAlertTheme(",\"rite\":\"seance\"")) { expect(false, "alert_seance_settled: theme loads"); return; }
    for (uint8_t conf : {(uint8_t)ui::CONF_LOW, (uint8_t)ui::CONF_HIGH}) {
        Harness h; h.r.begin(&alertTh, &alertTh); h.r.go(idx(alertTh, "scan"));
        v2esc::Detector esc;
        const uieng::Rect c = conf == ui::CONF_HIGH ? uieng::Rect{0, 0, W, H} : scanr::alertCardRect(W, H, conf);
        const int t0 = v2seance::settledAt(alertOf(conf, 0));
        uieng::Rect rg[v2run::Runner::MAX_REGIONS], want[v2seance::MAX_REGIONS];
        auto step = [&](int age) {
            h.scan.alert = alertOf(conf, (uint16_t)age); h.r.present(h.c(), 5000 + age, false, -1, -1, false, esc);
            const int n = h.r.pending() ? h.r.regions(rg, v2run::Runner::MAX_REGIONS) : 0, all = h.r.pending() && !n; h.drain(); return all ? -1 : n; };   // -1: every row
        auto whole = [&](int n) { if (n < 0) return true; for (int i = 0; i < n; ++i) if (rg[i].w >= c.w && rg[i].h >= c.h) return true; return false; };
        expect(whole(step(100)), "alert_seance_settled: its first frame -> the whole block");
        step(1990); const int nm = step(2050), wm = v2seance::moved(c, h.scan.alert, 1990, want, v2seance::MAX_REGIONS); long px = 0; bool same = nm == wm;
        for (int i = 0; i < nm; ++i) { px += (long)rg[i].w * rg[i].h; same &= rg[i].x == want[i].x && rg[i].y == want[i].y && rg[i].w == want[i].w && rg[i].h == want[i].h; }
        expect(nm > 0 && same && px * 100 < (long)c.w * c.h * 40, ("alert_seance_settled: while it spells -> only what moved (" + std::to_string(nm) + " regions, " + std::to_string(px * 100 / ((long)c.w * c.h)) + "%)").c_str());
        h.scan.alert = alertOf(conf, 900); h.r.present(h.c(), 5900, false, -1, -1, false, esc);   // the clock went back: a new alert of the same kind
        expect(whole(h.r.pending() ? h.r.regions(rg, v2run::Runner::MAX_REGIONS) : 0) || (h.r.pending() && h.r.regions(rg, v2run::Runner::MAX_REGIONS) == 0), "alert_seance_settled: raised again -> the whole block"); h.drain();
        const int tick = (t0 / 66 + 3) * 66; step(tick);
        const int n = step(tick + 66), nw = v2seance::regions(c, h.scan.alert, want, v2seance::MAX_REGIONS);
        bool eq = n == nw; for (int i = 0; eq && i < n; ++i) eq = rg[i].x == want[i].x && rg[i].y == want[i].y && rg[i].w == want[i].w && rg[i].h == want[i].h;
        expect(eq, ("alert_seance_settled: settled -> its regions (" + std::to_string(n) + " vs " + std::to_string(nw) + ")").c_str());
        expect(step(tick + 80) == 0, "alert_seance_settled: the same tick -> nothing to repaint");
        expect(step(tick + 66 * 2) == nw, "alert_seance_settled: the next tick -> its regions again");
    }
}
// Final review Important 1: the alert blocks own an alert only on the runner's own scan-engine screen. A plain block
// screen left from Scan (go:themes) or a plain start screen keeps v1Screen() == Scan, but it cannot hold an alert block,
// so the v1 takeover (the fallback, as on main) shows the alert there and the dismiss is v1's (the runner adds no hits).
static v2theme::Theme alertGoTh, alertStartTh;
static bool loadAlertStart(v2theme::Theme& t, const std::string& scanJson, const char* start) {
    if (!loadWithScan(t, scanJson)) return false;
    if (!*start) return true;
    Files f;
    const v2theme::Source b = v2builtin::source();
    std::vector<char> buf(v2lim::MAX_SCREEN_FILE);
    const char* ids[] = {"scan", "domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "detail", "files", "themes"};
    auto get = [&](const std::string& path) { const long n = b.read(b.ctx, path.c_str(), buf.data(), buf.size()); return std::string(buf.data(), n > 0 ? (size_t)n : 0); };
    std::string man = get("theme.json");
    const size_t at = man.find("\"start\": \"scan\"");
    if (at == std::string::npos) { printf("    start key not found in the built-in theme.json\n"); return false; }
    man.replace(at, strlen("\"start\": \"scan\""), std::string("\"start\": \"") + start + "\"");
    f["theme.json"] = man;
    f["sets/bars.json"] = get("sets/bars.json");
    for (const char* id : ids) f[std::string("screens/") + id + ".json"] = get(std::string("screens/") + id + ".json");
    f["screens/scan.json"] = scanJson;
    char why[96] = "";
    const bool ok = v2theme::load(v2theme::Source{&readMem, &f}, t, buf.data(), buf.size(), why, sizeof why);
    if (!ok) printf("    start theme: %s\n", why);
    return ok;
}
static void alert_plain_screen_falls_back() {
    const std::string js = "{\"engine\":\"scan\",\"blocks\":[" + btn(0, 276, "THEMES", "go:themes") + "," +
        "{\"type\":\"alert\",\"rect\":[0,0," + std::to_string(W) + "," + std::to_string(H) + "],\"when\":\"scan.alert\"}]}";
    if (!loadAlertStart(alertGoTh, js, "") || !loadAlertStart(alertStartTh, js, "themes")) { expect(false, "alert_plain_screen_falls_back: themes load"); return; }
    v2esc::Detector esc;
    const int scan = idx(alertGoTh, "scan"), themes = idx(alertGoTh, "themes");
    {   Harness h; h.r.begin(&alertGoTh, &alertGoTh);
        h.scan.alert = alertOf(ui::CONF_LOW, 3000);
        bool v1 = v2draw::v1ChromeFor(true, v2run::alertBlocksFor(&h.r), false);
        h.r.present(h.c(), 5000, false, -1, -1, v1, esc); h.drain(v1);
        uieng::HitList hl; h.r.hits(hl, v1);
        bool dismiss = false, go = false; int goPayload = 0;
        for (int i = 0; i < hl.count; ++i) {
            dismiss |= hl.items[i].action == uieng::Action::AlertDismiss;
            if (!strcmp(hl.items[i].slot, "v2")) { go = true; goPayload = hl.items[i].payload; }
        }
        expect(h.r.screen() == scan && !v1 && dismiss, "alert_plain_screen_falls_back: on Scan the alert block owns the alert (no fallback, its AlertDismiss hit)");
        // Leave the alert for a moment to reach THEMES by its go: (the alert covers it), then raise it again on THEMES.
        h.scan.alert = scanr::AlertScene{};
        v1 = v2draw::v1ChromeFor(false, v2run::alertBlocksFor(&h.r), false);
        h.r.present(h.c(), 5016, false, -1, -1, v1, esc); h.drain(v1);
        hl = uieng::HitList{}; h.r.hits(hl, v1);
        go = false; for (int i = 0; i < hl.count; ++i) if (!strcmp(hl.items[i].slot, "v2")) { go = true; goPayload = hl.items[i].payload; }
        uieng::Hit out{};
        if (go) h.r.tapHit(goPayload, h.c(), out);
        h.scan.alert = alertOf(ui::CONF_LOW, 3000);
        v1 = v2draw::v1ChromeFor(true, v2run::alertBlocksFor(&h.r), false);
        h.r.present(h.c(), 5032, false, -1, -1, v1, esc); h.drain(v1);
        hl = uieng::HitList{}; h.r.hits(hl, v1);
        expect(go && h.r.screen() == themes && h.r.v1Screen() == Screen::Scan && v1 && hl.count == 0,
               "alert_plain_screen_falls_back: on THEMES reached by go: from Scan (v1 screen still Scan) the alert is v1's takeover, and the runner adds no hit (v1's dismiss)");
    }
    {   Harness h; h.r.begin(&alertStartTh, &alertStartTh);
        h.scan.alert = alertOf(ui::CONF_HIGH, 3000);
        const bool v1 = v2draw::v1ChromeFor(true, v2run::alertBlocksFor(&h.r), false);
        h.r.present(h.c(), 5000, false, -1, -1, v1, esc); h.drain(v1);
        uieng::HitList hl; h.r.hits(hl, v1);
        expect(h.r.screen() == idx(alertStartTh, "themes") && h.r.v1Screen() == Screen::Scan && v1 && hl.count == 0,
               "alert_plain_screen_falls_back: a plain start screen (v1 screen Scan) shows the alert as v1's takeover");
        h.r.go(idx(alertStartTh, "scan"));
        const bool v1b = v2draw::v1ChromeFor(true, v2run::alertBlocksFor(&h.r), false);
        expect(!v1b, "alert_plain_screen_falls_back: on its Scan the blocks own the alert again");
    }
    {   const bool none = !v2run::alertBlocksFor(nullptr);
        expect(none, "alert_plain_screen_falls_back: no runner -> no alert blocks"); }
}
static void alert_modes_off_when_dismissed() {
    if (!makeAlertTheme()) { expect(false, "alert_modes_off_when_dismissed: theme loads"); return; }
    Harness h; h.r.begin(&alertTh, &alertTh); h.r.go(idx(alertTh, "scan"));
    v2esc::Detector esc;
    h.scan.alert = alertOf(ui::CONF_LOW, 3000);
    h.r.present(h.c(), 5000, false, -1, -1, false, esc); h.drain();
    uieng::HitList hl; h.r.hits(hl, false);
    bool was = false; for (int i = 0; i < hl.count; ++i) was |= hl.items[i].action == uieng::Action::AlertDismiss;
    h.scan.alert.active = false;   // the gate folded a dismissed alert into an inactive scene
    h.r.present(h.c(), 5016, false, -1, -1, false, esc);
    hl = uieng::HitList{}; h.r.hits(hl, false);
    bool now = false; for (int i = 0; i < hl.count; ++i) now |= hl.items[i].action == uieng::Action::AlertDismiss;
    const uieng::Rect c = scanr::alertCardRect(W, H, ui::CONF_LOW);
    const uieng::Hit* u = firstAt(hl, c.x + 75, c.y + 5);   // UNDER is back
    expect(was && !now && u && !strcmp(u->slot, "v2") && h.r.pending(), "alert_modes_off_when_dismissed: inactive scene -> block hidden, no dismiss target, the hidden block is back, the card repaints");
    h.drain();
    expect(h.inc == h.full(), "alert_modes_off_when_dismissed: the repaint equals a whole frame");
}
static void alert_cancels_press() {
    if (!makeAlertTheme()) { expect(false, "alert_cancels_press: theme loads"); return; }
    Harness h; h.r.begin(&alertTh, &alertTh); h.r.go(idx(alertTh, "scan"));
    v2esc::Detector esc;
    const uieng::Rect c = scanr::alertCardRect(W, H, ui::CONF_LOW);
    h.r.present(h.c(), 5000, false, -1, -1, false, esc); h.drain();
    uieng::HitList hl; h.r.hits(hl, false);
    const uieng::Hit* u = firstAt(hl, c.x + 75, c.y + 5);       // press on UNDER (shown while no alert)
    const int payload = u ? u->payload : -1;
    h.r.present(h.c(), 5016, true, c.x + 75, c.y + 5, false, esc);
    h.scan.alert = alertOf(ui::CONF_LOW, 0);                     // the alert arrives mid-press: UNDER is hidden
    h.r.present(h.c(), 5032, true, c.x + 75, c.y + 5, false, esc);
    h.r.present(h.c(), 5048, false, -1, -1, false, esc);        // lift
    uieng::Hit out;
    const bool fired = h.r.tapHit(payload, h.c(), out);
    expect(u && !fired, "alert_cancels_press: a press on a block the alert hides does nothing on lift");
    {   // control: the same press with no alert arriving fires on lift
        Harness g; g.r.begin(&alertTh, &alertTh); g.r.go(idx(alertTh, "scan"));
        g.r.present(g.c(), 5000, false, -1, -1, false, esc); g.drain();
        uieng::HitList gl; g.r.hits(gl, false);
        const uieng::Hit* gu = firstAt(gl, c.x + 75, c.y + 5);
        g.r.present(g.c(), 5016, true, c.x + 75, c.y + 5, false, esc);
        g.r.present(g.c(), 5032, true, c.x + 75, c.y + 5, false, esc);
        g.r.present(g.c(), 5048, false, -1, -1, false, esc);
        uieng::Hit o2;
        expect(gu && g.r.tapHit(gu->payload, g.c(), o2), "alert_cancels_press: control: without the alert the same press fires on lift");
    }
}
static void alert_incremental_equals_full() {
    for (const char* rite : {"", ",\"rite\":\"lockon\"", ",\"rite\":\"seance\""}) for (uint8_t conf : {(uint8_t)ui::CONF_LOW, (uint8_t)ui::CONF_HIGH}) {
        if (!makeAlertTheme(rite)) { expect(false, "alert_incremental_equals_full: theme loads"); return; }
        Harness h; h.r.begin(&alertTh, &alertTh); h.r.go(idx(alertTh, "scan"));
        v2esc::Detector esc;
        h.r.present(h.c(), 1000, false, -1, -1, false, esc); h.drain(); h.inc = h.full();
        int bad = 0, frames = 0;
        for (int age = 0; age <= (strstr(rite, "seance") ? 5600 : 3600); age += strstr(rite, "seance") ? 47 : 60) {
            h.scan.alert = alertOf(conf, (uint16_t)age);
            h.r.present(h.c(), 1000 + age, false, -1, -1, false, esc); h.drain();
            ++frames; bad += h.inc != h.full();
        }
        h.scan.alert = scanr::AlertScene{};
        h.r.present(h.c(), 9000, false, -1, -1, false, esc); h.drain();
        ++frames; bad += h.inc != h.full();
        expect(bad == 0, (std::string("alert_incremental_equals_full: ") + std::to_string(frames) + " frames, conf " + std::to_string(conf) + (*rite ? std::string(", ") + rite : ", theme rite") + ", " + std::to_string(bad) + " differ").c_str());
    }
}
// A clip block: its picture (the block's art, here index 0) plays in place of the rite; settled, only the picture and the border move.
static void alert_clip_settled() {
    if (!makeAlertTheme()) { expect(false, "alert_clip_settled: theme loads"); return; }
    for (int i = 0; i < alertTh.nBlocks; ++i) if (alertTh.blocks[i].type == v2theme::B_ALERT) alertTh.blocks[i].art = 0;
    static const std::vector<uint8_t> bytes = artfix::make(80, 60, 3, false);
    static artpack::Art art; const char* why = nullptr;
    if (!artpack::parse(bytes.data(), bytes.size(), art, &why)) { expect(false, "alert_clip_settled: fixture parses"); return; }
    v2draw::Assets as = {}; as.art[0] = &art;
    for (uint8_t conf : {(uint8_t)ui::CONF_LOW, (uint8_t)ui::CONF_HIGH}) {
        Harness h; h.r.setAssets(&as); h.r.begin(&alertTh, &alertTh); h.r.go(idx(alertTh, "scan"));
        v2esc::Detector esc;
        const uieng::Rect area = conf == ui::CONF_HIGH ? uieng::Rect{0, 0, W, H} : scanr::alertCardRect(W, H, ui::CONF_LOW);
        h.scan.alert = alertOf(conf, 3000);
        h.r.present(h.c(), 5000, false, -1, -1, false, esc); h.drain(); h.inc = h.full();
        int bad = 0;
        for (int k = 1; k <= 6; ++k) {
            h.scan.alert.age = (uint16_t)(3000 + 40 * k);
            h.r.present(h.c(), 5000 + 40 * k, false, -1, -1, false, esc);
            if (k == 1) {
                uieng::Rect rg[v2run::Runner::MAX_REGIONS]; const int n = h.r.regions(rg, v2run::Runner::MAX_REGIONS);
                uieng::Rect want[8]; const int nw = scanr::alertRegions(area, h.scan.alert, h.scan.theme, want, 8, W, -1, &art);
                bool eq = n == nw; for (int i = 0; eq && i < n; ++i) eq = rg[i].x == want[i].x && rg[i].y == want[i].y && rg[i].w == want[i].w && rg[i].h == want[i].h;
                expect(eq && nw > 0, ("alert_clip_settled: conf " + std::to_string(conf) + ": settled clip block dirty rects == alertRegions(..., clip) (" + std::to_string(n) + " vs " + std::to_string(nw) + ")").c_str());
            }
            h.drain(); bad += h.inc != h.full();
        }
        expect(bad == 0, ("alert_clip_settled: conf " + std::to_string(conf) + ": incremental frames equal a full redraw with the clip, " + std::to_string(bad) + " differ").c_str());
    }
    for (int i = 0; i < alertTh.nBlocks; ++i) if (alertTh.blocks[i].type == v2theme::B_ALERT) alertTh.blocks[i].art = 0xFF;
}

// ---- alerts layer 2 (Task 4): the video block's lingering out ----
// The alert theme's blocks with a video each (lo.vid the LOW card's rect halved, hi.vid the panel's), Bleed in over 1024 ms
// (so in progress t equals the age) and Bleed out over 800 ms.
static v2theme::Theme vidAlertTh;
struct VidClip {
    std::vector<uint8_t> px, pal; scanr::RadarVideo v;
    VidClip(int w, int h) {
        px.assign((size_t)((w * h + 1) / 2) * 3, 0);
        for (size_t i = 0; i < px.size(); ++i) px[i] = (uint8_t)(i * 29 + i / 61);
        for (int g = 0; g < 16; g++) { const uint16_t c = (uint16_t)(0x0841 * (g + 1) + 0x2000); pal.push_back(c & 255); pal.push_back(c >> 8); }
        v = scanr::RadarVideo{w, h, 3, 10, px.data(), pal.data()};
    }
};
static const uieng::Rect kLoCard = scanr::alertCardRect(W, H, ui::CONF_LOW);
static const VidClip vidLo(kLoCard.w / 2, kLoCard.h / 2), vidHi(W / 2, H / 2);
static v2draw::Assets vidAssets() { v2draw::Assets a = {}; a.video[0] = &vidLo.v; a.video[1] = &vidHi.v; return a; }
static bool makeVideoAlertTheme() {
    const uieng::Rect c = kLoCard;
    auto r = [](int x, int y, int w, int h) { return "[" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(w) + "," + std::to_string(h) + "]"; };
    const std::string fx = ",\"in\":\"bleed\",\"in_ms\":1024,\"out\":\"bleed\",\"out_ms\":800";
    const std::string js = "{\"engine\":\"scan\",\"blocks\":[" + btn(0, 276, "AWAY", "go:menu") + "," +
        "{\"type\":\"button\",\"rect\":" + r(c.x, c.y, 48, 44) + ",\"label\":\"OVER\",\"on_tap\":\"go:menu\"}," +
        "{\"type\":\"button\",\"rect\":" + r(c.x + 60, c.y, 48, 44) + ",\"label\":\"UNDER\",\"on_tap\":\"go:menu\",\"when\":\"!scan.alert\"}," +
        "{\"type\":\"group\",\"rect\":" + r(c.x, c.y, c.w, c.h) + ",\"when\":\"!scan.alert.high\",\"blocks\":[{\"type\":\"alert\",\"rect\":" + r(0, 0, c.w, c.h) +
        ",\"video\":\"lo.vid\"" + fx + ",\"when\":\"scan.alert\"}]}," +
        "{\"type\":\"alert\",\"rect\":" + r(0, 0, W, H) + ",\"video\":\"hi.vid\"" + fx + ",\"when\":\"scan.alert.high\"}]}";
    return loadWithScan(vidAlertTh, js, "\"videos\":[\"lo.vid\",\"hi.vid\"]");
}
static int loBlock() {
    for (int i = 0; i < vidAlertTh.nBlocks; ++i) if (vidAlertTh.blocks[i].type == v2theme::B_ALERT && vidAlertTh.blocks[i].r.w == kLoCard.w) return i;
    return -1;
}
// A fresh rig on the video theme's Scan, presented once with `scene` at `now` and drained: what the panel should show then.
static std::vector<uint16_t> freshFrame(const scanr::AlertScene& scene, uint32_t now, const v2draw::Assets& as) {
    Harness g; g.r.setAssets(&as); g.r.begin(&vidAlertTh, &vidAlertTh); g.r.go(idx(vidAlertTh, "scan"));
    v2esc::Detector esc;
    g.scan.alert = scene;
    g.r.present(g.c(), now, false, -1, -1, false, esc); g.drain();
    return g.inc;
}
// The out drawn over a no-alert frame, in the rect only.
static std::vector<uint16_t> withOut(std::vector<uint16_t> fb, const alertfx::Play& p) {
    for (int y = 0; y < H; y += 16) {
        scanr::S s(fb.data() + (size_t)y * W, W, y, 16);
        scanr::S c = v2draw::clipTo(s, v2theme::Rect16{(int16_t)p.area.x, (int16_t)p.area.y, (int16_t)p.area.w, (int16_t)p.area.h});
        if (c.h > 0) alertfx::draw(c, p);
    }
    return fb;
}
static int diffs(const std::vector<uint16_t>& a, const std::vector<uint16_t>& b) { int n = 0; for (size_t i = 0; i < a.size(); ++i) n += a[i] != b[i]; return n; }
static const uieng::Hit* skipHit(const uieng::HitList& hl) {
    for (int i = 0; i < hl.count; ++i) if (hl.items[i].action == uieng::Action::AlertSkipOut) return &hl.items[i];
    return nullptr;
}

static void linger_after_dismiss() {
    if (!makeVideoAlertTheme()) { expect(false, "linger_after_dismiss: theme loads"); return; }
    const v2draw::Assets as = vidAssets();
    Harness h; h.r.setAssets(&as); h.r.begin(&vidAlertTh, &vidAlertTh); h.r.go(idx(vidAlertTh, "scan"));
    v2esc::Detector esc;
    const scanr::AlertScene a = alertOf(ui::CONF_LOW, 3000);
    h.scan.alert = a;
    h.r.present(h.c(), 5000, false, -1, -1, false, esc); h.drain();
    {   // a shown video block repaints its whole rect every frame (no settled-regions shortcut)
        h.scan.alert.age = 3040;
        h.r.present(h.c(), 5040, false, -1, -1, false, esc);
        uieng::Rect rg[v2run::Runner::MAX_REGIONS]; const int n = h.r.regions(rg, v2run::Runner::MAX_REGIONS);
        bool whole = n == 0; for (int i = 0; i < n; ++i) whole |= rg[i].x <= kLoCard.x && rg[i].y <= kLoCard.y && rg[i].x + rg[i].w >= kLoCard.x + kLoCard.w && rg[i].y + rg[i].h >= kLoCard.y + kLoCard.h;
        expect(h.r.pending() && whole, "linger_after_dismiss: a settled video block still repaints its whole rect");
        h.drain();
    }
    h.scan.alert.active = false;                         // dismissed: the gate folds it into an inactive scene
    h.r.present(h.c(), 6000, false, -1, -1, false, esc);
    uieng::HitList hl; h.r.hits(hl, false);
    bool dismiss = false; for (int i = 0; i < hl.count; ++i) dismiss |= hl.items[i].action == uieng::Action::AlertDismiss;
    const uieng::Hit* under = nullptr;
    for (int i = 1; i < hl.count; ++i) { const uieng::Rect& q = hl.items[i].rect; if (q.x == kLoCard.x + 60 && q.y == kLoCard.y) under = &hl.items[i]; }
    expect(h.r.lingering() && !dismiss && hl.count > 0 && hl.items[0].action == uieng::Action::AlertSkipOut && hl.items[0].rect == kLoCard && under,
           "linger_after_dismiss: modes off on the next frame (no dismiss target, UNDER back), the out lingers with one skip target first, at the block's rect");
    const int bi = loBlock();
    const scanr::AlertScene none{};
    const std::vector<uint16_t> noAlert = freshFrame(none, 6400, as);
    h.r.present(h.c(), 6400, false, -1, -1, false, esc); h.drain();   // 400 of 800 ms: t 512
    alertfx::Play p{kLoCard, &vidLo.v, 3440, alertfx::FX_BLEED, true, 512, 400, v2draw::alertSeed(a, bi), 800};
    alertfx::Play got{};
    const bool hasPlay = h.r.lingerPlay(got);
    expect(hasPlay && got.t == 512 && got.ms == 400 && got.videoMs == 3440 && got.seed == p.seed && got.len == 800 && got.out && got.fx == alertfx::FX_BLEED,
           "linger_after_dismiss: at 400 ms the out is at t 512, the video kept running (3040 + 400 ms)");
    const int d = diffs(h.inc, withOut(noAlert, p));
    expect(d == 0, "linger_after_dismiss: the rect shows alertfx::draw(out), every other block the no-alert screen (" + std::to_string(d) + " px differ)");
    h.r.present(h.c(), 6800, false, -1, -1, false, esc); h.drain();   // the out's end
    expect(!h.r.lingering() && diffs(h.inc, freshFrame(none, 6800, as)) == 0, "linger_after_dismiss: after out_ms the panel equals the no-alert screen");
    hl = uieng::HitList{}; h.r.hits(hl, false);
    expect(!skipHit(hl), "linger_after_dismiss: no skip target once the out has ended");
}
static void linger_from_in_progress() {
    if (!makeVideoAlertTheme()) { expect(false, "linger_from_in_progress: theme loads"); return; }
    const v2draw::Assets as = vidAssets();
    Harness h; h.r.setAssets(&as); h.r.begin(&vidAlertTh, &vidAlertTh); h.r.go(idx(vidAlertTh, "scan"));
    v2esc::Detector esc;
    const scanr::AlertScene a = alertOf(ui::CONF_LOW, 300);   // in t 300 of 1024
    h.scan.alert = a;
    h.r.present(h.c(), 5000, false, -1, -1, false, esc); h.drain();
    h.scan.alert.active = false;
    h.r.present(h.c(), 5016, false, -1, -1, false, esc); h.drain();
    alertfx::Play got{};
    const bool on = h.r.lingerPlay(got);
    expect(on && got.t == 724 && got.ms == 724u * 800u / 1024u && got.videoMs == 300, "linger_from_in_progress: dismissed at in t 300 -> the first out frame has t 724 (" + std::to_string(got.t) + ")");
    const alertfx::Play p{kLoCard, &vidLo.v, 300, alertfx::FX_BLEED, true, 724, 724u * 800u / 1024u, v2draw::alertSeed(a, loBlock()), 800};
    expect(diffs(h.inc, withOut(freshFrame(scanr::AlertScene{}, 5016, as), p)) == 0, "linger_from_in_progress: its pixels");
}
static void linger_skip_tap() {
    if (!makeVideoAlertTheme()) { expect(false, "linger_skip_tap: theme loads"); return; }
    const v2draw::Assets as = vidAssets();
    v2esc::Detector esc;
    {
        Harness h; h.r.setAssets(&as); h.r.begin(&vidAlertTh, &vidAlertTh); h.r.go(idx(vidAlertTh, "scan"));
        h.scan.alert = alertOf(ui::CONF_LOW, 3000);
        h.r.present(h.c(), 5000, false, -1, -1, false, esc); h.drain();
        h.scan.alert.active = false;
        h.r.present(h.c(), 5016, false, -1, -1, false, esc); h.drain();
        h.r.present(h.c(), 5216, false, -1, -1, false, esc); h.drain();
        uieng::HitList hl; h.r.hits(hl, false);
        const uieng::Hit* sk = firstAt(hl, kLoCard.x + kLoCard.w / 2, kLoCard.y + kLoCard.h / 2);
        uieng::Hit out{};
        const bool fired = sk && h.r.tapHit(sk->payload, h.c(), out);
        expect(sk && sk->action == uieng::Action::AlertSkipOut && !strcmp(sk->slot, "v2") && !fired && !h.r.lingering(),
               "linger_skip_tap: a tap in the rect during the out -> nothing for the device, the linger gone");
        h.r.present(h.c(), 5232, false, -1, -1, false, esc); h.drain();
        expect(diffs(h.inc, freshFrame(scanr::AlertScene{}, 5232, as)) == 0, "linger_skip_tap: the rect repaints as the no-alert screen");
        hl = uieng::HitList{}; h.r.hits(hl, false);
        const uieng::Hit* u = firstAt(hl, kLoCard.x + 75, kLoCard.y + 5);
        expect(!skipHit(hl) && u && u->action == uieng::Action::OrientToggle, "linger_skip_tap: after the skip the rect's blocks take their taps again");
    }
    {
        Harness h; h.r.setAssets(&as); h.r.begin(&vidAlertTh, &vidAlertTh); h.r.go(idx(vidAlertTh, "scan"));
        h.scan.alert = alertOf(ui::CONF_LOW, 3000);
        h.r.present(h.c(), 5000, false, -1, -1, false, esc); h.drain();
        h.scan.alert.active = false;
        h.r.present(h.c(), 5016, false, -1, -1, false, esc); h.drain();
        uieng::HitList hl; h.r.hits(hl, false);
        const uieng::Hit* away = firstAt(hl, 5, 280);
        uieng::Hit out{};
        const bool fired = away && h.r.tapHit(away->payload, h.c(), out);
        expect(h.r.screen() == idx(vidAlertTh, "menu") && fired && out.action == uieng::Action::Nav, "linger_skip_tap: a tap on another block during the out -> that block's action");
    }
}
static void linger_cut_by_new_alert() {
    if (!makeVideoAlertTheme()) { expect(false, "linger_cut_by_new_alert: theme loads"); return; }
    const v2draw::Assets as = vidAssets();
    v2esc::Detector esc;
    Harness h; h.r.setAssets(&as); h.r.begin(&vidAlertTh, &vidAlertTh); h.r.go(idx(vidAlertTh, "scan"));
    h.scan.alert = alertOf(ui::CONF_LOW, 3000);
    h.r.present(h.c(), 5000, false, -1, -1, false, esc); h.drain();
    h.scan.alert.active = false;
    h.r.present(h.c(), 5016, false, -1, -1, false, esc); h.drain();
    h.r.present(h.c(), 5216, false, -1, -1, false, esc); h.drain();
    const bool was = h.r.lingering();
    scanr::AlertScene b = alertOf(ui::CONF_LOW, 0); b.threat = 3;   // a new alert during the out
    h.scan.alert = b;
    h.r.present(h.c(), 5232, false, -1, -1, false, esc); h.drain();
    uieng::HitList hl; h.r.hits(hl, false);
    const int d = diffs(h.inc, freshFrame(b, 5232, as));
    expect(was && !h.r.lingering() && !skipHit(hl) && d == 0, "linger_cut_by_new_alert: the new alert cuts the out; the panel equals a rig that never fired (" + std::to_string(d) + " px differ)");
}
static void linger_cut_by_level_flip() {
    if (!makeVideoAlertTheme()) { expect(false, "linger_cut_by_level_flip: theme loads"); return; }
    const v2draw::Assets as = vidAssets();
    v2esc::Detector esc;
    Harness h; h.r.setAssets(&as); h.r.begin(&vidAlertTh, &vidAlertTh); h.r.go(idx(vidAlertTh, "scan"));
    h.scan.alert = alertOf(ui::CONF_MED, 3000);
    h.r.present(h.c(), 5000, false, -1, -1, false, esc); h.drain();
    h.scan.alert = alertOf(ui::CONF_HIGH, 3016);                    // the MED block hidden by its mode, the alert still on
    h.r.present(h.c(), 5016, false, -1, -1, false, esc); h.drain();
    const int d = diffs(h.inc, freshFrame(alertOf(ui::CONF_HIGH, 3016), 5016, as));
    expect(!h.r.lingering() && d == 0, "linger_cut_by_level_flip: MED -> HIGH starts no linger; the HIGH frame equals a fresh one (" + std::to_string(d) + " px differ)");
}

// Review fix 1: the device saturates the alert's age at 60000 ms; a held alert's video still runs on (its own clock).
static int loScreenBlock(const v2run::Runner& r) {
    const v2theme::Screen& sc = vidAlertTh.screens[r.screen()];
    for (int i = 0; i < sc.n; ++i) if (sc.first + i == loBlock()) return i;
    return -1;
}
static void video_runs_past_age_cap() {
    if (!makeVideoAlertTheme()) { expect(false, "video_runs_past_age_cap: theme loads"); return; }
    const v2draw::Assets as = vidAssets();
    Harness h; h.r.setAssets(&as); h.r.begin(&vidAlertTh, &vidAlertTh); h.r.go(idx(vidAlertTh, "scan"));
    v2esc::Detector esc;
    h.scan.alert = alertOf(ui::CONF_LOW, 1000);
    h.r.present(h.c(), 5000, false, -1, -1, false, esc); h.drain();
    h.scan.alert.age = 60000;                                   // pinned at the cap from here on
    h.r.present(h.c(), 70000, false, -1, -1, false, esc); h.drain();
    const std::vector<uint16_t> a = h.inc;
    const int i = loScreenBlock(h.r);
    const uint32_t m0 = i >= 0 ? h.r.state(i).videoMs : 0;
    h.r.present(h.c(), 70100, false, -1, -1, false, esc); h.drain();
    const uint32_t m1 = i >= 0 ? h.r.state(i).videoMs : 0;
    int d = 0;
    for (int y = kLoCard.y; y < kLoCard.y + kLoCard.h; ++y) for (int x = kLoCard.x; x < kLoCard.x + kLoCard.w; ++x) d += a[(size_t)y * W + x] != h.inc[(size_t)y * W + x];
    expect(i >= 0 && m0 == 66000 && m1 == 66100 && d > 0, "video_runs_past_age_cap: with the age pinned at 60000 the video's clock runs on (" + std::to_string(m0) + ", " + std::to_string(m1) +
           ") and the frame changes (" + std::to_string(d) + " px)");
    h.scan.alert.active = false;                                // the out's video carries on from that clock
    h.r.present(h.c(), 70200, false, -1, -1, false, esc);
    alertfx::Play p{};
    const bool on = h.r.lingerPlay(p);
    expect(on && p.videoMs == 66100, "video_runs_past_age_cap: the out starts from the video's own clock (" + std::to_string(p.videoMs) + ")");
}
// Review fix 3: an out belongs to its screen and its assets: enter (go), begin and setAssets end it.
static bool lingerRig(Harness& h, const v2draw::Assets& as, v2esc::Detector& esc, uint16_t age) {
    h.r.setAssets(&as); h.r.begin(&vidAlertTh, &vidAlertTh); h.r.go(idx(vidAlertTh, "scan"));
    h.scan.alert = alertOf(ui::CONF_LOW, age);
    h.r.present(h.c(), 5000, false, -1, -1, false, esc); h.drain();
    h.scan.alert.active = false;
    h.r.present(h.c(), 5016, false, -1, -1, false, esc); h.drain();
    return h.r.lingering();
}
static void linger_cleared_by_enter_begin_assets() {
    if (!makeVideoAlertTheme()) { expect(false, "linger_cleared: theme loads"); return; }
    const v2draw::Assets as = vidAssets(), other = vidAssets();
    v2esc::Detector esc;
    { Harness h; const bool on = lingerRig(h, as, esc, 3000); h.r.go(idx(vidAlertTh, "menu"));
      expect(on && !h.r.lingering(), "linger_cleared: a screen change (enter) ends the out"); }
    { Harness h; const bool on = lingerRig(h, as, esc, 3000); h.r.begin(&vidAlertTh, &vidAlertTh);
      expect(on && !h.r.lingering(), "linger_cleared: begin (a theme reload) ends the out"); }
    { Harness h; const bool on = lingerRig(h, as, esc, 3000); h.r.setAssets(&other);
      alertfx::Play p{};
      expect(on && !h.r.lingering() && !h.r.lingerPlay(p), "linger_cleared: setAssets ends the out (it held the old assets' video)"); }
}
// Review fix 3 / Focus 2: the skip tap from an out that began during the in.
static void linger_skip_after_dismiss_in_in() {
    if (!makeVideoAlertTheme()) { expect(false, "linger_skip_in_in: theme loads"); return; }
    const v2draw::Assets as = vidAssets();
    v2esc::Detector esc;
    Harness h;
    const bool on = lingerRig(h, as, esc, 300);
    alertfx::Play p{};
    const bool t724 = h.r.lingerPlay(p) && p.t == 724;
    uieng::HitList hl; h.r.hits(hl, false);
    const uieng::Hit* sk = firstAt(hl, kLoCard.x + kLoCard.w / 2, kLoCard.y + kLoCard.h / 2);
    uieng::Hit out{};
    const bool fired = sk && h.r.tapHit(sk->payload, h.c(), out);
    expect(on && t724 && sk && sk->action == uieng::Action::AlertSkipOut && hl.count > 0 && &hl.items[0] == sk && !fired && !h.r.lingering(),
           "linger_skip_in_in: dismissed during the in, the skip target is first, a tap ends the out with nothing for the device");
    h.r.present(h.c(), 5032, false, -1, -1, false, esc); h.drain();
    expect(diffs(h.inc, freshFrame(scanr::AlertScene{}, 5032, as)) == 0, "linger_skip_in_in: the rect repaints as the no-alert screen");
}

// ---- GRIMOIRE: the seal block in the runner (one seal::State and v2seal::Feed per runner, fed once per present) ----
static v2theme::Theme sealT;
static const v2theme::Rect16 kSealR = {136, 56, 208, 208};
static bool makeSeal() {
    return loadWithScan(sealT, "{\"engine\":\"scan\",\"blocks\":["
        "{\"type\":\"count\",\"rect\":[364,52,100,68],\"source\":\"wifi.count\",\"on_tap\":\"filter:wifi\"},"
        "{\"type\":\"seal\",\"rect\":[136,56,208,208]},{\"include\":\"bars\"}]}");
}
struct SealH : ScanH {
    scanr::SealNode rows[12];
    explicit SealH(int live) : ScanH(sealT) {
        scan.fx.on = false;
        for (int i = 0; i < 12; ++i) rows[i] = scanr::SealNode{{0x10, 0x20, (uint8_t)(i + 1)}, true, 2};
        scan.sealNodes = live ? rows : nullptr; scan.nSealNodes = live;
        if (!live) scan.nBlips = 0;
    }
    void at(uint32_t t) { scan.now = t; for (int i = 0; i < scan.nBlips; ++i) blips[i].lastSeen = t - 500; present(); }
    // The pending frame touches the seal's rect (rows, when there are no regions, count as touching).
    bool sealDirty() {
        uieng::Rect rg[12];
        const int n = r.regions(rg, 12);
        if (!r.pending()) return false;
        if (n == 0) return true;
        for (int i = 0; i < n; ++i)
            if (rg[i].x < kSealR.x + kSealR.w && kSealR.x < rg[i].x + rg[i].w && rg[i].y < kSealR.y + kSealR.h && kSealR.y < rg[i].y + rg[i].h) return true;
        return false;
    }
};
static bool sameState(const seal::State& a, const seal::State& b) { return memcmp(&a, &b, sizeof a) == 0; }
static bool embersAlive(const seal::State& s) { for (const auto& e : s.embers) if (e.life) return true; return false; }

static void seal_repaints_on_its_tick() {
    SealH h(12);
    h.at(5000); h.drain();
    h.at(5010);
    const bool clean = !h.sealDirty();
    h.drain();
    h.at(5080);
    const bool dirty = h.sealDirty();
    h.drain();
    expect(clean, "seal_repaints_on_its_tick: two presents 10 ms apart (one tick): the seal rect is clean the second time");
    expect(dirty, "seal_repaints_on_its_tick: 70 ms later (the next 66 ms tick) it is dirty");
    bool equal = h.inc == h.full();
    int repaints = 0;
    for (uint32_t t = 5096; t < 6096; t += 16) {   // one second of 16 ms presents
        h.at(t);
        repaints += h.sealDirty();
        h.drain();
        if (h.inc != h.full()) { equal = false; printf("    seal frame at %u: incremental != full\n", t); break; }
    }
    printf("    seal: %d repaints in 1 s of 16 ms presents\n", repaints);
    expect(repaints >= 13 && repaints <= 16, "seal_repaints_on_its_tick: live, it repaints about 15 times a second, not every present");
    expect(equal, "seal_repaints_on_its_tick: the region-composed frames equal a full compose");
}

static void seal_still_when_seeking() {
    SealH h(0);
    h.at(5000); h.drain();
    bool clean = true;
    for (uint32_t t = 6000; t <= 10000; t += 1000) { h.at(t); clean &= !h.sealDirty(); h.drain(); }
    expect(clean, "seal_still_when_seeking: no nodes, no contacts: presents 1 s apart leave the seal rect clean");
    expect(h.r.sealState().seeking, "seal_still_when_seeking: the state is seeking");
}

static void seal_state_resets_on_enter_and_theme() {
    const seal::State fresh{};
    auto live = [](SealH& h) { for (uint32_t t = 5000; t <= 7000; t += 66) { h.at(t); h.drain(); } };
    {   SealH h(12);
        live(h);
        const bool warm = embersAlive(h.r.sealState()) && !sameState(h.r.sealState(), fresh);
        h.r.go(sealT.screenFor(v2theme::C_MENU));
        h.r.back();
        expect(warm && h.r.sealState().started == false && sameState(h.r.sealState(), fresh),
               "seal_state_resets_on_enter_and_theme: 12 live (embers alive), leave Scan and enter again: a fresh seal::State"); }
    {   SealH h(12);
        live(h);
        h.r.begin(&sealT, &builtin);
        expect(sameState(h.r.sealState(), fresh), "seal_state_resets_on_enter_and_theme: a theme loaded (begin): a fresh seal::State"); }
    {   SealH h(12);
        live(h);
        const bool warm = embersAlive(h.r.sealState());
        h.scan.theme = (uint8_t)((h.scan.theme + 1) % 10);   // a palette change
        h.at(7066);
        seal::State want{};
        v2seal::Feed f{};
        v2seal::feed(f, want, h.scan, 7066);
        expect(warm && sameState(h.r.sealState(), want),
               "seal_state_resets_on_enter_and_theme: a palette change: the state is a fresh seal::State stepped once (no old embers)"); }
}

// ---- EM3RITUS: the living parts in the runner (one v2em3::State per runner, stepped once per tick) ----
static v2theme::Theme em3T;
static bool makeEm3() {
    return loadWithScan(em3T, "{\"engine\":\"scan\",\"blocks\":[{\"type\":\"em3\",\"part\":\"scan\",\"rect\":[0,0,480,320]},"
        "{\"type\":\"alert\",\"rect\":[110,214,260,74],\"rite\":\"sigil\",\"when\":\"scan.alert.low\"},"
        "{\"type\":\"alert\",\"rect\":[110,214,260,74],\"rite\":\"sigil\",\"when\":\"scan.alert.med\"},"
        "{\"type\":\"alert\",\"rect\":[0,0,480,320],\"rite\":\"sigil\",\"when\":\"scan.alert.high\"}]}");
}
struct Em3H : ScanH {
    scanr::SealNode rows[12];
    bool down = false; int px = -1, py = -1;
    Em3H() : ScanH(em3T) {
        for (int i = 0; i < 12; ++i) rows[i] = scanr::SealNode{{0x10, 0x20, (uint8_t)(i + 1)}, true, 2};
        scan.sealNodes = rows; scan.nSealNodes = 12;
    }
    void at(uint32_t t) { scan.now = t; for (int i = 0; i < scan.nBlips; ++i) blips[i].lastSeen = t - 500; r.present(c(), t, down, px, py, false, esc); }
    // One tick: true when what the regions repainted is the whole picture.
    bool tick(uint32_t& t) { t += 66; at(t); drain(); return inc == full(); }
    const uieng::Hit* find(uieng::HitList& h, int x, int y) {
        r.hits(h, false);
        for (int i = 0; i < h.count; ++i) { const auto& q = h.items[i].rect; if (x >= q.x && x < q.x + q.w && y >= q.y && y < q.y + q.h) return &h.items[i]; }
        return nullptr;
    }
    bool tapAt(int x, int y, uieng::Hit& out) { uieng::HitList h; const uieng::Hit* p = find(h, x, y); return p && r.tapHit(p->payload, c(), out); }
};
static void em3_frames_and_menu() {
    Em3H h; uint32_t t = 5000; bool same = true;
    h.at(t); h.drain(); same = h.inc == h.full();
    for (int i = 0; i < 70; ++i) { if (i % 9 == 0) ++h.scan.wifi; same = h.tick(t) && same; }
    expect(same, "em3: the repainted regions are the whole picture");
    uieng::HitList hl; uieng::Hit out;
    expect(h.find(hl, 240, 214) && hl.count == 1, "em3: Scan's only touch area is the sigil");
    expect(!h.find(hl, 20, 40), "em3: nothing else on Scan answers");
    expect(!h.tapAt(240, 214, out), "em3: opening the menu asks nothing of the device");
    for (int i = 0; i < 20; ++i) same = h.tick(t) && same;
    expect(h.r.em3State().look.open == 5 && h.r.em3State().look.pop == 8, "em3: the menu is open");
    h.find(hl, 0, 0); expect(hl.count == 10, "em3: eight symbols, the sigil and the rest of the screen answer");
    h.down = true; h.px = 315; h.py = 85; same = h.tick(t) && same;
    expect(h.r.em3State().look.pick == 1, "em3: the touched symbol lights"); h.down = false;
    expect(same, "em3: the menu's regions are the whole picture too");
    expect(h.tapAt(240, 160, out) == false && !h.r.em3State().menu, "em3: the sigil closes it");
    same = h.tick(t); expect(same && h.r.em3State().look.open == 0, "em3: and Scan is back whole");
    h.tapAt(240, 214, out); h.tick(t);
    expect(!h.tapAt(5, 5, out) && !h.r.em3State().menu, "em3: a touch beside the ring closes it");
    h.tapAt(240, 214, out); h.tick(t);
    expect(!h.tapAt(240, 54, out) && !h.r.em3State().menu && h.r.screen() == em3T.screenFor(v2theme::C_SCAN), "em3: SCAN on Scan only closes it");
    h.tapAt(240, 214, out); h.tick(t);
    expect(h.tapAt(315, 85, out) && out.action == uieng::Action::Nav && out.payload == (int)v2theme::C_CODEX && h.r.screen() == em3T.screenFor(v2theme::C_CODEX),
           "em3: CODEX opens Codex through the router");
    expect(!h.r.em3State().menu, "em3: the menu is closed on the new screen");
    h.r.back(); expect(h.r.screen() == em3T.screenFor(v2theme::C_SCAN), "em3: back returns to Scan");
    expect(h.r.em3State().look.nodes == 12, "em3: the daemon stays awake across screens");
}
static void em3_alert() {
    Em3H h; uint32_t t = 5000; uieng::Hit out; h.at(t); h.drain();
    for (int i = 0; i < 60; ++i) h.tick(t);
    h.tapAt(240, 214, out); for (int i = 0; i < 10; ++i) h.tick(t);
    h.scan.alert = alertOf(ui::CONF_HIGH, 0);
    const uint32_t t0 = t; bool same = true;
    for (int i = 0; i < 60; ++i) { h.scan.alert.age = t + 66 - t0; same = h.tick(t) && same; if (!same) { printf("    alert frame at age %u differs\n", (unsigned)h.scan.alert.age); break; } }
    expect(!h.r.em3State().menu, "em3_alert: a HIGH alert closes the menu");
    expect(same, "em3_alert: the regions are the whole picture");
    long px = 0; uieng::Rect rg[12]; h.scan.alert.age += 66; t += 66; h.at(t); const int n = h.r.regions(rg, 12); for (int i = 0; i < n; ++i) px += rg[i].w * rg[i].h; h.drain();
    expect(n > 0 && px < 40000, "em3_alert: settled, only the fire repaints");
    h.scan.alert.active = false; same = true; for (int i = 0; i < 10; ++i) same = h.tick(t) && same;
    expect(same && h.r.em3State().look.hue == 0, "em3_alert: dismissed, the daemon turns green again");
}

int main() {
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    if (!v2builtin::load(builtin, scratch.data(), scratch.size())) { printf("  FAIL builtin load\n"); return 1; }
    pal::setTheme(pal::TH_UMBRAVOX);
    runner_tests(); escape_tests(); boot_choice_tests();
    if (!makeEm3()) { printf("  FAIL em3 theme load\n"); return 1; }
    em3_frames_and_menu(); em3_alert();
    if (!makeBlocks()) { printf("  FAIL blocks theme load\n"); return 1; }
    alert_tap_dismisses(); alert_high_tap_anywhere(); alert_dirty_settled(); alert_seance_settled(); alert_modes_off_when_dismissed(); alert_cancels_press(); alert_incremental_equals_full(); alert_clip_settled(); alert_plain_screen_falls_back();
    linger_after_dismiss(); linger_from_in_progress(); linger_skip_tap(); linger_cut_by_new_alert(); linger_cut_by_level_flip();
    video_runs_past_age_cap(); linger_cleared_by_enter_begin_assets(); linger_skip_after_dismiss_in_in();
    present_marks_changed_rows(); invalidate_rows_composes_only_the_band(); invalidate_rect_composes_one_region(); invalidate_rect_parts_are_regions(); incremental_equals_full(); selected_follows_screen(); pressed_flash(); hits_fallback_untouched();
    hits_block_taps_only(); v1_screen_stays_on_plain_screen(); hits_never_overflow(); tap_translation(); history_back(); go_block_only_and_back(); alert_hits_pass_through(); ring_from_1000(); stale_tap_refused();
    if (!makeStage3()) { printf("  FAIL stage-3 themes load\n"); return 1; }
    incremental_equals_full_builtin(); incremental_equals_full_moved(); sweep_only_marks_wedge(); counts_mark_tile(); regions_cap();
    pending_then_marks_rows(); fallback_flip_repaints(); tap_translation_scan(); back_skips_detail(); device_loop_completes_frames(); scene_clock_signs();
    if (!makeOverlap()) { printf("  FAIL overlap theme load\n"); return 1; }
    entry_composes_once(); regions_never_cost_more_than_rows(); entry_shown();
    incremental_equals_full_lists(); one_row_marks_row(); page_then_drag(); disabled_page_does_nothing(); offset_after_shrink(); filter_cells_selected(); device_loop_lists();
    {   char why[96] = "";
        if (!v2lfix::loadEngines(OF, {{"omens", v2omf::omensTouchBlocks()}, {"files", v2omf::filesTouchBlocks()}}, why)) { printf("  FAIL omens/files theme: %s\n", why); return 1; } }
    {   char why[96] = "";
        const std::string mdBlocks = "{\"type\":\"value\",\"rect\":[8,60,200,10],\"source\":\"mesh.title\"},"
                                      "{\"type\":\"value\",\"rect\":[8,76,200,10],\"source\":\"mesh.hint\"},"
                                      "{\"type\":\"para\",\"rect\":[8,100,464,120],\"source\":\"mesh.lines\",\"scale\":1,\"text_x\":4,\"line_h\":22,\"lines\":4}";
        if (!v2lfix::loadEngines(MD, {{"mesh", mdBlocks}}, why)) { printf("  FAIL mesh theme: %s\n", why); return 1; } }
    {   char why[96] = "";
        const char* dmBlocks = "{\"type\":\"map\",\"rect\":[328,52,144,168]}";
        if (!v2lfix::loadEngines(DM, {{"domain", dmBlocks}}, why)) { printf("  FAIL domain theme: %s\n", why); return 1; } }
    map_block_signs_scene();
    {   char why[96] = "";
        const char* dcBlocks = "{\"type\":\"chart\",\"rect\":[8,224,464,44]},{\"type\":\"text\",\"rect\":[60,60,100,20],\"text\":\"BAND\",\"ink\":\"band\"}";
        if (!v2lfix::loadEngines(DC, {{"detail", dcBlocks}}, why)) { printf("  FAIL detail theme: %s\n", why); return 1; } }
    chart_block_signs_scene();
    {   char why[96] = "";
        const std::string atBlocks = "{\"type\":\"value\",\"rect\":[8,60,200,10],\"source\":\"attune.card0.title\"},"
                                      "{\"type\":\"value\",\"rect\":[8,76,200,10],\"source\":\"attune.card0.value\"}";
        if (!v2lfix::loadEngines(AT, {{"attune", atBlocks}}, why)) { printf("  FAIL attune theme: %s\n", why); return 1; } }
    attune_text_once();
    {   char why[96] = "";
        const std::string asBlocks = "{\"type\":\"value\",\"rect\":[8,60,200,10],\"source\":\"aspect.card0.title\"},"
                                      "{\"type\":\"value\",\"rect\":[8,76,200,10],\"source\":\"aspect.card0.value\"}";
        if (!v2lfix::loadEngines(AS, {{"aspect", asBlocks}}, why)) { printf("  FAIL aspect theme: %s\n", why); return 1; } }
    aspect_text_once();
    mesh_one_page_text_per_present(); idle_present_throttled();
    hidden_blocks_have_no_taps(); alert_test_moves_to_scan(); detail_survives_evict(); page_in_detail(); detail_page_step(); window_rows_in_mode();
    if (!makeEngineMenu()) { printf("  FAIL engine menu theme load\n"); return 1; }
    if (!makeEngineDetail()) { printf("  FAIL engine detail theme load\n"); return 1; }
    menu_tiles_navigate(); palette_change_repaints(); detail_actions(); detail_goes_gone(); clients_shrink_under_offset(); detail_back_origins();
    palette_change_repaints_idle();
    if (!makeEngineAttune()) { printf("  FAIL engine attune theme load\n"); return 1; }
    attune_actions(); attune_tab_selected(); attune_tab_clamped(); stale_card_tap_after_flip(); attune_taps_match_v1();
    if (!makeEngineAspect()) { printf("  FAIL engine aspect theme load\n"); return 1; }
    aspect_actions(); aspect_editor_open_taps(); aspect_tab_selected();
    if (!makeTouchpad()) { printf("  FAIL touchpad themes load\n"); return 1; }
    touchpad_moved(); touchpad_marks_pad_only(); touchpad_rect_cases(); pad_rect_fallback();
    aspect_taps_match_v1(); navigation();
    if (!makeSeal()) { printf("  FAIL seal theme load\n"); return 1; }
    seal_repaints_on_its_tick(); seal_still_when_seeking(); seal_state_resets_on_enter_and_theme();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
