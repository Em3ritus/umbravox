// runner.h -- the 2.0 screen runner: which theme and screen is current, the per-block present
// step, the screen's hit list, the translation of v2 actions into today's taps, the back stack
// and the escape ring.
//
// Every screen is drawn whole from its blocks (stage 6c: the classic block is retired). Today's router (ui/router.h)
// still tracks the v1 screen: the runner follows it into engine screens and moves itself for go/menu/back. Plain block
// screens exist only here: the v1 screen stays the one the user left, and the device re-enters whenever takeChanged()
// says the screen changed.
// escape() is the firmware-owned way out: the built-in theme's menu, whatever the theme does.
//
// The present step formats every value once (never per strip), signs each block's look, and marks
// only the rows of changed blocks (and of the ring) dirty in the runner's own StripScheduler.
// The runner holds no pointer into a strip buffer between calls (PSRAM on the device).
//
// Stage 4: a press that lands on the screen's list belongs to the runner (listPress), not to the hit list: it is
// tracked by a v2touch::ListGesture sampled in present (drag by whole rows -> takeScroll, tap on lift -> takeListTap),
// and the screen context (filter, selected row) lives here. Those members are in runner.cpp.
//
// Stage 4b: a block whose mode ("when") is off is hidden: it draws nothing, and is not the screen's list or para (listRows,
// paraLines, list presses), nor in the hit list, nor a tap or hold. A group's "when" hides every block under it. The runner
// keeps the mode bits of the last present; when they change the whole panel is repainted once and the press in progress
// ends (plan decision 1): a list press taps nothing, and a "v2" hit listed before the flip is refused (its payload
// carries the mode generation). Row taps by the list's spec: Codex OpenDeviceDetail, Omens AlertOpen (key = the alert id),
// Files FileSelect (payload = the visible row, key = its absolute index; the device applies it by fileSelectIndex).
//
// 2.0 alerts, layer 2 (spec "Timing"): a video alert block that stops being shown because the alert went inactive (dismissed or
// ended) leaves its picture's out transition playing in its rect: the lingering out. The scan.alert modes are already off, so
// the screen lays out as without an alert; the out is drawn over it in that rect only (compose's linger), and takes one tap
// target there (AlertSkipOut, first in the hit list: tapHit ends the out, nothing for the device). It ends at out progress
// 1024, on that tap, when any alert block is shown again (a new alert cuts it), or when the screen changes.
#pragma once
#include <string.h>
#include "theme.h"
#include "compose.h"
#include "escape.h"
#include "scan_blocks.h"
#include "seal_block.h"   // GRIMOIRE: the seal block's feed and state
#include "seance.h"       // GRIMOIRE: the seal's alert
#include "picker.h"
#include "gesture.h"
#include "context.h"
#include "../router.h"
#include "../scan_present.h"
#include "../omens_render.h"   // omnr::detailLines (alertDetailPage)
#include "../mesh_render.h"    // mshr::PageText: one per present on the Mesh screen
#include "../attune_render.h"  // settingsctl::Text: one per present on the Attune screen
#include "../aspect_render.h"  // aspr::ControlText: one per present on the Aspect screen
#include "../detail_render.h"  // detr::DetailText: one per present on the Detail screen

namespace v2run {

static_assert((int)v2theme::C_SCAN == (int)uinav::Screen::Scan && (int)v2theme::C_DOMAIN == (int)uinav::Screen::Domain &&
              (int)v2theme::C_CODEX == (int)uinav::Screen::Codex && (int)v2theme::C_MENU == (int)uinav::Screen::Menu &&
              (int)v2theme::C_MESH == (int)uinav::Screen::Mesh && (int)v2theme::C_OMENS == (int)uinav::Screen::Omens &&
              (int)v2theme::C_ECHOES == (int)uinav::Screen::Echoes && (int)v2theme::C_ATTUNE == (int)uinav::Screen::Attune &&
              (int)v2theme::C_ASPECT == (int)uinav::Screen::Aspect && (int)v2theme::C_DETAIL == (int)uinav::Screen::Detail &&
              (int)v2theme::C_FILES == (int)uinav::Screen::Files && (int)v2theme::C_N == (int)uinav::Screen::Files + 1,
              "v2theme::ScreenKind must list the engine screens in uinav::Screen order");

// The device's rule for a Files row tap (plan decision 3, review focus 3): the absolute index a FileSelect hit selects,
// or -1 when it no longer names the row it went down on: the key (the absolute index at touch-down, decimal) is
// missing or malformed, the offset moved since (offset + payload is no longer that index), or the list shrank below
// it (index >= filesN).
inline int fileSelectIndex(const uieng::Hit& h, int offset, int filesN) {
    if (!h.key || !h.key[0] || h.payload < 0) return -1;
    int idx = 0, n = 0;
    for (const char* p = h.key; *p; ++p, ++n) {
        if (*p < '0' || *p > '9' || n >= 6) return -1;
        idx = idx * 10 + (*p - '0');
    }
    return idx < filesN && offset + h.payload == idx ? idx : -1;
}

// The device's AlertPage on an open detail the runner draws (task 10): v1's step (engine_adapter.cpp: +-1, clamped to
// the pages) over the para block's pages: omnr::detailLines at its columns, paged by its lines. 0 with no text, columns
// or lines. With v1's 38 columns and 8 lines it is v1's (sim/test_v2_runner detail_page_step).
inline int alertDetailPage(int page, int dir, const char* text, int cols, int lines) {
    if (!text || cols <= 0 || lines <= 0) return 0;
    const int pages = (omnr::detailLines(text, cols) + lines - 1) / lines;
    page += dir < 0 ? -1 : 1;
    if (page >= pages) page = pages - 1;
    return page < 0 ? 0 : page;
}

constexpr uint32_t RING_FROM_MS = 1000, RING_STEP_MS = 125;   // the ring shows from 1 s of a still hold, 16 steps to 3 s
// GRIMOIRE: the seal's frame tick (the T-Display coordinator's cadence): a live seal's rect repaints at most once per tick.
constexpr uint32_t SEAL_TICK_MS = 66;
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
    int menuScreen() const { return theme_->menu; }
    void setAssets(const v2draw::Assets* a) { assets_ = a; linger_ = Linger{}; lingerEnd_ = uieng::Rect{}; invalidateAll(); }   // (an out holds the old assets' video)

    // The v1 screen the current screen stands for (an engine screen's), or on a plain block screen the v1 screen left behind.
    uinav::Screen v1Screen() const { return (uinav::Screen)lastV1Screen_; }

    // To `screen`, remembering the current one for back.
    void go(int screen) {
        if (screen < 0 || screen >= theme_->nScreens) return;
        push(screen_);
        enter(screen);
    }
    void back() { enter(popBack()); }   // history entries that wrap Detail are skipped (Detail needs a row)
    // ---- 2.0 alerts, layer 2: the lingering out ----
    // block: the screen-relative block whose out plays (-1 none); start: the present it began at; from: its out progress then
    // (1024 - the in's progress when dismissed during the in, else 0); videoMs0: the video's clock then (it keeps running);
    // seed: the alert's (v2draw::alertSeed), as its frames were drawn with.
    struct Linger { int16_t block = -1; uint32_t start = 0; uint16_t from = 0; uint32_t videoMs0 = 0; uint32_t seed = 0; };
    bool lingering() const { return linger_.block >= 0; }
    // The out frame the last present worked out (every strip of the frame draws this one): false when none.
    bool lingerPlay(alertfx::Play& out) const { if (!lingering()) return false; out = lingerPlay_; return true; }
    static constexpr int kSkipOut = 0xFF;   // the AlertSkipOut hit's block byte (never a block: MAX_BLOCKS_PER_SCREEN < 0xFF)
    // EM3RITUS: the payload bytes of the touch areas an em3 block brings (no block is numbered this high).
    static constexpr int kEm3Codes = 0xE0, kEm3Node = 0xE0, kEm3Item = 0xF0, kEm3Close = 0xFD, kEm3Open = 0xFE;
    static_assert(v2lim::MAX_BLOCKS_PER_SCREEN <= kEm3Codes, "an em3 touch area's payload must not name a block");
    static_assert(v2lim::MAX_BLOCKS_PER_SCREEN < kSkipOut, "the skip target's payload must not name a block");

    // The router moved to engine screen s (the caller calls this only when it changed): true when the
    // current theme screen changed.
    bool follow(uinav::Screen s) {
        if (theme_->wraps(screen_) == (int)s) return false;   // an engine screen standing for s
        const int i = theme_->screenFor((v2theme::ScreenKind)s);
        if (i < 0 || i == screen_) return false;
        go(i);
        return true;
    }
    bool takeChanged() { const bool c = changed_; changed_ = false; return c; }

