// Grimoire seal state for the coordinator screen: node flares, lost slots, ring rotation and rising embers.
// Header-only, Arduino-free, integer maths only (the target has no FPU). All time maths uses unsigned
// differences, so a millis() wrap is harmless.
#pragma once
#include <cstdint>
#include <cstring>
#include "coord_view.h"

namespace seal {

constexpr int EMBER_N = 48;
constexpr int SPARK_N = 24;
constexpr uint16_t FLARE_MAX = 1000, FLARE_MS = 1200;
constexpr uint16_t EMBER_LIFE_MS = 2000;   // life 1000 -> 0 over this long
constexpr int EMBER_RISE_16 = 192;         // 12 px/s in 1/16 px
constexpr uint16_t BIG_LIFE_MS = 3000;     // big embers (size 2, 3): about 1 in 4 spawns, slower and longer lived
constexpr int BIG_RISE_16 = 112;           // 7 px/s
constexpr uint16_t SPARK_FLASH_MS = 90;    // the arrival flash is held this long (frames draw every ~66 ms)
constexpr uint16_t SPARK_MS = 500;         // a spark crosses its sigil line in this long
constexpr uint32_t SPARK_UNIT = 25500;     // sparkAcc (power * ms) per spawn: 10 sparks/s at power 255

// Power: 0..255 from live node count (up to 170) plus activity (up to 85).
constexpr uint32_t TRACE_LEN = 7 * 1024, TRACE_PER_MS = 2;   // the heptagram trace: one lap of the 7 edges in 3.5 s
constexpr uint32_t FINAL_HOLD_MS = 5000;   // final form lingers this long after dropping below 12 live
// Flicker (0..11 live, assigned): the dim state is re-rolled at the end of each span. Span = 60..199 ms; chance of dim
// per span = (12 - liveN) * 50 per mille (550 at 1 live, 50 at 11, 0 at 12); at 0 live FLICKER_PM_AT_ZERO, so the seal
// is nearly dead with brief flashes (owner, 2026-12-19: steady at 0 looked "too alive"). Own PRNG so rnd() (embers) is
// untouched.
constexpr uint32_t FLICKER_SPAN_MIN_MS = 60, FLICKER_SPAN_VAR_MS = 140, FLICKER_PM_PER_MISSING = 50;
constexpr uint32_t FLICKER_PM_AT_ZERO = 860;   // owner, second look: darker (bright ~1 span in 7)
// Final form: the outer ring fades from bone to ember over FIN_RAMP_MS and its turn speeds up to 3x (owner, 2026-12-19);
// it fades back the same way once the final form ends.
constexpr uint32_t FIN_RAMP_MS = 1500;
inline uint8_t power(uint8_t liveN, uint8_t activity) {
    const uint32_t p = (uint32_t)liveN * 170u / 12u + (uint32_t)activity * 85u / 255u;
    return (uint8_t)(p > 255u ? 255u : p);
}

struct Ember { int16_t x = 0, y = 0; uint16_t life = 0; uint8_t size = 1; };   // life 0 = dead, 1000 = new; y in 1/16 px; size 1..3
// A spark travelling a live slot's line towards the ring; slot 0xFF = unused. t 0..1000 travelling, then keeps counting (2 per ms) while the flash shows, gone at 1000 + 2*SPARK_FLASH_MS.
struct Spark { uint8_t slot = 0xFF; uint16_t t = 0; };

struct State {
    uint16_t flare[cview::MAX_NODES] = {};
    bool present[cview::MAX_NODES] = {}, lost[cview::MAX_NODES] = {};
    uint32_t lastReports[cview::MAX_NODES] = {};
    uint8_t mac[cview::MAX_NODES][6] = {};   // owner of each slot; a new owner is a first sighting
    uint8_t activity = 0;
    bool seeking = false;
    uint16_t rotOuter = 0, rotInner = 0;   // 0..1023 per turn; inner turns the other way
    Ember embers[EMBER_N];
    Spark sparks[SPARK_N];
    uint32_t sseed = 0xC2B2AE35u, sparkAcc = 0;   // spark PRNG (own, so rnd() and the embers are untouched) and spawn accumulator
    uint32_t lastMs = 0, seed = 0x2545F491u;
    // bookkeeping
    bool started = false;
    bool flareOn[cview::MAX_NODES] = {};
    uint32_t flareT[cview::MAX_NODES] = {};
    // power / final form / flicker (state only; rendering reads it)
    uint8_t liveN = 0, power = 0;
    bool finalForm = false, belowArmed = false, flickerDim = false;
    uint8_t finMix = 0;      // 0..255: how far the outer ring has gone red and fast (rendering reads it)
    uint16_t finT = 0;       // 0..FIN_RAMP_MS behind finMix
    uint32_t belowSince = 0;
    uint32_t fseed = 0x9E3779B9u, flickerEnd = 0;   // flicker PRNG and end of the current span
    bool flickerInit = false;
    uint16_t trace = 0;   // final form: position along the {7/3} path, 0..TRACE_LEN-1 (1024 per edge); advances only while finalForm and assigned
    uint32_t accOuter = 0, accInner = 0;   // fractional steps, 1/1000 (outer) and 1/2000 (inner)
};

inline uint32_t rnd(State& s) {
    s.seed = s.seed * 1664525u + 1013904223u;
    return s.seed >> 8;
}

inline void step(State& s, const cview::CoordView& v, uint8_t activity, uint32_t nowMs) {
    const uint32_t dt = s.started ? nowMs - s.lastMs : 0;
    s.started = true;
    s.lastMs = nowMs;
    s.activity = activity;
    s.seeking = !v.assigned;

    // Live count, power, final-form hold, flicker.
    uint8_t live = 0;
    for (int i = 0; i < v.nNodes && i < cview::MAX_NODES; ++i) if (v.nodes[i].live) ++live;
    s.liveN = live;
    s.power = power(live, activity);
    if (live >= cview::MAX_NODES) { s.finalForm = true; s.belowArmed = false; }
    else if (s.finalForm) {
        if (!s.belowArmed) { s.belowArmed = true; s.belowSince = nowMs; }
        else if (nowMs - s.belowSince >= FINAL_HOLD_MS) { s.finalForm = false; s.belowArmed = false; }
    }
    if (live < cview::MAX_NODES && !s.finalForm && !s.seeking) {
        if (!s.flickerInit || (int32_t)(nowMs - s.flickerEnd) >= 0) {
            s.flickerInit = true;
            s.fseed = s.fseed * 1664525u + 1013904223u;
            const uint32_t r = s.fseed >> 8;
            s.flickerDim = (r % 1000u) < (live ? (uint32_t)(cview::MAX_NODES - live) * FLICKER_PM_PER_MISSING : FLICKER_PM_AT_ZERO);
            s.fseed = s.fseed * 1664525u + 1013904223u;
            s.flickerEnd = nowMs + FLICKER_SPAN_MIN_MS + (s.fseed >> 8) % FLICKER_SPAN_VAR_MS;
        }
    } else {
        s.flickerDim = false;
        s.flickerInit = false;
    }

    // Nodes: presence, lost, flares. lastReports is kept current even while seeking.
    bool seen[cview::MAX_NODES] = {};
    for (int i = 0; i < v.nNodes && i < cview::MAX_NODES; ++i) {
        const cview::NodeView& n = v.nodes[i];
        if (n.slot >= cview::MAX_NODES) continue;
        const int k = n.slot;
        seen[k] = true;
        const bool same = s.present[k] && memcmp(s.mac[k], n.mac, 6) == 0;
        if (s.present[k] && !same) { s.flareOn[k] = false; s.flare[k] = 0; }
        memcpy(s.mac[k], n.mac, 6);
        if (same && !s.seeking && (int32_t)(n.reports - s.lastReports[k]) > 0) {
            s.flareOn[k] = true;
            s.flareT[k] = nowMs;
        }
        s.lastReports[k] = n.reports;
        s.present[k] = true;
        s.lost[k] = !n.live;
    }
    for (int k = 0; k < cview::MAX_NODES; ++k) {
        if (!seen[k]) { s.present[k] = false; s.lost[k] = false; s.flareOn[k] = false; }
        if (s.seeking) s.flareOn[k] = false;
        if (s.flareOn[k]) {
            const uint32_t e = nowMs - s.flareT[k];
            if (e >= FLARE_MS) { s.flareOn[k] = false; s.flare[k] = 0; }
            else s.flare[k] = (uint16_t)(FLARE_MAX - e * FLARE_MAX / FLARE_MS);
        } else {
            s.flare[k] = 0;
        }
    }

    if (s.seeking) {
        for (int i = 0; i < EMBER_N; ++i) s.embers[i].life = 0;
        for (int i = 0; i < SPARK_N; ++i) s.sparks[i] = Spark();
        s.sparkAcc = 0;
        return;
    }

    // Final form: the trace runs along the heptagram (kept across a short dip below 12, restarts from 0 after the hold).
    if (s.finalForm) s.trace = (uint16_t)((s.trace + dt * TRACE_PER_MS) % TRACE_LEN);
    else s.trace = 0;

    // Rotation: 8 + power/8 steps per second (1024 per turn), outer up to 3x with finMix; inner at half rate, opposite way.
    {
        const uint32_t d = dt > FIN_RAMP_MS ? FIN_RAMP_MS : dt;
        if (s.finalForm && !s.seeking) s.finT = (uint16_t)(s.finT + d > FIN_RAMP_MS ? FIN_RAMP_MS : s.finT + d);
        else s.finT = (uint16_t)(s.finT > d ? s.finT - d : 0);
        s.finMix = (uint8_t)(s.finT * 255u / FIN_RAMP_MS);
    }
    const uint32_t rate = 8u + s.power / 8u;
    s.accOuter += rate * dt * (256u + 2u * s.finMix) / 256u;   // up to 3x in the final form
    s.accInner += rate * dt;
    s.rotOuter = (uint16_t)((s.rotOuter + s.accOuter / 1000u) & 1023u);
    s.accOuter %= 1000u;
    s.rotInner = (uint16_t)((s.rotInner + 1024u - (s.accInner / 2000u & 1023u)) & 1023u);
    s.accInner %= 2000u;

    // Embers: age in place (position from age so truncation does not accumulate), then spawn up to power*48/255
    // (at most two per step, so they stagger). Big embers (size 2, 3) live 3 s and rise slower.
    int alive = 0;
    for (int i = 0; i < EMBER_N; ++i) {
        Ember& e = s.embers[i];
        if (!e.life) continue;
        const bool big = e.size > 1;
        const uint32_t lifeMs = big ? BIG_LIFE_MS : EMBER_LIFE_MS, rise = big ? BIG_RISE_16 : EMBER_RISE_16;
        const uint32_t age0 = (uint32_t)(1000 - e.life) * (lifeMs / 1000);
        const uint32_t age1 = age0 + dt;
        if (age1 >= lifeMs) { e.life = 0; continue; }
        e.life = (uint16_t)(1000 - age1 / (lifeMs / 1000));
        e.y = (int16_t)(e.y - (int)(age1 * rise / 1000) + (int)(age0 * rise / 1000));
        if (age1 / 400 != age0 / 400) e.x = (int16_t)(e.x + (e.x < cview::SCR_W / 2 ? 1 : -1));  // drift inward
        ++alive;
    }
    const int want = s.power * EMBER_N / 255;
    for (int i = 0, spawned = 0; i < EMBER_N && alive < want && spawned < 2; ++i) {
        Ember& e = s.embers[i];
        if (e.life) continue;
        e.x = (int16_t)(100 + rnd(s) % 121u);
        e.y = (int16_t)((110 + rnd(s) % 21u) * 16);
        e.life = 1000;
        const uint32_t r = rnd(s);
        e.size = (r & 3u) == 0 ? (uint8_t)(2 + ((r >> 2) & 1u)) : (uint8_t)1;
        ++alive;
        ++spawned;
    }

    // Sparks: only on live slots while assigned. Advance (1000 per SPARK_MS); an arrived spark (t >= 1000) flashes for SPARK_FLASH_MS, then goes.
    // Sparks of a slot that is no longer live end with it.
    int nLive = 0; uint8_t liveSlots[cview::MAX_NODES];
    for (int k = 0; k < cview::MAX_NODES; ++k) if (s.present[k] && !s.lost[k]) liveSlots[nLive++] = (uint8_t)k;
    for (int i = 0; i < SPARK_N; ++i) {
        Spark& sp = s.sparks[i];
        if (sp.slot == 0xFF) continue;
        if (sp.slot >= cview::MAX_NODES || !s.present[sp.slot] || s.lost[sp.slot] || sp.t >= 1000u + SPARK_FLASH_MS * (1000u / SPARK_MS)) { sp = Spark(); continue; }
        const uint32_t nt = sp.t + dt * (1000u / SPARK_MS);   // 2 per ms; dt is an unsigned difference
        if (nt >= 1000u + SPARK_FLASH_MS * (1000u / SPARK_MS)) sp = Spark(); else sp.t = (uint16_t)nt;
    }
    if (nLive && s.power) {
        s.sparkAcc += (uint32_t)s.power * dt;
        if (s.sparkAcc > 2 * SPARK_UNIT) s.sparkAcc = 2 * SPARK_UNIT;   // no catch-up burst after a long gap
        if (s.sparkAcc >= SPARK_UNIT) {
            for (int i = 0; i < SPARK_N; ++i) if (s.sparks[i].slot == 0xFF) {
                s.sseed = s.sseed * 1664525u + 1013904223u;
                s.sparks[i].slot = liveSlots[(s.sseed >> 8) % (uint32_t)nLive];
                s.sparks[i].t = 0;
                s.sparkAcc -= SPARK_UNIT;
                break;
            }
        }
    } else {
        s.sparkAcc = 0;
    }
}

inline int liveEmbers(const State& s) {
    int n = 0;
    for (int i = 0; i < EMBER_N; ++i) if (s.embers[i].life) ++n;
    return n;
}

}  // namespace seal
