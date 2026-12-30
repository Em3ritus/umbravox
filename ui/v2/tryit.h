// ui/v2/tryit.h -- HOST AND WASM ONLY: never include this from device/ or compile it into the firmware (as ui/v2/loop.h).
// The designer's Try it: one touch sample at a time, a theme is tapped through as the board would. It owns what the board's
// loop owns (a v2run::Runner, the way out, the touch sampler's press queue, the adapter's pending hit, the v1 router) and
// runs them in the board's order (device/main.cpp, engine_adapter.cpp dispatchTouch, v2dev.cpp tick):
//
//   step(now, down, x, y)
//     the touch sampler        touch.cpp sampler: touch-down count, PressQueue::sample (tap on touch-down; the hold rect)
//     pass()                   one main.cpp loop pass:
//       dispatch()               dispatchTouch: the runner's hit list; a queued press to the list (listPress) or to the
//                                pending hit; the hold; take; takeListTap; takeScroll; a "v2" hit through tapHit (a move
//                                ends the old screen's input); the router; the adapter's own action cases
//       tick()                   v2dev::tick: follow the router once; the way out; takeUse; takeChanged (re-enter)
//       enter                    engineadapter::enter on a switch: the pending hit and the press queue start again
//       present + frame          the snapshot (only while no frame is pending), then the frame composed whole
//       dispatch(), enter        main.cpp's post-render dispatch and its entry
//     a post-render hit is followed by one more pass on the same sample (the board's next loop pass), so a step that
//     moved shows the new screen.
//
// The scene is v2sample::demoFor(theme, palette) and never changes (but for the clock under a seal block, sealClock): no rows arrive, settings and radios are not touched. What the
// board would do beyond moving (log, pair, change a setting, write the theme choice) is reported as R_DEVICE with the hit
// and a plain note (noteFor). v1Chrome is the board's alert fallback only (an alert on a Scan screen
// with no alert block: v1's takeover, dismissed by a tap; 2.0 is Waveshare only, so no v1 layout pack) and the idle period is 0.
#pragma once
#include "runner.h"
#include "escape.h"
#include "../input_events.h"
#include "../pending_hit.h"
#include "../router.h"
#include "../project.h"
#include "../palette.h"
#include "../../sim/v2_mode_samples.h"
#include <memory>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace v2try {

enum Result : int { R_NONE = 0, R_MOVED = 1, R_DEVICE = 2 };

constexpr int W = 480, H = 320;

// One plain line for what the board does with a hit Try it only announces. Slots that say more than their action come
// first; then one line per uieng::Action; else "use <slot>".
inline const char* noteFor(const uieng::Hit& h) {
    struct S { const char* slot; const char* note; };
    static const S kSlot[] = {
        {"v2-bridge", "turn the phone bridge on or off"},
        {"bridge-hold", "open the phone bridge settings"},
        {"node-tune", "open the fleet settings"},
        {"theme-use", "switch to this theme (the board restarts to load it)"},
    };
    for (const S& s : kSlot) if (h.slot && !strcmp(h.slot, s.slot)) return s.note;
    static const char* const kAction[] = {
        "open the GPS details",                        // OpenGps
        "open the fleet screen",                       // OpenMesh
        "show the battery details",                    // PowerDetail
        "turn logging on or off",                      // ToggleLogging
        "go to another screen",                        // Nav
        "show one band in the device list",            // CodexFilter
        "change the map's range",                      // RangeStep
        "show the devices that have a location",       // OpenLocatedCodex
        "open this device's details",                  // OpenDeviceDetail
        "open the matched device's details",           // OpenThreatDetail
        "turn the labels on or off",                   // ToggleLabels
        "start pairing a fleet node",                  // MeshEnroll
        "reset the fleet network",                     // MeshResetNet
        "change a setting",                            // SettingStep
        "turn to another settings page",               // SettingPage
        "put the settings back to their defaults",     // SettingReset
        "change the colour theme",                     // ThemeStep
        "turn the screen around",                      // OrientToggle
        "go back",                                     // Back
        "show the next or previous page of devices",   // CodexPage
        "select this file",                            // FileSelect
        "ask to delete the selected file",             // FileDelete
        "delete the file",                             // FileConfirmYes
        "keep the file",                               // FileConfirmNo
        "mark this spot",                              // MarkPoi
        "show the next page of details",               // DetailPage
        "show another fleet page",                     // MeshPage
        "show more connected clients",                 // ClientPage
        "show the next or previous page of echoes",    // EchoPage
        "change a display setting",                    // DisplayControl
        "change a setting",                            // SettingsControl
        "show the next or previous page of files",     // FilePage
        "read the card's file list again",             // FileRefresh
        "play a test alert",                           // AlertTest
        "show the next or previous alert page",        // AlertPage
        "open this alert",                             // AlertOpen
        "close this alert",                            // AlertClose
        "dismiss the alert",                           // AlertDismiss
        "skip the alert's out",                        // AlertSkipOut
    };
    // AlertSkipOut must stay uieng::Action's last value for this to cover a new one (layout_engine.h is firmware: no sentinel).
    static_assert(sizeof kAction / sizeof kAction[0] == (size_t)uieng::Action::AlertSkipOut + 1, "one note per uieng::Action");
    const int a = (int)h.action;
    if (a >= 0 && a < (int)(sizeof kAction / sizeof kAction[0])) return kAction[a];
    static char fallback[48];
    snprintf(fallback, sizeof fallback, "use %s", h.slot ? h.slot : "");
    return fallback;
}

