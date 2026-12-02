# v2 Meter Per-Pass Cost Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The v2 meter charges the fixed cost of every compose pass (one region x one 16-row strip), measured on the
Waveshare per block type, so the board validation meets the spec's 5-point bar.

**Architecture:** `v2frame::slice` (ui/v2/frame.h) calls `compose` once per region per strip; `v2draw::compose`
(ui/v2/compose.h) skips blocks whose box misses the pass and runs `drawBlock` setup for every block it touches. The board
measured ~40 us per pass with no blocks and ~387 us per pass on the built-in Scan (ledger, "Per-pass experiment";
private/logs/v2rect-2026-12-02.csv). The meter (ui/v2/meter.h) charges pixels only. This plan adds
`kWeightPass + sum over touched blocks of kPass[type]` per pass, measured by repainting the same rect as 1 and as 8 column
regions (same pixels, 8x the passes), and refits the pixel weights net of the pass cost.

**Tech Stack:** C++17 header code (ui/v2), host tests in sim/ (make), Python 3 tools with unittest, ESP32-C5 firmware (PlatformIO, env ws-c5-35-v2).

**Spec:** docs/superpowers/specs/2026-12-01-v2-meter-calibration-design.md (validation bar, units, gate); evidence and
decision: `.superpowers/sdd/2026-12-01-v2-meter-calibration/progress.md` sections "Night results" and "Per-pass experiment"
(local ledger, not tracked), owner decision 2026-12-02 "model it".

## Global Constraints

- Branch `meter-cal`, worktree `.worktrees/meter-cal`. Commit as `Em3ritus <152051018+Em3ritus@users.noreply.github.com>`,
  one trailer only: `Co-Authored-By: Claude <noreply@anthropic.com>`. No push.
- Meter units: cost = sum(px x weight) / 1000; weights are ns/px scaled so text = 1000; a fixed term X us is stored as
  round(X x k), k = 1000 / text ns, and added as `X_units * 1000` before the /1000 (as `kWeightFrame` is today).
- Pass = one call of `compose` in `v2frame::slice`: rows mode (no regions) = each strip of [y0, y1), full width; region
  mode = each region overlapping each strip, columns clipped to [0, 480). A block "touches" a pass when its box (`b.r`, not
  its ink) overlaps the pass rect `{lo, sy, hi - lo, sh}`: the test in `v2draw::compose`.
- Firmware changes need the hardware gate: `~/.platformio/penv/bin/python tools/bootprobe.py --port /dev/ttyACM0 --frames 70`,
  12/12 clean and compose/frame <= ~14 ms. Flash per `docs/lessons.md` #15 (esptool --no-stub), never `pio -t upload`.
- Tests first, show RED. Run as `make -C sim X && ./sim/X`; tools: `cd tools && python3 -m unittest discover -s tests`.

## Review Focus

1. A rect as wide as the panel composes as rows (`Runner::regions` returns 0 when the regions cost >= the rows): its passes
   are strips, not parts x strips. The probe keeps calibration rects under 480 wide (Task 3 test).
