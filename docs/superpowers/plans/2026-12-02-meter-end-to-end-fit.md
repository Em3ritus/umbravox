# v2 meter end-to-end fit Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Refit the v2 meter's existing weights with NNLS over the `cal-*` rows plus live board timings of 5 new composite training themes and the built-in, judged on the held-out example and standin (5-point bar).

**Architecture:** The meter exposes the counts behind its frame cost (`v2meter::Features`), and its cost becomes their dot product with the weights, so the fit and the meter cannot drift. A host program prints those counts per theme. The probe times any theme live (`--live`). `meterfit_v2.py --e2e` builds one row per cal measurement and per live theme in those same counts and solves with `scipy.optimize.nnls`.

**Tech Stack:** C++17 header (`ui/v2/meter.h`), sim Makefile, Python 3 + scipy/numpy (tools), unittest.

**Spec:** `docs/superpowers/specs/2026-12-02-meter-end-to-end-fit-design.md` (read it, including "Settled after the builder check").

Work in the worktree `.worktrees/meter-cal` (branch `meter-cal`, base 9dda8f0).

## Global Constraints

- Commit trailer, exactly one line: `Co-Authored-By: Claude <noreply@anthropic.com>` (no model name, no session line). Author `Em3ritus <152051018+Em3ritus@users.noreply.github.com>`.
- No firmware change; board stays on ws-c5-35-v2 @65650da. Subagents never touch the board (`/dev/ttyACM0`): Task 5 is the controller's.
- Units fixed: 1 meter unit = 0.22 us (`US_PER_UNIT = 0.22` in the fit). `kWeight`, `kWeightX2`, `kWeightBg` are per-pixel weights where a pixel costs `w / 1000` units; `kWeightFrame`, `kWeightPass`, `kPass` are units per frame / per call / per touching call.
- `fit` blocks count at scale 1 (as `blockWeight`).
- Live rows: `--max-spread 0.12`; each theme >= 2 good runs.
- The example (`docs/v2/examples/blocks-demo`) and standin (`private/agent/cal/standin`) never enter the fit.
- Tests first, show RED. `make -C sim -j test` green on every commit (it runs the tools suites via `v2calib-check`).
- Never write the owner's home path or username into a tracked file.

## Review Focus

1. A live theme with fewer than 2 good runs (probe drops ~1 in 4): the fit refuses with the theme's name, never fits on one run. (Task 4 test `test_e2e_refuses_one_live_run`.)
2. Feature CSV and live CSV disagree on theme names (e.g. `builtin` missing from one): the fit refuses and names the missing themes. (Task 4 test `test_e2e_refuses_missing_features`.)
3. A weight column no row touches (e.g. `kWeightX2[map]`): keeps today's value and is listed, never written as 0. (Task 4 test `test_e2e_untouched_keeps_today`.)
4. A fitted value that does not fit its `.inc` type (uint16 > 65535): refuse, nothing written. (Task 4 test `test_e2e_refuses_overflow`.)
5. A live CSV appended to a cal CSV: the analytic fit and the e2e cal rows ignore rows with `live` = 1. (Task 3 test `test_live_rows_marked`, Task 4 test `test_cal_rows_skip_live`.)

---

### Task 1: Meter features, and frame cost as their dot product (+ host program)

**Files:**
- Modify: `ui/v2/meter.h` (around `passes` .. `frameCost`, ~lines 47-115, and `run()` ~163-201)
- Create: `sim/v2_features.cpp`
- Modify: `sim/Makefile` (target `v2_features` with the same deps line as `v2_areas`, add to `clean`, and make `v2calib-check` depend on it)
- Test: `sim/test_v2_meter.cpp`

**Interfaces:**
- Produces (in `namespace v2meter`):
  - `struct Features { double bgPx, frames, passes; double px1[B_TOUCHPAD+1], px2[B_TOUCHPAD+1], touch[B_TOUCHPAD+1]; };` — `px1/px2` are pixels charged at `kWeight` / `kWeightX2` (scale >= 2 and not `fit`); a text-like block's bg box pixels count in `bgPx`, as today.
  - `void detail::frameFeatures(const v2loop::Shape&, const v2theme::Theme&, int screen, const v2theme::Rect16* ink, Features& add)` — adds one frame's counts (`frames += 1` when the frame composed anything).
  - `uint64_t detail::dot1000(const Features&, const Weights&)` — cost in thousandths of a unit; `struct Weights` holds copies of the six `.inc` tables (`Weights::current()` returns the compiled ones).
  - `frameCost` = `dot1000(one frame's features, Weights::current()) / 1000`, saturated as today: bit-identical to the current result.
  - `Features runFeatures(const Theme& t, const Theme& builtin, int screen, uint8_t palette)` — the same walk as `run()`, summed over frames 1..end that `run()` averages, divided by that frame count.
