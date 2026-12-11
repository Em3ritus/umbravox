// One Rune session's walk over a sighting table (capture's APs, blescan's BLE addresses), in passes, so
// that only sightings that changed since the previous pass are offered: an unchanged AP is not
// re-streamed every pass (Rune de-duplicates, but the link and the loop pay for every line).
//
// The session holds two words per table (runesession::Session apCur/apGen, bleCur/bleGen); the meaning
// is private to this file:
//   gen    = "since": a sighting is offered when its last-seen time is after it.
//   cursor = bits 0-15 the table index (first-seen order), bits 16-31 (passStart - since) + 1, or 0 when
//            no pass is under way.
// When a pass ends, since moves to that pass's start. A sighting updated after the pass visited it has
// a last-seen time after the pass start, so the next pass offers it: nothing is lost, and at worst a
// sighting updated just before its visit is offered twice. since is never older than the 60 s freshness
// window (bridgewire::AP_FRESH_MS), which is also what keeps passStart - since within 16 bits. Pure.
#pragma once
#include <stdint.h>
#include "ble_bridge_protocol.h"

namespace runecursor {
constexpr uint32_t INDEX_MASK=0xFFFF;
static_assert(bridgewire::AP_FRESH_MS+1<=0xFFFF,"passStart - since must fit in the cursor's top half");

// fetch(index, lastSeen): the table's own bounded step (like cap::bridgeNext): advances index and
// returns 1 with lastSeen set, 0 (nothing usable here, try again) or -1 (end of table).
// Returns 1: offer this record; 0: skip; -1: end of this pass (the next call starts a new one).
template<class Fetch> int next(uint32_t& cursor,uint32_t& since,uint32_t now,Fetch fetch){
    if(!(cursor>>16)){                                     // a new pass starts now
        const int32_t age=int32_t(now-since);
        if(age<0||age>int32_t(bridgewire::AP_FRESH_MS))since=now-bridgewire::AP_FRESH_MS;
        cursor=(uint32_t(now-since)+1)<<16;
    }
    uint32_t index=cursor&INDEX_MASK, at=0;
    const int r=fetch(index,at);
    if(r<0||index>INDEX_MASK){                             // end of table, or an index we cannot hold
        since+=(cursor>>16)-1;
        cursor=0;
        return -1;
    }
    cursor=(cursor&~INDEX_MASK)|index;
    if(r==0)return 0;
    return int32_t(at-since)>0?1:0;
}
} // namespace runecursor
