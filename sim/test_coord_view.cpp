// Coordinator screen model (ui/coord_view.h): node slots, sighting history, activity level, loss percent.
#include "../ui/coord_view.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace cview;

static void mac(uint8_t m[6], uint8_t id) { for (int i = 0; i < 6; ++i) m[i] = (uint8_t)(0x10 * (i + 1) + id); }

static void activity_rises_and_halves(uint32_t t) {
    Activity a;
    a.feed(0, t);
    assert(a.level() == 0);
    a.feed(10, t);
    assert(a.level() == 80);
    a.feed(10, t + 4000);
    assert(a.level() == 40);
    a.feed(110, t + 4000);
    assert(a.level() == 255);
}

static void counters_going_backwards_count_as_zero() {
    Activity a; History h;
    uint32_t t = 5000;
    a.feed(500, t); h.feed(500, t);
    a.feed(510, t); h.feed(510, t);
    const uint8_t lv = a.level(); const uint16_t cur = h.at(h.count() - 1);
    assert(lv == 80 && cur == 10);
    a.feed(20, t); h.feed(20, t);
    assert(a.level() == lv);
    assert(h.at(h.count() - 1) == cur);
    a.feed(25, t); h.feed(25, t);
    assert(h.at(h.count() - 1) == cur + 5);
    assert(a.level() == lv + 40);
}

static void history_buckets(uint32_t t0) {
    History h;
    assert(h.count() == 0 && h.peak() == 0);
    h.feed(100, t0);
    h.feed(103, t0 + 1000);
    h.feed(110, t0 + 61000);
    assert(h.count() == 2);
    assert(h.at(0) == 3 && h.at(1) == 7);
    assert(h.peak() == 7);
    uint32_t f = 110;
    for (int m = 2; m <= 31; ++m) h.feed(f, t0 + 61000 + (uint32_t)(m - 1) * 60000);
    assert(h.count() == 30);
    assert(h.at(0) == 0);
    // a 5 minute silent gap adds 5 zero buckets (the old current bucket closes, 4 more empties, plus the new current)
    History g;
    g.feed(0, t0); g.feed(4, t0 + 10);
    g.feed(4, t0 + 5 * 60000 + 20);
    assert(g.count() == 6);
    assert(g.at(0) == 4 && g.at(1) == 0 && g.at(5) == 0);
}

static void slots_are_stable_per_mac() {
    SlotMap s;
    uint8_t m[14][6];
    for (int i = 0; i < 14; ++i) mac(m[i], (uint8_t)i);
    for (int i = 0; i < 12; ++i) assert(s.slotFor(m[i], true) == i);   // 12 MACs, 12 distinct slots
    assert(s.slotFor(m[0], true) == 0);
    assert(s.slotFor(m[12], true) == -1);                               // all 12 live: no room
    assert(s.slotFor(m[2], false) == 2);
    assert(s.slotFor(m[12], true) == 2);                                // a lost node's slot is taken
    assert(s.slotFor(m[2], true) == -1);
    assert(s.slotFor(m[12], true) == 2);
    assert(s.slotFor(m[5], false) == 5);
    assert(s.slotFor(m[2], true) == 5);
}

static void loss_pct() {
    assert(lossPct(0, 0) == 0);
    assert(lossPct(90, 10) == 10);
    assert(lossPct(0, 5) == 100);
}

int main() {
    activity_rises_and_halves(1000);
    activity_rises_and_halves(0xFFFFF000u);
    counters_going_backwards_count_as_zero();
    history_buckets(1000);
    history_buckets(0xFFFFF000u);
    slots_are_stable_per_mac();
    loss_pct();
    std::puts("test_coord_view OK");
    return 0;
}
