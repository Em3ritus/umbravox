// The Attune states stage 6b draws and tests (plan Task 4; Review Focus 3 and 5): settingsctl::Data values, one named list.
// An AttuneScene wraps each (controls = true: the live half the device draws). Header only, no OUI or signature objects, so
// any test can include it. The strings are the longest real ones: a 23-char BLE name, PIN 999999, 99 PHONES, a 23-char pcap
// status.
#pragma once
#include "../ui/attune_render.h"
#include <cstring>
#include <string>
#include <vector>

namespace v2sf {

struct Named { std::string name; settingsctl::Data d; };

inline settingsctl::Data base(int tab, int editor = -1) {
    settingsctl::Data d;
    d.view.tab = tab; d.view.editor = editor;
    return d;
}
inline const char* longBle() { return "ABCDEFGHIJKLMNOPQRSTUVW"; }   // 23: Data::name holds 23
inline const char* longPcap() { return "ABCDEFGHIJKLMNOPQRSTUVW"; }  // 23: Data::pcap holds 23

// Every state. Tabs 0-4 (each with its own cards); discovery active and paused; the bridge off, on, named, PIN; phones
// unknown / 0 / 1 / 99 (150 clamps to 99); forget armed; each valid editor (0-9, 12, 13, 16) and the editor ids that are not
// (10, 11, 14, 15, 17, -1: the cards view); tab = 7 (clamped to NODES, v1); the longest strings.
inline const std::vector<Named>& states() {
    static std::vector<Named> v;
    if (!v.empty()) return v;
    auto add = [&](const std::string& n, const settingsctl::Data& d) { v.push_back({n, d}); };
    for (int t = 0; t < settingsctl::TABS; ++t) add("tab" + std::to_string(t), base(t));
    { auto d = base(0); d.settings.activeDiscovery = true; d.paused = false; add("discovery_active", d); }
    { auto d = base(0); d.settings.activeDiscovery = true; d.paused = true; add("discovery_paused", d); }
    add("bridge_off", base(3));
    { auto d = base(3); d.settings.bleBridge = true; add("bridge_on", d); }
    { auto d = base(3); d.settings.bleBridge = true; snprintf(d.name, sizeof d.name, "UMBRAVOX-A1B2"); add("bridge_named", d); }
    { auto d = base(3); d.settings.bleBridge = true; d.pin = 123456; add("bridge_pin", d); }
    { auto d = base(3); d.settings.bleBridge = true; d.connected = true; add("bridge_connected", d); }
    { auto d = base(3); d.settings.bleBridge = true; d.streaming = true; add("bridge_streaming", d); }
    { auto d = base(3); d.phones = -1; add("phones_unknown", d); }
    { auto d = base(3); d.phones = 0; add("phones_0", d); }
    { auto d = base(3); d.phones = 1; add("phones_1", d); }
    { auto d = base(3); d.phones = 99; add("phones_99", d); }
    { auto d = base(3); d.phones = 150; add("phones_150", d); }
    { auto d = base(3); d.forgetArmed = true; add("forget_armed", d); }
    { auto d = base(4); d.netId = 7; add("nodes_private", d); }
    for (int e = -1; e <= 17; ++e) {
        auto d = base(e >= 12 ? 4 : e >= 8 ? 3 : e >= 6 ? 2 : e >= 4 ? 1 : 0, e);
        if (e == 5) snprintf(d.pcap, sizeof d.pcap, "%s", "RECORDING 1234567 PKT");
        add("editor" + std::to_string(e), d);
    }
    { auto d = base(7); add("tab7", d); }
    { auto d = base(7, 3); add("tab7_editor3", d); }
    { auto d = base(-3); add("tab_neg", d); }
    { auto d = base(3); d.settings.bleBridge = true; d.pin = 999999; add("longest_pin", d); }
    { auto d = base(3); d.settings.bleBridge = true; snprintf(d.name, sizeof d.name, "%s", longBle()); add("longest_ble", d); }
    { auto d = base(3); d.phones = 150; d.forgetArmed = false; add("longest_phones", d); }
    { auto d = base(1, 5); snprintf(d.pcap, sizeof d.pcap, "%s", longPcap()); add("longest_pcap", d); }
    { auto d = base(1); snprintf(d.pcap, sizeof d.pcap, "%s", longPcap()); add("longest_pcap_card", d); }
    return v;
}

// The scene around one state (controls on: the live half).
inline atnr::AttuneScene scene(const settingsctl::Data& d, uint8_t theme = 0, uint32_t now = 5000) {
    atnr::AttuneScene s;
    s.controls = true; s.control = d; s.theme = theme; s.now = now;
    return s;
}

}  // namespace v2sf
