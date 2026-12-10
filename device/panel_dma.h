#pragma once
// DMA pixel push for the panels on Arduino's global SPI (Waveshare C5 boards): GDMA feeds SPI2 from two internal
// ping-pong buffers while the CPU copies the next rows from the PSRAM back frame (alert speed approach 2,
// docs/superpowers/specs/2026-12-10-alert-speed-design.md). Arduino SPI stays the bus owner: call push() only inside
// gfx->startWrite()/endWrite() (SPI.beginTransaction held, CS low, the address window and RAMWR already sent).
#include <cstddef>
#include <cstdint>

namespace paneldma {
// Allocate the GDMA TX channel and connect it to SPI2. false: push() must not be called (use the CPU path).
// `scratch`: the buffer push() will be given; it must be DMA-capable internal RAM.
bool begin(const void* scratch);
bool ready();
// Blocks sent by DMA and stalls (each stall turns DMA off) since boot: the [dma] line in the 10 s log.
uint32_t blocks();
uint32_t stalls();
int setupError();   // -1 begin() not called, -2 scratch not DMA-capable, else the esp_err_t of the setup (0 = ok)
// Send the n x h window at (x0, y0) of a back frame with row stride `stride` (pixels), copying each row into the
// front mirror on the way. `work` is internal, DMA-capable, 4-byte aligned scratch of workBytes (split in two).
// false: nothing was sent (a row does not fit half the scratch); send the window another way.
bool push(const uint16_t* back, uint16_t* front, int stride, int x0, int y0, int n, int h, uint8_t* work, size_t workBytes);
}  // namespace paneldma
