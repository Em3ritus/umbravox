// Grimoire seal state (ui/seal_present.h): node flares, lost slots, rotation, embers, seeking.
#include "../ui/seal_present.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include <cstring>

using namespace cview;

static CoordView view() { CoordView v; memset(&v, 0, sizeof v); v.assigned = true; return v; }
static void put(CoordView& v, int slot, uint32_t reports, bool live = true) {
    NodeView& n = v.nodes[v.nNodes++];
    memset(&n, 0, sizeof n);
    n.slot = (uint8_t)slot; n.reports = reports; n.live = live;
}

static void report_flares_then_fades(uint32_t t0) {
    seal::State s;
    CoordView v = view(); put(v, 3, 5);
    seal::step(s, v, 0, t0);
    assert(s.present[3] && s.flare[3] == 0);       // first sighting: no flare
    seal::step(s, v, 0, t0 + 100);
    assert(s.flare[3] == 0);                       // unchanged: no flare
    v = view(); put(v, 3, 6);
    seal::step(s, v, 0, t0 + 200);
    assert(s.flare[3] == 1000);
    seal::step(s, v, 0, t0 + 800);
    assert(s.flare[3] >= 490 && s.flare[3] <= 510);
    seal::step(s, v, 0, t0 + 1400);
    assert(s.flare[3] == 0);
}

static void slot_taken_by_new_mac_is_first_sighting() {
    seal::State s;
    CoordView v = view(); put(v, 2, 10);
    memset(v.nodes[0].mac, 0xAA, 6);
    seal::step(s, v, 0, 1000);
    v = view(); put(v, 2, 50);
    memset(v.nodes[0].mac, 0xBB, 6);
    seal::step(s, v, 0, 1050);
    assert(s.flare[2] == 0 && s.lastReports[2] == 50);
    v.nodes[0].reports = 51;
    seal::step(s, v, 0, 1100);
    assert(s.flare[2] == 1000);
}

static void lost_goes_cold_and_relights() {
    seal::State s;
    CoordView v = view(); put(v, 1, 1, false);
    seal::step(s, v, 0, 1000);
    assert(s.present[1] && s.lost[1]);
    v = view(); put(v, 1, 1, true);
    seal::step(s, v, 0, 1100);
    assert(s.present[1] && !s.lost[1]);
    assert(!s.present[2] && !s.lost[2]);
    v = view();
    seal::step(s, v, 0, 1200);
    assert(!s.present[1] && !s.lost[1]);
}

static CoordView nlive(int n) { CoordView v = view(); for (int i = 0; i < n; i++) put(v, i, 1); return v; }
static void rotation_speeds_with_power() {
    const int act[2] = {0, 255}, live[2] = {0, 12};
    for (int k = 0; k < 2; ++k) {
        seal::State s;
        CoordView v = nlive(live[k]);
        uint32_t t = 7000;
        seal::step(s, v, (uint8_t)act[k], t);
        const uint16_t o0 = s.rotOuter, i0 = s.rotInner;
        for (int i = 0; i < 20; ++i) { t += 50; seal::step(s, v, (uint8_t)act[k], t); }
        const int outer = (s.rotOuter - o0) & 1023;
        const int inner = (i0 - s.rotInner) & 1023;
        const int want = 8 + seal::power((uint8_t)live[k], (uint8_t)act[k]) / 8;
        if (live[k] < 12) assert(outer >= want - 1 && outer <= want + 1);
        else assert(outer > want + 1);   // 12 live: final form, the outer ring is speeding up (final_form_ring_goes_red_and_fast)
        assert(inner >= want / 2 - 1 && inner <= want / 2 + 1);
        assert(s.rotOuter < 1024 && s.rotInner < 1024);
    }
}

