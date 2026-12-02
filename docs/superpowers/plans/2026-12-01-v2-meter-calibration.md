# v2 meter calibration Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The v2 meter's block weights come from the Waveshare, it gates each screen on its average frame, and the board
confirms its predictions within 5 percentage points.

**Architecture:** Bench-only firmware switches (FRAMELOG on every v2 screen with a compose-only line, `V2REDRAW` to force
full composes) let a probe time one calibration theme per block type; a fit turns the timings into
`ui/v2/meter_weights.inc` (+ a per-frame constant). The host meter (`ui/v2/meter.h`, also in wasm) gains an average-frame
cost and budget; the designer shows it.

**Tech Stack:** C++17 (sim host, ESP32-C5 firmware, emscripten), Python 3 (tools, `unittest`), JS (designer, `node --test`).

**Spec:** `docs/superpowers/specs/2026-12-01-v2-meter-calibration-design.md` (read it first, including "Settled after the
builder check").

## Global Constraints

- Work in `git worktree add .worktrees/meter-cal -b meter-cal`. Commits end with exactly one trailer:
  `Co-Authored-By: Claude <noreply@anthropic.com>` (no model name, no session line). Never push.
- Tests first, show RED. Run tests as `make X && ./X` (sim) / `python3 -B -m unittest discover -s tools/tests -p <file>` /
  `npm test`. Show `git diff --stat` before claiming a file changed.
- `ui/v2/meter.h` is HOST AND WASM ONLY: never include it from `device/`.
- Firmware hooks are bench-only, off at boot, never in NVS, and add **no .bss** on `ws-c5-35-engine` (state goes in
  `FrameLogState`, which lives in PSRAM). Normal drawing is unchanged when both are off.
- v1 tools keep their behaviour: `tools/meterprobe.py`'s `_FRM` regex and `[frm]` lines stay byte-identical; existing
  `test_meterprobe.py`, `test_meterfit.py`, `test_bootprobe.py`, `test_meter` stay green.
- Budget numbers unchanged: `BUDGET_PCT = 115`, `AMBER_PCT = 90`. Weights stay integers with text = 1000.
- Waveshare: `/dev/ttyACM0`; flash with `esptool --no-stub` (`docs/lessons.md` #15), never `pio -t upload`. Hardware gate
  after any firmware change: `~/.platformio/penv/bin/python tools/bootprobe.py --port /dev/ttyACM0`, 12/12 clean, median
  scan draw not past ~14 ms, FRAMELOG and V2REDRAW off.
- Never claim a board result that was not run. Board steps need the owner present (board plugged in, screen touched).

## Review Focus

1. A theme whose screens are all static (no frame after entry composes) must get avg 0 and judge on entry alone, not
   divide by zero or go RED. Test in Task 1.
2. The built-in theme must still judge GREEN on every screen after the new weights land. Test exists (`builtin_is_green`);
   Task 7 re-runs it with the board weights.
3. FRAMELOG on a v1 screen (no v2 theme) must print exactly today's `[frm]` lines and no `[fv2]` line. Task 2 checks it
   on the board; Task 4's parser test feeds mixed lines.
4. A probe run where a theme is refused by the board (falls back to built-in) must not record built-in frames under that
   theme's name. Task 4 test.
5. A fit on a CSV with one type's runs spreading more than 10%, a missing type, or a negative weight must refuse and write
   nothing. Task 5 tests.

---

### Task 1: Meter judges the average frame

**Files:**
- Modify: `ui/v2/meter.h`, `ui/v2/meter_weights.inc` (add `kWeightFrame = 0` for now; the generator comment says so)
- Modify: `sim/bench_v2_weights.cpp` (`--write` also writes `kWeightFrame = 0`, so the bench stays a valid writer)
- Test: `sim/test_v2_meter.cpp`
- Modify: `sim/v2_goldens.cpp` (print avg beside entry/slow)

**Interfaces:**
- Produces: `struct Cost { uint32_t entry, slow, avg; }` (avg = mean `frameCost` over frames 1..end whose cost > 0,
  0 when none); `struct Budget { uint32_t entry, avg, slow; }` (`slow` = dearest built-in slow, no +15%: information only);
  `frameCost` adds `kWeightFrame` once per frame with any composed area; `judge` RED when `entry > b.entry || avg > b.avg`,
  AMBER at > 90% of either, else GREEN. `budget()` signature unchanged; `avg` budget = dearest built-in avg × 115 / 100 for
  every screen.

- [ ] **Step 1: Write failing tests** in `test_v2_meter.cpp`:
  `meter_avg_mean`: on built-in Scan, `avg > 0` and `avg <= slow`.
  `meter_static_avg_zero`: a copy of the built-in with screen 0's blocks cleared and no animation → `avg == 0`, judged on
  entry only (GREEN).
  `meter_avg_gates`: a `Cost{b.entry, 0, b.avg + 1}` is RED; `Cost{b.entry*90/100 - 1 , big, b.avg*90/100 - 1}` with
  `slow` far over `b.slow` is GREEN (slow is not gated).
  `builtin_is_green` updated to the new fields.
- [ ] **Step 2:** `make -C sim test_v2_meter && ./sim/test_v2_meter` → fails to compile / FAIL (RED).
- [ ] **Step 3:** Implement in `meter.h` per Interfaces.
- [ ] **Step 4:** Same command → PASS. Then `make -C sim -j$(nproc) test` (the whole host suite; goldens may print new
  avg columns: update expected text only where the column was added).
- [ ] **Step 5:** Commit `feat(meter): v2 meter judges the average frame`.

### Task 2: Designer shows average (gated) and slowest (information)

**Files:**
- Modify: `web/designer/wasm/bridge_v2.cpp` (`uv2_meter_value(k)`: 0 entry, 1 slow, 2 budgetEntry, 3 budgetSlow,
  4 avg, 5 budgetAvg)
- Modify: `web/designer/v2/js/bridge.js` (meter returns `{status, entry, slow, avg, budgetEntry, budgetSlow, budgetAvg}`),
  `web/designer/v2/js/checks.js` (`avgPct` gated column; `slowPct` kept, labelled information), `web/designer/v2/js/viewer.js`
  (the meter text names the average frame)
- Test: the existing checks tests under `web/designer/test/` (find the one importing `checks.js`)

- [ ] **Step 1:** Failing test: `checksTable` rows carry `avgPct = pct(avg, budgetAvg)`; a row whose `slowPct > 100` but
  `avgPct <= 90` has status from the meter (green), not red.
- [ ] **Step 2:** `npm test` → FAIL.
- [ ] **Step 3:** Implement; rebuild wasm `tools/build-designer-wasm.sh`.
- [ ] **Step 4:** `npm test` → all pass (768 + new).
- [ ] **Step 5:** Commit `feat(designer2): meter shows the average frame`.

### Task 3: Firmware bench hooks (FRAMELOG on every v2 screen, `[fv2]`, `V2REDRAW`)

**Files:**
- Modify: `device/engine_adapter.h` (`FrameRec` gains `uint32_t composeUs; int8_t screen; bool v2;`;
  `void v2Redraw(bool on); bool v2RedrawOn();`)
- Modify: `device/engine_adapter.cpp` (`FrameLogState` gains `uint32_t cus; bool redraw;`; `v2Compose` counts drawn on
  any screen; `service()` accumulates per-pass `compose` into `fl->cus` for the logged frame and records a `FrameRec`
  when `cur_ == Scan` (as now) **or** the frame was v2-owned; after a finished v2-owned frame with `fl->redraw`, calls
  `v2_->invalidateAll()`)
- Modify: `ui/scan_frame.h` (`formatFv2(out, n, screen, drawn, composeUs)` → `"[fv2] s %d d %lu c %lu"`)
- Modify: `device/main.cpp` (print `[frm]` only when `fr.screen` is Scan, as today; print `[fv2]` when `fr.v2`;
  console `V2REDRAW 0|1` beside `OMENSDEMO`, under `UMBRAVOX_V2`, replying `v2redraw: on|off`)
- Test: `sim/test_scan_frame.cpp` (`formatFv2` exact text)

- [ ] **Step 1:** Failing test `fv2_line_format`: `formatFv2(b, sizeof b, 3, 153600, 9876)` == `"[fv2] s 3 d 153600 c 9876"`.
- [ ] **Step 2:** `make -C sim test_scan_frame && ./sim/test_scan_frame` → FAIL.
- [ ] **Step 3:** Implement the format, then the adapter and console changes.
- [ ] **Step 4:** Test PASS; build all envs: `~/.platformio/penv/bin/pio run -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator -e ws-c5-35-engine`;
  compare `ws-c5-35-engine` .dram0.bss to main's (must not grow; show both numbers).
- [ ] **Step 5 (owner present):** flash the Waveshare (`esptool --no-stub`), hardware gate (12/12, median scan draw),
  then by hand over serial: `FRAMELOG 1` on built-in Scan shows `[frm]` and `[fv2]`; on Codex shows `[fv2]` only;
  `V2REDRAW 1` on Codex gives a steady `[fv2]` stream with `d` = 153600; `V2REDRAW 0` stops it. Record the lines.
- [ ] **Step 6:** Commit `feat(device): FRAMELOG on every v2 screen, V2REDRAW bench switch`.

### Task 4: Calibration themes, areas and the v2 probe

**Files:**
- Create: `tools/v2calib.py` (generator) and `tools/tests/test_v2calib.py`
- Create: `sim/v2_areas.cpp` (+ Makefile target `v2_areas`): `./v2_areas <themeDir>` prints, for the start screen, one
  line per block `type <name> area <px>` (absolute rect area through the loader) and `bg <W*H>`; exit 2 if the strict
  loader refuses
- Create: `tools/meterprobe_v2.py` and `tools/tests/test_meterprobe_v2.py` (imports `sdput.py` as `meterprobe.py` does)

**Interfaces:**
- `v2calib.py OUT`: from `ui/v2/builtin/`, writes `OUT/cal-<type>/` for every block type the format has
  (text value picture button group count badge channel radar spectrum list para map chart touchpad), `OUT/cal-empty/`,
  and `OUT/standin/`. Each `cal-<type>`: the built-in theme with `start` = the first screen holding a block of that type;
  that screen keeps only that block (top-level; if the type appears only inside a group, the group with only that child).
  `picture`: the Example theme's picture file and a picture block on `scan`. `cal-empty`: `scan` with no blocks.
  `standin`: the built-in with six extra `text` blocks (each 200×24, sample `value`s that tick) over the radar on `scan`.
- `meterprobe_v2.py --port P --themes OUT --runs 3 --seconds 15 --out cal.csv`: per theme and run: `sdput put`, `select`,
  `reboot`, wait ready, `FRAMELOG 1`, `V2REDRAW 1` (not for `standin` and validation), drop 2 s, collect `[fv2]` lines,
  off, `select -` and delete. CSV columns `theme,run,screen,drawn,compose_us`. A theme whose frames show `d` < 90% of the
  panel under V2REDRAW, or whose `s` is not the expected screen (the board fell back), is reported and skipped.
- `--validate` mode: no V2REDRAW, `--seconds 60`, themes = built-in (`select -`), `example`, `standin`; prints mean compose
  per frame and % of built-in.

- [ ] **Step 1:** Failing tests: `test_v2calib.py` — every generated folder passes `sim/v2_areas` (exit 0) and its start
  screen lists exactly one non-bg block of the named type (`cal-empty`: none). `test_meterprobe_v2.py` — the `[fv2]`
  parser takes mixed `[frm]`/`[fv2]`/noise text and returns only `[fv2]` rows; a run whose `s` differs from the expected
  screen is flagged `fallback` (Review Focus 4).
- [ ] **Step 2:** Run both → FAIL.
- [ ] **Step 3:** Implement `v2_areas`, `v2calib.py`, the probe (the serial parts thin, the parsing pure).
- [ ] **Step 4:** Tests PASS; add both test files to the sim Makefile's python test list (as `test_bootprobe.py`).
- [ ] **Step 5:** Commit `feat(tools): v2 calibration themes and probe`.

### Task 5: The fit

**Files:**
- Create: `tools/meterfit_v2.py`, `tools/tests/test_meterfit_v2.py`

**Interfaces:**
- `meterfit_v2.py cal.csv --areas OUT --out ui/v2/meter_weights.inc`: per theme, median `compose_us` per run; refuse
  (exit 2, write nothing) if a type's 3 run medians spread > 10% of their median, a type has no rows, or fewer than 2 runs.
  Model (the meter's own: background weight on the whole region plus each block's weight on its area, additive):
  `w_bg = us_empty / (W×H)`; per type `w_t = (us_t − us_empty) / area_t`. Under V2REDRAW every frame is full-screen, so a
  per-frame fixed cost cannot be separated from `w_bg`: write `kWeightFrame = 0` and say so in the header; Task 8's
  validation decides whether it is needed (if partial frames come out under-predicted, that is the finding).
  Normalise ns/px so text = 1000.
  A type that cannot be measured gets the largest measured weight. Negative weight → refuse. Writes the same `.inc` shape
  with a header: "measured on the Waveshare, <date>, tools/meterfit_v2.py".

- [ ] **Step 1:** Failing tests with synthetic CSVs built from known weights (round-trip within 2%); refusals for spread,
  missing type, negative weight (nothing written: file mtime/absence checked).
- [ ] **Step 2:** Run → FAIL. **Step 3:** Implement. **Step 4:** PASS. **Step 5:** Commit `feat(tools): fit v2 meter weights from board timings`.

### Task 6: bootprobe reports average and slowest frame

**Files:**
- Modify: `tools/bootprobe.py` (`--framelog`: sends `FRAMELOG 1` before the frame window, parses `[fv2]`, prints
  `v2 frames N: compose mean/slowest X/Y ms`), `tools/tests/test_bootprobe.py`

- [ ] **Step 1:** Failing test on canned text: mean and max of `c` over `[fv2]` lines; no `[fv2]` lines → the line says none.
- [ ] **Step 2:** FAIL. **Step 3:** Implement. **Step 4:** PASS. **Step 5:** Commit `feat(tools): bootprobe average and slowest v2 frame`.

### Task 7: Calibrate on the board (owner present)

- [ ] **Step 1:** `python3 tools/v2calib.py private/agent/cal && ~/.platformio/penv/bin/python tools/meterprobe_v2.py --port /dev/ttyACM0 --themes private/agent/cal --runs 3 --out private/logs/v2cal-<date>.csv` (~20 min).
- [ ] **Step 2:** `python3 tools/meterfit_v2.py private/logs/v2cal-<date>.csv --areas private/agent/cal --out ui/v2/meter_weights.inc`;
  show old vs new weights in the report.
- [ ] **Step 3:** `make -C sim -j$(nproc) test`, `npm test` (after `tools/build-designer-wasm.sh`): `builtin_is_green`
  must hold; list every golden/test whose status or figure changed and why.
- [ ] **Step 4:** Commit `feat(meter): Waveshare-measured v2 weights`.

### Task 8: Validate on the board and document

- [ ] **Step 1 (owner present):** `meterprobe_v2.py --validate` on built-in, Example, standin; and the meter's % for the same
  three (`sim/v2_goldens` or a one-off host print). Table: board % vs meter %, each within 5 points. If not, stop and
  report (spec: a finding, not a tuning target).
- [ ] **Step 2:** Docs: `docs/v2/format.md` (or wherever the meter is described; `grep -rn "meter" docs/`) says the meter
  gates the average frame, weights measured on the Waveshare, how to re-run (Tasks 7 commands); FRAMELOG/`V2REDRAW` in the
  console command list.
- [ ] **Step 3:** Commit `docs: v2 meter calibrated on the Waveshare`; final whole-branch review (Opus), then hand to the
  owner for merge.