class Driver {
public:
    // t: the theme to try; builtin: the built-in theme (the way out's); a: t's pictures and fonts (null: none); palette: the
    // sample scenes' and the panel's palette (pal::TH_*). Starts on t's start screen with a frame composed.
    void begin(const v2theme::Theme* t, const v2theme::Theme* builtin, const v2draw::Assets* a, uint8_t palette) {
        t_ = t; builtin_ = builtin; a_ = a; palette_ = palette;
        pal::setTheme(palette);
        set_.reset(new v2sample::Set(v2sample::demoFor(*t, palette)));
        r_.reset(new v2run::Runner());
        r_->begin(t, builtin);
        r_->setIdlePeriod(0);
        if (a) r_->setAssets(a);   // as v2dev's load does for an SD theme; the built-in has none
        esc_ = v2esc::Detector();
        q_ = inputevents::PressQueue();
        pending_ = inputevents::PendingHit();
        router_ = uinav::Router();
        fire_ = false; fireAt_ = 0;
        holdToBridge_ = false; wasDown_ = false; downs_ = 0; scroll_ = 0; lastNow_ = 0;
        lastHit_ = kNoHit; lastKey_[0] = 0; lastNote_ = "";
        // v2dev::tick's first pass: the theme's start screen.
        r_->takeChanged();
        nav_ = lastNav_ = engPrev_ = r_->v1Screen();
        router_.setScreen(nav_);
        holdTarget();
        if (r_->wantsPicker()) listThemes();
        present(0, false, -1, -1);
    }
    void restart() { begin(t_, builtin_, a_, palette_); }

    // The designer's fire-alert control (2.0 alerts): level 0 LOW, 1 MED, 2 HIGH puts a shown alert into the sample scene at `now`
    // (the scan.alert modes read it; its age follows the clock so the rite plays), any other level takes it down. Takes effect at the
    // next step. A restart (begin) puts the sample scene back.
    void fireAlert(int level, uint32_t now) {
        if (!set_) return;
        scanr::AlertScene& a = set_->scan.alert;
        if (level < 0 || level > 2) { fire_ = false; a.active = false; a.age = 0; return; }
        fire_ = true; fireAt_ = now;
        a.active = true; a.age = 0;
        a.conf = level == 0 ? ui::CONF_LOW : level == 1 ? ui::CONF_MED : ui::CONF_HIGH;
        v2sample::alertWords(a);   // the static preview's words (withMode), so placed lines show here too
    }

    // True while a fired alert is in the sample scene (a tap on it, or fireAlert(-1), takes it down).
    bool alertOn() const { return set_ && set_->scan.alert.active; }

    // The designer's Fire alert timeline (2.0 alerts, layer 2: in, hold, then this): takes the fired alert down at `now` as a tap
    // on it does (apply's AlertDismiss: fireAlert off), then one step at `now` with the touch as last sampled, so the runner
    // starts the out there (its in progress from the last step's age, as the board's). R_NONE and nothing done with no alert up.
    Result dismiss(uint32_t now) {
        if (!alertOn()) return R_NONE;
        fireAlert(-1, now);
        cancelInput();   // as apply's AlertDismiss
        return step(now, wasDown_, lastX_, lastY_);
    }

