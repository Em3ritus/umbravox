// Host test for ui/v2/runner.h, ui/v2/escape.h and ui/v2/boot_choice.h: which theme
// screen is current, the firmware-owned way out (a still 3 s hold), and which theme
// a boot loads. Built with ASan/UBSan.
#include "../ui/v2/runner.h"
#include "../ui/v2/escape.h"
#include "../ui/v2/boot_choice.h"
#include "../ui/v2/builtin.h"
#include "../ui/input_events.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using uinav::Screen;

static int fails = 0, checks = 0;
static void expect(bool c, const char* m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m); } else printf("  ok   %s\n", m); }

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
    expect(!r.onBuiltin() && r.classic() == Screen::Files && &r.theme() == &sd, "runner_starts_at_start: files");

    uinav::Router router;
    router.dispatch(*slot(uieng::scanHits(480, 320, uieng::HitCtx{}), "nav-menu"));
    r.follow(router.screen());
    expect(r.classic() == Screen::Menu && r.screen() == sd.screenFor(v2theme::C_MENU), "runner_follows_router: menu");
    r.follow(Screen::Detail);
    expect(r.classic() == Screen::Detail, "runner_follows_router: detail");

    r.escape();
    expect(r.onBuiltin() && r.classic() == Screen::Menu && &r.theme() == &builtin, "escape_goes_to_builtin_menu");
    r.escape();
    expect(r.onBuiltin() && r.classic() == Screen::Menu, "escape_goes_to_builtin_menu: twice stays");

    v2run::Runner b;
    b.begin(&builtin, &builtin);
    expect(b.onBuiltin() && b.classic() == Screen::Scan, "runner_on_builtin: starts at scan");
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

int main() {
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    if (!v2builtin::load(builtin, scratch.data(), scratch.size())) { printf("  FAIL builtin load\n"); return 1; }
    runner_tests(); escape_tests(); boot_choice_tests();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