    // ---- lists (stage 4; runner.cpp) ----
    // A queued press at (x,y): true when it lands on the current screen's list (the press is the list's; the caller skips
    // its hit list). A press still tracked ends first, as a lift.
    bool listPress(int x, int y, const v2data::Ctx& d);
    // Rows to scroll (signed, plan decision 1), clamped (v2touch::clampScroll) against the last presented page; the
    // device adds them to the list's offset and re-projects.
    int takeScroll();
    // A row tap on lift: {slot "v2-row", the source's row action, row, key copied at touch-down}: codex.filtered
    // OpenDeviceDetail (sets the context's selection), omens.rows AlertOpen (key = the alert id), files.rows FileSelect
    // (key = the absolute index).
    bool takeListTap(const v2data::Ctx& d, uieng::Hit& out);
    int listRows() const;                                   // the screen's list's visible rows (0: no list)
    int paraLines() const;                                  // the screen's para block's lines per page (0: none shown; stage 4b)
    int paraCols() const;                                   // its columns (0: none shown; the device's alertDetailPage)
    int windowRows() const;                                 // listRows(), or with every list hidden by its mode the first
                                                            // list's rows (the device's projection window; 0: no list)
    const v2ctx::Context& context() const { return ctx_; }
    void syncContext(const v2data::Ctx& d);                 // the Codex scene's filter (plan decision 14)

    void escape() {
        theme_ = builtin_;
        nHist_ = 0;
        const int i = builtin_->screenFor(v2theme::C_MENU);
        enter(i >= 0 ? i : builtin_->start);
    }

    // Bench only (V2REDRAW 1 y0 y1): repaint rows y0..y1-1 (full width) through the runner's own marking path.
    void invalidateRows(int y0, int y1) { invalidateRect(0, y0, v2lim::PANEL_W, y1 - y0); }
    // Bench (V2REDRAW 1 y0 y1 x0 x1): repaint one rect; a narrow one composes as a column region over the strips it meets.
    // Held for the next present: marked now (the board calls it as a frame finishes) it would meet the last present's
    // pending flag and fall back to full-width rows.
    void invalidateRect(int x, int y, int w, int h, int parts = 1) {
        benchRect_ = uieng::Rect{x, y, w, h};
        benchParts_ = parts < 1 ? 1 : parts > MAX_REGIONS ? MAX_REGIONS : parts;
        force_ = true;
    }
    void invalidateAll() { sched_.invalidateAll(); regionsOk_ = false; force_ = true; }
    // The idle period (ms; 0: present every pass, the default). With one set, present() skips a pass that has nothing new to
    // answer: no finger down or just lifted, no list press still tracked, the touch-down count unchanged, not entered or invalidated since the last full
    // present, the same chrome fallback, not the Scan screen, and less than the period since the last full present. A scene
    // change waits at most the period (the device: v2dev.cpp). The owner's stage 6a ruling: present() cost every loop pass.
    void setIdlePeriod(uint32_t ms) { idleMs_ = ms; }

