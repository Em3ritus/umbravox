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

static const Fx kFx[] = {alertfx::FX_CUT};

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
static Fb rectOnly(const scanr::RadarVideo& v, const uieng::Rect& a, uint32_t ms) {
    Fb fb = blank(); scanr::S s(fb.data(), W, 0, H); scanr::videoRectInto(s, v, ms, a); return fb;
}
static bool anyEq(const Fb& fb, const uieng::Rect& a, uint16_t c) {
    for (int y = a.y; y < a.y + a.h; y++) for (int x = a.x; x < a.x + a.w; x++) if (fb[(size_t)y * W + x] == c) return true;
    return false;
}
static bool allEq(const Fb& fb, const uieng::Rect& a, uint16_t c) {
    for (int y = a.y; y < a.y + a.h; y++) for (int x = a.x; x < a.x + a.w; x++) if (fb[(size_t)y * W + x] != c) return false;
    return true;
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

int main() {
    printf("alert_fx\n");
    testVideoRect();
    pal::setTheme(0);
    const uieng::Rect rects[2] = {{96, 44, 288, 228}, {0, 0, 480, 320}};
    Clip clips[2] = {Clip(144, 114, false), Clip(240, 160, false)};
    const int ts[] = {0, 128, 512, 896, 1024};
    for (Fx fx : kFx) for (int r = 0; r < 2; r++) for (int out = 0; out < 2; out++) for (int t : ts)
        testFx(fx, out != 0, t, rects[r], clips[r], r ? "full" : "inset");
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
