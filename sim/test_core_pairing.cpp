// The screenless core's pairing gate (device/ble_bridge_auth.h): which bonds are stored, which links are
// served, and when a repeat pairing may replace a bond. Just Works does not authenticate the peer's address,
// so an address that matches a bond proves nothing: only the BOOT-opened window lets new keys in.
#include "../device/ble_bridge_auth.h"
#include <cassert>
#include <cstdio>
using namespace bridgeauth;

static void window_closed_refuses_every_key_write() {
    // A bonded host restoring its keys writes nothing, so a key write is always a pairing. A stranger that
    // claims a bonded host's identity address (known=true) is refused like any other.
    assert(bondWrite(false, false, 0, 3, false) == BOND_REFUSE);
    assert(bondWrite(false, true, 0, 3, false) == BOND_REFUSE);
    assert(bondWrite(false, true, 3, 3, false) == BOND_REFUSE);
}
static void window_open_stores_under_the_limit() {
    assert(bondWrite(true, false, 0, 3, false) == BOND_STORE);
    assert(bondWrite(true, false, 2, 3, false) == BOND_STORE);
    assert(bondWrite(true, false, 3, 3, false) == BOND_REFUSE);   // limit reached: never evict silently
    assert(bondWrite(true, true, 3, 3, false) == BOND_STORE);     // re-pairing a held bond: the limit is waived
}
static void a_refused_link_stays_refused() {
    // Our and peer keys are written separately: once one is refused, the rest of that link is too.
    assert(bondWrite(true, false, 0, 3, true) == BOND_REFUSE);
    assert(bondWrite(true, true, 0, 3, true) == BOND_REFUSE);
}
static void vetting_needs_the_bond_no_refusal_and_settle() {
    const uint32_t at = 1000;
    // mayVet(candidate, refused, candidateAt, now)
    assert(!mayVet(true, true, at, at + VET_SETTLE_MS));                  // refused: never
    assert(!mayVet(true, true, at, at + 100000));
    assert(!mayVet(false, false, at, at + VET_SETTLE_MS));                // no candidate
    assert(!mayVet(true, false, at, at + VET_SETTLE_MS - 1));             // a refusal may still be on its way
    assert(mayVet(true, false, at, at + VET_SETTLE_MS));
    assert(mayVet(true, false, 0xFFFFFFFFu - 10, VET_SETTLE_MS));         // across the millis wrap
}
static void writes_queue_once_encrypted_on_the_core() {
    // mayQueueWrite(headless, secure, encrypted, refused). Rune sends info, gps, batt, sd, cluster and
    // stream on, one per connection interval, right after encryption: the core keeps them while the link
    // settles (tick() runs them only once it is vetted), so `stream on` is not lost.
    assert(mayQueueWrite(true, false, true, false));     // encrypted, not yet vetted: queue
    assert(mayQueueWrite(true, true, true, false));      // vetted
    assert(!mayQueueWrite(true, false, false, false));   // not encrypted: nothing
    assert(!mayQueueWrite(true, false, true, true));     // a refused link: nothing
    assert(!mayQueueWrite(true, true, true, true));
    // The handheld is unchanged: only a link that is already secure (passkey) is queued.
    assert(!mayQueueWrite(false, false, true, false));
    assert(mayQueueWrite(false, true, true, false));
    assert(!mayQueueWrite(false, false, false, false));
}
static void repeat_pairing_only_in_the_window() {
    assert(!mayRepeatPairing(false));   // a closed window never lets a re-pairing delete a bond
    assert(mayRepeatPairing(true));
}

int main() {
    window_closed_refuses_every_key_write();
    window_open_stores_under_the_limit();
    a_refused_link_stays_refused();
    vetting_needs_the_bond_no_refusal_and_settle();
    writes_queue_once_encrypted_on_the_core();
    repeat_pairing_only_in_the_window();
    std::puts("test_core_pairing: all ok");
    return 0;
}
