// em3.cpp -- see em3.h.
#include "em3.h"
#include "seal_block.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace v2em3 {
namespace {
#include "em3_art.inc"

using scanr::S;
using uieng::Rect;
constexpr int W = v2lim::PANEL_W, H = v2lim::PANEL_H;
constexpr int DX = 84, DW = 312, DH = 296;          // the daemon's place
constexpr int CX = 240, HALO_Y = 110, HALO_PX = 257, SIG_Y = 214;
constexpr int ROWS_Y[3] = {50, 138, 226};

constexpr uint16_t rgb(int r, int g, int b) { return (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3); }
inline int sat(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
inline uint16_t rgbs(int r, int g, int b) { return rgb(sat(r), sat(g), sat(b)); }
constexpr uint16_t GR = rgb(84, 226, 146), GD = rgb(214, 164, 84), DG = rgb(96, 74, 40), CR = rgb(238, 230, 207), MU = rgb(150, 143, 126),
                   HOT = rgb(130, 255, 180), DK = rgb(74, 62, 44), OR = rgb(255, 150, 50), PALE = rgb(255, 228, 160);

// The two big pictures: the board copies them to its RAM, which is read about twice as fast as its flash (useRam).
const uint8_t *gDaemon = kDaemon, *gHalo = kHalo;

// ---- small drawing ----
struct Fonts { fontpack::Font label, small, body, title, num, big; Fonts() {
    const char* w; fontpack::parse(kFLabel, sizeof kFLabel, label, &w); fontpack::parse(kFSmall, sizeof kFSmall, small, &w); fontpack::parse(kFBody, sizeof kFBody, body, &w);
    fontpack::parse(kFTitle, sizeof kFTitle, title, &w); fontpack::parse(kFNum, sizeof kFNum, num, &w); fontpack::parse(kFBig, sizeof kFBig, big, &w); } };
const Fonts& F() { static const Fonts f; return f; }

// Text on a baseline; align -1 left, 0 centred, 1 right (x is that edge or the middle).
void text(S& s, int x, int base, const char* t, const fontpack::Font& f, uint16_t c, int align = -1) {
    const int y = base - f.ascent;
    if (!t[0] || y >= s.y0 + s.h || y + f.h <= s.y0) return;
    const int w = fontpack::width(f, t, 1);
    if (align == 0) x -= w / 2; else if (align > 0) x -= w;
    if (x >= s.hi || x + w + 8 <= s.lo) return;
    scanr::FontScope fs(&f, Rect{0, 0, W, H});
    scanr::txtPack(s, f, x, y, t, 1, c);
}
// One of our own pictures (they are built with the firmware, so nothing to check); gain in 1/256; mirror: left to right.
void pic(S& s, const uint8_t* d, int x, int y, int gain = 256, bool mirror = false) {
    const int w = d[6] | d[7] << 8, h = d[8] | d[9] << 8, nc = d[12];
    const int y0 = std::max(y, s.y0), y1 = std::min(y + h, s.y0 + s.h), x0 = std::max(x, s.lo), x1 = std::min(x + w, s.hi);
    if (y0 >= y1 || x0 >= x1) return;
    uint16_t p[16];
    for (int i = 0; i < nc; ++i) {
        const int c = d[16 + i * 2] | d[17 + i * 2] << 8;
        p[i] = gain == 256 ? (uint16_t)c : rgbs((c >> 11) * 8 * gain >> 8, ((c >> 5) & 63) * 4 * gain >> 8, (c & 31) * 8 * gain >> 8);
    }
    const uint8_t* px = d + 16 + nc * 2 + 2;
    for (int yy = y0; yy < y1; ++yy) {
        uint16_t* o = s.px + (yy - s.y0) * s.stride - s.lo;
        const uint32_t row = (uint32_t)(yy - y) * w;
        for (int xx = x0; xx < x1; ++xx) {
            const uint32_t q = row + (mirror ? x + w - 1 - xx : xx - x);
            const int ix = q & 1 ? px[q >> 1] & 15 : px[q >> 1] >> 4;
            if (ix) o[xx] = p[ix];
        }
    }
}
void diamond(S& s, int x, int y, int r, uint16_t c) { for (int d = -r; d <= r; ++d) { const int w = r - (d < 0 ? -d : d); scanr::box(s, x - w, y + d, 2 * w + 1, 1, c); } }
inline uint16_t plus(uint16_t c, int r, int g, int b) {   // add light
    return (uint16_t)(std::min(31, (c >> 11) + (r >> 3)) << 11 | std::min(63, ((c >> 5) & 63) + (g >> 2)) << 5 | std::min(31, (c & 31) + (b >> 3)));
}
void glow(S& s, int cx, int cy, int r, int cr, int cg, int cb, int level) {   // light falling off to nothing at r; level in 1/256
    const int r2 = r * r;
    for (int y = std::max(cy - r, s.y0); y < std::min(cy + r + 1, s.y0 + s.h); ++y) {
        uint16_t* o = s.px + (y - s.y0) * s.stride - s.lo;
        for (int x = std::max(cx - r, s.lo); x < std::min(cx + r + 1, s.hi); ++x) {
            const int d = r2 - (x - cx) * (x - cx) - (y - cy) * (y - cy);
            if (d <= 0) continue;
            const int k = (int)((uint32_t)d * d / (uint32_t)r2 * level / r2);
            o[x] = plus(o[x], cr * k >> 8, cg * k >> 8, cb * k >> 8);
        }
    }
}
Rect sparkBox(int k, int f);

// ---- the halo ----
// Its texture value is angle << 3 | shade: a table gives each its colour. lit(a): brightness (1/256) at screen angle a, 32 to a turn
// clockwise from the top.
template <class L> void haloInk(uint16_t* t, L lit) {         // lit(a): the brightness of the texture's own angle a
    static const uint8_t kR[8] = {0, 48, 92, 132, 170, 206, 236, 255}, kG[8] = {0, 28, 60, 90, 122, 156, 190, 224}, kB[8] = {0, 6, 14, 22, 32, 46, 68, 108};
    for (int a = 0; a < 32; ++a) {
        const int k = lit(a);
        t[a << 3] = 0;
        for (int h = 1; h < 8; ++h) t[a << 3 | h] = rgbs(kR[h] * k >> 8, kG[h] * k >> 8, kB[h] * k >> 8);
    }
}
template <class L> void haloTable(uint16_t* t, int rot, L lit) { haloInk(t, [&](int a) { return lit((a + (rot >> 3)) & 31); }); }
struct Spin { int c, s, cx, cy, step; };           // rot: 256 to a turn, clockwise
Spin spin(int cx, int cy, int px, int rot) { return {scanr::icos(rot * 4), scanr::isin(rot * 4), cx, cy, (320 << 16) / px}; }
inline void at(const Spin& p, int x, int y, int32_t& u, int32_t& v, int32_t& du, int32_t& dv) {
    du = (int32_t)((int64_t)p.step * p.c >> 10); dv = -(int32_t)((int64_t)p.step * p.s >> 10);
    const int dx = x - p.cx, dy = y - p.cy;
    u = (160 << 16) + dx * du - dy * dv; v = (160 << 16) + dx * dv + dy * du;
}
// The whole ring, clear parts left alone. ground: outside the band's inner edge the clear parts are painted black (Domain's compass).
void halo(S& s, const Spin& p, int px, const uint16_t* t, bool ground = false, int yMax = H) {
    const int cx = p.cx, cy = p.cy, R = px / 2, in = px * 176 / 640;      // the band starts at 178 of 320
    for (int y = std::max(cy - R, s.y0); y < std::min({cy + R, s.y0 + s.h, yMax}); ++y) {
        const int dy = y - cy, hw = scanr::isqrt(R * R - dy * dy), iw = dy * dy < in * in ? scanr::isqrt(in * in - dy * dy) : -1;
        uint16_t* o = s.px + (y - s.y0) * s.stride - s.lo;
        for (int side = 0; side < 2; ++side) {
            const int x0 = std::max(side ? cx + std::max(iw, 0) : cx - hw, s.lo), x1 = std::min(side ? cx + hw : cx - std::max(iw, 0), s.hi);
            if (x0 >= x1) continue;
            int32_t u, v, du, dv; at(p, x0, y, u, v, du, dv);
            for (int x = x0; x < x1; ++x, u += du, v += dv) {
                const uint32_t a = (uint32_t)u >> 16, b = (uint32_t)v >> 16;
                const uint8_t ix = a < 320 && b < 320 ? gHalo[b * 320 + a] : 0;
                if (ix & 7) o[x] = t[ix]; else if (ground) o[x] = 0;
            }
        }
    }
}
void halo(S& s, int cx, int cy, int px, int rot, const uint16_t* t, bool ground = false, int yMax = H) { halo(s, spin(cx, cy, px, rot), px, t, ground, yMax); }

// ---- the daemon ----
struct RGB { int r, g, b; };
inline void put(uint16_t* t, int i, int k, int hue) {     // the baked colour at brightness k (1/256), burnt towards gold by hue (0..6)
    int r = kDaemonPal[i * 3], g = kDaemonPal[i * 3 + 1], b = kDaemonPal[i * 3 + 2];
    if (hue) {
        const int gm = g - std::max(r, b) * 9 / 8;           // how green it is
        if (gm > 0) { const int m = std::min(gm * 9, 256) * hue / 6, l = std::max({r, g, b}); r += (l * 282 / 256 - r) * m >> 8; g += (l * 159 / 256 - g) * m >> 8; b += (l * 31 / 256 - b) * m >> 8; }
        k -= k * hue / 12;
    }
    t[i] = rgbs(r * k >> 8, g * k >> 8, b * k >> 8);
}
void daemonTable(const Look& k, uint16_t* t) {
    const int wake = k.nodes * 256 / NODES;
    t[0] = t[P_SKY] = 0;
    for (int i = P_STATIC; i < P_STATIC + N_STATIC; ++i) put(t, i, 105 + wake * 145 / 256, k.hue);
    static const uint16_t kRise[8] = {256, 210, 130, 60, 20, 20, 70, 160};
    for (int b = 0; b < N_SMOKE; ++b) for (int h = 0; h < SM_SH; ++h) put(t, P_SMOKE + b * SM_SH + h, 24 + k.act * kRise[(b + k.smoke) & 7] * 330 / 1280, k.hue);
    for (int n = 0; n < NODES; ++n) {
        const int w = k.win[n] & 7;
        for (int h = 0; h < WN_SH; ++h) put(t, P_WIN + n * WN_SH + h, !k.win[n] ? 26 : 218 + (w > 1 ? (w - 1) * 52 : 0), k.hue);
    }
    static const uint16_t kWave[4] = {560, 380, 150, 40};
    for (int b = 0; b < N_TRACE; ++b) {
        const int d = k.wave ? std::abs(b - (k.wave - 3)) : 9;
        for (int h = 0; h < TR_SH; ++h) put(t, P_TRACE + b * TR_SH + h, 36 + wake * 90 / 256 + (d < 4 ? kWave[d] : 0), k.hue);
    }
    for (int p = 0; p < N_SIGIL; ++p) {
        const bool on = p < k.sigil, tip = k.tip && p == k.sigil - 1;
        for (int h = 0; h < SG_SH; ++h) {
            const int i = P_SIGIL + p * SG_SH + h;
            put(t, i, (on ? 262 : 34) + k.pulse * (on ? 34 : 24), k.hue);
            if (tip && h) t[i] = rgb(120 + h * 36, 200 + h * 18, 130 + h * 36);
        }
    }
}
int haloLight(const Look& k, int a) {               // the sky ring's brightness at screen angle a
    int d = std::abs(a - k.light); if (d > 16) d = 32 - d;
    static const int16_t kSpot[4] = {280, 170, 50, 0};
    const int base = 50 + k.act * 24 + (k.nodes ? 14 : 0) + (k.act ? ((a * 37 + 11) & 31) * k.act / 2 : 0);
    return (base + (k.nodes && d < 4 ? kSpot[d] : 0)) * (6 - k.hue) / 6;
}
// The colours of one look, kept between strips: working them out (0.3 ms on the board) cost more than drawing a small area.
struct Tables {
    uint8_t key[NODES + 9] = {}; bool ok = false;
    uint16_t art[256], sky[256];
    void want(const Look& k) {
        uint8_t n[sizeof key] = {k.nodes, k.act, k.smoke, k.wave, k.sigil, k.tip, k.pulse, k.hue, k.light};
        for (int i = 0; i < NODES; ++i) n[9 + i] = k.win[i];
        if (ok && rot == k.rot && !memcmp(key, n, sizeof key)) return;
        memcpy(key, n, sizeof key); rot = k.rot; ok = true;
        daemonTable(k, art);
        haloTable(sky, k.rot, [&](int a) { return haloLight(k, a); });
    }
    uint8_t rot = 0;
};
void daemon(S& s, const Look& k) {
    if (s.lo >= DX + DW || s.hi <= DX || s.y0 >= DH) return;
    static Tables tb;                                   // one task draws
    tb.want(k);
    const uint16_t *t = tb.art, *ht = tb.sky;
    const int y0 = std::max(0, s.y0), y1 = std::min(DH, s.y0 + s.h), x0 = std::max(DX, s.lo), x1 = std::min(DX + DW, s.hi);
    const bool sky = y0 < 100 && k.hue < 6;
    const Spin p = spin(CX, HALO_Y, HALO_PX, k.rot);
    for (int y = y0; y < y1; ++y) {
        const uint8_t* row = gDaemon + y * DW - DX;
        uint16_t* o = s.px + (y - s.y0) * s.stride - s.lo;
        if (!sky || y >= 100) { for (int x = x0; x < x1; ++x) { const uint8_t ix = row[x]; if (ix) o[x] = t[ix]; } continue; }
        int32_t u, v, du, dv; at(p, x0, y, u, v, du, dv);
        for (int x = x0; x < x1; ++x, u += du, v += dv) {
            const uint8_t ix = row[x];
            if (ix == P_SKY) {
                const uint32_t a = (uint32_t)u >> 16, b = (uint32_t)v >> 16;
                if (a < 320 && b < 320) o[x] = ht[gHalo[b * 320 + a]];
            } else if (ix) o[x] = t[ix];
        }
    }
    for (int n = 0; n < NODES; ++n) {
        const int w = k.win[n] & 7;
        if (w > 1) { if (k.win[n] & 8) glow(s, kNodeAt[n][0], kNodeAt[n][1], 19, 247, 186, 92, w * 36); else glow(s, kNodeAt[n][0], kNodeAt[n][1], 15, 52, 235, 131, (w - 1) * 22); }
        for (int m = 0; k.spark[n] && m < 5; ++m) {
            const int f = k.spark[n] * 4 - m * 2; if (f <= 0) break;
            const int X = kNodeAt[n][0] + (CX - kNodeAt[n][0]) * f / 48, Y = kNodeAt[n][1] + (SIG_Y - kNodeAt[n][1]) * f / 48 - (14 * scanr::isin(f * 512 / 48) >> 10);
            glow(s, X, Y, 6 - m / 2, 255, 205, 110, 330 - m * 55);
        }
    }
}
Rect sparkBox(int k, int f) {
    int x0 = 999, y0 = 999, x1 = -1, y1 = -1;
    for (int m = 0; m < 5; ++m) {
        const int q = f * 4 - m * 2; if (q <= 0) break;
        const int X = kNodeAt[k][0] + (CX - kNodeAt[k][0]) * q / 48, Y = kNodeAt[k][1] + (SIG_Y - kNodeAt[k][1]) * q / 48 - (14 * scanr::isin(q * 512 / 48) >> 10);
        x0 = std::min(x0, X); y0 = std::min(y0, Y); x1 = std::max(x1, X); y1 = std::max(y1, Y);
    }
    return Rect{x0 - 7, y0 - 7, x1 - x0 + 15, y1 - y0 + 15};
}

// ---- Scan's frame and readings ----
void sides(S& s) { pic(s, kSide, 4, 10); pic(s, kSide, W - 18, 10, 256, true); pic(s, kBottom, 0, 293); pic(s, kBottom, 240, 293, 256, true); }
constexpr int FIND_HALF = 122;
void readings(S& s, const Look& k) {
    static const char* const kL[3] = {"2.4 GHZ", "5 GHZ", "BLE"};
    static const char* const kR[3] = {"CHANNEL", "PER MIN", "SATELLITES"};
    const Fonts& f = F();
    sides(s);
    const char* right[3] = {k.chan, k.rate, k.sats};
    for (int i = 0; i < 3; ++i) {
        const int y = ROWS_Y[i], h = k.hot[i];
        scanr::box(s, 7, y - 8, 7, 17, 0); scanr::box(s, W - 14, y - 8, 7, 17, 0);
        diamond(s, 10, y, 4 + h, GR); diamond(s, W - 11, y, 4, GR);
        text(s, 24, y + 8, k.cnt[i], f.num, h ? scanr::third(CR, HOT, h) : CR); text(s, 25, y + 22, kL[i], f.label, GD);
        text(s, W - 24, y + 8, right[i], f.num, CR, 1); text(s, W - 24, y + 22, kR[i], f.label, GD, 1);
    }
    char n[4]; snprintf(n, sizeof n, "%u", k.nodes);
    text(s, CX, 126, n, f.title, k.nodes ? GR : MU, 0); text(s, CX, 139, "NODES", f.label, k.nodes ? GD : DK, 0);
    if (k.find[0]) {
        const int w = std::min(fontpack::width(f.small, k.find, 1), 2 * FIND_HALF - 24) / 2 + 9;
        scanr::box(s, CX - w, 292, 2 * w, 16, 0); diamond(s, CX - w - 1, 300, 3, GD); diamond(s, CX + w + 1, 300, 3, GD);
        text(s, CX, 304, k.find, f.small, k.findInk == 2 ? rgb(247, 186, 92) : k.findInk ? GR : MU, 0);
    }
}
const uint8_t kKindSym[v2theme::C_N] = {0, 2, 1, 5, 3, 7, 6, 5, 5, 1, 4};   // scan domain codex menu mesh omens echoes attune aspect detail files
const char* const kItemName[ITEMS] = {"SCAN", "CODEX", "DOMAIN", "NODES", "FILES", "ATTUNE", "ECHOES", "OMENS"};
const int16_t kItemAt[ITEMS][2] = {{240, 54}, {315, 85}, {346, 160}, {315, 235}, {240, 266}, {165, 235}, {134, 160}, {165, 85}};
void frame(S& s, const Look& k, uint8_t kind) {
    sides(s);
    scanr::box(s, 211, 292, 58, 16, 0); diamond(s, 208, 300, 3, GD); diamond(s, 271, 300, 3, GD);
    pic(s, kSigilS, 212, 269, 210 + k.pulse * 28);
    pic(s, kTitles[kKindSym[kind < v2theme::C_N ? kind : (int)v2theme::C_ATTUNE]], 23, 13);
    scanr::box(s, 26, 52, 428, 1, DG); diamond(s, CX, 52, 3, GD);
}

// ---- the Nodes screen ----
constexpr int WEB_Y = 150;
struct Wire { int x[4], y[4]; };
void discAt(int k, int& x, int& y, int& sd) { const int j = k % 6; sd = k < 6 ? -1 : 1; y = 74 + 31 * j; x = CX + sd * (j == 0 || j == 5 ? 172 : j == 1 || j == 4 ? 188 : 196); }
Wire wire(int k) {
    int x, y, sd; discAt(k, x, y, sd);
    const int j = k % 6, m = CX + sd * (62 + 9 * std::abs(2 * j - 5) / 2), ty = WEB_Y + (2 * j - 5) * 13 / 2;
    return {{x - sd * 14, m + sd * (std::abs(y - ty) * 4 / 5), m, CX + sd * 45}, {y, y, ty, ty}};
}
Rect wireBox(int k) {
    const Wire w = wire(k); int x0 = std::min(w.x[0], w.x[3]), x1 = std::max(w.x[0], w.x[3]), y0 = std::min(w.y[0], w.y[3]), y1 = std::max(w.y[0], w.y[3]);
    return {x0 - 5, y0 - 5, x1 - x0 + 11, y1 - y0 + 11};
}
Rect discBox(int k) { int x, y, sd; discAt(k, x, y, sd); return {sd < 0 ? x - 18 : x - 40, y - 18, 58, 36}; }
void web(S& s, const Look& k) {
    const Fonts& f = F();
    for (int n = 0; n < NODES; ++n) {
        const int st = k.node[n] & 3; const bool sel = k.node[n] & 4;
        const uint16_t c = sel ? rgb(120, 255, 180) : st == 2 ? rgb(38, 140, 82) : rgb(44, 38, 28);
        const Wire w = wire(n);
        for (int i = 0; i < 3; ++i) { scanr::line(s, w.x[i], w.y[i], w.x[i + 1], w.y[i + 1], c); if (sel) scanr::line(s, w.x[i], w.y[i] + 1, w.x[i + 1], w.y[i + 1] + 1, c); }
        if (k.run[n]) {                                      // the light of a report running in
            const int len[3] = {std::abs(w.x[1] - w.x[0]), std::max(std::abs(w.x[2] - w.x[1]), std::abs(w.y[2] - w.y[1])), std::abs(w.x[3] - w.x[2])};
            int d = (len[0] + len[1] + len[2]) * k.run[n] / 11, i = 0;
            while (i < 2 && d > len[i]) d -= len[i++];
            const int L = std::max(len[i], 1);
            glow(s, w.x[i] + (w.x[i + 1] - w.x[i]) * d / L, w.y[i] + (w.y[i + 1] - w.y[i]) * d / L, 5, 190, 255, 215, 380);
        }
    }
    pic(s, kSigilL, CX - 56, WEB_Y - 56);
    for (int n = 0; n < NODES; ++n) {
        int x, y, sd; discAt(n, x, y, sd);
        const int st = k.node[n] & 3; const bool sel = k.node[n] & 4;
        pic(s, kNodes[n][sel && st == 2 ? 2 : st == 2 ? 1 : 0], x - 18, y - 18);
        char q[4]; snprintf(q, sizeof q, "%d", n + 1);
        text(s, x - sd * 22, y - 4, q, f.small, sel ? GR : st == 2 ? CR : DK, sd < 0 ? -1 : 1);
    }
    scanr::box(s, 30, 249, 420, 1, rgb(58, 46, 28));
    text(s, 30, 266, k.foot[0], f.body, GR); text(s, 30, 280, k.foot[1], f.small, MU);
    static const int kX[3] = {156, 330, 420}; static const char* const kT[3] = {"CHANNELS", "FINDS", "LINK"};
    if (k.foot[0][0]) for (int i = 0; i < 3; ++i) { text(s, kX[i], 266, k.foot[2 + i], f.body, CR, 0); text(s, kX[i], 280, kT[i], f.label, GD, 0); }
}

}  // namespace
void drawSigil(S& s, int cx, int cy, int level) {
    if (level == 2) glow(s, cx, cy, 27, 255, 110, 20, 230);
    static const int kGain[4] = {105, 190, 290, 150};
    pic(s, kSigilG, cx - 28, cy - 28, kGain[level & 3]);
}
namespace {
// ---- repaint bookkeeping ----
struct Out {
    Rect* r; int cap, n = 0;
    void add(Rect a) {
        const int x1 = std::min(a.x + a.w, W), y1 = std::min(a.y + a.h, H); a.x = std::max(a.x, 0); a.y = std::max(a.y, 0); a.w = x1 - a.x; a.h = y1 - a.y;
        if (a.w <= 0 || a.h <= 0) return;
        int best = -1, cost = n < cap ? 1200 : 0x7FFFFFFF;    // join two when the union wastes little, or when out of room
        for (int i = 0; i < n; ++i) {
            const Rect u = join(r[i], a); const int waste = u.w * u.h - r[i].w * r[i].h - a.w * a.h;
            if (waste < cost) { cost = waste; best = i; }
        }
        if (best >= 0) r[best] = join(r[best], a); else r[n++] = a;
    }
    static Rect join(const Rect& a, const Rect& b) { const int x = std::min(a.x, b.x), y = std::min(a.y, b.y); return {x, y, std::max(a.x + a.w, b.x + b.w) - x, std::max(a.y + a.h, b.y + b.h) - y}; }
};
template <size_t N> bool diff(const char (&a)[N], const char (&b)[N]) { return strncmp(a, b, N) != 0; }
constexpr Rect kAll{0, 0, W, H}, kHaloBox{112, 0, 256, 87}, kChest{198, 170, 85, 87};
Rect winBox(int n) { return {kNodeAt[n][0] - 19, kNodeAt[n][1] - 19, 39, 39}; }

void copy(char* d, size_t n, const char* s) { snprintf(d, n, "%s", s); }
void stepNodes(State& s, const NodeRow* rows, int n, uint32_t now) {
    bool seen[NODES] = {};
    for (int i = 0; i < n; ++i) {
        const int k = slotFor(s, rows[i].id, rows[i].live);
        if (k < 0 || seen[k]) continue;
        seen[k] = true;
        const bool up = rows[i].live && !s.live[k], fresh = rows[i].live && s.seen[k] && rows[i].ageS < s.ageS[k];
        if (up && s.started) { s.joining[k] = true; s.joinAt[k] = now; s.joinedOn = true; s.joinedAt = now; snprintf(s.joined, sizeof s.joined, "NODE %02d JOINED", k + 1); }
        if (up || fresh) { s.reported[k] = true; s.reportAt[k] = now; }
        s.live[k] = rows[i].live; s.ageS[k] = rows[i].ageS; s.seen[k] = true;
    }
    for (int k = 0; k < NODES; ++k) if (!seen[k]) s.live[k] = s.seen[k] = false;
}
int liveN(const State& s) { int n = 0; for (bool b : s.live) n += b; return n; }
void begin(State& s, uint32_t now) { if (!s.firstAt) s.firstAt = now ? now : 1; }
void stepMenu(State& s, uint32_t now) {
    Look& k = s.look;
    const uint32_t el = now - s.menuAt;
    k.open = s.menu ? (uint8_t)std::min<uint32_t>(5, 1 + el * 4 / OPEN_MS) : 0;
    k.pop = s.menu && el > OPEN_MS ? (uint8_t)std::min<uint32_t>(ITEMS, (el - OPEN_MS) / POP_MS + 1) : 0;
    k.pick = s.menu ? s.pick : (int8_t)-1;
    const uint32_t ph = now / 330 % 8;                       // the sigil breathes: touch me
    static const uint8_t kP[8] = {0, 0, 1, 2, 3, 3, 2, 1};
    k.pulse = kP[ph];
}
}  // namespace

void useRam(void* (*alloc)(size_t)) {
    if (gDaemon == kDaemon) if (void* m = alloc(sizeof kDaemon)) { memcpy(m, kDaemon, sizeof kDaemon); gDaemon = static_cast<const uint8_t*>(m); }
    if (gHalo == kHalo) if (void* m = alloc(sizeof kHalo)) { memcpy(m, kHalo, sizeof kHalo); gHalo = static_cast<const uint8_t*>(m); }
}

// ---- state ----
int slotFor(State& s, const uint8_t id[3], bool live) {
    int freeK = -1, dead = -1;
    for (int k = 0; k < NODES; ++k) {
        const bool used = s.slots.used >> k & 1;
        if (used && !memcmp(s.slots.id[k], id, 3)) return k;
        if (!used && freeK < 0) freeK = k;
        if (used && !s.live[k] && dead < 0) dead = k;
    }
    const int k = freeK >= 0 ? freeK : live ? dead : -1;
    if (k < 0) return -1;
    memcpy(s.slots.id[k], id, 3); s.slots.used |= (uint16_t)(1u << k); s.slotsChanged = true;
    s.live[k] = s.seen[k] = s.reported[k] = s.joining[k] = false;
    return k;
}

void stepScan(State& s, const scanr::ScanScene& sc, uint32_t now) {
    begin(s, now);
    const uint32_t dt = s.started ? std::min<uint32_t>(now - s.lastTick, 500) : 0;
    NodeRow rows[cview::MAX_NODES]; int n = 0;
    for (int i = 0; sc.sealNodes && i < sc.nSealNodes && n < cview::MAX_NODES; ++i) { rows[n] = {{sc.sealNodes[i].id[0], sc.sealNodes[i].id[1], sc.sealNodes[i].id[2]}, sc.sealNodes[i].live, sc.sealNodes[i].ageS}; ++n; }
    stepNodes(s, rows, n, now);
    Look& k = s.look;
    stepMenu(s, now);
    const bool alarm = sc.alert.active && sc.alert.conf == ui::CONF_HIGH;
    k.hue = alarm ? (uint8_t)std::min(6, k.hue + 1) : (uint8_t)std::max(0, k.hue - 2);
    const uint32_t up = now - s.firstAt;
    k.intro = up < INTRO_MS && !alarm && s.firstAt != 0 ? (uint8_t)(1 + up / TICK_MS) : 0;
    if (up >= INTRO_MS && up < 0x80000000u) s.firstAt = now - INTRO_MS - std::min<uint32_t>(up - INTRO_MS, HINT_MS + 1);   // never wraps back into the intro
    if (!s.firstAt) s.firstAt = 1;
    const int nl = liveN(s);
    k.nodes = (uint8_t)nl;

    // activity, one step at a time
    const int want = nl ? std::min(5, 1 + v2seal::activity(sc) / 58) : 0;
    s.actAcc += dt;
    if (s.actAcc >= 400) { s.actAcc = 0; if (k.act < want) ++k.act; else if (k.act > want) --k.act; }
    const bool still = alarm || s.menu;                    // behind the menu and the alert the daemon holds still
    if (!still) {
        s.rotAcc += dt * (nl ? 14u + k.act * 26u : 0u);
        const uint8_t was = k.rot;
        if (s.rotAcc >= 20000) { k.rot = (uint8_t)(k.rot + s.rotAcc / 10000); s.rotAcc %= 10000; }   // two steps at once: half as many repaints
        s.smokeAcc += dt * (nl ? 2u + k.act : 0u);
        if (s.smokeAcc >= 1300 && k.rot == was) {          // the halo and the smoke never move in one frame: each is a big repaint
             s.smokeAcc -= 1300; if (s.smokeAcc > 1300) s.smokeAcc = 0; k.smoke = (k.smoke + 1) & 7; }
    }
    // the scan's channel leads a light along the ring, left to right
    int ch = 0; for (const char* p = sc.ch; *p; ++p) if (*p >= '0' && *p <= '9') ch = ch * 10 + *p - '0';
    static const uint8_t kFive[8] = {36, 40, 44, 48, 149, 153, 157, 161};
    int ci = ch > 0 && ch <= 13 ? ch - 1 : 13; for (int i = 0; ch > 13 && i < 8; ++i) if (ch >= kFive[i]) ci = 13 + i;
    if (!still) k.light = (uint8_t)((25 + ci * 14 / 20) & 31);
    if (ch) snprintf(k.chan, sizeof k.chan, "%d", ch); else copy(k.chan, sizeof k.chan, "--");

    // the windows, the sparks, the sigil
    int due = 0;
    for (int i = 0; i < NODES; ++i) {
        uint8_t w = s.live[i] ? 1 : 0; k.spark[i] = 0;
        if (s.joining[i]) {
            const uint32_t e = now - s.joinAt[i];
            if (!s.live[i] || e >= 1400) s.joining[i] = false;
            else { w = (uint8_t)(8 | (7 - e / 280)); k.spark[i] = e < 12 * TICK_MS ? (uint8_t)(1 + e / TICK_MS) : 0; if (e < 11 * TICK_MS) ++due; }
        } else if (s.reported[i] && s.live[i]) {
            const uint32_t e = now - s.reportAt[i];
            if (e >= 800) s.reported[i] = false; else w = (uint8_t)(7 - e * 6 / 800);
        }
        k.win[i] = w;
    }
    const int goal = std::max(0, nl - due);                 // a piece is drawn when its spark arrives
    k.tip = k.tip ? k.tip - 1 : 0;
    if (k.sigil < goal && !k.tip) { ++k.sigil; k.tip = 3; } else if (k.sigil > goal) --k.sigil;

    // the readings
    const long c[3] = {sc.wifi, sc.g5, sc.ble};
    for (int i = 0; i < 3; ++i) {
        if (s.cnt[i] >= 0 && c[i] > s.cnt[i]) { s.hot[i] = true; s.hotAt[i] = now; if (nl && !s.wave) { s.wave = true; s.waveAt = now; } }
        s.cnt[i] = c[i];
        const uint32_t e = now - s.hotAt[i];
        if (s.hot[i] && e >= 900) s.hot[i] = false;
        k.hot[i] = s.hot[i] ? (uint8_t)(3 - e / 300) : 0;
        scanr::fmtCount(c[i], k.cnt[i], sizeof k.cnt[i]);
    }
    if (s.wave && now - s.waveAt >= 14 * TICK_MS) s.wave = false;
    k.wave = s.wave ? (uint8_t)(1 + (now - s.waveAt) / TICK_MS) : 0;
    const long total = c[0] + c[1] + c[2];                  // new finds in the last minute, from a mark every five seconds
    if (!s.nHist || now - s.histAt >= 5000 || total < s.hist[0]) {
        if (!s.nHist || total < s.hist[0]) s.nHist = 0;
        for (int i = std::min(s.nHist, 12); i > 0; --i) s.hist[i] = s.hist[i - 1];
        s.hist[0] = total; s.nHist = std::min(s.nHist + 1, 13); s.histAt = now;
    }
    snprintf(k.rate, sizeof k.rate, "%ld", std::min(99999L, total - s.hist[s.nHist - 1]));
    snprintf(k.sats, sizeof k.sats, "%d", std::max(0, std::min(99, sc.gps.sats)));

    // the band's words: a node joining, the hint after starting, the newest find
    if (s.joinedOn && now - s.joinedAt >= 3000) s.joinedOn = false;
    if (s.joinedOn) { copy(k.find, sizeof k.find, s.joined); k.findInk = 2; }
    else if (up < INTRO_MS + HINT_MS && up >= INTRO_MS) { copy(k.find, sizeof k.find, "TOUCH THE SIGIL"); k.findInk = 1; }
    else if (sc.find[0]) { copy(k.find, sizeof k.find, sc.find); k.findInk = nl ? 1 : 0; }
    else { copy(k.find, sizeof k.find, "LISTENING"); k.findInk = 0; }
    s.lastTick = now; s.started = true;
}

void stepMesh(State& s, const mshr::MeshScene& m, uint32_t now) {
    stepMenu(s, now);
    NodeRow rows[ui::MAX_NODE_ROWS]; int n = 0;
    for (int i = 0; m.rows && i < m.nRows && n < ui::MAX_NODE_ROWS; ++i) { rows[n] = {{m.rows[i].id[0], m.rows[i].id[1], m.rows[i].id[2]}, m.rows[i].live, m.rows[i].ageS}; ++n; }
    stepNodes(s, rows, n, now);
    s.started = true; s.joinedOn = false;
    Look& k = s.look;
    if (s.chosen < 0 || !s.seen[s.chosen]) { s.chosen = -1; for (int i = 0; i < NODES && s.chosen < 0; ++i) if (s.live[i]) s.chosen = i; }
    for (int i = 0; i < NODES; ++i) {
        k.node[i] = (uint8_t)(s.live[i] ? 2 : 1); if (i == s.chosen) k.node[i] |= 4;
        const uint32_t e = now - s.reportAt[i];
        if (s.reported[i] && e >= 10 * TICK_MS) s.reported[i] = false;
        k.run[i] = s.reported[i] && s.live[i] ? (uint8_t)(1 + e / TICK_MS) : 0;
    }
    for (auto& f : k.foot) f[0] = 0;
    for (int i = 0; s.chosen >= 0 && i < m.nRows; ++i) {
        const mshr::MeshNode& r = m.rows[i];
        if (memcmp(r.id, s.slots.id[s.chosen], 3)) continue;
        snprintf(k.foot[0], sizeof k.foot[0], "Node %d", s.chosen + 1);
        if (r.ageS < 120) snprintf(k.foot[1], sizeof k.foot[1], "heard %u s ago", (unsigned)r.ageS); else snprintf(k.foot[1], sizeof k.foot[1], "heard %u m ago", (unsigned)std::min<uint32_t>(r.ageS / 60, 9999));
        int at = 0; const int nc = std::min<int>(r.diag.assignedCount, 4);
        for (int c = 0; c < nc; ++c) at += snprintf(k.foot[2] + at, sizeof k.foot[2] - at, c ? "  %u" : "%u", r.diag.assignedChannels[c]);
        if (!nc) copy(k.foot[2], sizeof k.foot[2], "--");
        scanr::fmtCount((long)r.recs, k.foot[3], sizeof k.foot[3]);
        snprintf(k.foot[4], sizeof k.foot[4], "%d%%", 100 - std::min<int>(r.lossPct, 100));
        break;
    }
}
void stepFrame(State& s, uint32_t now) { stepMenu(s, now); }
void setGauge(State& s, int rssi) { const int v = (rssi + 100) * 16 / 65; s.look.gauge = (uint8_t)std::max(0, std::min(16, v)); }

// ---- the menu ----
void openMenu(State& s, uint32_t now) { s.menu = true; s.menuAt = now; s.pick = -1; }
void closeMenu(State& s) { s.menu = false; s.pick = -1; }
void touchMenu(State& s, int item) { s.pick = s.menu ? (int8_t)item : (int8_t)-1; }
int itemAt(int x, int y) { for (int i = 0; i < ITEMS; ++i) { const Rect r = itemRect(i); if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i; } return -1; }
Rect partRect(Part p) { static const Rect k[PT_N] = {{0, 0, W, H}, {0, 0, W, H}, {20, 56, 440, 234}, {221, 71, 250, 125}, {22, 52, 236, 236}}; return k[p]; }
v2theme::ScreenKind itemScreen(int i) { return i >= 0 && i < ITEMS ? v2nav::kWheel[i] : v2theme::C_N; }
Rect itemRect(int i) { return {kItemAt[i][0] - 26, kItemAt[i][1] - 26, 52, 52}; }
Rect sigilRect(bool scan) { return scan ? Rect{192, 164, 96, 100} : Rect{204, 264, 72, 56}; }
Rect nodeRect(int k) { int x, y, sd; discAt(k, x, y, sd); return sd < 0 ? Rect{18, y - 15, 130, 31} : Rect{332, y - 15, 130, 31}; }
namespace {
Rect itemBox(int i) {      // symbol, its light and its name
    const int x = kItemAt[i][0], y = kItemAt[i][1];
    if (i == 0) return {x - 40, y - 28, 80, 76};
    if (i == 4) return {x - 40, y - 48, 80, 76};
    return x > CX ? Rect{x - 28, y - 28, 130, 56} : Rect{x - 102, y - 28, 130, 56};
}
}
void drawMenu(S& s, const Look& k) {
    if (!k.open) return;
    const int o = k.open, cy = 110 + 50 * o / 5, px = 257 + 63 * o / 5, in = px * 97 / 320;
    const int keep = 256 - 190 * o / 5;
    for (int y = s.y0; y < s.y0 + s.h; ++y) {               // what was there falls back, and the ring's inside goes dark
        uint16_t* p = s.px + (y - s.y0) * s.stride - s.lo;
        const int dy = y - cy, hw = dy * dy < in * in ? scanr::isqrt(in * in - dy * dy) : -1;
        const bool dark = o >= 3;
        for (int x = s.lo; x < s.hi; ++x) {
            const uint32_t c = p[x];
            if (dark && x >= CX - hw && x <= CX + hw && hw >= 0) { p[x] = 0; continue; }
            if (c) { const uint32_t a = (c | c << 16) & 0x07E0F81Fu, m = (a * (uint32_t)(keep >> 3) >> 5) & 0x07E0F81Fu; p[x] = (uint16_t)(m | m >> 16); }
        }
    }
    uint16_t t[256]; const int rot = (5 - o) * 10;
    haloTable(t, rot, [&](int) { return 40 + 39 * o; });
    halo(s, CX, cy, px, rot, t);
    pic(s, kSigilL, CX - 56, SIG_Y + (160 - SIG_Y) * o / 5 - 56, 200 + 11 * o);
    const Fonts& f = F();
    for (int i = 0; i < k.pop && i < ITEMS; ++i) {
        const bool on = i == k.pick; const int x = kItemAt[i][0], y = kItemAt[i][1], half = on ? 28 : 23;
        scanr::disc(s, x, y, 21, 0);
        pic(s, kMedals[on][i], x - half, y - half);
        const uint16_t c = on ? HOT : CR;
        int lx = x, ly = y + 5, al = 0;
        if (i == 0) ly = y + 38; else if (i == 4) ly = y - 28; else { al = x > CX ? -1 : 1; lx = x - al * 28; }
        const int w = fontpack::width(f.body, kItemName[i], 1), x0 = al == 0 ? lx - w / 2 : al < 0 ? lx : lx - w;
        scanr::box(s, x0 - 4, ly - 13, w + 8, 17, 0);
        text(s, lx, ly, kItemName[i], f.body, c, al);
    }
}
int changedMenu(const Look& a, const Look& b, Rect* out, int cap) {
    Out o{out, cap};
    if (a.open != b.open) { o.add(kAll); return o.n; }
    if (!b.open) return 0;
    for (int i = std::min(a.pop, b.pop); i < std::max(a.pop, b.pop); ++i) o.add(itemBox(i));
    if (a.pick != b.pick) { if (a.pick >= 0) o.add(itemBox(a.pick)); if (b.pick >= 0) o.add(itemBox(b.pick)); }
    return o.n;
}

// ---- a part ----
void draw(S& s, Part p, const Look& k, uint8_t kind) {
    if (p == PT_FRAME) { frame(s, k, kind); return; }
    if (p == PT_COMPASS || p == PT_GAUGE) {
        uint16_t t[256];
        if (p == PT_COMPASS) { haloTable(t, 238, [](int) { return 232; }); halo(s, 140, 170, 236, 238, t, true); }
        else { haloTable(t, 0, [&](int a) { const int q = (a + 8) & 31; return q < 16 && q < k.gauge ? 270 : 58; }); halo(s, 346, 196, 250, 0, t, false, 196); }
        return;
    }
    if (p == PT_SCAN || p == PT_WEB) for (int y = std::max(s.y0, p == PT_SCAN ? 0 : 56); y < std::min(s.y0 + s.h, p == PT_SCAN ? H : 290); ++y) {
        const int x0 = std::max(s.lo, p == PT_SCAN ? 0 : 20), x1 = std::min(s.hi, p == PT_SCAN ? W : 460);
        if (x1 > x0) memset(s.px + (y - s.y0) * s.stride + (x0 - s.lo), 0, (size_t)(x1 - x0) * 2);
    }
    if (p == PT_WEB) { web(s, k); return; }
    if (k.intro) {                                          // the name grows out of the sigil, holds, and gives way
        const int f = k.intro, half = std::min(224, 40 + f * f * 3 / 2), gain = std::min(256, 60 + f * 22) - (f > 34 ? (f - 34) * 50 : 0);
        S c = s; const int lo = std::max(s.lo, CX - half), hi = std::min(s.hi, CX + half);
        if (hi <= lo || gain <= 0) return;
        c.px += lo - s.lo; c.lo = lo; c.hi = hi;
        pic(c, kWordmark, 16, 44, gain);
        return;
    }
    daemon(s, k);
    readings(s, k);
}
int changed(Part p, const Look& a, const Look& b, Rect* out, int cap) {
    Out o{out, cap};
    if (p == PT_SCAN) {
        if (a.intro != b.intro) { if (a.intro && b.intro) o.add(Rect{16, 44, 448, 224}); else o.add(kAll); return o.n; }
        if (b.intro) return 0;
        if (a.nodes != b.nodes || a.hue != b.hue) o.add(Rect{DX, 0, DW, DH});
        else {
            if (a.rot != b.rot || a.light != b.light || a.act != b.act) o.add(kHaloBox);
            if (a.smoke != b.smoke || a.act != b.act) { o.add(Rect{85, 17, 113, 164}); o.add(Rect{279, 16, 116, 165}); }
            if (a.wave != b.wave) { o.add(Rect{92, 148, 94, 88}); o.add(Rect{295, 148, 95, 88}); }
            if (a.sigil != b.sigil || a.tip != b.tip || a.pulse != b.pulse) o.add(kChest);
        }
        for (int i = 0; i < NODES; ++i) {
            if (a.win[i] != b.win[i]) o.add(winBox(i));
            if (a.spark[i] != b.spark[i]) { if (a.spark[i]) o.add(sparkBox(i, a.spark[i])); if (b.spark[i]) o.add(sparkBox(i, b.spark[i])); }
        }
        for (int i = 0; i < 3; ++i) if (diff(a.cnt[i], b.cnt[i]) || a.hot[i] != b.hot[i]) o.add(Rect{2, ROWS_Y[i] - 20, 108, 32});
        const bool r[3] = {diff(a.chan, b.chan), diff(a.rate, b.rate), diff(a.sats, b.sats)};
        for (int i = 0; i < 3; ++i) if (r[i]) o.add(Rect{370, ROWS_Y[i] - 20, 88, 32});
        if (diff(a.find, b.find) || a.findInk != b.findInk) o.add(Rect{CX - FIND_HALF - 6, 290, 2 * FIND_HALF + 12, 19});
    } else if (p == PT_FRAME) { if (a.pulse != b.pulse) o.add(Rect{212, 269, 56, 51});
    } else if (p == PT_GAUGE) { if (a.gauge != b.gauge) o.add(Rect{221, 71, 250, 125});
    } else if (p == PT_WEB) {
        for (int i = 0; i < NODES; ++i) {
            if (a.node[i] != b.node[i]) { o.add(discBox(i)); o.add(wireBox(i)); }
            else if (a.run[i] != b.run[i]) o.add(wireBox(i));
        }
        bool f = false; for (int i = 0; i < 5; ++i) f |= diff(a.foot[i], b.foot[i]);
        if (f) o.add(Rect{26, 250, 428, 36});
    }
    return o.n;
}

// ---- the alert ----
namespace {
struct Rite { int e, rot, trace, flash, burn, letters, fire; bool why, conf; };
Rite rite(int age) {
    Rite r{};
    r.e = std::min(6, age / 80); r.rot = (6 - r.e) * 9;
    r.trace = age < 320 ? 0 : std::min(32, (age - 320) * 32 / 1360);
    r.burn = age < 1680 ? 0 : std::min(6, (age - 1680) / 80 + 1);
    r.flash = age >= 1680 && age < 2080 ? 4 - (age - 1680) / 100 : 0;
    r.letters = age < 400 ? 0 : (age - 400) / 130 + 1;
    r.why = age >= 1280; r.conf = age >= 1360; r.fire = r.burn ? age / 100 : 0;
    return r;
}
constexpr Rect kFire{184, 22, 112, 128}, kName{110, 148, 260, 36}, kWhy{140, 184, 200, 16}, kConf{180, 199, 120, 20};
}
int settledAt() { return 2200; }
int movedAlert(const Rect& r, const scanr::AlertScene& a, int was, Rect* out, int cap) {
    Out o{out, cap};
    if (a.conf != ui::CONF_HIGH) return 0;
    const Rite p = rite(was), q = rite(a.age);
    const int n = (int)strlen(a.label);
    if (p.e != q.e) { o.add(r); return o.n; }
    if (p.trace != q.trace || p.flash != q.flash || p.burn != q.burn || p.fire != q.fire) o.add(kFire);
    if (std::min(p.letters, n) != std::min(q.letters, n)) o.add(kName);
    if (p.why != q.why) o.add(kWhy);
    if (p.conf != q.conf) o.add(kConf);
    return o.n;
}
void drawAlert(S& s, const Rect& r, const scanr::AlertScene& a) {
    const Fonts& f = F();
    char up[20]; copy(up, sizeof up, a.label);
    if (a.conf != ui::CONF_HIGH) {                          // a small card: the sigil burnt in, the name, the reason
        scanr::box(s, r.x, r.y, r.w, r.h, 0); scanr::frame(s, r.x, r.y, r.w, r.h, GD); scanr::frame(s, r.x + 3, r.y + 3, r.w - 6, r.h - 6, DG);
        const int cy = r.y + r.h / 2, tx = r.x + 72;
        diamond(s, r.x + 4, cy, 3, GD); diamond(s, r.x + r.w - 5, cy, 3, GD);
        S c = s; c.lo = std::max(s.lo, r.x); c.hi = std::min(s.hi, r.x + r.w - 4); if (c.hi <= c.lo) return; c.px += c.lo - s.lo;
        pic(c, kSigilG, r.x + 8, cy - 28);
        const fontpack::Font& nf = fontpack::width(f.title, up, 1) <= r.w - 82 ? f.title : f.body;
        text(c, tx, cy, up, nf, PALE); text(c, tx, cy + 15, a.why, f.small, GD); text(c, tx, cy + 29, a.conf == ui::CONF_MED ? "MEDIUM" : "LOW", f.label, MU);
        return;
    }
    const Rite q = rite(a.age);
    const int px = 257 + 70 * q.e / 6, cy = 110 + 33 * q.e / 6, in = px * 93 / 327;
    if (q.e >= 2) scanr::disc(s, CX, cy, in, 0);
    uint16_t t[256]; haloTable(t, q.rot, [&](int) { return 60 + 29 * q.e; });
    halo(s, CX, cy, px, q.rot, t);
    // the sigil and its fire
    if (a.age >= 200) {
        const int y0 = std::max(kFire.y, s.y0), y1 = std::min(kFire.y + kFire.h, s.y0 + s.h), x0 = std::max(kFire.x, s.lo), x1 = std::min(kFire.x + kFire.w, s.hi);
        const int fr = 344 * q.burn / 6, base = q.flash * 40;
        for (int y = y0; y < y1; ++y) {
            uint16_t* o = s.px + (y - s.y0) * s.stride - s.lo; const uint8_t* fl = kFlame + (y - kFire.y) * 112 - kFire.x; const uint8_t* nz = kNoise + ((y * 2 + q.fire * 7) & 63) * 64;
            for (int x = x0; q.burn && x < x1; ++x) {
                if (!fl[x]) continue;
                const int k = std::min(360, std::max(0, nz[x & 63] * 480 / 255 - 40) + base) * fl[x] / 255 * fr >> 8;
                if (k > 0) o[x] = plus(o[x], std::min(255, 255 * k >> 8), std::min(255, 100 * k >> 8), 8 * k >> 8);
            }
            const int sy = y - 52; if (sy < 0 || sy >= 96) continue;
            const uint8_t* sg = kSigil + sy * 96 - 192;
            for (int x = std::max(x0, 192); x < std::min(x1, 288); ++x) {
                const int v = sg[x]; if (!v) continue;
                const int c = v & 7, od = v >> 3; int R, G, B;
                if (od >= q.trace) { R = 60; G = 38; B = 12; }
                else if (q.trace < 32 && od >= q.trace - 2) { R = G = B = 255; }
                else { R = 52 + (203 * q.burn) / 6; G = 235 - 17 * q.burn / 6; B = 131 - q.burn / 6; if (q.flash) { R += (255 - R) * q.flash / 4; G += (255 - G) * q.flash / 4; B += (255 - B) * q.flash / 4; } }
                const uint16_t d = o[x];
                o[x] = rgbs(((d >> 11) * 8 * (7 - c) + R * c) / 7, (((d >> 5) & 63) * 4 * (7 - c) + G * c) / 7, ((d & 31) * 8 * (7 - c) + B * c) / 7);
            }
        }
    }
    const fontpack::Font& nf = fontpack::width(f.big, up, 1) <= 196 ? f.big : fontpack::width(f.title, up, 1) <= 250 ? f.title : f.body;
    const int w = fontpack::width(nf, up, 1);
    if (q.letters < (int)strlen(up)) up[q.letters] = 0;
    text(s, CX - w / 2, 176, up, nf, PALE);
    if (q.why) text(s, CX, 195, a.why, f.small, GD, 0);
    if (q.conf) text(s, CX, 213, "HIGH", f.body, OR, 0);
}

// ---- idle ----
void drawIdle(S& s, uint32_t ms) {
    for (int y = 0; y < s.h; ++y) memset(s.px + y * s.stride, 0, (size_t)(s.hi - s.lo) * 2);
    // Fine steps, or the slow turn ticks: the ring turns in 4096ths (a quarter pixel at its rim), the light runs in 1024ths.
    const int rot = (int)(4096 - ms % 60000u * 4096u / 60000u) & 4095, head = (int)(ms % 15000u * 1024u / 15000u);
    const auto fine = [&](int (*f)(int)) { const int a = rot >> 2, q = rot & 3; return (f(a) * (4 - q) + f((a + 1) & 1023) * q) / 4; };
    uint16_t t[256];
    haloInk(t, [&](int a) {
        static const int16_t kTail[14] = {0, 110, 218, 206, 163, 118, 81, 52, 31, 17, 9, 5, 2, 0};   // from one mark ahead of the light, back
        const int d = (head + 32 - a * 32 - (rot >> 2)) & 1023, i = d >> 5, q = d & 31;
        return 122 + (i < 13 ? (kTail[i] * (32 - q) + kTail[i + 1] * q) / 32 : 0);
    });
    halo(s, Spin{fine([](int a) { return (int)scanr::icos(a); }), fine([](int a) { return (int)scanr::isin(a); }), CX, 160, (320 << 16) / 316}, 316, t);
    for (int i = 0; i < 7; ++i) {                          // embers drift off the points
        const uint32_t life = 4200 + i * 370, t0 = ms + i * 1931u, u = t0 % life, gen = t0 / life;
        const int an = (int)((gen * 389u + i * 147u) & 1023) + (int)(u * 60 / life), R = 118 + (int)(u * 40 / life);
        const int x = CX + (R * scanr::isin(an) >> 10), y = 160 - (R * scanr::icos(an) >> 10) - (int)(u * u / life * 14 / life);
        glow(s, x, y, 3, 255, 185, 80, scanr::isin((int)(u * 512 / life)) * 300 >> 10);
    }
}

}  // namespace v2em3
