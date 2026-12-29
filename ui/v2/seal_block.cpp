// seal_block.cpp -- see seal_block.h. The drawing follows tdisplay-coord's ui/seal_render.h (Compositor::compose) with its
// fixed 320x170 layout replaced by a seal of radius R centred in the block, every measurement scaled by R/80. The node
// sigils sit on a ring at 0.93R, half a step off the axes, sized to the room the rect leaves them.
#include "seal_block.h"
#include "draw.h"
#include "../palette.h"
#include "../runes.h"
#include <cstring>

namespace v2seal {

using scanr::S;
using v2theme::Rect16;

namespace {

// RGB565 lerp, t 0..255 (t = 255 returns b exactly).
uint16_t lerp(uint16_t a, uint16_t b, int t) {
    if (t <= 0) return a;
    if (t >= 255) return b;
    const int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31;
    const int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
    const int r = ar + (br - ar) * t / 255, g = ag + (bg - ag) * t / 255, bl = ab + (bb - ab) * t / 255;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

bool hits(const S& s, int ya, int yb) { return yb >= s.y0 && ya < s.y0 + s.h; }
bool hitsX(const S& s, int xa, int xb) { return xb >= s.lo && xa < s.hi; }
// Whether the window can hold a pixel of the circle r (1 px either way): not wholly inside it, nor wholly outside.
bool meets(const S& s, int cx, int cy, int r) {
    const int l = s.lo - cx, rt = s.hi - 1 - cx, t = s.y0 - cy, b = s.y0 + s.h - 1 - cy;
    const int nx = l > 0 ? l : rt < 0 ? -rt : 0, ny = t > 0 ? t : b < 0 ? -b : 0, fx = -l > rt ? -l : rt, fy = -t > b ? -t : b;
    return nx * nx + ny * ny <= (r + 1) * (r + 1) && (r < 2 || fx * fx + fy * fy >= (r - 1) * (r - 1));
}

// The seal's geometry in a rect: centre, radius, and the 12 sigil centres and their radius.
struct Geo {
    int cx, cy, R;
    int sx[cview::MAX_NODES], sy[cview::MAX_NODES], rs;
    int at(int v80) const { return v80 * R / 80; }   // a T-Display measurement (radius 80) at this size
};

Geo geo(const Rect16& r) {
    Geo g;
    int side = r.w < r.h ? r.w : r.h;
    if (side < MIN_SIDE) side = MIN_SIDE;
    if (side > MAX_SIDE) side = MAX_SIDE;
    g.R = (side - 4) / 2;
    g.cx = r.x + r.w / 2;
    g.cy = r.y + r.h / 2;
    // Rect side w: pixels x .. x+w-1; with w = 2R+4 the centre is x+R+2 and the ring at R leaves 2 px each side.
    const int ringR = g.R * 93 / 100;
    int ext = 0;
    for (int k = 0; k < cview::MAX_NODES; ++k) {
        scanr::polarPt(g.cx, g.cy, ringR, (2 * k + 1) * 1024 / 24, g.sx[k], g.sy[k]);
        const int dx = g.sx[k] > g.cx ? g.sx[k] - g.cx : g.cx - g.sx[k], dy = g.sy[k] > g.cy ? g.sy[k] - g.cy : g.cy - g.sy[k];
        if (dx > ext) ext = dx;
        if (dy > ext) ext = dy;
    }
    const int room = g.R + 1 - ext, want = g.at(11);
    g.rs = room < want ? room : want;
    if (g.rs < 4) g.rs = 4;
    return g;
}

// A one pixel ring of radius r: the pixels whose centre lies within half a pixel of the circle (4d^2 in [(2r-1)^2,
// (2r+1)^2)). Each row's span comes from isqrt, so the cost is the ring's own pixels. dash: only every other 3 px.
void ring(S& s, int cx, int cy, int r, uint16_t c, bool dash = false) {
    if (r <= 0 || !hits(s, cy - r - 1, cy + r + 1) || !meets(s, cx, cy, r)) return;
    const int lo = (2 * r - 1) * (2 * r - 1), hi = (2 * r + 1) * (2 * r + 1);
    const int ya = cy - r - 1 > s.y0 ? cy - r - 1 : s.y0, yb = cy + r + 1 < s.y0 + s.h - 1 ? cy + r + 1 : s.y0 + s.h - 1;
    int root = -1;                         // the inner edge, stepped from the row above
    for (int y = ya; y <= yb; y++) {
        const int dy = y - cy, d4 = 4 * dy * dy;
        if (d4 >= hi) continue;
        int dx = 0;
        if (lo > d4) dx = root = scanr::stepRoot((lo - d4) / 4, root);
        while (dx > 0 && 4 * (dx - 1) * (dx - 1) + d4 >= lo) --dx;
        while (4 * dx * dx + d4 < lo) ++dx;
        const int ay = dy < 0 ? -dy : dy;
        if (!dash) {                       // one span each side (the pixel at cx, when dx starts at 0, is the same on both)
            int de = dx;
            while (4 * de * de + d4 < hi) ++de;
            if (de > dx) { scanr::box(s, cx + dx, y, de - dx, 1, c); scanr::box(s, cx - de + 1, y, de - dx, 1, c); }
            continue;
        }
        for (; 4 * dx * dx + d4 < hi; ++dx) {
            if (((ay - dx + 256) / 3) & 1) continue;
            scanr::pt(s, cx + dx, y, c);
            if (dx) scanr::pt(s, cx - dx, y, c);
        }
    }
}

// A filled disc, row spans from isqrt (pixels with d^2 <= r^2, as scanr::disc).
void fill(S& s, int cx, int cy, int r, uint16_t c) {
    if (r < 0 || !hits(s, cy - r, cy + r) || !hitsX(s, cx - r, cx + r)) return;
    const int ya = cy - r > s.y0 ? cy - r : s.y0, yb = cy + r < s.y0 + s.h - 1 ? cy + r : s.y0 + s.h - 1;
    for (int y = ya; y <= yb; y++) {
        const int dy = y - cy, w = scanr::isqrt(r * r - dy * dy);
        scanr::box(s, cx - w, y, 2 * w + 1, 1, c);
    }
}

// The ground over r with the glow's 3 concentric discs (radii falling, gc[i + 1] inside gr[i]), each row written once: the
// same pixels as the ground box then fill() of each disc in turn.
void glowRows(S& s, const Rect16& r, int cx, int cy, const int gr[3], const uint16_t gc[4]) {
    const int ya = r.y > s.y0 ? r.y : s.y0, yb = r.y + r.h < s.y0 + s.h ? r.y + r.h : s.y0 + s.h;
    int root[3] = {-1, -1, -1};                        // each disc's half width, stepped from the row above
    for (int y = ya; y < yb; y++) {
        const int dy = y - cy;
        int lx = r.x;                                  // the left half is written up to lx
        int w[3], n = 0;
        for (int i = 0; i < 3; i++) {
            if (gr[i] < 0 || dy > gr[i] || -dy > gr[i]) break;
            w[n++] = root[i] = scanr::stepRoot(gr[i] * gr[i] - dy * dy, root[i]);
        }
        if (!n) { scanr::box(s, r.x, y, r.w, 1, gc[0]); continue; }
        for (int i = 0; i < n; i++) {                  // left: colour i up to disc i's edge
            const int to = cx - w[i];
            if (to > lx) { scanr::box(s, lx, y, to - lx, 1, gc[i]); lx = to; }
        }
        const int in = w[n - 1];                       // the innermost disc's whole span
        scanr::box(s, cx - in, y, 2 * in + 1, 1, gc[n]);
        int rx = cx + in + 1;
        for (int i = n - 1; i >= 0; i--) {             // right, inner to outer: colour i out to disc i - 1's edge (the rect's for i = 0)
            const int to = i ? cx + w[i - 1] + 1 : r.x + r.w;
            if (to > rx) { scanr::box(s, rx, y, to - rx, 1, gc[i]); rx = to; }
        }
    }
}

// A rune bitmap, scale k, centred on (cx,cy).
void glyph(S& s, int idx, int cx, int cy, int k, uint16_t c) {
    const int half = 5 * k / 2;
    if (!hits(s, cy - half, cy - half + 5 * k - 1) || !hitsX(s, cx - half, cx - half + 5 * k - 1)) return;
    const uint8_t* b = ui::runeBits(idx);
    for (int ry = 0; ry < 5; ry++)
        for (int rx = 0; rx < 5; rx++)
            if (b[ry] & (0x10 >> rx)) scanr::box(s, cx - half + rx * k, cy - half + ry * k, k, k, c);
}

// scanr::line's pixels, walked only as far as the strip: y moves one way, so the walk stops once it has left the strip's rows.
void seg(S& s, int x0, int y0, int x1, int y1, uint16_t c) {
    if (!hits(s, y0 < y1 ? y0 : y1, y0 < y1 ? y1 : y0) || !hitsX(s, x0 < x1 ? x0 : x1, x0 < x1 ? x1 : x0)) return;
    const int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = -(y1 > y0 ? y1 - y0 : y0 - y1), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    const int top = s.y0, bot = s.y0 + s.h;
    int e = dx + dy;
    for (;;) {
        if (y0 >= top && y0 < bot) scanr::pt(s, x0, y0, c);
        else if (sy > 0 ? y0 >= bot : y0 < top) return;
        if (x0 == x1 && y0 == y1) return;
        const int e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}

void star(S& s, const Geo& g, int r, int step, int rot, uint16_t c) {
    if (!hits(s, g.cy - r, g.cy + r)) return;
    int vx[7], vy[7];
    for (int k = 0; k < 7; k++) scanr::polarPt(g.cx, g.cy, r, rot + k * 1024 / 7, vx[k], vy[k]);
    for (int k = 0; k < 7; k++) seg(s, vx[k], vy[k], vx[(k + step) % 7], vy[(k + step) % 7], c);
}

uint16_t headCol(const Inks& k) { return lerp(k.ember, k.bone, 170); }

// Final form: a bright head with a fading tail running the {7/3} path (edge j runs v[3j%7] to v[(3j+3)%7]).
void trace(S& s, const Geo& g, const seal::State& st, int rot, const Inks& k) {
    const int rr = g.at(54);
    if (!hits(s, g.cy - rr - 1, g.cy + rr + 1)) return;
    const int j = (st.trace % seal::TRACE_LEN) / 1024, f = (st.trace % seal::TRACE_LEN) % 1024;
    int ax, ay, bx, by;
    scanr::polarPt(g.cx, g.cy, rr, rot + ((3 * j) % 7) * 1024 / 7, ax, ay);
    scanr::polarPt(g.cx, g.cy, rr, rot + ((3 * j + 3) % 7) * 1024 / 7, bx, by);
    const int dx = bx - ax, dy = by - ay;
    const int len = scanr::isqrt(dx * dx + dy * dy);
    const uint16_t base = lerp(k.ash, k.blood, 110 + st.power * 145 / 255);
    const int tail = g.at(8) > 2 ? g.at(8) : 2;
    for (int i = tail; i >= 1; i--) {   // tail, dimmest first
        const int ff = f - i * 1024 / (len ? len : 1);
        if (ff < 0) continue;
        scanr::pt(s, ax + dx * ff / 1024, ay + dy * ff / 1024, lerp(k.ember, base, i * 255 / (tail + 1)));
    }
    const int hx = ax + dx * f / 1024, hy = ay + dy * f / 1024;
    const uint16_t h = headCol(k), hh = lerp(k.ember, h, 128);
    scanr::pt(s, hx, hy, h);
    scanr::pt(s, hx + 1, hy, hh); scanr::pt(s, hx - 1, hy, hh); scanr::pt(s, hx, hy + 1, hh); scanr::pt(s, hx, hy - 1, hh);
}

// A spark's path: from the sigil's inner edge towards the centre, ending on the ring at 0.7R.
void sparkPath(const Geo& g, int k, int& ax, int& ay, int& bx, int& by) {
    const int dx = g.cx - g.sx[k], dy = g.cy - g.sy[k];
    const int len = scanr::isqrt(dx * dx + dy * dy);
    const int l = len ? len : 1;
    ax = g.sx[k] + dx * (g.rs + 1) / l; ay = g.sy[k] + dy * (g.rs + 1) / l;
    bx = g.cx - dx * g.at(56) / l;      by = g.cy - dy * g.at(56) / l;
}

void sparks(S& s, const Geo& g, const seal::State& st, const Inks& k) {
    const uint16_t tailC = lerp(k.blood, k.ember, 150);
    for (int i = 0; i < seal::SPARK_N; i++) {
        const seal::Spark& sp = st.sparks[i];
        const int n = sp.slot;
        if (n >= cview::MAX_NODES || !st.present[n] || st.lost[n]) continue;
        int ax, ay, bx, by;
        sparkPath(g, n, ax, ay, bx, by);
        if (!hits(s, (ay < by ? ay : by) - 3, (ay < by ? by : ay) + 3)) continue;
        const int t = sp.t;
        if (t >= 1000) {
            scanr::box(s, bx - 1, by, 3, 1, k.ember); scanr::box(s, bx, by - 1, 1, 3, k.ember);
            scanr::pt(s, bx - 1, by - 1, tailC); scanr::pt(s, bx + 1, by - 1, tailC);
            scanr::pt(s, bx - 1, by + 1, tailC); scanr::pt(s, bx + 1, by + 1, tailC);
            continue;
        }
        const int dx = bx - ax, dy = by - ay, len = scanr::isqrt(dx * dx + dy * dy);
        const int tt = len && t > 1000 / len ? t - 1000 / len : 0;   // one pixel back along the path
        scanr::pt(s, ax + dx * tt / 1000, ay + dy * tt / 1000, tailC);
        scanr::pt(s, ax + dx * t / 1000, ay + dy * t / 1000, k.ember);
    }
}

// An ember (state coordinates are the T-Display's 320x170 around (160,85)): size 1 a pixel, else a square with a one
// pixel dimmer halo. Fades with life.
void ember(S& s, const Geo& g, const seal::Ember& e, const Inks& k) {
    const int x = g.cx + (e.x - 160) * g.R / 80, y = g.cy + ((e.y >> 4) - 85) * g.R / 80;
    const int n0 = e.size < 1 ? 1 : (e.size > 3 ? 3 : e.size), n = (n0 * g.R + 40) / 80 > 0 ? (n0 * g.R + 40) / 80 : 1;
    if (!hits(s, y - 1, y + n)) return;
    const uint16_t c = lerp(k.blood, k.ember, e.life * 255 / 1000);
    if (n0 == 1) { scanr::box(s, x, y, n, n, c); return; }
    scanr::box(s, x - 1, y - 1, n + 2, n + 2, lerp(k.ash, c, 110));
    scanr::box(s, x, y, n, n, c);
}

int sigilGlyph(int k) { return k < 7 ? k * 2 : (k - 7) * 2 + 1; }   // all 12 differ

}  // namespace

Inks defaultInks() { return Inks{pal::VOID, pal::BONE, pal::LIVE_HI, pal::SWEEP, pal::DIM, pal::WITCH}; }

uint8_t activity(const scanr::ScanScene& sc) {
    int n = 0;
    for (int i = 0; sc.blips && i < sc.nBlips && n < 40; ++i)
        if (sc.now - sc.blips[i].lastSeen < 10000u) ++n;
    return (uint8_t)scanr::isqrt(n * 255 * 255 / 40);
}

void feed(Feed& f, seal::State& st, const scanr::ScanScene& sc, uint32_t nowMs) {
    cview::CoordView v;
    memset(&v, 0, sizeof v);
    v.batteryPct = -1;
    const int n = sc.sealNodes && sc.nSealNodes > 0 ? sc.nSealNodes : 0;
    v.assigned = v.linked = n > 0;
    v.nKnown = (uint8_t)(n > 255 ? 255 : n);
    bool seen[cview::MAX_NODES] = {};
    for (int i = 0; i < n; ++i) {
        const scanr::SealNode& row = sc.sealNodes[i];
        const uint8_t mac[6] = {0, 0, 0, row.id[0], row.id[1], row.id[2]};
        const int k = f.slots.slotFor(mac, row.live);
        if (k < 0 || k >= cview::MAX_NODES || seen[k]) continue;   // no free slot (or the same id twice)
        seen[k] = true;
        if (f.held[k] && memcmp(f.mac[k], mac, 6) == 0) {
            if (row.ageS < f.ageS[k]) ++f.reports[k];   // the age dropped back: a fresh report
        } else {
            memcpy(f.mac[k], mac, 6);
            f.held[k] = true;
            f.reports[k] = 0;
        }
        f.ageS[k] = row.ageS;
        cview::NodeView& nv = v.nodes[v.nNodes++];
        nv.slot = (uint8_t)k;
        memcpy(nv.mac, mac, 6);
        nv.live = row.live;
        nv.sinceReportMs = row.ageS > UINT32_MAX / 1000u ? UINT32_MAX : row.ageS * 1000u;
        nv.reports = f.reports[k];
    }
    // A node gone from the list frees its slot for a waiting one (it keeps it if it returns first).
    for (int k = 0; k < cview::MAX_NODES; ++k)
        if (f.held[k] && !seen[k]) { f.slots.slotFor(f.mac[k], false); f.held[k] = false; }
    seal::step(st, v, activity(sc), nowMs);
}

void sigilAt(const Rect16& r, int k, int& x, int& y, int& rs) {
    const Geo g = geo(r);
    const int i = k < 0 ? 0 : (k >= cview::MAX_NODES ? cview::MAX_NODES - 1 : k);
    x = g.sx[i]; y = g.sy[i]; rs = g.rs;
}

Sigils sigils(const Rect16& r) {
    const Geo g = geo(r);
    Sigils q; q.rs = g.rs;
    for (int k = 0; k < cview::MAX_NODES; ++k) { q.x[k] = g.sx[k]; q.y[k] = g.sy[k]; }
    return q;
}

void draw(S& s0, const Rect16& r, const seal::State& st, const Inks& k, bool hollow) {
    S s = v2draw::clipTo(s0, r);
    if (s.h <= 0 || s.hi <= s.lo) return;
    const Geo g = geo(r);
    const int cx = g.cx, cy = g.cy;
    const bool seek = st.seeking;
    const int act = st.power;                                      // 0..255: live nodes plus activity
    const bool dim = st.flickerDim && !seek;                       // 1..11 live: the inner works gutter
    const bool fin = st.finalForm && !seek;
    const int ro = st.rotOuter & 1023, ri = st.rotInner & 1023;

    // Ground, and the blood glow: 3 concentric discs, stronger towards the centre, growing with power.
    if (seek) scanr::box(s, r.x, r.y, r.w, r.h, k.ground);
    else {
        const int glow = 14 + act * 46 / 255;
        const int gr[3] = {g.R * 9 / 10, g.R * 6 / 10, g.R * 33 / 100};
        const uint16_t gc[4] = {k.ground, lerp(k.ground, k.blood, glow / 4), lerp(k.ground, k.blood, glow / 2), lerp(k.ground, k.blood, glow)};
        glowRows(s, r, cx, cy, gr, gc);
    }

    const uint16_t cOuter = seek ? k.ash : lerp(k.bone, k.ember, st.finMix);
    const uint16_t cDimBone = seek ? k.ash : lerp(k.ash, k.bone, 150);
    const uint16_t cStar = seek ? k.ash : lerp(k.ash, k.blood, 110 + act * 145 / 255);
    const uint16_t cStar2 = seek ? k.ash : lerp(k.ground, k.bone, 70);
    const uint16_t cInner = seek ? k.ash : lerp(k.ash, k.blood, 160);
    const uint16_t cStarD = dim ? lerp(cStar, k.ground, 190) : cStar, cStar2D = dim ? lerp(cStar2, k.ground, 190) : cStar2;
    const uint16_t cInnerD = dim ? lerp(cInner, k.ground, 190) : cInner;
    const uint16_t cRune0 = seek ? k.ash : (dim ? lerp(lerp(k.blood, k.ember, act), k.ground, 190) : lerp(k.blood, k.ember, act));
    const uint16_t cRune = fin ? k.ember : cRune0;
    const int runeK = (g.R + 40) / 80 > 1 ? (g.R + 40) / 80 : 1;

    // Does the window reach the inscription and the ticks (between 0.7R and the outer ring)? Wholly inside or outside them: no.
    const int wx = (cx - s.lo > s.hi - 1 - cx ? cx - s.lo : s.hi - 1 - cx), wy = (cy - s.y0 > s.y0 + s.h - 1 - cy ? cy - s.y0 : s.y0 + s.h - 1 - cy);
    const int near = g.at(56) - 2;
    const bool inscribed = wx * wx + wy * wy >= near * near && hitsX(s, cx - g.R, cx + g.R);

    // Outer ring pair (bone over ash), and the inscription of 24 runes turned by rotOuter.
    ring(s, cx, cy, g.R, cOuter);
    ring(s, cx, cy, g.R - 2, k.ash);
    if (hits(s, cy - g.at(71) - 6, cy + g.at(71) + 6) && inscribed)
        for (int i = 0; i < 24; i++) {
            int x, y;
            scanr::polarPt(cx, cy, g.at(71), ro + i * 1024 / 24, x, y);
            glyph(s, i, x, y, runeK, cOuter);
        }
    // Tick ring at 0.8R: 120 ticks, every 5th long, turned the other way; the ring at 0.7R.
    const int rt = g.at(64), tl = g.at(6), ts = g.at(3);
    ring(s, cx, cy, rt, k.ash);
    if (hits(s, cy - rt, cy + rt) && inscribed)
        for (int i = 0; i < 120; i++) {
            const int a = ri + i * 1024 / 120, len = (i % 5 == 0) ? tl : ts;
            const int c = scanr::icos(a), ya = cy - rt * c / 1024, yb = cy - (rt - len) * c / 1024;
            if (!hits(s, ya < yb ? ya : yb, ya < yb ? yb : ya)) continue;
            const int n = scanr::isin(a), xa = cx + rt * n / 1024, xb = cx + (rt - len) * n / 1024;
            if (!hitsX(s, xa < xb ? xa : xb, xa < xb ? xb : xa)) continue;
            int x0, y0, x1, y1;
            scanr::polarPt(cx, cy, rt, a, x0, y0);
            scanr::polarPt(cx, cy, rt - len, a, x1, y1);
            seg(s, x0, y0, x1, y1, (i % 5 == 0) ? cDimBone : k.ash);
        }
    ring(s, cx, cy, g.at(56), k.ash);
    if (!hollow) {
    // Heptagram: {7/2} bone, faint, under {7/3} blood.
    star(s, g, g.at(54), 2, ri / 4, cStar2D);
    star(s, g, g.at(54), 3, ri / 4, cStarD);
    if (fin) trace(s, g, st, ri / 4, k);
    // Inner ring and its 12 runes.
    const int rIn = g.at(26);
    ring(s, cx, cy, rIn, fin ? lerp(k.blood, k.ember, 220) : cInnerD);
    if (hits(s, cy - rIn, cy + rIn))
        for (int i = 0; i < 12; i++) {
            int x, y;
            scanr::polarPt(cx, cy, g.at(21), ri + i * 1024 / 12, x, y);
            glyph(s, i + 4, x, y, runeK, cRune);
        }
    if (fin && hits(s, cy - rIn - 2, cy + rIn + 2)) {   // hot spot circling the inner ring (one turn in 1.2 s)
        const int a = (int)((st.lastMs % 1200u) * 1024u / 1200u);
        int x, y;
        for (int j = 3; j >= 0; j--) {
            scanr::polarPt(cx, cy, rIn, a - j * 14, x, y);
            scanr::pt(s, x, y, j ? lerp(k.ember, headCol(k), 255 - j * 60) : headCol(k));
        }
        scanr::polarPt(cx, cy, rIn, a, x, y);
        scanr::box(s, x - 1, y - 1, 3, 3, headCol(k));
    }

    if (!seek) {
        sparks(s, g, st, k);
        // Core: radius and colour follow power; pulses (~1 s) once there is some power; dims with the flicker.
        const int ph = (int)((st.lastMs >> 1) & 511u);
        const int rc = g.at(2 + act / 40) + (act >= 40 && ph < 256 ? 1 : 0), halo = rc + g.at(3);
        if (hits(s, cy - halo, cy + halo)) {
            if (act > 40) ring(s, cx, cy, halo, dim ? lerp(k.ash, k.ground, 190) : lerp(k.ash, k.blood, 180));
            const uint16_t cc = lerp(k.blood, k.ember, act);
            fill(s, cx, cy, rc, dim ? lerp(cc, k.ground, 190) : cc);
        }
        for (int i = 0; i < seal::EMBER_N; i++)
            if (st.embers[i].life) ember(s, g, st.embers[i], k);
    } else {
        const char* t = "SEEKING";
        const int w = scanr::textW(t, 1), x = cx - w / 2, y = cy + g.at(40) - 4;
        if (hits(s, y - 2, y + 9)) {
            scanr::box(s, x - 3, y - 2, w + 6, 11, k.ground);
            scanr::txt(s, x, y, t, 1, k.ash);
        }
    }

    }   // !hollow

    // Node sigils (last, over the rings and embers): a rune in a small circle on violet. Lit ember on a fresh report,
    // bone when live, ash and dashed when quiet (lost, absent, or seeking).
    for (int n = 0; n < cview::MAX_NODES; n++) {
        const int x = g.sx[n], y = g.sy[n];
        if (!hits(s, y - g.rs - 1, y + g.rs + 1) || !hitsX(s, x - g.rs - 1, x + g.rs + 1)) continue;
        const bool lit = st.present[n] && !st.lost[n] && !seek;
        const uint16_t c = lit ? lerp(k.bone, k.ember, st.flare[n] * 255 / seal::FLARE_MAX) : k.ash;
        fill(s, x, y, g.rs - 1, k.violet);
        ring(s, x, y, g.rs, c, !lit);
        glyph(s, sigilGlyph(n), x, y, g.rs >= 9 ? 2 : 1, c);
    }
}

}  // namespace v2seal
