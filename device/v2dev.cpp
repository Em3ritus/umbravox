// v2dev.cpp -- see v2dev.h. Only the ws-c5-35-v2 build (UMBRAVOX_V2) compiles this.
#if defined(UMBRAVOX_V2)
#include "v2dev.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <string.h>
#include "sdlog.h"
#include "elog.h"
#include "touch.h"
#include "engine_adapter.h"
#include "../ui/v2/theme.h"
#include "../ui/v2/builtin.h"
#include "../ui/v2/runner.h"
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
v2run::Runner runner_;
v2esc::Detector escape_;
bool ready_ = false, started_ = false;
int skipped_ = 0;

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
            ok = v2theme::load(v2theme::Source{&readSd, &ctx}, *sd_, scratch, v2lim::MAX_SCREEN_FILE, why, sizeof why);
            if (nvsOk) nvs.remove(GUARD_KEY);
        }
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
    runner_.begin(sd_ ? sd_ : builtin_, builtin_);
    ready_ = true;
}

int skipped() { return skipped_; }

bool tick(ui::Nav& nav, uint32_t now) {
    if (!ready_) return false;
    if (!started_) {                          // first loop pass: the theme's start screen
        started_ = true;
        const uint8_t want = engineadapter::uiScreenOf((int)runner_.classic());
        if (nav.screen != want) { nav.screen = want; return true; }
        return false;
    }
    runner_.follow((uinav::Screen)engineadapter::navScreenOf(nav.screen));
    const uint32_t downs = touch::touchDowns();   // read before the sample: a tap between the two restarts the hold
    const touch::Point p = touch::observed();
    if (!escape_.sample(p.any && p.panelX >= 0, p.panelX, p.panelY, now, downs)) return false;
    runner_.escape();
    nav.screen = engineadapter::uiScreenOf((int)runner_.classic());
    engineadapter::cancelInput();
    Serial.println("v2: escape");
    elog::event(elog::INFO, "v2", "escape to the built-in menu");
    return true;
}

}  // namespace v2dev
#endif