    // One touch sample (panel coordinates; up: down false). R_MOVED: the screen or theme changed (or the runner re-entered
    // its screen); R_DEVICE: a hit that only the board can carry out (lastHit, lastNote); R_NONE: nothing to tell.
    Result step(uint32_t now, bool down, int x, int y) {
        pal::setTheme(palette_);
        lastNow_ = now; lastX_ = x; lastY_ = y;
        if (fire_) { const uint32_t age = now - fireAt_; set_->scan.alert.age = age > 0xFFFF ? 0xFFFF : (uint16_t)age; }
        const v2theme::Theme* theme0 = &r_->theme();
        const int screen0 = r_->screen();
        const uinav::Screen nav0 = nav_;
        moved_ = device_ = false;
        sealClock(now);
        // touch.cpp's sampler: the touch-down count, then the press queue (sampled against the epoch it read first).
        if (down && !wasDown_) ++downs_;
        wasDown_ = down;
        q_.sample(down, x, y, q_.epoch(), now);
        for (int n = 0; n < 3; ++n) if (!pass(now, down, x, y)) break;
        if (&r_->theme() != theme0 || r_->screen() != screen0 || nav_ != nav0) moved_ = true;
        if (moved_) { lastNote_ = ""; return R_MOVED; }
        if (device_) { lastNote_ = noteFor(lastHit_); return R_DEVICE; }
        return R_NONE;
    }

    const uint16_t* frame() const { return fb_.data(); }   // 480x320 RGB565
    int screen() const { return r_->screen(); }
    bool onBuiltin() const { return r_->onBuiltin(); }
    // The way out's ring (v2run::Runner::present's rule): a still hold armed for at least RING_FROM_MS at the last step.
    bool ringShown() const {
        int x, y;
        uint32_t held;
        return esc_.progress(lastNow_, x, y, held) && held >= v2run::RING_FROM_MS;
    }
    const uieng::Hit& lastHit() const { return lastHit_; }
    const char* lastNote() const { return lastNote_; }
    // The first visible row (0-based) of the current screen's list as last presented, or 0 with no list.
    int firstRow() const {
        const v2theme::Screen& sc = r_->theme().screens[r_->screen()];
        for (int i = 0; i < sc.n; ++i) {
            const v2theme::Block& b = r_->theme().blocks[sc.first + i];
            if (b.type != v2theme::B_LIST) continue;
            int off = 0, shown = 0, total = 0;
            v2list::page((v2data::Src)b.source, ctx(), off, shown, total);
            return off;
        }
        return 0;
    }

    // The current screen has a shown back block (the board has no other way back; the page offers Back only then).
    bool canBack() const { int p; return backPayload(p); }
    // That back block's tap, as the board runs it: tapHit (the runner's history, or v1's Back on Detail), its v1 hit
    // through the router and the adapter's cases (a v1 Nav to Files resets the list offset), then a loop pass to follow.
    // Nothing without a back block.
    void back() {
        int payload;
        if (!backPayload(payload)) return;
        pal::setTheme(palette_);
        const v2theme::Theme* t = &r_->theme();
        const int s = r_->screen();
        uieng::Hit out{};
        const bool have = r_->tapHit(payload, ctx(), out);
        if (r_->screen() != s || &r_->theme() != t) { pending_.cancel(); q_.navigate(); }   // as dispatch after a "v2" move
        if (have) apply(out);
        pass(lastNow_, false, -1, -1);
    }

private:
    // The runner's hit-list payload of the current screen's shown back block (topmost first, as a tap would find it).
    bool backPayload(int& payload) const {
        uieng::HitList h;
        h.count = 0;
        r_->hits(h, false);
        const v2theme::Screen& sc = r_->theme().screens[r_->screen()];
        for (int i = 0; i < h.count; ++i) {
            const int b = h.items[i].payload & 0xFF;
            if (b < sc.n && r_->theme().blocks[sc.first + b].tap.kind == v2nav::ACT_BACK) { payload = h.items[i].payload; return true; }
        }
        return false;
    }
    static constexpr uieng::Hit kNoHit{"", {0, 0, 0, 0}, uieng::Action::OrientToggle, 0, nullptr, ""};

