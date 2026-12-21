// Host speed gate for the seal block (not part of `test`; `make -C sim bench` runs it): the median time to draw the seal
// at side 208 with 12 live nodes (final form, embers and sparks running) against the radar block at its largest
// (v2scan::radar at side 209, sweep animating), both drawn whole in 16-row strips of a 480x320 frame as the board does,
// over the same 300 frames. Exit 1 when the seal's median is over 1.5x the radar's (best of 3 runs).
#include "../ui/v2/seal_block.h"
#include "../ui/v2/scan_blocks.h"
#include "../ui/scan_present.h"
#include "scan_fixture.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

constexpr int W = 480, H = 320, STRIP = 16, FRAMES = 300;
using Clock = std::chrono::steady_clock;

static double medianMs(std::vector<uint32_t> us) {
    std::sort(us.begin(), us.end());
    return us[us.size() / 2] / 1000.0;
}

template <class Fn> static double timeFrames(Fn draw) {
    std::vector<uint16_t> fb((size_t)W * STRIP);
    std::vector<uint32_t> us;
    for (int i = 0; i < FRAMES; ++i) {
        const auto t0 = Clock::now();
        for (int y = 0; y < H; y += STRIP) {
            scanr::S s(fb.data(), W, y, STRIP);
            draw(s, i);
        }
        us.push_back((uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - t0).count());
    }
    return medianMs(us);
}

int main() {
    const v2theme::Rect16 sealR{20, 40, 208, 208}, radarR{20, 40, 209, 209};
    // The seal's frames: 12 live nodes and 40 fresh contacts, stepped 66 ms apart (states made up front).
    scanr::SealNode rows[12];
    for (int i = 0; i < 12; ++i) rows[i] = scanr::SealNode{{0x10, 0x20, (uint8_t)(i + 1)}, true, 2};
    scanr::FieldBlip blips[40];
    std::vector<seal::State> states(FRAMES);
    {
        v2seal::Feed f; seal::State st;
        for (int i = 0; i < FRAMES; ++i) {
            const uint32_t now = 5000 + 66u * (uint32_t)i;
            scanr::ScanScene sc;
            for (int k = 0; k < 40; ++k) blips[k] = scanr::FieldBlip{(uint16_t)(k * 37 % 360), (uint8_t)(20 + k), 0, now - 500};
            sc.blips = blips; sc.nBlips = 40; sc.now = now;
            sc.sealNodes = rows; sc.nSealNodes = 12;
            v2seal::feed(f, st, sc, now);
            states[i] = st;
        }
    }
    const v2seal::Inks k = v2seal::defaultInks();
    double seal = 1e9, radar = 1e9;
    for (int run = 0; run < 3; ++run) {
        seal = std::min(seal, timeFrames([&](scanr::S& s, int i) { v2seal::draw(s, sealR, states[i], k); }));
        radar = std::min(radar, timeFrames([&](scanr::S& s, int i) {
            scanr::ScanScene sc = scanfix::demo(0, 5000 + 16u * (uint32_t)i);
            sc.animateSweep = true; sc.sweep = ui::SW_RADAR;
            scanr::resetText();
            v2scan::radar(s, radarR, sc);
        }));
    }
    const double ratio = seal / radar;
    printf("seal block side 208, 12 live: median %.3f ms\n", seal);
    printf("radar block side 209:          median %.3f ms\n", radar);
    printf("ratio %.2fx (gate 1.5x): %s\n", ratio, ratio <= 1.5 ? "PASS" : "FAIL");
    return ratio <= 1.5 ? 0 : 1;
}
