# v2 meter: end-to-end fit over complete themes (C1)

Date 2026-12-02. Branch `meter-cal` (base a572598). Follows `2026-12-01-v2-meter-calibration-design.md` and the pass-cost
plan `docs/superpowers/plans/2026-12-02-meter-pass-cost.md`; numbers in `.superpowers/sdd/2026-12-02-meter-pass-cost/progress.md`.

## Intent

The meter (`ui/v2/meter.h`) predicts what a theme's Scan screen costs on the Waveshare, as a percentage of the built-in.
Its weights come from isolated `cal-*` themes (one block each, timed under V2REDRAW). That passes on the example
(meter 65.1% vs board 67.9%) and fails on the standin (129.8% vs 113.0%; bar is 5 points). Two isolated fixes in a row
(radar pair, scale-2 value weight) hit effects that only show on composite screens: the radar re-composing under live
animation, scale-2 text cost following clipped glyph columns, host sample ink differing from board text. The owner chose
to fit the meter's weights end to end: time complete live screens on the board, use them as training rows next to the
`cal-*` rows, and judge on held-out themes.

## Goals

- New weights in `ui/v2/meter_weights.inc` such that, on the held-out example (`docs/v2/examples/blocks-demo`) and
  standin (`private/agent/cal/standin`), the meter's avg percentage of the built-in is within 5 points of the board's.
- A repeatable pipeline: training themes in the repo, a probe mode that times any list of themes live, a host tool that
  gives the meter's per-feature counts for a theme, and a fit that uses both.

## Non-goals

- New meter inputs (overlap with radar, scale-2 by box area, per-call state). If the held-out bar is missed with the
  existing features, that is the finding; it goes to the owner as the case for those (option 2), not added here.
- Firmware changes. The board stays on ws-c5-35-v2 @65650da.
- The touched-validation step and the final review (after this, as in the state record).

## Anti-goals

- Held-out leakage: the example and the standin never enter the fit, and the training themes do not copy their layouts
  (same block types are fine; same arrangement is not).
- A fit that only works because of row counts: the `cal-*` rows (thousands of frames per theme) must not drown the
  handful of composite rows, nor the reverse.
- Weights that differ between the fit's model and the meter: the fit's prediction for a row must be exactly what the
  meter computes with those weights.

## Constraints

- Meter units: 1 unit = 0.22 us (k = 1000 / text ns). `kPass`, `kWeightPass`, `kWeightFrame` are in meter units;
  `kWeight`, `kWeightX2`, `kWeightBg` are scaled so text = 1000 (see `tools/meterfit_v2.py` docstring).
- The meter's Scan run is the sample scene (`v2sample::demo` + `liveScene`, sweep animating), not live RF. The board's live
  screen shows real data. The end-to-end fit absorbs that gap on purpose: the designer also only has the sample.
- Probe: about 1 run in 4 drops on "no reply"; each theme needs >= 2 good runs. Radar themes vary ~11% run to run
  (live RF), so the spread limit for live rows is 0.12. Python probe output to a file: `python -u`.
- `meter.h` is not compiled into `device/`: no board gate is needed for weight changes; host tests and goldens are.

## Approaches (the how)

Training data (owner picked A):
- **A, picked:** 5 new composite training themes built for this (below).
- B: every screen of the built-in. Rejected: one style, the fit leans to the built-in.
- C: rotate the three real themes (train on two, test on one). Rejected: too little data, loses the held-out set.

Fit (my pick, owner handed me the how):
- **1, picked:** refit the meter's existing features with non-negative least squares (NNLS) over `cal-*` rows + composite
  live rows. `kWeightX2` (today = `kWeight`) becomes a fitted column. Only numbers change; the meter code does not.
- 2: add meter features (overlap, box-area scale-2). Rejected for now: more unknowns than 6 composite rows can pin, and
  it changes the meter and all its tests. It is the fallback if 1 misses.
- 3: composite rows only. Rejected: fewer rows than weights.

## Design

### 1. Training themes

Five themes, `docs/v2/examples/train-1` .. `train-5`, each with a Scan screen (the screen the meter and `--validate`
time) plus whatever the loader needs. Together they must vary the features the composite rows are there to pin:

- value blocks at scale 1 and scale 2, few (2) and many (8), some over the radar and some away from it;
- at least one theme with no radar (separates radar cost from everything else);
- the Scan-screen types (radar, spectrum, channel, badge, group, count) at other sizes and positions than the real themes;
- at least two themes with list, chart or text/para blocks, so composite rows touch those types too.

None copies the example's or the standin's arrangement. Each loads on the host (`sim` loader) and on the board.
Exact layouts are the builder's call.

### 2. Probe: live runs of any theme

