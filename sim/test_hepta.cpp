// Host test: heptaInto (the alert rites' heptagram, ui/scan_render.h) draws from fixed-point direction tables
// (ui/hepta_geometry.h, tools/gen_hepta_geometry.py) instead of 158 double cos/sin calls per strip, which the FPU-less
// C5 emulated in software (~75 ms of a built-in theme's 113 ms alert compose, 2026-12-10). The tables must give the
// very pixels the double formula gave, for every radius they cover, and heptaInto must draw exactly what it drew.
#include "../ui/scan_render.h"
#include <cmath>
#include <cstdio>
#include <vector>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// The double formula heptaInto used before the tables (kept here as the reference).
static void refHepta(scanr::S& s, int cx, int cy, int r, uint16_t ring, uint16_t star) {
    for (int a = 0; a < 360; a += 5) { double t = a * 3.14159265 / 180.0; scanr::pt(s, cx + (int)(r * std::cos(t)), cy + (int)(r * std::sin(t)), ring); }
    int vx[7], vy[7];
    for (int i = 0; i < 7; i++) { double t = (-90.0 + i * 360.0 / 7) * 3.14159265 / 180.0; vx[i] = cx + (int)(r * std::cos(t)); vy[i] = cy + (int)(r * std::sin(t)); }
    int k = 0; for (int n = 0; n < 7; n++) { int nk = (k + 3) % 7; scanr::line(s, vx[k], vy[k], vx[nk], vy[nk], star); k = nk; }
}

int main() {
    // 1. Every table offset equals the double formula's, for every radius the tables cover (both signs).
    int bad = 0;
    for (int k = 0; k < heptageom::RING_N; ++k) {
        const double t = (k * 5) * 3.14159265 / 180.0;
        for (int r = -heptageom::R_MAX; r <= heptageom::R_MAX; ++r) {
            int dx, dy; heptageom::ring(k, r, dx, dy);
            if (dx != (int)(r * std::cos(t)) || dy != (int)(r * std::sin(t))) { if (bad++ < 5) printf("  ring %d r %d: %d,%d\n", k, r, dx, dy); }
        }
    }
    for (int i = 0; i < 7; ++i) {
        const double t = (-90.0 + i * 360.0 / 7) * 3.14159265 / 180.0;
        for (int r = -heptageom::R_MAX; r <= heptageom::R_MAX; ++r) {
            int dx, dy; heptageom::vertex(i, r, dx, dy);
            if (dx != (int)(r * std::cos(t)) || dy != (int)(r * std::sin(t))) { if (bad++ < 5) printf("  vertex %d r %d: %d,%d\n", i, r, dx, dy); }
        }
    }
    CHECK(bad == 0, "%d table offsets differ from the double formula", bad);

    // 2. heptaInto draws the reference's pixels, strip by strip, inside and past the tables' radius (the double path).
    const int W = 480, H = 320;
    std::vector<uint16_t> a(W * H), b(W * H);
    int diff = 0;
    for (int r : {0, 1, 2, 7, 19, 49, 55, 61, 73, 100, 131, 160, 175, 240, 333, 2047, 2048, 5000}) {
        for (int c : {0, 1}) {
            const int cx = c ? 240 : 37, cy = c ? 160 : 301;
            std::fill(a.begin(), a.end(), 0); std::fill(b.begin(), b.end(), 0);
            for (int y0 = 0; y0 < H; y0 += 16) {
                scanr::S sa{a.data() + y0 * W, W, y0, 16}, sb{b.data() + y0 * W, W, y0, 16};
                scanr::heptaInto(sa, cx, cy, r, 0x1234, 0xBEEF);
                refHepta(sb, cx, cy, r, 0x1234, 0xBEEF);
            }
            for (int p = 0; p < W * H; ++p) if (a[p] != b[p]) { if (diff++ < 5) printf("  r %d c %d: pixel %d,%d\n", r, c, p % W, p / W); }
        }
    }
    CHECK(diff == 0, "%d pixels differ from the double heptagram", diff);

    printf("test_hepta: %s\n", fails ? "FAIL" : "ok");
    return fails ? 1 : 0;
}