- Produces (program): `sim/v2_features [--shape Y0 Y1] THEMEDIR|builtin ...` prints CSV, header `theme,frames,bg_px,frame,passes,px1_<type>...,px2_<type>...,touch_<type>...` (types in `meterfit_v2.TYPES` order), one row per argument, values `%.3f`. Default mode: `runFeatures` on the Scan screen (as `scan_pct.cpp`). `--shape Y0 Y1`: one full-width rows frame `Shape{y0,y1,n=0}` on the theme's START screen, entry-frame ink (as `v2_areas`): the cal full (0 320) and band rows. Exit 2 when a theme does not load (reason on stderr), 1 on bad usage.

- [ ] **Step 1: Write the failing tests** in `sim/test_v2_meter.cpp`:
  - `features_dot_is_frame_cost`: for the built-in, `docs/v2/examples/blocks-demo` and `docs/v2/examples/cal-value-x2` Scan/start screen, over every frame shape of `run(..., &shapes)`: `frameCost(sh) == dot1000(features of sh, Weights::current()) / 1000` exactly.
  - `run_features_avg`: `|dot1000(runFeatures(t), current)/1000 - run(t).avg| <= 1` for the same three themes.
  - `features_scale_split`: a block with scale 2 and `fit` false counts in `px2`, with `fit` true in `px1`.
  - `weights_are_parameters`: doubling `Weights.w1[B_TEXT]` in a copy changes `dot1000` only through `px1[B_TEXT]`.
- [ ] **Step 2: Run** `make -C sim test_v2_meter && ./sim/test_v2_meter` (from the worktree: `cd sim && make test_v2_meter && ./test_v2_meter`). Expected: compile error (no `Features`).
- [ ] **Step 3: Implement** `Features`, `Weights`, `frameFeatures`, `dot1000`, `runFeatures`; rewrite `pixelCost`/`passCost`/`frameCost` through them (keep their names and signatures for existing callers). `run()` stays as is apart from using `frameCost`.
- [ ] **Step 4: Run** `cd sim && make test_v2_meter && ./test_v2_meter`, then `make -C sim -j test`. Expected: all pass, and `v2-goldens-check` unchanged (bit-identical).
- [ ] **Step 5: Implement `sim/v2_features.cpp`** and its Makefile target. Check: `cd sim && make v2_features && ./v2_features builtin ../docs/v2/examples/blocks-demo` prints a header and 2 rows with `frames` > 0; `./v2_features --shape 0 320 ../docs/v2/examples/cal-empty` prints `passes` 20.000.
- [ ] **Step 6: Commit** `feat(meter): features behind the frame cost, and v2_features` (+ trailer). Show `git diff --stat HEAD~1`.

### Task 2: Training themes train-1 .. train-5

**Files:**
- Create: `docs/v2/examples/train-1` .. `train-5` (each `theme.json`, `screens/`, `sets/` as `blocks-demo` has them; START screen is the Scan screen)
- Test: `tools/tests/test_train_themes.py`; add it to `v2calib-check` in `sim/Makefile`

**Interfaces:**
- Consumes: `sim/v2_features` (Task 1).
- Produces: five theme folders whose start screen's engine is `scan` (so `meterprobe_v2.expected_screen` and the meter both time Scan).

Coverage the five must give together (spec section 1): value at scale 1 and at scale 2; one theme with 2 values and one with 8; values over the radar box and away from it; one theme with no radar; radar, spectrum, channel, badge, group, count at sizes/positions other than the real themes; list, chart and text or para in at least two themes. No arrangement copies `blocks-demo` or the standin (it is fine to read which types/scales the standin uses: `private/agent/cal/standin`, read-only).

