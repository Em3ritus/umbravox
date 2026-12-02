# Meter sample-scene rates Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Make the meter's simulated Scan change at the board's measured busy-RF rates, then refit the weights and judge them against the board figures already measured.

**Architecture:** Only `ui/v2/meter.h` changes in product code (`PASSES`, `STEP_MS`, `liveScene`). The C1 fit pipeline (`sim/v2_features`, `tools/meterfit_v2.py --e2e`) is reused as is. The board figures for builtin / example / standin (`private/logs/v2val-2026-12-02-e2e.csv`) and the live training runs (`private/logs/v2live-2026-12-02.csv`) stay valid: the board firmware has not changed and its timings do not depend on the meter.

**Tech Stack:** C++ (host + wasm, `sim/` Makefile), Python 3 (fit), Node (`npm test`, designer wasm cross-check).

**Spec:** `docs/superpowers/specs/2026-12-02-meter-scene-rates-design.md`

## Global Constraints

- `STEP_MS` 33, `PASSES` 360 (12 s window). Fallback `PASSES` 120 only if the designer's meter is too slow (Task 1 Step 6), stated in the commit.
- Channel label changes every 294 ms. Wi-Fi, 5 GHz, BLE each +1 every 500 ms. One spectrum bar changes every 417 ms.
- `v2sample::demo()` output and every render golden (`fnv` in `sim/v2_goldens.json`) stay bit-identical; only meter numbers (`entry`, `slow`, `avg`, `status`) may change.
- Never write the owner's username or home path into a tracked file. Commit trailer: `Co-Authored-By: Claude <noreply@anthropic.com>` only.
- Run tests as `make X && ./X`; show `git diff --stat` before saying a file changed.

## Review Focus

1. Spectrum change must actually alter the runner's content hash (`ui/v2/runner.h:650-651` mixes `channels[j]`): a change that lands on the same value, or a write to the shared fixture `CHANNELS` array, would repaint nothing or corrupt the goldens. Test: `meter_live_scene_spectrum` (Task 1).
2. `liveScene` keeps `static` state (channel names). The spectrum copy must be re-derived from `k` each call, not accumulated, so a second `run()` in the same process gives the same cost. Test: `meter_run_repeatable` (Task 1).
3. Rates are per simulated second, independent of `STEP_MS`: a future step change must not change event counts over the window. Test: event counts over the 360 passes (Task 1).
4. Integer rounding of `k * STEP_MS` (33 ms, not 33.3) makes the window 11.88 s; counts must use `ms`, not `k`.
5. Wasm cross-check (`npm test` meter tests) reads `sim/v2_goldens.json`: regenerate it in the same commit or the designer tests go red.

---

### Task 1: Scene at board rates (subagent, Sonnet)

**Files:**
- Modify: `ui/v2/meter.h:17` (constants), `ui/v2/meter.h:185-209` (comment + `liveScene`)
- Modify: `sim/v2_features.cpp` (print the theme's basename, not the argument path)
- Test: `sim/test_v2_meter.cpp:225-247` (live-scene block)
- Regenerate: `sim/v2_goldens.json`

**Interfaces:**
- Produces: `constexpr int PASSES = 360, STEP_MS = 33`; `constexpr int CHAN_MS = 294, COUNT_MS = 500, SPECTRUM_MS = 417;` (replacing `DWELL_MS`, `COUNT_PERIOD_MS`); `inline void liveScene(v2sample::Set& s, int k)` unchanged signature, `ms = k * STEP_MS`.
- `sim/v2_features` output column `theme` = basename of the folder argument (`builtin` stays `builtin`).

- [ ] **Step 0: Baseline time.** Before any change: `cd sim && make v2_goldens && time ./v2_goldens > /dev/null`; note the real time.

- [ ] **Step 1: Write the failing tests** in the live-scene block of `sim/test_v2_meter.cpp`:

```cpp
// rates over the meter's window (ms = k * STEP_MS, k in [0, PASSES))
int hops = 0, counts = 0, spec = 0;
v2sample::Set prev = v2sample::demo(0, 5000); v2meter::liveScene(prev, 0);
std::vector<int> prevBars(prev.scan.channels, prev.scan.channels + prev.scan.nChannels);
for (int k = 1; k < v2meter::PASSES; ++k) {
    v2sample::Set s = v2sample::demo(0, 5000); v2meter::liveScene(s, k);
    hops += std::string(s.scan.ch) != prev.scan.ch;
    counts += s.scan.wifi != prev.scan.wifi;
    std::vector<int> bars(s.scan.channels, s.scan.channels + s.scan.nChannels);
    spec += bars != prevBars;
    expect(s.scan.g5 - prev.scan.g5 == s.scan.wifi - prev.scan.wifi && s.scan.ble - prev.scan.ble == s.scan.wifi - prev.scan.wifi, "meter_live_scene: three counts move together");
    prev = s; prevBars = bars;
}
const int ms = (v2meter::PASSES - 1) * v2meter::STEP_MS;
expect(hops == ms / 294 && counts == ms / 500 && spec == ms / 417, "meter_live_scene_rates: 3.4 hops/s, 2 counts/s, 2.4 spectrum/s");
expect(v2meter::PASSES * v2meter::STEP_MS >= 11800, "meter_live_scene_rates: ~12 s window");
// spectrum: the fixture array is not written, and nChannels stays 21
v2sample::Set g2 = v2sample::demo(0, 5000);
expect(std::vector<int>(g2.scan.channels, g2.scan.channels + 21) == /* copy taken before the loop */ fixtureBars, "meter_live_scene_spectrum: demo()'s spectrum untouched");
// repeatable: two runs of the builtin Scan give the same Cost
v2meter::Cost c1 = v2meter::run(builtin, builtin, sc, 0), c2 = v2meter::run(builtin, builtin, sc, 0);
expect(c1.entry == c2.entry && c1.avg == c2.avg && c1.slow == c2.slow, "meter_run_repeatable");
```
(`fixtureBars`: copy of `v2sample::demo(0,5000).scan.channels[0..21)` taken at the top of the block.) Keep the existing assertions; the existing `liveScene(b, 40)` checks still hold (40 * 33 = 1320 ms: 4 hops, 2 counts).

- [ ] **Step 2: Run, expect RED:** `cd sim && make test_v2_meter && ./test_v2_meter` → the rates and spectrum assertions fail.

- [ ] **Step 3: Implement.** Constants as in Interfaces; the comment above `liveScene` cites the board log (`v2live-cal-2026-12-02`, 40 s single-block runs: count 2.0/s, spectrum 2.4/s, channel 3.4/s, radar 31 fps) and says 5 GHz/BLE rates are the busy-RF assumption. Channel: `hop = (ms / CHAN_MS + 5) % 21`. Counts: `n = ms / COUNT_MS` added to all three. Spectrum: a function-`static int bars[21]` rebuilt on every call from the fixture's `s.scan.channels` (read, never write the fixture). With `m = ms / SPECTRUM_MS`, bar `i` has changed `c_i` = the number of `m'` in `[1, m]` with `m' % 21 == i` times; set `bars[i] = (fixture[i] + 37 * c_i) % 101` (37 is coprime with 101, so each change gives a new value). Point `s.scan.channels = bars`. At `m == 0` the bars equal the fixture.

- [ ] **Step 4: GREEN:** `cd sim && make test_v2_meter && ./test_v2_meter` all pass.

- [ ] **Step 5: v2_features basename.** Print the basename of each folder argument in the `theme` column. Check: `cd sim && make v2_features && ./v2_features builtin ../docs/v2/examples/blocks-demo | cut -d, -f1` prints `theme`, `builtin`, `blocks-demo`.

- [ ] **Step 6: Run time.** After the change: `time ./v2_goldens > /dev/null` in `sim/`, against the Step 0 baseline. Then the wasm meter: `npm test` (needs `~/emsdk`, version in `tools/emsdk-version.txt`) and report the duration of `web/designer/test/meter.test.mjs`. If the host time grows more than 4x, or one theme's full meter in wasm takes more than 1 s, stop and report (fallback `PASSES` 120 is the controller's call).

