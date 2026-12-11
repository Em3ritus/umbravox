// The screenless core's BOOT button (host-tested in sim/test_core_button.cpp).
//
// A short press (under PRESS_MAX_MS) opens the BLE pairing window and node enrolment; held for
// FORGET_MS it forgets every bonded host (fired while still held, once, so the LED can show it at
// once; the release is then not also a press). A hold between the two does nothing. A level change
// shorter than DEBOUNCE_MS is contact bounce and never counts. A button already down at the first
// sample (held through boot, or stuck) is ignored until it has been released.
// Pure: call update() every loop pass with the pin level and millis(); signed time compares, so the
// 32-bit millis() wrap does not matter.
#pragma once
#include <stdint.h>
#include "ble_bridge_auth.h"

namespace corebutton {
constexpr uint32_t DEBOUNCE_MS = 30;
constexpr uint32_t PRESS_MAX_MS = 1000;
constexpr uint32_t FORGET_MS = bridgeauth::FORGET_HOLD_MS;
static_assert(PRESS_MAX_MS < FORGET_MS, "a press must end before the forget hold");

enum Event : uint8_t { NONE, OPEN, FORGET };

struct Button {
    bool primed = false;    // the first sample has been seen
    bool raw = false;       // the last sampled level
    uint32_t rawAt = 0;     // when the sampled level last changed
    bool down = false;      // the debounced level
    uint32_t downAt = 0;    // when the debounced press began (its first edge)
    bool armed = false;     // this press may still produce an event
};

inline Event update(Button& b, bool pressed, uint32_t now) {
    if (!b.primed) {
        // Whatever the level at the first sample, it is the settled state and produces nothing.
        b.primed = true; b.raw = b.down = pressed; b.rawAt = b.downAt = now; b.armed = false;
        return NONE;
    }
    if (pressed != b.raw) { b.raw = pressed; b.rawAt = now; }
    const bool settled = (int32_t)(now - b.rawAt) >= (int32_t)DEBOUNCE_MS;
    if (settled && b.raw != b.down) {
        b.down = b.raw;
        if (b.down) { b.downAt = b.rawAt; b.armed = true; return NONE; }
        // Released: the press lasted from its first edge to the release's first edge.
        const bool wasArmed = b.armed;
        b.armed = false;
        if (wasArmed && (int32_t)(b.rawAt - b.downAt) < (int32_t)PRESS_MAX_MS) return OPEN;
        return NONE;
    }
    if (b.down && b.armed && (int32_t)(now - b.downAt) >= (int32_t)FORGET_MS) {
        b.armed = false;
        return FORGET;
    }
    return NONE;
}
}
