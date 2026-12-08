// Host test for ui/alert_fx.h's drawing core: the 2x video rect and every transition built so far (kFx).
// The harness is what each later transition must pass: the end frames are the video / black, nothing is drawn outside
// the rect, a strip or column window draws exactly what the whole frame has there (draw depends on Play only), and the
// same Play gives the same pixels. Each transition task appends its Fx to kFx.
#include "../ui/alert_fx.h"
#include "../ui/palette.h"
#include "../ui/canvas.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

constexpr int W = 480, H = 320;
constexpr uint16_t MARK = 0xA5A5, SENT = 0xF81F;
using Fb = std::vector<uint16_t>;
using alertfx::Fx;

static const Fx kFx[] = {alertfx::FX_CUT, alertfx::FX_BLEED, alertfx::FX_GIBSON, alertfx::FX_RUNERAIN, alertfx::FX_HEXDECODE,
                         alertfx::FX_CASCADE, alertfx::FX_TUBE};

// A 2-frame 16-colour clip, w x h, with the sentinel as palette entry 15 and every entry unlike VOID.
struct Clip {
    std::vector<uint8_t> px, pal; scanr::RadarVideo v;
    Clip(int w, int h, bool grey) {
        px.assign((size_t)((w * h + 1) / 2) * 2, 0);
        for (int f = 0; f < 2; f++) for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            const size_t i = (size_t)f * w * h + (size_t)y * w + x;   // frames of odd size still pack back to back by pixel
            const uint8_t g = (uint8_t)((x * 3 + y * 5 + f) & 15);
            if (i & 1) px[i >> 1] = (uint8_t)((px[i >> 1] & 0xF0) | g); else px[i >> 1] = (uint8_t)((px[i >> 1] & 0x0F) | (g << 4));
        }
        for (int g = 0; g < 16; g++) { const uint16_t c = g == 15 ? SENT : (uint16_t)(0x0841 * (g + 1)); pal.push_back(c & 255); pal.push_back(c >> 8); }
        v = scanr::RadarVideo{w, h, 2, 10, px.data(), grey ? nullptr : pal.data()};
    }
};

static void render(Fb& fb, const alertfx::Play& p, bool whole = true) {
    scanr::S s(fb.data(), W, 0, H);
    (void)whole; alertfx::draw(s, p);
}
static Fb blank() { return Fb((size_t)W * H, MARK); }
static Fb stripped(const alertfx::Play& p, int nstrips, int lo, int hi) {   // four strips, or a column window
    Fb out = blank(); const int sh = H / nstrips;
    for (int k = 0; k < nstrips; k++) {
        Fb buf((size_t)(hi - lo) * sh, MARK);
        for (int y = 0; y < sh; y++) for (int x = lo; x < hi; x++) buf[(size_t)y * (hi - lo) + (x - lo)] = out[(size_t)(k * sh + y) * W + x];
        scanr::S s(buf.data(), W, k * sh, sh, lo, hi);
        alertfx::draw(s, p);
        for (int y = 0; y < sh; y++) for (int x = lo; x < hi; x++) out[(size_t)(k * sh + y) * W + x] = buf[(size_t)y * (hi - lo) + (x - lo)];
    }
    return out;
}
// Strips at the given row boundaries (odd ones split a 2x2 cell between two strips; one is a single row).
static Fb strippedAt(const alertfx::Play& p, const int* cuts, int ncuts) {
    Fb out = blank();
    for (int k = 0; k + 1 < ncuts; k++) {
        const int y0 = cuts[k], sh = cuts[k + 1] - cuts[k];
        Fb buf((size_t)W * sh, MARK);
        scanr::S s(buf.data(), W, y0, sh);
        alertfx::draw(s, p);
        for (int y = 0; y < sh; y++) for (int x = 0; x < W; x++) out[(size_t)(y0 + y) * W + x] = buf[(size_t)y * W + x];
    }
    return out;
}
static Fb rectOnly(const scanr::RadarVideo& v, const uieng::Rect& a, uint32_t ms) {
    Fb fb = blank(); scanr::S s(fb.data(), W, 0, H); scanr::videoRectInto(s, v, ms, a); return fb;
}
// The rect's part on the panel (a rect may lie partly off it).
static void onPanel(const uieng::Rect& a, int& x0, int& y0, int& x1, int& y1) {
    x0 = a.x < 0 ? 0 : a.x; y0 = a.y < 0 ? 0 : a.y;
    x1 = a.x + a.w > W ? W : a.x + a.w; y1 = a.y + a.h > H ? H : a.y + a.h;
}
static bool anyEq(const Fb& fb, const uieng::Rect& a, uint16_t c) {
    int x0, y0, x1, y1; onPanel(a, x0, y0, x1, y1);
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) if (fb[(size_t)y * W + x] == c) return true;
    return false;
}
static bool allEq(const Fb& fb, const uieng::Rect& a, uint16_t c) {
    int x0, y0, x1, y1; onPanel(a, x0, y0, x1, y1);
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) if (fb[(size_t)y * W + x] != c) return false;
    return true;
}
static int countEq(const Fb& fb, const uieng::Rect& a, uint16_t c) {
    int x0, y0, x1, y1, n = 0; onPanel(a, x0, y0, x1, y1);
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) n += fb[(size_t)y * W + x] == c;
    return n;
}
static bool outsideIsMark(const Fb& fb, const uieng::Rect& a) {
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        const bool in = x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h;
        if (!in && fb[(size_t)y * W + x] != MARK) return false;
    }
    return true;
}