static void embers_follow_activity() {
    seal::State s;
    CoordView v = view();
    uint32_t t = 1000;
    for (int i = 0; i < 60; ++i, t += 50) seal::step(s, v, 0, t);
    assert(seal::liveEmbers(s) == 0);
    for (int i = 0; i < 30; ++i, t += 50) seal::step(s, v, 255, t);
    assert(seal::liveEmbers(s) >= 10);
    int ei = -1;
    for (int i = 0; i < seal::EMBER_N; ++i) if (s.embers[i].life > 300) { ei = i; break; }
    assert(ei >= 0);
    const int16_t y0 = s.embers[ei].y;
    seal::step(s, v, 255, t); t += 50;
    seal::step(s, v, 255, t); t += 50;
    assert(s.embers[ei].life && s.embers[ei].y < y0);
    for (int i = 0; i < 70; ++i, t += 50) seal::step(s, v, 0, t);  // 3.5 s (big embers live 3 s)
    assert(seal::liveEmbers(s) == 0);
}

static void seeking_is_still() {
    seal::State s;
    CoordView v = view(); put(v, 0, 1);
    uint32_t t = 500;
    seal::step(s, v, 255, t);
    for (int i = 0; i < 30; ++i) { t += 50; seal::step(s, v, 255, t); }
    assert(!s.seeking && seal::liveEmbers(s) > 0);
    v.assigned = false; v.nodes[0].reports = 2;
    const uint16_t o = s.rotOuter, in = s.rotInner;
    for (int i = 0; i < 30; ++i) { t += 50; seal::step(s, v, 255, t); }
    assert(s.seeking && s.rotOuter == o && s.rotInner == in);
    assert(s.flare[0] == 0 && seal::liveEmbers(s) == 0);
    v.assigned = true;                              // leaving seeking: no burst of flares
    t += 50; seal::step(s, v, 255, t);
    assert(!s.seeking && s.flare[0] == 0);
}

static void twelve_nodes_present() {
    CoordView v = view();
    for (int i = 0; i < 12; i++) put(v, i, 1);
    seal::State st;
    seal::step(st, v, 0, 1000);
    int n = 0;
    for (int k = 0; k < 12; k++) n += st.present[k];
    assert(n == 12);
}


static void power_values() {
    assert(seal::power(0, 0) == 0 && seal::power(12, 0) == 170);
    assert(seal::power(12, 255) == 255 && seal::power(6, 0) == 85);
}

static void final_form_hold(uint32_t t) {
    seal::State s;
    seal::step(s, nlive(11), 0, t);
    assert(!s.finalForm && s.liveN == 11);
    seal::step(s, nlive(12), 0, t + 100);
    assert(s.finalForm && s.liveN == 12 && s.power == 170);
    seal::step(s, nlive(11), 0, t + 200);                 // drops at T = t+200
    assert(s.finalForm && s.belowArmed);
    seal::step(s, nlive(11), 0, t + 200 + 4999);
    assert(s.finalForm);
    seal::step(s, nlive(11), 0, t + 200 + 5000);
    assert(!s.finalForm && !s.belowArmed);
    seal::step(s, nlive(12), 0, t + 6000);                // back to 12, then dip and return inside 5 s
    seal::step(s, nlive(11), 0, t + 6100);
    seal::step(s, nlive(12), 0, t + 9000);
    assert(s.finalForm && !s.belowArmed);
    seal::step(s, nlive(11), 0, t + 9100);                // re-armed from the new drop
    seal::step(s, nlive(11), 0, t + 9100 + 4999);
    assert(s.finalForm);
}

static int dimSteps(int n, bool assigned = true) {
    seal::State s;
    int c = 0;
    for (uint32_t t = 1000; t < 11000; t += 20) {
        CoordView v = nlive(n); v.assigned = assigned;
        seal::step(s, v, 0, t);
        if (s.flickerDim) ++c;
    }
    return c;
}