- [ ] **Step 1: Write the failing test** `test_train_themes.py`:
  - `test_all_load_on_scan`: for each `train-N`, `sim/v2_features docs/v2/examples/train-N` exits 0 and `frames` > 0.
  - `test_coverage`: over the five rows' union, nonzero: `px1_value`, `px2_value`, `touch_radar`, `px1_spectrum`, `px1_channel`, `px1_badge`, `px1_group`, `px1_count`, `px1_list`, `px1_chart`, and (`px1_text` or `px1_para`); and at least one theme with `touch_radar` == 0.
  - `test_not_a_copy`: no train theme's Scan screen JSON equals `blocks-demo`'s block list (same types in the same rects).
- [ ] **Step 2: Run** `python3 -B -m unittest discover -s tools/tests -p test_train_themes.py`. Expected: FAIL (folders missing).
- [ ] **Step 3: Write the five themes.**
- [ ] **Step 4: Run** the test, then `make -C sim -j test`. Expected: pass. Also run `./sim/v2_features ../private/agent/cal/standin` (from sim/) and check every nonzero column of the standin is nonzero in the union; report any that is not (do not copy its layout to fix it).
- [ ] **Step 5: Commit** `feat(meter-cal): five composite training themes` (+ trailer).

### Task 3: Probe: `--live` and `--validate --runs`

**Files:**
- Modify: `tools/meterprobe_v2.py` (`csv_rows`, header in `save`, `main` around lines 534-600, docstring)
- Test: `tools/tests/test_meterprobe_v2.py`

**Interfaces:**
- Produces: CSV gains a last column `live` (1 for rows from `--live`/`--validate`, 0 otherwise; older CSVs without it read as 0). `--live FOLDER...`: plan = `builtin` + each folder (theme name = folder name), no V2REDRAW, `--seconds` default 60, `--runs N` honored (default 2). `--validate` honors `--runs` (default 1, as today). Rows: `parts 0, band 0, passes 0, touch 0, live 1`.
- `summarise(by_theme)` unchanged; with `--live` it prints the per-theme mean and percentage as `--validate` does.

- [ ] **Step 1: Write failing tests:** `test_live_rows_marked` (`csv_rows(..., live=True)` ends with 1; default 0; header has `live`); `test_live_plan` (a `live_plan([p1, p2])` helper returns builtin first then the folders, redraw False); `test_validate_runs` (plan builder honors runs=2); `test_old_csv_reads_live_0` (`load_csv` of a CSV without the column gives `live` 0).
- [ ] **Step 2: Run** `python3 -B -m unittest discover -s tools/tests -p test_meterprobe_v2.py`. Expected: FAIL.
- [ ] **Step 3: Implement** `live_plan(folders) -> list` and the column; reuse `measure`/`record` unchanged.
- [ ] **Step 4: Run** the suite and `make -C sim -j test`. Expected: pass.
- [ ] **Step 5: Commit** `feat(meter-cal): live probe runs for any theme` (+ trailer).

### Task 4: End-to-end NNLS fit

**Files:**
- Modify: `tools/meterfit_v2.py` (new functions after `fit`, new flags in `main`, docstring)
- Test: `tools/tests/test_meterfit_v2.py`

**Interfaces:**
- Consumes: `v2_features` CSV (Task 1), `live` column (Task 3), existing `run_medians`, `rect_run`, `read_areas`, `render`.
- Produces:
  - `COLS`: `["bg", "frame", "pass"] + ["w1_"+t for t in TYPES] + ["w2_"+t ...] + ["kp_"+t ...]`.
  - `feature_row(f: dict) -> list[float]` maps a `v2_features` row to COLS (pixel columns divided by 1000, so every column multiplies a weight in units).
  - `cal_rows(rows, feats_full, feats_band, max_spread) -> list[(name, x, target_units)]`: per cal theme, the full row (median via `run_medians`, features `--shape 0 320`) and each band row (features `--shape y0 y1` of that band); per rect pair one difference row (`us8 - us1`; only `pass` and `kp_<type>` nonzero: passes and touch differences from the CSV). Rows with `live` = 1 are skipped.
  - `live_rows(rows, feats, max_spread=0.12) -> list[(name, x, target_units)]`: per theme, median over runs of the run's mean `compose_us`, >= 2 runs (`Refused` otherwise), spread rule as `run_medians`.
  - `e2e_fit(cal, live, today: dict) -> (weights: dict col->int, report: list)`: target = us / `US_PER_UNIT`; each row divided by its target (relative); cal group rows scaled by `sqrt(0.5/len(cal))`, live by `sqrt(0.5/len(live))`; columns all-zero across rows are removed before `scipy.optimize.nnls` and keep `today[col]` (listed in the report); results rounded; `Refused` if any exceeds its type (uint16 for w1/w2/bg/frame, uint32 for pass/kp).
  - `main`: `meterfit_v2.py CAL.csv --areas THEMES --e2e --live LIVE.csv --features FEATS_DIR --out INC` where `FEATS_DIR` holds `live.csv`, `full.csv`, `band.csv` written by the controller with `v2_features`. Today's values read from the current `ui/v2/meter_weights.inc`. Prints per row measured vs predicted (us and %), per-group mean abs % error, each weight's old -> new. Without `--e2e` the tool behaves exactly as today.

