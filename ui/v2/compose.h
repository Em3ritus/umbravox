// compose.h -- one strip of a 2.0 screen: the screen's bg, its blocks in file order, then the escape ring.
//
// Every screen is drawn whole from its blocks (stage 6c: the classic block is retired). In the v1-chrome fallback (the
// Scan alert takeover is shown on a Scan screen with no alert block, or a v1 layout pack is active) today's screen is drawn by v1 and over() adds only the
// ring, so an alert is never covered.
#pragma once
#include <stdio.h>
#include <string.h>
#include "draw.h"
#include "nav.h"
#include "lists.h"
#include "context.h"
#include "../codex_render.h"
#include "../files_render.h"
#include "../attune_render.h"   // stage 6b: settingsctl::TABS, the Attune scene's tab (a settings:tab button's selected look)
#include "../aspect_render.h"   // stage 6b: the Aspect scene's tab (a display:tab button's selected look)

namespace v2draw {

// The v1-chrome fallback: a v1 layout pack is active, or an alert shows on a Scan screen with no alert block of its own
// (2.0 alerts, spec loader rule 3). A Scan screen with an alert block draws the alert itself (its scan.alert modes).
inline bool v1ChromeFor(bool alertShown, bool alertBlocks, bool v1Layout) { return (alertShown && !alertBlocks) || v1Layout; }

// tmpl with its first "{}" replaced by value, at most cap-1 chars.
inline void applyTemplate(const char* tmpl, const char* value, char* out, size_t cap) {
    if (!cap) return;
    size_t n = 0;
    bool used = false;
    for (const char* p = tmpl; *p && n + 1 < cap; ++p) {
        if (!used && p[0] == '{' && p[1] == '}') {
            for (const char* v = value; *v && n + 1 < cap; ++v) out[n++] = *v;
            used = true;
            ++p;
            continue;
        }
        out[n++] = *p;
    }
    out[n] = 0;
}

// A value's clip (stage 6a, plan decision 1): longer than clip chars, it becomes its first clip - 3 chars and "..." (v1's fact
// and client lines); clip 0 is none. Applied to the source's value, before the template and before fit.
inline void clipValue(char* v, int clip) {
    if (clip < 4 || strlen(v) <= (size_t)clip) return;
    v[clip - 3] = v[clip - 2] = v[clip - 1] = '.';
    v[clip] = 0;
}

// The present step's state of one block of `screen` (everything but sig, pressed and frame):
// a value's formatted text and tone, on (the source reads on), selected (a button whose on_tap
// opens the current screen; stage 4: a filter:k button when the filter is k), disabled (stage 4: page:prev at the
// top of the screen's shown list, page:next at its end; stage 4b, plan decision 8: never on Omens, which v1 draws the
// same either way; files.delete while nothing deletable is selected).
inline void stateOf(const v2theme::Theme& t, int screen, int block, const v2data::Ctx& d, BlockState& out) {
    const v2theme::Block& b = t.blocks[block];
    out.text[0] = 0;
    out.tone = v2theme::T_NEUTRAL;
    out.on = out.selected = out.disabled = false;
    if (b.type == v2theme::B_VALUE) {
        char v[128];   // the longest source (Detail's auth line, 119 chars) whole, so the clip sees its real length
        v2theme::Tone tone = v2theme::T_NEUTRAL;
        v2data::read((v2data::Src)b.source, d, v, sizeof v, tone);
        clipValue(v, b.value.clip);
        applyTemplate(t.str(b.str), v, out.text, sizeof out.text);
        out.tone = tone;
        out.on = tone == v2theme::T_ON;
    }
    if (b.type != v2theme::B_BUTTON) return;
    out.selected = v2nav::target(t, screen, b.tap) == screen;
    if (b.tap.kind == v2nav::ACT_FILTER) {   // the live scene's filter, else the screen context's
        const int f = d.sc.codex ? d.sc.codex->filter : d.ctx ? d.ctx->filter : -1;
        out.selected = f == b.tap.arg;
    }
    if (b.tap.kind == v2nav::ACT_SETTINGS && b.tap.arg < settingsctl::TABS)   // stage 6b: the scene's tab, clamped as v1
        out.selected = d.sc.attune && std::max(0, std::min(settingsctl::TABS - 1, d.sc.attune->control.view.tab)) == b.tap.arg;
    if (b.tap.kind == v2nav::ACT_DISPLAY && b.tap.arg < 3)   // stage 6b: the scene's tab as v1 lights it (i == tab, unclamped)
        out.selected = d.sc.aspect && d.sc.aspect->control.tab == b.tap.arg;
    if (b.tap.kind == v2nav::ACT_FILES_DELETE) out.disabled = !(d.sc.files && d.sc.files->deletable);
    if (b.tap.kind == v2nav::ACT_PAGE && t.wraps(screen) != v2theme::C_OMENS) {
        const v2theme::Screen& sc = t.screens[screen];
        const uint64_t modes = modeBits(d);
        for (int i = 0; i < sc.n; ++i) {
            const v2theme::Block& l = t.blocks[sc.first + i];
            if (l.type != v2theme::B_LIST || !shownUnder(t, sc.first + i, modes)) continue;   // a list hidden by its mode pages nothing
            int off = 0, shown = 0, total = 0;
            v2list::page((v2data::Src)l.source, d, off, shown, total);
            out.disabled = b.tap.arg == 0 ? off <= 0 : off + shown >= total;
        }
    }
}

// A screen (an engine screen or a plain block screen), composed whole: the strip (its columns only) filled with the
// screen's bg, every block that meets the strip in file order, then the ring. The caller does not compose any v1 screen under it.
// linger (2.0 alerts, layer 2): a finished video alert block's out, drawn over the blocks inside its rect only, before the
// ring (the way out stays on top); null for none (the runner's lingering out, Runner::lingerPlay).
inline void compose(scanr::S& s, const v2theme::Theme& t, int screen, const BlockState* st, const v2data::Ctx& d,
                    const Assets& a, const Ring& ring, const alertfx::Play* linger = nullptr) {
    scanr::resetText();
    const v2theme::Screen& sc = t.screens[screen];
    const uint64_t modes = modeBits(d);   // once per strip, not per block
    // 2.0 alerts: a shown alert block fills its whole rect (drawAlertTakeover's opaque fill first), so in a strip or
    // region it covers, the bg and every block before it are never seen: start at the last such block (the built-in's
    // HIGH alert does not pay for the bars under it).
    int from = -1;
    if (d.sc.scan)
        for (int i = sc.n - 1; i >= 0 && from < 0; --i) {
            const v2theme::Block& b = t.blocks[sc.first + i];
            if (b.type == v2theme::B_ALERT && b.rite != scanr::RITE_SIGIL && b.r.x <= s.lo && b.r.x + b.r.w >= s.hi && b.r.y <= s.y0 && b.r.y + b.r.h >= s.y0 + s.h &&
                shownUnder(t, sc.first + i, modes)) from = i;
        }
    if (from < 0) scanr::box(s, s.lo, s.y0, s.hi - s.lo, s.h, colour(sc.bg, pal::VOID));
    for (int i = from < 0 ? 0 : from; i < sc.n; ++i) {
        const int bi = sc.first + i;
        const v2theme::Rect16& r = t.blocks[bi].r;
        if (r.y >= s.y0 + s.h || r.y + r.h <= s.y0 || r.x >= s.hi || r.x + r.w <= s.lo) continue;
        drawBlock(s, t, bi, st[i], d, a, modes);
    }
    if (linger) {
        const uieng::Rect& r = linger->area;
        scanr::S c = clipTo(s, v2theme::Rect16{(int16_t)r.x, (int16_t)r.y, (int16_t)r.w, (int16_t)r.h});
        if (c.h > 0 && c.hi > c.lo) alertfx::draw(c, *linger);
    }
    for (int i = 0; i < sc.n; ++i) if (st[i].em3) { v2em3::drawMenu(s, *st[i].em3); break; }   // EM3RITUS: the halo menu, over everything
    drawRing(s, ring);
}

// After today's whole screen in the v1-chrome fallback: only the ring. Otherwise compose() (the v1-pending path, a
// palette change while the runner owns the screen, goes through here; sim/test_v2_pixels over_equals_compose).
inline void over(scanr::S& s, const v2theme::Theme& t, int screen, const BlockState* st, const v2data::Ctx& c,
                 const Assets& a, const Ring& ring, bool v1Chrome, const alertfx::Play* linger = nullptr) {
    if (v1Chrome) drawRing(s, ring); else compose(s, t, screen, st, c, a, ring, linger);
}

}  // namespace v2draw