// Final form (owner, 2026-12-19): the outer ring fades to red over FIN_RAMP_MS and turns up to 3x faster; fades back out.
static uint32_t outerTurn(seal::State& s, int live, uint32_t t0, uint32_t ms) {
    uint32_t moved = 0; uint16_t last = s.rotOuter;
    for (uint32_t t = t0; t < t0 + ms; t += 20) {
        seal::step(s, nlive(live), 0, t);
        moved += (uint16_t)((s.rotOuter - last) & 1023u); last = s.rotOuter;
    }
    return moved;
}
static void final_form_ring_goes_red_and_fast() {
    seal::State s;
    const uint32_t slow = outerTurn(s, 11, 1000, 4000);        // 11 live: no final form
    assert(s.finMix == 0);
    outerTurn(s, 12, 5000, seal::FIN_RAMP_MS - 100);
    assert(s.finMix > 0 && s.finMix < 255);                    // fading in, not a jump
    outerTurn(s, 12, 5000 + seal::FIN_RAMP_MS - 100, 200);
    assert(s.finMix == 255);
    const uint32_t fast = outerTurn(s, 12, 7000, 4000);
    assert(fast * 10 >= slow * 25);                             // at least 2.5x (power also rises 11 -> 12)
    outerTurn(s, 11, 11000, seal::FINAL_HOLD_MS + seal::FIN_RAMP_MS + 100);   // hold, then fade out
    assert(!s.finalForm && s.finMix == 0);
}

static void flicker() {
    assert(dimSteps(12) == 0 && dimSteps(1, false) == 0 && dimSteps(0, false) == 0);
    const int d0 = dimSteps(0), a = dimSteps(1), b = dimSteps(11);
    assert(a > 0 && b < a);
    // 0 live (owner, on the T-Display 2026-12-19: "too alive"): nearly dead, dark about 2/3 of the time, more than at 1
    // 2026-12-19 second look: darker still, so bright only ~1 span in 7
    assert(d0 > a && d0 * 100 > 500 * 78 && d0 * 100 < 500 * 95);   // 500 steps
    // flicker must not disturb the ember stream
    seal::State x, y; CoordView v1 = nlive(6), v2 = nlive(7);   // power 99 both (6 live + 42 activity, 7 live + 0)
    for (uint32_t t = 0; t < 3000; t += 20) { seal::step(x, v1, 42, t); seal::step(y, v2, 0, t); }
    assert(x.power == y.power);
    seal::State z; z.seed = x.seed; assert(x.seed == y.seed);
}


