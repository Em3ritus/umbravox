// Pure pieces of the phone bridge's pairing security (host-tested).
//
// The bridge requires a MITM-protected (passkey) bonded link before it serves any
// capture data. The handheld is the display: when a phone starts pairing, the
// stack hands us a fresh random 6-digit code, which is shown on the settings
// status row for PIN_MS and then forgotten. Nothing is shown while nobody is
// pairing, so a bystander cannot see a code to use.
#pragma once
#include <stdint.h>
#include <atomic>
namespace bridgeauth {
constexpr uint32_t PIN_MS = 60000;
constexpr uint32_t PAIR_TIMEOUT_MS = 60000;   // a connection must be authenticated within this (>= PIN_MS)

// Written from the BLE host task, read from the loop task; each field is atomic,
// and the flag is published last so a reader never sees a half-written code.
class PinWindow {
public:
    void set(uint32_t pin, uint32_t now) { at_.store(now); pin_.store(pin); live_.store(true); }
    // Start a window with `pin` unless one is already live (then keep its code and
    // its start time). True when this call started the window.
    bool offer(uint32_t pin, uint32_t now) {
        uint32_t cur;
        if (get(now, cur)) return false;
        set(pin, now);
        return true;
    }
    void clear() { live_.store(false); }
    // True with the code while it is live. Signed difference: a code stamped a few
    // ms after `now` was read is live, and the 32-bit wrap does not expire it early.
    bool get(uint32_t now, uint32_t& pin) const {
        if (!live_.load()) return false;
        if ((int32_t)(now - at_.load()) >= (int32_t)PIN_MS) return false;
        pin = pin_.load();
        return true;
    }
private:
    std::atomic<uint32_t> pin_{0}, at_{0};
    std::atomic<bool> live_{false};
};

// Data may flow only on a link that is encrypted AND authenticated (passkey). An
// encrypted-only link is "Just Works": anyone in range could have paired with it.
inline bool mayServe(bool authRequired, bool encrypted, bool authenticated) {
    return !authRequired || (encrypted && authenticated);
}

// Signed difference, like every time compare in this firmware.
inline bool pairingExpired(uint32_t now, uint32_t connectedAt) {
    return (int32_t)(now - connectedAt) >= (int32_t)PAIR_TIMEOUT_MS;
}

// Brute-force limit on pairing. A wrong code ends a pairing attempt; MAX_FAILS of
// them end the window (the caller clears the code and rotates it) and block new
// pairings for a back-off that doubles up to BACKOFF_MAX_MS. A successful pairing
// resets it. Written from the BLE host task, read from the loop task.
constexpr int MAX_FAILS = 3;
constexpr uint32_t BACKOFF_BASE_MS = 5000, BACKOFF_MAX_MS = 60000;
class PairLimiter {
public:
    // True when this failure reached the cap, so the window must end.
    bool noteFailure(uint32_t now) {
        const uint8_t f = (uint8_t)(fails_.load() + 1);
        if (f < MAX_FAILS) { fails_.store(f); return false; }
        fails_.store(0);
        uint32_t back = BACKOFF_BASE_MS << level_.load();
        if (back > BACKOFF_MAX_MS) back = BACKOFF_MAX_MS;
        if (level_.load() < 8) level_.store((uint8_t)(level_.load() + 1));
        until_.store(now + back);
        blocked_.store(true);
        return true;
    }
    void noteSuccess() { fails_.store(0); level_.store(0); blocked_.store(false); }
    bool blocked(uint32_t now) const { return blocked_.load() && (int32_t)(until_.load() - now) > 0; }
private:
    std::atomic<uint8_t> fails_{0}, level_{0};
    std::atomic<uint32_t> until_{0};
    std::atomic<bool> blocked_{false};
};

// The screenless core has no display for a passkey, so it pairs "Just Works", but
// only while a window opened by its BOOT button is open; outside it a new phone is
// refused (bonded phones still reconnect). The handheld keeps its passkey as the gate.
constexpr uint32_t PAIR_WINDOW_MS = 120000;
constexpr unsigned MAX_BONDS = 4;            // bonds kept on the screenless core
constexpr uint32_t FORGET_HOLD_MS = 5000;    // BOOT held this long forgets every bond
static_assert(PAIR_WINDOW_MS < 0x80000000u, "the signed compare needs the window under 2^31 ms");
// Expiry latches: once `until` passes, `open` is cleared, so the window cannot read
// open again when the signed difference aliases 2^31 ms (~24.8 days) later. The owner
// must call tick() at least once per ~24 days (in practice every loop pass); any
// isOpen() or mayPairNew() call latches it too.
struct PairWindow {
    uint32_t until = 0;
    bool open = false;
    // `ms` must stay below 2^31 for the signed compare.
    void openFor(uint32_t now, uint32_t ms) { until = now + ms; open = true; }
    void tick(uint32_t now) { if (open && (int32_t)(until - now) <= 0) open = false; }
    // Open from `now` up to, not including, `until`, across the 32-bit wrap.
    bool isOpen(uint32_t now) { tick(now); return open; }
    void close() { open = false; }
};
// May a phone with no bond start pairing now? Always on the handheld (the passkey is
// the gate); on the headless core only while the window is open.
inline bool mayPairNew(bool headless, PairWindow& w, uint32_t now) {
    return !headless || w.isOpen(now);
}
// Screenless core pairing gate (device/ble_bridge.cpp, UMBRAVOX_CORE). Just Works authenticates nothing
// about the peer, so a peer address (or an identity address it hands over during key distribution) that
// matches a bond proves nothing: only the BOOT-opened window lets new keys in.
enum BondVerdict : uint8_t { BOND_REFUSE, BOND_STORE };
// A key write (our or peer LTK) about to be stored. A bonded host restoring its keys writes nothing, so a
// key write always means a pairing on this link. `known`: the store already holds a bond under that address
// (it only waives the bond limit: it is a replacement, not an extra bond). `refusedThisLink`: an earlier key
// write on this link was refused, so the rest of it is too.
inline BondVerdict bondWrite(bool windowOpen, bool known, int bonds, int limit, bool refusedThisLink) {
    if (refusedThisLink || !windowOpen) return BOND_REFUSE;
    if (!known && bonds >= limit) return BOND_REFUSE;
    return BOND_STORE;
}
// A link becomes servable (vetted) only when it has a candidate (encrypted with a bond that is in the store,
// or a bond we just stored), nothing on it was refused, and VET_SETTLE_MS have passed since the candidate.
// The guarantee is the ordering plus the sticky refusal: NimBLE persists a new pairing's keys (the store write
// we may refuse) before it raises the encryption event, and a refusal is sticky for the link, so a candidate
// from that event is ignored. The settle time is only a margin on top of that.
constexpr uint32_t VET_SETTLE_MS = 250;
inline bool mayVet(bool candidate, bool refused, uint32_t candidateAt, uint32_t now) {
    return candidate && !refused && (int32_t)(now - candidateAt) >= (int32_t)VET_SETTLE_MS;
}
// May the GATT write callback queue a phone's command on this link? The handheld queues only on a secure
// (passkey) link. The core queues once the link is encrypted and nothing on it was refused, even before it
// is vetted: Rune sends its opening commands (ending with `stream on`) one per connection interval right
// after encryption, inside the settle time. The loop task runs them only once the link is vetted, and the
// queue is cleared when a link is refused or dropped.
inline bool mayQueueWrite(bool headless, bool secure, bool encrypted, bool refused) {
    return headless ? encrypted && !refused : secure;
}
// A peer we hold a bond for is pairing again. Arduino's handler deletes the bond before re-pairing, so
// this is allowed only while the window is open; otherwise the stranger cannot unbond a host.
inline bool mayRepeatPairing(bool windowOpen) { return windowOpen; }
}
