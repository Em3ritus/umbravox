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
    // touchDowns: the touch sampler's count of touch-down edges (touch::touchDowns()). The caller
    // samples once per loop pass, slower than a quick tap, so fast taps on one spot can all look
    // "down" here; a changed count means the finger lifted in between, and the hold starts again.
    bool sample(bool down, int x, int y, uint32_t now, uint32_t touchDowns = 0) {
        if (!down) { down_ = armed_ = false; downs_ = touchDowns; return false; }
        if (!down_ || touchDowns != downs_) { down_ = armed_ = true; downs_ = touchDowns; x0_ = x; y0_ = y; t0_ = now; return false; }
        if (!armed_) return false;
        const int dx = x - x0_, dy = y - y0_;
        if (dx > SLOP_PX || dx < -SLOP_PX || dy > SLOP_PX || dy < -SLOP_PX) { armed_ = false; return false; }
        if ((uint32_t)(now - t0_) >= HOLD_MS) { armed_ = false; return true; }
        return false;
    }
    void reset() { armed_ = false; }    // disarm; a finger still down must lift first
    // While a hold is armed and down: where it went down and how long it has been held (the ring's feedback).
    bool progress(uint32_t now, int& x, int& y, uint32_t& heldMs) const {
        if (!down_ || !armed_) return false;
        x = x0_; y = y0_; heldMs = now - t0_;
        return true;
    }

private:
    bool down_ = false, armed_ = false;
    int x0_ = 0, y0_ = 0;
    uint32_t t0_ = 0, downs_ = 0;
};

}  // namespace v2esc
