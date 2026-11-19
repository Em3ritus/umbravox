// Host test for ui/v2/scan_blocks.* -- Scan's parts as blocks (count, badge, channel, radar, spectrum).
// The parts drawn at the built-in rects equal v1's composeStripScene body pixel for pixel, for every
// palette, static and live (each sweep style, fx history, a clip in the dial); every part stays inside
// its rect, whatever its size; the new sources read the Scan scene. Built with ASan/UBSan.
#include "../ui/v2/scan_blocks.h"
#include "../ui/v2/draw.h"
#include "scan_fixture.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace v2theme;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

constexpr int W = 480, H = 320, STRIP = 16;
using Fb = std::vector<uint16_t>;

static Rect16 r16(const uieng::Rect& r) { return Rect16{(int16_t)r.x, (int16_t)r.y, (int16_t)r.w, (int16_t)r.h}; }
static Block countBlock(const Rect16& r, int k) {
    Block b{};
    b.type = B_COUNT; b.r = r; b.source = (uint8_t)(v2data::S_WIFI + k); b.accent = Color{1, (uint16_t)(15 + k)};   // magenta, ice, green
    return b;
}
static const char* const kLabels[3] = {"WIFI", "5 GHZ", "BLE"};

// The v2 frame: VOID, then the five parts at the built-in rects in v1's drawing order, strip by strip.
static Fb v2frame(const scanr::ScanScene& sc) {
    const uieng::ScanLayout L = uieng::builtinScan(W, H);
    Fb fb((size_t)W * H, pal::VOID);
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(fb.data() + (size_t)y * W, W, y, STRIP);
        scanr::resetText();
        for (int k = 0; k < 3; ++k) v2scan::count(s, countBlock(r16(L.tiles[k]), k), sc, kLabels[k]);
        v2scan::badge(s, r16(L.badge), sc);
        v2scan::channel(s, r16(L.channel), sc);
        v2scan::radar(s, r16(L.radar), sc);
        v2scan::spectrum(s, r16(L.spectrum), sc);
    }
    return fb;
}
static Fb v1frame(const scanr::ScanScene& sc) {
    Fb fb((size_t)W * H, 0);
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(fb.data() + (size_t)y * W, W, y, STRIP);
        scanr::resetText();
        scanr::composeStripScene(s, W, H, sc);
    }
    return fb;
}
// The first differing body pixel (rows 44..273), or -1.
static int bodyDiff(const Fb& a, const Fb& b, int& n) {
    int first = -1; n = 0;
    for (int i = 44 * W; i < 274 * W; ++i) if (a[i] != b[i]) { if (first < 0) first = i; ++n; }
    return first;
}

static constexpr int VW = 102, VH = 102, VF = 6, VFPS = 12;
static std::vector<uint8_t> g_px;
static scanr::RadarVideo makeVideo() {
    const int stride = (VW * VH + 1) / 2;
    g_px.assign((size_t)stride * VF, 0);
    for (int f = 0; f < VF; f++) for (int y = 0; y < VH; y++) for (int x = 0; x < VW; x++) {
        const int g = (x == 10 * f + 20 && y > 20 && y < 80) ? 15 : (3 * f + 1 + (x + y) / 9) % 16;
        const int i = y * VW + x; uint8_t& b = g_px[(size_t)f * stride + i / 2];
        b = (i & 1) ? uint8_t((b & 0xF0) | g) : uint8_t((b & 0x0F) | (g << 4));
    }
    return scanr::RadarVideo{VW, VH, VF, VFPS, g_px.data()};
}
static void fillFx(scanr::ScanScene& sc) {
    sc.fx.on = true;
    for (int k = 0; k < 3; ++k) for (int i = 0; i < scanr::kSpark; ++i) sc.fx.spark[k][i] = (uint8_t)((i * 7 + k * 5) % 13);
    for (int i = 0; i < 21; ++i) sc.fx.peak[i] = (uint8_t)((i * 37) % 101);
}

