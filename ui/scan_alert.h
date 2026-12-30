// Alert takeover for the wide engine panel. Included by scan_render.h (inside a re-opened namespace scanr), so it
// can use that file's strip primitives. Integer maths only (the C5 has no FPU).
//
// LOW/MED confidence take the hero area, HIGH takes the whole screen with a longer, louder version of the same rite.
// The rite follows the theme exactly as on the CYD: CVLT summons, the muffin plays its chosen style, packs name theirs,
// everything else traces the ward. Colour is the confidence. The threat name resolves out of runes, then the detail arrives.
#pragma once
#include "contrast.h"
#include "v2/theme.h"   // v2theme::AlertLine, AW_* (2.0 alerts, layer 2: placed words)

namespace scanr {

enum Rite : uint8_t { RITE_SUPERNOVA = 0, RITE_VORTEX, RITE_COMET, RITE_LOCKON, RITE_WARD, RITE_SUMMON,
                      RITE_SEANCE,     // seance: a 2.0 alert block's only (ui/v2/seance.h draws it, not drawAlertTakeover)
                      RITE_SIGIL };    // sigil: likewise (ui/v2/em3.h)
inline Rite riteFor(uint8_t theme, uint8_t style) {
    if (theme == pal::TH_BAPH0MAU5) return RITE_SUMMON;
    if (theme == pal::TH_COSMICMUFFIN) return style == ui::AL_VORTEX ? RITE_VORTEX : style == ui::AL_COMET ? RITE_COMET : style == ui::AL_LOCKON ? RITE_LOCKON : RITE_SUPERNOVA;
    if (theme >= pal::TH_SLICK) {
        switch (pal::packRite(theme)) {
            case themepack::RITE_SUPERNOVA: return RITE_SUPERNOVA; case themepack::RITE_VORTEX: return RITE_VORTEX;
            case themepack::RITE_COMET: return RITE_COMET;         case themepack::RITE_LOCKON: return RITE_LOCKON;
            default: break;
        }
    }
    return RITE_WARD;
}

// Clip rectangle (the takeover) inside the strip's row/column window.
struct Rc { S& s; int X, Y, W, H; };
inline void apx(Rc& r, int x, int y, uint16_t col, int lum = 255) {
    if (x < r.X || x >= r.X + r.W || y < r.Y || y >= r.Y + r.H || x < r.s.lo || x >= r.s.hi || y < r.s.y0 || y >= r.s.y0 + r.s.h) return;
    uint16_t& d = r.s.px[(y - r.s.y0) * r.s.stride + (x - r.s.lo)];
    d = lum >= 255 ? col : ui::Canvas::mix(d, col, lum, 255);
}
inline void afill(Rc& r, int x, int y, int w, int h, uint16_t col, int lum = 255) {
    const int x0 = std::max({x, r.X, r.s.lo}), x1 = std::min({x + w, r.X + r.W, r.s.hi});
    const int y0 = std::max({y, r.Y, r.s.y0}), y1 = std::min({y + h, r.Y + r.H, r.s.y0 + r.s.h});
    for (int yy = y0; yy < y1; yy++) {
        uint16_t* row = r.s.px + (yy - r.s.y0) * r.s.stride - r.s.lo;
        if (lum >= 255) for (int xx = x0; xx < x1; xx++) row[xx] = col;
        else for (int xx = x0; xx < x1; xx++) {   // a run of one colour is blended once
            const uint16_t under = row[xx], over = ui::Canvas::mix(under, col, lum, 255);
            row[xx] = over;
            while (xx + 1 < x1 && row[xx + 1] == under) row[++xx] = over;
        }
    }
}
inline void adot(Rc& r, int x, int y, int th, uint16_t col, int lum = 255) {
    afill(r, x, y, th, th, col, lum);
}
inline void aline(Rc& r, int x0, int y0, int x1, int y1, uint16_t col, int lum, int th) {
    const int wx0 = std::max(r.X, r.s.lo) - th, wx1 = std::min(r.X + r.W, r.s.hi), wy0 = std::max(r.Y, r.s.y0) - th, wy1 = std::min(r.Y + r.H, r.s.y0 + r.s.h);
    if ((x0 < wx0 && x1 < wx0) || (x0 >= wx1 && x1 >= wx1) || (y0 < wy0 && y1 < wy0) || (y0 >= wy1 && y1 >= wy1)) return;   // segment wholly outside this strip/window
    const int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    if (lum >= 255) {   // opaque: after the first dot only its leading column and row are new, and the clip is taken once
        const int cx0 = wx0 + th, cy0 = wy0 + th;
        afill(r, x0, y0, th, th, col);
        while (x0 != x1 || y0 != y1) {
            const int e2 = 2 * err; bool mx = false, my = false;
            if (e2 >= dy) { err += dy; x0 += sx; mx = true; }
            if (e2 <= dx) { err += dx; y0 += sy; my = true; }
            if (y0 >= wy1 ? sy > 0 : y0 + th <= cy0 && sy < 0) return;   // past the strip, going away
            if (x0 + th <= cx0 || x0 >= wx1 || y0 + th <= cy0 || y0 >= wy1) continue;
            if (mx) {
                const int x = sx > 0 ? x0 + th - 1 : x0;
                if (x >= cx0 && x < wx1) for (int y = std::max(y0, cy0), e = std::min(y0 + th, wy1); y < e; y++) r.s.px[(y - r.s.y0) * r.s.stride + (x - r.s.lo)] = col;
            }
            if (my) {
                const int y = sy > 0 ? y0 + th - 1 : y0;
                if (y >= cy0 && y < wy1) for (int x = std::max(x0, cx0), e = std::min(x0 + th, wx1); x < e; x++) r.s.px[(y - r.s.y0) * r.s.stride + (x - r.s.lo)] = col;
            }
        }
        return;
    }
    for (;;) {
        adot(r, x0, y0, th, col, lum);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
// floor(sqrt(v)) stepped from the row before's (v moves little from row to row); v < 0 gives -1.
inline int stepRoot(int v, int from) {
    if (v < 0) return -1;
    if (from < 0) return isqrt(v);
    while (from * from > v) from--;
    while ((from + 1) * (from + 1) <= v) from++;
    return from;
}
// A ring, row by row: each row of the strip draws the one or two runs where the circle's band crosses it, so a strip
// only pays for its own rows (no walk round the whole circle per strip).
inline void aring(Rc& r, int cx, int cy, int rad, uint16_t col, int lum, int th = 1) {
    if (rad < 1) return;
    const int ya = std::max({cy - rad, r.Y, r.s.y0}), yb = std::min({cy + rad, r.Y + r.H - 1, r.s.y0 + r.s.h - 1});
    if (cx + rad < std::max(r.X, r.s.lo) || cx - rad >= std::min(r.X + r.W, r.s.hi)) return;
    const int in = std::max(0, rad - th);
    for (int y = ya, outer = -1, inner = -1; y <= yb; y++) {
        const int dy = y - cy;
        outer = stepRoot(rad * rad - dy * dy, outer); inner = stepRoot(in * in - dy * dy, inner);
        if (inner < 0) afill(r, cx - outer, y, 2 * outer + 1, 1, col, lum);
        else { afill(r, cx - outer, y, outer - inner, 1, col, lum); afill(r, cx + inner + 1, y, outer - inner, 1, col, lum); }
    }
}
inline void adisc(Rc& r, int cx, int cy, int rad, uint16_t col, int lum = 255) {
    if (cx + rad < std::max(r.X, r.s.lo) || cx - rad >= std::min(r.X + r.W, r.s.hi)) return;
    const int yb = std::min(cy + rad, r.s.y0 + r.s.h - 1);
    for (int y = std::max(cy - rad, r.s.y0), hw = -1; y <= yb; y++) { hw = stepRoot(rad * rad - (y - cy) * (y - cy), hw); afill(r, cx - hw, y, 2 * hw + 1, 1, col, lum); }
}
inline void aframe(Rc& r, int th, uint16_t col, int lum = 255) {
    afill(r, r.X, r.Y, r.W, th, col, lum); afill(r, r.X, r.Y + r.H - th, r.W, th, col, lum);
    afill(r, r.X, r.Y + th, th, r.H - 2 * th, col, lum); afill(r, r.X + r.W - th, r.Y + th, th, r.H - 2 * th, col, lum);
}
inline uint32_t anoise(uint32_t a, uint32_t b) { uint32_t h = a * 374761393u + b * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }
// A rune from the ring's alphabet, centred, `sc` pixels per cell.
inline void arune(Rc& r, int k, int cx, int cy, int sc, uint16_t col, int lum = 255) {
    const uint8_t* g = ui::runeBits(k);
    for (int j = 0; j < ui::RUNE_S; j++) for (int i = 0; i < ui::RUNE_S; i++)
        if ((g[j] >> (ui::RUNE_S - 1 - i)) & 1) afill(r, cx - ui::RUNE_S * sc / 2 + i * sc, cy - ui::RUNE_S * sc / 2 + j * sc, sc, sc, col, lum);
}
// The border's perimeter walked from top-centre (clockwise for +d), as the CYD ward traces it.
inline int perimLen(int w, int h) { return (w - w / 2 - 1) + (h - 1) + (w - 1) + (h - 1) + w / 2; }
inline void perimPt(int x, int y, int w, int h, int d, int& px, int& py) {
    const int half = w / 2, segA = w - half - 1, segB = h - 1, segC = w - 1, segD = h - 1, total = segA + segB + segC + segD + half;
    d = ((d % total) + total) % total;
    if (d < segA) { px = x + half + d; py = y; return; } d -= segA;
    if (d < segB) { px = x + w - 1; py = y + d; return; } d -= segB;
    if (d < segC) { px = x + w - 1 - d; py = y + h - 1; return; } d -= segC;
    if (d < segD) { px = x; py = y + h - 1 - d; return; } d -= segD;
    px = x + d; py = y;
}
inline void starPts(int cx, int cy, int rad, int* px, int* py) { for (int k = 0; k < 5; k++) polarPt(cx, cy, rad, 512 + k * 1024 / 5, px[k], py[k]); }   // point down
inline void pentagram(Rc& r, int cx, int cy, int rad, uint16_t col, int lum, int th, int* qx = nullptr, int* qy = nullptr) {
    int px[5], py[5]; starPts(cx, cy, rad, px, py);
    for (int k = 0; k < 5; k++) aline(r, px[k], py[k], px[(k + 2) % 5], py[(k + 2) % 5], col, lum, th);
    if (qx) for (int k = 0; k < 5; k++) { qx[k] = px[k]; qy[k] = py[k]; }
}
// The pentagram drawn stroke by stroke; p = 0..1000. Hands back the pen tip.
inline void pentagramTrace(Rc& r, int cx, int cy, int rad, uint16_t col, int p, int th, int& tx, int& ty) {
    int px[5], py[5]; starPts(cx, cy, rad, px, py);
    const int seg = p >= 1000 ? 4 : p * 5 / 1000, fr = p >= 1000 ? 1000 : p * 5 % 1000;
    tx = px[0]; ty = py[0];
    for (int k = 0; k <= seg; k++) {
        const int a = k, b = (k + 2) % 5; const int ex = px[a] + (px[b] - px[a]) * (k == seg ? fr : 1000) / 1000, ey = py[a] + (py[b] - py[a]) * (k == seg ? fr : 1000) / 1000;
        aline(r, px[a], py[a], ex, ey, col, 255, th); tx = ex; ty = ey;
    }
}

struct Beat { bool hi; int flare, trace, charMs; };
inline Beat beatFor(bool hi) { return hi ? Beat{true, 200, 700, 80} : Beat{false, 90, 300, 55}; }

// Where alertText puts the words in a rect of height H at Y, given the name's and the detail lines' line heights: the
// name's top (ny), the eye's centre and scale, the first detail line's top (y1) and the step between detail lines. One
// source for the drawing and the alert block's floor (alertWordsMin). The name's scale is at most alertNameScaleMax and
// leaves alertNameMargin px of the width free; each detail line leaves kAlertDetailMargin.
struct AlertWords { int ny, eyeY, eyeSc, y1, step; };
inline int alertEyeScale(bool hi) { return hi ? 4 : 2; }
inline AlertWords alertWords(int Y, int H, int nameLH, int detailLH, bool hi) {
    const int ny = Y + (hi ? H * 13 / 100 : H * 17 / 100);     // HIGH: the name rides the top, the details ride the bottom, the rite owns the middle
    const int step = detailLH + 5;
    return {ny, ny - (hi ? 18 : 12), alertEyeScale(hi), hi ? Y + H - 14 - detailLH - 2 * step : ny + nameLH + 8, step};
}
inline int alertNameMargin(bool hi) { return hi ? 40 : 24; }
inline int alertNameScaleMax(bool hi) { return hi ? 6 : 3; }
constexpr int kAlertDetailMargin = 16;
inline const char* alertConfWord(uint8_t conf) { return conf == ui::CONF_HIGH ? "HIGH" : conf == ui::CONF_MED ? "MED" : "LOW"; }

// Threat name resolving out of runes, then the supporting detail, shared by every rite. outline (2.0 alerts, layer 2: a
// video block's words, spec "Readability"): every piece is first drawn in VOID at the eight 1-px offsets, all of them before
// any ink, so the words read over a picture; without it the pixels are layer 1's exactly.
inline void alertText(Rc& r, const AlertScene& a, uint16_t edge, int age, const Beat& b, bool outline = false) {
    const int cx = r.X + r.W / 2;
    const int ns = fitScale(a.label, r.W - alertNameMargin(b.hi), alertNameScaleMax(b.hi));
    const int ds = activeFont() ? 1 : 2;   // a card font draws the details at its own size
    const AlertWords w = alertWords(r.Y, r.H, scanr::lineH(ns), scanr::lineH(ds), b.hi);
    const int ny = w.ny;
    {   // this strip meets neither the eye and the name nor the detail lines (8 px spare covers the outline and the runes)
        const int s0 = r.s.y0 - 8, s1 = r.s.y0 + r.s.h + 8;
        const int eyeTop = w.eyeY - ui::RUNE_S * w.eyeSc;
        if ((s1 <= std::min(eyeTop, ny) || s0 >= std::max(ny + scanr::lineH(ns), w.eyeY + ui::RUNE_S * w.eyeSc)) &&
            (s1 <= w.y1 || s0 >= w.y1 + 2 * w.step + scanr::lineH(ds))) return;
    }
    int n = 0; while (a.label[n]) n++;
    const int startX = cx - scanr::textW(a.label, ns) / 2, settle = b.trace;
    const int tail = settle + n * b.charMs, step = w.step, y1 = w.y1;
    // The detail lines fit the card at no more than ds (a card's scale sizes the label only), so they keep `step` apart
    // and stay inside the card on the narrow CYD hero too.
    auto fit = [&](const char* t) { return std::min(ds, fitScale(t, r.W - kAlertDetailMargin, ds)); };
    const char* confW = alertConfWord(a.conf);
    auto words = [&](int dx, int dy, bool dark) {
        const uint16_t K = pal::VOID;
        arune(r, 0, cx + dx, w.eyeY + dy, w.eyeSc, dark ? K : edge);                      // the eye
        int gx = startX + dx;
        for (int i = 0; i < n; gx += scanr::charAdv(a.label[i], ns), i++) {
            const int lockAt = settle + i * b.charMs;
            if (age >= lockAt) { const char ch[2] = { a.label[i], 0 }; if (ny + dy + scanr::lineH(ns) > r.s.y0 && ny + dy < r.s.y0 + r.s.h) txt(r.s, gx, ny + dy, ch, ns, dark ? K : pal::BRIGHT); }
            else arune(r, int(anoise(uint32_t(age / 70), uint32_t(i)) % 16), gx + scanr::glyphW(a.label[i], ns) / 2, ny + dy + scanr::lineH(ns) / 2, std::max(1, ns / 2), dark ? K : edge);
        }
        if (age > tail)       centered(r.s, cx + dx, y1 + dy, a.why, fit(a.why), dark ? K : pal::DIM);
        if (age > tail + 80 && a.name[0]) centered(r.s, cx + dx, y1 + dy + step, a.name, fit(a.name), dark ? K : pal::TEXT);
        if (age > tail + 160) centered(r.s, cx + dx, y1 + dy + 2 * step, confW, fit(confW), dark ? K : edge);
    };
    if (outline)
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) if (dx || dy) words(dx, dy, true);
    words(0, 0, false);
}

// The whole-screen alarm of a HIGH alert: a pulsing border and corner brackets round the rect (layer 1's, and a video block's).
inline void alertAlarm(Rc& r, uint16_t edge, int age) {
    aframe(r, 4, edge, 150 + 105 * isin(age * 3) / 1024);
    const int L = 34;
    for (int c = 0; c < 4; c++) { const int x = c & 1 ? r.X + r.W - 10 : r.X + 10, y = c & 2 ? r.Y + r.H - 10 : r.Y + 10, sx = c & 1 ? -1 : 1, sy = c & 2 ? -1 : 1;
        aline(r, x, y, x + sx * L, y, pal::BRIGHT, 255, 2); aline(r, x, y, x, y + sy * L, pal::BRIGHT, 255, 2); }
}

// Text in a given font (2.0 alerts, layer 2: a placed line's; null = the built-in 5x7), not the active one.
inline int fontLineH(const fontpack::Font* f, int sc) { return (f ? f->h : Font::H) * sc; }
inline int fontTextW(const fontpack::Font* f, const char* t, int sc) { return f ? fontpack::width(*f, t, sc) : Font::width(t, sc); }
inline int fontAdv(const fontpack::Font* f, char c, int sc) { return (f ? fontpack::advance(*f, c) : Font::ADV) * sc; }
inline int fontGlyphW(const fontpack::Font* f, char c, int sc) {
    if (!f) return Font::W * sc;
    const int a = fontpack::advance(*f, c);
    return (a > 1 ? a - 1 : a) * sc;
}

// The widest each alert line's text can be at scale sc in font f (null: the 5x7), the one source for alertWordsMin (layer 1's
// floor) and alertLineMin (a placed line's): the eye is the rune; the name the longest ui::threatName; why and the device
// name as long as the scene holds them, in the font's widest glyph; the confidence the widest of HIGH, MED and LOW.
inline int alertLineTextW(int line, const fontpack::Font* f, int sc) {
    switch (line) {
    case v2theme::AW_EYE: return ui::RUNE_S * sc;
    case v2theme::AW_NAME: {
        int w = 0;
        for (int t = ui::TH_NONE + 1; t < ui::TH_COUNT; ++t) w = std::max(w, fontTextW(f, ui::threatName((uint8_t)t), sc));
        return w;
    }
    case v2theme::AW_WHY: case v2theme::AW_DEVICE: {
        char wide = 'W';   // the 5x7 is fixed width
        if (f) for (int c = 33; c < 127; ++c) if (fontpack::advance(*f, (char)c) > fontpack::advance(*f, wide)) wide = (char)c;
        char t[sizeof(AlertScene::name) > sizeof(AlertScene::why) ? sizeof(AlertScene::name) : sizeof(AlertScene::why)];
        const size_t n = (line == v2theme::AW_WHY ? sizeof(AlertScene::why) : sizeof(AlertScene::name)) - 1;
        memset(t, wide, n); t[n] = 0;
        return fontTextW(f, t, sc);
    }
    default: return std::max({fontTextW(f, alertConfWord(ui::CONF_HIGH), sc), fontTextW(f, alertConfWord(ui::CONF_MED), sc),
                              fontTextW(f, alertConfWord(ui::CONF_LOW), sc)});
    }
}
// The scale each line is measured at for its floor: the details' fit() floor (1) for why and the device, 2 for the rest.
inline int alertLineScaleMin(int line) { return line == v2theme::AW_WHY || line == v2theme::AW_DEVICE ? 1 : 2; }

// The smallest rect the words fit in with the built-in 5x7, in the LOW/MED layout or (hi) the HIGH one
// (v2theme::alertMinSize: the v2 alert block's floor; ruling R3 picks hi for a block that can show at HIGH): the eye, the
// longest threat name at scale 2, and the three detail lines at the scale fit() keeps them at when the text is long (1 for
// the longest why and device name the scene can hold, 2 for the confidence word; alertLineTextW). Height: the eye's top
// inside, the name (at its largest scale: the most room it can take) above the first detail line, the last one's bottom inside.
inline void alertWordsMin(int& w, int& h, bool hi) {
    using namespace v2theme;
    w = std::max({alertLineTextW(AW_NAME, nullptr, alertLineScaleMin(AW_NAME)) + alertNameMargin(hi),
                  alertLineTextW(AW_WHY, nullptr, alertLineScaleMin(AW_WHY)) + kAlertDetailMargin,
                  alertLineTextW(AW_DEVICE, nullptr, alertLineScaleMin(AW_DEVICE)) + kAlertDetailMargin,
                  alertLineTextW(AW_CONF, nullptr, alertLineScaleMin(AW_CONF)) + kAlertDetailMargin});
    const int nameLH = Font::H * alertNameScaleMax(hi), detailLH = Font::H * 2;
    for (h = 1; h < 1000; ++h) {   // (bounded: a formula change that never fits shows as an absurd floor, not a hang)
        const AlertWords k = alertWords(0, h, nameLH, detailLH, hi);
        if (k.eyeY - ui::RUNE_S * k.eyeSc / 2 >= 0 && k.ny + nameLH <= k.y1 && k.y1 + 2 * k.step + detailLH <= h) return;
    }
}

// 2.0 alerts, layer 2 (spec "The alert block's new keys": words; "Readability"): the smallest rect placed line `line`
// (v2theme::AW_*) takes in font f (null: the 5x7; the eye is a rune, any font): its longest text at alertLineScaleMin, and
// 1 px of outline on each side.
inline void alertLineMin(int line, const fontpack::Font* f, int& w, int& h) {
    if (line == v2theme::AW_EYE) f = nullptr;
    const int sc = alertLineScaleMin(line);
    w = alertLineTextW(line, f, sc) + 2;
    h = (line == v2theme::AW_EYE ? ui::RUNE_S * sc : fontLineH(f, sc)) + 2;
}

// Text in font f at scale sc, through the Rc's clip (a placed line's rect), only the rows inside this strip.
inline void atext(Rc& r, const fontpack::Font* f, int x, int y, const char* t, int sc, uint16_t col) {
    const int gh = f ? f->h : Font::H;
    const int ya = std::max(r.Y, r.s.y0), yb = std::min(r.Y + r.H, r.s.y0 + r.s.h);
    if (y >= yb || y + gh * sc <= ya) return;
    const int r0 = std::max(0, (ya - y) / sc), r1 = std::min(gh, (yb - y + sc - 1) / sc);
    for (int i = 0; t[i]; x += fontAdv(f, t[i], sc), i++) {
        if (f) {
            const int adv = fontpack::advance(*f, t[i]);
            for (int ry = r0; ry < r1; ry++) for (int px = 0; px < adv; px++) if (fontpack::pixel(*f, t[i], px, ry)) afill(r, x + px * sc, y + ry * sc, sc, sc, col);
        } else {
            for (int ry = r0; ry < r1; ry++) { const uint8_t bits = Font::row(t[i], ry);
                for (int px = 0; px < Font::W; px++) if (bits & (0x10 >> px)) afill(r, x + px * sc, y + ry * sc, sc, sc, col); }
        }
    }
}

// The words in the theme's placed rects (lines: v2theme::AlertLine[AW_N]; fonts: Theme::fonts' loaded fonts, a line's font
// 0xFF or a null entry is the 5x7). Each line centred in its rect at the largest scale that leaves its 1 px outline inside
// (the name up to alertNameScaleMax, the eye up to alertEyeScale, the details up to 2), clipped to the rect, and timed as
// alertText (the name resolves out of runes, then why, the device and the confidence). Always outlined: every piece is first
// drawn in VOID at the eight 1-px offsets; a plate is a VOID box over the line's rect under it. Text and colours are layer 1's.
template <class S>
void alertTextPlaced(S& s, const AlertScene& a, uint16_t edge, int age, const Beat& b, const v2theme::AlertLine* lines, const fontpack::Font* const* fonts) {
    using namespace v2theme;
    int n = 0; while (a.label[n]) n++;
    const int settle = b.trace, tail = settle + n * b.charMs;
    const char* const text[AW_N] = {"", a.label, a.why, a.name, alertConfWord(a.conf)};
    const bool shown[AW_N] = {true, true, age > tail, age > tail + 80 && a.name[0] != 0, age > tail + 160};
    const int cap[AW_N] = {alertEyeScale(b.hi), alertNameScaleMax(b.hi), 2, 2, 2};
    const uint16_t ink[AW_N] = {edge, pal::BRIGHT, pal::DIM, pal::TEXT, edge};
    for (int i = 0; i < AW_N; ++i) {
        const AlertLine& L = lines[i];
        if (L.r.y >= s.y0 + s.h || L.r.y + L.r.h <= s.y0 || L.r.x >= s.hi || L.r.x + L.r.w <= s.lo) continue;   // not in this strip
        Rc r{s, L.r.x, L.r.y, L.r.w, L.r.h};
        if (L.plate) afill(r, r.X, r.Y, r.W, r.H, pal::VOID);
        if (!shown[i]) continue;
        const fontpack::Font* f = i != AW_EYE && L.font != 0xFF && fonts ? fonts[L.font] : nullptr;
        auto tw = [&](int k) { return i == AW_EYE ? ui::RUNE_S * k : fontTextW(f, text[i], k); };
        auto th = [&](int k) { return i == AW_EYE ? ui::RUNE_S * k : fontLineH(f, k); };
        int sc = cap[i];
        while (sc > 1 && (tw(sc) + 2 > r.W || th(sc) + 2 > r.H)) --sc;
        const int x0 = r.X + (r.W - tw(sc)) / 2, y0 = r.Y + (r.H - th(sc)) / 2;
        auto piece = [&](int dx, int dy, bool dark) {
            const uint16_t c = dark ? pal::VOID : ink[i];
            if (i == AW_EYE) { arune(r, 0, x0 + dx + ui::RUNE_S * sc / 2, y0 + dy + ui::RUNE_S * sc / 2, sc, c); return; }
            if (i != AW_NAME) { atext(r, f, x0 + dx, y0 + dy, text[i], sc, c); return; }
            int gx = x0 + dx;
            for (int k = 0; k < n; gx += fontAdv(f, a.label[k], sc), k++) {
                if (age >= settle + k * b.charMs) { const char ch[2] = {a.label[k], 0}; atext(r, f, gx, y0 + dy, ch, sc, c); }
                else arune(r, int(anoise(uint32_t(age / 70), uint32_t(k)) % 16), gx + fontGlyphW(f, a.label[k], sc) / 2, y0 + dy + th(sc) / 2, std::max(1, sc / 2), dark ? c : edge);
            }
        };
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) if (dx || dy) piece(dx, dy, true);
        piece(0, 0, false);
    }
}

inline void riteMotif(Rc& r, uint8_t theme, uint16_t edge, int mx, int my, int rm, int opacity) {
    if (opacity > 100) opacity = 100; if (opacity < 0) opacity = 0;
    const themepack::Emblem* e = pal::emblem(theme);
    if (e && pal::centrepiece(theme) == pal::CP_EMBLEM) emblemInto(r.s, *e, mx, my, rm, false, opacity);
    else { const uint16_t c = ui::Canvas::mix(pal::VOID, edge, opacity, 100); heptaInto(r.s, mx, my, rm, c, c); }
}
inline void flash(Rc& r, int since, int len, bool hi) { if (since >= 0 && since < len) afill(r, r.X, r.Y, r.W, r.H, ui::Canvas::mix(pal::VOID, pal::BRIGHT, len - since, len * 3 / 2)); (void)hi; }

inline void riteWard(Rc& r, const ScanScene& sc, uint16_t edge, int age, const Beat& b, int mx, int my, int R) {
    const int th = b.hi ? 3 : 2;
    if (age < b.flare) {                                     // the strike: the figure arrives oversized and contracts onto the card
        const int k = b.flare - age;
        afill(r, r.X, r.Y, r.W, r.H, ui::Canvas::mix(pal::VOID, edge, k, b.flare * 2));
        const uint16_t c = ui::Canvas::mix(edge, pal::BRIGHT, k, b.flare);
        heptaInto(r.s, mx, my, R * 55 / 100 + R * k / (b.flare * 2), c, c);
        return;
    }
    { const uint16_t c = ui::Canvas::mix(pal::VOID, edge, 3, 5); heptaInto(r.s, mx, my, R * 55 / 100, c, c); }   // the standing figure: 60% edge (was 20%, a ghost on the board)
    const int plen = perimLen(r.W, r.H), drawn = age >= b.trace ? plen : plen * age / b.trace;
    if (age >= b.trace) aframe(r, th, edge);                 // the ward has closed: the whole border is one frame (no per-pixel walk per strip)
    else for (int d = 0; d <= drawn / 2; d++) { int px, py; perimPt(r.X, r.Y, r.W, r.H, d, px, py); adot(r, px, py, th, edge); perimPt(r.X, r.Y, r.W, r.H, -d, px, py); adot(r, px, py, th, edge); }
    if (age >= b.trace) {
        const int since = age - b.trace;
        if (since < 120) { const int k = 120 - since; const uint16_t f = ui::Canvas::mix(edge, pal::BRIGHT, k, 120); adisc(r, r.X + r.W / 2, r.Y, 2 + k / 20, f); }
        const uint32_t fl = anoise(uint32_t(age / 90), 7) % 24;
        aframe(r, th + 1, ui::Canvas::mix(pal::VOID, edge, 14 + int(fl), 60));
        for (int i = 0; i < 8; i++) { int px, py; perimPt(r.X, r.Y, r.W, r.H, age / 30 + i * plen / 8, px, py); arune(r, i + age / 900, px, py, b.hi ? 3 : 2, ui::Canvas::mix(pal::VOID, edge, 2, 3)); }
    }
}
inline void riteSummon(Rc& r, const ScanScene& sc, uint16_t edge, int age, const Beat& b, int mx, int my, int R) {
    const int conf = sc.alert.conf, th = b.hi ? 3 : 2, rad = R - 6;
    const uint16_t core = conf == ui::CONF_HIGH ? ui::Canvas::mix(pal::RED, pal::LIVE_HI, 1, 2) : conf == ui::CONF_MED ? ui::Canvas::mix(pal::AMBER, pal::LIVE_HI, 1, 2) : ui::Canvas::mix(pal::WITCH, pal::LIVE, 1, 3);
    const int heatN = conf == ui::CONF_HIGH ? 5 : conf == ui::CONF_MED ? 3 : 2;
    if (age < b.flare) {
        const int k = b.flare - age;
        afill(r, r.X, r.Y, r.W, r.H, ui::Canvas::mix(pal::VOID, edge, k, b.flare * 2));
        pentagram(r, mx, my, rad + rad * k / (3 * b.flare), ui::Canvas::mix(edge, pal::BRIGHT, k, b.flare), 255, th);
        return;
    }
    const bool held = age >= b.trace; const int fade = held ? 2 : 1;
    // The side borders of a settled alert repaint as their own thin strips: only the frame reaches them.
    const int reach = rad + th + 2;
    if (held && (r.s.hi <= mx - reach || r.s.lo > mx + reach || r.s.y0 + r.s.h <= my - reach || r.s.y0 > my + reach)) {
        aframe(r, th, ui::Canvas::mix(pal::VOID, edge, 14 + int(anoise(uint32_t(age / 90), 7) % 24), 60));
        return;
    }
    const int br = !held ? (rad + 6) * (age - b.flare) / (b.trace - b.flare) : rad / 2 + int(anoise(uint32_t(age / 80), 11) % 7) - 3;
    if (br > 0) {
        adisc(r, mx, my, br, ui::Canvas::mix(pal::VOID, edge, heatN, 10 * fade));
        adisc(r, mx, my, br * 2 / 3, ui::Canvas::mix(pal::VOID, edge, heatN, 6 * fade));
        adisc(r, mx, my, br / 3, ui::Canvas::mix(pal::VOID, core, 1, fade));
    }
    if (!held) {
        pentagram(r, mx, my, rad, ui::Canvas::mix(pal::VOID, pal::WITCH, 1, 6), 255, th);
        int tx, ty; pentagramTrace(r, mx, my, rad, pal::WITCH_HI, (age - b.flare) * 1000 / (b.trace - b.flare), th, tx, ty);
        adisc(r, tx, ty, th, pal::LIVE_HI);
    } else {
        int qx[5], qy[5];
        pentagram(r, mx, my, rad, ui::Canvas::mix(pal::VOID, pal::WITCH, 1, 3), 255, th, qx, qy);
        aring(r, mx, my, rad, ui::Canvas::mix(pal::VOID, pal::WITCH, 1, 2), 255, th);
        for (int k = 0; k < 5; k++) { const int fl = int(anoise(uint32_t(age / 90), uint32_t(k)) % 20); adisc(r, qx[k], qy[k], th, ui::Canvas::mix(edge, pal::LIVE_HI, 20 + fl, 44)); }
        adisc(r, qx[0], qy[0], th + 1, pal::LIVE_HI);
        const uint32_t fl = anoise(uint32_t(age / 90), 7) % 24;
        aframe(r, th, ui::Canvas::mix(pal::VOID, edge, 14 + int(fl), 60));
    }
}
inline void riteSupernova(Rc& r, const ScanScene& sc, uint16_t edge, int age, const Beat& b, int mx, int my, int R) {
    const int rm = R * 45 / 100, th = b.hi ? 3 : 2;
    if (age < b.flare) { riteMotif(r, sc.theme, edge, mx, my, rm, 60 + 40 * age / b.flare); return; }
    const int since = age - b.flare; flash(r, since, b.hi ? 260 : 160, b.hi);
    for (int k = 0; k < (b.hi ? 3 : 2); k++) {
        const int per = b.hi ? 1200 : 900, ph = (since + k * per / (b.hi ? 3 : 2)) % per, rr = 3 + ph * (R - 3) / per, lum = 255 - ph * 220 / per;
        aring(r, mx, my, rr, k ? pal::SWEEP : edge, lum, th);
        if (rr > 3) aring(r, mx, my, rr - th, pal::SWEEP_HI, lum / 2, 1);
    }
    riteMotif(r, sc.theme, edge, mx, my, rm, since < 200 ? 100 : 60);
    aframe(r, th, edge);
}
inline void riteVortex(Rc& r, const ScanScene& sc, uint16_t edge, int age, const Beat& b, int mx, int my, int R) {
    const bool held = age >= b.trace; const int th = b.hi ? 3 : 2, RR = R - 1;
    const int pull = held ? 450 : 1000 - 550 * age / b.trace;
    const int spin = held ? b.trace * 23 / 10 + (age - b.trace) * 13 / 20 : age * 23 / 10;
    const uint16_t arms[3] = { pal::SWEEP_HI, pal::SWEEP, pal::WITCH };
    for (int arm = 0; arm < 3; arm++) {
        int px = 0, py = 0;
        for (int i = 0; i < 22; i++) {
            const int t100 = 15 + 14 * i, f1000 = t100 * 1000 / 320;
            const int rad = RR * pull / 1000 * (120 + 880 * f1000 / 1000) / 1000;
            const int a = t100 * 391 / 100 + arm * 341 + spin;
            const int x = mx + icos(a) * rad / 1024, y = my + isin(a) * rad / 1024;
            if (i) aline(r, px, py, x, y, arms[arm], 250 - f1000 * 150 / 1000, th);
            px = x; py = y;
        }
    }
    adisc(r, mx, my, (held ? 4 : 2 + 3 * age / b.trace) * (b.hi ? 2 : 1), held ? pal::BRIGHT : pal::BONE);
    if (held) { flash(r, age - b.trace, b.hi ? 220 : 120, b.hi); aframe(r, th, edge); }
}
inline void riteComet(Rc& r, const ScanScene& sc, uint16_t edge, int age, const Beat& b, int mx, int my, int R) {
    const int rm = R * 45 / 100, T = b.trace, th = b.hi ? 3 : 2;
    riteMotif(r, sc.theme, edge, mx, my, rm, age < T ? 100 : 60);
    if (age < T) {
        const int sx = r.X + r.W - 3, sy = r.Y + 3, hx = sx + (mx - sx) * age / T, hy = sy + (my - sy) * age / T;
        const int dx = sx - mx, dy = sy - my, L = std::max(1, isqrt(dx * dx + dy * dy));
        for (int k = 16; k >= 1; k--) { const int tx = hx + dx * k * 13 / (10 * L) * (b.hi ? 2 : 1), ty = hy + dy * k * 13 / (10 * L) * (b.hi ? 2 : 1);
            adot(r, tx, ty, th, k < 6 ? pal::BONE : pal::SWEEP, 255 - k * 13); }
        adisc(r, hx, hy, th, pal::BRIGHT);
    } else {
        const int since = age - T; flash(r, since, b.hi ? 240 : 140, b.hi);
        const int per = b.hi ? 1400 : 1000, ph = since % per, rr = rm + ph * (R - rm) / per, lum = 255 - ph * 220 / per;
        aring(r, mx, my, rr, pal::SWEEP, lum, th);
        for (int i = 0; i < 8; i++) { const int d = rm + ph * (R - rm) * 9 / (per * 10); adot(r, mx + icos(i * 128 + 64) * d / 1024, my + isin(i * 128 + 64) * d / 1024, th, (i & 1) ? pal::BONE : pal::SWEEP_HI, lum); }
        aframe(r, th, edge);
    }
}
inline void riteLockOn(Rc& r, const ScanScene& sc, uint16_t edge, int age, const Beat& b, int mx, int my, int R) {
    const int rm = R * 45 / 100, T = b.trace, th = b.hi ? 3 : 2;
    riteMotif(r, sc.theme, edge, mx, my, rm, age < T ? 85 : 65);
    if (age < T) {
        const int span = R - rm - 3;
        for (int k = 0; k < 3; k++) { int rr = rm + 3 + span * (T - age) / T + k * 3 * (T - age) / T; if (rr > R) rr = R; aring(r, mx, my, rr, pal::SWEEP, 90 + 150 * age / T, th); }
        const int ang = age * 13 / 4;
        for (int j = 0; j < 4; j++) { const int a = ang + j * 256; aline(r, mx + icos(a) * (rm + 2) / 1024, my + isin(a) * (rm + 2) / 1024, mx + icos(a) * (rm + 8) / 1024, my + isin(a) * (rm + 8) / 1024, pal::SWEEP_HI, 255, th); }
    } else {
        const int since = age - T; flash(r, since, b.hi ? 200 : 100, b.hi);
        const int bb = rm + 4 + ((since / 250) & 1), len = b.hi ? 10 : 5;
        for (int sx = -1; sx <= 1; sx += 2) for (int sy = -1; sy <= 1; sy += 2) { const int x = mx + sx * bb, y = my + sy * bb;
            aline(r, x, y, x - sx * len, y, pal::SWEEP, 255, th); aline(r, x, y, x, y - sy * len, pal::SWEEP, 255, th); }
        aframe(r, th, edge);
    }
}

// 0 = no takeover, 1 = hero area (LOW/MED), 2 = whole screen (HIGH).
inline int alertLevel(const AlertScene& a) { return !a.active ? 0 : a.conf == ui::CONF_HIGH ? 2 : 1; }

// Plan 5a: the card a confidence level uses (uieng::CARD_LOW/MED/HIGH).
inline int cardIndex(uint8_t conf) { return conf == ui::CONF_HIGH ? uieng::CARD_HIGH : conf == ui::CONF_MED ? uieng::CARD_MED : uieng::CARD_LOW; }
// The card's rect: the theme's when set, else the built-in (LOW/MED the hero, HIGH the whole screen).
inline const uieng::AlertCard* alertCard(int W, uint8_t conf) {
    const uieng::BoardLook* k = uieng::activeLook(W);
    return k ? &k->card[cardIndex(conf)] : nullptr;
}
inline uieng::Rect alertCardRect(int W, int H, uint8_t conf) {
    const uieng::AlertCard* c = alertCard(W, conf);
    if (c && c->r.w > 0) return c->r;
    return conf == ui::CONF_HIGH ? uieng::Rect{0, 0, W, H} : uieng::scan(W, H).hero;
}
inline bool alertCardWhole(const uieng::Rect& r, int W, int H) { return r.x <= 0 && r.y <= 0 && r.x + r.w >= W && r.y + r.h >= H; }
// The card's font when it is loaded and at least 7 px tall at scale 1, else null (the built-in 5x7). Scale 1 is the
// test because fitting a long label may drop the scale to 1, whatever the card's scale.
constexpr int CARD_FONT_MIN_PX = 7;
inline const fontpack::Font* alertCardFont(int W, uint8_t conf) {
    const uieng::AlertCard* c = alertCard(W, conf);
    const fontpack::Font* f = c && c->font >= 0 ? assets::font(c->font) : nullptr;
    return f && f->h >= CARD_FONT_MIN_PX ? f : nullptr;
}

// Where the rite lives inside the takeover rectangle (the same numbers drive drawing and the dirty regions).
struct AlertGeom { int mx, my, R; };
inline AlertGeom alertGeom(const uieng::Rect& area, bool hi) {
    return { area.x + area.w / 2, hi ? area.y + area.h * 53 / 100 : area.y + area.h / 2, hi ? std::min(area.w, area.h) * 24 / 100 : std::min(area.w, area.h) / 2 - 2 };
}
// After this age everything outside the rite square, the border band and (done resolving) the text is static: the
// opening flash/strobe/trace and the name resolving have finished.
inline bool alertSettled(const AlertScene& a) {
    const Beat b = beatFor(alertLevel(a) == 2); int n = 0; while (a.label[n]) n++;
    return int(a.age) >= std::max(b.trace + 300, b.trace + n * b.charMs + 260);
}
// The card's picture (plan 5a), played in place of the rite: loaded, no larger than the card, and its area within
// the animation cap; else null (the rite plays). Never scaled. Its rect: centred on the rite, kept inside the card.
inline const artpack::Art* alertClip(int W, uint8_t conf, const uieng::Rect& card) {
    const uieng::AlertCard* c = alertCard(W, conf);
    const artpack::Art* a = c && c->clip >= 0 ? assets::art(c->clip) : nullptr;
    if (!a || a->w > card.w || a->h > card.h || (int)a->w * a->h > animAreaMax(W)) return nullptr;
    return a;
}
inline uieng::Rect alertClipRect(const artpack::Art& a, const uieng::Rect& card, bool hi) {
    const AlertGeom g = alertGeom(card, hi);
    const int x = std::max(card.x, std::min(g.mx - a.w / 2, card.x + card.w - a.w)), y = std::max(card.y, std::min(g.my - a.h / 2, card.y + card.h - a.h));
    return {x, y, a.w, a.h};
}
// The rectangles that can still change once the alert has settled: the rite square (or the card's picture) and four
// border bands. W (0 = unknown) finds the card's picture (only when the rite is the theme's); pic (a block's own picture) replaces it; riteOverride (a Rite, -1 = the
// theme's choice) is an alert block's own rite, as drawAlertTakeover takes it.
inline int alertRegions(const uieng::Rect& area, const AlertScene& a, uint8_t theme, uieng::Rect* out, int cap, int W = 0, int riteOverride = -1, const artpack::Art* pic = nullptr) {
    if (cap < 5) { out[0] = area; return 1; }
    const bool hi = alertLevel(a) == 2; const AlertGeom g = alertGeom(area, hi);
    const artpack::Art* clipArt = pic ? pic : W && riteOverride < 0 ? alertClip(W, a.conf, area) : nullptr;   // as drawAlertTakeover's pic
    const int band = (riteOverride >= 0 ? riteOverride == RITE_WARD : riteFor(theme, a.style) == RITE_WARD) ? (hi ? 20 : 14) : 6;     // only the ward walks runes along the border; the rest draw a thin frame
    auto clip = [&](int x, int y, int w, int h) { const int x0 = std::max(x, area.x), y0 = std::max(y, area.y), x1 = std::min(x + w, area.x + area.w), y1 = std::min(y + h, area.y + area.h);
        return (x1 > x0 && y1 > y0) ? uieng::Rect{ x0, y0, x1 - x0, y1 - y0 } : uieng::Rect{ 0, 0, 0, 0 }; };
    int n = 0; uieng::Rect r;
    if (clipArt) { const uieng::Rect q = alertClipRect(*clipArt, area, hi); r = clip(q.x, q.y, q.w, q.h); }   // (inside the card already for v1's picture)
    else r = clip(g.mx - g.R - 3, g.my - g.R - 3, 2 * g.R + 7, 2 * g.R + 7);
    if (r.w) out[n++] = r;
    r = clip(area.x, area.y, area.w, band);                              if (r.w) out[n++] = r;
    r = clip(area.x, area.y + area.h - band, area.w, band);              if (r.w) out[n++] = r;
    r = clip(area.x, area.y + band, band, area.h - 2 * band);            if (r.w) out[n++] = r;
    r = clip(area.x + area.w - band, area.y + band, band, area.h - 2 * band); if (r.w) out[n++] = r;
    return n;
}

// The alert's colour: its confidence, kept readable on VOID and PANEL (the card's edge, and the effects' tint).
inline uint16_t alertEdgeNow(uint8_t conf) {
    return conf == ui::CONF_HIGH ? ui::safeEdge(pal::RED, ui::SAFE_HIGH, pal::VOID, pal::PANEL)
         : conf == ui::CONF_MED  ? ui::safeEdge(pal::AMBER, ui::SAFE_MED, pal::VOID, pal::PANEL)
                                 : ui::safeEdge(pal::WITCH, ui::SAFE_LOW, pal::VOID, pal::PANEL);
}
// Remembered: every strip of every alert frame asks (about 50 a frame), and the contrast sums are slow without an FPU.
// Drawing runs on one task, so the one entry needs no lock.
inline uint16_t alertEdge(uint8_t conf) {
    static uint16_t key[4]; static int was = -1; static uint16_t edge;
    const uint16_t now[4] = {conf == ui::CONF_HIGH ? pal::RED : conf == ui::CONF_MED ? pal::AMBER : pal::WITCH, pal::VOID, pal::PANEL, 0};
    if (was != conf || now[0] != key[0] || now[1] != key[1] || now[2] != key[2]) {
        edge = alertEdgeNow(conf); was = conf; for (int i = 0; i < 4; i++) key[i] = now[i];
    }
    return edge;
}

// Overlay the takeover rectangle `area` onto the strip. riteOverride (a Rite value; -1 = the theme's choice, riteFor) and
// clip (a picture played in place of the rite, at alertClipRect's placement; null = the v1 card's, if any) are an alert
// block's (2.0 alerts); with neither the takeover is today's.
inline void drawAlertTakeover(S& s, const ScanScene& sc, const uieng::Rect& area, int riteOverride = -1, const artpack::Art* clip = nullptr) {
    const AlertScene& a = sc.alert;
    if (area.y >= s.y0 + s.h || area.y + area.h <= s.y0) return;
    const bool hi = alertLevel(a) == 2; const Beat b = beatFor(hi); const int age = a.age;
    const uint16_t edge = alertEdge(a.conf);
    Rc r{ s, area.x, area.y, area.w, area.h };
    const AlertGeom gm = alertGeom(area, hi); const int mx = gm.mx, my = gm.my, R = gm.R;
    const bool strobe = hi && age < 360 && ((age / 60) & 1) == 0;
    afill(r, area.x, area.y, area.w, area.h, strobe ? ui::Canvas::mix(pal::VOID, edge, 1, 4) : pal::VOID);
    const artpack::Art* pic = clip ? clip : riteOverride < 0 ? alertClip(s.W, a.conf, area) : nullptr;
    if (pic) {                                                         // the theme's picture plays instead of the rite
        const uieng::Rect pr = alertClipRect(*pic, area, hi);
        artInto(s, *pic, pr.x, pr.y, decorFrame(*pic, (uint32_t)age, s.W));
    } else switch (riteOverride >= 0 ? (Rite)riteOverride : riteFor(sc.theme, a.style)) {
        case RITE_SUMMON: riteSummon(r, sc, edge, age, b, mx, my, R); break;
        case RITE_SUPERNOVA: riteSupernova(r, sc, edge, age, b, mx, my, R); break;
        case RITE_VORTEX: riteVortex(r, sc, edge, age, b, mx, my, R); break;
        case RITE_COMET: riteComet(r, sc, edge, age, b, mx, my, R); break;
        case RITE_LOCKON: riteLockOn(r, sc, edge, age, b, mx, my, R); break;
        default: riteWard(r, sc, edge, age, b, mx, my, R); break;
    }
    if (age >= b.flare) alertText(r, a, edge, age, b);
    if (hi) alertAlarm(r, edge, age);                       // the whole-screen alarm: pulsing border and corner brackets
}

// --- plan 5a: effects, a post-process on a piece's rect after the scene is composed and before the card ---------
inline int fxCycleMs(uint8_t speed) { return speed == uieng::SP_SLOW ? 1000 : speed == uieng::SP_FAST ? 250 : 500; }
inline int fxPhase(uint32_t ageMs, uint8_t speed) { const uint32_t c = (uint32_t)fxCycleMs(speed); return (int)((ageMs % c) * 1024 / c); }
inline void tintRect(S& s, uieng::Rect r, uint16_t col, int num, int den) {
    const int x0 = std::max(r.x, s.lo), x1 = std::min(r.x + r.w, s.hi), y0 = std::max(r.y, s.y0), y1 = std::min(r.y + r.h, s.y0 + s.h);
    for (int y = y0; y < y1; y++) { uint16_t* row = s.px + (y - s.y0) * s.stride - s.lo; for (int x = x0; x < x1; x++) row[x] = ui::Canvas::mix(row[x], col, num, den); }
}
// Rows of r shifted by dx (|dx| <= 2); the gap takes the pixel at r's edge. Reads only r, so the strip window must
// hold r's columns (the presenter widens any region that touches a shaking piece to the piece).
inline void shakeRect(S& s, uieng::Rect r, int dx) {
    if (!dx) return;
    const int x0 = std::max(r.x, s.lo), x1 = std::min(r.x + r.w, s.hi), y0 = std::max(r.y, s.y0), y1 = std::min(r.y + r.h, s.y0 + s.h);
    if (x1 <= x0) return;
    for (int y = y0; y < y1; y++) {
        uint16_t* row = s.px + (y - s.y0) * s.stride - s.lo;
        if (dx > 0) for (int x = x1 - 1; x >= x0; x--) row[x] = row[std::max(x0, x - dx)];
        else        for (int x = x0; x < x1; x++)       row[x] = row[std::min(x1 - 1, x - dx)];
    }
}
// Where piece p is on screen now (zero rect when hidden).
inline uieng::Rect pieceRect(int W, int H, int p) {
    namespace tl = themelayout;
    const uieng::Chrome c = uieng::chrome(W, H);
    const uieng::ScanLayout L = uieng::scan(W, H);
    switch (p) {
    case tl::P_MENU: return c.menu;           case tl::P_WORDMARK: return c.wordmark;
    case tl::P_GPS: return c.statusCells[0];  case tl::P_NODES: return c.statusCells[1];
    case tl::P_POWER: return c.statusCells[2]; case tl::P_BRIDGE: return c.bridge;   case tl::P_SD: return c.sd;
    case tl::P_NAV_SCAN: case tl::P_NAV_DOMAIN: case tl::P_NAV_CODEX: case tl::P_NAV_POI: return c.navCells[p - tl::P_NAV_SCAN];
    case tl::P_STOP: return c.stop;
    case tl::P_COUNT_WIFI: case tl::P_COUNT_5G: case tl::P_COUNT_BLE: return L.tiles[p - tl::P_COUNT_WIFI];
    case tl::P_RADAR: return L.radar;         case tl::P_SPECTRUM: return L.spectrum;
    case tl::P_CHANNEL: return L.channel;     case tl::P_BADGE: return L.badge;
    default: return {};
    }
}
inline int shakeDx(int phase) { static const int8_t D[8] = {-2, -1, 0, 1, 2, 1, 0, -1}; return D[(phase * 8 / 1024) & 7]; }
inline bool rectWithin(const uieng::Rect& r, const uieng::Rect& c) { return r.x >= c.x && r.y >= c.y && r.x + r.w <= c.x + c.w && r.y + r.h <= c.y + c.h; }
// The rects of the pieces that show an effect during an alert on this board (at most uieng::PIECE_SLOTS). A piece
// wholly inside every given card (cardA, cardB: the cards on screen, null for none) is never seen and is left out.
inline int effectRects(int W, int H, uieng::Rect* out, bool* shake = nullptr, const uieng::Rect* cardA = nullptr, const uieng::Rect* cardB = nullptr) {
    const uieng::BoardLook* k = uieng::activeLook(W);
    if (!k) return 0;
    int n = 0;
    for (int p = 0; p < uieng::PIECE_SLOTS; p++) {
        if (k->piece[p].effect == uieng::FX_NONE) continue;
        const uieng::Rect r = pieceRect(W, H, p);
        if (r.w <= 0 || r.h <= 0) continue;
        if ((cardA || cardB) && (!cardA || rectWithin(r, *cardA)) && (!cardB || rectWithin(r, *cardB))) continue;
        if (shake) shake[n] = k->piece[p].effect == uieng::FX_SHAKE;
        out[n++] = r;
    }
    return n;
}
inline void drawEffects(S& s, int W, int H, const AlertScene& a) {
    const uieng::BoardLook* k = uieng::activeLook(W);
    if (!k || !a.active) return;
    const uint16_t col = alertEdge(a.conf);
    const uieng::Rect card = alertCardRect(W, H, a.conf);   // the card draws over it: a piece wholly under it is skipped
    for (int p = 0; p < uieng::PIECE_SLOTS; p++) {
        const uieng::PieceStyle& st = k->piece[p];
        if (st.effect == uieng::FX_NONE) continue;
        const uieng::Rect r = pieceRect(W, H, p);
        if (r.w <= 0 || r.h <= 0 || r.y >= s.y0 + s.h || r.y + r.h <= s.y0 || rectWithin(r, card)) continue;
        const int ph = fxPhase(a.age, st.speed);
        switch (st.effect) {
        case uieng::FX_FLASH: if (ph < 512) tintRect(s, r, col, 1, 2); break;
        case uieng::FX_PULSE: tintRect(s, r, col, 512 + isin(ph) / 2, 2048); break;
        default: shakeRect(s, r, shakeDx(ph)); break;
        }
    }
}

// The card for this alert: its rect, and the theme's font and scale for its words while it draws.
inline void drawAlertCard(S& s, const ScanScene& sc, int W, const uieng::Rect& card) {
    // Nothing the card draws leaves its rect: draw through the strip cut down to the card (every primitive clips to
    // its strip's window), so a small card or a long reason cannot spill onto the scene.
    // (Exception: the built-in Waveshare cards keep today's pixels byte-identical, including the opening frame's few
    // pixels just outside the hero.)
    const uieng::AlertCard* c = alertCard(W, sc.alert.conf);
    S v = s;
    if (W < 400 || (c && c->r.w > 0)) {
        const int x0 = std::max(s.lo, card.x), x1 = std::min(s.hi, card.x + card.w);
        const int y0 = std::max(s.y0, card.y), y1 = std::min(s.y0 + s.h, card.y + card.h);
        if (x1 <= x0 || y1 <= y0) return;
        v.px = s.px + (y0 - s.y0) * s.stride + (x0 - s.lo); v.y0 = y0; v.h = y1 - y0; v.lo = x0; v.hi = x1;   // stride kept
    }
    FontScope fs(c ? alertCardFont(W, sc.alert.conf) : nullptr, card);
    const uint8_t cap = textstate::scaleCap;
    textstate::scaleCap = c ? c->scale : 0;
    drawAlertTakeover(v, sc, card);
    textstate::scaleCap = cap;
}

}  // namespace scanr
