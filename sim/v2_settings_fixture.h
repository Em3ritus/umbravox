// The Attune states stage 6b draws and tests (plan Task 4; Review Focus 3 and 5): settingsctl::Data values, one named list.
// An AttuneScene wraps each (controls = true: the live half the device draws). Header only, no OUI or signature objects, so
// any test can include it. The strings are the longest real ones: a 23-char BLE name, PIN 999999, 99 PHONES, a 23-char pcap
// status.
#pragma once
#include "../ui/attune_render.h"
#include "../ui/aspect_render.h"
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


// ---- Aspect (stage 6b Task 9): displayctl::State values, one named list; an AspectScene wraps each (controls on) ----
struct ANamed { std::string name; aspr::AspectScene sc; };

inline const char* longTheme() { return "ABCDEFGHIJKLMNOPQRST"; }   // 20: asppres::AspectStore::STRMAX

inline aspr::AspectScene aspectBase(int tab, int editor = -1, bool alertLive = true) {
    aspr::AspectScene s;
    s.controls = true; s.control.tab = tab; s.control.editor = editor; s.alertLive = alertLive;
    s.themeName = "UMBRAVOX"; s.sweepName = "RADAR"; s.alertName = "WARD";
    s.brightness = 80; s.idleIdx = 2; s.idleMode = 0; s.theme = 0; s.now = 5000;
    return s;
}
// Tabs 0-2; sensitivity FACTORY and a set value; alertLive off and on; editors 0, 1, 2, 6, 8, 9, 10 (and those with no
// text: 3, 4, 5, 7, 11, -1, 12); editor 6 with error; the pad empty, pressed, with a 32-dot trail, released; tab out of
// range; the longest theme name (Review Focus 5).
inline const std::vector<ANamed>& aspectStates() {
    static std::vector<ANamed> v;
    if (!v.empty()) return v;
    auto add = [&](const std::string& n, const aspr::AspectScene& s) { v.push_back({n, s}); };
    for (int t = 0; t < 3; ++t) add("tab" + std::to_string(t), aspectBase(t));
    { auto s = aspectBase(1); s.control.sensitivity = -1; add("sens_factory", s); }
    { auto s = aspectBase(1); s.control.sensitivity = 20; add("sens_20", s); }
    { auto s = aspectBase(2, -1, false); add("alert_off", s); }
    { auto s = aspectBase(2, -1, true); add("alert_on", s); }
    { auto s = aspectBase(0); s.brightness = 100; s.idleIdx = 0; s.idleMode = ui::IDLE_ANIM; add("never_anim", s); }
    for (int e : {0, 1, 2, 3, 6, 7, 8, 9, 10, 11, 12}) {
        auto s = aspectBase(e / 4, e); add("editor" + std::to_string(e), s);
    }
    { auto s = aspectBase(1, 6); s.control.sensitivity = -1; add("editor6_factory", s); }
    { auto s = aspectBase(1, 6); s.control.error = true; add("editor6_error", s); }
    { auto s = aspectBase(2, 10, false); add("editor10_off", s); }
    { auto s = aspectBase(1, 4); s.control.x = -1; s.control.y = -1; add("pad_empty", s); }
    { auto s = aspectBase(1, 4); s.control.down = true; s.control.x = 120; s.control.y = 150; s.control.trail[0] = {120, 150, true}; s.control.count = 1; add("pad_pressed", s); }
    { auto s = aspectBase(1, 4); s.control.down = true; s.control.x = 300; s.control.y = 200;
      for (int i = 0; i < 32; ++i) s.control.trail[i] = {int16_t(20 + i * 8), int16_t(100 + i * 3), i == 0}; s.control.count = 32; add("pad_trail32", s); }
    { auto s = aspectBase(1, 4); s.control.down = false; s.control.x = 33; s.control.y = 144; s.control.trail[0] = {33, 144, true}; s.control.count = 1; add("pad_released", s); }
    { auto s = aspectBase(5); add("tab5", s); }
    { auto s = aspectBase(-2); add("tab_neg", s); }
    { auto s = aspectBase(2, 8); s.themeName = longTheme(); add("longest_theme", s); }
    { auto s = aspectBase(2); s.themeName = longTheme(); s.sweepName = longTheme(); s.alertName = longTheme(); add("longest_cards", s); }
    return v;
}

}  // namespace v2sf