// ---- Task 4: embers, sparks ----
static void no_embers_or_sparks_at_power_0() {
    seal::State s; CoordView v = nlive(0);
    for (uint32_t t = 1000; t < 6000; t += 50) {
        seal::step(s, v, 0, t);
        assert(s.power == 0 && seal::liveEmbers(s) == 0);
        for (int i = 0; i < seal::SPARK_N; i++) assert(s.sparks[i].slot == 0xFF);
    }
}
static void embers_fill_at_full_power() {
    seal::State s; CoordView v = nlive(12);
    int peak = 0;
    for (uint32_t t = 1000; t <= 4000; t += 50) {
        seal::step(s, v, 255, t);
        const int n = seal::liveEmbers(s);
        assert(n <= seal::EMBER_N);
        if (n > peak) peak = n;
    }
    assert(seal::EMBER_N == 48 && peak >= 40);
}
static void big_ember_share() {
    seal::State s; CoordView v = nlive(12);
    int spawns = 0, big = 0;
    for (uint32_t t = 1000; spawns < 2000; t += 50) {
        seal::step(s, v, 255, t);
        for (int i = 0; i < seal::EMBER_N; i++) if (s.embers[i].life == 1000) {
            ++spawns;
            assert(s.embers[i].size >= 1 && s.embers[i].size <= 3);
            if (s.embers[i].size > 1) ++big;
        }
    }
    assert(big * 100 >= spawns * 20 && big * 100 <= spawns * 30);
}
static void big_embers_rise_slower_and_live_longer() {
    seal::State s; CoordView v = nlive(12);
    uint32_t t = 1000;
    seal::step(s, v, 255, t);
    for (int i = 0; i < 40; i++) { t += 50; seal::step(s, v, 255, t); }
    int sm = -1, bg = -1;
    for (int i = 0; i < seal::EMBER_N; i++) if (s.embers[i].life > 600) { if (s.embers[i].size == 1 && sm < 0) sm = i; if (s.embers[i].size > 1 && bg < 0) bg = i; }
    assert(sm >= 0 && bg >= 0);
    const int16_t ys = s.embers[sm].y, yb = s.embers[bg].y;
    const uint16_t ls = s.embers[sm].life, lb = s.embers[bg].life;
    t += 200; seal::step(s, v, 255, t);
    assert(s.embers[sm].life && s.embers[bg].life && s.embers[sm].size == 1 && s.embers[bg].size > 1);
    assert(ys - s.embers[sm].y > yb - s.embers[bg].y);          // small rises faster
    assert(ls - s.embers[sm].life > lb - s.embers[bg].life);    // and ages faster
}
static void sparks_only_on_live_slots_and_when_assigned() {
    seal::State s; CoordView v = nlive(8);
    v.nodes[2].live = false; v.nodes[5].live = false;
    int seen = 0; uint32_t t = 1000;
    for (int i = 0; i < 200; i++, t += 50) {
        seal::step(s, v, 255, t);
        for (int k = 0; k < seal::SPARK_N; k++) if (s.sparks[k].slot != 0xFF) {
            ++seen;
            const int sl = s.sparks[k].slot;
            assert(sl < 8 && sl != 2 && sl != 5 && s.present[sl] && !s.lost[sl] && s.sparks[k].t < 1000 + 2 * seal::SPARK_FLASH_MS);
        }
    }
    assert(seen > 0);
    v.assigned = false;                                          // seeking: none, and the old ones go
    seal::step(s, v, 255, t); t += 50;
    for (int k = 0; k < seal::SPARK_N; k++) assert(s.sparks[k].slot == 0xFF);
    for (int i = 0; i < 100; i++, t += 50) { seal::step(s, v, 255, t); for (int k = 0; k < seal::SPARK_N; k++) assert(s.sparks[k].slot == 0xFF); }
    // a slot that goes lost takes its sparks with it
    v.assigned = true;
    for (int i = 0; i < 40; i++, t += 50) seal::step(s, v, 255, t);
    for (int i = 0; i < 8; i++) v.nodes[i].live = false;
    seal::step(s, v, 255, t);
    for (int k = 0; k < seal::SPARK_N; k++) assert(s.sparks[k].slot == 0xFF);
}
static void sparks_travel_half_a_second_and_rate_follows_power() {
    seal::State s; CoordView v = nlive(12);
    uint32_t t = 1000; seal::step(s, v, 255, t);
    int k0 = -1; uint32_t born = 0;
    for (int i = 0; i < 100 && k0 < 0; i++) { t += 10; seal::step(s, v, 255, t); for (int k = 0; k < seal::SPARK_N; k++) if (s.sparks[k].slot != 0xFF) { k0 = k; born = t; } }
    assert(k0 >= 0);
    const uint8_t slot = s.sparks[k0].slot;
    uint32_t ended = 0;
    for (int i = 0; i < 100 && !ended; i++) { t += 10; seal::step(s, v, 255, t); if (s.sparks[k0].slot != slot || s.sparks[k0].t < 20) ended = t; }
    assert(ended - born >= 450 && ended - born <= 700);
    auto count = [&](int live) { seal::State q; CoordView w = nlive(live); int n = 0; for (uint32_t u = 1000; u < 11000; u += 20) { seal::step(q, w, 0, u); for (int k = 0; k < seal::SPARK_N; k++) if (q.sparks[k].slot != 0xFF && q.sparks[k].t < 40) ++n; } return n; };
    assert(count(12) > count(3) && count(3) > 0);
}

