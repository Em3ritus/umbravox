// How loud a security clash between two same-named networks is, pure so it can be host-tested (sim/test_twinrule.cpp).
// Which pairs are compared at all (same name, another maker) is capture.cpp's twinClash().
//
// A fake access point pays off when it is easier to join than the real one: an open copy of a locked network, or a
// password page in place of a company login. So a clash is a MATCH (MED, a card) only when no way of joining is shared.
// Two generations of the same thing (WPA2 and WPA3 phones, a provider's old and new hotspot boxes) are WEAK: logged
// LOW, below the default alert floor. On the 2026-12-21 drive those were 72 of the 84 ROGUE alerts.
// What this gives up: a fake that asks for a password too, such as a WPA2 copy of a WPA3 network, is only logged.
#pragma once
#include <stdint.h>
#include "twinbudget.h"
#include "../ui/signatures.h"
#include "../ui/wifi_auth.h"

namespace twinrule {

// The ways a client can join, as bits. J_UNKNOWN: secured, but the beacon's join method was not read.
enum Join : uint8_t { J_UNKNOWN = 0, J_FREE = 1, J_PASSWORD = 2, J_LOGIN = 4 };

inline uint8_t joinWays(uint16_t auth) {
    if (!auth) return J_UNKNOWN;
    uint8_t w = 0;
    if (auth & (ui::AUTH_PSK | ui::AUTH_SAE | ui::AUTH_WEP)) w |= J_PASSWORD;
    if (auth & ui::AUTH_EAP) w |= J_LOGIN;
    if (auth & ui::AUTH_OWE) w |= J_FREE;             // enhanced open: encrypted, nothing to know
    if (!(auth & (ui::AUTH_PRIVACY | ui::AUTH_WEP | ui::AUTH_WPA | ui::AUTH_WPA2 | ui::AUTH_WPA3))) w |= J_FREE;
    return w;
}

inline twinbudget::Match clash(uint16_t a, uint16_t b) {
    if (!a || !b || a == b) return twinbudget::NO_MATCH;
    const uint8_t ja = joinWays(a), jb = joinWays(b);
    return ja && jb && !(ja & jb) ? twinbudget::MATCH : twinbudget::WEAK;
}

// MED, not HIGH, for a real clash: a half-reconfigured AP looks exactly like this.
inline uint8_t confOf(twinbudget::Match m) { return m == twinbudget::MATCH ? ui::CONF_MED : ui::CONF_LOW; }

// May a clash of confidence `conf` replace the network's own verdict? A deferred check can finish after the network
// has matched a signature, and must not erase as good or better evidence.
inline bool mayMark(uint8_t threat, uint8_t have, uint8_t conf) { return threat == ui::TH_NONE || conf > have; }

} // namespace twinrule
