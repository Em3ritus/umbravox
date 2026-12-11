// Node enrolment: pairing a node/coordinator onto this device's private
// ESP-NOW network. Used by the handheld UI/console (main.cpp) and by any other
// entry point that opens an enrolment window (see enroll.cpp).
#pragma once
#include <stdint.h>

namespace enroll {

// Extra "a board is still answering" source, beyond the mesh node table
// (main.cpp registers the coordinator collector). Optional; null means none.
typedef bool (*LiveBoardsFn)();
void setLiveBoardsHook(LiveBoardsFn fn);

void open(uint32_t nowMs);       // mint a private net if open, invite open devices
void reset(uint32_t nowMs);      // tell our boards to go open, then go open ourselves
void setNet(uint8_t id);         // recovery: put this device back on a known net (0 = open)
bool active(uint32_t nowMs);
int  secsLeft(uint32_t nowMs);
void tick(uint32_t nowMs);

} // namespace enroll