    // GRIMOIRE: a screen with a seal block gets the board's moving clock, so the seal turns, its embers rise and its runes flare
    // (each node reports about every 3 s, one after another). The contacts keep their ages, and a theme without a seal keeps the
    // still scene.
    void sealClock(uint32_t now) {
        const v2theme::Theme& t = r_->theme();
        const v2theme::Screen& sc = t.screens[r_->screen()];
        bool seal = false;
        for (int i = 0; i < sc.n; ++i) seal |= t.blocks[sc.first + i].type == v2theme::B_SEAL || t.blocks[sc.first + i].type == v2theme::B_EM3;
        if (!seal) return;
        scanr::ScanScene& s = set_->scan;
        const uint32_t clk = set_->now + now, by = clk - s.now;
        if (s.blips != blips_) for (nblips_ = 0; nblips_ < s.nBlips && nblips_ < MAX_BLIPS; ++nblips_) blips_[nblips_] = s.blips[nblips_];
        for (int i = 0; i < nblips_; ++i) blips_[i].lastSeen += by;
        s.blips = blips_; s.nBlips = nblips_; s.now = clk;
        for (int i = 0; i < v2sample::SEAL_NODES; ++i) {
            sealNodes_[i] = scanr::SealNode{{0x10, 0x20, (uint8_t)(i + 1)}, true, (now + (uint32_t)i * 730u) / 1000u % 3u};
        }
        s.sealNodes = sealNodes_; s.nSealNodes = v2sample::SEAL_NODES;
    }

    // device/v2dev.cpp Live::ctx(): the chrome, the current engine screen's scene only, omenOffset; the runner adds its own
    // picker and screen context (so a row tap's selection shows on Detail).
    v2data::Ctx ctx() const {
        v2data::Ctx d = v2sample::ctx(*set_, r_->theme().wraps(r_->screen()));
        d.pick = nullptr;
        d.ctx = nullptr;
        return d;
    }

    // The board's nav.scroll as the snapshot projects it into the current list's scene (offset clamped to the list).
    void project() {
        v2sample::Set& s = *set_;
        const int per = r_->windowRows();
        auto clampTo = [&](int total, int shown) { const int most = total - shown > 0 ? total - shown : 0; return scroll_ < 0 ? 0 : scroll_ > most ? most : scroll_; };
        switch (r_->theme().wraps(r_->screen())) {
        case v2theme::C_CODEX: { const int o = clampTo(s.codex.listTotal, per > 0 ? per : s.codex.nRows); s.codex.pageLo = o + 1; s.codex.pageHi = o + s.codex.nRows; break; }
        case v2theme::C_ECHOES: s.echoes.offset = clampTo(s.echoes.total, per > 0 ? per : s.echoes.nRows); break;
        case v2theme::C_OMENS: s.omenOffset = clampTo(s.omens.total, per > 0 ? per : s.omens.nRows); break;
        case v2theme::C_FILES: s.files.firstIndex = clampTo(s.files.total, per > 0 ? per : s.files.nRows); break;
        default: break;
        }
    }

    // v2dev.cpp listThemes over the sample card: BUILT-IN and the sample folders, sorted. The board reads /themes/v2.txt
    // for the configured name; Try it starts on BUILT-IN.
    void listThemes() {
        v2pick::Picker& p = r_->picker();
        p.reset("", true);
        for (const char* f : {"zulu-theme", "aurora", "Long_Folder_Name_For_Wrapping"}) p.add(f);
        p.sort();
    }
    void holdTarget() { const v2theme::Rect16 r = r_->holdRect(false); q_.setHold(r.x, r.y, r.w, r.h); }
    void cancelInput() { pending_.cancel(); q_.cancel(); }   // engineadapter::cancelInput
    void enterEngine() { pending_.cancel(); q_.navigate(); engPrev_ = nav_; }   // engineadapter::enter: the input part

    // One main.cpp loop pass. True when its post-render dispatch took a hit (the board follows it on the next pass).
    bool pass(uint32_t now, bool down, int x, int y) {
        bool switched = dispatch();
        switched |= tick(now, down, x, y);
        if (switched || engPrev_ != nav_) enterEngine();
        present(now, down, x, y);
        dispatch();   // main.cpp: drain presses after presentation too (a list tap seen by this present lands here)
        if (nav_ != engPrev_) enterEngine();
        return took_;
    }