static void testVideoRect() {
    pal::setTheme(0);
    const uieng::Rect a{96, 44, 288, 228};
    Clip c(144, 114, false), g(144, 114, true);
    // 2x: every source pixel covers its 2x2 cell, palette as is.
    Fb fb = rectOnly(c.v, a, 0);
    bool ok = true;
    for (int y = 0; y < a.h && ok; y++) for (int x = 0; x < a.w; x++) {
        const int sx = x >> 1, sy = y >> 1; const int gl = (sx * 3 + sy * 5) & 15;   // ms 0 = frame 0
        const uint16_t want = gl == 15 ? SENT : (uint16_t)(0x0841 * (gl + 1));
        if (fb[(size_t)(a.y + y) * W + a.x + x] != want) { ok = false; break; }
    }
    expect(ok, "video_rect_2x: each source pixel covers its 2x2 cell (palette)");
    expect(outsideIsMark(fb, a), "video_rect_2x: nothing drawn outside the rect");
    // frame follows the clock: 10 fps, 100 ms = frame 1
    Fb f1 = rectOnly(c.v, a, 100);
    expect(f1[(size_t)a.y * W + a.x] == (uint16_t)(0x0841 * (((0 + 0 + 1) & 15) + 1)), "video_rect_2x: frame from the clock");
    // grey in the theme's colours
    Fb gf = rectOnly(g.v, a, 0);
    const int gl = (5 * 3 + 7 * 5) & 15;
    expect(gf[(size_t)(a.y + 15) * W + a.x + 10] == ui::Canvas::mix(pal::VOID, pal::BRIGHT, gl, 15), "video_rect_2x: grey video in the theme's colours");
    // mask: only the cells whose byte is non-zero
    const int cw = a.w / 2, ch = a.h / 2;
    std::vector<uint8_t> m((size_t)cw * ch);
    for (int y = 0; y < ch; y++) for (int x = 0; x < cw; x++) m[(size_t)y * cw + x] = ((x + y) & 1) ? 1 : 0;
    Fb mf = blank(); { scanr::S s(mf.data(), W, 0, H); scanr::videoRectInto(s, c.v, 0, a, m.data(), cw); }
    ok = true;
    for (int y = 0; y < a.h && ok; y++) for (int x = 0; x < a.w; x++) {
        const uint16_t got = mf[(size_t)(a.y + y) * W + a.x + x];
        const uint16_t want = m[(size_t)(y >> 1) * cw + (x >> 1)] ? fb[(size_t)(a.y + y) * W + a.x + x] : MARK;
        if (got != want) { ok = false; break; }
    }
    expect(ok, "video_rect_mask: masked-off cells stay as they were");
}

