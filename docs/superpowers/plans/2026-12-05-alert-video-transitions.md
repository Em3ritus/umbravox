# 2.0 Alerts (layer 2) Implementation Plan: video alerts, ten transitions, placed words

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An alert block can play a theme's video (converted like `radar.vid`, drawn 2x), bring it in and take it out
with one of ten firmware transitions, and place each alert line with the theme's fonts; the designer previews it all.

**Architecture:** Video files are theme files in `video/` (listed in `theme.json` `"videos"`), parsed by a relaxed
`radar.vid` parser and held in PSRAM by `v2assets`. Transitions live in one new header, `ui/alert_fx.h`: stateless,
integer-only functions of (rect, video, progress, seed) that draw a 2x2-cell reveal mask plus a little overlay, so a
strip-sliced redraw is pixel-exact. Alert-block extras (video, in/out, lengths, words) live in a small side table
(`Theme::alertX`) so `Block` does not grow. The runner gains one state, the lingering out.

**Tech Stack:** C++ (`ui/`, host tests in `sim/`, firmware `device/`), wasm bridge (`web/designer/wasm/bridge_v2.cpp`)
and JS designer (`web/designer/v2`), Python transport (`tools/sdput.py`, `tools/video2radar.py`).

**Spec:** `docs/superpowers/specs/2026-12-05-alert-video-transitions-design.md`. Look reference for each transition:
`.superpowers/brainstorm/791856-1796449579/content/` (`transitions.html` has eight; `bleed-v3.html`, `invocation-v2.html`,
`gibson-v2.html` are the picked versions). Read the matching prototype before writing a transition.

## Global Constraints

- Work in `.worktrees/alerts-l2` on branch `alerts-l2`. Commits: `Em3ritus <152051018+Em3ritus@users.noreply.github.com>`,
  one trailer `Co-Authored-By: Claude <noreply@anthropic.com>` (no model name, no session line).
- Tests first, RED shown. Run `make -C sim test` (or `make -C sim <test> && ./sim/<test>`), never a grep on old binaries.
  Show `git diff --stat` before claiming a change. Full `make -C sim test` takes ~25 min: run it in the background.
- Every verdict lives in `ui/v2/loader.cpp` / `ui/v2/assets.cpp`; the designer gets it through wasm. No rule written twice.
- The six built-in rites, layer 1's `rite`/`clip` blocks and the built-in theme are pixel-identical: `make -C sim regress`
  shows no changed image. The outline and placed words apply to video blocks only.
- Integer only in `ui/alert_fx.h` (the C5 has no FPU): no `float`/`double`, no `sin`/`cos` (use `scanr::isin`/the
  existing tables). Masks in 2x2 cells. Any fade is done on the 16-entry palette, never per pixel.
- Built-in Scan draw: median ~12 ms on the board; past ~14 ms is a regression. During a transition Scan may dip to
  ~10 fps (meter warning, not refusal); the steady state (video + words) stays inside the meter's normal budget.
- Text and colours of the words are the firmware's; a tap dismisses at once (layer 1 rules hold).
- `tryit.h` and `view.h` are designer/host only. Alert drawing changes need both fire-alert paths (`#firealert` static
  preview through `view.h`, `#tryfire` through `tryit.h`).