static void parts_match_v1() {
    static const scanr::RadarVideo video = makeVideo();
    int cases = 0, same = 0;
    for (int t = 0; t < pal::TH_COUNT; ++t) {
        pal::setTheme((uint8_t)t);
        std::vector<std::pair<std::string, scanr::ScanScene>> v;
        v.push_back({"static", scanfix::demo((uint8_t)t)});
        for (int sw = 0; sw < ui::SW_COUNT; ++sw)
            for (uint32_t now : {5000u, 5333u}) {
                scanr::ScanScene sc = scanfix::demo((uint8_t)t, now);
                sc.animateSweep = true; sc.sweep = (uint8_t)sw;
                v.push_back({"sweep " + std::to_string(sw) + " @" + std::to_string(now), sc});
            }
        { scanr::ScanScene sc = scanfix::demo((uint8_t)t, 7250); sc.animateSweep = true; fillFx(sc); v.push_back({"fx", sc}); }
        { scanr::ScanScene sc = scanfix::demo((uint8_t)t, 6100); sc.animateSweep = true; sc.video = &video; v.push_back({"video", sc}); }
        for (auto& kv : v) {
            ++cases;
            int n = 0;
            const Fb a = v1frame(kv.second), b = v2frame(kv.second);
            const int d = bodyDiff(a, b, n);
            if (d < 0) { ++same; continue; }
            printf("    theme %d %s: %d px differ, first (%d,%d) v1 %04x v2 %04x\n", t, kv.first.c_str(), n, d % W, d / W, a[d], b[d]);
        }
    }
    expect(cases > 0 && same == cases, "parts_match_v1: " + std::to_string(same) + "/" + std::to_string(cases) + " body frames equal v1");
}

constexpr uint16_t SENTINEL = 0x1234;
static int outside(const Fb& fb, const Rect16& r) {
    int n = 0;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x)
        if ((x < r.x || x >= r.x + r.w || y < r.y || y >= r.y + r.h) && fb[(size_t)y * W + x] != SENTINEL) ++n;
    return n;
}
template <class F> static Fb drawOnly(F f) {
    Fb fb((size_t)W * H, SENTINEL);
    for (int y = 0; y < H; y += STRIP) { scanr::S s(fb.data() + (size_t)y * W, W, y, STRIP); scanr::resetText(); f(s); }
    return fb;
}

static void markers_clipped_small_radar() {
    static scanr::FieldBlip blips[64];
    for (int i = 0; i < 64; ++i) blips[i] = scanr::FieldBlip{(uint16_t)(i * 360 / 64), 100, (uint8_t)(i % 3), 4900};
    bool all = true;
    for (int t = 0; t < pal::TH_COUNT; ++t) {
        pal::setTheme((uint8_t)t);
        for (const Rect16 r : {Rect16{0, 44, 53, 53}, Rect16{427, 221, 53, 53}})
            for (int sw = 0; sw < ui::SW_COUNT; ++sw) {
                scanr::ScanScene sc = scanfix::demo((uint8_t)t, 5000);
                sc.blips = blips; sc.nBlips = 64; sc.animateSweep = true; sc.sweep = (uint8_t)sw;
                const int n = outside(drawOnly([&](scanr::S& s) { v2scan::radar(s, r, sc); }), r);
                if (n) { all = false; printf("    theme %d radar at %d,%d sweep %d: %d px outside\n", t, r.x, r.y, sw, n); }
            }
    }
    expect(all, "markers_clipped_small_radar: 64 rim contacts on a 53 px radar never draw outside it");
}

static void radar_sizes() {
    const int calls = radargeometry::fallbackCalls();
    bool all = true;
    for (int t = 0; t < pal::TH_COUNT; ++t) {
        pal::setTheme((uint8_t)t);
        for (int fr = 24; fr <= 102; fr += 7) {
            const int side = 2 * fr + 5;
            const Rect16 r{10, 44, (int16_t)side, (int16_t)side};
            for (bool live : {false, true}) {
                scanr::ScanScene sc = scanfix::demo((uint8_t)t, 5000);
                sc.animateSweep = live;
                const Fb fb = drawOnly([&](scanr::S& s) { v2scan::radar(s, r, sc); });
                int drawn = 0; for (uint16_t p : fb) drawn += p != SENTINEL;
                const int n = outside(fb, r);
                if (n || !drawn) { all = false; printf("    theme %d r %d live %d: %d outside, %d drawn\n", t, fr, live, n, drawn); }
            }
        }
    }
    expect(all && radargeometry::fallbackCalls() == calls, "radar_sizes: radius 24..102 inside the rect, something drawn, no trig fallback");
}

