// v2dev.cpp -- see v2dev.h. Only the ws-c5-35-v2 build (UMBRAVOX_V2) compiles this.
#if defined(UMBRAVOX_V2)
#include "v2dev.h"
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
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
#include "../ui/v2/picker.h"
#include "../ui/codex_render.h"
#include "../ui/echoes_render.h"
#include "../ui/domain_render.h"   // domr::radarGeom (the map block's radius)

namespace v2dev {
namespace {

constexpr const char* NS = "aether";         // device/prefs.cpp's namespace
constexpr const char* GUARD_KEY = "v2load";  // folder name while it loads
constexpr const char* SLOTS_KEY = "em3slots";  // EM3RITUS: which node owns which mark
constexpr const char* V2TXT = "/themes/v2.txt";
constexpr uint32_t V2TXT_CAP = 64;

v2theme::Theme* builtin_ = nullptr;          // PSRAM
v2theme::Theme* sd_ = nullptr;               // PSRAM; null unless an SD theme loaded
// Everything else the runner keeps, in PSRAM (ws-c5-35-engine's .dram0.bss is at its cap: no big statics here).
struct Live {
    v2run::Runner runner;
    v2assets::Loaded assets;                 // the SD theme's pictures and fonts (none for the built-in)
    scanr::ChromeState chrome;               // the last snapshot's chrome state, for taps
    v2data::Scenes scenes;                   // the engine screens' served scenes (refreshed every snapshot; each null off its screen)
    int omenOffset = 0;                      // State::omenScroll at the last snapshot (omens.rows' page offset)
    char configured[v2pick::NAME] = "";      // /themes/v2.txt as read at boot ("" = the built-in theme)
    bool v1Chrome = false, shownV1 = false;
    v2data::Ctx ctx() const { v2data::Ctx d; d.chrome = &chrome; d.sc = scenes; d.omenOffset = omenOffset; return d; }   // the runner adds its picker and context
    uint8_t lastNav = 0xFF;                  // nav.screen at the last tick (follow only on a change)
    uint32_t slotsAt = 0; bool slotsDirty = false; v2em3::Slots slots{};   // EM3RITUS: the nodes' marks, waiting to be saved
    uint16_t* idleBuf = nullptr; int idleY = 0; uint32_t idleMs = 0;       // the idle halo: its strip buffer, next row, frame clock
    int meshDemo = 0;                        // MESHDEMO n: fake nodes added to the Mesh fill (bench only; 0: none)
};
Live* live_ = nullptr;
v2esc::Detector escape_;
bool ready_ = false, started_ = false, reboot_ = false;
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
void hookSnapshot(const scanr::ChromeState& c, const v2data::Scenes& scenes, int omenOffset, bool v1Chrome) {
    live_->chrome = c;
    live_->scenes = scenes;
    live_->omenOffset = omenOffset;
    live_->v1Chrome = v1Chrome;
    const uint32_t downs = touch::touchDowns();
    const touch::Point p = touch::observed();
    live_->runner.present(live_->ctx(), millis(), p.any && p.panelX >= 0, p.panelX, p.panelY, v1Chrome, escape_, downs);
}
bool hookListPress(int x, int y) { return live_->runner.listPress(x, y, live_->ctx()); }
int hookTakeScroll() { return live_->runner.takeScroll(); }
bool hookTakeListTap(uieng::Hit& out) { return live_->runner.takeListTap(live_->ctx(), out); }
// The projection and paging window: the shown list's rows, or the rows it shows when its mode brings it back (windowRows).
int hookListRows() { return live_->runner.engine() && !live_->v1Chrome ? live_->runner.windowRows() : 0; }
int hookParaLines() { return live_->runner.engine() && !live_->v1Chrome ? live_->runner.paraLines() : 0; }
int hookParaCols() { return live_->runner.engine() && !live_->v1Chrome ? live_->runner.paraCols() : 0; }
// The shown map block's radius (v1's radarGeom over its rect: 65 for the built-in Domain), else 0 (v1's layout radius).
int hookMapRadius() {
    if (!live_->runner.engine() || live_->v1Chrome) return 0;
    const v2theme::Theme& t = live_->runner.theme();
    const v2theme::Screen& sc = t.screens[live_->runner.screen()];
    for (int i = 0; i < sc.n; ++i) {
        const v2theme::Block& b = t.blocks[sc.first + i];
        if (b.type == v2theme::B_MAP) return domr::radarGeom(uieng::Rect{b.r.x, b.r.y, b.r.w, b.r.h}).r;
    }
    return 0;
}
bool hookEntryShown() { return live_->runner.entryShown(); }
void hookOver(scanr::S& s, bool v1Chrome) { live_->runner.over(s, live_->ctx(), v1Chrome); }
bool hookEngine() { return live_->runner.engine(); }
int hookRegions(uieng::Rect* out, int cap) { return live_->runner.regions(out, cap); }
void hookCompose(scanr::S& s) { live_->runner.compose(s, live_->ctx()); }
bool hookPending() { return live_->runner.pending(); }
scanpres::StripScheduler::Slice hookNextSlice(int budget) { return live_->runner.nextSlice(budget); }
void hookHits(uieng::HitList& h, bool v1Chrome) { live_->runner.hits(h, v1Chrome); }
bool hookTap(int payload, uieng::Hit& out, bool& moved) {
    const v2theme::Theme* t = &live_->runner.theme();
    const int before = live_->runner.screen();
    const bool hit = live_->runner.tapHit(payload, live_->ctx(), out);
    moved = live_->runner.screen() != before || &live_->runner.theme() != t;
    return hit;
}
bool hookHold(bool v1Chrome, uieng::Hit& out) { return live_->runner.hold(live_->ctx(), v1Chrome, out); }
void hookInvalidate() { live_->runner.invalidateAll(); }
void hookInvalidateRect(int x0, int y0, int x1, int y1, int parts) { live_->runner.invalidateRect(x0, y0, x1 - x0, y1 - y0, parts); }
// Aspect's touch-test rect (plan decision 8): the touchpad block's when the runner owns the screen (by the last snapshot's
// v1Chrome), a zero rect when it has none; false (the v1 Aspect, the fallback) leaves the adapter's l.pad.
bool hookPadRect(uieng::Rect& out) { return v2run::padRectFor(&live_->runner, live_->v1Chrome, out); }
// 2.0 alerts: the runner's own screen is the scan-engine screen and has an alert block, so an alert is drawn by the blocks
// and not by v1's takeover (spec: device; loader rule 3). A plain screen falls back to the takeover (v2run::alertBlocksFor).
bool hookAlertBlocks() { return v2run::alertBlocksFor(&live_->runner); }
const engineadapter::V2Hooks kHooks = {&hookSnapshot, &hookOver, &hookPending, &hookNextSlice, &hookHits, &hookTap, &hookHold,
                                       &hookEngine, &hookRegions, &hookCompose, &hookListPress, &hookTakeScroll, &hookTakeListTap,
                                       &hookListRows, &hookEntryShown, &hookParaLines, &hookParaCols, &hookMapRadius, &hookInvalidate, &hookPadRect, &hookInvalidateRect,
                                       &hookAlertBlocks};

// --- the theme picker (MENU > THEMES): list the card, write the choice ---
struct Listing { char (*names)[v2pick::NAME]; int n, cap; };
bool listOne(const char* name, bool isDir, uint32_t, void* ctx) {
    Listing& l = *static_cast<Listing*>(ctx);
    if (isDir && l.n < l.cap && v2pick::folderOk(name)) snprintf(l.names[l.n++], v2pick::NAME, "%.31s", name);
    return true;
}
// The picker's list: BUILT-IN, then the folders under /themes whose theme.json is format 2 (read only when it is at
// most MAX_MANIFEST bytes). Run once when a screen that reads a themes.* source is entered.
void listThemes() {
    v2pick::Picker& p = live_->runner.picker();
    const bool card = sdlog::present();
    p.reset(live_->configured, card);
    if (!card) return;
    constexpr int CAP = 48;                   // directory entries looked at (the picker keeps 15)
    auto* names = static_cast<char (*)[v2pick::NAME]>(psram(sizeof(char[v2pick::NAME]) * CAP));
    char* json = static_cast<char*>(psram(v2lim::MAX_MANIFEST));
    if (names && json) {
        Listing l{names, 0, CAP};
        sdlog::listDirSized("/themes", &listOne, &l, CAP);
        for (int i = 0; i < l.n; ++i) {
            char path[80];
            snprintf(path, sizeof path, "/themes/%.31s/theme.json", names[i]);
            const uint32_t sz = sdlog::sizeOf(path);
            if (sz == 0 || sz > v2lim::MAX_MANIFEST) continue;
            if (sdlog::readFile(path, reinterpret_cast<uint8_t*>(json), v2lim::MAX_MANIFEST) != sz) continue;
            if (v2theme::formatOf(json, sz) == 2 && !p.add(names[i])) break;   // full
        }
    }
    free(names); free(json);
    p.sort();
}
// USE: v2pick::apply writes /themes/v2.txt only once the whole name is on the card (v2.tmp, then a rename), or deletes
// it for BUILT-IN; the device then restarts as the console REBOOT does (device/main.cpp).
struct CardIo {
    bool present() const { return sdlog::present(); }
    uint32_t size(const char* p) const { return sdlog::sizeOf(p); }
    bool write(const char* p, const char* d, uint32_t n) {   // the upload handle (a USE during a USB put would cut it short)
        bool ok = sdlog::upOpen(p);
        ok = ok && sdlog::upWrite(reinterpret_cast<const uint8_t*>(d), n);
        return sdlog::upClose() && ok;
    }
    bool remove(const char* p) { return sdlog::removeFile(p); }
    bool rename(const char* a, const char* b) { return sdlog::renameFile(a, b); }
};
void applyUse(const v2pick::Use& u) {
    v2pick::Picker& p = live_->runner.picker();
    CardIo io;
    const v2pick::Status st = v2pick::apply(u, io);
    p.setStatus(st);
    if (st != v2pick::ST_RESTARTING) {
        if (st == v2pick::ST_WRITE_FAILED) elog::event(elog::WARN, "v2", "v2.txt could not be written");
        return;
    }
    Serial.printf("v2: chosen on the device: %s\n", u.builtin ? "built-in" : u.folder);
    elog::event(elog::INFO, "v2", "chosen on the device: %s", u.builtin ? "built-in" : u.folder);
    reboot_ = true;
}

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
    char configured[v2pick::NAME] = "";       // the picker's configured choice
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
        const v2boot::Choice named = v2boot::choose(tsz && n == tsz ? txt : nullptr, n, nullptr);   // what v2.txt names, guard or not
        if (named.loadSd) snprintf(configured, sizeof configured, "%.31s", named.folder);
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
    snprintf(live_->configured, sizeof live_->configured, "%.31s", configured);
    live_->runner.begin(sd_ ? sd_ : builtin_, builtin_);
    { Preferences p; v2em3::Slots s{}; if (p.begin(NS, true)) { if (p.getBytes(SLOTS_KEY, &s, sizeof s) == sizeof s) live_->runner.setEm3Slots(s); p.end(); } }
    live_->runner.setIdlePeriod(20);   // present() every pass cost Menu 0.4-0.7 ms, Detail 0.7-1.4 ms; idle passes now wait up to 20 ms
    if (sd_) live_->runner.setAssets(&live_->assets.view);
    engineadapter::setV2(&kHooks);
    ready_ = true;
    if (haloIdle()) v2em3::useRam(psram);              // after ready_: haloIdle asks for it
}

int skipped() { return skipped_; }
int listRows() { return ready_ ? hookListRows() : 0; }
int mapRadius() { return ready_ ? hookMapRadius() : 0; }

void meshDemo(int n) { if (live_) live_->meshDemo = n < 0 ? 0 : n; }
// Bench only: after the real nodes, fake ones named DE:00:nn (no RF, nothing sent or logged). The last of two or more is
// stale (heard 25 s ago, v1's amber rule) so a page of each kind can be checked.
void fillMeshDemo(ui::State& s) {
    if (!live_ || live_->meshDemo <= 0) return;
    int n = s.nNodes;
    for (int i = 0; i < live_->meshDemo && n < ui::MAX_NODE_ROWS; ++i) {
        const bool stale = live_->meshDemo > 1 && i == live_->meshDemo - 1;
        ui::NodeRow& r = s.nodes[n++];
        r = ui::NodeRow{};
        r.live = true; r.id[0] = 0xDE; r.id[1] = 0x00; r.id[2] = (uint8_t)(i + 1);
        r.nChan = 3; r.chan0 = (uint8_t)(1 + 5 * (i % 3)); r.recs = 120u * (i + 1); r.found = (uint16_t)(7 * (i + 1));
        r.lossPct = (uint8_t)(i * 3);
        r.ageS = stale ? 25 : 2;
        ui::NodeDiagnostics& d = r.diag;
        d.known = true; d.active = !stale; d.hasReport = true; d.reportAgeS = r.ageS; d.ageS = r.ageS;
        d.assignedCount = 3; d.assignedChannels[0] = r.chan0; d.assignedChannels[1] = (uint8_t)(r.chan0 + 5); d.assignedChannels[2] = 36;
        d.dwellMs = 250; d.depth = 2; d.capacity = 32; d.peak = 6;
    }
    s.nNodes = (uint8_t)n;
}
bool rebootWanted() { return reboot_; }

bool haloIdle() {
    if (!ready_) return false;
    const v2theme::Theme& t = live_->runner.theme();
    for (int i = 0; i < t.nBlocks; ++i) if (t.blocks[i].type == v2theme::B_EM3) return true;
    return false;
}
void idleHalo(Arduino_TFT* gfx, uint32_t now, bool enter) {
    constexpr int X0 = 76, W = 328, ROWS = 16;             // the halo and its embers; the rest of the glass stays black
    Live& l = *live_;
    if (!l.idleBuf) l.idleBuf = static_cast<uint16_t*>(psram((size_t)W * ROWS * 2));
    if (!l.idleBuf) return;
    if (enter) { l.idleY = 0; l.idleMs = now; }
    if (l.idleY == 0) { if (!enter && now - l.idleMs < 66) return; l.idleMs = now; }   // at most fifteen frames a second
    for (int k = 0; k < 3 && l.idleY < v2lim::PANEL_H; ++k, l.idleY += ROWS) {
        scanr::S s(l.idleBuf, v2lim::PANEL_W, l.idleY, ROWS, X0, X0 + W);
        v2em3::drawIdle(s, l.idleMs);
        gfx->startWrite();
        gfx->writeAddrWindow(X0, l.idleY, W, ROWS);
        gfx->writePixels(l.idleBuf, (uint32_t)W * ROWS);
        gfx->endWrite();
    }
    if (l.idleY >= v2lim::PANEL_H) l.idleY = 0;
}

bool tick(ui::Nav& nav, uint32_t now) {
    if (!ready_) return false;
    v2run::Runner& r = live_->runner;
    if (r.takeEm3Slots(live_->slots)) { live_->slotsDirty = true; live_->slotsAt = now; }
    if (live_->slotsDirty && now - live_->slotsAt > 10000) {   // ten quiet seconds after the last new node: one write
        Preferences p;
        if (p.begin(NS, false)) { p.putBytes(SLOTS_KEY, &live_->slots, sizeof live_->slots); p.end(); }
        live_->slotsDirty = false;
    }
    if (!started_) {                          // first loop pass: the theme's start screen
        started_ = true;
        r.takeChanged();
        const uint8_t want = engineadapter::uiScreenOf((int)r.v1Screen());
        live_->lastNav = want;
        holdTarget();
        if (r.wantsPicker()) listThemes();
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
    v2pick::Use use;
    if (r.takeUse(use)) applyUse(use);
    if (r.takeChanged()) {                    // a new theme screen: enter it, even when the v1 screen is the same one
        if (r.wantsPicker()) listThemes();
        nav.screen = engineadapter::uiScreenOf((int)r.v1Screen());
        live_->lastNav = nav.screen;
        holdTarget();
        return true;
    }
    if (live_->v1Chrome != live_->shownV1) holdTarget();
    return false;
}

}  // namespace v2dev
#endif