- [ ] **Step 1: Write failing tests:** `test_e2e_recovers_known_weights` (synthetic rows from chosen weights, noise-free: recovered within 1 unit); `test_nnls_matches_analytic_on_synthetic` (cal rows only, synthetic from the analytic model: e2e within 10% of `fit()` on every type with a cal row); `test_group_weighting` (1 live row vs 50 cal rows: moving the live row's target moves the fit); `test_e2e_refuses_one_live_run`; `test_e2e_refuses_missing_features`; `test_e2e_untouched_keeps_today`; `test_e2e_refuses_overflow`; `test_cal_rows_skip_live`.
- [ ] **Step 2: Run** `python3 -B -m unittest discover -s tools/tests -p test_meterfit_v2.py`. Expected: the new tests FAIL, the old ones pass.
- [ ] **Step 3: Implement** the functions above.
- [ ] **Step 4: Run** the suite and `make -C sim -j test`. Expected: pass.
- [ ] **Step 5: Commit** `feat(meter-cal): end-to-end NNLS fit over cal and live rows` (+ trailer).

### Task 5: Board runs, fit, judge (controller)

**Files:** `private/logs/v2live-2026-12-*.csv`, `private/logs/v2val-2026-12-*-e2e.csv`; on a pass `ui/v2/meter_weights.inc`, `sim/v2_goldens.json`, meter tests whose expected numbers depend on the weights.

- [ ] **Step 1:** Run (`--live` takes the folders directly) `~/.platformio/penv/bin/python -u tools/meterprobe_v2.py --port /dev/ttyACM0 --live docs/v2/examples/train-{1..5} --runs 3 --out private/logs/v2live-<date>.csv`. Re-run dropped themes, renumbering runs, until each has >= 2 good runs.
- [ ] **Step 2:** Features: `cd sim && make v2_features`; `./v2_features builtin ../docs/v2/examples/train-{1..5} > FEATS/live.csv`; `--shape 0 320` over every `private/agent/cal/cal-*` → `full.csv`; each cal theme's band, `--shape y0 y1+1` with (y0, y1 inclusive) from `meterprobe_v2.band_for(folder, ink_rect(folder))` → `band.csv` (a `band` column names the rows count, to match the cal CSV's band rows).
- [ ] **Step 3:** Fit: `python3 tools/meterfit_v2.py private/logs/v2cal-2026-12-02-all.csv --areas private/agent/cal --max-spread 0.12 --e2e --live private/logs/v2live-<date>.csv --features FEATS --out private/agent/cal/candidate-weights.inc`. Read the report: per-group error, large weight moves.
- [ ] **Step 4:** Validate: `--validate --themes private/agent/cal --runs 2 --out private/logs/v2val-<date>-e2e.csv`; if the example's or the standin's two runs differ by > 5 points, `--runs 1` again and take the median of three. Meter: build `private/agent/tools/scan_pct.cpp` against the candidate `.inc` (copy it in place, uncommitted) and run it on blocks-demo and standin. Report percentages and absolute ms (0.22 us/unit) for all three themes.
- [ ] **Step 5: Judge.** Pass (both within 5 points): commit the `.inc`, regenerate `make -C sim v2-goldens`, fix weight-dependent meter test numbers, `make -C sim -j test` green, commit `feat(meter): end-to-end fitted weights` (+ trailer) with the board figures and run ranges in the message. Miss: revert the `.inc`, record the residual table in the ledger, stop and report to the owner (option 2 case).
