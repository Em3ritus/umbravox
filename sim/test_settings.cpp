// Host tests for the settings a theme switch introduces.
//
// The comparator is the case that matters. It lives here rather than in
// device/prefs.cpp because prefs.cpp pulls in Arduino.h and cannot be built
// on a host -- and a comparator that silently forgets a field stops the save
// timer from ever firing, which is a bug this project has already had once.
#include "../ui/nav.h"
#include "../ui/palette.h"
#include "../ui/themepack.h"
#include <stdio.h>
#include <string.h>
#include <new>
#include <cstddef>

static int fails = 0;

static void check(const char* what, bool ok) {
    printf(ok ? "  ok   %s\n" : "  FAIL %s\n", what);
    if (!ok) fails++;
}

// A hand-built pack (no parser needed): status colours that pass the contrast
// check, and the caller's sweep offering and starting sweep.
static themepack::Pack mkPack(const char* name, uint16_t sweeps, uint8_t sweep) {
    themepack::Pack p;
    memset(&p, 0, sizeof p);
    snprintf(p.name, sizeof p.name, "%s", name);
    snprintf(p.header, sizeof p.header, "%s", name);
    p.dial = themepack::DIAL_COMPACT;
    p.centre = themepack::CENTRE_HEPTAGRAM;
    p.sweeps = sweeps;
    p.sweep = sweep;
    for (int i = 0; i < themepack::N_COLORS; i++) p.color[i] = (uint16_t)(0x2104 * (i + 1));
    p.color[themepack::R_VOID] = 0x0000;
    p.color[themepack::R_AMBER] = 0xFFE0;
    p.color[themepack::R_RED] = 0xF800;
    return p;
}

