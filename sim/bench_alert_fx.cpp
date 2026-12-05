// Host bench (not part of `test`): the mean draw time of one 480x320 frame at t = 512 for each transition, and its
// ratio to the plain video rect, and the worst over t = 128..896 in and out. `make -C sim bench_alert_fx && ./sim/bench_alert_fx`. Transitions not built yet draw a cut.
#include "../ui/alert_fx.h"
#include <chrono>
#include <cstdio>
#include <vector>

int main() {
    pal::setTheme(0);
    const int W = 480, H = 320, N = 200;
    std::vector<uint8_t> px((size_t)(240 * 160 + 1) / 2 * 2); for (size_t i = 0; i < px.size(); i++) px[i] = (uint8_t)(i * 37);
    scanr::RadarVideo v{240, 160, 2, 10, px.data(), nullptr};
    std::vector<uint16_t> fb((size_t)W * H);
    const uieng::Rect a{0, 0, W, H};
    auto time = [&](alertfx::Fx fx, bool out = false, int t = 512) {
        alertfx::Play p{a, &v, 0, fx, out, t, (uint32_t)t * 1200 / 1024, 7, 1200};
        double best = 1e18;
        for (int rep = 0; rep < 3; rep++) {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < N; i++) { p.videoMs = (uint32_t)i * 40; scanr::S s(fb.data(), W, 0, H); alertfx::draw(s, p); }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / N;
            if (ms < best) best = ms;
        }
        return best;
    };
    double base;
    {
        double best = 1e18;
        for (int rep = 0; rep < 3; rep++) {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < N; i++) { scanr::S s(fb.data(), W, 0, H); scanr::videoRectInto(s, v, (uint32_t)i * 40, a); }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / N;
            if (ms < best) best = ms;
        }
        base = best;
    }
    // worst: the slowest of t = 128..896 (in and out), the frame the board's budget has to carry
    printf("%-12s %8s %7s %8s %7s\n", "transition", "ms", "ratio", "worst", "ratio");
    printf("%-12s %8.3f %7.2f\n", "videoRect", base, 1.0);
    for (int f = 0; f < alertfx::FX_N; f++) {
        const double ms = time((alertfx::Fx)f);
        double worst = 0;
        for (int out = 0; out < 2; out++) for (int t = 128; t <= 896; t += 128) { const double m = time((alertfx::Fx)f, out != 0, t); if (m > worst) worst = m; }
        printf("%-12s %8.3f %7.2f %8.3f %7.2f\n", alertfx::fxName((alertfx::Fx)f), ms, ms / base, worst, worst / base);
    }
    return 0;
}
