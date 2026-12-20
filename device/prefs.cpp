#include "prefs.h"
#include <Arduino.h>
#include <Preferences.h>
#include "nav.h"
#include "palette.h"
#include "themepack.h"
#include "elog.h"

namespace prefs {
namespace {

constexpr const char* NS  = "aether";
constexpr uint8_t     VER = 4;          // bump when the layout changes
constexpr uint32_t    SETTLE_MS = 2000;

Preferences   nvs;
bool          ready = false;
ui::Settings  stored;                   // what is believed to be on flash
ui::Settings  lastSeen;                 // value at the previous tick
uint32_t      steadyAt = 0;             // when it last stopped changing

void write(const ui::Settings& s) {
    if (!ready) return;
    nvs.putUChar("ver",     VER);
    nvs.putUChar("bright",  s.bright);
    nvs.putUShort("dwell",  s.dwellMs);
    nvs.putUChar("bleduty", s.bleDuty);
    nvs.putUChar("blebridge", s.bleBridge);
    nvs.putUChar("bridgeapp", s.bridgeApp);
    nvs.putUChar("discoverytx",s.activeDiscovery);
    nvs.putUShort("nodedwell",s.nodeDwellMs);
    nvs.putUChar("meshprofile",s.meshProfile);
    nvs.putUChar("bands",   s.bands);
    nvs.putUChar("alertmin", s.alertMin);
    nvs.putUChar("sound",   (uint8_t)s.sound);
    nvs.putUChar("alertrep", (uint8_t)s.alertRepeat);
    nvs.putUChar("idle",    s.idleIdx);
    nvs.putUChar("idlemode", s.idleMode);
    nvs.putUChar("autolog", s.autoLog);
    // Durable fields are written and read individually. pcapEnabled is deliberately
    // session-only: stored/lastSeen below still track it so the timer settles,
    // but recording is never resumed by loading preferences.
    nvs.putUChar("theme",   s.theme);
    // A pack is saved by NAME as well: its id is only its slot in this boot's
    // load order, which adding or removing another pack shifts. Cleared (an
    // empty string, which load() reads as "no pack") for a built-in.
    nvs.putString("pack", s.theme >= pal::TH_COUNT ? pal::themeName(s.theme) : "");
    nvs.putUChar("sweep",   s.sweep);
    nvs.putUChar("labels",  s.labels);
    nvs.putUChar("alertsty", s.alertStyle);
    nvs.putUChar("orient",  s.orient);
    stored = s;
    lastSeen = s;
}

} // namespace

bool begin() {
    if (!ready) ready = nvs.begin(NS, /*readOnly=*/false);
    return ready;
}

bool load(ui::Settings& s) {
    begin();
    if (!ready) {
        Serial.println("prefs: NVS unavailable, using defaults");
        return false;
    }

    const uint8_t ver = nvs.getUChar("ver", 0);
    if (ver != VER) {
        // Nothing stored, or stored by a layout this build does not know.
        // Defaults win and are written back, rather than guessing at a
        // migration for a format that has only ever had one version.
        Serial.printf("prefs: no usable store (ver %u), writing defaults\n", ver);
        write(s);
        lastSeen = s;
        return false;
    }

    ui::Settings in;
    in.bright  = nvs.getUChar("bright",  s.bright);
    in.dwellMs = nvs.getUShort("dwell",  s.dwellMs);
    in.bleDuty = nvs.getUChar("bleduty", s.bleDuty);
    in.bleBridge = nvs.getUChar("blebridge", s.bleBridge);
    in.activeDiscovery=nvs.getUChar("discoverytx",s.activeDiscovery);
    in.nodeDwellMs=nvs.getUShort("nodedwell",s.nodeDwellMs);
    in.meshProfile=nvs.getUChar("meshprofile",s.meshProfile);
    in.bridgeApp = nvs.getUChar("bridgeapp", in.bleBridge ? in.bleBridge : 1);
    if (in.bridgeApp < 1 || in.bridgeApp > 3) in.bridgeApp = 1;
    in.bands   = nvs.getUChar("bands",   s.bands);
    in.alertMin = nvs.getUChar("alertmin", s.alertMin);
    in.sound    = nvs.getUChar("sound",    (uint8_t)s.sound);   // absent on older stores -> NORMAL
    in.alertRepeat = nvs.getUChar("alertrep", (uint8_t)s.alertRepeat);   // absent on older stores -> 10 MIN
    in.idleIdx  = nvs.getUChar("idle",     s.idleIdx);
    in.idleMode = nvs.getUChar("idlemode", s.idleMode);   // absent on older stores -> DIM
    in.autoLog  = nvs.getUChar("autolog",  s.autoLog);    // absent on older stores -> OFF
    in.theme    = nvs.getUChar("theme",    s.theme);
    // The saved pack name, if any, decides the theme (see write()). Absent or
    // too long for any real pack name reads back as "" -- no pack. Resolved
    // BEFORE clamping, so a stale pack id is never trusted on its own.
    char pack[themepack::MAX_NAME + 1] = {};
    if (nvs.isKey("pack")) nvs.getString("pack", pack, sizeof pack);
    pack[sizeof pack - 1] = 0;
    in.theme    = pal::resolveSaved(pack, in.theme);
    if (pack[0] && in.theme == pal::TH_UMBRAVOX) {
        Serial.printf("prefs: saved theme pack \"%s\" not loaded, using UMBRAVOX\n", pack);
        // load() runs from loop(), after elog::begin() in setup(), so this lands in /diag.log.
        elog::event(elog::WARN, "theme", "saved theme '%s' is not on the card, using UMBRAVOX", pack);
    }
    in.sweep    = nvs.getUChar("sweep",    s.sweep);
    in.labels   = nvs.getUChar("labels",   s.labels);
    in.alertStyle = nvs.getUChar("alertsty", s.alertStyle);
    in.orient   = nvs.getUChar("orient",   s.orient);     // absent on older stores -> LANDSCAPE

    // Anything out of range is treated as corrupt and pulled back in, not
    // trusted because it came off flash.
    ui::clampSettings(in);
    s = in;
    stored = in;
    lastSeen = in;

    Serial.printf("prefs: loaded bright %u%%, dwell %ums, ble %u%%, bands %u, alert %u, repeat %u, theme %u (%s), sweep %u, %s\n",
                  in.bright, in.dwellMs, in.bleDuty, in.bands, in.alertMin, in.alertRepeat,
                  in.theme, pal::themeName(in.theme), in.sweep,
                  in.orient == ui::ORIENT_PORTRAIT ? "portrait" : "landscape");
    return true;
}

void tick(const ui::Settings& s, uint32_t nowMs) {
    if (!ready) return;

    // The timer keys off *changes*, not off differing from flash. Keying off
    // the difference from flash never fires: that difference persists until
    // the write, so the deadline is pushed back every tick and the write the
    // deadline was supposed to trigger never happens.
    if (!ui::settingsEqual(s, lastSeen)) {
        lastSeen = s;
        steadyAt = nowMs;
        return;
    }
    if (!ui::settingsEqual(s, stored) && (nowMs - steadyAt) >= SETTLE_MS) {
        write(s);
        Serial.println("prefs: saved");
    }
}

void flush(const ui::Settings& s) {
    if (!ui::settingsEqual(s, stored)) write(s);
}

void setLogging(bool on) {
    if (!ready) return;
    nvs.putUChar("logging", on ? 1 : 0);   // immediate: a brownout one second
                                           // after start must still resume
}

bool loggingWas() {
    begin();                             // setup() asks before load() has opened the store
    return ready && nvs.getUChar("logging", 0) != 0;
}

uint32_t nextBootId() {
    begin();                             // setup() asks before load() has opened the store
    if (!ready) return 0;
    const uint32_t n = nvs.getUInt("boot", 0) + 1;
    nvs.putUInt("boot", n);              // immediate, like setLogging
    return n;
}

void setNetId(uint8_t id) {
    if (!ready) return;
    nvs.putUChar("netid", id);          // immediate: an enrolment must survive a reboot
}

uint8_t netId(uint8_t deflt) {
    return ready ? nvs.getUChar("netid", deflt) : deflt;
}

} // namespace prefs