int main() {
    using namespace ui;

    // Two packs, so every theme loop below reaches past the built-ins: one
    // that offers every sweep, and one that omits RADAR and starts on STAR.
    const int fullId = pal::addPack(mkPack("FULL", 0x07FF, SW_RADAR), nullptr);
    const int noRadarId = pal::addPack(
        mkPack("NORADAR", (uint16_t)((1u << SW_STAR) | (1u << SW_PULSE)), SW_STAR), nullptr);
    check("packs loaded for the loops", fullId == pal::TH_COUNT && noRadarId == pal::TH_COUNT+1 && pal::themeCount() == pal::TH_COUNT+2);

    // Adding a field to Settings must not quietly widen what this test treats
    // as padding. A byte the constructor never writes is indistinguishable
    // from padding by the heuristic below -- which is true of real padding,
    // and equally true of a new field someone declared without a default
    // member initializer. That field would be skipped, and skipping a field
    // is the exact failure this test exists to catch.
    //
    // So: grow the struct and this assert fires. Give every new field a
    // default initializer, then update the size here deliberately.
    //
    // 12 -> 14 with autoLog: one new field plus the initialised `spare` byte
    // that keeps the struct padding-free (see ui/model.h). The size is not a
    // stored format -- device/prefs.cpp writes every field under its own NVS
    // key -- so widening it migrates nothing.
    //
    // Still 14 with orient (portrait mode): it took the reserved `spare`
    // byte, as model.h asked the next setting to. No padding was added and
    // none removed; the next setting after orient widens the struct.
    // Bridge state and remembered app keep the struct padding-free at 18 bytes.
    // 28 -> 30 with alertRepeat (a uint16_t after sound: still no padding).
    static_assert(sizeof(Settings) == 30,
                  "Settings changed size -- see the padding note above, and "
                  "confirm every field has a default member initializer");

    printf("equality covers every field:\n");
    {
        // Walk the struct a byte at a time. A field added later but left out
        // of settingsEqual() is caught here without anyone remembering to
        // add a case, which is the only way this stays true.
        // Padding is not a field. Build two Settings over buffers that start
        // as 0x00 and 0xFF: default-initialising writes every member but
        // leaves padding alone, so any byte that still differs is padding.
        alignas(Settings) unsigned char z[sizeof(Settings)], f[sizeof(Settings)];
        memset(z, 0x00, sizeof z);
        memset(f, 0xFF, sizeof f);
        new (z) Settings;
        new (f) Settings;

        // Clamping can pull a mutated byte straight back (a flipped theme is
        // out of range), so one mutation per byte proves little. Try several
        // masks on every theme's base, require that any mutation which
        // survives the clamp is noticed, and that every real byte had at
        // least one mutation survive -- otherwise it was never exercised.
        static const unsigned char MASKS[] = {0xFF, 0x01, 0x02, 0x04, 0x10};
        bool exercised[sizeof(Settings)] = {};
        // Settings has no padding (the `labels` member fills the slack
        // byte), so every byte the constructor leaves untouched is a field
        // someone forgot to initialise. Zero is what makes this heuristic
        // exact rather than approximate: with any slack, such a field could
        // hide in it with sizeof and the count unchanged.
        int padBytes = 0;
        for (size_t off = 0; off < sizeof(Settings); off++)
            if (z[off] != f[off]) padBytes++;
        check("no padding, no uninitialised field", padBytes == 0);
        {   Settings r; check("ALERT REPEAT defaults to 10 MIN", r.alertRepeat == 1);
            r.alertRepeat = 9; clampSettings(r); check("ALERT REPEAT junk clamps to 10 MIN", r.alertRepeat == 1);
            r.alertRepeat = 3; clampSettings(r); check("ALERT REPEAT keeps UNTIL REBOOT", r.alertRepeat == 3);
            Settings k; applyKnobStep(k, 15, 1); applyKnobStep(k, 15, 1); check("knob 15 steps up to 3", k.alertRepeat == 3);
            applyKnobStep(k, 15, 1); check("knob 15 wraps UNTIL REBOOT -> 1 MIN", k.alertRepeat == 0);
            applyKnobStep(k, 15, -1); check("knob 15 wraps 1 MIN -> UNTIL REBOOT", k.alertRepeat == 3);
            Settings j; applyKnobStep(j, 15, -1); check("knob 15 steps down to 0", j.alertRepeat == 0);
            Settings a2, b2; b2.alertRepeat = 2; check("settingsEqual sees ALERT REPEAT", !settingsEqual(a2, b2)); }

        { Settings c; c.bridgeApp = 3; clampSettings(c); check("bridgeApp 3 survives clamp", c.bridgeApp == 3);
          c.bridgeApp = 4; clampSettings(c); check("bridgeApp 4 clamps to 1", c.bridgeApp == 1);
          c.bleBridge = 3; clampSettings(c); check("bleBridge 3 survives clamp", c.bleBridge == 3);
          Settings a3, b3; a3.bridgeApp = 2; b3.bridgeApp = 3; check("settingsEqual sees bridgeApp 2->3", !settingsEqual(a3, b3));
          Settings k3; k3.bridgeApp = 2; applyKnobStep(k3, 9, 1); check("knob 9 steps 2->3", k3.bridgeApp == 3);
          applyKnobStep(k3, 9, 1); check("knob 9 wraps 3->1", k3.bridgeApp == 1); }

        int missed = 0;
        for (int th = 0; th < pal::themeCount(); th++) {
            Settings base;
            base.theme = (uint8_t)th;
            base.bridgeApp = 2;
            base.pcapEnabled=1;base.activeDiscovery=1; base.meshProfile=1; base.nodeDwellMs=150;
            base.bleBridge = 1; // high-byte corruption clamps to OFF, a detectable change
            base.sound = 1;     // likewise: a corrupt high byte clamps to NORMAL (2), which differs from 1
            base.alertRepeat = 2; // likewise: a corrupt high byte clamps to 10 MIN (1), which differs from 2
            clampSettings(base);
            for (size_t off = 0; off < sizeof(Settings); off++) {
                if (z[off] != f[off]) continue;     // padding, not a field
                for (unsigned char m : MASKS) {
                    Settings a = base, b = base;
                    reinterpret_cast<unsigned char*>(&b)[off] ^= m;
                    clampSettings(b);
                    if (memcmp(&a, &b, sizeof(Settings)) == 0) continue;  // clamped back
                    exercised[off] = true;
                    if (settingsEqual(a, b)) missed++;    // differs, yet "equal"
                }
            }
        }
        // Every byte is a setting now (orient took the old `spare`), so no
        // byte is exempt: each must have had a mutation survive the clamp.
        int unexercised = 0;
        for (size_t off = 0; off < sizeof(Settings); off++)
            if (z[off] == f[off] && !exercised[off]) unexercised++;
        check("no field differs without settingsEqual noticing", missed == 0);
        check("every field byte was actually exercised", unexercised == 0);
    }

    printf("equality is reflexive and specific:\n");
    {
        Settings a, b;
        check("identical settings compare equal", settingsEqual(a, b));
        b.theme = pal::TH_BAPH0MAU5;
        check("a theme change is detected", !settingsEqual(a, b));
        b = a; b.sweep = SW_STAR;
        check("a sweep change is detected", !settingsEqual(a, b));
        b = a; b.bright = (uint8_t)(a.bright + 1);
        check("an existing field is still detected", !settingsEqual(a, b));
        b = a; b.labels = 1;
        check("a label-mode change is detected", !settingsEqual(a, b));
        b = a; b.alertStyle = AL_VORTEX;
        check("an alert-style change is detected", !settingsEqual(a, b));
        b = a; b.autoLog = 1;
        check("an auto-log change is detected", !settingsEqual(a, b));
        b = a; b.orient = ORIENT_PORTRAIT;
        check("an orientation change is detected", !settingsEqual(a, b));
    }

    printf("clamping survives a corrupt store:\n");
    {
        Settings s;
        s.theme = 200;
        clampSettings(s);
        check("out-of-range theme falls back", s.theme < pal::TH_COUNT);

        s = Settings();
        s.sweep = 200;
        clampSettings(s);
        check("out-of-range sweep falls back", s.sweep < SW_COUNT);

        s = Settings();
        s.alertStyle = 200;
        clampSettings(s);
        check("out-of-range alert style falls back", s.alertStyle < ALERT_STYLE_COUNT);

        s = Settings();
        check("auto-log defaults OFF", s.autoLog == 0);
        s.autoLog = 1;
        clampSettings(s);
        check("auto-log ON is kept", s.autoLog == 1);
        s.autoLog = 2;
        clampSettings(s);
        check("unknown auto-log value clamps to OFF", s.autoLog == 0);
        s.autoLog = 255;
        clampSettings(s);
        check("0xFF auto-log (erased flash) clamps to OFF", s.autoLog == 0);
    }

    printf("orientation:\n");
    {
        Settings s;
        check("orientation defaults to LANDSCAPE", s.orient == ORIENT_LANDSCAPE);
        State st;
        check("a default State selects LANDSCAPE", st.set.orient == ORIENT_LANDSCAPE);
        check("portrait is allowed on a host by default", portraitAllowed());
        s.orient = ORIENT_PORTRAIT;
        clampSettings(s);
        check("PORTRAIT is kept", s.orient == ORIENT_PORTRAIT);
        Settings t = s;
        check("round trip: PORTRAIT copies and compares equal", settingsEqual(s, t) && t.orient == ORIENT_PORTRAIT);
        s.orient = 2;
        clampSettings(s);
        check("unknown orientation clamps to LANDSCAPE", s.orient == ORIENT_LANDSCAPE);
        s.orient = 0xFF;
        clampSettings(s);
        check("0xFF orientation (erased flash) clamps to LANDSCAPE", s.orient == ORIENT_LANDSCAPE);
        setPortraitAllowed(false);
        s.orient = ORIENT_PORTRAIT;
        clampSettings(s);
        check("a landscape-only board clamps PORTRAIT to LANDSCAPE", s.orient == ORIENT_LANDSCAPE);
        setPortraitAllowed(true);
        s.orient = ORIENT_PORTRAIT;
        clampSettings(s);
        check("...and keeps it once portrait is allowed again", s.orient == ORIENT_PORTRAIT);
    }

    printf("a sweep must be available on its theme:\n");
    {
        Settings s;
        s.theme = pal::TH_BAPH0MAU5;
        s.sweep = SW_GAZE;
        clampSettings(s);
        check("gaze survives on baph0mau5", s.sweep == SW_GAZE);

        s.theme = pal::TH_UMBRAVOX;        // the gaze has no eyes here
        clampSettings(s);
        check("gaze falls back to radar on umbravox", s.sweep == SW_RADAR);

        s.sweep = SW_STAR;
        clampSettings(s);
        check("star is kept on umbravox", s.sweep == SW_STAR);
    }

    printf("pack themes clamp against the loaded table:\n");
    {
        Settings s;
        s.theme = (uint8_t)fullId;
        s.sweep = SW_GAZE;
        clampSettings(s);
        check("a loaded pack id is kept", s.theme == fullId && s.sweep == SW_GAZE);

        s = Settings();
        s.theme = (uint8_t)(pal::themeCount() - 1);
        clampSettings(s);
        check("the last pack id is kept", s.theme == pal::themeCount() - 1);

        s = Settings();
        s.theme = (uint8_t)pal::themeCount();       // one past the last pack
        clampSettings(s);
        check("an id past the packs snaps to UMBRAVOX", s.theme == pal::TH_UMBRAVOX);

        s = Settings();
        s.theme = (uint8_t)noRadarId;               // default sweep is RADAR
        clampSettings(s);
        check("a pack without radar falls back to its own start sweep", s.sweep == SW_STAR);

        s.sweep = SW_GAZE;                          // withdrawn by this pack
        clampSettings(s);
        check("a withdrawn sweep falls back to the pack's start", s.sweep == SW_STAR);

        s.sweep = SW_PULSE;                         // offered: kept
        clampSettings(s);
        check("an offered sweep is kept on the pack", s.sweep == SW_PULSE);
    }

    printf("the mask matches the enum:\n");
    {
        check("umbravox offers radar",  pal::sweepMask(pal::TH_UMBRAVOX) & (1 << SW_RADAR));
        check("umbravox refuses gaze", !(pal::sweepMask(pal::TH_UMBRAVOX) & (1 << SW_GAZE)));
        check("baph0mau5 offers gaze",    pal::sweepMask(pal::TH_BAPH0MAU5) & (1 << SW_GAZE));
        for (int s = 0; s < SW_COUNT; s++)
            check("baph0mau5 offers every sweep",
                  pal::sweepMask(pal::TH_BAPH0MAU5) & (1 << s));
    }

    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