- [ ] **Step 7: Goldens.** `make -C sim v2-goldens`; then check that only meter numbers changed: `git diff sim/v2_goldens.json | grep '^[-+]"' | sed 's/"entry".*//' | sort | uniq -u` must be empty (every changed line's `fnv` part is identical). Then `make -C sim -j test` rc 0 and `npm test` green.

- [ ] **Step 8: Commit** `feat(meter): sample scene at the board's busy-RF rates` (+ trailer). Show `git diff --stat HEAD~1`. Report in 8 lines or fewer: test results, run times before/after, builtin Scan mean px/frame (printed by the test).

### Task 2: Refit and judge (controller)

**Files:** `private/agent/cal/feats-rates/{live,full,band}.csv`, `private/agent/cal/candidate-weights.inc`, report `private/logs/v2fit-rates-2026-12-02.txt`; on a pass `ui/v2/meter_weights.inc`, `sim/v2_goldens.json`, weight-dependent meter test numbers.

- [ ] **Step 1: Features** with the Task 1 binary, as the C1 ledger's Task 5 Step 2 (no sed: basenames now): `live.csv` = `./v2_features builtin ../docs/v2/examples/train-{1..5}`; `full.csv` = `--shape 0 320` over `private/agent/cal/cal-*`; `band.csv` = each cal theme's band from `meterprobe_v2.band_for`.
- [ ] **Step 2: Fit:** `python3 tools/meterfit_v2.py private/logs/v2cal-2026-12-02-all.csv --areas private/agent/cal --max-spread 0.12 --e2e --live private/logs/v2live-2026-12-02.csv --features private/agent/cal/feats-rates --out private/agent/cal/candidate-weights.inc > private/logs/v2fit-rates-2026-12-02.txt`. Read: per-group error, zero-fit warnings, large weight moves.
- [ ] **Step 3: Meter %:** `private/agent/tools/scan_pct.cpp` (or the dot-product script) with the candidate `.inc` on blocks-demo and standin, against the board: example 63.9%, standin 110.4% (`v2val-2026-12-02-e2e.csv`), builtin 12236 us.
- [ ] **Step 4: Judge.** Pass = both within 5 points: copy the `.inc` to `ui/v2/meter_weights.inc`, `make -C sim v2-goldens` (fnv unchanged, check as Task 1 Step 7), fix weight-dependent meter test numbers, `make -C sim -j test` and `npm test` green, commit `feat(meter): weights fitted on the busy-RF scene` with board and meter figures in the message. Miss: keep the `.inc` uncommitted, record the residual table in the ledger, stop and report to the owner.
- [ ] **Step 5:** Whole-branch review of meter-cal (Opus), then touched validation with the owner (designer meter on the example and standin), then superpowers:finishing-a-development-branch.
