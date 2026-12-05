// Host bench (not part of `test`): the mean draw time of one 480x320 frame per transition, drawn the way the firmware
// draws (16-row strips, scanr::Compositor::STRIP_H) and, for comparison, in one whole-frame call; at t = 512 and the
// worst over t = 128..896 in and out; each as a ratio to the plain video rect drawn the same way.
// `make -C sim bench_alert_fx && ./sim/bench_alert_fx`. Transitions not built yet draw a cut.
#include "../ui/alert_fx.h"
#include <chrono>
#include <cstdio>
#include <vector>

int main() {
    pal::setTheme(0);
    const int W = 480, H = 320, N = 100, SH = scanr::Compositor::STRIP_H;
    std::vector<uint8_t> px((size_t)(240 * 160 + 1) / 2 * 2); for (size_t i = 0; i < px.size(); i++) px[i] = (uint8_t)(i * 37);
    scanr::RadarVideo v{240, 160, 2, 10, px.data(), nullptr};
    std::vector<uint16_t> fb((size_t)W * SH), whole((size_t)W * H);
    const uieng::Rect a{0, 0, W, H};
    // one frame: every strip (strips) or a single whole-frame surface
    auto frame = [&](bool strips, auto&& draw) {
        if (!strips) { scanr::S s(whole.data(), W, 0, H); draw(s); return; }
        for (int y = 0; y < H; y += SH) { scanr::S s(fb.data(), W, y, SH); draw(s); }
    };
    auto best = [&](bool strips, auto&& draw) {
        double b = 1e18;
        for (int rep = 0; rep < 3; rep++) {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < N; i++) frame(strips, [&](scanr::S& s) { draw(s, i); });
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / N;
            if (ms < b) b = ms;
        }
        return b;
    };
    auto fxTime = [&](bool strips, alertfx::Fx fx, bool out, int t) {
        return best(strips, [&](scanr::S& s, int i) {
            alertfx::Play p{a, &v, (uint32_t)i * 40, fx, out, t, (uint32_t)t * 1200 / 1024, 7, 1200}; alertfx::draw(s, p); });
    };
    for (int strips = 1; strips >= 0; strips--) {
        const double base = best(strips != 0, [&](scanr::S& s, int i) { scanr::videoRectInto(s, v, (uint32_t)i * 40, a); });
        printf("%s\n", strips ? "16-row strips (the firmware's way)" : "whole frame, one call");
        printf("%-12s %8s %7s %8s %7s\n", "transition", "ms", "ratio", "worst", "ratio");
        printf("%-12s %8.3f %7.2f\n", "videoRect", base, 1.0);
        for (int f = 0; f < alertfx::FX_N; f++) {
            const double ms = fxTime(strips != 0, (alertfx::Fx)f, false, 512);
            double worst = 0;
            for (int out = 0; out < 2; out++) for (int t = 128; t <= 896; t += 128) { const double m = fxTime(strips != 0, (alertfx::Fx)f, out != 0, t); if (m > worst) worst = m; }
            printf("%-12s %8.3f %7.2f %8.3f %7.2f\n", alertfx::fxName((alertfx::Fx)f), ms, ms / base, worst, worst / base);
        }
    }
    return 0;
}
