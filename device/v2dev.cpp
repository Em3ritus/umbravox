// v2dev.cpp -- see v2dev.h. Only the ws-c5-35-v2 build (UMBRAVOX_V2) compiles this.
#if defined(UMBRAVOX_V2)
#include "v2dev.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <new>
#include <stdio.h>
#include <string.h>
#include "sdlog.h"
#include "elog.h"
#include "touch.h"
#include "engine_adapter.h"
#include "../ui/v2/theme.h"
#include "../ui/v2/builtin.h"
#include "../ui/v2/runner.h"
#include "../ui/v2/assets.h"
#include "../ui/v2/escape.h"
#include "../ui/v2/boot_choice.h"

namespace v2dev {
namespace {

constexpr const char* NS = "aether";         // device/prefs.cpp's namespace
constexpr const char* GUARD_KEY = "v2load";  // folder name while it loads
constexpr const char* V2TXT = "/themes/v2.txt";
constexpr uint32_t V2TXT_CAP = 64;

v2theme::Theme* builtin_ = nullptr;          // PSRAM
v2theme::Theme* sd_ = nullptr;               // PSRAM; null unless an SD theme loaded
// Everything else the runner keeps, in PSRAM (ws-c5-35-engine's .dram0.bss is at its cap: no big statics here).
struct Live {
    v2run::Runner runner;
    v2assets::Loaded assets;                 // the SD theme's pictures and fonts (none for the built-in)
    scanr::ChromeState chrome;               // the last snapshot's chrome state, for taps
    bool v1Chrome = false, shownV1 = false;
    uint8_t lastNav = 0xFF;                  // nav.screen at the last tick (follow only on a change)
};
Live* live_ = nullptr;
v2esc::Detector escape_;
bool ready_ = false, started_ = false;
int skipped_ = 0;

void* psram(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }

struct SdCtx { char dir[48]; };

// The loader's Source over /themes/<folder>/. Measures first: never reads a file larger than cap.
long readSd(void* ctx, const char* path, char* buf, size_t cap) {
    char full[96];
    if (snprintf(full, sizeof full, "%s/%s", static_cast<const SdCtx*>(ctx)->dir, path) >= (int)sizeof full) return -1;
    const uint32_t sz = sdlog::sizeOf(full);
    if (sz == 0) return -1;
    if (sz > cap) return -2;
    const uint32_t n = sdlog::readFile(full, reinterpret_cast<uint8_t*>(buf), (uint32_t)cap);
    return n == sz ? (long)n : -3;           // -3: the loader reports "could not be read"
}
long sizeSd(void* ctx, const char* path) {
    char full[96];
    if (snprintf(full, sizeof full, "%s/%s", static_cast<const SdCtx*>(ctx)->dir, path) >= (int)sizeof full) return -1;
    const uint32_t sz = sdlog::sizeOf(full);
    return sz ? (long)sz : -1;
}

// --- the engine adapter's hooks (engineadapter::V2Hooks) ---
void hookSnapshot(const scanr::ChromeState& c, bool v1Chrome) {
    live_->chrome = c;
    live_->v1Chrome = v1Chrome;
    const touch::Point p = touch::observed();
    live_->runner.present(c, millis(), p.any && p.panelX >= 0, p.panelX, p.panelY, v1Chrome, escape_);
}
void hookOver(scanr::S& s, bool v1Chrome) { live_->runner.over(s, live_->chrome, v1Chrome); }
bool hookBlockOnly() { return live_->runner.blockOnly(); }
bool hookPending() { return live_->runner.pending(); }
scanpres::StripScheduler::Slice hookNextSlice(int budget) { return live_->runner.nextSlice(budget); }
void hookHits(uieng::HitList& h, bool v1Chrome) { live_->runner.hits(h, v1Chrome); }
bool hookTap(int payload, uieng::Hit& out, bool& moved) {
    const v2theme::Theme* t = &live_->runner.theme();
    const int before = live_->runner.screen();
    const bool hit = live_->runner.tapHit(payload, live_->chrome, out);
    moved = live_->runner.screen() != before || &live_->runner.theme() != t;
    return hit;
}
bool hookHold(bool v1Chrome, uieng::Hit& out) { return live_->runner.hold(live_->chrome, v1Chrome, out); }
const engineadapter::V2Hooks kHooks = {&hookSnapshot, &hookOver, &hookBlockOnly, &hookPending, &hookNextSlice, &hookHits, &hookTap, &hookHold};

void holdTarget() {   // the touch sampler's one hold target follows the screen and the fallback
    const v2theme::Rect16 r = live_->runner.holdRect(live_->v1Chrome);
    touch::setHoldTarget(r.x, r.y, r.w, r.h);
    live_->shownV1 = live_->v1Chrome;
}

void refuse(const char* folder, const char* why) {
    Serial.printf("v2: %s: %s\n", folder, why);
    elog::event(elog::WARN, "v2", "%s: %s", folder, why);
    skipped_ = 1;
}

}  // namespace

void boot() {
    builtin_ = static_cast<v2theme::Theme*>(heap_caps_malloc(sizeof(v2theme::Theme), MALLOC_CAP_SPIRAM));
    char* scratch = static_cast<char*>(heap_caps_malloc(v2lim::MAX_SCREEN_FILE, MALLOC_CAP_SPIRAM));
    if (!builtin_ || !scratch || !v2builtin::load(*builtin_, scratch, v2lim::MAX_SCREEN_FILE)) {
        // A firmware bug (or no PSRAM): run today's UI with no runner and no way out to lose.
        elog::event(elog::ERR, "v2", "built-in theme not loaded (PSRAM %s)", builtin_ && scratch ? "ok" : "short");
        Serial.println("v2: built-in theme not loaded");
        free(builtin_); builtin_ = nullptr; free(scratch);
        return;
    }

    char guard[32] = "";
    Preferences nvs;
    const bool nvsOk = nvs.begin(NS, /*readOnly=*/false);
    if (nvsOk) nvs.getString(GUARD_KEY, guard, sizeof guard);

    // /themes/v2.txt: absent (or no card) means the built-in theme.
    char txt[V2TXT_CAP];
    const uint32_t tsz = sdlog::present() ? sdlog::sizeOf(V2TXT) : 0;
    v2boot::Choice c;
    if (tsz > V2TXT_CAP) {
        snprintf(c.why, sizeof c.why, "v2.txt: bad folder name");
        if (guard[0]) c = v2boot::choose(nullptr, 0, guard);
    } else {
        const uint32_t n = tsz ? sdlog::readFile(V2TXT, reinterpret_cast<uint8_t*>(txt), V2TXT_CAP) : 0;
        c = v2boot::choose(tsz && n == tsz ? txt : nullptr, n, guard);
    }
    if (guard[0] && nvsOk) nvs.remove(GUARD_KEY);
    if (c.why[0]) refuse(guard[0] ? guard : "v2.txt", strchr(c.why, ':') ? strchr(c.why, ':') + 2 : c.why);

    if (c.loadSd) {
        sd_ = static_cast<v2theme::Theme*>(heap_caps_malloc(sizeof(v2theme::Theme), MALLOC_CAP_SPIRAM));
        SdCtx ctx;
        snprintf(ctx.dir, sizeof ctx.dir, "/themes/%s", c.folder);
        char why[96] = "no PSRAM for the theme";
        bool ok = false;
        if (sd_) {
            if (nvsOk) nvs.putString(GUARD_KEY, c.folder);
            ok = v2theme::load(v2theme::Source{&readSd, &ctx, &sizeSd}, *sd_, scratch, v2lim::MAX_SCREEN_FILE, why, sizeof why);
        }
        live_ = static_cast<Live*>(psram(sizeof(Live)));
        if (live_) new (live_) Live();
        if (ok && !live_) { ok = false; snprintf(why, sizeof why, "no PSRAM for the runner"); }
        // The guard stays set through the art and fonts too: their parsers read the same untrusted card.
        if (ok && !v2assets::load(v2theme::Source{&readSd, &ctx, &sizeSd}, *sd_, live_->assets, &psram, &free, why, sizeof why)) ok = false;
        if (sd_ && nvsOk) nvs.remove(GUARD_KEY);
        if (ok) {
            Serial.printf("v2: %s: loaded \"%s\"\n", c.folder, sd_->name);
            elog::event(elog::INFO, "v2", "%s: loaded \"%s\"", c.folder, sd_->name);
        } else {
            refuse(c.folder, why);
            free(sd_); sd_ = nullptr;
        }
    }
    if (nvsOk) nvs.end();
    free(scratch);
    if (!live_) {
        live_ = static_cast<Live*>(psram(sizeof(Live)));
        if (!live_) {   // no PSRAM for the runner: today's UI, as with no built-in theme
            elog::event(elog::ERR, "v2", "runner not allocated");
            Serial.println("v2: runner not allocated");
            free(sd_); sd_ = nullptr;
            return;
        }
        new (live_) Live();
    }
    live_->runner.begin(sd_ ? sd_ : builtin_, builtin_);
    if (sd_) live_->runner.setAssets(&live_->assets.view);
    engineadapter::setV2(&kHooks);
    ready_ = true;
}

int skipped() { return skipped_; }

bool tick(ui::Nav& nav, uint32_t now) {
    if (!ready_) return false;
    v2run::Runner& r = live_->runner;
    if (!started_) {                          // first loop pass: the theme's start screen
        started_ = true;
        r.takeChanged();
        const uint8_t want = engineadapter::uiScreenOf((int)r.classic());
        live_->lastNav = want;
        holdTarget();
        if (nav.screen != want) { nav.screen = want; return true; }
        return false;
    }
    if (nav.screen != live_->lastNav) {       // the router moved (a body tap, or a "v2-go" hit): follow it once
        live_->lastNav = nav.screen;
        r.follow((uinav::Screen)engineadapter::navScreenOf(nav.screen));
    }
    const uint32_t downs = touch::touchDowns();   // read before the sample: a tap between the two restarts the hold
    const touch::Point p = touch::observed();
    if (escape_.sample(p.any && p.panelX >= 0, p.panelX, p.panelY, now, downs)) {
        r.escape();
        r.setAssets(nullptr);                 // the built-in theme has no pictures or fonts
        engineadapter::cancelInput();
        Serial.println("v2: escape");
        elog::event(elog::INFO, "v2", "escape to the built-in menu");
    }
    if (r.takeChanged()) {                    // a new theme screen: enter it, even when the v1 screen is the same one
        nav.screen = engineadapter::uiScreenOf((int)r.classic());
        live_->lastNav = nav.screen;
        holdTarget();
        return true;
    }
    if (live_->v1Chrome != live_->shownV1) holdTarget();
    return false;
}

}  // namespace v2dev
#endif