    // Once per loop pass, after the snapshot: formats values, signs blocks, marks changed rows (and the changed blocks'
    // rects as column regions; plan decision 4). A radar whose look is unchanged
    // but whose sweep moved marks only the sweep's rects (scanr::sweepRects). In the v1-chrome fallback only the ring
    // is marked: today's screen is drawn and scheduled by v1 (plan decision 3).
    // touchDowns: the sampler's touch-down count (the list gesture's lift between samples). A drag on the list disarms
    // esc for that press (plan decision 5).
    void present(const v2data::Ctx& in, uint32_t now, bool down, int x, int y, bool v1Chrome, v2esc::Detector& esc, uint32_t touchDowns = 0) {
        if (idleMs_ && !force_ && !in.sc.scan && !down && !lastDown_ && !gesture_.active() && touchDowns == lastDowns_ && v1Chrome == lastV1_ && (in.chrome ? in.chrome->theme : 0) == lastTheme_ &&
            now - lastFullAt_ < idleMs_) {
            presentPending_ = sched_.pending();
            if (!presentPending_) { nreg_ = 0; regionsOk_ = true; }
            return;
        }
        lastDown_ = down; lastDowns_ = touchDowns; lastFullAt_ = now;
        presentBody(in, now, down, x, y, v1Chrome, esc, touchDowns);
        force_ = false;   // after the body: an invalidate inside it (the chrome fallback flipping) is answered by this present
    }
    void presentBody(const v2data::Ctx& in, uint32_t now, bool down, int x, int y, bool v1Chrome, v2esc::Detector& esc, uint32_t touchDowns) {
        // Stage 5 (plan decision 4): the Mesh page's text is formatted ONCE per present, here, and every source and mode of the
        // frame (this present, the compose slices and taps that follow it) reads that one PageText through Ctx::mpage.
        v2data::Ctx d0 = in;
        if (d0.sc.mesh && !d0.mpage) { mshr::pageText(*d0.sc.mesh, meshText_); meshOk_ = true; }
        else if (!d0.sc.mesh) meshOk_ = false;
        if (meshOk_ && d0.sc.mesh && !d0.mpage) d0.mpage = &meshText_;
        // Stage 6a (plan decision 2): the Detail text likewise, read through Ctx::dtext.
        if (d0.sc.detail && !d0.dtext) { detr::detailText(*d0.sc.detail, detailText_); detailOk_ = true; }
        else detailOk_ = false;   // no scene, or the caller's own text: never fall back to an older present's
        if (detailOk_ && d0.sc.detail && !d0.dtext) d0.dtext = &detailText_;
        // Stage 6b (plan decision, Names): Attune's text likewise, read through Ctx::stext.
        if (d0.sc.attune && !d0.stext) { settingsctl::text(d0.sc.attune->control, settingsText_); settingsOk_ = true; }
        else settingsOk_ = false;
        if (settingsOk_ && d0.sc.attune && !d0.stext) d0.stext = &settingsText_;
        // Aspect's likewise, read through Ctx::atext.
        if (d0.sc.aspect && !d0.atext) { aspr::controlText(*d0.sc.aspect, aspectText_); aspectOk_ = true; }
        else aspectOk_ = false;
        if (aspectOk_ && d0.sc.aspect && !d0.atext) d0.atext = &aspectText_;
        const uint64_t bits = v2draw::modeBits(d0);          // first: which list and para are shown follows the modes
        const bool flip = bits != modeBits_;
        const uint64_t wasBits = modeBits_;
        modeBits_ = bits;
        if (flip) {   // the press in progress ends: nothing on the new mode fires until the finger lifts (review focus 2)
            gesture_.cancel();
            tapPending_ = false;
            scrollRows_ = 0;
            ++modeGen_;
        }
        const v2data::Ctx d = withPick(d0);
        syncContext(d);
        if (!v1Chrome) listSample(d, down, x, y, touchDowns, esc);
        static const scanr::ChromeState kNoChrome{};
        const scanr::ChromeState& c = d.chrome ? *d.chrome : kNoChrome;
        presentPending_ = sched_.pending();
        if (!presentPending_) { nreg_ = 0; regionsOk_ = true; }
        if (benchRect_.w > 0) {   // n equal column parts, each its own region (same pixels, n compose passes)
            for (int i = 0; i < benchParts_; ++i) {
                const int a = benchRect_.x + benchRect_.w * i / benchParts_, b = benchRect_.x + benchRect_.w * (i + 1) / benchParts_;
                markRect(uieng::Rect{a, benchRect_.y, b - a, benchRect_.h});
            }
            benchRect_ = uieng::Rect{}; benchParts_ = 1;
        }
        fresh_ = false;
        if (v1Chrome != lastV1_) { lastV1_ = v1Chrome; invalidateAll(); }
        // A palette change repaints the screen: block signatures do not include the palette (stage 6b, plan decision 1).
        if (c.theme != lastTheme_) {   // (the idle gate above lets it through)
            const bool first = lastTheme_ < 0; lastTheme_ = c.theme;
            if (!first) { invalidateAll(); resetSeal(); }   // GRIMOIRE: no embers in the old palette's inks
        }
        // A mode flip repaints what the flip changes, once: a block that turns on is signed from zero below (so it is marked),
        // a block that turns off is marked here; blocks shown in both modes (the chrome) are not touched (v1 repaints its
        // body band only; the speed gate, Task 8, holds the flip to that).
        const v2theme::Screen& sc = theme_->screens[screen_];
        if (!v1Chrome) stepEm3(d, now, down, x, y);
        for (int i = 0; i < sc.n && !v1Chrome; ++i) {
            const int bi = sc.first + i;
            const v2theme::Block& b = theme_->blocks[bi];
            if (!v2draw::shownUnder(*theme_, bi, modeBits_)) {
                if (flip && v2draw::shownUnder(*theme_, bi, wasBits)) { mark(b.r); startLinger(i, d, now); }   // turned off: its rect repaints
                memset(&st_[i], 0, sizeof st_[i]); continue;
            }   // (turned on: its sig 0 differs, so it is marked below)
            if (b.type == v2theme::B_ALERT && v2draw::alertVideoX(*theme_, b)) {   // layer 2: a video moves every frame: its whole rect
                // Its clock: anchored once when the alert is first seen (now - age, while the age is still below its cap: the
                // device saturates it at 60 s), then now - anchor, so a held alert's video keeps looping.
                const scanr::AlertScene* al = d.sc.scan ? &d.sc.scan->alert : nullptr;
                if (al && al->active && (!videoAnchored_ || !havePrevAlert_ || !scanpres::sameAlert(prevAlert_, *al))) { videoAnchor_ = now - al->age; videoAnchored_ = true; }
                st_[i].videoClock = true; st_[i].videoMs = now - videoAnchor_;
                st_[i].sig = 1;
                mark(b.r);
                continue;
            }
            if (b.type == v2theme::B_ALERT) {   // 2.0 alerts: animated while it settles, then only what still moves (as v1's takeover)
                v2draw::BlockState n = st_[i];
                const scanr::AlertScene* al = d.sc.scan ? &d.sc.scan->alert : nullptr;
                const bool wasOn = st_[i].sig != 0;
                n.sig = 1;
                const artpack::Art* clip = b.art < v2lim::MAX_ART_FILES && assets_ ? assets_->art[b.art] : nullptr;   // as drawBlock's
                const bool same = al && wasOn && !presentPending_ && havePrevAlert_ && scanpres::sameAlert(prevAlert_, *al);
                if (b.rite == scanr::RITE_SIGIL && same && al->age >= prevAlert_.age) {   // EM3RITUS: likewise
                    uieng::Rect rg[v2em3::MAX_RECTS];
                    const int nr = v2em3::movedAlert(toRect(b.r), *al, (int)prevAlert_.age, rg, 4);
                    for (int k = 0; k < nr; ++k) markRect(rg[k]);
                } else if (b.rite == scanr::RITE_SEANCE) {   // GRIMOIRE: it says itself what moved since the frame before
                    if (same && al->age >= prevAlert_.age) {
                        uieng::Rect rg[v2seance::MAX_REGIONS];
                        const int nr = v2seance::moved(toRect(b.r), *al, prevAlert_.age, rg, v2seance::MAX_REGIONS);
                        for (int k = 0; k < nr; ++k) markRect(rg[k]);
                    } else mark(b.r);
                } else if (same && scanr::alertSettled(prevAlert_) && scanr::alertSettled(*al)) {
                    uieng::Rect rg[8];
                    const int nr = scanr::alertRegions(toRect(b.r), *al, d.sc.scan->theme, rg, 8, v2lim::PANEL_W, b.rite == v2theme::kRiteTheme ? -1 : (int)b.rite, clip);
                    for (int k = 0; k < nr; ++k) markRect(rg[k]);
                } else mark(b.r);
                st_[i] = n;
                continue;
            }
            if (b.type == v2theme::B_SEAL) { presentSeal(i, b, d, now); continue; }
            if (b.type == v2theme::B_EM3) { presentEm3(i, b); continue; }
            v2draw::BlockState n = st_[i];
            v2draw::stateOf(*theme_, screen_, bi, d, n);
            n.pressed = down && b.type == v2theme::B_BUTTON && x >= b.r.x && x < b.r.x + b.r.w && y >= b.r.y && y < b.r.y + b.r.h;
            n.frame = 0;
            if (b.type == v2theme::B_LIST) {   // plan decision 18: the page marks the whole list, a changed row only its row
                n.sig = listMeta(b, d);
                const bool whole = n.sig != st_[i].sig;
                signRows(b, d, whole);
                if (whole) mark(b.r);
                n.motion = 0; n.at = st_[i].at;
                st_[i] = n;
                continue;
            }
            if (b.type == v2theme::B_PICTURE && assets_ && b.art < v2lim::MAX_ART_FILES && assets_->art[b.art] && artpack::animated(*assets_->art[b.art]))
                n.frame = (uint8_t)scanr::decorFrame(*assets_->art[b.art], now, v2lim::PANEL_W);
            // Scan's parts are drawn at the scene's own clock (sc.now), not at present's: sign them at it too.
            const uint32_t clk = d.sc.scan && b.type >= v2theme::B_COUNT && b.type <= v2theme::B_SPECTRUM ? d.sc.scan->now : now;
            n.sig = sign(n, b, c, d.sc.scan, clk);
            if (b.type == v2theme::B_PARA) n.sig = paraSig(b, d, n.sig);
            if (b.type == v2theme::B_MAP) n.sig = mapSig(d, n.sig);
            if (b.type == v2theme::B_CHART || b.ink.kind == 5) n.sig = detailSig(b, d, n.sig);
            if (b.type == v2theme::B_TOUCHPAD) n.sig = padSig(d, n.sig);
            n.motion = motion(b, d.sc.scan, clk);
            n.at = st_[i].at;
            if (n.sig != st_[i].sig) { mark(b.r); n.at = clk; }
            else if (n.motion != st_[i].motion) { markSweep(b, d.sc.scan, st_[i].at, clk); n.at = clk; }
            st_[i] = n;
        }
        if (d.sc.scan) prevAlert_ = d.sc.scan->alert; else prevAlert_ = scanr::AlertScene{};
        havePrevAlert_ = true;
        stepLinger(now, v1Chrome);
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
    // A frame is pending. Not before the first present after entering a screen (stage 4, plan decision 17): the device
    // composes only while a frame is pending and presents only while none is, so an entry frame composed before that
    // present drew the screen from the previous screen's scene and blank block states, and the present after it then
    // re-marked every block (a second, overlapping, more-than-a-panel frame).
    bool pending() const { return sched_.pending() && !fresh_; }
    // The frame begun by the last enter() has been handed out in full (the device's touch gate waits for it; M6).
    bool entryShown() const { return entryShown_; }
    scanpres::StripScheduler::Slice nextSlice(int budget) {
        const scanpres::StripScheduler::Slice sl = sched_.step(budget);
        if (sl.done && !fresh_) entryShown_ = true;
        return sl;
    }
    const v2draw::BlockState& state(int i) const { return st_[i]; }
    // GRIMOIRE: the seal's state (one per runner; fresh on every enter, theme load and palette change).
    const seal::State& sealState() const { return seal_; }
    // EM3RITUS: the living parts' state (one per runner; kept from screen to screen: the nodes' marks are for good, and the
    // device keeps them across restarts through em3Slots / setEm3Slots).
    const v2em3::State& em3State() const { return em3_; }
    // Previews only: the state as after nine quiet seconds of scene d, past the start-up, so a still picture shows the daemon awake.
    void settleEm3(const v2data::Ctx& d, uint32_t now) {
        for (uint32_t back = 136; back > 0; --back) {
            if (d.sc.scan) v2em3::stepScan(em3_, *d.sc.scan, now - back * v2em3::TICK_MS);
            else if (d.sc.mesh) v2em3::stepMesh(em3_, *d.sc.mesh, now - back * v2em3::TICK_MS);
        }
        em3_.firstAt = now - v2em3::INTRO_MS - v2em3::HINT_MS - 1;
    }
    void setEm3Slots(const v2em3::Slots& s) { em3_.slots = s; }
    bool takeEm3Slots(v2em3::Slots& out) { if (!em3_.slotsChanged) return false; em3_.slotsChanged = false; out = em3_.slots; return true; }

    // In the fallback, after today's whole screen: only the ring; otherwise compose() (v2draw::over).
    void over(scanr::S& s, const v2data::Ctx& d, bool v1Chrome) const {
        static const v2draw::Assets none = {};
        v2draw::over(s, *theme_, screen_, st_, withPick(d), assets_ ? *assets_ : none, ring_, v1Chrome, lingering() ? &lingerPlay_ : nullptr);
    }
    // The current screen (an engine screen or a plain block screen), composed whole from its blocks.
    void compose(scanr::S& s, const v2data::Ctx& d) const {
        static const v2draw::Assets none = {};
        v2draw::compose(s, *theme_, screen_, st_, withPick(d), assets_ ? *assets_ : none, ring_, lingering() ? &lingerPlay_ : nullptr);
    }
    // The theme picker the themes.* sources read (the device fills it when wantsPicker() lands on a screen).
    v2pick::Picker& picker() { return pick_; }
    const v2pick::Picker& picker() const { return pick_; }
    // A theme.use tap that has something to do: true once, with what to write.
    bool takeUse(v2pick::Use& out) { if (!useWanted_) return false; useWanted_ = false; out = use_; return true; }
    // The current screen reads a themes.* source: the device lists the card when it is entered.
    bool wantsPicker() const {
        const v2theme::Screen& sc = theme_->screens[screen_];
        for (int i = 0; i < sc.n; ++i) {
            const v2theme::Block& b = theme_->blocks[sc.first + i];
            if (b.type == v2theme::B_VALUE && b.source >= v2data::S_PICK && b.source <= v2data::S_PSTATUS) return true;
        }
        return false;
    }
    // The current screen stands for a v1 engine screen it draws itself (stage 3: Scan).
    bool engine() const { return theme_->screens[screen_].engine < v2theme::C_N; }
    // The pending frame's column regions (at most MAX_REGIONS; past that the last grows over the rest), or 0: compose
    // the scheduler's rows at full width (a full repaint, or new marks while a frame was pending).
    static constexpr int MAX_REGIONS = 12;
    int regions(uieng::Rect* out, int cap) const {
        if (!regionsOk_) return 0;
        const int n = nreg_ < cap ? nreg_ : cap;
        // Plan decision 17: regions that would compose at least as many pixels as the full-width rows they span (the
        // scheduler's one row range) are composed as rows. A region costs its width over the 16-row strips it meets.
        uint32_t cost = 0;
        int y0 = v2lim::PANEL_H, y1 = 0;
        for (int i = 0; i < n; ++i) {
            const uieng::Rect& r = reg_[i];
            const int a = r.y / 16 * 16, b = (r.y + r.h + 15) / 16 * 16;
            const int lo = r.x < 0 ? 0 : r.x, hi = r.x + r.w > v2lim::PANEL_W ? v2lim::PANEL_W : r.x + r.w;
            if (hi > lo && b > a) cost += (uint32_t)(hi - lo) * (uint32_t)(b - a);
            y0 = std::min(y0, a); y1 = std::max(y1, b);
        }
        if (n > 0 && y1 > y0 && cost >= (uint32_t)v2lim::PANEL_W * (uint32_t)(y1 - y0)) return 0;
        for (int i = 0; i < n; ++i) out[i] = reg_[i];
        return n;
    }

    // The screen's hit list (plan decision 8): v1's hits dropped, then the shown tap blocks topmost first as {"v2",
    // OrientToggle, mode generation << 16 | screen << 8 | block index}. In the v1-chrome fallback v1's list is left as it is.
    void hits(uieng::HitList& h, bool v1Chrome) const {
        if (v1Chrome) return;
        constexpr int CAP = (int)(sizeof h.items / sizeof h.items[0]);
        h.count = 0;
        const v2theme::Screen& sc = theme_->screens[screen_];
        // 2.0 alerts: a shown alert block is an AlertDismiss target, hit before every other block (so it wins where they
        // overlap); while a HIGH alert shows, one whole-screen target replaces all the others (v1's rule: a tap anywhere).
        int nAlert = 0;
        for (int i = 0; i < sc.n; ++i) nAlert += theme_->blocks[sc.first + i].type == v2theme::B_ALERT && v2draw::shownUnder(*theme_, sc.first + i, modeBits_);
        if (nAlert && (modeBits_ >> v2data::M_SCAN_ALERT_HIGH & 1)) {
            h.count = 0;
            h.add("alert", uieng::Rect{0, 0, v2lim::PANEL_W, v2lim::PANEL_H}, uieng::Action::AlertDismiss, 0, nullptr, "Dismiss the alert");
            return;
        }
        if (lingering()) {   // layer 2: the lingering out's skip, first (it wins over the blocks drawn under the out)
            const v2theme::Rect16& r = theme_->blocks[sc.first + linger_.block].r;
            h.add("v2", uieng::Rect{r.x, r.y, r.w, r.h}, uieng::Action::AlertSkipOut, payloadOf(kSkipOut), nullptr, "Skip the alert's out");
        }
        for (int i = sc.n - 1; i >= 0 && h.count < CAP; --i) {
            const v2theme::Block& b = theme_->blocks[sc.first + i];
            if (b.type == v2theme::B_ALERT && v2draw::shownUnder(*theme_, sc.first + i, modeBits_))
                h.add("alert", uieng::Rect{b.r.x, b.r.y, b.r.w, b.r.h}, uieng::Action::AlertDismiss, 0, nullptr, "Dismiss the alert");
        }
        if (em3Hits(h)) return;
        for (int i = sc.n - 1; i >= 0 && h.count < CAP; --i) {
            const v2theme::Block& b = theme_->blocks[sc.first + i];
            if (!b.tap.kind && !b.hold.kind) continue;
            if (b.type == v2theme::B_LIST) continue;           // its presses go through listPress
            if (!v2draw::shownUnder(*theme_, sc.first + i, modeBits_)) continue;   // hidden by its mode: no tap
            h.add("v2", uieng::Rect{b.r.x, b.r.y, b.r.w, b.r.h}, uieng::Action::OrientToggle, payloadOf(i), nullptr, "v2 block");
        }
    }

    // A committed "v2" hit on block `block` (screen-relative): moves the runner for go/menu/back and
    // gives the v1 hit that does the rest; false = nothing for v1 to do.
    bool tap(int block, const v2data::Ctx& c, uieng::Hit& out) {
        const v2theme::Screen& sc = theme_->screens[screen_];
        if (block < 0 || block >= sc.n) return false;
        const v2theme::Block& b = theme_->blocks[sc.first + block];
        if (!v2draw::shownUnder(*theme_, sc.first + block, modeBits_)) return false;   // hidden by its mode
        return act(b.tap, b.r, c, out, block);
    }
    // A committed "v2" hit from hits(): refused when it was taken on another screen or under other modes (a press
    // queued before a change; a mode flip ends the press).
    // The lingering out's skip (AlertSkipOut) is consumed here: the out ends, its rect repaints, nothing for the device.
    bool tapHit(int payload, const v2data::Ctx& c, uieng::Hit& out) {
        if (payload < 0 || (payload & ~0xFF) != (payloadOf(0) & ~0xFF)) return false;
        if ((payload & 0xFF) == kSkipOut) {
            if (lingering()) { lingerEnd_ = toRect(theme_->blocks[theme_->screens[screen_].first + linger_.block].r); linger_ = Linger{}; force_ = true; }
            return false;
        }
        if ((payload & 0xFF) >= kEm3Codes) return em3Tap(payload & 0xFF, out);
        return tap(payload & 0xFF, c, out);
    }
    // The touch sampler's hold fired on holdRect(): the screen's on_hold block, or today's bridge chip in the fallback.
    bool hold(const v2data::Ctx& c, bool v1Chrome, uieng::Hit& out) {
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
    // The current screen's touchpad block's rect, its mode ignored (the rect is static; plan Decision 8), or a zero rect.
    v2theme::Rect16 touchpadRect() const {
        const v2theme::Screen& sc = theme_->screens[screen_];
        for (int i = 0; i < sc.n; ++i) if (theme_->blocks[sc.first + i].type == v2theme::B_TOUCHPAD) return theme_->blocks[sc.first + i].r;
        return v2theme::Rect16{0, 0, 0, 0};
    }

private:
    static uieng::Rect toRect(const v2theme::Rect16& r) { return uieng::Rect{r.x, r.y, r.w, r.h}; }
    static uieng::Hit hit(const char* slot, uieng::Rect r, uieng::Action a, int payload) { return uieng::Hit{slot, r, a, payload, nullptr, "v2 action"}; }

    int holdBlock() const {
        const v2theme::Screen& sc = theme_->screens[screen_];
        for (int i = 0; i < sc.n; ++i) if (theme_->blocks[sc.first + i].hold.kind && v2draw::shownUnder(*theme_, sc.first + i, modeBits_)) return i;
        return -1;
    }
    // Layer 2: block i (screen-relative) was just turned off by a mode flip. A video block whose alert went inactive (not a
    // level flip: the alert still on) starts its out, from the in's progress at the last present's age.
    void startLinger(int i, const v2data::Ctx& d, uint32_t now) {
        const int bi = theme_->screens[screen_].first + i;
        const v2theme::AlertX* x = v2draw::alertVideoX(*theme_, theme_->blocks[bi]);
        if (!x || !v2draw::alertOutLen(*x) || !havePrevAlert_ || !prevAlert_.active) return;
        if (d.sc.scan && d.sc.scan->alert.active) return;
        if (lingering()) lingerEnd_ = toRect(theme_->blocks[theme_->screens[screen_].first + linger_.block].r);   // (marked anyway: one out at a time)
        const int prog = v2draw::alertInProgress(*x, prevAlert_.age);
        const uint32_t v0 = st_[i].videoClock ? st_[i].videoMs : prevAlert_.age;   // the video's clock at the last present (st_ not yet cleared)
        linger_ = Linger{(int16_t)i, now, (uint16_t)(prog < 1024 ? 1024 - prog : 0), v0, v2draw::alertSeed(prevAlert_, bi)};
    }
    // Once per present, after the blocks: the out's frame for now, or its end (at 1024, when an alert block is shown again,
    // or in the v1-chrome fallback). Its rect is marked every frame and once more when it ends.
    void stepLinger(uint32_t now, bool v1Chrome) {
        if (lingerEnd_.w > 0) { markRect(lingerEnd_); lingerEnd_ = uieng::Rect{}; }
        if (!lingering()) return;
        const v2theme::Screen& sc = theme_->screens[screen_];
        const v2theme::Block& b = theme_->blocks[sc.first + linger_.block];
        mark(b.r);
        bool alertShown = false;
        for (int i = 0; i < sc.n; ++i) alertShown |= theme_->blocks[sc.first + i].type == v2theme::B_ALERT && v2draw::shownUnder(*theme_, sc.first + i, modeBits_);
        const v2theme::AlertX* x = v2draw::alertVideoX(*theme_, b);
        const uint32_t L = x ? v2draw::alertOutLen(*x) : 0, el = now - linger_.start, from = linger_.from;
        const uint64_t t = L ? from + (uint64_t)el * (1024u - from) / L : 1024u;
        if (alertShown || v1Chrome || t >= 1024) { linger_ = Linger{}; return; }
        lingerPlay_ = alertfx::Play{toRect(b.r), x->video < v2lim::MAX_VIDEO_FILES && assets_ ? assets_->video[x->video] : nullptr, linger_.videoMs0 + el,
                                    (alertfx::Fx)x->fxOut, true, (int)t, from * L / 1024u + el, linger_.seed, L};
    }
    int payloadOf(int block) const { return (int)(modeGen_ & 0x7F) << 16 | screen_ << 8 | block; }
    // The context the blocks read: the picker, the screen context, the list's rows and (stage 4b) the shown para block's
    // lines per page and columns.
    v2data::Ctx withPick(const v2data::Ctx& d) const;
    int listBlock() const;                                  // the screen-relative index of the screen's shown list, or -1
    int paraBlock() const;                                  // the same for its first shown para block, or -1
    uint32_t paraSig(const v2theme::Block& b, const v2data::Ctx& d, uint32_t look) const;
    static uint32_t mapSig(const v2data::Ctx& d, uint32_t look);   // a map block's: what dompres::sceneDirty's mapSame + fix state compare
    // a chart's (its history and band) or a band-ink block's (the band): what its pixels draw from the Detail scene
    static uint32_t detailSig(const v2theme::Block& b, const v2data::Ctx& d, uint32_t look);
    static uint32_t padSig(const v2data::Ctx& d, uint32_t look);   // a touchpad's: the trail's count and dots (what drawPad draws)
    void listSample(const v2data::Ctx& d, bool down, int x, int y, uint32_t touchDowns, v2esc::Detector& esc);
    void listEnded(v2touch::ListGesture::Ev ev);
    uint32_t listMeta(const v2theme::Block& b, const v2data::Ctx& d) const;
    void signRows(const v2theme::Block& b, const v2data::Ctx& d, bool whole);
    int popBack() {
        while (nHist_) {
            const int s = hist_[--nHist_];
            if (theme_->wraps(s) != v2theme::C_DETAIL) return s;
        }
        return theme_->start;
    }
    void push(int s) {
        if (nHist_ == v2lim::HISTORY) { memmove(hist_, hist_ + 1, sizeof hist_[0] * (v2lim::HISTORY - 1)); --nHist_; }
        hist_[nHist_++] = (int8_t)s;
    }
    void enter(int s) {
        screen_ = s;
        modeBits_ = 1;                                       // no mode known on the new screen until its first present
        const int w = theme_->wraps(s);                      // an engine screen: the router is on its v1 screen
        if (w >= 0) lastV1Screen_ = w;
        memset(st_, 0, sizeof st_);
        havePrevAlert_ = false;
        linger_ = Linger{}; lingerEnd_ = uieng::Rect{};       // an out belongs to its screen
        ring_ = v2draw::Ring{false, 0, 0, 0};
        sched_.reset(v2lim::PANEL_H);
        invalidateAll();
        nreg_ = 0;
        changed_ = true;
        gesture_.cancel();
        tapPending_ = false;
        scrollRows_ = 0;
        listOff_ = listRaw_ = listTotal_ = 0;   // stage 4b: no offset correction carried to another screen
        fresh_ = true;
        entryShown_ = false;
        v2em3::closeMenu(em3_); em3_.look.open = em3_.look.pop = 0; em3_.look.pick = -1;   // EM3RITUS: the menu belongs to its screen
        resetSeal();                                         // GRIMOIRE: no embers carried from another screen or theme
    }
    void resetSeal() { seal_ = seal::State{}; sealShown_ = seal::State{}; sealFeed_ = v2seal::Feed{}; sealTick_ = 0; }
    // GRIMOIRE: the screen's seal block (one per screen, the loader's rule): the state steps once per present, at the Scan
    // scene's clock; its look (sig) is whether it seeks; its motion, sampled once per SEAL_TICK_MS tick, is the rotation and
    // the tick (live: the embers and flares move every tick), or the rotation alone while seeking (still: nothing repaints).
    // The block draws sealShown_, the state as of its last repaint, so a region of another block composed over the seal
    // between ticks draws the same pixels as the rest of it (incremental equals full).
    void presentSeal(int i, const v2theme::Block& b, const v2data::Ctx& d, uint32_t now) {
        const uint32_t clk = d.sc.scan ? d.sc.scan->now : now;
        if (d.sc.scan) v2seal::feed(sealFeed_, seal_, *d.sc.scan, clk);
        v2draw::BlockState n = st_[i];
        n.seal = &sealShown_;
        n.sig = seal_.seeking ? 2u : 1u;
        const uint32_t tick = clk / SEAL_TICK_MS;
        const uint32_t rot = (uint32_t)seal_.rotOuter ^ (uint32_t)seal_.rotInner << 10;
        if (n.sig != st_[i].sig || tick != sealTick_) { n.motion = seal_.seeking ? rot : rot ^ tick << 20; sealTick_ = tick; }
        if (n.sig != st_[i].sig || n.motion != st_[i].motion) { mark(b.r); n.at = clk; sealShown_ = seal_; }
        st_[i] = n;
    }
    // EM3RITUS: the screen's em3 part p, or -1.
    int em3Block(int p) const {
        const v2theme::Screen& sc = theme_->screens[screen_];
        for (int i = 0; i < sc.n; ++i) { const v2theme::Block& b = theme_->blocks[sc.first + i]; if (b.type == v2theme::B_EM3 && b.part == p) return i; }
        return -1;
    }
    bool em3Menu() const { return em3Block(v2em3::PT_SCAN) >= 0 || em3Block(v2em3::PT_FRAME) >= 0; }
    // Once per present, before the blocks: at most once per tick, and never while a frame is being handed out (its strips all
    // draw one Look), the state steps from the screen's scene; the blocks then mark what differs from the Look before.
    void stepEm3(const v2data::Ctx& d, uint32_t now, bool down, int x, int y) {
        em3Moved_ = false;
        const v2theme::Screen& sc = theme_->screens[screen_];
        bool any = false, first = false;
        for (int i = 0; i < sc.n; ++i) if (theme_->blocks[sc.first + i].type == v2theme::B_EM3) { any = true; first |= !st_[i].em3; }
        if (!any) return;
        const uint32_t clk = d.sc.scan ? d.sc.scan->now : now, tick = clk / v2em3::TICK_MS;
        em3Clk_ = clk;
        if (em3_.menu) v2em3::touchMenu(em3_, down ? v2em3::itemAt(x, y) : -1);
        if (d.sc.scan && d.sc.scan->alert.active && d.sc.scan->alert.conf == ui::CONF_HIGH) v2em3::closeMenu(em3_);
        if (!first && (tick == em3Tick_ || presentPending_)) return;
        em3Tick_ = tick; em3Moved_ = true; em3Was_ = em3_.look;
        if (d.sc.scan) v2em3::stepScan(em3_, *d.sc.scan, clk);
        else if (d.sc.mesh) v2em3::stepMesh(em3_, *d.sc.mesh, clk);
        else v2em3::stepFrame(em3_, clk);
        if (d.sc.detail) v2em3::setGauge(em3_, d.sc.detail->rssi);
        uieng::Rect rg[v2em3::MAX_RECTS];
        const int n = v2em3::changedMenu(em3Was_, em3_.look, rg, 3);
        for (int k = 0; k < n; ++k) markRect(rg[k]);
    }
    void presentEm3(int i, const v2theme::Block& b) {
        const bool first = !st_[i].em3;
        st_[i].em3 = &em3_.look; st_[i].sig = 1;
        if (first) { mark(b.r); return; }
        if (!em3Moved_) return;
        uieng::Rect rg[v2em3::MAX_RECTS];
        const int n = v2em3::changed((v2em3::Part)b.part, em3Was_, em3_.look, rg, v2em3::MAX_RECTS);
        for (int k = 0; k < n; ++k) markRect(rg[k]);
    }
    void em3Hit(uieng::HitList& h, const uieng::Rect& r, int code, const char* what) const { h.add("v2", r, uieng::Action::OrientToggle, payloadOf(code), nullptr, what); }
    // The menu open: its symbols, the sigil and the rest of the screen, and nothing else (true). Closed: the sigil, the nodes.
    bool em3Hits(uieng::HitList& h) const {
        if (!em3Menu()) return false;
        if (em3_.menu) {
            for (int k = 0; k < v2em3::ITEMS; ++k) em3Hit(h, v2em3::itemRect(k), kEm3Item + k, "Open this screen");
            em3Hit(h, uieng::Rect{180, 100, 120, 120}, kEm3Close, "Close the menu");
            em3Hit(h, uieng::Rect{0, 0, v2lim::PANEL_W, v2lim::PANEL_H}, kEm3Close, "Close the menu");
            return true;
        }
        em3Hit(h, v2em3::sigilRect(em3Block(v2em3::PT_SCAN) >= 0), kEm3Open, "Open the menu");
        const int w = em3Block(v2em3::PT_WEB);
        if (w >= 0 && v2draw::shownUnder(*theme_, theme_->screens[screen_].first + w, modeBits_))
            for (int k = 0; k < v2em3::NODES; ++k) if (em3_.seen[k]) em3Hit(h, v2em3::nodeRect(k), kEm3Node + k, "Choose this node");
        return false;
    }
    bool em3Tap(int code, uieng::Hit& out) {
        force_ = true;
        if (code == kEm3Open) { v2em3::openMenu(em3_, em3Clk_); return false; }
        if (code == kEm3Close) { v2em3::closeMenu(em3_); return false; }
        if (code >= kEm3Item && code < kEm3Item + v2em3::ITEMS && em3_.menu) {
            const int to = theme_->screenFor(v2em3::itemScreen(code - kEm3Item));
            v2em3::closeMenu(em3_);
            if (to < 0 || to == screen_) return false;
            push(screen_);
            return moveTo(to, v2em3::itemRect(code - kEm3Item), out);
        }
        if (code >= kEm3Node && code < kEm3Node + v2em3::NODES) em3_.chosen = code - kEm3Node;
        return false;
    }
    void mark(const v2theme::Rect16& r) { markRect(uieng::Rect{r.x, r.y, r.w, r.h}); }
    void markRect(const uieng::Rect& r) {
        if (r.w <= 0 || r.h <= 0) return;
        sched_.invalidate(r.y, r.y + r.h);
        if (presentPending_) regionsOk_ = false;           // new marks while a frame is pending: rows only (as v1's wasPending)
        if (!regionsOk_) return;
        if (nreg_ < MAX_REGIONS) { reg_[nreg_++] = r; return; }
        uieng::Rect& l = reg_[nreg_ - 1];                  // out of slots: the last grows over it (never drop a repaint)
        const int x0 = std::min(l.x, r.x), y0 = std::min(l.y, r.y), x1 = std::max(l.x + l.w, r.x + r.w), y1 = std::max(l.y + l.h, r.y + r.h);
        l = uieng::Rect{x0, y0, x1 - x0, y1 - y0};
        sched_.invalidate(y0, y1);
    }
    static uint8_t styleOf(const scanr::ScanScene* sc) { return sc && sc->animateSweep ? scanr::liveStyle(sc->sweep, v2lim::PANEL_W) : uint8_t(ui::SW_RADAR); }
    // What moves on its own: the radar's sweep (its angle for the radar sweep, the clock for the other styles).
    static uint32_t motion(const v2theme::Block& b, const scanr::ScanScene* sc, uint32_t now) {
        if (b.type != v2theme::B_RADAR || !sc || !sc->animateSweep) return 0;
        return styleOf(sc) == ui::SW_RADAR ? scanr::sweepAngle(now) : now;
    }
    void markSweep(const v2theme::Block& b, const scanr::ScanScene* sc, uint32_t t0, uint32_t t1) {
        uieng::Rect rg[6];
        const int n = scanr::sweepRects(styleOf(sc), toRect(b.r), t0, t1, rg, 6);
        for (int i = 0; i < n; ++i) markRect(rg[i]);
    }

    // A v1 hit for a move to screen s: Nav to the v1 screen it stands for, or none (a plain block screen, or Detail).
    bool moveTo(int s, const uieng::Rect& r, uieng::Hit& out) {
        if (s < 0) return false;
        enter(s);   // (callers pop with popBack: Detail is never re-entered from history)
        const int w = theme_->wraps(s);
        if (w < 0) return false;
        const v2theme::ScreenKind c = (v2theme::ScreenKind)w;
        if (c == v2theme::C_DETAIL) return false;   // Detail needs a row: reached only as the v1 screen left behind
        out = hit("v2-go", r, uieng::Action::Nav, c == v2theme::C_FILES ? (int)uieng::ScreenId::Files : (int)c);
        return true;
    }

    // block: the screen-relative block whose on_tap this is (-1: a hold), for its disabled look.
    bool act(const v2theme::Action& a, const v2theme::Rect16& r16, const v2data::Ctx& d, uieng::Hit& out, int block = -1) {
        static const scanr::ChromeState kNoChrome{};
        const scanr::ChromeState& c = d.chrome ? *d.chrome : kNoChrome;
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
        case v2nav::ACT_BACK:
            // On Detail (the stage 6a engine screen): v1's Back, so the router returns to the origin with
            // its scope, scroll and range, and the runner follows it there; never the v2 history.
            if (theme_->wraps(screen_) == v2theme::C_DETAIL) { out = hit("v2-back", r, A::Back, 0); return true; }
            return moveTo(popBack(), r, out);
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
        case v2nav::ACT_FILTER:   // the router opens Codex; LOCATED (arg 3) is its own v1 action
            ctx_.filter = a.arg;
            out = a.arg == 3 ? hit("v2-filter", r, A::OpenLocatedCodex, 0) : hit("v2-filter", r, A::CodexFilter, a.arg);
            return true;
        case v2nav::ACT_OPEN_THREAT: out = hit("v2-threat", r, A::OpenThreatDetail, 0); return true;   // the device attaches the matched key
        case v2nav::ACT_PAGE: {   // the device pages the screen's list by listRows() (it handles "v2-page" itself)
            if (disabled(a, block, d)) return false;   // final review I1: a page button that looks disabled does nothing
            // Omens: v1 AlertPage (the detail's text while it is open, else the list); Files: v1 FilePage.
            const int w = theme_->wraps(screen_);
            const A pa = w == v2theme::C_ECHOES ? A::EchoPage : w == v2theme::C_OMENS ? A::AlertPage : w == v2theme::C_FILES ? A::FilePage : A::CodexPage;
            out = hit("v2-page", r, pa, a.arg ? 1 : -1);
            return true;
        }
        // Stage 4b (plan decision 8): Omens' and Files' taps, v1's actions (the loader keeps them on their engine screen).
        // alert.test: the device pushes the test alert and moves to Scan; the runner follows it (follow), as stage 3's moved.
        case v2nav::ACT_ALERT_TEST: out = hit("v2-alert", r, A::AlertTest, 0); return true;
        case v2nav::ACT_ALERT_CLOSE: out = hit("v2-alert", r, A::AlertClose, 0); return true;
        case v2nav::ACT_FILES_REFRESH: out = hit("v2-files", r, A::FileRefresh, 0); return true;
        case v2nav::ACT_FILES_DELETE: if (disabled(a, block, d)) return false; out = hit("v2-files", r, A::FileDelete, 0); return true;
        case v2nav::ACT_FILES_YES: out = hit("v2-files", r, A::FileConfirmYes, 0); return true;
        case v2nav::ACT_FILES_NO: out = hit("v2-files", r, A::FileConfirmNo, 0); return true;
        // Stage 5 (plan decisions 6, 7): Mesh's and Domain's taps are v1's hits (uieng::meshHits, domainHits: slot, action,
        // payload), applied by the device as today (MeshPage: uieng::meshNavigate over nav.meshPage; MeshEnroll / MeshResetNet:
        // the router's enroll / reset requests; RangeStep: domr::rangeIndexStep, clamped). A command reaches only what v1
        // lists on the page shown (the clamped one): SCANNING / CONNECTION on a node page, ENROLL / RESET on the network page.
        case v2nav::ACT_MESH: {
            static const char* const kSlot[] = {"node-previous", "mesh-page", "node-scanning", "node-connection", "node-network", "enroll", "reset"};
            static const int8_t kCmd[] = {-1, 1, 2, 3, 4, 0, 0};
            static_assert(sizeof kSlot / sizeof kSlot[0] == v2nav::kNMeshActs && sizeof kCmd == v2nav::kNMeshActs, "one v1 hit per mesh:* action");
            if (a.arg >= v2nav::kNMeshActs) return false;
            const int page = d.sc.mesh ? uieng::meshPage(d.sc.mesh->page, d.sc.mesh->nRows) : -1;
            const bool net = page == uieng::MESH_NETWORK_PAGE, node = page > 0 && !net;
            if ((a.arg == 2 || a.arg == 3) && !node) return false;
            if (a.arg >= 5 && !net) return false;
            out = hit(kSlot[a.arg], r, a.arg == 5 ? A::MeshEnroll : a.arg == 6 ? A::MeshResetNet : A::MeshPage, kCmd[a.arg]);
            return true;
        }
        case v2nav::ACT_RANGE: out = hit(a.arg ? "range-plus" : "range-minus", r, A::RangeStep, a.arg ? 1 : -1); return true;
        // Stage 6a: Detail's taps are v1's (uieng::detailHits: slot, action, payload), applied by the device as today (DetailPage
        // cycles nav.detailPage, 3 pages or BLE 2; ClientPage steps nav.clientOffset by detailClients' nRows, clamped by
        // uiproj::pageOffset). They reach only what v1 offers: nothing while the device is gone (only BACK remains), and the client
        // arrows only on the clients page (page 2 of a Wi-Fi device), where v1 adds both.
        case v2nav::ACT_DETAIL: {
            const detr::DetailScene* x = d.sc.detail;
            if (!x || !x->valid || a.arg >= v2nav::kNDetailActs) return false;
            if (a.arg == 0) { out = hit("detail-page", r, A::DetailPage, 0); return true; }
            if (x->page != 2 || x->band == ui::BAND_BLE) return false;
            out = a.arg == 1 ? hit("client-prev", r, A::ClientPage, -1) : hit("client-next", r, A::ClientPage, 1);
            return true;
        }
        // Stage 6b (plan decision 9): Attune's taps are v1's (settingsctl::hits: slot, action, payload), applied by the device as
        // today (settingsctl::apply; the adapter's ForgetArm on 40). They reach only what v1 lists for the view: the tabs and the
        // cards of the clamped tab in the cards view, the editor's -, +, DEFAULT and DONE only while a valid editor is open (a card
        // press released after the flip to an editor emits nothing: no second editor, no FORGET).
        case v2nav::ACT_SETTINGS: {
            const atnr::AttuneScene* x = d.sc.attune;
            if (!x || a.arg >= v2nav::kNSettingsActs) return false;
            const settingsctl::State& v = x->control.view;
            const bool editor = settingsctl::validEditor(v.editor);
            if (a.arg < settingsctl::TABS) {
                if (editor) return false;
                out = hit(settingsctl::kTabSlot[a.arg], r, A::SettingsControl, a.arg);
                return true;
            }
            if (a.arg < settingsctl::TABS + 4) {
                if (editor) return false;
                const int tab = std::max(0, std::min(settingsctl::TABS - 1, v.tab));
                return settingsctl::cardHit(tab, a.arg - settingsctl::TABS, r, out);
            }
            static const char* const kEdSlot[] = {"setting-minus", "setting-plus", "setting-default", "setting-done"};
            static_assert(settingsctl::TABS + 4 + sizeof kEdSlot / sizeof kEdSlot[0] == v2nav::kNSettingsActs, "one v1 hit per settings:* action");
            if (!editor) return false;
            const int e = a.arg - settingsctl::TABS - 4;
            out = hit(kEdSlot[e], r, A::SettingsControl, 30 + e);
            return true;
        }
        // Stage 6b (plan decision 9, ruling F6): Aspect's taps are v1's (displayctl::hits: slot, action, payload), applied by the
        // device as today. The tabs and the scene tab's cards (displayctl::cardHit, the tab as v1 has it) only while no editor is
        // open (editor >= 0, the touch pad 4 included: a card pressed before the flip emits nothing); minus/plus only in an editor
        // other than the pad; DEFAULT and DONE in any editor (DONE on 6 is 33: the adapter's pending sensitivity path).
        case v2nav::ACT_DISPLAY: {
            const aspr::AspectScene* x = d.sc.aspect;
            if (!x || a.arg >= v2nav::kNDisplayActs) return false;
            const displayctl::State& v = x->control;
            const bool editor = v.editor >= 0;
            if (a.arg < 3) {
                if (editor) return false;
                out = hit(displayctl::kTabSlot[a.arg], r, A::DisplayControl, a.arg);
                return true;
            }
            if (a.arg < 3 + 4) return !editor && displayctl::cardHit(v, x->alertLive, a.arg - 3, r, out);
            static const char* const kEdSlot[] = {"display-minus", "display-plus", "display-reset", "display-done"};
            static_assert(3 + 4 + sizeof kEdSlot / sizeof kEdSlot[0] == v2nav::kNDisplayActs, "one v1 hit per display:* action");
            const int e = a.arg - 3 - 4;
            if (!editor || (e < 2 && v.editor == 4)) return false;
            out = hit(kEdSlot[e], r, A::DisplayControl, 30 + e);
            return true;
        }
        // FLEET SETTINGS: v1's node-tune hit (the adapter opens Attune on its NODES tab by this slot); the runner follows.
        case v2nav::ACT_OPEN_FLEET: out = hit("node-tune", r, A::Nav, (int)uieng::ScreenId::Attune); return true;
        case v2nav::ACT_THEME_PREV: pick_.step(-1); return false;
        case v2nav::ACT_THEME_NEXT: pick_.step(1); return false;
        case v2nav::ACT_THEME_USE: { v2pick::Use u{}; if (pick_.use(u)) { use_ = u; useWanted_ = true; } return false; }
        default: return false;
        }
    }
    // The tapped block's disabled look (block -1, a hold: the first shown block with that on_tap).
    bool disabled(const v2theme::Action& a, int block, const v2data::Ctx& d) const {
        const v2theme::Screen& sc = theme_->screens[screen_];
        for (int i = block >= 0 ? block : 0; i < sc.n; ++i) {
            const v2theme::Block& b = theme_->blocks[sc.first + i];
            if (block < 0 && (b.tap.kind != a.kind || b.tap.arg != a.arg || !v2draw::shownUnder(*theme_, sc.first + i, modeBits_))) continue;
            v2draw::BlockState st{};
            v2draw::stateOf(*theme_, screen_, sc.first + i, withPick(d), st);
            return st.disabled;
        }
        return false;
    }

    // FNV-1a over what the block shows; indicators also draw from raw chrome fields, Scan's parts from the scene.
    static uint32_t sign(const v2draw::BlockState& s, const v2theme::Block& b, const scanr::ChromeState& c, const scanr::ScanScene* sc, uint32_t now) {
        uint32_t h = 2166136261u;
        auto mix = [&h](uint32_t v) { for (int k = 0; k < 4; ++k) { h = (h ^ (v & 0xFF)) * 16777619u; v >>= 8; } };
        for (const char* p = s.text; *p; ++p) mix((uint8_t)*p);
        mix(s.tone); mix(s.pressed); mix(s.selected); mix(s.on); mix(s.frame); mix(s.disabled);
        if (b.type == v2theme::B_VALUE) switch (b.show) {   // indicators also draw from raw chrome fields
            case v2theme::SH_TITLE: mix(c.theme); break;
            case v2theme::SH_BATTERY: mix((uint32_t)c.batt); mix(c.hasCell); mix(c.pmuOk); mix(c.charging); break;
            case v2theme::SH_SD: mix((uint32_t)c.sd); break;
            case v2theme::SH_POI: mix((uint32_t)c.poi); break;
            case v2theme::SH_REC: mix((uint32_t)c.rec); break;
            default: break;
        }
        if (b.type >= v2theme::B_COUNT && b.type <= v2theme::B_SPECTRUM && sc) {
            const bool fx = sc->fx.on;
            mix(fx);
            switch (b.type) {
            case v2theme::B_COUNT: {
                const int k = v2scan::sparkIndex((v2data::Src)b.source);
                mix((uint32_t)(k == 0 ? sc->wifi : k == 1 ? sc->g5 : sc->ble));
                if (fx && k >= 0) { for (int j = 0; j < scanr::kSpark; ++j) mix(sc->fx.spark[k][j]); mix(now / scanr::kFxMs); }
                break;
            }
            case v2theme::B_CHANNEL: for (const char* p = sc->ch ? sc->ch : ""; *p; ++p) mix((uint8_t)*p); break;
            case v2theme::B_BADGE: mix(sc->theme); break;
            case v2theme::B_SPECTRUM:
                mix(sc->theme); mix((uint32_t)sc->nChannels);
                if (sc->channels) for (int j = 0; j < sc->nChannels && j < scanr::kChannels; ++j) mix((uint32_t)sc->channels[j]);
                if (fx) { for (int j = 0; j < scanr::kChannels; ++j) mix(sc->fx.peak[j]); mix(now / scanr::kFxMs); }
                break;
            default: {   // radar: markers placed at its own radius, the clip frame, the sweep's mode and style
                const int fr = (b.r.w - 5) / 2;
                mix(sc->theme); mix(sc->animateSweep); mix(styleOf(sc));
                mix((uint32_t)(uintptr_t)sc->video); if (sc->video) mix((uint32_t)scanr::videoFrame(*sc->video, now));
                if (!sc->animateSweep) mix(0x5A);   // a static radar: its sweep is fixed (motion 0)
                const int nb = pal::showContacts(sc->theme) ? sc->nBlips : 0;
                mix((uint32_t)nb);
                for (int i = 0; i < nb; ++i) {
                    const scanr::FieldBlip& bl = sc->blips[i];
                    const scanr::Marker m = scanr::placeMarker(bl.bearing, bl.dist, bl.band, now - bl.lastSeen, fr);
                    mix(m.shown); if (m.shown) { mix((uint32_t)m.dx); mix((uint32_t)m.dy); mix((uint32_t)m.sizePx); mix((uint32_t)m.band); }
                }
                break;
            }
            }
        }
        return h | 1u;   // never 0: a fresh state (sig 0) always differs
    }

    const v2theme::Theme* theme_ = nullptr;
    const v2theme::Theme* builtin_ = nullptr;
    const v2draw::Assets* assets_ = nullptr;
    int screen_ = 0;
    int lastV1Screen_ = 0;
    int8_t hist_[v2lim::HISTORY] = {};
    int nHist_ = 0;
    bool changed_ = false, lastV1_ = false;
    int lastTheme_ = -1;   // the chrome's palette id at the last present (stage 6b, plan decision 1)
    v2draw::BlockState st_[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
    v2em3::State em3_;                                      // EM3RITUS
    v2em3::Look em3Was_;
    uint32_t em3Tick_ = 0, em3Clk_ = 0;
    bool em3Moved_ = false;
    seal::State seal_{};          // GRIMOIRE: the screen's seal block's state (stepped every present; one seal per screen),
    seal::State sealShown_{};     // the same as of its last repaint (what the block draws), its feed and its last tick
    v2seal::Feed sealFeed_{};
    uint32_t sealTick_ = 0;
    v2draw::Ring ring_ = {false, 0, 0, 0};
    scanpres::StripScheduler sched_;
    uieng::Rect reg_[MAX_REGIONS] = {};
    int nreg_ = 0;
    int benchParts_ = 1;
    uieng::Rect benchRect_{};   // invalidateRect's rect, marked by the next present
    bool regionsOk_ = false, presentPending_ = false;
    uint32_t idleMs_ = 0, lastFullAt_ = 0, lastDowns_ = 0;   // the idle period (setIdlePeriod)
    bool force_ = true, lastDown_ = false;
    bool fresh_ = false, entryShown_ = false;   // entered, not yet presented; the entry frame handed out in full
    // Stage 4: the list press, the screen context, the last presented page of the list.
    v2touch::ListGesture gesture_;
    v2ctx::Context ctx_ = {};
    bool tapPending_ = false;
    int tapRow_ = -1, scrollRows_ = 0, listOff_ = 0, listTotal_ = 0;
    int listRaw_ = 0;            // the device's offset as presented (listOff_: the same, clamped when past the end)
    mshr::PageText meshText_{};  // stage 5: the Mesh page's text of the last present (the runner lives in PSRAM; ~700 B)
    bool meshOk_ = false;        // meshText_ was formatted from a Mesh scene
    detr::DetailText detailText_{};  // stage 6a: the Detail text of the last present (PSRAM, as meshText_; ~2.3 KB)
    bool detailOk_ = false;          // detailText_ was formatted from a Detail scene
    settingsctl::Text settingsText_{};  // stage 6b: the Attune text of the last present (PSRAM, as detailText_)
    bool settingsOk_ = false;           // settingsText_ was formatted from an Attune scene
    aspr::ControlText aspectText_{};    // stage 6b: the Aspect text of the last present (PSRAM, as settingsText_)
    bool aspectOk_ = false;             // aspectText_ was formatted from an Aspect scene
    uint64_t modeBits_ = 1;      // stage 4b: the modes of the last present (v2draw::modeBits; bit 0 M_NONE)
    scanr::AlertScene prevAlert_;   // 2.0 alerts: the alert of the last present (its blocks repaint only what moves once settled)
    bool havePrevAlert_ = false;
    Linger linger_;                 // layer 2: the lingering out (block -1: none)
    alertfx::Play lingerPlay_{};    // its frame at the last present
    uint32_t videoAnchor_ = 0;      // layer 2: the video clock's anchor (now - age when the alert was first seen)
    bool videoAnchored_ = false;
    uieng::Rect lingerEnd_{};       // an out ended outside present (the skip tap): its rect, marked by the next present
    uint8_t modeGen_ = 0;        // stage 4b: mode flips so far (in "v2" hit payloads: a hit from before a flip is refused)
    char tapKey_[20] = "", pressName_[33] = "", tapName_[33] = "";
    uint8_t pressBand_ = 0, tapBand_ = 0;
    uint32_t rowSig_[v2lim::MAX_LIST_ROWS] = {};
    v2pick::Picker pick_;
    v2pick::Use use_ = {};
    bool useWanted_ = false;
};

// Where the device samples Aspect's touch test (plan Decision 8): true when the runner owns the screen (an engine Aspect,
// not the fallback, by the last snapshot's v1Chrome), with its touchpad block's rect or a zero rect when it has none (samples
// nothing); false (the fallback, another screen, no runner) leaves out alone (the caller's l.pad).
inline bool padRectFor(const Runner* r, bool v1Chrome, uieng::Rect& out) {
    if (!r || v1Chrome || !r->engine() || r->theme().wraps(r->screen()) != v2theme::C_ASPECT) return false;
    const v2theme::Rect16 p = r->touchpadRect();
    out = uieng::Rect{p.x, p.y, p.w, p.h};
    return true;
}

// 2.0 alerts (the device's alertBlocks hook): true when an alert is drawn by the runner's alert blocks, not by v1's takeover:
// only when the runner's own screen is the scan-engine screen and holds an alert block. A plain block screen (one left from
// Scan by go:, or a plain start screen) keeps v1Screen() == Scan but cannot hold an alert block, so the fallback (v1's
// takeover, as before 2.0 alerts) shows the alert there (final review Important 1: a theme never hides an alert).
inline bool alertBlocksFor(const Runner* r) {
    if (!r) return false;
    const int sc = r->screen();
    return r->theme().wraps(sc) == v2theme::C_SCAN && v2theme::screenHasAlert(r->theme(), sc);
}

}  // namespace v2run
