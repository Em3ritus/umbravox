// dmaplan: ping-pong block sizes and the rows each block carries for the DMA panel push (device/panel_dma.cpp).
#include "../ui/dma_plan.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

int main() {
    // The device: buf_ is 15360 bytes, one descriptor carries at most 4095.
    assert(dmaplan::blockBytes(15360, 4, 4095) == 4092);
    assert(dmaplan::blockBytes(15360, 16, 4095) == 4080);
    assert(dmaplan::blockBytes(15360, 64, 4095) == 4032);
    assert(dmaplan::blockBytes(1000, 16, 4095) == 496);        // half the scratch, rounded down
    assert(dmaplan::blockBytes(4080 * 2, 16, 4095) % 16 == 0);
    // Rows per block.
    assert(dmaplan::rowsPerBlock(960, 4080) == 4);              // full-width 480-pixel rows
    assert(dmaplan::rowsPerBlock(4, 4080) == 1020);
    assert(dmaplan::rowsPerBlock(4100, 4080) == 0);             // one row does not fit
    assert(dmaplan::rowsPerBlock(0, 4080) == 0);
    // Walk windows: blocks cover every row once, all full but the last.
    for (int h : {1, 3, 4, 5, 8, 9, 320}) for (int rowsPer : {1, 4, 7}) {
        int y = 10, blocks = 0; const int end = 10 + h;
        while (y < end) {
            const int r = dmaplan::blockRows(y, end, rowsPer);
            assert(r >= 1 && r <= rowsPer);
            if (y + r < end) assert(r == rowsPer);
            y += r; ++blocks;
        }
        assert(y == end && blocks == (h + rowsPer - 1) / rowsPer);
    }
    std::puts("test_dma_plan: ok");
    return 0;
}
