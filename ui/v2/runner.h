// runner.h -- the 2.0 screen runner: which theme and screen is current, the per-block present
// step, the screen's hit list, the translation of v2 actions into today's taps, the back stack
// and the escape ring.
//
// Classic bodies are still drawn by today's engine screens (device/engine_adapter.cpp) and
// navigated by today's router (ui/router.h); the runner follows the router into classic screens
// and moves itself for go/menu/back. Block-only screens exist only here: the v1 screen stays the
// one the user left, and the device re-enters whenever takeChanged() says the screen changed.
// escape() is the firmware-owned way out: the built-in theme's menu, whatever the theme does.
//
// The present step formats every value once (never per strip), signs each block's look, and marks
// only the rows of changed blocks (and of the ring) dirty in the runner's own StripScheduler.
// The runner holds no pointer into a strip buffer between calls (PSRAM on the device).
#pragma once
#include <string.h>
#include "theme.h"
#include "compose.h"
#include "escape.h"
#include "../router.h"
#include "../scan_present.h"

namespace v2run {

static_assert((int)v2theme::C_SCAN == (int)uinav::Screen::Scan && (int)v2theme::C_DOMAIN == (int)uinav::Screen::Domain &&
              (int)v2theme::C_CODEX == (int)uinav::Screen::Codex && (int)v2theme::C_MENU == (int)uinav::Screen::Menu &&
              (int)v2theme::C_MESH == (int)uinav::Screen::Mesh && (int)v2theme::C_OMENS == (int)uinav::Screen::Omens &&
              (int)v2theme::C_ECHOES == (int)uinav::Screen::Echoes && (int)v2theme::C_ATTUNE == (int)uinav::Screen::Attune &&
              (int)v2theme::C_ASPECT == (int)uinav::Screen::Aspect && (int)v2theme::C_DETAIL == (int)uinav::Screen::Detail &&
              (int)v2theme::C_FILES == (int)uinav::Screen::Files && (int)v2theme::C_N == (int)uinav::Screen::Files + 1,
              "v2theme::Classic must list the engine screens in uinav::Screen order");

constexpr uint32_t RING_FROM_MS = 1000, RING_STEP_MS = 125;   // the ring shows from 1 s of a still hold, 16 steps to 3 s
static_assert(RING_FROM_MS + v2draw::RING_STEPS * RING_STEP_MS == v2esc::HOLD_MS, "the ring fills exactly when the way out fires");

class Runner {
public:
    void begin(const v2theme::Theme* active, const v2theme::Theme* builtin) {
        theme_ = active; builtin_ = builtin;
        nHist_ = 0;
        enter(active->start);
    }
    const v2theme::Theme& theme() const { return *theme_; }
    bool onBuiltin() const { return theme_ == builtin_; }
    int screen() const { return screen_; }
    bool blockOnly() const { return theme_->classicBlock(screen_) < 0; }
    int menuScreen() const { return theme_->menu; }
    void setAssets(const v2draw::Assets* a) { assets_ = a; invalidateAll(); }

    // What the current screen's classic block draws (a block-only screen: the v1 screen left behind).
    uinav::Screen classic() const { return (uinav::Screen)lastClassic_; }

    // To `screen`, remembering the current one for back.
    void go(int screen) {
        if (screen < 0 || screen >= theme_->nScreens) return;
        push(screen_);
        enter(screen);
    }
    void back() {
        enter(nHist_ ? hist_[--nHist_] : theme_->start);
    }
    // The router moved to engine screen s (the caller calls this only when it changed): true when the
    // current theme screen changed.
    bool follow(uinav::Screen s) {
        if (theme_->wraps(screen_) == (int)s) return false;   // a classic block or an engine screen standing for s
        const int i = theme_->screenFor((v2theme::Classic)s);
        if (i < 0 || i == screen_) return false;
        go(i);
        return true;
    }
    bool takeChanged() { const bool c = changed_; changed_ = false; return c; }

    void escape() {
        theme_ = builtin_;
        nHist_ = 0;
        const int i = builtin_->screenFor(v2theme::C_MENU);
        enter(i >= 0 ? i : builtin_->start);
    }

