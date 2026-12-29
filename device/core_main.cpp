// Screenless core firmware: a XIAO ESP32-C5 (or the C5 dev kit) that does the handheld's sensing with no
// screen and no card, and is driven by Rune over BLE or USB.
//
// Unlike the coordinator (coord_main.cpp), which is the middle tier and never sniffs, the core is the top
// of its own mesh, exactly as the handheld is when it runs the mesh alone:
//
//   * its own Wi-Fi capture (cap) and BLE scan (blescan), both passive, into the same dedup tables;
//   * meshcore over the full band for its nodes, enroll for letting nodes join (BOOT, `cluster accept`
//     from Rune, or at power-up when no network was ever formed);
//   * the bridge fixed to RUNE (ble_bridge.cpp) and the same Sigil session on USB (rune_usb.cpp);
//   * optional UART GPS (build with -DCORE_GPS_RX=<gpio>), otherwise Rune positions sightings itself.
//
// No SD: nothing is logged here (Rune logs), so the tables roll over at the logger's threshold with
// nothing to flush. The mesh network id is kept in NVS (prefs, the handheld's own "netid" key).
//
// BOOT button (core_button.h): a short press opens the BLE pairing window and node enrolment; a 5 s hold
// forgets every bonded host. LED: slow blink idle, fast blink while a window is open, solid while a host
// is connected over BLE.
//
// Passive only: the radio output is our own GATT server and our own fleet's ESP-NOW (meshcore, enroll).
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include "core_button.h"
#include "capture.h"
#include "blescan.h"
#include "meshcore.h"
#include "meshlive.h"
#include "mesh.h"
#include "enroll.h"
#include "prefs.h"
#include "applog.h"
#include "ble_bridge.h"
#include "ble_bridge_protocol.h"
#include "rune_usb.h"
#include "fw_version.h"
#include "gnss.h"
#include "gpstrack.h"

namespace {

// --- board ----------------------------------------------------------------
// BOOT is the C5's download-mode strapping pin, GPIO28, on both boards (pulled up; low when pressed).
#ifndef CORE_BOOT_PIN
#define CORE_BOOT_PIN 28
#endif
#if defined(UMBRAVOX_CORE_XIAO)
// The XIAO ESP32-C5's user LED is GPIO27 (Seeed's XIAO_ESP32C5 variant, LED_BUILTIN). This env builds
// on the generic C5 board, whose LED_BUILTIN is the dev kit's RGB LED, so the pin is named here.
#ifndef CORE_LED_PIN
#define CORE_LED_PIN 27
#endif
#ifndef CORE_LED_ON
#define CORE_LED_ON LOW            // Seeed XIAO user LEDs light with the pin low
#endif
#elif defined(RGB_BUILTIN)
// The dev kit's addressable RGB LED (GPIO27): digitalWrite on RGB_BUILTIN drives it white or off.
#define CORE_LED_PIN RGB_BUILTIN
#define CORE_LED_ON HIGH
#endif

constexpr const char* BOARD_NAME =
#if defined(UMBRAVOX_CORE_XIAO)
    "XIAO ESP32-C5";
#else
    "ESP32-C5 dev kit";
#endif

corebutton::Button button;

// --- LED ----------------------------------------------------------------
#if defined(CORE_LED_PIN)
int ledLevel = -1;                       // written only on change (the dev kit's LED is a serial RGB)
void led(bool on) {
    const int level = on ? CORE_LED_ON : !CORE_LED_ON;
    if (level == ledLevel) return;
    ledLevel = level;
    digitalWrite(CORE_LED_PIN, level);
}
void ledTick(uint32_t now, bool connected, bool windowOpen) {
    if (connected) led(true);                                  // solid: a host is connected
    else if (windowOpen) led((now / 100) % 2 == 0);            // fast: pairing / enrolment open
    else led((now / 1000) % 2 == 0);                           // slow: idle
}
#else
void ledTick(uint32_t, bool, bool) {}
#endif

// --- console --------------------------------------------------------------
// One line at a time; a Sigil command goes to the USB session first, as on the handheld.
char line[160];
size_t lineLen = 0;
bool overlong = false;

void status(uint32_t now) {
    const auto b = blebridge::stats();
    Serial.printf("core: t=%lus wifi=%u ble=%u nodes=%d net=%u enrol=%s pair=%s bridge=%s bonds=%d "
                  "heap=%u internal=%u min=%u psram=%u\n",
                  (unsigned long)(now / 1000), (unsigned)cap::uniques(), (unsigned)blescan::uniques(),
                  meshcore::count(), (unsigned)mesh::netId, enroll::active(now) ? "open" : "closed",
                  blebridge::pairingOpen(now) ? "open" : "closed", blebridge::status(), b.bonds,
                  (unsigned)ESP.getFreeHeap(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)ESP.getFreePsram());
}

void openWindows(uint32_t now) {
    blebridge::openPairing(now);
    enroll::open(now);
}

void consoleLine(const char* l, uint32_t now) {
    if (usbrune::command(l)) return;                       // Rune's Sigil command
    if (!*l) return;
    if (!strcmp(l, "STATUS")) status(now);
    else if (!strcmp(l, "PAIR")) openWindows(now);          // same as a BOOT press
    else if (!strcmp(l, "ENROLL")) enroll::open(now);
    else if (!strcmp(l, "FORGET")) blebridge::forgetPhones();
    else if (!strcmp(l, "REBOOT")) { Serial.println("rebooting"); Serial.flush(); delay(100); ESP.restart(); }
    else Serial.println("unknown command (STATUS PAIR ENROLL FORGET REBOOT)");
}

void pollConsole(uint32_t now) {
    while (Serial.available()) {
        const char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            line[lineLen] = 0;
            if (overlong) Serial.printf("ERR line too long (max %u)\n", (unsigned)(sizeof line - 1));
            else consoleLine(line, now);
            lineLen = 0; overlong = false;
            continue;
        }
        if (lineLen + 1 < sizeof line) line[lineLen++] = c;
        else overlong = true;
    }
}

