// The Menu and Detail states stage 6a draws and tests (plan Tasks 3, 6, 7; spec "Testing"): built from menu_fixture.h and
// detail_fixture.h, one function per screen, one enum value per state. The strings are shaped as uiproj::detail writes them
// (ui/project.h). Scenes point at function-local statics, so a scene is valid for the life of the program and the next call
// for the same state rewrites the same storage. No ui/project.h here (it needs the OUI and signature objects), so any test
// can include this.
#pragma once
#include "menu_fixture.h"
#include "detail_fixture.h"
#include <cstring>

namespace v2mdx {

// Menu: the brand labels and the plain labels (set.labels).
enum MenuState { MN_BRAND, MN_PLAIN, MN_N };
inline const char* menuName(MenuState s) {
    static const char* const k[MN_N] = {"brand", "plain"};
    return s < MN_N ? k[s] : "";
}
inline menr::MenuScene menu(MenuState st, uint8_t theme = 0, uint32_t now = 5000) { return menfix::demo(theme, st == MN_PLAIN, now); }

// Detail. The base is a located 2.4 GHz AP with a HIGH threat, 12 history samples and 2 of 2 clients, no drops.
// Pages: Wi-Fi 0/1/2, BLE 0/1. GONE (on page 0, and on page 2: no page mode stays on). Open auth; not located; threat MED,
// LOW and none; history 0 and 28 (ui::HIST_N). Clients: unavailable, none observed, 1, 2 (= WIFI_P2), paged (3-4 of 5:
// both arrows page), the last page (5 of 5: only prev pages), drops nonzero. Review Focus 4: a 32-char SSID, <HIDDEN>, a
// fact line longer than v1's clip (95 chars, DetailStore's facts_[96]), a 3-digit client count (121-122 / 123); LONGEST sets
// every string at its longest v1 size (auth 111, cipher 23, threat and why 32, ages 7, client lines 79, counters 2^32-1).
enum DetailState { DT_WIFI_P0, DT_WIFI_P1, DT_WIFI_P2, DT_BLE_P0, DT_BLE_P1, DT_GONE, DT_GONE_P2,
                   DT_OPEN, DT_UNLOCATED, DT_THREAT_MED, DT_THREAT_LOW, DT_THREAT_NONE, DT_HIST0, DT_HIST28,
                   DT_C_UNAVAIL, DT_C_NONE, DT_C_ONE, DT_C_PAGED, DT_C_LAST, DT_DROPS,
                   DT_LONG_SSID, DT_HIDDEN, DT_FACT_LONG, DT_C_3DIGIT, DT_LONGEST, DT_N };
inline const char* detailName(DetailState s) {
    static const char* const k[DT_N] = {"wifi_p0", "wifi_p1", "wifi_p2", "ble_p0", "ble_p1", "gone", "gone_p2",
                                        "open", "unlocated", "threat_med", "threat_low", "threat_none", "hist0", "hist28",
                                        "c_unavail", "c_none", "c_one", "c_paged", "c_last", "drops",
                                        "long_ssid", "hidden", "fact_long", "c_3digit", "longest"};
    return s < DT_N ? k[s] : "";
}

// The strings of the longest state (exact lengths noted; the test checks them).
inline const char* longSsid() { return "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345"; }   // 32, all an SSID holds
inline const char* longFact() {                                                // 95, DetailStore facts_[96]
    return "SSID RESOLVED: ASSOC EXCHANGE / A FACT LINE THAT RUNS PAST THE CLIP OF SEVENTY THREE CHARACTERS";
}
inline const char* longClient() {                                              // 79, DetailStore clientLines_[80]
    return "CH165 LOCAL MAC / VENDOR UNKNOWN / AND A LINE THAT IS LONGER THAN A CLIENT CARD";
}
inline const char* longAuth() {                                                // 111, DetailStore auth_[112]
    return "WPA2-PSK WPA2-ENT WPA3-SAE WPA3-ENT-192 OWE WEP TKIP CCMP GCMP-256 PMF-REQ FT-PSK FT-SAE FILS-SHA384 OSEN WPS-L";
}

inline detr::DetailScene detail(DetailState st, uint8_t theme = 0, uint32_t now = 5000) {
    static int8_t hist28[ui::HIST_N];
    for (int i = 0; i < ui::HIST_N; ++i) hist28[i] = (int8_t)(-92 + i * 2 + (i % 3));
    static const char* const kFacts[7] = {"OUI ESPRESSIF", "OBSERVATIONS 412", "CAPS HT VHT ", "WIDTH 80 MHz / COUNTRY US",
                                          "WPS ADVERTISED / UNLOCKED", "BEACON 100 TU / CAP 0x0431", "SSID RESOLVED: AP FRAME"};
    static const char* const kBleFacts[7] = {"OUI NOT INFERRED FOR BLE", "OBSERVATIONS NOT COUNTED", "CAPS NOT REPORTED",
                                             "WIDTH ? MHz / COUNTRY ?", "WPS NOT REPORTED", "BEACON / CAP NOT REPORTED",
                                             "FIRST 3H AGO / LAST 2S AGO"};
    static const char* const kClients[2][3] = {{"AA:BB:CC:00:00:01  -60 dBm", "DATA+ASSOC / 12S AGO / 340 FR", "CH6 ESPRESSIF"},
                                               {"DA:BB:CC:00:00:02  RSSI ?", "DATA / 40S AGO / 9 FR", "CH6 LOCAL MAC / VENDOR UNKNOWN"}};
    detr::DetailScene s = detfix::demo(theme, true, now);
    s.located = true; s.lat7 = -337000000; s.lon7 = 1512000000; s.bestRssi = -61; s.coordinates = "-33.7000000, 151.2000000";
    s.cipher = "CCMP";
    for (int i = 0; i < 7; ++i) s.facts[i] = kFacts[i];
    s.clients = ui::ClientList{}; s.clients.available = true; s.clients.total = 2; s.clients.offset = 0; s.clients.count = 2;
    for (int i = 0; i < 2; ++i) for (int j = 0; j < 3; ++j) s.clientLines[i][j] = kClients[i][j];
    auto ble = [&]() {
        s.name = "TILE-TAG"; s.mac = "66:55:44:33:22:11"; s.bandChan = "BLE"; s.band = ui::BAND_BLE; s.rssi = -80;
        s.auth = ""; s.cipher = ""; s.authOpen = false; s.threat = ""; s.why = ""; s.located = false; s.coordinates = "";
        for (int i = 0; i < 7; ++i) s.facts[i] = kBleFacts[i];
        s.clients = ui::ClientList{};
        for (int i = 0; i < 2; ++i) for (int j = 0; j < 3; ++j) s.clientLines[i][j] = "";
    };
    auto clientsOf = [&](bool available, uint16_t total, uint16_t offset, uint8_t count) {
        s.page = 2; s.clients.available = available; s.clients.total = total; s.clients.offset = offset; s.clients.count = count;
        for (int i = count; i < 2; ++i) for (int j = 0; j < 3; ++j) s.clientLines[i][j] = "";   // DetailStore blanks the rest
    };
    switch (st) {
    case DT_WIFI_P0: break;
    case DT_WIFI_P1: s.page = 1; break;
    case DT_WIFI_P2: s.page = 2; break;
    case DT_BLE_P0: ble(); break;
    case DT_BLE_P1: ble(); s.page = 1; break;
    case DT_GONE: s = detfix::demo(theme, false, now); break;
    case DT_GONE_P2: s = detfix::demo(theme, false, now); s.page = 2; break;
    case DT_OPEN: s.auth = "OPEN"; s.cipher = ""; s.authOpen = true; break;
    case DT_UNLOCATED: s.located = false; s.lat7 = s.lon7 = 0; s.bestRssi = 0; s.coordinates = ""; break;
    case DT_THREAT_MED: s.conf = 1; break;
    case DT_THREAT_LOW: s.conf = 0; break;
    case DT_THREAT_NONE: s.threat = ""; s.why = ""; s.conf = 0; break;
    case DT_HIST0: s.hist = nullptr; s.histN = 0; break;
    case DT_HIST28: s.hist = hist28; s.histN = ui::HIST_N; break;
    case DT_C_UNAVAIL: clientsOf(false, 0, 0, 0); break;
    case DT_C_NONE: clientsOf(true, 0, 0, 0); break;
    case DT_C_ONE: clientsOf(true, 1, 0, 1); break;
    case DT_C_PAGED: clientsOf(true, 5, 2, 2); break;
    case DT_C_LAST: clientsOf(true, 5, 4, 1); break;
    case DT_DROPS: s.page = 2; s.clients.drops = 3; s.clients.evictions = 1; break;
    case DT_LONG_SSID: s.name = longSsid(); break;
    case DT_HIDDEN: s.name = ""; break;
    case DT_FACT_LONG: s.page = 1; s.facts[3] = longFact(); break;
    case DT_C_3DIGIT: clientsOf(true, 123, 120, 2); break;
    case DT_LONGEST:
        s.name = longSsid(); s.mac = "AA:BB:CC:DD:EE:FF"; s.bandChan = "5GHZ CH165"; s.band = ui::BAND_5; s.rssi = -100;
        s.auth = longAuth(); s.cipher = "CCMP TKIP GCMP-256 WEP4"; s.threat = "ABCDEFGHIJKLMNOPQRSTUVWXYZ-THREA";
        s.why = "OUI+SSID+PROBE+NAME+SEQ+TIMING+X"; s.firstSeen = "1234567"; s.lastSeen = "7654321"; s.bestRssi = -100;
        s.coordinates = "-180.0000000, -180.0000000"; s.facts[3] = longFact();
        clientsOf(true, 65535, 65532, 2);
        s.clientLines[0][2] = longClient(); s.clientLines[1][2] = longClient();
        s.clients.drops = 4294967295u; s.clients.evictions = 4294967295u;
        break;
    default: break;
    }
    return s;
}

}  // namespace v2mdx
