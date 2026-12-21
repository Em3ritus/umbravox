// The handheld's coordinator tier (main.cpp, namespace collector), as other files may read it.
// Snapshots are taken under the collector's lock; they are copies, safe to use after the call.
#pragma once
#include <stdint.h>

namespace collector {
struct CoordSnap { uint8_t mac[6]; uint32_t ageMs; uint16_t nodes; uint32_t recs; };
struct PinSnap   { uint8_t mac[6]; uint8_t coordMac[6]; uint32_t coordAgeMs; };
// Live coordinators: nodes is the coordinator's own count (or this handheld's tally for older firmware), recs the
// records it has delivered. Returns how many were written.
int coordSnap(CoordSnap* out, int max, uint32_t nowMs);
// Nodes this handheld sent to a live coordinator, with that coordinator. Returns how many were written.
int pinSnap(PinSnap* out, int max, uint32_t nowMs);
int carriedNodes();
} // namespace collector