    void present(uint32_t now, bool down, int x, int y) {
        if (r_->pending()) return;   // main.cpp snapshots only while no frame is pending (never true here: each frame is composed whole)
        project();
        // engineadapter's snapshot: an alert on Scan with no alert block of the screen's own is today's takeover (the v1-chrome
        // fallback: v1 draws the whole Scan, the runner only its ring over it).
        v1_ = v2draw::v1ChromeFor(nav_ == uinav::Screen::Scan && set_->scan.alert.active, v2run::alertBlocksFor(r_.get()), false);
        r_->present(ctx(), now, down, x, y, v1_, esc_, downs_);
        if (!r_->pending()) return;
        for (int i = 0; i < 64 && r_->pending(); ++i) if (r_->nextSlice(W / 16).done) break;   // hand the frame out (entryShown)
        const v2data::Ctx d = ctx();
        for (int sy = 0; sy < H; sy += 16) {
            scanr::S s{fb_.data() + (size_t)sy * W, W, sy, 16};
            if (v1_) { scanr::composeStrip(s, W, H, set_->scan); r_->over(s, d, true); }
            else r_->compose(s, d);
        }
    }

    // device/v2dev.cpp tick. True when it re-entered (the board's "switched").
    bool tick(uint32_t now, bool down, int x, int y) {
        if (nav_ != lastNav_) { lastNav_ = nav_; r_->follow(nav_); }
        if (esc_.sample(down, x, y, now, downs_)) {
            r_->escape();
            r_->setAssets(nullptr);   // the built-in theme has no pictures or fonts
            cancelInput();
        }
        v2pick::Use use;
        if (r_->takeUse(use)) {
            // R_DEVICE: the board writes /themes/v2.txt (v2pick::apply), shows its status on the picker and restarts.
            lastHit_ = uieng::Hit{"theme-use", {}, uieng::Action::OrientToggle, 0, nullptr, "v2 action"};
            device_ = true;
        }
        if (r_->takeChanged()) {
            if (r_->wantsPicker()) listThemes();
            nav_ = lastNav_ = r_->v1Screen();
            holdTarget();
            moved_ = true;
            return true;
        }
        return false;
    }

    // engineadapter::dispatchTouch with the runner's hooks. True when the router's screen changed.
    bool dispatch() {
        took_ = false;
        router_.setScreen(nav_);
        const v2data::Ctx d = ctx();
        uieng::HitList h;
        h.count = 0;
        r_->hits(h, v1_);   // the runner drops v1's hits and lists its tap blocks (none in the fallback)
        if (v1_) {   // the fallback: v1's Scan hits for the takeover (engineadapter: HIGH the whole panel, LOW/MED the card or the hero)
            uieng::HitCtx c;
            c.alertTakeover = set_->scan.alert.conf == ui::CONF_HIGH ? 2 : 1;
            if (c.alertTakeover == 1)
                if (const uieng::AlertCard* card = scanr::alertCard(W, set_->scan.alert.conf)) if (card->r.w > 0) c.alertRect = card->r;
            const uieng::HitList v1 = uieng::scanHits(W, H, c);
            for (int i = 0; i < v1.count; ++i)
                if (v1.items[i].action == uieng::Action::AlertDismiss) h.items[h.count++] = v1.items[i];   // only the dismiss: the sample has no v1 chrome
        }
        if (!pending_.pending()) {
            inputevents::Press p;
            if (q_.pop(p) && p.epoch == q_.epoch()) {
                if (p.hold) holdToBridge_ = true;
                else if (r_->listPress(p.x, p.y, d)) {}
                else pending_.observe(h, p.x, p.y, p.epoch);
            }
        }
        const uinav::Screen before = nav_;
        // acceptsTouch: the runner's entry frame shown. (The board also asks the v1 engine's own entry gate; Try it composes
        // each frame whole in the step that entered, so there is none to wait for.)
        const bool accepts = r_->entryShown();
        uieng::Hit hit{};
        bool have = false;
        if (holdToBridge_ && accepts) { holdToBridge_ = false; have = r_->hold(d, false, hit); }
        else have = pending_.take(accepts, q_.epoch(), h, hit);
        if (!have && accepts) have = r_->takeListTap(d, hit);
        const int rows = r_->takeScroll();
        if (rows) scroll_ = scroll_ + rows < 0 ? 0 : scroll_ + rows;
        if (have && hit.slot && !strcmp(hit.slot, "v2")) {
            const v2theme::Theme* t = &r_->theme();
            const int s = r_->screen();
            uieng::Hit out{};
            have = r_->tapHit(hit.payload, d, out);
            const bool moved = r_->screen() != s || &r_->theme() != t;
            if (have && out.action == uieng::Action::OpenThreatDetail) {   // only for a matched device (the sample's alert)
                static const char* const kAlert = "alert";
                if (nav_ == uinav::Screen::Scan && set_->scan.alert.active) out.key = kAlert; else have = false;
            }
            if (have) hit = out;
            if (moved) { pending_.cancel(); q_.navigate(); took_ = true; }
        }
        if (have) { apply(hit); took_ = true; }
        return nav_ != before;
    }