static void testFx(Fx fx, bool out, int t, const uieng::Rect& a, const Clip& c, const char* tag) {
    alertfx::Play p{a, &c.v, 0, fx, out, t, (uint32_t)t, 12345u};
    std::string n = std::string(alertfx::fxName(fx)) + (out ? " out " : " in ") + std::to_string(t) + " " + tag;
    Fb whole = blank(); render(whole, p);
    expect(outsideIsMark(whole, a), "fx_stays_in_rect " + n);
    expect(stripped(p, 4, 0, W) == whole, "fx_strips_match rows " + n);
    { static const int cuts[] = {0, 1, 37, 38, 101, 159, 160, 233, 319, 320};
      expect(strippedAt(p, cuts, 10) == whole, "fx_strips_match odd rows " + n); }
    { int cuts16[H / 16 + 1]; for (int i = 0; i <= H / 16; i++) cuts16[i] = i * 16;   // the firmware's strips
      expect(strippedAt(p, cuts16, H / 16 + 1) == whole, "fx_strips_match 16-row strips " + n); }
    { // column window: compare only the window's columns
        Fb cw = stripped(p, 4, 37, 301); bool ok = true;
        for (int y = 0; y < H && ok; y++) for (int x = 37; x < 301; x++) if (cw[(size_t)y * W + x] != whole[(size_t)y * W + x]) { ok = false; break; }
        expect(ok, "fx_strips_match columns " + n);
    }
    Fb again = blank(); render(again, p);
    expect(again == whole, "fx_deterministic " + n);
    const Fb vid = rectOnly(c.v, a, 0);
    if (!out && t == 1024) expect(whole == vid, "fx_in_end_is_video " + n);
    if (out && t == 0) expect(whole == vid, "fx_out_start_is_video " + n);
    if (!out && t == 0) expect(!anyEq(whole, a, SENT), "fx_in_start_hides_video " + n);
    if (out && t == 1024) expect(allEq(whole, a, pal::VOID), "fx_out_end_black " + n);
}

// Bleed: a real pour (blood and the picture both on screen mid-way), each cell tested only against its column's drips.
static void testBleed(const uieng::Rect& a, const Clip& c) {
    const alertfx::Ink k = alertfx::inkFor(alertfx::FX_BLEED, 0);
    alertfx::Play p{a, &c.v, 0, alertfx::FX_BLEED, false, 512, 600, 99u, 1200};
    Fb fb = blank();
#if !defined(ARDUINO)
    alertfx::dbg::dripTests = 0;
#endif
    render(fb, p);
#if !defined(ARDUINO)
    const uint32_t cells = (uint32_t)((a.w + 1) / 2) * (uint32_t)((a.h + 1) / 2);
    const uint32_t bound = cells + (uint32_t)alertfx::kBleedDrips * (uint32_t)alertfx::kBleedDripCols;
    printf("       bleed drip tests %u (bound %u, naive %u)\n", (unsigned)alertfx::dbg::dripTests, (unsigned)bound, (unsigned)(cells * alertfx::kBleedDrips));
    expect(alertfx::dbg::dripTests > 0 && alertfx::dbg::dripTests <= bound, "bleed_drip_cost: cells + drips x columns, not cells x drips");
#endif
    expect(anyEq(fb, a, SENT), "bleed in 512: the picture shows behind the front");
    expect(anyEq(fb, a, k.c[alertfx::ink::BLEED_BLOOD]), "bleed in 512: blood on screen");
    expect(anyEq(fb, a, k.c[alertfx::ink::BLEED_GLOSS]), "bleed in 512: a glossy edge");
    expect(anyEq(fb, a, pal::VOID), "bleed in 512: dark ahead of the pour");
    p.out = true; fb = blank(); render(fb, p);
    expect(anyEq(fb, a, SENT) && anyEq(fb, a, k.c[alertfx::ink::BLEED_CLOT]), "bleed out 512: the second pour drowns the top, the picture below");
    // splatter darkens with ms: the same frame later in time has fewer fresh-blood pixels
    alertfx::Play e{a, &c.v, 0, alertfx::FX_BLEED, false, 700, 820, 99u, 1200}, l = e; l.ms = 2400; l.len = 3000;
    Fb fe = blank(), fl = blank(); render(fe, e); render(fl, l);
    expect(countEq(fl, a, k.c[alertfx::ink::BLEED_CLOT]) > countEq(fe, a, k.c[alertfx::ink::BLEED_CLOT]), "bleed splatter dries darker with ms");
}

