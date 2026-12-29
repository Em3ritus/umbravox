// seance.cpp -- see seance.h.
#include "seance.h"
#include "seal_block.h"
#include <algorithm>
#include <cstring>

using namespace scanr;

namespace v2seance {
namespace {

constexpr int OPEN_AT = 350, OPEN_MS = 550;   // the star opens on the ring of letters
constexpr int SPELL_AT = 1000;                // the pointer rests on the first letter
constexpr int HOLD_MS = 150, FADE_MS = 500;   // after the last letter: a breath, then the letters fade
constexpr int CARD_MS = 250;                  // from the spelling's end to the card's words
constexpr int END_MS = 1500;                  // from the spelling's end to stillness (the last candle is lit)
constexpr int RUNES = 12;
// The rings turn (and a rune catches fire) in steps, the flames in finer ones: a frame between two steps repaints only the
// pointer, the letters that changed and the flames, not the whole seal. On the handheld a full frame is about 90 ms.
constexpr int FLAME_MS = 66, RING_MS = 2 * FLAME_MS;
// On a big rect even that keeps the panel busy (a step is about 115 ms), so its ring is a dial: one rune's place round as the
// pointer lands on each letter, still in between. The runes catch on the same click.
constexpr int CLICK = 1024 / 24;

uint16_t mx(uint16_t a, uint16_t b, int n, int d) { return ui::Canvas::mix(a, b, std::max(0, std::min(n, d)), d); }
int ease(int t) { t = std::max(0, std::min(1000, t)); return t < 500 ? 2 * t * t / 1000 : 1000 - 2 * (1000 - t) * (1000 - t) / 1000; }
bool letter(char c) { return c >= 'A' && c <= 'Z'; }

// The spelling: the name's letters, the time each takes, and when the last one is done.
struct Spell { char seq[20]; int n, per, done; };
Spell spell(const AlertScene& a) {
    Spell s{}; for (int i = 0; a.label[i]; i++) if (letter(a.label[i])) s.seq[s.n++] = a.label[i];
    s.per = std::min(330, 2000 / std::max(1, s.n)); s.done = SPELL_AT + s.n * s.per + HOLD_MS;
    return s;
}
// How far the pointer is on its way to letter k (1000: resting on it). It glides for 6/10 of a letter's time.
int glide(const Spell& s, int t, int k) { return k == 0 || t >= s.n * s.per ? 1000 : std::min(1000, (t - k * s.per) * 1000 / (s.per * 6 / 10)); }

struct Geom { bool big; int cx, cy, side, R, inner, lr; };
// A big rect starts from the Scan screen's own seal (188 px, centred at 153 of 320) and grows to fill its height.
Geom geom(const uieng::Rect& r, int age) {
    Geom g; const int m = std::min(r.w, r.h); g.big = m >= 260; g.cx = r.x + r.w / 2;
    const int full = std::min(m, 300), at = g.big ? ease((age - 100) * 1000 / 600) : 1000;
    g.side = 188 + (full - 188) * at / 1000; if (!g.big) g.side = full;
    const int y0 = r.h * 153 / 320, y1 = r.h / 2; g.cy = r.y + (g.big ? y0 + (y1 - y0) * at / 1000 : y1);
    g.R = g.side / 2; g.inner = g.R * 69 / 100; g.lr = g.R * 58 / 100;
    return g;
}
// The width of the ring's inside at the worse of two heights (from its centre), a little in from the edge.
int chord(int inner, int y0, int y1) { const int y = std::max(std::abs(y0), std::abs(y1)), r = inner - 1; return y >= r ? 0 : 2 * isqrt(r * r - y * y); }
// t at the largest scale up to `most` whose height is at most px and that fits the ring from dy down; at scale 1 it is cut with "..".
Line fitLine(const Card& c, const char* t, int dy, int px) {
    Line l{}; snprintf(l.text, sizeof l.text, "%s", t);
    int sc = std::max(1, px / lineH(1)); while (sc > 1 && textW(l.text, sc) > chord(c.inner, dy, dy + lineH(sc))) sc--;
    const int room = chord(c.inner, dy, dy + lineH(sc));
    for (int n = (int)strlen(l.text); textW(l.text, sc) > room && n > 0; ) { n--; l.text[n] = 0; char b[24]; snprintf(b, sizeof b, "%.*s..", std::min(n, 21), l.text); if (textW(b, sc) <= room || !n) { snprintf(l.text, sizeof l.text, "%s", n ? b : ""); break; } }
    l.scale = sc; l.w = textW(l.text, sc); l.h = lineH(sc); l.x = c.cx - l.w / 2; l.y = c.cy + dy;
    return l;
}
Card counts(const Geom& g, const AlertScene& a) {   // the card without its lines (measuring them costs: only where they show)
    Card c{}; const int lv = a.conf == ui::CONF_HIGH ? 2 : a.conf == ui::CONF_MED ? 1 : 0;
    c.cx = g.cx; c.cy = g.cy; c.inner = g.inner; c.flames = 4 * (lv + 1); c.candles = lv + 1;
    return c;
}
Card cardIn(const Geom& g, const AlertScene& a) {
    Card c = counts(g, a);
    // Heights for a 64 px ring (the 188 px seal) or a big one, shrunk with a smaller ring.
    const int k = std::min(64, g.inner);
    int y = g.big ? -18 : -24 * k / 64;
    c.line[0] = fitLine(c, a.label, y, g.big ? 48 : 24); y += c.line[0].h + (g.big ? 6 : 3);
    c.line[1] = fitLine(c, a.why, y, g.big ? 24 : 12);   y += c.line[1].h + (g.big ? 5 : 2);
    c.line[2] = fitLine(c, a.name, y, 12);
    return c;
}

// Rune k of n burning ones: spread evenly round the ring.
int burning(int k, int n) { return k * RUNES / n; }
v2theme::Rect16 square(const Geom& g) { return {(int16_t)(g.cx - g.side / 2), (int16_t)(g.cy - g.side / 2), (int16_t)g.side, (int16_t)g.side}; }

// The Scan screen's seal, its inks going from the theme's to the alert's (heat 0..1000).
void seal(S& s, const Geom& g, uint16_t edge, int heat, int lit, int turn, bool hollow) {
    ::seal::State st; st.started = true; st.liveN = RUNES; st.power = 255; st.activity = (uint8_t)(heat * 255 / 1000);
    for (int k = 0; k < RUNES; k++) st.present[k] = true;
    for (int k = 0; k < lit; k++) st.flare[k] = ::seal::FLARE_MAX;
    st.rotOuter = (uint16_t)(turn & 1023); st.rotInner = (uint16_t)(-(turn * 2 / 3) & 1023);
    v2seal::Inks k = v2seal::defaultInks(); k.ground = pal::VOID;
    k.bone = mx(k.bone, mx(edge, pal::BONE, 2, 10), heat, 1000); k.ember = mx(k.ember, mx(edge, pal::BRIGHT, 5, 10), heat, 1000);
    k.blood = mx(k.blood, edge, heat, 1000); k.ash = mx(k.ash, mx(pal::VOID, edge, 6, 10), heat, 1000); k.violet = mx(k.violet, mx(pal::VOID, edge, 6, 10), heat, 1000);
    v2seal::draw(s, square(g), st, k, hollow);
}

// A flame, three tongues one in another, `h` high and up to `w` to each side of cx (its sway adds w / 3).
void flame(Rc& r, int cx, int foot, int h, int w, int seed, int age, uint16_t edge) {
    if (h < 2 || foot < r.s.y0 || foot - h - 2 >= r.s.y0 + r.s.h || cx + w + w / 3 + 1 < r.s.lo || cx - w - w / 3 - 1 >= r.s.hi) return;
    static const uint8_t P[16] = {5, 8, 10, 11, 12, 12, 11, 11, 10, 9, 7, 6, 5, 3, 2, 1};
    const uint16_t ink[3] = {mx(pal::VOID, edge, 8, 10), mx(edge, pal::LIVE_HI, 4, 10), mx(edge, pal::BRIGHT, 8, 10)};
    static const uint8_t tall[3] = {100, 70, 38}, wide[3] = {100, 66, 34};
    for (int l = 0; l < 3; l++) {
        const int hh = h * tall[l] / 100 + (int)(anoise((uint32_t)(age / 80), (uint32_t)(seed * 3 + l)) % 3), ww = w * wide[l] / 100;
        for (int y = std::max(foot - hh, r.s.y0); y <= foot && y < r.s.y0 + r.s.h; y++) {
            const int q = (foot - y) * 256 / std::max(1, hh), hw = ww * P[std::min(15, q >> 4)] / 12;
            const int sway = isin(age * 2 / 3 + q * 2 + seed * 200) * q / 256 * w / 1024 / 3;
            afill(r, cx + sway - hw, y, 2 * hw + 1, 1, ink[l]);
        }
    }
}
uieng::Rect flameBox(int cx, int foot, int h, int w) { const int sx = w + w / 3 + 1; return {cx - sx, foot - h - 2, 2 * sx + 1, h + 3}; }

// A candle standing on `foot`, 21 cells high without its flame; lit once `since` >= 0.
constexpr int CANDLE_FLAME = 11;
int candleTop(int foot, int sc) { return foot - 19 * sc; }
void candle(Rc& r, int cx, int foot, int sc, int since, int seed, int age, uint16_t edge) {
    if (cx + 7 * sc < r.s.lo || cx - 7 * sc >= r.s.hi || foot < r.s.y0 || foot - 36 * sc >= r.s.y0 + r.s.h) return;
    const uint16_t wax = mx(pal::VOID, pal::BONE, 7, 10), shade = mx(pal::VOID, pal::BONE, 4, 10), dish = mx(pal::VOID, pal::SWEEP, 5, 10);
    const int x = cx - 3 * sc, top = candleTop(foot, sc) + 2 * sc;
    afill(r, x, top, 6 * sc, foot - 2 * sc - top, wax); afill(r, x + 4 * sc, top, 2 * sc, foot - 2 * sc - top, shade);
    afill(r, x, top - sc, 2 * sc, sc, wax); afill(r, x - sc, top + 3 * sc, sc, 5 * sc, wax); afill(r, x + 2 * sc, top, sc, 6 * sc, mx(pal::VOID, pal::BONE, 9, 10));
    afill(r, x - 2 * sc, foot - 2 * sc, 10 * sc, sc, dish); afill(r, x - sc, foot - sc, 8 * sc, sc, dish);
    afill(r, cx - sc / 2, top - 2 * sc, std::max(1, sc / 2), 2 * sc, shade);
    if (since >= 0) flame(r, cx, top - sc, CANDLE_FLAME * sc * std::min(1000, 300 + since * 5) / 1000, 3 * sc, seed, age, edge);
}
struct Stand { int x, foot, sc; };
Stand stand(const Geom& g, const Card& c, int k) {   // the level's candles, over the name
    const int sc = g.big ? 2 : 1; return {g.cx + (2 * k - c.candles + 1) * (g.big ? 23 : 12), c.line[0].y - (g.big ? 4 : 2), sc};
}
// HIGH on a wide rect: three small candles in each lower corner, beside the ring.
bool corners(const uieng::Rect& r, const Geom& g, const Card& c) { return c.candles == 3 && g.big && r.w >= g.side + 160; }
Stand corner(const uieng::Rect& r, const Geom& g, int k) { return {g.cx + (k < 3 ? -1 : 1) * (g.R + 30 + (k % 3) * 22), r.y + r.h - 28 - (k % 3) * 14, 1}; }

int flameH(const Geom& g) { return g.big ? 34 : 19; }
int flameW(const Geom& g) { return g.big ? 9 : 5; }

}  // namespace

Card card(const uieng::Rect& area, const AlertScene& a) { return cardIn(geom(area, 60000), a); }

int letterAt(const AlertScene& a, int age) {
    const Spell sp = spell(a); const int t = age - SPELL_AT; if (!sp.n || t < 0 || age >= sp.done) return -1;
    const int k = std::min(sp.n - 1, t / sp.per); return glide(sp, t, k) < 1000 ? -1 : sp.seq[k] - 'A';
}

namespace {

struct Boxes {   // up to MAX_REGIONS boxes, a slot each; more in one slot grow it
    bool any[MAX_REGIONS] = {}; uieng::Rect box[MAX_REGIONS];
    void add(int slot, const uieng::Rect& q) {
        if (!any[slot]) { any[slot] = true; box[slot] = q; return; }
        uieng::Rect& b = box[slot]; const int x1 = std::max(b.x + b.w, q.x + q.w), y1 = std::max(b.y + b.h, q.y + q.h);
        b.x = std::min(b.x, q.x); b.y = std::min(b.y, q.y); b.w = x1 - b.x; b.h = y1 - b.y;
    }
    int out(const uieng::Rect& area, uieng::Rect* o) const {   // cut to the area
        int n = 0;
        for (int b = 0; b < MAX_REGIONS; b++) if (any[b]) {
            const uieng::Rect& q = box[b]; const int x0 = std::max(q.x, area.x), y0 = std::max(q.y, area.y), x1 = std::min(q.x + q.w, area.x + area.w), y1 = std::min(q.y + q.h, area.y + area.h);
            if (x1 > x0 && y1 > y0) o[n++] = {x0, y0, x1 - x0, y1 - y0};
        }
        return n;
    }
};
enum { S_FLAMES = 0, S_MIDDLE = 8, S_LEFT = 9, S_RIGHT = 10 };   // the slots: the runes' flames 0..7, then these
// The burning runes' flames, in their own slots or all in one.
void addFlames(Boxes& b, const Geom& g, const Card& c, bool one) {
    static const uint8_t slot[RUNES] = {0, 1, 2, 2, 3, 4, 4, 5, 6, 6, 7, 0};   // the pairs side by side or one over the other share a box
    const v2seal::Sigils ring = v2seal::sigils(square(g));
    for (int k = 0; k < c.flames; k++) {
        const int q = burning(k, c.flames); b.add(one ? S_FLAMES : S_FLAMES + slot[q], flameBox(ring.x[q], ring.y[q] + ring.rs / 2, flameH(g), flameW(g)));
    }
}
uieng::Rect wick(const Stand& s) { return flameBox(s.x, candleTop(s.foot, s.sc) + s.sc, CANDLE_FLAME * s.sc, 3 * s.sc); }
uieng::Rect standing(const Stand& s) { return {s.x - 7 * s.sc, s.foot - 36 * s.sc, 14 * s.sc + 1, 36 * s.sc + 1}; }   // as candle()'s own bounds

// The pointer: its glass at x, y and its tail to tx, ty on the rim.
struct Pointer { int x, y, tx, ty, q, th; };
Pointer pointer(const Geom& g, const Spell& sp, int t) {
    const int k = t < 0 ? 0 : std::min(sp.n - 1, t / sp.per), p = t < 0 ? 1000 : ease(glide(sp, t, k));
    const int t1 = (sp.seq[k] - 'A') * 1024 / 26, t0 = k ? (sp.seq[k - 1] - 'A') * 1024 / 26 : t1; int d = (t1 - t0) & 1023; if (d > 512) d -= 1024;
    const int lift = d ? 0 : isin(p * 512 / 1000) * (g.big ? 9 : 5) / 1024;   // the same letter again: it lifts and comes back
    Pointer o; o.q = g.big ? 19 : 10; o.th = t0 + d * p / 1000;
    polarPt(g.cx, g.cy, g.lr - lift, o.th, o.x, o.y); polarPt(g.cx, g.cy, g.R * 80 / 100 - lift, o.th, o.tx, o.ty);
    return o;
}
uieng::Rect pointerBox(const Pointer& p) {
    const int m = p.q + 4, x0 = std::min(p.x - m, p.tx - 3), y0 = std::min(p.y - m, p.ty - 3), x1 = std::max(p.x + m, p.tx + 3), y1 = std::max(p.y + m, p.ty + 3);
    return {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
}
int spelled(const Spell& sp, int t) { return t < 0 || !sp.n ? 0 : std::min(sp.n, (t + sp.per * 4 / 10) / sp.per); }   // the letters that keep a glow

// The name in the middle while it is spelled: each character's place and how long ago it was said (< 0: not yet).
int nameScale(const Geom& g, const AlertScene& a) { int sc = std::max(1, (g.big ? 36 : 24) / lineH(1)); while (sc > 1 && textW(a.label, sc) > 2 * (g.lr - (g.big ? 24 : 12))) sc--; return sc; }
template <class F> void eachChar(const Geom& g, const Spell& sp, const AlertScene& a, int t, int sc, F f) {
    int x = g.cx - textW(a.label, sc) / 2, said = 0;
    for (int i = 0; a.label[i]; i++) {
        const char ch = a.label[i]; if (letter(ch)) said++;
        f(ch, x, t - (letter(ch) ? said : said + 1) * sp.per + sp.per * 4 / 10); x += charAdv(ch, sc);
    }
}
// Whether the rings turn between two ages (once the seal has opened).
bool turns(const Geom& g, const Spell& sp, int was, int age) {
    return g.big ? spelled(sp, was - SPELL_AT) != spelled(sp, age - SPELL_AT) : age / RING_MS != was / RING_MS;
}
constexpr int COOL_MS = 500;   // a letter just said cools to white

}  // namespace

int settledAt(const AlertScene& a) { return (spell(a).done + END_MS + RING_MS - 1) / RING_MS * RING_MS; }   // on a step: the rings' last

int regions(const uieng::Rect& area, const AlertScene& a, uieng::Rect* out, int cap) {
    if (cap < MAX_REGIONS) { out[0] = area; return 1; }
    const Geom g = geom(area, 60000); const Card c = cardIn(g, a); Boxes b;
    addFlames(b, g, c, false);
    for (int k = 0; k < c.candles; k++) b.add(S_MIDDLE, wick(stand(g, c, k)));
    if (corners(area, g, c)) for (int k = 0; k < 6; k++) b.add(k < 3 ? S_LEFT : S_RIGHT, wick(corner(area, g, k)));
    return b.out(area, out);
}

int moved(const uieng::Rect& area, const AlertScene& a, int was, uieng::Rect* out, int cap) {
    const int age = a.age;
    if (cap < MAX_REGIONS || was > age) { out[0] = area; return 1; }
    const bool flames = age / FLAME_MS != was / FLAME_MS;
    if (was >= settledAt(a)) return flames ? regions(area, a, out, cap) : 0;
    const Spell sp = spell(a); const Geom g = geom(area, age); Card c = counts(g, a); Boxes b;
    const bool step = turns(g, sp, was, age), opening = was < OPEN_AT + 750;   // the seal grows and takes its colour, the star opens, the letters come up
    if (opening || step) {   // the whole seal, and the flames that stand out of it
        const v2theme::Rect16 q = square(g), q0 = square(geom(area, was));
        b.add(S_FLAMES, {q.x, q.y, q.w, q.h}); b.add(S_FLAMES, {q0.x, q0.y, q0.w, q0.h}); addFlames(b, g, c, true);
    } else if (flames || (was < sp.done && age >= sp.done)) addFlames(b, g, c, false);
    if (age >= sp.done) {
        const int f = age - sp.done - CARD_MS, f0 = was - sp.done - CARD_MS;
        if (f0 < 450) b.add(S_MIDDLE, {g.cx - g.inner, g.cy - g.inner, 2 * g.inner + 1, 2 * g.inner + 1});   // the letters go, the words come
        if (sp.n && was < sp.done + FADE_MS) b.add(S_MIDDLE, pointerBox(pointer(g, sp, age - SPELL_AT)));   // its tail stands out of the glass
        else { c = cardIn(g, a); for (int k = 0; k < c.candles; k++) b.add(S_MIDDLE, wick(stand(g, c, k))); }
        if (f >= 0 && corners(area, g, c)) for (int k = 0; k < 6; k++) { const Stand q = corner(area, g, k); b.add(k < 3 ? S_LEFT : S_RIGHT, f0 < 0 ? standing(q) : wick(q)); }
    } else if (!opening && !step && sp.n) {
        const int t = age - SPELL_AT, t0 = was - SPELL_AT; const Pointer p = pointer(g, sp, t), p0 = pointer(g, sp, t0);
        if (p.x != p0.x || p.y != p0.y || p.tx != p0.tx || p.ty != p0.ty || p.th != p0.th || spelled(sp, t) != spelled(sp, t0)) { b.add(S_RIGHT, pointerBox(p)); b.add(S_RIGHT, pointerBox(p0)); }
        const int sc = nameScale(g, a);
        eachChar(g, sp, a, t, sc, [&](char ch, int x, int since) { if (since >= 0 && since - (age - was) < COOL_MS) b.add(S_MIDDLE, {x, g.cy - lineH(sc) / 2, charAdv(ch, sc), lineH(sc) + 1}); });
    }
    return b.out(area, out);
}

void draw(S& s, const uieng::Rect& area, const AlertScene& a, uint16_t edge) {
    if (area.y >= s.y0 + s.h || area.y + area.h <= s.y0) return;
    Rc r{s, area.x, area.y, area.w, area.h};
    const int age = a.age; const Geom g = geom(area, age); const Spell sp = spell(a); Card c = counts(g, a);
    const int t = age - SPELL_AT, after = age - sp.done, fade = ease(after * 1000 / FADE_MS);
    {   // the ground, but for the seal's own square (the seal paints that)
        const v2theme::Rect16 q = square(g); const int top = std::max((int)q.y, area.y), bot = std::min(q.y + q.h, area.y + area.h), x1 = area.x + area.w, y1 = area.y + area.h;
        afill(r, area.x, area.y, area.w, top - area.y, pal::VOID); afill(r, area.x, bot, area.w, y1 - bot, pal::VOID);
        afill(r, area.x, top, q.x - area.x, bot - top, pal::VOID); afill(r, q.x + q.w, top, x1 - q.x - q.w, bot - top, pal::VOID);
    }

    // The seal. Its rings turn, and come to rest with the last candle: from then on only the flames move.
    const int at = age / RING_MS * RING_MS, slow = std::max(0, std::min(at - sp.done, END_MS)), said = spelled(sp, t);
    const int turn = g.big ? std::min(at, SPELL_AT) / 5 + said * CLICK : (std::min(at, sp.done) + slow - slow * slow / (2 * END_MS)) / 5;
    const int tl = at - SPELL_AT, lit = tl < 0 ? 0 : !sp.n ? c.flames : g.big ? c.flames * said / sp.n : std::min(c.flames, c.flames * (tl + sp.per / 2) / (sp.n * sp.per));
    const int fa = age / FLAME_MS * FLAME_MS;
    S in = s;   // the seal draws through the strip, cut to the rect (its own square can be no smaller than the ring's)
    {
        const int x0 = std::max(s.lo, area.x), x1 = std::min(s.hi, area.x + area.w), y0 = std::max(s.y0, area.y), y1 = std::min(s.y0 + s.h, area.y + area.h);
        if (x1 <= x0 || y1 <= y0) return;
        in.px = s.px + (y0 - s.y0) * s.stride + (x0 - s.lo); in.y0 = y0; in.h = y1 - y0; in.lo = x0; in.hi = x1;
    }
    const int open = ease((age - OPEN_AT) * 1000 / OPEN_MS), ir = g.inner * open / 1000;
    const int fx = std::max(g.cx - in.lo, in.hi - 1 - g.cx), fy = std::max(g.cy - in.y0, in.y0 + in.h - 1 - g.cy);   // the window's farthest corner
    if (ir <= 1 || fx * fx + fy * fy >= ir * ir) seal(in, g, edge, ease(age * 1000 / 900), lit, turn, open >= 1000);   // else the glass hides it all

    // The star opens on a dark glass.
    const int nx = std::max({in.lo - g.cx, g.cx - in.hi + 1, 0}), ny = std::max({in.y0 - g.cy, g.cy - in.y0 - in.h + 1, 0});   // its nearest point
    if (ir > 1 && nx * nx + ny * ny <= (ir + 4) * (ir + 4)) {   // a rim and three discs one in another, each row written once
        const int rad[4] = {ir + (g.big ? 3 : 2), ir, ir * 2 / 3, ir / 3};
        const uint16_t ink[4] = {edge, mx(pal::VOID, edge, 1, 34), mx(pal::VOID, edge, 2, 34), mx(pal::VOID, edge, 3, 34)};
        for (int y = std::max(g.cy - rad[0], s.y0), w[4] = {-1, -1, -1, -1}; y <= g.cy + rad[0] && y < s.y0 + s.h; y++) {
            for (int k = 0; k < 4; k++) w[k] = stepRoot(rad[k] * rad[k] - (y - g.cy) * (y - g.cy), w[k]);
            for (int k = 0; k < 4 && w[k] >= 0; k++) {
                const int in1 = k < 3 ? w[k + 1] : -1;
                if (in1 < 0) { afill(r, g.cx - w[k], y, 2 * w[k] + 1, 1, ink[k]); break; }
                afill(r, g.cx - w[k], y, w[k] - in1, 1, ink[k]); afill(r, g.cx + in1 + 1, y, w[k] - in1, 1, ink[k]);
            }
        }
    }

    // The ring of letters: the ones already spelled keep a glow.
    const int lsc = std::max(1, (g.big ? 24 : 12) / lineH(1));
    const int got = said;
    if (open >= 900 && fade < 1000) for (int q = 0; q < 26; q++) {
        int x, y; polarPt(g.cx, g.cy, g.lr, q * 1024 / 26, x, y);
        if (y + lineH(lsc) < s.y0 || y - lineH(lsc) >= s.y0 + s.h) continue;
        const char ch[2] = {(char)('A' + q), 0}; bool said = false; for (int k = 0; k < got; k++) said |= sp.seq[k] == ch[0];
        const uint16_t ink = said ? mx(edge, pal::BRIGHT, 4, 10) : mx(pal::VOID, pal::BONE, 6 * std::min(1000, (age - OPEN_AT - 500) * 4), 10000);
        centered(in, x, y - lineH(lsc) / 2, ch, lsc, mx(ink, pal::VOID, fade, 1000));
    }
    // The pointer: a glass over the letter, its tail to the rim.
    if (sp.n && t > -300 && fade < 1000) {
        const Pointer p = pointer(g, sp, t); const int x = p.x, y = p.y, tx = p.tx, ty = p.ty, q = p.q; int ax, ay, bx, by;
        polarPt(x, y, q, p.th - 150, ax, ay); polarPt(x, y, q, p.th + 150, bx, by);
        const uint16_t body = mx(mx(edge, pal::BONE, 2, 10), pal::VOID, fade, 1000);
        aring(r, x, y, q, body, 255, g.big ? 4 : 2); aring(r, x, y, q + 1, mx(pal::BRIGHT, pal::VOID, fade, 1000), 255, 1);
        for (int z = 0; z <= 8; z++) aline(r, ax + (bx - ax) * z / 8, ay + (by - ay) * z / 8, tx, ty, body, 255, g.big ? 2 : 1);
    }

    const v2seal::Sigils ring = lit ? v2seal::sigils(square(g)) : v2seal::Sigils{};
    for (int k = 0; k < lit; k++) { const int q = burning(k, c.flames); flame(r, ring.x[q], ring.y[q] + ring.rs / 2, flameH(g) * (after >= 0 ? 100 : 65) / 100, flameW(g), k, fa, edge); }

    if (after < CARD_MS) {   // the name so far, in the middle of the ring
        if (open < 1000) return;
        const int sc = nameScale(g, a), y = g.cy - lineH(sc) / 2;
        eachChar(g, sp, a, t, sc, [&](char c1, int x, int since) {
            const char ch[2] = {c1, 0};
            if (since >= 0) txt(in, x, y, ch, sc, mx(pal::LIVE_HI, pal::BRIGHT, since, COOL_MS));
            else afill(r, x, y + lineH(sc) - sc, glyphW(c1, sc) - sc, 1, mx(pal::VOID, pal::BONE, 4, 10));
        });
        return;
    }
    const int f = after - CARD_MS;
    if (corners(area, g, c)) for (int k = 0; k < 6; k++) { const Stand q = corner(area, g, k); candle(r, q.x, q.foot, q.sc, f - 200 - k * 100, 30 + k, fa, edge); }
    const bool aside = g.cx - ir >= in.hi || g.cx + ir < in.lo;   // the words and their candles live on the glass
    if (aside || g.cy - ir >= in.y0 + in.h || g.cy + ir < in.y0) return;
    c = cardIn(g, a);
    const uint16_t ink[3] = {pal::BRIGHT, mx(pal::VOID, edge, f, 300), mx(pal::VOID, pal::TEXT, f - 150, 300)};
    for (int i = 0; i < 3; i++) if (c.line[i].text[0] && ink[i] != pal::VOID) txt(in, c.line[i].x, c.line[i].y, c.line[i].text, c.line[i].scale, ink[i]);
    for (int k = 0; k < c.candles; k++) { const Stand q = stand(g, c, k); candle(r, q.x, q.foot, q.sc, f - 100 - k * 220, 20 + k, fa, edge); }
}

}  // namespace v2seance
