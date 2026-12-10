// Host test: the radar's per-frame directions come from fixed-point tables (ui/hepta_geometry.h,
// tools/gen_hepta_geometry.py), not double cos/sin. On the normal Scan, sweepDir (the sweep head and tail) and
// placeMarker (every blip, every strip) made ~290 emulated trig calls a frame on the FPU-less C5 (sim bench count,
// 2026-12-10). The tables must give the very values the double formulas gave, and the two functions must not call libm.
// Linked with -Wl,--wrap for cos, sin and sincos (sim/Makefile), so calls inside the measured sections are counted.
#include "../ui/scan_render.h"
#include <cmath>
#include <cstdio>

extern "C" {
double __real_cos(double); double __real_sin(double); void __real_sincos(double, double*, double*);
volatile unsigned long g_calls = 0;   // volatile: the compiler sees no call to the wrappers (the linker adds them), so it must not assume this stays 0
double __wrap_cos(double x) { ++g_calls; return __real_cos(x); }
double __wrap_sin(double x) { ++g_calls; return __real_sin(x); }
void __wrap_sincos(double x, double* s, double* c) { ++g_calls; __real_sincos(x, s, c); }
}

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// The double formulas the tables replaced (kept here as the reference).
__attribute__((noinline)) static scanr::SweepDir refSweep(uint16_t a) {
    const double t = a * 2.0 * 3.14159265358979 / 1024.0 - 3.14159265358979 / 2.0;
    return { int(std::cos(t) * 1024), int(std::sin(t) * 1024), int(std::sin(t) * 1024), int(-std::cos(t) * 1024) };
}
__attribute__((noinline)) static void refPlace(int bearingDeg, int rr, int& dx, int& dy) {
    const double a = (bearingDeg % 360) * 3.14159265 / 180.0;
    dx = (int)(rr * std::cos(a)); dy = (int)(rr * std::sin(a));
}

int main() {
    // 1. sweepDir: every angle a uint16 can hold, against the double formula (past one turn it may keep the double path).
    int bad = 0;
    for (int a = 0; a <= 65535; ++a) {
        const scanr::SweepDir d = scanr::sweepDir((uint16_t)a), r = refSweep((uint16_t)a);
        if (d.lx != r.lx || d.ly != r.ly || d.tx != r.tx || d.ty != r.ty) { if (bad++ < 5) printf("  sweep %d: %d,%d vs %d,%d\n", a, d.lx, d.ly, r.lx, r.ly); }
    }
    CHECK(bad == 0, "%d sweep directions differ from the double formula", bad);

    // 2. placeMarker: bearings over two turns both ways, every distance, on radar radii up to the tables' limit.
    bad = 0;
    for (int fr : {0, 1, 19, 68, 85, 101, 131, 160, 175, 240, heptageom::R_MAX}) {
        for (int b = -720; b <= 720; ++b) {
            for (int dist = 0; dist <= 100; dist += (fr > 300 ? 1 : 3)) {
                const scanr::Marker m = scanr::placeMarker(b, dist, 1, 0, fr);
                int dx, dy; refPlace(b, fr * dist / 100, dx, dy);
                if (!m.shown || m.dx != dx || m.dy != dy) { if (bad++ < 5) printf("  place b %d dist %d fr %d: %d,%d vs %d,%d\n", b, dist, fr, m.dx, m.dy, dx, dy); }
            }
        }
    }
    CHECK(bad == 0, "%d marker offsets differ from the double formula", bad);

    // 3. No libm trig on the paths the radar takes every frame: one turn of sweep angles, blips on a radar's radius.
    // (volatile inputs and sink: the compiler may neither fold the calls away nor share them with the reference)
    g_calls = 0;
    volatile int step = 3, dist = 70, fr = 160, sink = 0;
    for (int a = 0; a < 1024; ++a) sink = sink + scanr::sweepDir(scanr::sweepAngle((uint32_t)(a * step))).lx;
    for (int b = 0; b < 360; ++b) sink = sink + scanr::placeMarker(b * step / 3, dist, 0, 1000, fr).dx;
    CHECK(g_calls == 0, "%lu cos/sin calls on the per-frame radar paths (sink %d)", (unsigned long)g_calls, (int)sink);

    printf("test_radar_trig: %s\n", fails ? "FAIL" : "ok");
    return fails ? 1 : 0;
}