    void invalidateAll() { sched_.invalidateAll(); }

    // Once per loop pass, after the snapshot: formats values, signs blocks, marks changed rows.
    void present(const scanr::ChromeState& c, uint32_t now, bool down, int x, int y, bool v1Chrome, const v2esc::Detector& esc) {
        if (v1Chrome != lastV1_) { lastV1_ = v1Chrome; sched_.invalidateAll(); }
        const v2theme::Screen& sc = theme_->screens[screen_];
        for (int i = 0; i < sc.n; ++i) {
            const int bi = sc.first + i;
            const v2theme::Block& b = theme_->blocks[bi];
            v2draw::BlockState n = st_[i];
            v2draw::stateOf(*theme_, screen_, bi, v2data::Ctx{&c, nullptr, nullptr}, n);
            n.pressed = down && b.type == v2theme::B_BUTTON && x >= b.r.x && x < b.r.x + b.r.w && y >= b.r.y && y < b.r.y + b.r.h;
            n.frame = 0;
            if (b.type == v2theme::B_PICTURE && assets_ && b.art < v2lim::MAX_ART_FILES && assets_->art[b.art] && artpack::animated(*assets_->art[b.art]))
                n.frame = (uint8_t)scanr::decorFrame(*assets_->art[b.art], now, v2lim::PANEL_W);
            n.sig = sign(n, b, c);
            if (n.sig != st_[i].sig) mark(b.r);
            st_[i] = n;
        }
        v2draw::Ring ring{false, 0, 0, 0};
        int rx, ry;
        uint32_t held;
        if (esc.progress(now, rx, ry, held) && held >= RING_FROM_MS) {
            const uint32_t step = (held - RING_FROM_MS) / RING_STEP_MS;
            ring = v2draw::Ring{true, (int16_t)rx, (int16_t)ry, (uint8_t)(step > v2draw::RING_STEPS ? v2draw::RING_STEPS : step)};
        }
        if (ring.on != ring_.on || (ring.on && (ring.x != ring_.x || ring.y != ring_.y || ring.step != ring_.step))) {
            if (ring_.on) mark(v2draw::ringRect(ring_.x, ring_.y));
            if (ring.on) mark(v2draw::ringRect(ring.x, ring.y));
            ring_ = ring;
        }
    }
    bool pending() const { return sched_.pending(); }
    scanpres::StripScheduler::Slice nextSlice(int budget) { return sched_.step(budget); }
    const v2draw::BlockState& state(int i) const { return st_[i]; }

    // After the classic's composeStrip (or alone on a block-only screen).
    void over(scanr::S& s, const scanr::ChromeState& c, bool v1Chrome) const {
        static const v2draw::Assets none = {};
        v2draw::over(s, *theme_, screen_, st_, v2data::Ctx{&c, nullptr, nullptr}, assets_ ? *assets_ : none, ring_, v1Chrome);
    }

    // The screen's hit list (plan decision 8): v1 hits outside the classic rect dropped (all of them on a
    // block-only screen), then the tap blocks topmost first as {"v2", OrientToggle, screen << 8 | block index}.
    void hits(uieng::HitList& h, bool v1Chrome) const {
        if (v1Chrome) return;
        constexpr int CAP = (int)(sizeof h.items / sizeof h.items[0]);
        const int cb = theme_->classicBlock(screen_);
        int n = 0;
        if (cb >= 0) {
            const v2theme::Rect16& r = theme_->blocks[cb].r;
            for (int i = 0; i < h.count && i < CAP; ++i) {
                const uieng::Rect& q = h.items[i].rect;
                if (q.x >= r.x && q.y >= r.y && q.x + q.w <= r.x + r.w && q.y + q.h <= r.y + r.h) h.items[n++] = h.items[i];
            }
        }
        h.count = n;
        const v2theme::Screen& sc = theme_->screens[screen_];
        for (int i = sc.n - 1; i >= 0 && h.count < CAP; --i) {
            const v2theme::Block& b = theme_->blocks[sc.first + i];
            if (!b.tap.kind && !b.hold.kind) continue;
            h.add("v2", uieng::Rect{b.r.x, b.r.y, b.r.w, b.r.h}, uieng::Action::OrientToggle, screen_ << 8 | i, nullptr, "v2 block");
        }
    }