// Gibson: the pager's window and box, and a real city (grid, neon) before the flood.
static void testGibson(const uieng::Rect& a, const Clip& c) {
    const alertfx::Ink k = alertfx::inkFor(alertfx::FX_GIBSON, 0);
    auto at = [&](bool out, uint32_t ms, uint32_t len) {
        return alertfx::Play{a, &c.v, 0, alertfx::FX_GIBSON, out, (int)(ms * 1024 / len), ms, 7u, len};
    };
    expect(alertfx::gibsonPagerShown(at(false, 600, 1200)) && alertfx::gibsonPagerShown(at(false, 900, 1200)), "gibson_pager_window: shown at 600 and 900 ms");
    expect(!alertfx::gibsonPagerShown(at(false, 590, 1200)) && !alertfx::gibsonPagerShown(at(false, 940, 1200)), "gibson_pager_window: hidden at 590 and 940 ms");
    bool anyOut = false;
    for (uint32_t ms = 0; ms <= 1200; ms += 10) anyOut |= alertfx::gibsonPagerShown(at(true, ms, 1200));
    expect(!anyOut, "gibson_pager_window: never on the way out");
    bool shortShown = false;
    for (uint32_t ms = 0; ms <= 400; ms += 5) shortShown |= alertfx::gibsonPagerShown(at(false, ms, 400));
    expect(shortShown, "gibson_pager_window: clamped inside a 400 ms in");
    uieng::Rect box{0, 0, 0, 0};
    const bool has = alertfx::gibsonPagerBox(at(false, 700, 1200), box);
    expect(has && box.w > 2 && box.h > 2, "gibson_pager_drawn: the pager has a box at 700 ms");
    Fb f7 = blank(); render(f7, at(false, 700, 1200));
    Fb f10 = blank(); render(f10, at(false, 1000, 1200));
    expect(has && anyEq(f7, box, k.c[alertfx::ink::GIBSON_PAGER]), "gibson_pager_drawn: amber inside the pager's box at 700 ms");
    expect(has && !anyEq(f10, box, k.c[alertfx::ink::GIBSON_PAGER]), "gibson_pager_drawn: none there at 1000 ms");
    Fb f3 = blank(); render(f3, at(false, 360, 1200));
    expect(anyEq(f3, a, k.c[alertfx::ink::GIBSON_GRID]) && !anyEq(f3, a, SENT), "gibson in 30%: the grid, no picture yet");
    int neon = 0; for (int i = 0; i < 5; i++) neon += anyEq(f3, a, k.c[alertfx::ink::GIBSON_NEON0 + i]) ? 1 : 0;
    expect(neon >= 3, "gibson in 30%: towers in at least three neon colours");
    Fb fo = blank(); render(fo, at(true, 300, 1200));
    int neonOut = 0; for (int i = 0; i < 5; i++) neonOut += anyEq(fo, a, k.c[alertfx::ink::GIBSON_NEON0 + i]) ? 1 : 0;
    expect(anyEq(fo, a, SENT) && neonOut >= 2, "gibson out 25%: the picture shrinks into the city");
}

// Rune rain: the overlay's heads are exactly one of the 16 runes of ui/runes.h (2 px a cell) in sweepHi, the trail in sweep.
static void testRuneRain(const uieng::Rect& a, const Clip& c) {
    const alertfx::Ink k = alertfx::inkFor(alertfx::FX_RUNERAIN, 0);
    expect(k.c[alertfx::ink::RUNERAIN_RUNE] == pal::SWEEP && k.c[alertfx::ink::RUNERAIN_HEAD] == pal::SWEEP_HI, "ink runerain: sweep and sweepHi");
    for (int out = 0; out < 2; out++) {
        Fb fb = blank(); render(fb, alertfx::Play{a, &c.v, 0, alertfx::FX_RUNERAIN, out != 0, 512, 600, 99u, 1200});
        expect(anyEq(fb, a, k.c[alertfx::ink::RUNERAIN_RUNE]) && anyEq(fb, a, k.c[alertfx::ink::RUNERAIN_HEAD]),
               std::string("runerain ") + (out ? "out" : "in") + " 512: rune trail in sweep, heads in sweepHi");
        expect(anyEq(fb, a, SENT) && anyEq(fb, a, pal::VOID), std::string("runerain ") + (out ? "out" : "in") + " 512: video and dark both on screen");
        bool found = false;
        for (int col = 0; col < a.w / 12 && !found; col++) for (int oy = 0; oy + 10 <= a.h && !found; oy++) for (int r = 0; r < ui::RUNE_N && !found; r++) {
            const uint8_t* g = ui::runeBits(r); bool ok = true;
            for (int y = 0; y < 10 && ok; y++) for (int x = 0; x < 10; x++) {
                const bool bit = (g[y / 2] >> (ui::RUNE_S - 1 - x / 2)) & 1;
                const bool head = fb[(size_t)(a.y + oy + y) * W + a.x + col * 12 + 1 + x] == k.c[alertfx::ink::RUNERAIN_HEAD];
                if (bit != head) { ok = false; break; }
            }
            found = ok;
        }
        expect(found, std::string("runerain_uses_runes ") + (out ? "out" : "in") + ": a head glyph is exactly one of the 16 runes");
    }
}