    // The router and the adapter's action cases. What only the board can do is left undone and announced (R_DEVICE).
    void apply(const uieng::Hit& hit) {
        router_.dispatch(hit);   // R_DEVICE: its one-shot Requests (POI, logging, pairing, setting steps) are the board's
        const uinav::Screen before = nav_;
        nav_ = router_.screen();
        using A = uieng::Action;
        bool done = false;   // carried out here (the list offset): not a device action
        auto page = [&](int total, int per) { done = true; if (per > 0) scroll_ = uiproj::pageOffset(total, scroll_ + (hit.payload < 0 ? -per : per), per); };
        const int per = r_->listRows();
        switch (hit.action) {
        case A::Nav: if (nav_ == uinav::Screen::Files) scroll_ = 0; break;   // ui::filesEnter (R_DEVICE: the card is not listed)
        // R_DEVICE on Codex itself: the sample's band stays (the board re-projects the list for the new filter).
        case A::CodexFilter: case A::OpenLocatedCodex: scroll_ = 0; break;
        case A::CodexPage: page(set_->codex.listTotal, per > 0 ? per : uieng::codex(W, H).nRows); break;
        case A::EchoPage: page(set_->echoes.total, per > 0 ? per : uieng::echoes(W, H).nRows); break;
        case A::FilePage: page(set_->files.total, per > 0 ? per : uieng::files(W, H).nRows); cancelInput(); break;
        case A::AlertPage: page(set_->omens.total, per > 0 ? per : uieng::omens(W, H).nRows); cancelInput(); break;   // the list's (no alert detail opens in Try it)
        // R_DEVICE: the board pushes the test alert and plays it on Scan; Try it only goes there.
        case A::AlertTest: router_.setScreen(uinav::Screen::Scan); nav_ = uinav::Screen::Scan; scroll_ = 0; cancelInput(); break;
        // R_DEVICE: settings, display controls, alert detail, refresh, the card: the scene is the sample's and stays.
        // The board's alert gate hides a dismissed alert until a different one shows; the sample has only the one fired, so a
        // tap takes it down (as fireAlert off). Carried out here: not a device action.
        case A::AlertDismiss: fireAlert(-1, lastNow_); done = true; cancelInput(); break;
        case A::SettingsControl: case A::DisplayControl: case A::AlertOpen: case A::AlertClose: case A::FileRefresh:
            cancelInput(); break;
        default: break;
        }
        lastHit_ = hit;
        if (hit.key) { snprintf(lastKey_, sizeof lastKey_, "%s", hit.key); lastHit_.key = lastKey_; }
        if (nav_ == before && !done) device_ = true;   // nothing moved by the router and nothing done here: the board does the rest
    }

    const v2theme::Theme* t_ = nullptr;
    const v2theme::Theme* builtin_ = nullptr;
    const v2draw::Assets* a_ = nullptr;
    uint8_t palette_ = 0;
    std::unique_ptr<v2run::Runner> r_;
    bool v1_ = false;   // the last present's v1-chrome fallback (an alert on a Scan screen with no alert block)
    std::unique_ptr<v2sample::Set> set_;
    static constexpr int MAX_BLIPS = 16;
    scanr::FieldBlip blips_[MAX_BLIPS] = {};           // sealClock's own copy of the sample's contacts and nodes
    int nblips_ = 0;
    scanr::SealNode sealNodes_[v2sample::SEAL_NODES] = {};
    v2esc::Detector esc_;
    inputevents::PressQueue q_;
    inputevents::PendingHit pending_;
    uinav::Router router_;
    uinav::Screen nav_ = uinav::Screen::Scan, lastNav_ = uinav::Screen::Scan, engPrev_ = uinav::Screen::Scan;
    bool holdToBridge_ = false, wasDown_ = false, moved_ = false, device_ = false, took_ = false;
    uint32_t downs_ = 0, lastNow_ = 0, fireAt_ = 0;
    bool fire_ = false;
    int scroll_ = 0;
    int lastX_ = -1, lastY_ = -1;   // the last step's touch point (dismiss steps with it)
    uieng::Hit lastHit_ = kNoHit;
    char lastKey_[64] = "";
    const char* lastNote_ = "";
    std::vector<uint16_t> fb_ = std::vector<uint16_t>((size_t)W * H, 0);
};

}  // namespace v2try
