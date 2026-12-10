// presentMirrored: the sink sends each rectangle AND copies its rows into the front mirror (one PSRAM read per pushed
// pixel on the device). It must send the same rectangles as present(), return the same count, and leave the front
// mirror equal to what was sent, frame after frame (alert speed, docs/superpowers/specs/2026-12-10-alert-speed-design.md).
#include "../ui/frame_present.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
constexpr int W = 480, H = 320;
struct Run {
    std::vector<uint16_t> front = std::vector<uint16_t>(W * H), back = std::vector<uint16_t>(W * H), panel = std::vector<uint16_t>(W * H);
    framepresent::Frame f;
    std::vector<uieng::Rect> sent;
    Run() { f.begin(front.data(), back.data(), W, H); }
    void blit(uieng::Rect r, const uint16_t* px, int stride) {
        sent.push_back(r);
        for (int y = r.y; y < r.y + r.h; ++y) std::memcpy(&panel[y * W + r.x], px + y * stride + r.x, r.w * 2);
    }
};
uint32_t rng = 12345;
uint16_t rnd() { rng = rng * 1103515245u + 12345u; return (uint16_t)(rng >> 16); }

// One frame of mixed staging: whole strips, a window, two regions; most pixels unchanged.
void stageFrame(Run& a, Run& b, int frame) {
    static uint16_t strip[W * 16];
    for (int sy = 0; sy < H; sy += 16) {
        for (int i = 0; i < W * 16; ++i) strip[i] = (uint16_t)((sy * 7 + i) & 0xff);   // the same each frame
        if (frame > 0 && sy == 96) for (int k = 0; k < 40; ++k) strip[(rnd() % 16) * W + rnd() % W] = rnd();
        a.f.stage(sy, strip, 16); b.f.stage(sy, strip, 16);
    }
    if (frame > 0) {
        for (int i = 0; i < 101 * 8; ++i) strip[i] = rnd();                            // odd-width window
        a.f.stageWindow(200, strip, 8, 37, 101); b.f.stageWindow(200, strip, 8, 37, 101);
        for (int i = 0; i < 64 * 16; ++i) strip[i] = (i % 5) ? (uint16_t)frame : rnd();
        a.f.stageRegion(48, strip, 16, 300, 64, 1); b.f.stageRegion(48, strip, 16, 300, 64, 1);
        a.f.stageRegion(272, strip, 16, 0, 64, 2);  b.f.stageRegion(272, strip, 16, 0, 64, 2);
    }
}
}

int main() {
    Run a, b;   // a: present(); b: presentMirrored()
    for (int frame = 0; frame < 6; ++frame) {
        stageFrame(a, b, frame);
        a.sent.clear(); b.sent.clear();
        const uint32_t pa = a.f.present(frame == 3, [&](uieng::Rect r, const uint16_t* px, int s) { a.blit(r, px, s); });
        const uint32_t pb = b.f.presentMirrored(frame == 3, [&](uieng::Rect r, const uint16_t* px, uint16_t* front, int s) {
            b.blit(r, px, s);
            for (int y = r.y; y < r.y + r.h; ++y) std::memcpy(front + y * s + r.x, px + y * s + r.x, r.w * 2);
        });
        assert(pa == pb);
        assert(a.sent.size() == b.sent.size());
        for (size_t i = 0; i < a.sent.size(); ++i)
            assert(a.sent[i].x == b.sent[i].x && a.sent[i].y == b.sent[i].y && a.sent[i].w == b.sent[i].w && a.sent[i].h == b.sent[i].h);
        assert(b.panel == b.back && b.front == b.back);
        assert(a.panel == b.panel && a.front == b.front);
    }
    // A DMA stall (device/panel_dma.cpp): the mirror took rows the panel never got. invalidate() before the next
    // present must resend the whole frame, so the panel catches up even where front == back.
    {
        Run c, d; stageFrame(c, d, 6);
        bool drop = true;
        d.f.presentMirrored(false, [&](uieng::Rect r, const uint16_t* px, uint16_t* front, int s) {
            if (!drop) d.blit(r, px, s);
            drop = false;   // the first rectangle is mirrored but never reaches the panel
            for (int y = r.y; y < r.y + r.h; ++y) std::memcpy(front + y * s + r.x, px + y * s + r.x, r.w * 2);
        });
        assert(d.front == d.back && d.panel != d.back);
        d.f.invalidate();
        d.f.presentMirrored(false, [&](uieng::Rect r, const uint16_t* px, uint16_t* front, int s) {
            d.blit(r, px, s);
            for (int y = r.y; y < r.y + r.h; ++y) std::memcpy(front + y * s + r.x, px + y * s + r.x, r.w * 2);
        });
        assert(d.panel == d.back);
    }
    std::puts("test_frame_mirror: ok");
    return 0;
}