- Hardware: Waveshare flashes with `esptool --no-stub`, never `pio -t upload` (`docs/lessons.md` #15). Never claim a
  board check that was not run.

## Decisions this plan settles (the spec's "Left to the builder")

1. Files: `video/<name>.vid`, name rule as art (`[a-z0-9_-]{1,19}`), listed in `theme.json` `"videos": [...]`, at most
   `v2lim::MAX_VIDEO_FILES = 4`. Format: UVRV version 1 or 2, frame `w = rect.w / 2`, `h = rect.h / 2` exactly (so a
   video block's rect must be even in both sides), 1..30 fps, 1..150 frames, `w <= 240`, `h <= 160`.
2. Cap: all of a theme's videos together at most `v2lim::MAX_VIDEO_TOTAL`, provisional 2097152 bytes, replaced in
   Task 5 by the board measurement (free PSRAM with the built-in and a full theme loaded, minus a 1 MiB margin, rounded
   down to 64 KiB). Videos do not count against the 25600 px animation cap; the meter charges them.
3. `words` is per alert block, on video blocks only (`alert: words need a video`). All five lines are required when `words` is given (a missing line would hide a
   safety word). Lines may not overlap each other.
4. Defaults: `in`/`out` omitted = `cut`; `in_ms` default 1200, `out_ms` default 800, both 100..3000; `cut` ignores its length.
5. Dismissed during the in: the out starts at out-progress `1024 - inProgress` (as much picture left to hide as was shown).
6. Words appear when the in ends; their rune-resolve then plays with age `age - in_ms` (the words' own reveal, not a transition).
7. Palette roles (`pal::` roles, read through `alertfx::inkFor`):

| Transition | Colours |
|---|---|
| Bleed | blood `red`, clot `mix(red, void, 1, 2)`, gloss `mix(red, bright, 1, 3)` |
| Rune rain | runes `sweep`, head `sweepHi` |
| Hex decode | digits `live`, lit cell `liveHi` |
| Cascade | chunk edge `edgeLit` |
| Sigil gate | fire `amber`, core `red`, glow `witchHi` |
| Tube | line and dot `bright`, glow `ice` |
| Possession | static `dim` and `text`, tear `magenta` |
| Burn | edge `amber`, glow `red`, ash `dim` |
| Invocation | circle `red`, runes `witchHi`, flames and embers `amber`, smoke `dim`, hellfire `red`/`amber` |
| Gibson | neon `ice`, `magenta`, `green`, `amber`, `witch`; grid `sweep`; pager body `amber`, screen `green`, LED `red` |

8. Provisional density caps (tuned in Task 5 by the board numbers): Bleed `kBleedDrips = 24`, Gibson
   `kGibsonTowers = 28`, Invocation `kInvocationSmoke = 48`. The pager shows for in-elapsed 600..930 ms (about a third
   of a second), in only, clamped inside the in's length.

## Review Focus

1. A strip-sliced redraw (the runner draws in slices) must give the same pixels as a whole-frame draw at every
   transition and progress: any per-frame state or a mask computed from the slice's own bounds breaks it. Test in Task 2
   (harness) and every transition task.
2. Dismiss during the in, then a second tap: the first tap dismisses (gate, modes off) and starts the out from the in's
   progress; the second, in the old block's rect, only skips the out and never reaches another block. Test in Task 4.
3. A new alert (or a level flip MED -> HIGH to a different block) during a lingering out: the out is cut, the new block
   starts clean, no stale picture left in the old rect. Test in Task 4.
4. A video whose palette has white behind white words: the outline keeps every word readable (each word pixel has a
   `void` pixel at distance 1 on the outside). Test in Task 7.
5. A theme over the video cap, a video of the wrong size, an odd rect, a video that is listed but missing, and a
   transition named with no video: each refused with its message, never a silent fallback. Tests in Tasks 1 and 3.

---

### Task 1: Video files, alert-block keys, loading

**Files:**
- Create: `ui/alert_fx.h` (the `Fx` enum, `fxName`, `fxFrom` only; Task 2 adds the drawing)
- Modify: `ui/themepack.h`, `ui/themepack.cpp` (`clipCheck` takes the wanted size; `parseVideo`), `ui/v2/limits.h`,
  `ui/v2/theme.h` (`AlertX`, `Theme::alertX`, `Block::alertX`, `Theme::videos`), `ui/v2/loader.cpp`,
  `ui/v2/assets.h`, `ui/v2/assets.cpp`, `ui/v2/draw.h` (`Assets::video`)
- Test: `sim/test_v2_loader.cpp`, `sim/test_v2_assets.cpp`, `sim/test_themepack*.cpp` (whichever holds parseClip's tests)

**Interfaces:**
- Produces:
  - `bool themepack::parseVideo(const uint8_t* d, size_t n, Clip& out, int w, int h, char* why, size_t cap)`: UVRV v1/v2,
    exact `w x h`, same validation as `parseClip` otherwise. `parseClip` keeps its behaviour and messages.
  - `v2lim::MAX_VIDEO_FILES = 4`, `MAX_VIDEO_TOTAL = 2097152`, `MAX_ALERT_X = 8`, `MIN_FX_MS = 100`, `MAX_FX_MS = 3000`.
  - In `ui/v2/theme.h`: `enum AlertLineId : uint8_t { AW_EYE, AW_NAME, AW_WHY, AW_DEVICE, AW_CONF, AW_N };`
    `struct AlertLine { Rect16 r; uint8_t font; bool plate; };` (font 0xFF = the 5x7)
    `struct AlertX { uint8_t video, fxIn, fxOut; uint16_t inMs, outMs; bool words; AlertLine line[AW_N]; };` (video 0xFF none)
    `Theme::alertX[MAX_ALERT_X]`, `Theme::nAlertX`, `Theme::videos[MAX_VIDEO_FILES][MAX_FILE + 1]`, `Theme::nVideos`,
    `Block::alertX` (0xFF = none; set for an alert block with any layer 2 key).
  - Transition names in the loader: `cut bleed runerain hexdecode cascade sigil tube possession burn invocation gibson`,
    stored as `alertfx::Fx` values (Task 2 owns the enum; the loader includes `ui/alert_fx.h` for `alertfx::fxFrom`).
  - `v2draw::Assets::video[MAX_VIDEO_FILES]` (`const scanr::RadarVideo*`, null when none), filled by `v2assets::load`
    from `video/<name>` with the size taken from the first alert block that names it.

- [ ] **Step 1: Failing tests** (exact messages; `<k>` is the line key):
  - `video_parse_sizes`: a v2 file 144x114 parses with `parseVideo(..., 144, 114)`; the same with 102x102 asked ->
    false, why `video is 144x114, the block needs 102x102`; 241 wide -> `video must be at most 240x160`.
  - `alert_video_loads`: `{"type":"alert","rect":[96,44,288,228],"when":"scan.alert","video":"omen.vid","in":"bleed","in_ms":2600,"out":"gibson"}`
    with `"videos":["omen.vid"]` loads; `alertX` has `fxIn == FX_BLEED`, `inMs == 2600`, `fxOut == FX_GIBSON`, `outMs == 800`.
  - `alert_video_exclusive`: video with rite -> `alert: video and rite are exclusive`; with clip -> `alert: video and clip are exclusive`.
  - `alert_fx_needs_video`: `in` on a rite block -> `alert: in and out need a video`.
  - `alert_fx_unknown`: `"in":"fade"` -> the loader's existing bad-choice message for key `in`.
  - `alert_fx_ms_range`: `in_ms` 99 and 3001 -> the existing out-of-range message for `in_ms`.
  - `alert_video_unlisted`: `"video":"x.vid"` not in `videos` -> the existing unlisted-file message pattern, with `video`.
  - `alert_video_odd_rect`: rect 287 wide -> `alert: video needs an even rect`.
  - `alert_x_count`: nine alert blocks with video -> `alert: more than 8 alert blocks with video or words`.
  - assets `video_wrong_size` (file 102x102 for a 288x228 block) -> `video/omen.vid: video is 102x102, the block needs 144x114`;
    `video_missing` -> the existing missing-file message with `video/omen.vid`; `video_over_total` (three 1 MB files) ->
    `video: over 2097152 bytes in all`; `video_not_anim_capped`: a 480x320 HIGH video block loads (not held to 25600 px).
  - `fx_names_roundtrip`: all eleven names through `fxFrom`/`fxName`; `fxFrom("fade")` false.
  - `alert_rite_unchanged`: every layer 1 loader test still passes (no edits to them).
- [ ] **Step 2:** RED (`make -C sim test_v2_loader test_v2_assets && ./sim/test_v2_loader && ./sim/test_v2_assets`).
- [ ] **Step 3:** Implement. Parse `videos` beside `art`/`fonts` in the manifest; the new keys go in the alert block's
  allowed-key set; `cut`-only blocks with no other layer 2 key still get no `alertX` slot. Assets: measure each file
  with `Source::size` before reading, refuse over the running total, parse into `Loaded`, expose `RadarVideo` views.
- [ ] **Step 4:** GREEN; `make -C sim regress` unchanged.
- [ ] **Step 5:** Commit `feat(alerts-l2): video files and the alert block's layer 2 keys`.

### Task 2: The transition core, the video rect, Cut, the test harness

**Files:**
- Create: `sim/test_alert_fx.cpp`, `sim/bench_alert_fx.cpp`; Modify: `ui/alert_fx.h`, `ui/scan_render.h`, `sim/Makefile`

**Interfaces:**
- Consumes: Task 1's `alertfx::Fx` (`enum Fx : uint8_t { FX_CUT, FX_BLEED, FX_RUNERAIN, FX_HEXDECODE, FX_CASCADE, FX_SIGIL, FX_TUBE, FX_POSSESSION, FX_BURN, FX_INVOCATION, FX_GIBSON, FX_N }`).
- Produces (namespace `alertfx`):
  - `struct Ink { uint16_t c[16]; };` with named indexes per transition (the table in Decisions 7), `Ink inkFor(Fx f, uint8_t conf)`.
  - `struct Play { uieng::Rect area; const scanr::RadarVideo* v; uint32_t videoMs; Fx fx; bool out; int t; uint32_t ms; uint32_t seed; };`
    (`t` progress 0..1024; `ms` elapsed in this transition, for fixed-time events such as the pager)
  - `template <class S> void draw(S& s, const Play& p);`: dispatches on `fx`; `FX_CUT` = video at `t >= 1024` (in) or
    `t == 0` (out), else black.
  - In `scanr`: `template <class S> void videoRectInto(S& s, const RadarVideo& v, uint32_t ms, const uieng::Rect& area, const uint8_t* cellMask = nullptr, int maskStride = 0)`:
    the frame drawn 2x filling `area`, grey (v1) in the theme's colours as `videoInto` does, palette (v2) as is; with a
    mask, only 2x2 cells whose mask byte is non-zero. Shares `videoFrame`.
- Harness (in `test_alert_fx.cpp`): a table `kFx[]` of the transitions built so far; each later task appends its `Fx`.
  For every entry, at `t` in {0, 128, 512, 896, 1024}, in and out, on a 288x228 rect at (96, 44) and a 480x320 rect,
  with a 16-colour test video whose palette uses a sentinel colour:
  - `fx_in_end_is_video` / `fx_out_start_is_video`: in at 1024 and out at 0 equal `videoRectInto` exactly.
  - `fx_in_start_hides_video` / `fx_out_end_black`: in at 0 has no sentinel pixel; out at 1024 is all `pal::VOID` in the rect.
  - `fx_stays_in_rect`: no pixel outside `area` changes (canvas pre-filled with a marker colour).
  - `fx_strips_match`: drawing in four horizontal strips (and in column windows `lo`/`hi`) equals the whole draw (Review Focus 1).
  - `fx_deterministic`: the same `Play` twice gives the same pixels; a different `seed` may differ.
- [ ] **Step 1:** Write the harness with `kFx = {FX_CUT}` plus `video_rect_2x` (each source pixel covers its 2x2 cell)
  and `video_rect_mask` (masked cells stay as they were).
- [ ] **Step 2:** RED.
- [ ] **Step 3:** Implement `inkFor`, `Play`, `draw` with Cut, `videoRectInto`. `bench_alert_fx.cpp`
  prints, for every `Fx` in a list, the mean host draw time of one 480x320 frame at t = 512 and its ratio to plain
  `videoRectInto` (`make -C sim bench_alert_fx && ./sim/bench_alert_fx`).
- [ ] **Step 4:** GREEN. **Step 5:** Commit `feat(alerts-l2): transition core, video rect, cut`.

### Task 3: Bleed and Gibson (the two heaviest, first)

**Files:** Modify `ui/alert_fx.h`; Test `sim/test_alert_fx.cpp`.

**Interfaces:** Consumes Task 2. Produces `FX_BLEED`, `FX_GIBSON` in `draw`; `bool gibsonPagerShown(const Play&)`.

- [ ] **Step 1: Failing tests:** append both to `kFx`. Plus `bleed_drip_cost`: Bleed tests each 2x2 cell against only
  the drips covering its column (assert through a debug counter `alertfx::dbg::dripTests` under `#ifdef UV_HOST`: per
  frame at most `cells + kBleedDrips * columnsPerDrip`, not `cells * kBleedDrips`). `gibson_pager_window`:
  `gibsonPagerShown` true for in with `ms` 600 and 900, false at 590 and 940, false for any out; with `in_ms` 400 the
  window is clamped inside (shown at some ms in 0..400). `gibson_pager_drawn`: at in `ms` 700 the frame has `amber`
  pixels inside the pager's box and none at `ms` 1000.
- [ ] **Step 2:** RED.
- [ ] **Step 3:** Implement from `bleed-v3.html` and `gibson-v2.html`: Bleed's in = a wet front with drips of mixed
  widths, swollen tips, falling drops, splatter that darkens with `ms`, pooling at the bottom; out = a second pour to
  black. Gibson's in = grid, towers of flickering cells (`kGibsonTowers`), dive, light flood; out = pull back into the
  vanishing point. Fixed-point geometry; seeded per-drip/per-tower values from `scanr::anoise(seed, k)`.
- [ ] **Step 4:** GREEN; `bench_alert_fx` numbers for Bleed and Gibson go in the commit message.
- [ ] **Step 5:** Commit `feat(alerts-l2): bleed and gibson transitions`.

### Task 4: Drawing the video block, the timeline, the lingering out

**Files:**
- Modify: `ui/scan_alert.h` (`alertText` gains `bool outline = false`), `ui/v2/draw.cpp` (B_ALERT video path),
  `ui/v2/runner.h` / `ui/v2/runner.cpp` (timeline, linger, hits), `ui/v2/compose.h` (draw the linger last in each strip),
  `ui/engine.h` or wherever `uieng::Action` lives (append `AlertSkipOut`)
- Test: `sim/test_v2_pixels.cpp`, `sim/test_v2_runner.cpp`

**Interfaces:**
- Consumes: Tasks 1-3.
- Produces:
  - `v2draw` video alert at scene age `a`: in progress `t = min(1024, a * 1024 / inMs)`; while `t < 1024` only
    `alertfx::draw` (in); after, the video (`videoRectInto`, `videoMs = a`) then the words: layer 1 layout
    (`alertText(..., outline = true)` with age `a - inMs`) or Task 7's placed words; the HIGH border/brackets as layer 1.
  - `Runner::Linger { int16_t block = -1; uint32_t start; uint16_t from; uint32_t videoMs0; }`, `bool lingering() const`.
    Started when a shown video alert block stops being shown because the scene alert went inactive (dismiss or end);
    `from = 1024 - inProgress` if the in was unfinished, else 0. Out progress `from + (now - start) * (1024 - from) / outMs`;
    the video keeps running (`videoMs0 + now - start`). Ends at 1024, on a skip tap, or when any alert block is shown again.
  - Hits: while lingering, one `AlertSkipOut` target at the block's rect, first in the list; `tapHit` consumes it (clears
    the linger, repaints the rect, returns false: nothing for the device). Other blocks keep their taps.
  - Repaint: a shown video block marks its whole rect every frame (no settled-regions shortcut); the linger marks its rect each frame and once more when it ends.
- [ ] **Step 1: Failing tests:**
  - pixels `video_block_in_hold`: at ages 0, `inMs/2`, `inMs`, `inMs + 3000`: equals `alertfx::draw` (in) at those `t`,
    then video + words; no word pixel before `inMs` (Review: words never half-transitioned).
  - pixels `rite_block_unchanged`: layer 1's `alert_block_matches_takeover` still passes untouched.
  - runner `linger_after_dismiss`: hold, dismiss -> modes off on the next frame, the rect shows `alertfx::draw(out)`
    while other blocks redraw as the no-alert screen; after `outMs` the rect equals the no-alert screen.
  - runner `linger_from_in_progress`: dismiss at in `t = 300` -> first out frame has `t = 724`.
  - runner `linger_skip_tap` (Review Focus 2): a tap in the rect during the out -> no device action, linger gone;
    a tap on another block during the out -> that block's action.
  - runner `linger_cut_by_new_alert` (Review Focus 3): a new alert during the out -> linger gone; the old rect has no
    out pixels (compare with a rig that never fired, same time, per the HANDOFF gotcha).
  - runner `linger_cut_by_level_flip`: MED video block -> HIGH block (MED block hidden by modes, alert still active):
    no linger started; HIGH frame equals a fresh HIGH frame.
- [ ] **Step 2:** RED. **Step 3:** Implement. **Step 4:** GREEN; `make -C sim regress` unchanged.
- [ ] **Step 5:** Commit `feat(alerts-l2): video alert block, timeline and lingering out`.

### Task 5: To the board: transport, example, measurement, caps

**Files:**
- Modify: `device/sdcmd.h` (`SUBS` gains `video`, cap `MAX_VIDEO_TOTAL` per file, path length comment), `tools/sdput.py`
  (`V2_SUBS`/`V2_EXT` gain `video`, `.vid`, its self-test list), `tools/video2radar.py` (`--rect W H`: crop to the
  aspect, frames `W/2 x H/2`), `ui/v2/limits.h` (measured caps), `ui/alert_fx.h` (tuned density caps)
- Create: `docs/v2/examples/alert-video/` (a Scan screen copied from `blocks-demo` with a HIGH full-screen video block,
  `in: bleed`, `out: gibson`, and a MED card video block, `in: gibson`, `out: bleed`; videos made with `video2radar.py --rect`,
  at most 400 KB together), `private/logs/bootprobe-alerts-l2-<date>.txt`
- Test: `sim/test_sdcmd*.cpp` (video path accepted, over-cap refused), `python3 tools/sdput.py selftest` (or its existing self-test entry)

- [ ] **Step 1:** Failing transport tests (sdcmd accepts `/themes/x/video/omen.vid`, refuses one over the cap and a bad
  name; sdput lists `video/*.vid` before `theme.json`). RED.
- [ ] **Step 2:** Implement; GREEN; firmware builds `~/.platformio/penv/bin/pio run -e ws-c5-35-v2 -e ws-c5-35-engine`.
- [ ] **Step 3:** Flash the Waveshare (esptool `--no-stub`), install the example (`tools/sdput.py PORT put docs/v2/examples/alert-video`),
  select it, fire the test alert from Omens at MED and HIGH. Record: per-frame draw ms during Bleed in, Gibson out,
  the hold (video + words); free PSRAM after load (boot log line); bootprobe 12/12 with the built-in theme.
- [ ] **Step 4:** Set `MAX_VIDEO_TOTAL` (Decisions 2) and the density caps so Bleed and Gibson hold >= 10 fps
  (<= 100 ms a frame) at 480x320; re-flash and re-measure once. If a transition cannot reach 10 fps at its look, stop
  and report the numbers to the owner (do not ship a sparser look silently).
- [ ] **Step 5:** Commit `feat(alerts-l2): video transport, example theme, board caps` with the measured numbers in the
  body. **Pause for the owner** to watch the example on the board before Task 6.

### Task 6: Rune rain, Hex decode, Cascade, Tube

**Files:** Modify `ui/alert_fx.h`; Test `sim/test_alert_fx.cpp`.
- [ ] **Step 1:** Append the four to `kFx`; plus `runerain_uses_runes` (the overlay is drawn with `arune` glyphs, the
  16 of `ui/runes.h`, in `sweep`/`sweepHi`) and `hexdecode_cells` (at in `t = 512` about half the 2x2-grouped cells show
  video, 40..60%, the rest hex digits in `live`). RED.
- [ ] **Step 2:** Implement from `transitions.html` (Tube: line, then the picture opens; out to a line and a dot).
  GREEN; bench numbers in the commit. **Step 3:** Commit `feat(alerts-l2): rune rain, hex decode, cascade, tube`.

### Task 7: Sigil gate, Possession, Burn, Invocation

**Files:** Modify `ui/alert_fx.h`; Test `sim/test_alert_fx.cpp`.
- [ ] **Step 1:** Append the four to `kFx`; plus `possession_rows_settle` (at in `t = 1024 - 64` at most 10% of
  rows are shifted). Review point, not a test: Invocation has no eyes (owner). RED.
- [ ] **Step 2:** Implement from `transitions.html` and `invocation-v2.html` (circle traced, runes ring, pentagram
  stroke by stroke, guttering flames, inward smoke, generated seals, embers, heartbeat glow, hellfire tear; out:
  vortex back, seal to black). GREEN; bench numbers in the commit; board frame time for Invocation (the third heaviest)
  measured as in Task 5 Step 3. **Step 3:** Commit `feat(alerts-l2): sigil gate, possession, burn, invocation`.

### Task 8: Placed words, fonts, outline, plate

**Files:**
- Modify: `ui/scan_alert.h` (`alertLineMin`, `alertTextPlaced`), `ui/v2/loader.cpp` (the `words` key), `ui/v2/assets.cpp`
  (the font check), `ui/v2/draw.cpp` (use placed words)
- Test: `sim/test_v2_loader.cpp`, `sim/test_v2_assets.cpp`, `sim/test_v2_pixels.cpp`

**Interfaces:**
- Produces: `void scanr::alertLineMin(int line, const fontpack::Font* f, int& w, int& h)`: the smallest rect for
  `AW_*` line `line` with font `f` (null = the 5x7): eye = the rune at scale 2; name = the longest `ui::threatName` at
  scale 2; why and device = the longest the scene holds at scale 1; conf = `HIGH` at scale 2 (one source with
  `alertWordsMin`'s choices). `template <class S> void scanr::alertTextPlaced(S&, const AlertScene&, uint16_t edge, int age, const Beat&, const v2theme::AlertLine* lines, const fontpack::Font* const* fonts)`:
  each line centred in its rect at the largest scale that fits (name up to `alertNameScaleMax`), rune-resolve as `alertText`,
  always outlined (the text drawn at the 8 neighbours in `pal::VOID` first), plate = a `pal::VOID` box over the line rect.
- [ ] **Step 1: Failing tests:**
  - loader `words_loads` (the spec's example, five lines); `words_needs_all` (no `eye`) -> `alert: words needs name, why, device, conf and eye`;
    `words_outside` -> `alert: words <k> is outside the block`; `words_overlap` -> `alert: words <a> and <b> overlap`;
    `words_too_small_5x7` (1 px under `alertLineMin`) -> `alert: words <k> too small (min WxH)`; `words_font_unlisted` ->
    the existing unlisted-font message; `words_on_rite_block` -> `alert: words need a video` (rite and clip blocks keep
    layer 1's words, pixel-identical).
  - assets `words_too_small_font`: fits the 5x7 but not `grim.fnt` -> `alert: words <k> too small for <font> (min WxH)`.
  - pixels `words_outlined` (Review Focus 4): a video of all-white frames, `text`/`bright` set white; every word pixel
    has a `pal::VOID` pixel next to it on the outside; `words_plate`: the line rect's non-word pixels are `pal::VOID`.
  - pixels `words_placed_where_asked`: no word pixel outside the five line rects (outline included, it stays inside: the
    line's min size leaves 1 px).
- [ ] **Step 2:** RED. **Step 3:** Implement (`alertLineMin` reserves 1 px of outline on each side).
- [ ] **Step 4:** GREEN; `make -C sim regress` unchanged. **Step 5:** Commit `feat(alerts-l2): placed alert words`.

### Task 9: Meter

**Files:** Modify `ui/v2/meter.h`, `ui/v2/meter_weights.inc` (if weights live there); Test `sim/test_v2_meter.cpp`.

**Interfaces:** Produces `v2meter` alert estimate including the video's 2x draw over the block (one weight,
`kVideoPixel`, from the radar video's cost already in the meter if present, else from `bench_alert_fx`'s plain video
scaled by the board/host ratio Task 5 measured) and a transition figure = the heavier of `in`/`out`, from
`kFxCost[FX_N]` (per-pixel ratios to the plain video, from the board numbers of Tasks 5 and 7 and the host ratios for
the rest; state each in the commit). A transition figure under 10 fps sets a warning `alert transition below 10 fps`
(no refusal); a steady figure over the budget is the existing alert-over-budget result.
- [ ] Step 1 failing tests: `alert_meter_video` (a video block costs more than the same rite block), `alert_meter_fx_warn`
  (Gibson at 480x320 warns if `kFxCost` puts it under 10 fps; Cut never warns), `alert_meter_builtin_unchanged`.
  Step 2 RED. Step 3 implement. Step 4 GREEN. Step 5 commit `feat(alerts-l2): meter charges videos and transitions`.

### Task 10: Designer

**Files:**
- Modify: `web/designer/js/radarvideo.js` (`grabFrames`/`grabGifFrames` take `{ width, height }`, crop centred to that
  aspect; `buildVideo(frames, palette, w, h) -> Uint8Array`), `web/designer/v2/js/props.js`, `newblock.js`, `assets.js`
  (`CAPS.videoAll`), `editor.js` (asset names `video/<name>.vid`), `v2install.js` (`video/` files, order before
  `theme.json`), `tryit.js`, the static preview's fire-alert code, `web/designer/wasm/bridge_v2.cpp`, `ui/v2/view.h`,
  `ui/v2/tryit.h`
- Test: `web/designer/test/radarvideo*.test.mjs`, `v2-props.test.mjs`, `v2-bridge.test.mjs`, `v2install` test,
  `sim/test_v2_view.cpp`, `sim/test_v2_tryit.cpp`

**Interfaces:**
- Produces: bridge `uv2_render_alert(int screen, int palette, int level, uint32_t ms, int32_t outAt)` (stateless: the
  static preview at alert age `ms`; `outAt >= 0` = dismissed at `outAt`, so `ms > outAt` draws the lingering out) and
  `uv2_try_dismiss(uint32_t now)` (Try it: dismiss as a tap would, so the out plays). `view.h` and `tryit.h` get the same
  timeline as the runner (Try it runs the real `Runner`; `view.h` builds one frame from `ms`/`outAt`).
- [ ] **Step 1: Failing tests:** radarvideo `buildVideo` header (`w`, `h` as given, v2, palette after the header,
  length exact) and the crop (a 16:9 source into 144x114 keeps the centre); props round-trip a block with `video`,
  `in`, `in_ms`, `out`, `out_ms`, `words` unchanged; bridge: a theme with a video block renders the in at `ms = 0` with
  no sentinel pixels and the video at `ms = inMs + 100`; `outAt` shows the out; `test_v2_view`/`test_v2_tryit` match
  the runner's frames at the same times (one source of timing). RED.
- [ ] **Step 2:** Implement the panel: source (rite / picture / video), video picker converting any GIF or browser-
  playable video to the block's half size (12 fps, Keep colours, as the radar converter), In and Out selects (ten +
  Cut) with a 100..3000 ms slider, a Words section (toggle; dragging a line's rect on the stage reuses the text block's
  handles; a font select from the theme's fonts; plate checkbox; the minimum from wasm shown while dragging). Preview:
  Fire alert plays in, 2 s hold, out (static preview through `uv2_render_alert`, Try it through `uv2_try_dismiss`);
  a "Replay in / out" button.
- [ ] **Step 3:** GREEN: `tools/build-designer-wasm.sh`, then `npm test` (background; ~10 min).
- [ ] **Step 4:** Playwright check (scripts in `private/agent/tools/designer-checks/`; add a check): load the
  `alert-video` example, fire HIGH in both previews, capture in/hold/out frames to `private/renders/`, assert the hold
  frame has the video and the words; replay works. Tell the owner the render paths.
- [ ] **Step 5:** Commit `feat(designer2): video alerts, transitions and placed words`.

### Task 11: Docs, final gates

**Files:** `docs/v2/format.md` (the alert block's new keys, `videos`, `video/` in the folder tree, rules and messages,
limits table rows), `docs/v2/examples/alert-video/` (words added, one `plate`), `docs/design-notes.md` (one paragraph:
video alerts and the transition core), `docs/theme-packs.md` if it lists theme files.
- [ ] Step 1: write. Step 2: `sim/v2_png docs/v2/examples/alert-video scan` loads; `make -C sim test` GREEN (background);
  `make -C sim regress` no changed image; `npm test` GREEN.
- [ ] Step 3: Hardware gate: firmware builds, flash the Waveshare, bootprobe 12/12 with the built-in (median scan draw
  vs main, <= ~14 ms), the example's alerts at MED and HIGH with a dismiss during the in and a skip tap; log to
  `private/logs/bootprobe-alerts-l2-<date>.txt`. Owner watches each of the ten on the board (the example cycles them,
  or the designer installs a theme per pair).
- [ ] Step 4: Commit `docs(alerts-l2): format, example, notes`. Then superpowers:finishing-a-development-branch
  (merge to main locally; no push: 2.0 is not done).