// Hex decode: at t = 512 about half the 16 px cells show the video, the rest hex digits in live (lit ones in liveHi).
static void testHexDecode(const uieng::Rect& a, const Clip& c) {
    const alertfx::Ink k = alertfx::inkFor(alertfx::FX_HEXDECODE, 0);
    expect(k.c[alertfx::ink::HEXDECODE_DIGIT] == pal::LIVE && k.c[alertfx::ink::HEXDECODE_LIT] == pal::LIVE_HI, "ink hexdecode: live and liveHi");
    Fb fb = blank(); render(fb, alertfx::Play{a, &c.v, 0, alertfx::FX_HEXDECODE, false, 512, 600, 99u, 1200});
    const Fb vid = rectOnly(c.v, a, 0);
    int cells = 0, video = 0, digits = 0;
    for (int cy = 0; cy < a.h / 16; cy++) for (int cx = 0; cx < a.w / 16; cx++) {
        bool same = true, dig = false;
        for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
            const size_t i = (size_t)(a.y + cy * 16 + y) * W + a.x + cx * 16 + x;
            same &= fb[i] == vid[i]; dig |= fb[i] == k.c[alertfx::ink::HEXDECODE_DIGIT] || fb[i] == k.c[alertfx::ink::HEXDECODE_LIT];
        }
        ++cells; video += same; digits += !same && dig;
    }
    printf("       hexdecode 512: %d of %d cells video, %d digit cells\n", video, cells, digits);
    expect(video * 100 >= cells * 40 && video * 100 <= cells * 60, "hexdecode_cells: 40..60% of the cells show the video at t 512");
    expect(digits == cells - video, "hexdecode_cells: every other cell shows hex digits in live");
}

// Cascade: chunks of picture fall into place with a lit edge while in flight; the rest is still dark.
static void testCascade(const uieng::Rect& a, const Clip& c) {
    const alertfx::Ink k = alertfx::inkFor(alertfx::FX_CASCADE, 0);
    expect(k.c[alertfx::ink::CASCADE_EDGE] == pal::EDGE_LIT, "ink cascade: edgeLit");
    for (int out = 0; out < 2; out++) {
        Fb fb = blank(); render(fb, alertfx::Play{a, &c.v, 0, alertfx::FX_CASCADE, out != 0, 512, 600, 99u, 1200});
        expect(anyEq(fb, a, k.c[alertfx::ink::CASCADE_EDGE]) && anyEq(fb, a, SENT) && anyEq(fb, a, pal::VOID),
               std::string("cascade ") + (out ? "out" : "in") + " 512: chunks in flight (lit edge), settled picture, dark");
    }
}

