// rowswap::copy: the DMA panel push's CPU pass. Each pushed pixel is read from the back frame once, written unchanged
// to the front mirror, and written byte-swapped (big-endian RGB565, what the panel wants on the wire) to the internal
// DMA buffer (alert speed approach 2, docs/superpowers/specs/2026-12-10-alert-speed-design.md).
#include "../ui/row_swap.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

int main() {
    uint32_t rng = 777;
    auto rnd = [&] { rng = rng * 1103515245u + 12345u; return (uint16_t)(rng >> 13); };
    for (int n : {1, 2, 3, 4, 31, 32, 478, 480}) {
        std::vector<uint32_t> s32((n + 1) / 2 + 1), m32((n + 1) / 2 + 2, 0xDEADBEEF), w32((n + 1) / 2 + 2, 0xDEADBEEF);
        auto* src = reinterpret_cast<uint16_t*>(s32.data());
        auto* mir = reinterpret_cast<uint16_t*>(m32.data());
        auto* wire = reinterpret_cast<uint8_t*>(w32.data());
        for (int i = 0; i < n; ++i) src[i] = rnd();
        rowswap::copy(src, mir, wire, n);
        for (int i = 0; i < n; ++i) {
            assert(mir[i] == src[i]);
            assert(wire[2 * i] == (src[i] >> 8) && wire[2 * i + 1] == (src[i] & 0xff));   // big-endian on the wire
        }
        assert(mir[n] == (n % 2 ? 0xDEAD : 0xBEEF));   // nothing written past n pixels
        assert(wire[2 * n] == (n % 2 ? 0xAD : 0xEF));
    }
    std::puts("test_row_swap: ok");
    return 0;
}