    // A committed "v2" hit on block `block` (screen-relative): moves the runner for go/menu/back and
    // gives the v1 hit that does the rest; false = nothing for v1 to do.
    bool tap(int block, const scanr::ChromeState& c, uieng::Hit& out) {
        const v2theme::Screen& sc = theme_->screens[screen_];
        if (block < 0 || block >= sc.n) return false;
        const v2theme::Block& b = theme_->blocks[sc.first + block];
        return act(b.tap, b.r, c, out);
    }
    // A committed "v2" hit from hits(): refused when it was taken on another screen (a press queued before a change).
    bool tapHit(int payload, const scanr::ChromeState& c, uieng::Hit& out) {
        if ((payload >> 8) != screen_) return false;
        return tap(payload & 0xFF, c, out);
    }
    // The touch sampler's hold fired on holdRect(): the screen's on_hold block, or today's bridge chip in the fallback.
    bool hold(const scanr::ChromeState& c, bool v1Chrome, uieng::Hit& out) {
        if (v1Chrome) { out = hit("bridge-hold", toRect(holdRect(true)), uieng::Action::Nav, (int)uieng::ScreenId::Attune); return true; }
        const int i = holdBlock();
        if (i < 0) return false;
        const v2theme::Block& b = theme_->blocks[theme_->screens[screen_].first + i];
        return act(b.hold, b.r, c, out);
    }
    v2theme::Rect16 holdRect(bool v1Chrome) const {
        if (v1Chrome) { const uieng::Rect r = uieng::chrome(v2lim::PANEL_W, v2lim::PANEL_H).bridge; return v2theme::Rect16{(int16_t)r.x, (int16_t)r.y, (int16_t)r.w, (int16_t)r.h}; }
        const int i = holdBlock();
        return i < 0 ? v2theme::Rect16{0, 0, 0, 0} : theme_->blocks[theme_->screens[screen_].first + i].r;
    }

private:
    static uieng::Rect toRect(const v2theme::Rect16& r) { return uieng::Rect{r.x, r.y, r.w, r.h}; }
    static uieng::Hit hit(const char* slot, uieng::Rect r, uieng::Action a, int payload) { return uieng::Hit{slot, r, a, payload, nullptr, "v2 action"}; }

    int holdBlock() const {
        const v2theme::Screen& sc = theme_->screens[screen_];
        for (int i = 0; i < sc.n; ++i) if (theme_->blocks[sc.first + i].hold.kind) return i;
        return -1;
    }
    void push(int s) {
        if (nHist_ == v2lim::HISTORY) { memmove(hist_, hist_ + 1, sizeof hist_[0] * (v2lim::HISTORY - 1)); --nHist_; }
        hist_[nHist_++] = (int8_t)s;
    }
    void enter(int s) {
        screen_ = s;
        const int w = theme_->wraps(s);                      // an engine screen: the router is on its classic (Scan)
        if (w >= 0) lastClassic_ = w;
        memset(st_, 0, sizeof st_);
        ring_ = v2draw::Ring{false, 0, 0, 0};
        sched_.reset(v2lim::PANEL_H);
        sched_.invalidateAll();
        changed_ = true;
    }
    void mark(const v2theme::Rect16& r) { sched_.invalidate(r.y, r.y + r.h); }

    // A v1 hit for a move to screen s: Nav to its classic, or none (a block-only screen, or the classic
    // the router is still on).
    bool moveTo(int s, const uieng::Rect& r, uieng::Hit& out) {
        if (s < 0) return false;
        enter(s);
        const int w = theme_->wraps(s);
        if (w < 0) return false;
        const v2theme::Classic c = (v2theme::Classic)w;
        if (c == v2theme::C_DETAIL) return false;   // Detail needs a row: reached only as the v1 screen left behind
        out = hit("v2-go", r, uieng::Action::Nav, c == v2theme::C_FILES ? (int)uieng::ScreenId::Files : (int)c);
        return true;
    }