// Tube: a line first, then the picture opens; out closes to a line and a dot.
static void testTube(const uieng::Rect& a, const Clip& c) {
    const alertfx::Ink k = alertfx::inkFor(alertfx::FX_TUBE, 0);
    expect(k.c[alertfx::ink::TUBE_LINE] == pal::BRIGHT && k.c[alertfx::ink::TUBE_GLOW] == pal::ICE, "ink tube: bright and ice");
    auto rowsWith = [&](const Fb& fb, uint16_t col) { int n = 0; for (int y = a.y; y < a.y + a.h; y++) { bool h = false; for (int x = a.x; x < a.x + a.w; x++) h |= fb[(size_t)y * W + x] == col; n += h; } return n; };
    Fb f1 = blank(); render(f1, alertfx::Play{a, &c.v, 0, alertfx::FX_TUBE, false, 200, 240, 99u, 1200});
    expect(!anyEq(f1, a, SENT) && rowsWith(f1, pal::BRIGHT) >= 1 && rowsWith(f1, pal::BRIGHT) <= 6, "tube in 200: a thin bright line, no picture yet");
    Fb f2 = blank(); render(f2, alertfx::Play{a, &c.v, 0, alertfx::FX_TUBE, false, 700, 820, 99u, 1200});
    expect(anyEq(f2, a, SENT) && anyEq(f2, a, pal::VOID), "tube in 700: the picture open between dark bands");
    Fb f3 = blank(); render(f3, alertfx::Play{a, &c.v, 0, alertfx::FX_TUBE, true, 940, 750, 99u, 800});
    expect(!anyEq(f3, a, SENT) && anyEq(f3, a, pal::BRIGHT), "tube out 940: only the dot is left");
    int lit = 0; for (int y = a.y; y < a.y + a.h; y++) for (int x = a.x; x < a.x + a.w; x++) lit += f3[(size_t)y * W + x] != pal::VOID;
    expect(lit > 0 && lit < 400, "tube out 940: a small dot (" + std::to_string(lit) + " px)");
}

