// ui/v2/view.h -- HOST AND WASM ONLY: never include this from device/ or compile it into the firmware (as ui/meter.h).
// One screen of a 2.0 theme drawn through the device's runner (ui/v2/loop.h), from a sample scene set: the designer's viewer.
#pragma once
#include "loop.h"
#include "../../sim/v2_samples.h"
#include <memory>
#include <string.h>

namespace v2view {

// Draws screen `screen` of `t` (`builtin`: the fallback theme the runner escapes to) from `s` into fb (480x320 RGB565).
// `assets`: the theme's loaded pictures and fonts (v2assets::Loaded::view), null for none. false: no such screen, or no frame finished (fb untouched).
inline bool draw(const v2theme::Theme& t, const v2theme::Theme& builtin, int screen, const v2sample::Set& s, uint16_t* fb,
                 const v2draw::Assets* assets = nullptr) {
    if (screen < 0 || screen >= t.nScreens || !fb) return false;
    std::unique_ptr<v2run::Runner> r(new v2run::Runner());
    r->begin(&t, &builtin);
    if (assets) r->setAssets(assets);   // as the device does for an SD theme (device/v2dev.cpp); the built-in has none
    r->go(screen);
    const v2data::Ctx d = v2sample::ctx(s, t.wraps(screen));
    struct Feed {
        v2run::Runner* r; v2data::Ctx d; uint32_t now; v2esc::Detector esc; bool done = false;
        bool present(v2run::Runner&) {
            if (done) return false;
            done = true;
            r->present(d, now, false, 0, 0, false, esc, 0);
            return true;
        }
        v2data::Ctx ctx() { return d; }
    } feed{r.get(), d, s.now, {}};
    v2loop::Mirror m;
    v2loop::run(*r, feed, 64, 20, &m);
    if (!m.valid) return false;
    memcpy(fb, m.px.data(), (size_t)v2loop::W * v2loop::H * 2);
    return true;
}

}  // namespace v2view