2. Region-mode shapes: the meter must iterate the same strips as `v2frame::slice` (it walks [y0, y1) of the slice range,
   not the region's rows). Task 2 pins the meter's count to a counting run of `v2frame::slice` itself.
3. Another block's box overlapping a calibration rect would put its pass cost into the measured type's. The probe
   refuses such a theme (Task 3 test).
4. Text-like blocks: touch counts on the box, the pixel overlap (`ovl`) stays on the ink. Task 3 test with a text block.
5. Older CSVs (no parts/passes/touch columns, no rect rows): the fit annotates them via `--annotate` and fits with
   pass weights 0, saying so, like the no-band case (Task 3 test).

---

### Task 1: Rect split into column regions (runner + firmware)

**Files:**
- Modify: `ui/v2/runner.h` (`invalidateRect`, `benchRect_`), `device/main.cpp` (V2REDRAW parser), `device/engine_adapter.{h,cpp}`
  (`v2Redraw`, `FrameLogState`, `v2RedrawRect`), `device/v2dev.cpp` (`hookInvalidateRect`)
- Test: `sim/test_v2_runner.cpp`

**Interfaces:**
- Produces: `void Runner::invalidateRect(int x, int y, int w, int h, int parts = 1)`: `parts` (1..MAX_REGIONS) equal
  column regions, part i = columns [x + w*i/parts, x + w*(i+1)/parts); held for the next present (as today).
  Hook: `void (*invalidateRect)(int x0, int y0, int x1, int y1, int parts)`. Serial: `V2REDRAW 1 y0 y1 x0 x1 [n]`,
  n default 1, refused outside 1..12 or when x1 - x0 + 1 < n, echo `v2redraw: on y0 y1 x0 x1 n` (always five numbers
  for the rect form).

- [ ] **Step 1: Failing test** `invalidate_rect_parts_are_regions`: as `invalidate_rect_composes_one_region`, with
  `invalidateRect(100, 120, 80, 80, 8)`; expect `regions()` n == 8, region i == `{100 + 10*i, 120, 10, 80}`, strips 112..208.
- [ ] **Step 2:** `make -C sim test_v2_runner && ./sim/test_v2_runner` -> compile error / FAIL.
- [ ] **Step 3:** Implement in runner, then hook, adapter (`bandparts` field next to `bandx0/bandx1`), parser.
- [ ] **Step 4:** Runner test passes (all checks); `make -C sim -j test` rc 0; `pio run -e ws-c5-35-v2` SUCCESS and
  `grep -c -a "v2redraw: on %d %d %d %d %d" .pio/build/ws-c5-35-v2/firmware.elf` = 1.
- [ ] **Step 5:** Commit `feat(meter-cal): V2REDRAW rect in n column regions`. The controller flashes and runs the gate.

### Task 2: Meter pass term

**Files:**
- Modify: `ui/v2/meter.h` (`detail::frameCost`, new `detail::passes`), `ui/v2/meter_weights.inc` (new constants, zero)
- Test: `sim/test_v2_meter.cpp`

**Interfaces:**
- Consumes: `v2loop::Shape {n, r[], y0, y1}` (ui/v2/loop.h).
- Produces: `inline uint32_t detail::passes(const v2loop::Shape& sh, const v2theme::Theme& t, int screen, uint32_t* touch)`:
  the number of compose passes the shape makes; `touch` (nullable, `t.screens[screen].n` entries) gets per screen-block
  the number of passes its box overlaps. In `meter_weights.inc`: `constexpr uint32_t kWeightPass = 0;` and
  `constexpr uint32_t kPass[B_TOUCHPAD + 1] = {0};` (meter units per pass; written by Task 3's fit).
  `frameCost` adds `(kWeightPass * passes + sum_i kPass[type_i] * touch[i]) * 1000` before the /1000.

- [ ] **Step 1: Failing tests** in `test_v2_meter.cpp`:
  `passes_match_slice`: for every shape of `v2meter::run(builtin, builtin, 0, 0, nullptr, &shapes)`, `detail::passes`
  equals the number of `compose` calls `v2frame::slice` makes on the same shape (a counting lambda; stage that ignores
  its input; rows mode = `n == 0`, regions = `sh.r, sh.n`), and each block's touch equals the count of those calls whose
  `S` rect overlaps the block box. Expect at least one region-mode shape in the run (guards a vacuous pass).
  `passes_rows_full_screen`: a rows shape 0..320 gives 20 passes; a 480x320 block touches 20.
  `pass_weights_zero_keep_costs`: with the shipped zeros, `run()` figures for every built-in screen equal those before
  the change (record them from `dump()` at HEAD into the test as constants).
- [ ] **Step 2:** `make -C sim test_v2_meter && ./sim/test_v2_meter` -> FAIL (no `passes`).
- [ ] **Step 3:** Implement `passes` by walking strips sy = y0, y0+16, .. < y1 exactly as `v2frame::slice` does; use it
  in `frameCost`. Update the comment above `frameCost` (the cost now has three parts).
- [ ] **Step 4:** Test passes; `make -C sim -j test` rc 0 (goldens unchanged: weights are 0).
- [ ] **Step 5:** Commit `feat(meter): per-pass cost term (weights 0 until calibrated)`.

### Task 3: Probe rect pairs, CSV annotation, fit

**Files:**
- Modify: `tools/meterprobe_v2.py`, `tools/meterfit_v2.py` (docstrings too)
- Test: `tools/tests/test_meterprobe_v2.py`, `tools/tests/test_meterfit_v2.py`

**Interfaces:**
- Consumes: Task 1's serial form; Task 2's .inc names.
- Produces:
  - CSV columns appended: `parts, passes, touch` (parts 0 = full or band run; touch = passes touching the measured block).
  - `rect_for(folder, ink=None) -> (y0, y1, x0, x1)` inclusive: rows = `band_for`'s rows; columns = the measured block's box
    columns clipped to the panel, centred, at most 240 wide, at least 16; cal-empty: columns 120..359. Raises SystemExit
    when another block's box (the tap-hook group included) overlaps the rect, or the width would be under 16.
  - `pass_counts(y0, y1, x0, x1, parts, box) -> (passes, touch)`: strips are 16-row, 0-aligned; full-width rows
    (x0 = 0, x1 = 479, parts 0) count one pass per strip; `box` None = touch 0.
  - Probe plan per cal theme: full, band (as today), then rect at parts 1 and parts 8 (`--runs` each). `--rect-only`:
    only the rect pairs (Task 4 reuses the earlier full and band rows).
  - `meterprobe_v2.py --annotate IN.csv --themes DIR --out OUT.csv`: adds the three columns to an older CSV from the
    band rows and each theme's block box (parts 0).
  - `fit()` returns `(weights, bg, frame, notes, wpass, kpass)`; `render()` writes `kWeightPass`, `kPass[]`.
- Fit: P0 (us/pass) from cal-empty's rect pair: (us8 - us1) / (passes8 - passes1). Per type with a rect pair:
  P_T = ((us8 - us1) - P0 (passes8 - passes1)) / (touch8 - touch1). Every row's us is first reduced by
  P0 x passes + P_T x touch; the existing bg / F / weight fit then runs on the reduced values. Types without a pair get
  P_T = the largest measured (as unmeasured weights get the largest). Refused (exit 2): P0 <= 0, a negative P_T beyond
  -10% of P0 (noise floor; clamp smaller negatives to 0 and list them). No rect rows at all: P = 0, note "no pass rows".

- [ ] **Step 1: Failing tests:** `pass_counts(144, 175, 0, 479, 0, None) == (2, 0)`; `pass_counts(32, 287, 210, 269, 1,
  (200, 0, 100, 320)) == (16, 16)`; same at parts 8 == (128, 128); `rect_for` on a theme whose block is 480 wide gives a
  rect at most 240 wide (Review Focus 1);
  overlap with a second block refused (Focus 3); a text theme's rect touch on the box while ovl on the ink (Focus 4);
  `--annotate` adds columns with parts 0 and the right passes for a band row and a full row (20); fit on a synthetic CSV
  built from known F, bg, w_text, w_value, P0 = 40 us, P_text = 100 us recovers them within 1%; fit with no rect rows
  gives P = 0 and the note (Focus 5); rect command format `V2REDRAW 1 y0 y1 x0 x1 8` and its echo.
- [ ] **Step 2:** Run, expect FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `cd tools && python3 -m unittest discover -s tests` OK (123 + new).
- [ ] **Step 5:** Commit `feat(meter-cal): rect-pair calibration and per-pass fit`.

### Task 4: Calibrate on the board, refit, goldens (controller runs the board)

- [ ] **Step 1:** Flash Task 1's firmware (if not yet), gate 12/12.
- [ ] **Step 2:** `--annotate` private/logs/v2cal-2026-12-02-merged.csv -> v2cal-2026-12-02-merged-ann.csv (compose code is
  unchanged since it was measured: reused for full and band rows).
- [ ] **Step 3:** `meterprobe_v2.py --rect-only --runs 2`,
  all cal-* themes, unattended (~1 h) -> private/logs/v2cal-2026-12-02-rect.csv; check every rect row's drawn px equals
  the rect's strip-rounded area (a lost rect falls back to rows: the 6992e56 lesson).
- [ ] **Step 4:** Concatenate, `tools/meterfit_v2.py ... --out ui/v2/meter_weights.inc`; `make -C sim -j test`; refresh
  sim/v2_goldens.json meter figures as 4165a21 did (render hashes and statuses must not change: list any that do).
- [ ] **Step 5:** Commit `feat(meter): calibrated per-pass weights` with the fit notes in the body.

### Task 5: Validate and report

- [ ] **Step 1:** Unattended preview: `meterprobe_v2.py --validate --runs 1 --out private/logs/v2val-...-pass-notouch.csv`.
  Compare with the meter's ratios (example, standin vs builtin); record in the ledger.
- [ ] **Step 2:** The spec's touched validation with the owner (timing cue first: ~6 min touching Scan).
- [ ] **Step 3:** Report the table (board % vs meter %, both themes, 5-pt bar) to the owner; final review of the
  branch's new commits (Opus: meter math and fit), one fix round; then superpowers:finishing-a-development-branch.
