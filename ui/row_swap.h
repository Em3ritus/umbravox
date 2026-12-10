#pragma once
// The CPU pass of the DMA panel push (alert speed approach 2, docs/superpowers/specs/2026-12-10-alert-speed-design.md):
// n pixels are read from the back frame once, written unchanged to the front mirror, and written byte-swapped to the
// DMA buffer (the panel takes big-endian RGB565; frame pixels are native little-endian). Host-tested in
// sim/test_row_swap.cpp.
#include <cstdint>

namespace rowswap {

inline void copy(const uint16_t* src, uint16_t* mirror, uint8_t* wire, int n) {
    int i = 0;
    // Two pixels per 32-bit word when every pointer allows it (the device case: even x, even stride, aligned rows).
    if (((reinterpret_cast<uintptr_t>(src) | reinterpret_cast<uintptr_t>(mirror) | reinterpret_cast<uintptr_t>(wire)) & 3) == 0) {
        const uint32_t* s = reinterpret_cast<const uint32_t*>(src);
        uint32_t* m = reinterpret_cast<uint32_t*>(mirror);
        uint32_t* w = reinterpret_cast<uint32_t*>(wire);
        const int pairs = n / 2;
        for (int k = 0; k < pairs; ++k) {
            const uint32_t v = s[k];
            m[k] = v;
            w[k] = ((v & 0x00FF00FFu) << 8) | ((v >> 8) & 0x00FF00FFu);
        }
        i = pairs * 2;
    }
    for (; i < n; ++i) {
        const uint16_t v = src[i];
        mirror[i] = v;
        wire[2 * i] = (uint8_t)(v >> 8);
        wire[2 * i + 1] = (uint8_t)v;
    }
}

}  // namespace rowswap
