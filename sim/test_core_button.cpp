// The screenless core's BOOT button (device/core_button.h): a short press opens the pairing window and
// node enrolment, a long hold forgets every bond, and contact bounce never counts as a press.
#include "../device/core_button.h"
#include <cassert>
#include <cstdio>
#include <vector>

using corebutton::Button;
using corebutton::Event;

// Feed a level held for `ms` milliseconds, one sample per ms, from `t`; collect every event.
static void hold(Button& b, bool pressed, uint32_t& t, uint32_t ms, std::vector<Event>& got) {
    for (uint32_t i = 0; i < ms; ++i, ++t) {
        const Event e = corebutton::update(b, pressed, t);
        if (e != corebutton::NONE) got.push_back(e);
    }
}
// A primed button (released at boot) at time t.
static Button primed(uint32_t& t, std::vector<Event>& got) {
    Button b;
    hold(b, false, t, 100, got);
    return b;
}

static void short_press_opens() {
    uint32_t t = 1000; std::vector<Event> got;
    Button b = primed(t, got);
    hold(b, true, t, 200, got);
    assert(got.empty());                       // nothing until release
    hold(b, false, t, 100, got);
    assert(got.size() == 1 && got[0] == corebutton::OPEN);
}

static void bounce_is_ignored() {
    uint32_t t = 1000; std::vector<Event> got;
    Button b = primed(t, got);
    for (int i = 0; i < 5; ++i) { hold(b, true, t, 10, got); hold(b, false, t, 50, got); }
    hold(b, true, t, corebutton::DEBOUNCE_MS - 1, got);
    hold(b, false, t, 200, got);
    assert(got.empty());
}

static void chatter_on_a_real_press_counts_once() {
    uint32_t t = 1000; std::vector<Event> got;
    Button b = primed(t, got);
    hold(b, true, t, 3, got); hold(b, false, t, 2, got); hold(b, true, t, 4, got); hold(b, false, t, 1, got);
    hold(b, true, t, 300, got);
    hold(b, false, t, 3, got); hold(b, true, t, 2, got);
    hold(b, false, t, 200, got);
    assert(got.size() == 1 && got[0] == corebutton::OPEN);
}

static void long_hold_forgets_once_while_held() {
    uint32_t t = 1000; std::vector<Event> got;
    Button b = primed(t, got);
    hold(b, true, t, corebutton::FORGET_MS - 10, got);
    assert(got.empty());
    hold(b, true, t, 2000, got);               // fires while still held, once
    assert(got.size() == 1 && got[0] == corebutton::FORGET);
    hold(b, false, t, 200, got);               // the release is not also a short press
    assert(got.size() == 1);
}

static void middle_hold_does_nothing() {
    uint32_t t = 1000; std::vector<Event> got;
    Button b = primed(t, got);
    hold(b, true, t, 2500, got);
    hold(b, false, t, 200, got);
    assert(got.empty());
}

static void press_limit_is_under_one_second() {
    {
        uint32_t t = 1000; std::vector<Event> got;
        Button b = primed(t, got);
        hold(b, true, t, corebutton::PRESS_MAX_MS - 1, got);
        hold(b, false, t, 100, got);
        assert(got.size() == 1 && got[0] == corebutton::OPEN);
    }
    {
        uint32_t t = 1000; std::vector<Event> got;
        Button b = primed(t, got);
        hold(b, true, t, corebutton::PRESS_MAX_MS, got);
        hold(b, false, t, 100, got);
        assert(got.empty());
    }
}

static void held_at_boot_is_ignored_until_released() {
    uint32_t t = 1000; std::vector<Event> got;
    Button b;
    hold(b, true, t, 8000, got);               // held through boot (or stuck): no forget, no open
    hold(b, false, t, 200, got);
    assert(got.empty());
    hold(b, true, t, 100, got);
    hold(b, false, t, 100, got);               // the next real press works
    assert(got.size() == 1 && got[0] == corebutton::OPEN);
}

static void works_across_the_millis_wrap() {
    uint32_t t = 0xFFFFFFFFu - 150; std::vector<Event> got;
    Button b = primed(t, got);                 // t now 50 ms before the wrap
    hold(b, true, t, 200, got);
    hold(b, false, t, 100, got);
    assert(got.size() == 1 && got[0] == corebutton::OPEN);
    got.clear();
    t = 0xFFFFFFFFu - 2000;
    hold(b, false, t, 100, got);
    hold(b, true, t, corebutton::FORGET_MS + 100, got);
    assert(got.size() == 1 && got[0] == corebutton::FORGET);
}

static void forget_uses_the_bridge_hold_time() {
    static_assert(corebutton::FORGET_MS == bridgeauth::FORGET_HOLD_MS, "one hold time");
    static_assert(corebutton::PRESS_MAX_MS == 1000 && corebutton::DEBOUNCE_MS == 30, "brief's values");
}

int main() {
    short_press_opens();
    bounce_is_ignored();
    chatter_on_a_real_press_counts_once();
    long_hold_forgets_once_while_held();
    middle_hold_does_nothing();
    press_limit_is_under_one_second();
    held_at_boot_is_ignored_until_released();
    works_across_the_millis_wrap();
    forget_uses_the_bridge_hold_time();
    std::puts("test_core_button: all ok");
    return 0;
}