static void count_long_values() {
    bool all = true;
    pal::setTheme(pal::TH_UMBRAVOX);
    for (long v : {99999L, 106000L, 1200000L})
        for (int k = 0; k < 3; ++k) {
            scanr::ScanScene sc = scanfix::demo(pal::TH_UMBRAVOX, 5000);
            sc.wifi = sc.g5 = sc.ble = v; fillFx(sc);
            const Rect16 r{100, 100, 48, 44};
            const int n = outside(drawOnly([&](scanr::S& s) { v2scan::count(s, countBlock(r, k), sc, kLabels[k]); }), r);
            if (n) { all = false; printf("    %ld in tile %d: %d px outside\n", v, k, n); }
        }
    expect(all, "count_long_values: 99999, 106000, 1200000 stay inside a 48x44 tile");
    bool parts = true;
    for (int t = 0; t < pal::TH_COUNT; ++t) {
        pal::setTheme((uint8_t)t);
        scanr::ScanScene sc = scanfix::demo((uint8_t)t, 5000); fillFx(sc);
        const Rect16 b{300, 200, 24, 24}, c{10, 280, 100, 24}, sp{200, 280, 42, 22};
        parts &= !outside(drawOnly([&](scanr::S& s) { v2scan::badge(s, b, sc); }), b);
        parts &= !outside(drawOnly([&](scanr::S& s) { v2scan::channel(s, c, sc); }), c);
        parts &= !outside(drawOnly([&](scanr::S& s) { v2scan::spectrum(s, sp, sc); }), sp);
    }
    expect(parts, "count_long_values: smallest badge, channel and spectrum stay inside");
}

static void sources_read() {
    scanr::ScanScene sc = scanfix::demo(pal::TH_UMBRAVOX, 5000);
    const scanr::ChromeState c = v2draw::chromeOf(sc);
    v2data::Ctx ctx{&c, &sc, nullptr};
    char t[32]; Tone tone = T_ALERT;
    v2data::read(v2data::S_WIFI, ctx, t, sizeof t, tone);
    expect(!strcmp(t, "1665") && tone == T_NEUTRAL, std::string("sources_read: wifi.count -> \"") + t + "\"");
    sc.g5 = 106000; v2data::read(v2data::S_WIFI5, ctx, t, sizeof t, tone);
    expect(!strcmp(t, "106K"), std::string("sources_read: wifi5.count 106000 -> \"") + t + "\"");
    v2data::read(v2data::S_BLE, ctx, t, sizeof t, tone);
    expect(!strcmp(t, "2903"), std::string("sources_read: ble.count -> \"") + t + "\"");
    v2data::read(v2data::S_CHANNEL, ctx, t, sizeof t, tone);
    expect(!strcmp(t, "CH 06"), std::string("sources_read: scan.channel -> \"") + t + "\"");
    v2data::Ctx none{&c, nullptr, nullptr};
    v2data::read(v2data::S_WIFI, none, t, sizeof t, tone);
    bool empty = !t[0] && tone == T_NEUTRAL;
    v2data::read(v2data::S_PICK, none, t, sizeof t, tone);
    empty &= !t[0] && tone == T_NEUTRAL;
    expect(empty, "sources_read: with no scene (or no picker) the source reads empty, neutral");
    v2data::read(v2data::S_GPS_FIX, ctx, t, sizeof t, tone);
    expect(!strcmp(t, "3D") && tone == T_GOOD, "sources_read: chrome sources still read through Ctx");
    expect(v2scan::sparkIndex(v2data::S_WIFI) == 0 && v2scan::sparkIndex(v2data::S_WIFI5) == 1 && v2scan::sparkIndex(v2data::S_BLE) == 2,
           "sources_read: sparkIndex");
}

int main() {
    parts_match_v1(); markers_clipped_small_radar(); radar_sizes(); count_long_values(); sources_read();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