static void arrival_flash_survives_a_device_frame() {
    // The device steps every ~2 ms but draws a frame every 66 ms: the flash must span a frame period.
    for (uint32_t base : {1000u, 0xFFFFFF00u}) {
        seal::State s; CoordView v = nlive(12);
        uint32_t t = base; seal::step(s, v, 255, t);
        int k0 = -1;
        for (int i = 0; i < 400 && k0 < 0; i++) { t += 2; seal::step(s, v, 255, t); for (int k = 0; k < seal::SPARK_N; k++) if (s.sparks[k].slot != 0xFF) k0 = k; }
        assert(k0 >= 0);
        const uint8_t slot = s.sparks[k0].slot;
        uint32_t first = 0, last = 0;
        for (int i = 0; i < 600; i++) {
            t += 2; seal::step(s, v, 255, t);
            if (s.sparks[k0].slot == slot && s.sparks[k0].t >= 1000) { if (!first) first = t; last = t; }
            else if (first) break;
        }
        assert(first && last - first + 2 >= 66 && last - first + 2 <= 100);   // lasts a frame period, then ends
    }
}

static void trace_advances_only_in_final_form() {
    CoordView v; memset(&v, 0, sizeof v); v.assigned = true; v.nNodes = 12;
    for (int i = 0; i < 12; i++) { v.nodes[i].slot = (uint8_t)i; v.nodes[i].live = true; v.nodes[i].mac[0] = (uint8_t)(i + 1); }
    seal::State s; uint32_t t = 1000;
    seal::step(s, v, 0, t);
    assert(s.finalForm && s.trace == 0);
    t += 100; seal::step(s, v, 0, t);
    assert(s.trace == 100 * seal::TRACE_PER_MS);
    const uint16_t a = s.trace;
    v.nodes[11].live = false;                        // 12 -> 11 inside the hold: keeps going, no restart
    t += 100; seal::step(s, v, 0, t);
    assert(s.finalForm && s.trace == a + 100 * seal::TRACE_PER_MS);
    v.nodes[11].live = true;
    t += 100; seal::step(s, v, 0, t);
    assert(s.trace == a + 200 * seal::TRACE_PER_MS);
    for (int i = 0; i < 40; i++) { t += 100; seal::step(s, v, 0, t); }   // 4 s: wraps inside 0..TRACE_LEN-1
    assert(s.trace < seal::TRACE_LEN);
    v.assigned = false;                              // seeking: finalForm is not gated, the trace still must not advance
    const uint16_t b = s.trace;
    t += 100; seal::step(s, v, 0, t);
    assert(s.trace == b);
    v.assigned = true;
    for (int i = 0; i < 12; i++) v.nodes[i].live = false;
    t += 10; seal::step(s, v, 0, t);
    t += seal::FINAL_HOLD_MS; seal::step(s, v, 0, t);
    assert(!s.finalForm && s.trace == 0);
}

int main() {
    trace_advances_only_in_final_form();
    power_values();
    final_form_hold(10000);
    final_form_hold(0xFFFFFE00u);
    flicker();
    final_form_ring_goes_red_and_fast();
    twelve_nodes_present();
    report_flares_then_fades(10000);
    report_flares_then_fades(0xFFFFFE00u);
    slot_taken_by_new_mac_is_first_sighting();
    lost_goes_cold_and_relights();
    rotation_speeds_with_power();
    embers_follow_activity();
    seeking_is_still();
    no_embers_or_sparks_at_power_0();
    embers_fill_at_full_power();
    big_ember_share();
    big_embers_rise_slower_and_live_longer();
    sparks_only_on_live_slots_and_when_assigned();
    arrival_flash_survives_a_device_frame();
    sparks_travel_half_a_second_and_rate_follows_power();
    puts("seal_present: ok");
    return 0;
}
