# v2 meter calibration: block weights from the Waveshare, gate on the average frame

Status: approved (2026-12-01). Follow-up recorded in Engram `umbravox/decision/meter-calibration-followup`. Comes before
alerts and rites (owner, 2026-12-01), because alert frames will be judged by this meter too.

## Intent

The Designer 2.0 speed meter (`ui/v2/meter.h`) rates every screen of a theme green, amber or red against the built-in
theme +15%. On 2026-12-01 a designer-made Scan the meter rated AMBER (under budget) drew on the Waveshare at ~15.6 ms
per frame against the built-in's ~12.4 ms: +26%, past the budget. The meter's per-block-type weights
(`ui/v2/meter_weights.inc`) are host ns per pixel from `sim/bench_v2_weights.cpp`; the C5 (no FPU, PSRAM frame) does
not cost block types in the same proportions as the PC. The relative gate only cancels a uniform error, not a
per-type one.

The owner's goal for 2.0 (parent spec `2026-11-25-designer2-design.md`, anti-goals): **a theme the designer approves
must not draw slower on the board than the meter said.** What the meter protects is the **average frame** (owner,
2026-12-01): the share of CPU spent drawing, which takes time from the radio. The longest slice is already capped by
the runner (it moved +3% where the average moved +26%), so it is not gated.

## Goals

- Block weights measured on the Waveshare, per block type, replacing the host weights.
- The meter judges each screen's **average frame** cost (and, as now, its entry frame); it also reports the slowest
  frame, as information.
- `tools/bootprobe.py` reports the average and slowest frame from FRAMELOG, so a board check can be read against the
  meter directly.
- Evidence that it works: for the built-in Scan and at least two other themes, the meter's predicted % of the built-in
  matches the board's measured % within 5 percentage points.

## Non-goals

- The CYD and the v1 meter (`ui/meter.h`, `web/designer/js/meter-fit.json`): untouched. The v1 tools
  (`tools/meterprobe.py`, `tools/meterfit.py`, `tools/meter-packs.mjs`) are reused or copied, not changed in
  behaviour; their tests stay green.
- Alert frames: the meter has no alert screens yet (alerts feature, next). Leave room, do not build.
- Changing the +15% number itself or the amber band (90% of budget).
- Making drawing faster.

## Anti-goals

- Any change to what the firmware draws or how fast it draws in normal use. Calibration hooks are bench-only (like
  `OMENSDEMO`), off unless asked for over the console, and must not cost .bss on the Waveshare (FRAMELOG's state
  already lives in PSRAM for that reason).
- A weights file nobody can regenerate: the probe + fit must be rerunnable by one command each, and the checked-in
  file says how it was made and when.
- A fit that silently writes nonsense: refuse (as `meterfit.py` does) on negative or missing figures.

## Constraints (found in the code)

- **FRAMELOG counts only Scan.** `device/engine_adapter.cpp` adds drawn pixels only when `cur_ == Scan`. Several block
  types are allowed only on their engine screen: `list` (list screens), `para` (Omens/Detail), `map` (Domain), `chart`
  (Detail), `touchpad` (Aspect), and Scan's parts (`count`, `badge`, `channel`, `radar`, `spectrum`) on Scan. So
  FRAMELOG must log every frame the v2 runner owns, on any screen.
- **Static blocks do not redraw.** Most block types draw once at screen entry and then only when their data changes,
  so a steady-state probe sees almost no frames for them. The probe needs a bench-only way to make the runner redraw
  the whole current screen every pass (a console command, e.g. `V2REDRAW 1/0`), so each test theme yields a steady
  stream of full-screen frames.
- The weights are integers normalised so a text pixel = 1000 (`kWeight[]`, `kWeightBg`); `meter.h` and the wasm build
  read the same `.inc`. Keep that shape so nothing downstream changes but the numbers.
- The Waveshare is `/dev/ttyACM0`; opening the port resets it; it flashes with `esptool --no-stub`, never
  `pio -t upload` (`docs/lessons.md` #15). Any firmware change runs the hardware gate (`tools/bootprobe.py`, 12
  resets + frame timing; median scan draw must not rise).
- Web Serial installs need the owner's click; this work installs test themes with `tools/sdput.py` instead (the v1
  probe already does).

## Approaches considered

- **A. One calibration theme per block type, timed on the board (picked by the owner).** A generator writes a theme
  per block type (background + that block over a known area, on the screen the type is allowed on) plus an empty one
  for the background. The probe installs, selects and FRAMELOGs each. Each theme has one unknown, so the fit is
  per-type and well-conditioned. No change to the drawing path; one long probe run.
- B. Timers in the firmware's compose path per block type. Most direct, but adds code to the hot path, distorts what
  it measures (blocks are drawn strip by strip) and the Waveshare's .bss is at its cap. Not picked.
- C. Fit all weights at once from a handful of whole themes. No new themes, but 16 unknowns from ~4 themes is a shaky
  fit. Not picked.

## The design (A)

