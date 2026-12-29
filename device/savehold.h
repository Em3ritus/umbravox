// savehold.h -- a short hold on the timed SD saves while a new HIGH alert plays, so a save (about 70 ms each, two in a row
// for the drive log) does not freeze its animation. Only saves that are due by the clock wait: rows and track points are
// still collected, and a stop, a rollover, a full buffer, the diag log, POIs and the packet capture write at once.
//
// At most HOLD_MS a hold, by the clock (held() ends it even if update() is never called again), and at least OPEN_MS
// between two, so alerts one after another cannot keep the card waiting. A power cut during a hold loses up to HOLD_MS more
// of the log than it would have.
#pragma once
#include <stdint.h>

namespace savehold {

constexpr uint32_t HOLD_MS = 4000, OPEN_MS = 1000;

struct Gate {
    bool on = false, ever = false;
    uint32_t until = 0, endedAt = 0;
    bool held(uint32_t now) const { return on && (int32_t)(until - now) > 0; }
    // Once a loop: whether a HIGH alert is on screen, and its age. A second alert does not lengthen a running hold.
    void update(uint32_t now, bool high, uint32_t ageMs) {
        if (on && (!high || !held(now))) { endedAt = held(now) ? now : until; on = false; ever = true; }
        if (on || !high || ageMs >= HOLD_MS || (ever && now - endedAt < OPEN_MS)) return;
        on = true; until = now + (HOLD_MS - ageMs);
    }
};
inline Gate gate;
inline void update(uint32_t now, bool high, uint32_t ageMs) { gate.update(now, high, ageMs); }
inline bool held(uint32_t now) { return gate.held(now); }

}  // namespace savehold