    bool act(const v2theme::Action& a, const v2theme::Rect16& r16, const scanr::ChromeState& c, uieng::Hit& out) {
        using A = uieng::Action;
        const uieng::Rect r = toRect(r16);
        const bool saving = c.rec == scanr::Rec::Saving, recOn = c.rec == scanr::Rec::On;
        switch (a.kind) {
        case v2nav::ACT_GO: case v2nav::ACT_MENU: {
            const int to = v2nav::target(*theme_, screen_, a);
            if (to < 0) return false;
            push(screen_);
            return moveTo(to, r, out);
        }
        case v2nav::ACT_BACK: {
            const int cb = theme_->classicBlock(screen_);
            if (cb >= 0 && theme_->blocks[cb].classic == v2theme::C_DETAIL) { out = hit("v2-back", r, A::Back, 0); return true; }
            return moveTo(nHist_ ? hist_[--nHist_] : theme_->start, r, out);
        }
        case v2nav::ACT_MARK_POI: out = hit("v2-poi", r, A::MarkPoi, 0); return true;
        case v2nav::ACT_REC_START: if (saving || recOn) return false; out = hit("v2-rec", r, A::ToggleLogging, 0); return true;
        case v2nav::ACT_REC_STOP: if (saving || !recOn) return false; out = hit("v2-rec", r, A::ToggleLogging, 0); return true;
        case v2nav::ACT_REC_TOGGLE: if (saving) return false; out = hit("v2-rec", r, A::ToggleLogging, 0); return true;
        case v2nav::ACT_BRIDGE_ON: if (c.bridgeOn) return false; out = hit("v2-bridge", r, A::SettingStep, 9); return true;
        case v2nav::ACT_BRIDGE_OFF: if (!c.bridgeOn) return false; out = hit("v2-bridge", r, A::SettingStep, 9); return true;
        case v2nav::ACT_BRIDGE_TOGGLE: out = hit("v2-bridge", r, A::SettingStep, 9); return true;
        case v2nav::ACT_OPEN_GPS: out = hit("v2-gps", r, A::OpenGps, 0); return true;
        case v2nav::ACT_OPEN_POWER: out = hit("v2-power", r, A::PowerDetail, 0); return true;
        case v2nav::ACT_OPEN_BRIDGE: out = hit("bridge-hold", r, A::Nav, (int)uieng::ScreenId::Attune); return true;
        default: return false;
        }
    }

    // FNV-1a over what the block shows; indicators also draw from raw chrome fields.
    static uint32_t sign(const v2draw::BlockState& s, const v2theme::Block& b, const scanr::ChromeState& c) {
        uint32_t h = 2166136261u;
        auto mix = [&h](uint32_t v) { for (int k = 0; k < 4; ++k) { h = (h ^ (v & 0xFF)) * 16777619u; v >>= 8; } };
        for (const char* p = s.text; *p; ++p) mix((uint8_t)*p);
        mix(s.tone); mix(s.pressed); mix(s.selected); mix(s.on); mix(s.frame);
        if (b.type == v2theme::B_VALUE) switch (b.show) {   // indicators also draw from raw chrome fields
            case v2theme::SH_TITLE: mix(c.theme); break;
            case v2theme::SH_BATTERY: mix((uint32_t)c.batt); mix(c.hasCell); mix(c.pmuOk); mix(c.charging); break;
            case v2theme::SH_SD: mix((uint32_t)c.sd); break;
            case v2theme::SH_POI: mix((uint32_t)c.poi); break;
            case v2theme::SH_REC: mix((uint32_t)c.rec); break;
            default: break;
        }
        return h | 1u;   // never 0: a fresh state (sig 0) always differs
    }

    const v2theme::Theme* theme_ = nullptr;
    const v2theme::Theme* builtin_ = nullptr;
    const v2draw::Assets* assets_ = nullptr;
    int screen_ = 0;
    int lastClassic_ = 0;
    int8_t hist_[v2lim::HISTORY] = {};
    int nHist_ = 0;
    bool changed_ = false, lastV1_ = false;
    v2draw::BlockState st_[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
    v2draw::Ring ring_ = {false, 0, 0, 0};
    scanpres::StripScheduler sched_;
};

}  // namespace v2run
