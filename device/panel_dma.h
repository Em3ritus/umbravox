#pragma once
// DMA pixel push for the Waveshare C5 panels on Arduino's global SPI: GDMA feeds SPI2 from two internal ping-pong
// blocks while the CPU copies the next rows from the PSRAM back frame (alert speed approach 2,
// docs/superpowers/specs/2026-12-10-alert-speed-design.md). Arduino SPI stays the bus owner: call push() only inside
// gfx->startWrite()/endWrite() (SPI.beginTransaction held, CS low, the address window and RAMWR already sent).
// Other boards (the CYD engine build included) get stubs: begin() returns false and the CPU path is used.
#include <cstddef>
#include <cstdint>

namespace paneldma {
// Allocate the GDMA TX channel and connect it to SPI2. `scratch` (scratchBytes long) is the buffer push() will be
// given: DMA-capable internal RAM, aligned to the channel's constraint. false: use the CPU path.
bool begin(const void* scratch, size_t scratchBytes);
bool ready();
// Blocks sent by DMA, stalls (a stall turns DMA off), the setup result and the DMA alignment: the [dma] log line.
uint32_t blocks();
uint32_t stalls();
int setupError();   // -1 begin() not run, -2 scratch not DMA-capable, -3 scratch misaligned or small, -4 alignment > 4, else esp_err_t (0 = ok)
uint32_t alignment();

enum class Push { Sent, NotSent, Stalled };
// Send the n x h window at (x0, y0) of a back frame with row stride `stride` (pixels), copying each row into the
// front mirror on the way. NotSent: nothing was sent (a row does not fit a block); send it another way.
// Stalled: part of the window reached the mirror but not the panel; the caller must repaint the whole frame, and
// later calls use the CPU path (ready() is false).
Push push(const uint16_t* back, uint16_t* front, int stride, int x0, int y0, int n, int h, uint8_t* work, size_t workBytes);
}  // namespace paneldma
