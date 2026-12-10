# Alert speed (2026-12-10)

Short design. The owner asked for faster alerts ("they always looked a bit choppy but this time it's worse"), then
handed the work over for the night ("keep going"); the calls below are Claude's, marked as such, for the owner to check.

## Intent
Alerts on the Waveshare run at ~6.6 fps (built-in theme, main 93e0def). Make them visibly smoother without changing
what any alert looks like.

## What the board says (same session, built-in theme, FRAMELOG 1 + TEST; logs private/logs/alertfps-*-2026-12-10.txt)
- Not a frame-rate regression: main 152 ms median gap, 180 ms after layer 1, 184 ms before it. Main pushes ~5x the
  pixels per frame (p50 89424 vs 18551): more of the screen redraws top to bottom each frame, which likely reads as
  choppier even at a higher rate.
- Per alert frame on main ([eng] totals over an alert period): compose ~37 ms, transfer ~52 ms, compare/copy ~38 ms.
  Two thirds of the frame is moving pixels, not drawing them.

## Goals / non-goals
- Goal: cut transfer and compare/copy cost on the device; measure each step on the board.
- Non-goal: changing alert visuals, the theme format, or the meter (recalibration is a separate step later).
- Anti-goal: anything that can corrupt the SD card's use of the shared SPI bus, or a slower scan frame (bootprobe gate).

## Approaches
1. Cheaper pushes on the CPU (picked first, Claude's call): send whole rows through Arduino SPI's own pixel writer
   (one bus lock per row, hardware-sized 64-byte chunks, swap in the copy) instead of Arduino_GFX's 32-pixel calls
   (a lock and a software byte swap every 32 pixels); fold the front-mirror copy into the push pass so each pushed
   pixel is read from PSRAM once.
2. DMA pushes (GDMA from internal ping-pong buffers, CPU fills the next while the bus sends): push cost falls to wire
   time (~61 ms for a full screen) and frees the CPU. Only if 1 leaves transfer far above wire time; needs care with the
   SD card on the same bus (hold the Arduino SPI transaction for the whole push).
3. Compose only what changed (dirty tiles for video and the rite): biggest win for small motion, most code. Later.

## Design (approach 1)
- device/engine_adapter.cpp present sink: per row, `SPI.writePixels(row, bytes)` straight from the PSRAM back frame
  (odd widths: send the even part, then the last pixel from a padded internal buffer: never over-read PSRAM).
- ui/frame_present.h: a present variant whose sink also updates the front mirror, so present skips its own
  memcpy back->front. Host-tested: same rectangles, same pushed count, front == back afterwards.
- Each step measured with the same alertfps run and the bootprobe gate.

## Approach 2 (DMA push, built after approach 1 left transfer at ~73 ms per alert frame)
- device/panel_dma.cpp: one AHB GDMA TX channel connected to SPI2, two ping-pong blocks of up to 4092 bytes carved
  from the existing internal strip buffer `buf_` (no new buffer). Per rectangle the CPU fills one block (whole rows,
  read once from the PSRAM back frame, written to the front mirror and byte-swapped into the block: ui/row_swap.h,
  host-tested) while the bus sends the other. Done inside gfx->startWrite()/endWrite(), so Arduino SPI stays the bus
  owner; SPI2's user and dma_conf registers are put back afterwards. A block that does not finish in 20 ms turns DMA
  off for the session (the CPU loop is the fallback, also used if the channel cannot be set up). The 10 s log has a
  `[dma]` line (on, setup error, blocks, stalls).
- Board (Waveshare, built-in theme, TEST): alert frame gap median 145 -> 98-107 ms over four runs; transfer per alert
  frame ~74 -> ~37 ms (wire time ~36 ms); scan compose unchanged. A panel GRAM read-back of a 16-pixel test pattern
  written by the DMA path and by the CPU path gave identical bytes. SD reads and writes still work with DMA pushes
  between them.
