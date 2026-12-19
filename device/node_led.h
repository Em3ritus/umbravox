// The node's status LED: which of three states the node is in, and how bright the LED is at a
// given moment in that state's pattern.
//
//   Ok          scanning, and its Core is ACKing its reports   -> slow pulse (fade up and down, 3 s)
//   Struggling  scanning, but nothing is confirmed getting through -> 3 quick flickers, then 1 s dark
//   Lost        not assigned to a cluster (Hellos only, no scan)    -> slow blink, 1 s on / 1 s off
//
// Dark means no power; stuck on or off means the loop has hung (the LED is ticked from loop()).
// Pure and Arduino-free, host-tested by sim/test_node_led.cpp. Times are millis(); every
// difference is unsigned, so the 49-day wrap is harmless.
#pragma once
#include <stdint.h>

namespace nodeled {

enum class State : uint8_t { Lost, Struggling, Ok };

// No ACKed delivery for longer than this (two report periods) means not getting through.
constexpr uint32_t STALE_MS = 5000;

inline State classify(bool assigned, bool haveCore, uint8_t failStreak, bool everAcked,
                      uint32_t lastAckAt, uint32_t now) {
    if (!assigned) return State::Lost;
    if (haveCore && failStreak == 0 && everAcked && (uint32_t)(now - lastAckAt) <= STALE_MS) return State::Ok;
    return State::Struggling;
}

// Brightness 0..255.
inline uint8_t level(State s, uint32_t now) {
    switch (s) {
    case State::Ok: {
        // Triangle over 3000 ms, squared so the fade looks even to the eye.
        const uint32_t phase = now % 3000;
        const uint32_t tri = phase < 1500 ? phase * 255 / 1500 : (3000 - phase) * 255 / 1500;
        return (uint8_t)(tri * tri / 255);
    }
    case State::Struggling: {
        const uint32_t phase = now % 1600;
        return (phase < 500 && (phase / 100) % 2 == 0) ? 255 : 0;
    }
    case State::Lost:
    default:
        return (now / 1000) % 2 == 0 ? 255 : 0;
    }
}

// Runs each pattern from its own beginning: the clock restarts whenever the state changes, so
// the first blink after boot (the node is ready ~0.7 s in) or after a change is never a cut-short
// blip. Hardware 2026-12-18: on uptime alone, power-on showed a 0.3 s flash before the blink.
struct Ticker {
    bool started = false;
    State state = State::Lost;
    uint32_t since = 0;
    uint8_t step(State s, uint32_t now) {
        if (!started || s != state) { started = true; state = s; since = now; }
        return level(s, now - since);
    }
};

} // namespace nodeled