// Bleed's hold overlay (Task 4 ruling 2): over the plain video during the first kHoldDryMs of the hold, a few drops in
// red-derived shades that darken and shrink away; nothing from then on, and nothing for any other transition.
static Fb held(const alertfx::Play& p, const Clip& c, int nstrips = 1) {
    Fb fb = rectOnly(c.v, p.area, p.videoMs);
    const int sh = H / nstrips;
    for (int k = 0; k < nstrips; k++) {
        Fb buf((size_t)W * sh);
        memcpy(buf.data(), fb.data() + (size_t)k * sh * W, buf.size() * 2);
        scanr::S s(buf.data(), W, k * sh, sh);
        alertfx::holdOverlay(s, p);
        memcpy(fb.data() + (size_t)k * sh * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
static void testHoldOverlay(const uieng::Rect& a, const Clip& c) {
    const alertfx::Ink k = alertfx::inkFor(alertfx::FX_BLEED, 0);
    const uint16_t blood = k.c[alertfx::ink::BLEED_BLOOD], clot = k.c[alertfx::ink::BLEED_CLOT];
    const uint16_t shades[] = {blood, clot, ui::Canvas::mix(clot, blood, 1, 2), ui::Canvas::mix(clot, pal::VOID, 1, 4),
                               ui::Canvas::mix(clot, pal::VOID, 1, 2), ui::Canvas::mix(clot, pal::VOID, 3, 4)};
    const Fb plain = rectOnly(c.v, a, 0);
    auto at = [&](alertfx::Fx fx, uint32_t ms) { return alertfx::Play{a, &c.v, 0, fx, false, 1024, ms, 99u, 1200}; };
    auto diff = [&](const Fb& f, bool& onlyRed) {
        int n = 0; onlyRed = true;
        for (size_t i = 0; i < f.size(); i++) if (f[i] != plain[i]) {
            ++n; bool red = false; for (uint16_t s : shades) red |= f[i] == s; onlyRed &= red;
        }
        return n;
    };
    bool red0 = false, red1 = false, redX = false;
    const int n0 = diff(held(at(alertfx::FX_BLEED, 0), c), red0), n1 = diff(held(at(alertfx::FX_BLEED, 1000), c), red1);
    expect(n0 > 0 && red0, "hold_overlay bleed ms 0: splatter over the video, every changed pixel a red-derived shade (" + std::to_string(n0) + ")");
    expect(n1 < n0 && red1, "hold_overlay bleed ms 1000: less of it, still red-derived (" + std::to_string(n1) + ")");
    expect(diff(held(at(alertfx::FX_BLEED, alertfx::kHoldDryMs), c), redX) == 0 && diff(held(at(alertfx::FX_BLEED, 4000), c), redX) == 0,
           "hold_overlay bleed from kHoldDryMs on: the plain video");
    expect(diff(held(at(alertfx::FX_GIBSON, 0), c), redX) == 0 && diff(held(at(alertfx::FX_CUT, 0), c), redX) == 0, "hold_overlay: nothing for gibson or cut");
    {   // the handover (controller ruling): the in at t=1023 keeps its splatter at full size, and the hold's overlay at ms 0
        // draws the same spots in the same shades: every pixel the overlay lays over the video is the in's last frame's pixel
        const Fb in = [&] { Fb f = blank(); render(f, alertfx::Play{a, &c.v, 0, alertfx::FX_BLEED, false, 1023, 1200, 99u, 1200}); return f; }();
        const Fb hold = held(at(alertfx::FX_BLEED, 0), c);
        int laid = 0, same = 0;
        for (size_t i = 0; i < hold.size(); i++) if (hold[i] != plain[i]) { ++laid; same += hold[i] == in[i]; }
        expect(laid > 0 && same == laid, "hold_overlay bleed: the in at t 1023 and the overlay at ms 0 share their splatter (" + std::to_string(same) + "/" + std::to_string(laid) + ")");
        Fb end = blank(); render(end, alertfx::Play{a, &c.v, 0, alertfx::FX_BLEED, false, 1024, 1200, 99u, 1200});
        expect(end == rectOnly(c.v, a, 0), "hold_overlay bleed: the in at t 1024 is still the plain video");
    }
    for (uint32_t ms : {0u, 400u, 1200u}) {
        const Fb whole = held(at(alertfx::FX_BLEED, ms), c), strips = held(at(alertfx::FX_BLEED, ms), c, 20);
        expect(whole == strips, "hold_overlay bleed ms " + std::to_string(ms) + ": 16-row strips equal the whole frame");
    }
}

int main() {
    printf("alert_fx\n");
    testVideoRect();
    pal::setTheme(0);
    // inset, full panel, odd-sized, partly off the panel (bottom right, top left)
    const uieng::Rect rects[5] = {{96, 44, 288, 228}, {0, 0, 480, 320}, {97, 45, 287, 227}, {300, 200, 288, 228}, {-41, -29, 288, 228}};
    Clip clips[5] = {Clip(144, 114, false), Clip(240, 160, false), Clip(143, 113, false), Clip(144, 114, false), Clip(144, 114, false)};
    const char* tags[5] = {"inset", "full", "odd", "offpanel-br", "offpanel-tl"};
    const int ts[] = {0, 128, 512, 896, 1024};
    for (Fx fx : kFx) for (int r = 0; r < 5; r++) for (int out = 0; out < 2; out++) for (int t : ts)
        testFx(fx, out != 0, t, rects[r], clips[r], tags[r]);
    testBleed(rects[1], clips[1]);
    testGibson(rects[1], clips[1]);
    testRuneRain(rects[1], clips[1]);
    testHexDecode(rects[1], clips[1]);
    testCascade(rects[1], clips[1]);
    testTube(rects[1], clips[1]);
    testHoldOverlay(rects[1], clips[1]);
    testHoldOverlay(rects[0], clips[0]);
    // Cut: black in between, and the ink table is filled for every transition
    {
        Fb fb = blank(); alertfx::Play p{rects[0], &clips[0].v, 0, alertfx::FX_CUT, false, 1023, 1023, 1};
        render(fb, p); expect(allEq(fb, rects[0], pal::VOID), "cut in is black until the end");
        p.out = true; p.t = 1; fb = blank(); render(fb, p); expect(allEq(fb, rects[0], pal::VOID), "cut out is black right after the start");
    }
    {
        const alertfx::Ink bl = alertfx::inkFor(alertfx::FX_BLEED, 0);
        expect(bl.c[alertfx::ink::BLEED_BLOOD] == pal::RED && bl.c[alertfx::ink::BLEED_CLOT] == ui::Canvas::mix(pal::RED, pal::VOID, 1, 2)
               && bl.c[alertfx::ink::BLEED_GLOSS] == ui::Canvas::mix(pal::RED, pal::BRIGHT, 1, 3), "ink bleed");
        const alertfx::Ink gb = alertfx::inkFor(alertfx::FX_GIBSON, 0);
        expect(gb.c[alertfx::ink::GIBSON_PAGER] == pal::AMBER && gb.c[alertfx::ink::GIBSON_SCREEN] == pal::GREEN && gb.c[alertfx::ink::GIBSON_LED] == pal::RED
               && gb.c[alertfx::ink::GIBSON_GRID] == pal::SWEEP && gb.c[alertfx::ink::GIBSON_NEON0] == pal::ICE, "ink gibson");
    }
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
