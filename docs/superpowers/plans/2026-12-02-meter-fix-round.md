# v2 meter fix round (2026-12-02)

Follows `2026-12-01-v2-meter-calibration.md`. Board validation missed the 5-point bar (Example board 67.1% vs meter
56.2%, standin 115.2% vs 138.4%). The investigation (ledger `.superpowers/sdd/2026-12-01-v2-meter-calibration/progress.md`,
section "Investigation of the validation miss") found three causes. Owner chose a fix round (2026-12-02). Each task fixes
one cause with a model change backed by a measurement or the code, never by tuning numbers until the table fits.

Rules: tests first (show RED) for logic; commits with explicit `git add <files>`, trailer
`Co-Authored-By: Claude <noreply@anthropic.com>` only. No push. Work in `.worktrees/meter-cal`.

## Task 1: a fixed per-frame cost, measured with partial frames
Cause: calibration used full-screen frames only (V2REDRAW), so a fixed frame cost was folded into the per-pixel weights;
`kWeightFrame` is 0.
- Firmware (bench only, `device/main.cpp`, `device/engine_adapter.*`, `device/v2dev.cpp`): `V2REDRAW 1 <y0> <y1>` repaints
  rows y0..y1 (full width) instead of the whole screen; `V2REDRAW 1` keeps today's full repaint; `V2REDRAW 0` off. Add a
  hook (e.g. `invalidateRows`) beside `hookInvalidate`, which marks the band through the runner's own marking path.
- `tools/meterprobe_v2.py` calibration: run every cal theme at full screen and at one band through the middle of its
  calibrated block (the band rows come from the block's rect; a band of about a quarter of the screen height).
- `tools/meterfit_v2.py`: fit F (per frame) from the empty theme's two sizes (cost = F + bg*px), then each type's weight
  from its frames after taking F away; write `kWeightFrame` (in the meter's units: weight*px/1000). Report each type's own
  intercept from its two sizes as a check: if a type's intercept differs from F by more than 1 ms, say so in the notes
  (a per-block fixed cost the model does not have), do not hide it.
- Python tests for the fit (synthetic rows with a known F and weights come back out).

## Task 2: text-like blocks charged for their ink, not their box
Cause: B_VALUE was calibrated on one dense 296x8 line; standin's six 200x24 boxes with short numbers cost about half
what the meter charges. Draw path (`ui/v2/draw.cpp` ~696-790): a text/value/button label draws a bg box only if `bg` is
set, a frame only if `edge`/frame art is set, then glyphs over textW(label, scale) x lineH(scale).
- `ui/v2/meter.h` frameCost: for B_TEXT, B_VALUE (show == SH_TEXT) and B_BUTTON, charge the overlap with the ink rect
  (the label's text extent, placed as draw.cpp places it) at the type weight, plus the box overlap at the bg-fill weight
  only when the block has a bg (the box is otherwise the background). The meter needs the label shown in that frame: take
  it from the runner's per-block state (the same `st.text` draw uses) or compute it the same way; share one placement
  helper with draw.cpp rather than copying the arithmetic.
- `sim/v2_areas` must report the same ink area for cal-text / cal-value / cal-button, so the fit's weight is per ink pixel.
- Tests: a value block with a short number in a tall box costs its ink extent; a block with bg costs its box too;
  builtin_is_green still holds; goldens unchanged (the meter is not in them, check).

## Task 3: the meter's scene changes like live Scan
Cause: `v2sample::demo(pal, now)` is static apart from the sweep and the clocks, so the meter repaints only the radar; the
board repaints 28-41% more pixels per frame (counts and channel change live).
- In the meter's feed only (the goldens' sample set stays static): the channel hops at the firmware's channel dwell (find
  the constant in `device/`, cite it), and the three counts each rise by 1 on a fixed period (state the period and why in
  a comment: one new signal per band every 2 s unless the firmware or logs give a better figure).
- Test: the meter's mean composed area per frame on builtin Scan is above the radar-only figure (17748 px) and the
  counts' and channel's rects are in some frames.

## Task 4: board
Build ws-c5-35-v2, check the new string is in the elf, flash (esptool --no-stub), hardware gate (bootprobe, 12/12, frame
time no worse than 13.9 ms), recalibrate (meterprobe_v2 full + band), meterfit_v2, tests, re-validate (owner on Scan
~6 min), table board % vs meter % for builtin / example / standin. Pass = within 5 points. A miss is reported, not tuned.