1. **Firmware, bench-only.**
   - FRAMELOG logs every v2-runner frame on any screen, not just Scan (same `[frm]` line; the line already carries
     drawn, pushed and us). v1 frames keep logging as now.
   - `V2REDRAW 1/0`: while on, the runner marks every block of the current screen dirty every pass, so each pass is a
     full-screen compose. Off by default, cleared at boot, never written to NVS.
   - Hardware gate after the change.
2. **Calibration themes.** A generator (host side; reuse `sim/` or a script like `tools/meter-packs.mjs`) writes one
   format-2 theme per block type the format has, using the built-in's own block of that type where one exists (as
   `bench_v2_weights.cpp` does), over a known area on its allowed screen, with the start screen set to that screen.
   Plus one theme with an empty screen (background weight). Every theme must pass the loader (strict).
3. **Probe.** A v2 probe (a new `tools/meterprobe_v2.py`, or a `--v2` mode of `meterprobe.py` if that stays simple)
   installs each theme with the sdput protocol, selects it (`/themes/v2.txt`), reboots, turns on FRAMELOG and
   V2REDRAW, drops 2 s, records N seconds, and writes CSV rows `theme,screen,drawn,us`. Cleans up after itself.
4. **Fit.** A fit tool turns the CSV into ns per pixel per type: background from the empty theme; each type's weight
   = (median us per frame − background us for the same area) / the block's pixel area. Normalise text = 1000, write
   `ui/v2/meter_weights.inc` with a header saying "measured on the Waveshare, <date>, by tools/...". Refuse on a
   missing type, a negative weight or too few frames. A type that cannot be measured keeps the largest measured
   weight (today's rule for unused types).
5. **Meter.** `v2meter::Cost` gains `avg` (mean cost of frames 1..end) and `slow` stays as the slowest. Budget:
   `entry` as today; `avg` = the dearest built-in screen's average +15%, for every screen (mirrors today's slow rule: most
   built-in screens are static, so their own average is ~0 and would forbid a ticking clock; plan-time correction). `judge` gates on entry and avg; slow is reported, not
   gated. The wasm bridge and the designer's meter/checks show average (gated) and slowest (info).
6. **bootprobe.** Reports average and slowest frame (compose us) from `[frm]` lines when FRAMELOG is on, beside today's
   10 s summaries.
7. **Validation.** On the board, built-in Scan, the Example theme and a stand-in Scan theme with heavier blocks (owner,
   2026-12-01: the amber Scan from that day is only on the card; a stand-in is accepted): board average-frame % of built-in vs the meter's % within
   5 points. Recorded in the plan's final report and in Engram.

## Settled after the builder check (author's calls unless marked)

- **What is timed.** Compose time only (what the meter's pixel cost models), not compare or transfer. `[frm]`'s `us`
  today is compose+compare+transfer, so the firmware change adds a compose-only figure (a new field or a separate
  line); the v1 tools (`meterprobe.py`'s strict `_FRM` regex) must still parse what they parse today. The figure the
  owner's +26% came from is `[eng]`'s compose per 10 s / frames per 10 s; validation uses that same figure.
- **Average frame, both sides.** Board: the mean compose time of finished frames (idle passes are not frames).
  Meter: the mean cost of frames 1..end of today's scenario (`PASSES` presents of `v2sample::demo` every
  `STEP_MS`, sweep animated) that composed something; a screen with none has avg 0.
- **Ratio only.** The meter never converts to ms. Predicted % = theme avg / built-in avg (same screen rule as the
  budget). Under full-screen calibration frames a per-frame fixed cost cannot be
  separated from the background weight, so `kWeightFrame` exists in the `.inc` but is written as 0; validation decides
  whether partial frames need it (plan-time correction).
  Weights divide by block **area** (the meter multiplies area by weight), not by drawn pixels.
- **Calibration vs validation.** Calibration runs with `V2REDRAW` on (steady full-screen composes). Validation runs
  with it off, in normal use, on live Scan (touching the screen, `--frames 70` as before). If live radar/spectrum
  data keeps validation outside 5 points, that is a finding to report, not something to tune around.
- **Data on the board.** List screens use the bench demo rows (`OMENSDEMO`, `MESHDEMO`); Scan's parts use live radio
  data. Each calibration theme is measured in 3 runs; the fit refuses a type whose runs spread more than 10%.
- **Which counter.** The time that counts is the compose of the frame the v2 runner owns on that screen, engine parts
  included (on Scan the runner composes the radar/spectrum blocks); FRAMELOG's Scan-only gate is widened to every
  v2-owned frame.
- **Hardware gate.** As always: `tools/bootprobe.py`, 12 resets clean, median scan draw not past ~14 ms (CLAUDE.md),
  with FRAMELOG and V2REDRAW off.

## Left to the builder

- Whether the generator lives in C++ (sim, can reuse the built-in's blocks directly) or JS/Python.
- Probe seconds per theme, frames dropped, and the exact refusal thresholds.
- Whether V2REDRAW forces dirty blocks in the runner or invalidates the frame in the adapter, as long as normal use is
  unchanged and it costs no .bss.
- Test layout (host tests for the fit and meter maths, Python tests for the probe parsing, as the v1 tools have).
