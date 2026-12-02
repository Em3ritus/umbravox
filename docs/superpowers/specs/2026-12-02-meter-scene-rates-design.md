# Meter sample-scene rates (short design, 2026-12-02)

Approved by the owner 2026-12-02. Follows `2026-12-02` meter end-to-end fit (C1), which missed the 5-point bar on the
standin (board 110.4%, fitted meter 130.2%).

## Intent
The meter's simulated Scan (`ui/v2/meter.h` `liveScene`, `PASSES`/`STEP_MS`) changes at the wrong rates compared with the
live board, so no fit of the weights can match the board. Make the scene behave like the board in busy RF (worst case for
a performance gate), then refit with the C1 pipeline and re-validate the example and standin themes (5-point bar).

## Measured on the board (private/logs/v2live-cal-2026-12-02.csv, 40 s single-block runs)
Frames ~31 fps radar-only, 28 fps built-in; Wi-Fi count repaints 2.0/s; spectrum 2.4/s; channel label 3.4/s.
Meter today: 10 fps (STEP_MS 100), counts 0.4/s, spectrum static, channel 4.5/s.

## Design
- Cadence: `STEP_MS` 33, `PASSES` 360 (12 s window kept). Measure meter run time in the designer (wasm); if 3x is too slow,
  fall back to `PASSES` 120 (4 s window) and say so.
- Channel: label changes every 294 ms (measured 3.4/s, not the firmware's 220 ms dwell).
- Counts: Wi-Fi, 5 GHz and BLE each +1 every 500 ms. Only Wi-Fi was measured; the other two are the busy-RF assumption.
- Spectrum: one bar of the `channels` array changes every 417 ms (2.4/s); the block repaints whole.
- The goldens' static sample set is untouched; the meter's expected outputs and `sim/test_v2_meter` change deliberately.
- Then: regenerate features (`sim/v2_features`), refit (`tools/meterfit_v2.py --e2e`), re-validate on the board.

## Approaches
- **A (picked): fixed 30 fps cadence, periodic events at measured rates.** Simple and deterministic; error for heavy themes
  (fewer real frames, more events per frame) is a few percent of the event share.
- B: theme-adaptive cadence (estimate frame time from cost, re-run). More faithful but circular and 2x run time.
- C: keep 10 fps and scale event counts per frame. Cheapest, but the time-based radar sweep per frame would stay wrong.

## Non-goals
No firmware change. No change to the goldens' sample set or to the weight-fit pipeline itself.

## Left to the builder
How the spectrum bar value varies (any deterministic change that differs from the previous frame's value), and where the
rate constants are documented.
