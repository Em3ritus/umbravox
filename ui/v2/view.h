// ui/v2/view.h -- HOST AND WASM ONLY: never include this from device/ or compile it into the firmware (as ui/meter.h).
// One screen of a 2.0 theme drawn through the device's runner (ui/v2/loop.h), from a sample scene set: the designer's viewer.
#pragma once
#include "loop.h"
#include "../../sim/v2_samples.h"
#include "../../sim/v2_mode_samples.h"
#include <memory>
#include <string.h>

namespace v2view {

namespace detail {
// One present of a timeline: the scene and the clock it is presented at.
struct Step { const v2sample::Set* s; uint32_t now; };
// Screen `screen` presented once per step, in order, through the board's loop (v2loop: each frame's regions into a mirror),
// into fb. The last step's scene decides the v1-chrome fallback's v1 draw.
inline bool run(const v2theme::Theme& t, const v2theme::Theme& builtin, int screen, const Step* steps, int n, uint16_t* fb,
                const v2draw::Assets* assets) {
    if (screen < 0 || screen >= t.nScreens || !fb || n < 1) return false;
    std::unique_ptr<v2run::Runner> r(new v2run::Runner());
    r->begin(&t, &builtin);
    if (assets) r->setAssets(assets);   // as the device does for an SD theme (device/v2dev.cpp); the built-in has none
    r->go(screen);
    r->settleEm3(v2sample::ctx(*steps[0].s, t.wraps(screen)), steps[0].now);   // EM3RITUS: a still picture is past the start-up
    // engineadapter's snapshot: an alert on Scan with no alert block of the screen's own is today's takeover (the v1-chrome
    // fallback: v1 draws the whole Scan, the runner only its ring over it).
    struct Feed {
        v2run::Runner* r; const v2theme::Theme* t; int screen; const Step* st; int n; int i; v2data::Ctx d; bool v1; v2esc::Detector esc;
        bool present(v2run::Runner&) {
            if (i >= n) return false;
            const Step& x = st[i++];
            d = v2sample::ctx(*x.s, t->wraps(screen));
            v1 = v2draw::v1ChromeFor(t->wraps(screen) == v2theme::C_SCAN && x.s->scan.alert.active, v2run::alertBlocksFor(r), false);
            r->present(d, x.now, false, 0, 0, v1, esc, 0);
            return true;
        }
        v2data::Ctx ctx() { return d; }
    } feed{r.get(), &t, screen, steps, n, 0, {}, false, {}};
    v2loop::Mirror m;
    v2loop::run(*r, feed, 64 * n, 20, &m);
    if (!m.valid) return false;
    if (feed.v1) {
        for (int y = 0; y < v2loop::H; y += 16) {
            scanr::S st(m.px.data() + (size_t)y * v2loop::W, v2loop::W, y, 16);
            scanr::composeStrip(st, v2loop::W, v2loop::H, steps[n - 1].s->scan);
            r->over(st, feed.d, true);
        }
    }
    memcpy(fb, m.px.data(), (size_t)v2loop::W * v2loop::H * 2);
    return true;
}
}  // namespace detail

// Draws screen `screen` of `t` (`builtin`: the fallback theme the runner escapes to) from `s` into fb (480x320 RGB565).
// `assets`: the theme's loaded pictures and fonts (v2assets::Loaded::view), null for none. false: no such screen, or no frame finished (fb untouched).
inline bool draw(const v2theme::Theme& t, const v2theme::Theme& builtin, int screen, const v2sample::Set& s, uint16_t* fb,
                 const v2draw::Assets* assets = nullptr) {
    const detail::Step one{&s, s.now};
    return detail::run(t, builtin, screen, &one, 1, fb, assets);
}

// The static preview's Fire alert (2.0 alerts, layer 2; the designer's #firealert): screen `screen` with the sample scene's alert
// at `level` (0 LOW, 1 MED, 2 HIGH) on the runner's own timeline, at alert age `ms` (from its first frame, the clock s.now + ms).
// outAt < 0: never dismissed (the in, then the hold). outAt >= 0: dismissed at age outAt, so for ms > outAt the alert is gone
// and its out lingers (Runner's startLinger, from the in's progress at outAt), then the screen without it. Stateless: one
// present at the age (or three: the last shown frame at outAt, the dismiss at outAt as the board's tap, then ms), which the
// host test holds equal to a runner presented every 40 ms. false: a bad level or screen, or no frame.
inline bool drawAlert(const v2theme::Theme& t, const v2theme::Theme& builtin, int screen, const v2sample::Set& s, int level, uint32_t ms,
                      int32_t outAt, uint16_t* fb, const v2draw::Assets* assets = nullptr) {
    if (level < 0 || level > 2) return false;
    std::unique_ptr<v2sample::Set> on(new v2sample::Set(s)), off(new v2sample::Set(s));
    v2sample::withMode(*on, level == 0 ? v2data::M_SCAN_ALERT_LOW : level == 1 ? v2data::M_SCAN_ALERT_MED : v2data::M_SCAN_ALERT_HIGH);
    off->scan.alert.active = false;
    auto age = [](uint32_t a) { return (uint16_t)(a > 0xFFFF ? 0xFFFF : a); };   // the device saturates the age (scanr::AlertScene)
    const uint32_t t0 = s.now;
    if (outAt < 0 || ms <= (uint32_t)outAt) {
        on->scan.alert.age = age(ms);
        const detail::Step one{on.get(), t0 + ms};
        return detail::run(t, builtin, screen, &one, 1, fb, assets);
    }
    std::unique_ptr<v2sample::Set> last(new v2sample::Set(*on));
    last->scan.alert.age = age((uint32_t)outAt);
    off->scan.alert.age = age((uint32_t)outAt);
    const detail::Step steps[3] = {{last.get(), t0 + (uint32_t)outAt}, {off.get(), t0 + (uint32_t)outAt}, {off.get(), t0 + ms}};
    return detail::run(t, builtin, screen, steps, 3, fb, assets);
}

}  // namespace v2view
