// escape.h -- the firmware-owned way out (spec "Navigation"): a STILL finger held
// anywhere for HOLD_MS opens the built-in menu. Any movement past SLOP_PX (in x or y,
// from where the finger went down) cancels it until the finger lifts, so a drag or a
// scroll never triggers it. It fires after every block's own hold (the header bridge
// chip's is inputevents::PressQueue::HOLD_MS), so it never steals one. It ignores
// screen changes: do not reset() it on navigation.
#pragma once
#include <stdint.h>
#include "../input_events.h"

namespace v2esc {

constexpr uint32_t HOLD_MS = 3000;
constexpr int SLOP_PX = 16;
static_assert(HOLD_MS > inputevents::PressQueue::HOLD_MS, "the way out must fire after a block's own hold");

class Detector {
public:
    // One touch sample (panel coordinates). True exactly once per press, when it fires.
    bool sample(bool down, int x, int y, uint32_t now) {
        if (!down) { down_ = armed_ = false; return false; }
        if (!down_) { down_ = armed_ = true; x0_ = x; y0_ = y; t0_ = now; return false; }
        if (!armed_) return false;
        const int dx = x - x0_, dy = y - y0_;
        if (dx > SLOP_PX || dx < -SLOP_PX || dy > SLOP_PX || dy < -SLOP_PX) { armed_ = false; return false; }
        if ((uint32_t)(now - t0_) >= HOLD_MS) { armed_ = false; return true; }
        return false;
    }
    void reset() { armed_ = false; }    // disarm; a finger still down must lift first

private:
    bool down_ = false, armed_ = false;
    int x0_ = 0, y0_ = 0;
    uint32_t t0_ = 0;
};

}  // namespace v2esc
