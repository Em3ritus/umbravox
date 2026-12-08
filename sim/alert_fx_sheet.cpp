// Contact sheet for an alert transition (not part of `test`): `make -C sim alert_fx_sheet && ./sim/alert_fx_sheet OUT_DIR [frames|0] [fx]`.
// Writes OUT_DIR/alerts-l2-<fx>.png for every built transition: two blocks side by side (in, then out), each a 3x3 grid
// of 480x320 frames at t = 0,128,...,1024 read left to right, top to bottom, over a coloured test video (in 1200 ms,
// out 800 ms). The frames are labelled with their t in the corner.
#include "../ui/alert_fx.h"
#include "png_writer.h"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    pal::setTheme(0);
    const int W = 480, H = 320, VW = 240, VH = 160, NF = 12, G = 8;
    // the prototypes' test video: a 16-colour plasma (dusk purple to amber to teal), 12 frames at 12 fps
    static const int P[16][3] = {{8,4,14},{20,8,30},{38,10,48},{60,12,62},{90,14,70},{124,18,72},{160,28,70},{196,44,60},{226,76,48},{246,120,40},{250,170,60},{250,214,110},{120,230,220},{60,190,200},{30,130,170},{16,70,120}};
    std::vector<uint8_t> pal16, px((size_t)NF * VW * VH / 2);
    for (auto& c : P) { const uint16_t v = (uint16_t)(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)); pal16.push_back(v & 255); pal16.push_back(v >> 8); }
    for (int f = 0; f < NF; f++) for (int y = 0; y < VH; y++) for (int x = 0; x < VW; x++) {
        const double t = f / 12.0, X = x / 2.0, Y = y / 2.0;
        const double v = std::sin(X / 7 + t * 1.7) + std::sin(Y / 5 - t * 2.1) + std::sin((X + Y) / 9 + t) + std::sin(std::hypot(X - 60, Y - 40) / 6 - t * 2.4);
        int g = (int)std::floor((v + 4) / 8 * 16); g = g < 0 ? 0 : g > 15 ? 15 : g;
        const size_t i = (size_t)f * VW * VH + (size_t)y * VW + x;
        if (i & 1) px[i >> 1] = (uint8_t)((px[i >> 1] & 0xF0) | g); else px[i >> 1] = (uint8_t)((px[i >> 1] & 0x0F) | (g << 4));
    }
    const scanr::RadarVideo vid{VW, VH, NF, 12, px.data(), pal16.data()};
    const alertfx::Fx all[] = {alertfx::FX_BLEED, alertfx::FX_GIBSON, alertfx::FX_RUNERAIN, alertfx::FX_HEXDECODE, alertfx::FX_CASCADE, alertfx::FX_TUBE,
                               alertfx::FX_SIGIL, alertfx::FX_POSSESSION, alertfx::FX_BURN, alertfx::FX_INVOCATION};
    // optional third argument: one transition by name
    std::vector<alertfx::Fx> fxs;
    for (alertfx::Fx f : all) if (argc <= 3 || std::string(argv[3]) == alertfx::fxName(f)) fxs.push_back(f);
    const int SW = 6 * W + 5 * G + 3 * G, SH = 3 * H + 2 * G;
    for (alertfx::Fx fx : fxs) {
        std::vector<uint16_t> sheet((size_t)SW * SH, 0x4208);
        for (int out = 0; out < 2; out++) for (int i = 0; i < 9; i++) {
            const int t = i * 128; const uint32_t len = out ? 800 : 1200, ms = (uint32_t)t * len / 1024;
            std::vector<uint16_t> fb((size_t)W * H, pal::VOID);
            alertfx::Play p{{0, 0, W, H}, &vid, ms, fx, out != 0, t, ms, 0xC0FFEEu, len};
            scanr::S s(fb.data(), W, 0, H); alertfx::draw(s, p);
            char lab[16]; snprintf(lab, sizeof lab, "%s %d", out ? "OUT" : "IN", t);
            scanr::box(s, 0, 0, scanr::textW(lab, 1) + 4, 11, 0x0000); scanr::txt(s, 2, 2, lab, 1, 0xFFFF);
            if (argc > 2 && std::string(argv[2]) != "0") {   // also each frame alone, 2x (for a close look)
                const std::string f1 = dir + "/" + alertfx::fxName(fx) + (out ? "-out-" : "-in-") + std::to_string(t) + ".png";
                png::write(f1.c_str(), fb.data(), W, H, 2);
            }
            const int ox = out * (3 * W + 2 * G + 4 * G) + (i % 3) * (W + G), oy = (i / 3) * (H + G);
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) sheet[(size_t)(oy + y) * SW + ox + x] = fb[(size_t)y * W + x];
        }
        const std::string path = dir + "/alerts-l2-" + alertfx::fxName(fx) + ".png";
        if (!png::write(path.c_str(), sheet.data(), SW, SH, 1)) { fprintf(stderr, "cannot write %s\n", path.c_str()); return 1; }
        printf("%s\n", path.c_str());
    }
    return 0;
}
