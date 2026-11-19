// scan_blocks.cpp -- see scan_blocks.h. Copied from scanr::composeStripScene (ui/scan_render.h) at W >= 400,
// with each part's layout rect replaced by the block's rect. Keep the two in step by hand (plan decision 1).
#include "scan_blocks.h"
#include "draw.h"

namespace v2scan {

using scanr::S;
using v2theme::Rect16;

namespace {
uint16_t band(int k) { return k == 0 ? pal::MAGENTA : k == 1 ? pal::ICE : pal::GREEN; }   // read per call: palettes switch
uieng::Rect urect(const Rect16& r) { return uieng::Rect{r.x, r.y, r.w, r.h}; }
bool empty(const S& s) { return s.h <= 0 || s.hi <= s.lo; }
}  // namespace

int sparkIndex(v2data::Src s) {
    return s == v2data::S_WIFI ? 0 : s == v2data::S_WIFI5 ? 1 : s == v2data::S_BLE ? 2 : -1;
}

void count(S& s0, const v2theme::Block& b, const scanr::ScanScene& sc, const char* label) {
    S s = v2draw::clipTo(s0, b.r);
    if (empty(s)) return;
    const int k = sparkIndex((v2data::Src)b.source);
    if (k < 0) return;
    const uieng::Rect t = urect(b.r);
    const uint16_t accent = v2draw::colour(b.accent, band(k));
    const long vals[3] = {sc.wifi, sc.g5, sc.ble};
    using namespace scanr;
    box(s, t.x, t.y, t.w, t.h, pal::PANEL);
    if (sc.fx.on) fxCard(s, t, accent, sc.now, k, sc.fx.spark[k]);
    box(s, t.x, t.y, 3, t.h, accent);
    frame(s, t.x, t.y, t.w, t.h, pal::EDGE);
    txt(s, t.x + 12, t.y + 9, label, 1, pal::DIM);
    char num[16];
    fmtCount(vals[k], num, sizeof num);
    const int ns = fitScale(num, t.w - 16, t.h >= 60 ? 3 : 2);
    txt(s, t.x + 12, t.y + (t.h >= 60 ? 28 : 22), num, ns, pal::BRIGHT);
}

void badge(S& s0, const Rect16& r, const scanr::ScanScene& sc) {
    S s = v2draw::clipTo(s0, r);
    if (empty(s) || pal::centrepiece(sc.theme) != pal::CP_RADAR_EMBLEM) return;
    const themepack::Emblem* e = pal::emblem(sc.theme);
    const int badgeR = std::min((int)r.w, (int)r.h) / 2 - 4;   // 27 at the built-in size
    if (e) scanr::emblemInto(s, *e, r.x + r.w / 2, r.y + r.h / 2, badgeR, true, pal::artOpacity(sc.theme), false, true);
}

void channel(S& s0, const Rect16& r, const scanr::ScanScene& sc) {
    S s = v2draw::clipTo(s0, r);
    if (empty(s)) return;
    const char* ch = sc.ch ? sc.ch : "";
    scanr::txt(s, r.x + r.w - 4 - scanr::textW(ch, 2), r.y + 4, ch, 2, pal::BRIGHT);
}

void radar(S& s0, const Rect16& r, const scanr::ScanScene& sc) {
    S s = v2draw::clipTo(s0, r);
    if (empty(s)) return;
    using namespace scanr;
    const uieng::Rect radar = urect(r);
    const int fr = (radar.w - 5) / 2;
    const int fcx = radar.x + fr + 2;
    const int fcy = radar.y + fr + 2;
    if (!(fr > 6 && fcy + fr >= s.y0 && fcy - fr < s.y0 + s.h)) return;
    const bool cvlt = sc.theme == pal::TH_BAPH0MAU5;
    const bool mascot = pal::centrepiece(sc.theme) == pal::CP_MASCOT;
    const bool orbit = sc.theme == pal::TH_COSMICMUFFIN;
    const bool sigil = pal::centrepiece(sc.theme) == pal::CP_SIGIL;
    const bool logo = pal::centrepiece(sc.theme) == pal::CP_RADAR_EMBLEM;
    const bool clean = pal::centrepiece(sc.theme) == pal::CP_RADAR || cvlt || mascot || orbit || sigil || logo;
    const themepack::Emblem* picture = orbit ? pal::emblem(sc.theme) : nullptr;   // the muffin picture fills the dial
    if (picture) emblemInto(s, *picture, fcx, fcy, fr - 1);
    const uint8_t sty = sc.animateSweep ? liveStyle(sc.sweep, v2lim::PANEL_W) : uint8_t(ui::SW_RADAR);
    const Touch tc = touchFor(sty, sc.now, fr);
    if ((clean || sc.animateSweep) && sty == ui::SW_RADAR) radarTrail(s, fcx, fcy, fr, sc.animateSweep ? sweepAngle(sc.now) : uint16_t(384), picture != nullptr);
    for (int k = 1; k <= 3; k++) {
        if (cvlt) continue;        // the seal carries its own circles
        if (picture) continue;     // the picture is the dial
        const int rr = fr * (k * 23) / 69;
        int count = 0;
        const auto* ring = radargeometry::ringFor(rr, count);
        if (!ring) continue;       // no table and no cache storage: not drawn (no trig fallback in 2.0)
        auto plot = [&](int x, int y, int cov) {
            if (y < s.y0 || y >= s.y0 + s.h || x < s.lo || x >= s.hi) return;
            auto& dst = s.px[(y - s.y0) * s.stride + (x - s.lo)];
            dst = ui::Canvas::mix(dst, pal::EDGE, cov, 16);
        };
        int first = 0;             // tables are sorted by row: binary-search the first row this strip can touch
        { int lo2 = 0, hi2 = count; const int want = s.y0 - 1 - fcy; while (lo2 < hi2) { const int mid = (lo2 + hi2) / 2; if (ring[mid].y < want) lo2 = mid + 1; else hi2 = mid; } first = lo2; }
        for (int i = first; i < count; ++i) {
            const int ry = ring[i].y, rx = ring[i].x;
            if (fcy + ry >= s.y0 + s.h + 1) break;
            plot(fcx + rx, fcy + ry, ring[i].coverage);
            const int ax = rx < 0 ? -rx : rx, ay = ry < 0 ? -ry : ry;   // 2 px rings: each table point also paints the pixel inward
            const int ix = rx - (ax >= ay ? (rx > 0 ? 1 : (rx < 0 ? -1 : 0)) : 0), iy = ry - (ax < ay ? (ry > 0 ? 1 : (ry < 0 ? -1 : 0)) : 0);
            plot(fcx + ix, fcy + iy, ring[i].coverage);
        }
    }
    if (sc.video) videoInto(s, *sc.video, sc.now, fcx, fcy, fr - 1);
    else if (cvlt) bitmapInto(s, fcx, fcy, fr - 1, ui::BIG, ui::BIG_W, ui::BIG_H);
    else if (mascot || sigil || (orbit && !picture)) crewArt(s, fcx, fcy, fr, orbit ? 2 : sigil ? 3 : 0, 100);
    const themepack::Emblem* e = pal::emblem(sc.theme);
    if (e && pal::centrepiece(sc.theme) == pal::CP_EMBLEM && !orbit) {
        emblemInto(s, *e, fcx, fcy, fr * 72 / 100);
    } else if (!clean && pal::showHeptagram(sc.theme)) {
        const int h7 = fr * 72 / 100;
        int vx[7], vy[7];
        const auto* star = h7 == 73 ? radargeometry::star73 : h7 == 61 ? radargeometry::star61 : h7 == 49 ? radargeometry::star49 : h7 == 19 ? radargeometry::star19 : nullptr;
        for (int i = 0; i < 7; i++) {
            if (star) { vx[i] = fcx + star[i].x; vy[i] = fcy + star[i].y; }
            else { const int a = i * 1024 / 7; vx[i] = fcx + h7 * icos(a) / 1024; vy[i] = fcy + h7 * isin(a) / 1024; }
        }
        int kk = 0;
        for (int n = 0; n < 7; n++) { const int nk = (kk + 3) % 7; line(s, vx[kk], vy[kk], vx[nk], vy[nk], pal::EDGE_LIT); kk = nk; }
    }
    if (sty != ui::SW_RADAR) drawSweepStyle(s, sty, fcx, fcy, fr, sc.now);
    if (fr >= 42 && ringKind(sc.theme) == RING_RUNES) {   // the runic ring: 2x glyphs, lit by the sweep
        const int R = runeRingRadius(fr);
        for (int k = 0; k < kRunes; k++) {
            int rx, ry;
            runePos(k, R, rx, ry);
            const int gx = fcx + rx, gy = fcy + ry;
            if (gy + 6 < s.y0 || gy - 6 >= s.y0 + s.h || gx + 6 <= s.lo || gx - 6 >= s.hi) continue;
            const int lv = sc.animateSweep ? touchLevel(tc, rx, ry) : 0;
            const uint16_t ink = lv ? ui::Canvas::mix(pal::EDGE_LIT, pal::BRIGHT, lv, kTailLevels) : pal::EDGE_LIT;
            const uint8_t* g = ui::runeBits(k);
            for (int j = 0; j < ui::RUNE_S; j++) {
                const int ry0 = gy - 5 + j * 2;
                if (ry0 + 2 <= s.y0 || ry0 >= s.y0 + s.h) continue;
                for (int i = 0; i < ui::RUNE_S;) {
                    if (!((g[j] >> (ui::RUNE_S - 1 - i)) & 1)) { i++; continue; }
                    int n = 1;
                    while (i + n < ui::RUNE_S && ((g[j] >> (ui::RUNE_S - 1 - (i + n))) & 1)) n++;
                    box(s, gx - 5 + i * 2, ry0, n * 2, 2, ink);
                    i += n;
                }
            }
        }
    }
    if (fr >= 42 && ringKind(sc.theme) == RING_STARS) {   // the galaxy's stars, flaring as the sweep passes
        const int R = runeRingRadius(fr);
        const uint16_t hue[3] = {pal::ICE, pal::MAGENTA, pal::AMBER};
        for (int k = 0; k < kRunes; k++) {
            int rx, ry;
            runePos(k, R, rx, ry);
            const int gx = fcx + rx, gy = fcy + ry;
            const int lv = sc.animateSweep ? touchLevel(tc, rx, ry) : 0;
            const uint16_t ink = lv ? ui::Canvas::mix(hue[k % 3], pal::BRIGHT, lv, kTailLevels) : hue[k % 3];
            const int arm = ((k & 1) ? 2 : 3) + (lv ? 1 : 0);
            box(s, gx - arm, gy, 2 * arm + 1, 1, ink); box(s, gx, gy - arm, 1, 2 * arm + 1, ink);
            box(s, gx - 1, gy - 1, 3, 3, ink);
        }
    }
    if (!clean && !sc.animateSweep) line(s, fcx, fcy, fcx + fr * 4 / 5, fcy - fr * 7 / 20, pal::WITCH);   // static ray
    if ((clean || sc.animateSweep) && sty == ui::SW_RADAR) radarNeedle(s, fcx, fcy, fr, sc.animateSweep ? sweepAngle(sc.now) : uint16_t(384));
    if (cvlt) { box(s, fcx - 2, fcy, 5, 1, pal::DIM); box(s, fcx, fcy - 2, 1, 5, pal::DIM); }
    if (!cvlt && !mascot && !sigil && !logo) { box(s, fcx - 5, fcy, 11, 1, pal::BRIGHT); box(s, fcx, fcy - 5, 1, 11, pal::BRIGHT); }   // centre cross
    for (int i = 0, nb = pal::showContacts(sc.theme) ? sc.nBlips : 0; i < nb; i++) {   // contacts (clipTo keeps them in the rect)
        const FieldBlip& bl = sc.blips[i];
        const Marker m = placeMarker(bl.bearing, bl.dist, bl.band, sc.now - bl.lastSeen, fr);
        if (!m.shown || m.band < 0 || m.band >= 3) continue;
        const bool ringed = cvlt || mascot || orbit || sigil || logo;
        if (sc.animateSweep) {
            const BlipLook lk{m.sizePx + 2, touchLevel(tc, m.dx, m.dy)};
            const int sq = lk.size, px = fcx + m.dx, py = fcy + m.dy;
            uint16_t ink = band(m.band);
            if (lk.flare) {
                const uint16_t halo = ui::Canvas::mix(pal::VOID, ink, lk.flare, kTailLevels * 2);
                box(s, px - sq / 2 - 2, py - sq / 2, sq + 4, sq, halo);
                box(s, px - sq / 2, py - sq / 2 - 2, sq, sq + 4, halo);
                ink = ui::Canvas::mix(ink, pal::BRIGHT, lk.flare, kTailLevels);
            }
            if (ringed) box(s, px - sq / 2 - 1, py - sq / 2 - 1, sq + 2, sq + 2, pal::VOID);
            box(s, px - sq / 2, py - sq / 2, sq, sq, ink);
        } else {
            const int sq = m.sizePx;
            if (ringed) box(s, fcx + m.dx - sq / 2 - 1, fcy + m.dy - sq / 2 - 1, sq + 2, sq + 2, pal::VOID);
            box(s, fcx + m.dx - sq / 2, fcy + m.dy - sq / 2, sq, sq, band(m.band));
        }
    }
}

void spectrum(S& s0, const Rect16& r, const scanr::ScanScene& sc) {
    S s = v2draw::clipTo(s0, r);
    if (empty(s)) return;
    using namespace scanr;
    const int specBand = 14, specGap = 4;
    const int specX = r.x + 1, specW = r.w - 3;
    const int barBase = r.y + r.h - specBand, barMax = r.h - specBand - specGap;
    const int sx0 = specX;
    const int pitch = (specW / kChannels >= 2) ? specW / kChannels : 2;
    const int bw = (pitch > 3) ? pitch - 2 : (pitch > 2 ? pitch - 1 : 1);
    const bool fx = sc.fx.on;
    if (fx) fxSpectrumBack(s, sx0, kChannels * pitch, barBase, barMax);
    if (sc.channels && sc.nChannels == kChannels)
        for (int i = 0; i < kChannels; i++) {
            int a = sc.channels[i];
            a = a < 0 ? 0 : (a > 100 ? 100 : a);
            const int x = sx0 + i * pitch, hgt = a * barMax / 100;
            if (fx) fxSpectrumBar(s, x, bw, barBase, barMax, hgt, sc.fx.peak[i], i < kCh24 ? pal::MAGENTA : pal::ICE);
            box(s, x, barBase - hgt, bw, hgt, i < kCh24 ? pal::MAGENTA : pal::ICE);
        }
    if (fx) fxBaseline(s, sx0, kChannels * pitch, barBase, sc.now);
    const int boundX = sx0 + kCh24 * pitch;
    box(s, boundX - 1, barBase - barMax, 1, barMax, pal::EDGE);
    const int labY = r.y + r.h - 8;
    const bool shortLab = pitch < 4;
    txt(s, sx0, labY, shortLab ? "2.4G" : "2.4 GHZ", 1, pal::DIM);
    txt(s, boundX + 2, labY, shortLab ? "5G" : "5 GHZ", 1, pal::DIM);
}

}  // namespace v2scan