`tools/meterprobe_v2.py --validate` already times a theme live (no V2REDRAW, sweep animating, 60 s, mean compose time
per frame). Add `--live THEME...` (folders): the same measurement for any list of themes, `--runs N` runs each, rows
written to the CSV with `parts 0, band 0` and a marker that they are live (a `live` column = 1, or a mode column; the
builder's call, documented in the docstring). The built-in is always timed in the same session (the percentage base).
`--validate` stays as it is (example + standin + built-in).

### 3. Meter feature counts on the host

The meter's frame cost is a weighted sum. Expose that sum's terms: a function in `meter.h` (e.g.
`v2meter::features(...)`) that walks exactly what `run()` walks and returns, averaged over frames 1..end the way `avg` is,
the count per feature: background px, frames that composed, compose calls (passes), per type ink px at scale 1, per type
ink px at scale >= 2, per type touching calls. `frameCost` must be the dot product of these counts with the weights, so
the two cannot drift: a test asserts `dot(features, current weights) == run().avg` (within integer rounding) for the
built-in, example and standin. A small host program (`sim/`, built by the Makefile like `v2_goldens`) prints the
features of one or more theme folders as CSV for the fit.

### 4. The fit

`tools/meterfit_v2.py` gains an end-to-end mode (`--live live.csv --features feats.csv`) alongside today's analytic fit:

- Unknowns: `kWeightBg`, `kWeightFrame`, `kWeightPass`, `kWeight[t]`, `kWeightX2[t]`, `kPass[t]` (all >= 0).
- Calibration rows: every `cal-*` theme row the analytic fit uses today (full, band, rect), each expressed in the same
  features (F, bg px, the measured type's ink px at its scale, passes, touching calls), with its median run time.
- Composite rows: one per training theme and the built-in: the board's live mean us/frame (median over runs) against the
  host feature counts.
- Residuals are relative (divided by the measured time). The two row groups get equal total weight (each group's rows
  share it), so 5-6 composite rows count as much as all cal rows together. Solve with `scipy.optimize.nnls`.
- A feature no row touches keeps today's value and is listed in the notes, never set to 0 silently.
- Output: the `.inc` as today, plus a report: each row's measured vs predicted, the per-group error, and each weight's
  change from today's.
- Sanity check (a test): with no composite rows, the NNLS weights match today's analytic weights within 10% on every
  type that has a cal row.

### 5. Judging

After the fit: run `--validate` (example, standin, built-in; 2 runs) on the board in the same session as the training
runs, and the meter (`scan_pct`-style, from the new weights) on the same three. Pass = both held-out meter percentages
within 5 points of the board's. Report absolute ms too.

- Pass: commit the weights, update tests/goldens that depend on them (meter tests, `v2calib-check`), then touched
  validation with the owner as planned.
- Miss: commit the pipeline (themes, probe, features, fit) but not the weights; stop and report the per-row residuals to
  the owner with the case for option 2.

### Tests

Probe and fit logic test-first (unittest, as the existing 162 tools tests): live-row CSV parsing, group weighting,
NNLS on a synthetic set with known weights recovered, untouched feature kept, refusal paths (too few runs, spread).
C++: the features/frameCost identity test. `make -C sim -j test` and the tools suite green on every commit.

## Settled after the builder check (my calls, owner to check)

1. **Board noise when judging.** The board figure for a theme is the median of its `--validate` runs. If two runs of the
   example or the standin differ by more than 5 points of percentage, take a third run and use the median of three. The
   verdict and the run-to-run range both go in the report, so a pass inside the noise is labelled as one.
2. **The `features()` refactor lands even if the fit misses.** It has to be bit-identical: the old weights give exactly the
   same `run()` results, so the goldens and meter tests stay unchanged. That is a test in the same commit.
3. **`fit` blocks** (text scale picked at draw time) count as scale 1, as `blockWeight` does today (`meter.h` ~75-79).
4. **Units stay fixed.** k (1 unit = 0.22 us) is not re-derived. The fit solves in microseconds and converts with today's
   k, so the text `kWeight` is a free unknown like the others and need not stay 1000. The fit writes rounded integers
   (`uint16_t` / `uint32_t` as declared; it refuses a value that does not fit). The judging and the identity test use the
   rounded `.inc`.
5. **No prior or ridge term.** The cal rows pin every type that has a cal theme, so the fit is not underdetermined. The
   composite rows can only shift those values, within what the cal rows tolerate. A `kWeightX2[t]` that no row touches
   keeps today's value, as in section 4. The report lists each weight's change, so a large move is visible.
6. **The radar frozen-sweep pair rows** are part of the cal rows, as in today's fit. Live rows animate the sweep, which is
   the point: the fit reconciles the two.
7. **Coverage check on held-out themes:** it is allowed to read *which* features the example and the standin use (which
   types, which scales, non-zero or not), so that the training set covers them. Copying their layout or using their
   timings is not allowed.
8. **Board runs** are done by the controller (the main session) on /dev/ttyACM0, as in the pass-cost plan. Subagents do not
   touch the board.

## Left to the builder

Training theme layouts; the CSV marker for live rows; the feature program's name and output columns; how cal rows are
assembled into features (reuse `read_areas`, `pass_counts`); NNLS row scaling details beyond "relative, equal group
weight".

## Board time

Training: 6 themes (5 + built-in) x 3 runs x 60 s plus switching, about 25-30 min, plus re-runs for drops. Validation:
3 themes x 2 runs, about 10 min. Board on /dev/ttyACM0, firmware unchanged.
