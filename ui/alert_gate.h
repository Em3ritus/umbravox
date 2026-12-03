// Tap-to-dismiss for the alert takeover.
//
// The device keeps an alert "active" while the same threat keeps being re-detected (a hit under 6 s old), so clearing
// the flag once would bring it straight back. A dismissed alert therefore stays hidden until a DIFFERENT alert shows
// (another threat id or name) or until the alert has ended, after which the same one may show again.
#pragma once
#include <cstdint>
#include <cstring>

namespace alertgate {
struct Gate {
    bool    dismissed = false;
    uint8_t threat = 0;
    char    name[24] = {0};

    // The tap names the alert being cleared, so the gate knows exactly which one to keep hidden.
    void dismiss(uint8_t t, const char* n) { dismissed = true; threat = t; std::strncpy(name, n ? n : "", sizeof name - 1); name[sizeof name - 1] = 0; }
    // Feed the device's current alert; returns whether the takeover should be on screen.
    bool shows(bool active, uint8_t t, const char* n) {
        if (!active) { dismissed = false; return false; }
        if (!dismissed) return true;
        if (t != threat || std::strncmp(name, n ? n : "", sizeof name - 1) != 0) { dismissed = false; return true; }
        return false;
    }
};

// The engine adapter's alert state (device/engine_adapter.cpp), host-testable. The device loop (device/main.cpp) starts
// each pass from a fresh State and dispatches touch once BEFORE it fills in the alert, so only the snapshot may feed the
// gate: an empty State there would read as "the alert ended" and clear the dismissal (the tap that did nothing,
// alerts-v2 Task 5). frame(): the snapshot, with the filled alert; it feeds the gate and latches what the screen shows.
// takeover() and dismiss(): touch dispatch, from that latch (0 none, 1 the card, 2 the whole screen; a tap dismisses
// the alert on screen), whatever the State holds at the time.
struct Alert { bool active = false; uint8_t threat = 0; bool high = false; const char* name = ""; uint8_t conf = 0; };   // conf: the device's level (its card)
struct Latch {
    Gate gate;
    bool on = false, high = false;
    uint8_t threat = 0, conf = 0;
    char name[sizeof gate.name] = {0};
    bool frame(const Alert& a) {
        on = gate.shows(a.active && a.threat != 0, a.threat, a.name);
        high = a.high; threat = a.threat; conf = a.conf;
        std::strncpy(name, a.name ? a.name : "", sizeof name - 1); name[sizeof name - 1] = 0;
        return on;
    }
    int takeover() const { return on ? (high ? 2 : 1) : 0; }
    void dismiss() { if (on) gate.dismiss(threat, name); on = false; }
};
}  // namespace alertgate