// --- mesh camping (as main.cpp: the handheld running the mesh alone, no coordinators) -----------
bool camped = false;
meshlive::CampHold hold;
void campTick(uint32_t now) {
    const int nodes = meshcore::count();
    const bool want = meshlive::wantCamp(hold, nodes, false, 0, enroll::active(now), now);
    if (want == camped) return;
    camped = want;
    cap::setCamp(want ? mesh::REPORT_CHAN : 0);
    Serial.printf("mesh: %s\n", want ? (nodes > 0 ? "nodes present -- core holding the report channel"
                                        : enroll::active(now) ? "enrol window open -- core holding the report channel"
                                        : "nodes gone -- core holding the report channel a while")
                                     : "no nodes -- core sweeping again");
}

// --- optional GPS -----------------------------------------------------------
#if defined(CORE_GPS_RX)
#ifndef CORE_GPS_TX
#define CORE_GPS_TX -1
#endif
#ifndef CORE_GPS_BAUD
#define CORE_GPS_BAUD 9600
#endif
HardwareSerial gpsPort(1);
uint32_t trackAt = 0;
void gpsTick(uint32_t now) {
    while (gpsPort.available()) ui::Gnss::feed((char)gpsPort.read(), millis());
    if (now - trackAt >= 1000) {
        trackAt = now;
        const bool live = ui::Gnss::fresh(now);
        gpstrack::push(now, live, ui::Gnss::fix().lat7, ui::Gnss::fix().lon7);
    }
}
#else
void gpsTick(uint32_t) {}
#endif

uint32_t statusAt = 0;

} // namespace

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.printf("UMBRAVOX core %s (%s)\n", UMBRAVOX_VERSION, BOARD_NAME);
    Serial.printf("chip  : %s rev %d\n", ESP.getChipModel(), ESP.getChipRevision());
    Serial.printf("heap  : %u free, internal %u\n", (unsigned)ESP.getFreeHeap(),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    Serial.printf("psram : %u bytes (%u free)\n", (unsigned)ESP.getPsramSize(), (unsigned)ESP.getFreePsram());
    if (!ESP.getPsramSize())
        Serial.println("core: no PSRAM -- the capture tables need it; this board cannot run the core");

    pinMode(CORE_BOOT_PIN, INPUT_PULLUP);
#if defined(CORE_LED_PIN)
    pinMode(CORE_LED_PIN, OUTPUT);
    led(true);
#endif

    // NVS first: meshcore and enroll read the network id.
    if (!prefs::begin()) Serial.println("prefs: NVS unavailable, the network id will not persist");
    mesh::netId = prefs::netId(mesh::netId);   // NVS overrides the build default
    Serial.printf("mesh: network id %u%s\n", (unsigned)mesh::netId,
                  mesh::netId == 0 ? " (open -- enrolment opens now)" : "");

#if defined(CORE_GPS_RX)
    gpsPort.setRxBufferSize(2048);
    gpsPort.begin(CORE_GPS_BAUD, SERIAL_8N1, CORE_GPS_RX, CORE_GPS_TX);
    Serial.printf("gps   : UART on GPIO %d @ %d\n", (int)CORE_GPS_RX, (int)CORE_GPS_BAUD);
#endif

    // Passive capture, as the handheld's defaults: no probe requests, no active BLE scan.
    cap::begin();
    blescan::begin();
    cap::setActive(false);
    blescan::setActive(false);
    meshcore::begin();
    meshcore::setTiming(0, 220, false);         // the handheld's defaults (Tracking, 220 ms, passive)

    // blescan::begin() brought up the BLE stack; the bridge adds its GATT server to it.
    blebridge::setMode(bridgewire::RUNE);
    Serial.printf("bridge: %s as %s\n", blebridge::status(), blebridge::deviceName());

    // A core whose network was never formed lets nodes join at power-up (the BLE pairing window does not
    // open by itself: only BOOT opens it).
    if (mesh::netId == 0) enroll::open(millis());
    status(millis());
}

void loop() {
    const uint32_t now = millis();
    pollConsole(now);
    usbrune::pump();
    gpsTick(now);

    cap::tick(millis());
    meshcore::tick(millis());
    enroll::tick(millis());
    blescan::tick(millis());
    blebridge::tick(millis());     // also latches the pairing window's expiry every pass
    campTick(millis());

    // No logger to wait for: roll the tables at the logger's own threshold.
    if (applog::rolloverDue(cap::uniques(), blescan::uniques())) {
        Serial.printf("core: tables rolled over (wifi %u, ble %u)\n",
                      (unsigned)cap::uniques(), (unsigned)blescan::uniques());
        cap::rollover();
        blescan::rollover();
    }

    switch (corebutton::update(button, digitalRead(CORE_BOOT_PIN) == LOW, millis())) {
    case corebutton::OPEN:
        Serial.println("core: BOOT -- pairing window and node enrolment open");
        openWindows(millis());
        break;
    case corebutton::FORGET:
        Serial.println("core: BOOT held -- forgetting every bonded host");
        blebridge::forgetPhones();
        break;
    case corebutton::NONE: break;
    }
    {
        const uint32_t t = millis();
        ledTick(t, blebridge::stats().connected, blebridge::pairingOpen(t) || enroll::active(t));
    }

    if (now - statusAt >= 10000) { statusAt = now; status(now); }
    delay(1);
}
