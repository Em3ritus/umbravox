#pragma once
// Block planning for the DMA panel push (device/panel_dma.cpp): the scratch is split into two ping-pong blocks, each
// a whole number of rows. Host-tested in sim/test_dma_plan.cpp.
#include <cstddef>

namespace dmaplan {
// Bytes per block: half the scratch, capped at one descriptor's limit, rounded down to the DMA alignment (a power of
// two, at least 4). The second block starts at scratch + blockBytes, so it stays aligned when the scratch is.
inline size_t blockBytes(size_t scratchBytes, size_t align, size_t descMax) {
    size_t b = scratchBytes / 2;
    if (b > descMax) b = descMax;
    if (align < 4) align = 4;
    return b & ~(align - 1);
}
// Whole rows per block; 0 when one row does not fit (send that window another way).
inline int rowsPerBlock(size_t rowBytes, size_t block) { return rowBytes ? (int)(block / rowBytes) : 0; }
// Rows in the block starting at row y of a window ending at row `end`.
inline int blockRows(int y, int end, int rowsPer) { return end - y < rowsPer ? end - y : rowsPer; }
}  // namespace dmaplan
