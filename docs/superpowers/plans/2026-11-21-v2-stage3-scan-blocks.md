# UMBRAVOX 2.0 Stage 3 (Scan blocks, on-device theme choice) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Scan's pieces become blocks (count tile, badge, channel, radar, spectrum), the built-in theme's Scan is made of them with no classic block and still draws pixel-identical to v1.4 at the same speed, and a format-2 theme can be chosen on the device (MENU > THEMES), on the `ws-c5-35-v2` build.

**Architecture:** A screen may say `"engine": "scan"`: it stands for today's Scan (the router is on Scan, `scanpres::Engine` still builds the scene, keeps the spark/peak history and the touch gate), but the runner draws the whole screen from blocks and owns its dirty regions. Scan blocks are drawn by `ui/v2/scan_blocks.cpp`, a copy of the glue in `scanr::composeStripScene` that takes a block rect and calls v1's own inline primitives (sweep, rings, art, markers, spectrum), so v1 stays untouched. The runner's present step signs each Scan block, marks only the sweep's wedge rects when only the sweep moved (`scanr::sweepRects`), and hands out column regions like the v1 engine; the device composes them with a v2 slice loop and stages them into the PSRAM frame with `stageRegion`. While an alert shows or a v1 layout pack is active, the engine screen falls back to today's whole Scan (stage 2 Decision 3). The theme picker is a pure `v2pick::Picker` in the runner plus a block-only built-in `themes` screen; the device lists `/themes`, writes `/themes/v2.txt` and restarts through the console REBOOT path.

**Tech Stack:** C++17 (host g++ with ASan/UBSan; ESP32-C5 via PlatformIO/pioarduino), Python 3 (the embed tool).

**Spec:** `docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md` (stage 3 = "Stages" item 3; binding: "Blocks", "Device behaviour", "Speed", "Settled after the builder check", "Anti-goals"; the way out names the theme switcher). As built: `docs/superpowers/plans/2026-11-19-v2-stage1-plumbing.md`, `docs/superpowers/plans/2026-11-20-v2-stage2-core-blocks.md` (their Decisions are the format), `docs/v2/format.md`.

## Global Constraints

- Waveshare 3.5" only (480x320). The CYD envs, every v1 test, `test_engine_pixels` and the regress run stay green and unchanged.
- **v1 code is not touched.** Allowed outside `ui/v2/`, `device/v2dev.*`, `sim/`, `tools/embed_v2_builtin.py`, `docs/v2/`: `device/engine_adapter.h/.cpp` and `device/main.cpp`, under `#if defined(UMBRAVOX_V2)` only. No file under `ui/` outside `ui/v2/` changes.
- **Pixel identity:** the built-in theme still hashes to the 480-wide entries of `sim/engine_pixels.inc` on all 11 screens for every built-in palette, except the one listed difference this plan adds (MENU's title cell, Decision 6). Never fixed by editing `engine_pixels.inc`.
- **Speed:** hardware gate median Scan draw below 14 ms and within 1 ms of `ws-c5-35-engine` (2026-11-19: 12-13 ms at ~65 fps). Host: Task 5's gate. Integer maths only in `ui/v2/` (`v2-nofloat-check`).
- **Memory:** boot heap above 55 KB; no new `.dram0.bss` (`ws-c5-35-v2` stays within 64 bytes of stage 2's 94800). New state (regions, picker, scene pointer) lives in the runner / `v2dev` Live (PSRAM). No new static object in device code bigger than a pointer.
- Untrusted input: new keys and the `/themes` listing are bounded and refused on any malformed value; parsing tests build with ASan/UBSan.
- Device builds use `-Werror=format-truncation` (use `%.Ns`). `device/*.cpp` compiles in every env.
- Passive only. Actions reach only what today's taps reach (plus writing `/themes/v2.txt`, which USB `select` already does).
- Work in `.worktrees/v2-stage3` (branch `v2-stage3`). Commits as `Em3ritus <152051018+Em3ritus@users.noreply.github.com>`, exactly one trailer `Co-Authored-By: Claude <noreply@anthropic.com>`. Never push or merge. No absolute home paths in tracked files.
- Tests first, RED shown. Run as `make -C sim X && sim/X`. Every task ends with `make -C sim test` (exit 0) and `make -C sim regress MANIFEST="$(git rev-parse --path-format=absolute --git-common-dir)/../private/baseline/MANIFEST.md5"` ("unchanged"; "the regress command").
- Hardware steps: `stty -F PORT -hupcl` before any tool opens the port (every open resets the board); flash the Waveshare with `esptool --no-stub` (`docs/lessons.md` #15), never `pio -t upload`; read skips from `diag.log` (ASPECT never draws "N SKIP" on the Waveshare, `engine_adapter.cpp:387`).

## Decisions this plan makes (owner: overrule here; least certain first)

1. **Scan blocks draw from a copy, not an extraction.** `ui/v2/scan_blocks.cpp` copies the body half of `scanr::composeStripScene` (tiles, badge, channel, radar, spectrum; ~200 lines of glue) with each part taking its block rect. It calls v1's inline primitives unchanged. Reason: the spec's "v1 is not refactored for 2.0". Cost: a later v1 fix to that glue must be copied by hand; the pixel tests (Task 3) catch drift on the built-in. Alternative: a pure move of those parts into functions inside `scan_render.h`, guarded by `test_engine_pixels` + regress.
2. **Engine screens.** A screen key `"engine": "scan"` (only `scan` in stage 3) makes a block screen that stands for today's Scan: no classic block on it; it counts as Scan's wrapper in the whole-set rule (a theme has a classic `scan` block or a scan engine screen, not both); `Theme::screenFor(C_SCAN)` returns it; the router is on Scan while it shows. The v1 Scan engine keeps committing snapshots (scene, fx history, touch gate) but its own schedule is drained without drawing; the runner draws and schedules the screen.
3. **Fallback on the engine screen.** While the Scan alert shows or a v1 layout pack is active (`v2draw::v1ChromeFor`), the device draws today's whole Scan exactly as stage 2 does on a classic Scan (v1 schedule, v1 hits, ring only from v2). Alert screens are stage 6.
4. **Regions.** The runner gives out column regions (at most 12; past 12 the last grows, as `scanpres::Engine`) only on screens without a classic block; classic screens keep stage 2's full-width rows. A full repaint, or new marks while a frame is still pending, gives rows only (as v1's `wasPending`).
5. **Scan block keys and sizes.** Common keys as stage 2 (`bg`, `frame`, `on_tap`, `on_hold`). `count`: `source` (`wifi.count|wifi5.count|ble.count`, required), `label` (default `WIFI|5 GHZ|BLE`), `accent` (default `magenta|ice|green`); at least 48x44; draws v1's tile (panel, 3 px accent bar, edge, label at +12,+9 dim, value at +12,+28 scale up to 3 when h >= 60 else +22 up to 2) and, with fx, its sparkline. `badge`: at least 24x24; the palette's heading emblem as v1 (only where v1 draws one). `channel`: at least 100x24; `scan.channel` right-aligned at `x+w-4`, `y+4`, scale 2, bright. `radar`: square, 53..209 px (radius 24..102, v1's limits); one per screen; contacts, sweep style, clip and palette art as v1. `spectrum`: at least 42x22; v1's bars, divider, labels and fx peaks. All clip to their rect.
6. **Where the theme choice lives.** A new block-only built-in screen `themes`, opened by a `THEMES` button that replaces the palette title in MENU's header cell `[44,0,164,44]` (MENU only; label fit 2, ink `text`, the tabs' selected underline). This is the one listed difference (MENU, x 44..207, rows 0..43, every palette). Alternative the owner may prefer: keep the title and make the cell an invisible tap (no pixel change, not discoverable).
7. **How the choice persists and applies.** In `/themes/v2.txt` (the file USB `select` writes; no NVS). `USE` writes the folder name (or deletes the file for BUILT-IN), then restarts through the same path as the console `REBOOT` (`rebootNow`: logging stopped and resumed at boot, settings flushed). No live switch. The boot guard is unchanged: it covers the load at the next boot and is one-shot, so a theme the guard skipped once can be chosen again. The 3 s escape still opens the built-in MENU, so THEMES is always reachable, including from a broken SD theme.
8. **The picker's list.** Entry 0 `BUILT-IN`, then up to 15 folders under `/themes` whose `theme.json` is at most 8192 bytes with `"format": 2` (`v2theme::formatOf`), valid v1 folder names, sorted by byte order of the upper-cased name, shown upper-cased. It starts on the configured choice (v2.txt as read at boot). Built when a screen with a `themes.*` source is entered; not refreshed while shown. Card absent: only BUILT-IN, `USE` says `NO CARD` unless BUILT-IN is already configured.
9. **Actions pulled forward from stage 4** so the built-in Scan keeps today's taps: `filter:wifi|wifi5|ble` (today's `CodexFilter` 0/1/2) and `open:threat` (today's `OpenThreatDetail`; the device attaches the matched key and drops the tap when there is none). New picker actions: `theme.prev`, `theme.next`, `theme.use`.
10. **Tap limit per classic.** `MAX_TAPS_CLASSIC` (10) becomes `v2nav::kBodyHits[C_N]` (the most hits today's body adds on that screen; test-checked like `kClassicEdges`); a screen with classic `c` may have `22 - kBodyHits[c]` tap blocks. MENU (6) then fits THEMES.
11. **Sources.** `wifi.count`, `wifi5.count`, `ble.count` (text `scanr::fmtCount`), `scan.channel` (the scene's `ch`) read the Scan scene and are refused on any screen but the scan engine screen. `themes.pick` (shown name; tone `on` when it is the configured choice), `themes.active` (configured name), `themes.status` (`""`, `NO CARD`, `IN USE`, `WRITE FAILED`, `RESTARTING`; tone warn for `NO CARD` and `WRITE FAILED`, else neutral) read the picker, allowed anywhere.
12. **Integer-only radar.** The heptagram uses v1's star tables at 73/61/49/19 and `scanr::isin/icos` otherwise; a ring radius with no table and no cache entry is not drawn (no trig fallback). Built-in sizes all have tables, so identity holds.
13. **Art and font names: 19 characters** (`[a-z0-9_-]{1,19}`), as the loader code, `sdcmd.h` and `sdput.py` already accept; the loader comment and `docs/v2/format.md`'s manifest line say 18 and are corrected.
14. **Host speed gate** (Task 5): over a scripted 300-frame live Scan, v2 composes no more pixels than v1 in total and per frame for the built-in, and its median per-frame compose time is at most 1.08x v1's (best of 3 runs).
15. **Stage-2 deferred minors folded in:** back skips Detail entries; `text_y`/underline `x`,`w` checked against the block size (refused, not clipped); a block-only screen left over Scan no longer composes the radar underneath (the drain of Decision 2 applies to every screen without a classic).

## Review Focus

1. **A theme that moves and shrinks the radar** (e.g. 101 px at the left, tiles on the right): the sweep's wedge regions stay inside the radar rect and repaint exactly what moved; nothing stale after 300 frames. (Task 4: `incremental_equals_full_moved`.)
2. **An alert while a moved-layout theme's Scan is shown**, then dismissed: today's whole Scan shows during the alert, a tap dismisses it, and the blocks come back fully repainted. (Task 4: `fallback_flip_repaints`; Task 8 hardware item d.)
3. **USE when the card is gone or the write fails:** status `WRITE FAILED` / `NO CARD`, no restart, the configured choice unchanged. (Task 6: `use_write_fails`.)
4. **Scan blocks or sources on another screen, two radars, a 52 px radar:** refused at load with a reason, never drawn. (Task 1: `scan_only_on_engine`, `one_radar`, `radar_size`.)
5. **Many contacts on a small radar near the panel edge:** every marker, halo and outline clipped to the radar rect. (Task 2: `markers_clipped_small_radar`.)

---

### Task 1: Format: engine screens, Scan blocks, new sources and actions

**Files:**
- Modify: `ui/v2/theme.h`, `ui/v2/loader.cpp`, `ui/v2/limits.h`, `ui/v2/data.h`, `ui/v2/nav.h`
- Test: `sim/test_v2_loader.cpp`, `sim/test_v2_nav.cpp` (extend)

**Interfaces:**
- Produces (`v2theme`): `BlockType` gains `B_COUNT, B_BADGE, B_CHANNEL, B_RADAR, B_SPECTRUM`; `Block` gains `Color accent`; `Screen` gains `uint8_t engine` (`C_N` = none, else `C_SCAN`); `int Theme::wraps(int screen) const` (the `Classic` a screen stands for through its classic block or `engine`, else -1); `screenFor` uses `wraps`.
- (`v2data`): `Src` gains `S_WIFI, S_WIFI5, S_BLE, S_CHANNEL, S_PICK, S_ACTIVE, S_PSTATUS` (names `wifi.count wifi5.count ble.count scan.channel themes.pick themes.active themes.status`); `bool scanOnly(Src)`.
- (`v2nav`): `ActionKind` gains `ACT_FILTER` (arg 0..2), `ACT_OPEN_THREAT`, `ACT_THEME_PREV`, `ACT_THEME_NEXT`, `ACT_THEME_USE`; `extern const uint8_t kBodyHits[C_N];` `target()` maps `filter:*` to `screenFor(C_CODEX)`; reachability visits an engine screen's block actions only (no `kClassicEdges`).
- Limits: `MAX_RADAR_BOX 209`, `MIN_RADAR_BOX 53`, `MAX_TAPS_CLASSIC` removed.
- Refusals (exact): `screen "%s": bad engine "%s"`, `screen "%s": an engine screen cannot hold a classic block`, `screen "%s": block %d: %s needs the scan screen` (type or source name), `screen "%s": more than one radar`, `screen "%s": block %d: radar must be square, 53 to 209 px`, `scan is wrapped twice`, `screen "%s": block %d: text_y outside the block`, `screen "%s": block %d: underline outside the block`.

- [ ] **Step 1: Write the failing tests:**
  - `engine_screen_loads`: the stage-2 theme with `scan.json` = `{"engine":"scan","blocks":[count wifi, badge, channel, radar [188,56,209,209], spectrum, include bars]}` loads; `wraps(scan screen) == C_SCAN`; `screenFor(C_SCAN)` is it; `classicBlock` is -1.
  - `engine_rules`: `"engine":"menu"` -> `bad engine "menu"`; engine screen with a classic block -> refused; a classic scan block plus a scan engine screen -> `scan is wrapped twice`; no scan wrapper at all -> the stage-1 whole-set reason.
  - `scan_only_on_engine`: a `radar` on `about` -> `radar needs the scan screen`; a value with `wifi.count` on `menu` -> `wifi.count needs the scan screen`; `themes.pick` on `menu` loads.
  - `one_radar` (two radars -> refused); `radar_size` (52, 210, 100x101 refused; 53 and 209 load); `count_size` (47x44 refused); `channel_size` (99x24 refused); `badge_size`; `spectrum_size` (41x22 refused).
  - `count_defaults`: `source` missing -> `missing "source"`; label default `5 GHZ` for `wifi5.count`; accent default `{1, ice}`.
  - `parse_new_actions`: `filter:wifi|wifi5|ble` -> args 0/1/2; `filter:x` refused; `open:threat`, `theme.prev|next|use` parse.
  - `body_hits_match_v1` (test_v2_nav): for each classic `c`, the count of today's hit items inside `[0,44,480,230]` with the fullest fixture context (rows, fix, match key) is `<= kBodyHits[c]`, and equal for at least one context.
  - `taps_limit_per_classic`: menu with 16 tap blocks loads, 17 refused; codex at `22 - kBodyHits[C_CODEX] + 1` refused.
  - `reach_engine`: an engine scan screen reaches Codex only through a `filter:*` or `go:codex` block.
  - `text_y_bounds`, `underline_bounds`: `text_y` plus the text line height past `h`, underline `x + w > rect w` -> refused.
  - `names_19`: `art: ["abcdefghijklmnopqrs.art"]` (19) loads, 20 refused.
  - `theme_size`: `sizeof(Theme) <= 65536` (print it).
- [ ] **Step 2: RED:** `make -C sim test_v2_loader && sim/test_v2_loader` fails to build (no `B_RADAR`).
- [ ] **Step 3: Implement** per Decisions 2, 5, 9-11, 13, 15; update the built-in only if a stage-2 check now refuses it (it should not).
- [ ] **Step 4: GREEN:** `sim/test_v2_loader`, `sim/test_v2_nav`, `sim/test_v2_builtin`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): engine screens, Scan block types, scan and picker sources, filter and theme actions`.

### Task 2: Drawing the Scan blocks

**Files:**
- Create: `ui/v2/scan_blocks.h`, `ui/v2/scan_blocks.cpp`
- Modify: `ui/v2/data.h` (`Ctx`), `ui/v2/draw.h/.cpp` (`drawBlock` takes `Ctx`, dispatches the new types), `ui/v2/compose.h` (`stateOf` takes `Ctx`)
- Test: `sim/test_v2_scan_draw.cpp` (new; ASan rule and `TESTS` in `sim/Makefile`), `sim/test_v2_draw.cpp` (adapt to `Ctx`)

**Interfaces:**
- Produces: `struct v2data::Ctx { const scanr::ChromeState* chrome; const scanr::ScanScene* scan; const v2pick::Picker* pick; };` (`scan`/`pick` may be null: their sources read empty, neutral). `void v2data::read(Src, const Ctx&, char*, size_t, v2theme::Tone&)` replaces the ChromeState form. `v2draw::drawBlock(scanr::S&, const Theme&, int block, const BlockState&, const v2data::Ctx&, const Assets&)`.
- (`v2scan`, `scan_blocks.h`): `void count(scanr::S&, const v2theme::Block&, const scanr::ScanScene&, const char* label);` `void badge(scanr::S&, const v2theme::Rect16&, const scanr::ScanScene&);` `void channel(scanr::S&, const v2theme::Rect16&, const scanr::ScanScene&);` `void radar(scanr::S&, const v2theme::Rect16&, const scanr::ScanScene&);` `void spectrum(scanr::S&, const v2theme::Rect16&, const scanr::ScanScene&);` each the matching part of `composeStripScene` (lines 1389-1593) with v1's layout rect replaced by the block rect, drawn through `clipTo`. `int sparkIndex(v2data::Src)` (wifi 0, wifi5 1, ble 2).
- `v2pick::Picker` is forward-declared here; Task 6 defines it.

- [ ] **Step 1: Write the failing tests** (a frame = VOID-filled 480x320 composed in 16-row strips):
  - `parts_match_v1`: for every `t < pal::TH_COUNT`, scene `scanfix::demo(t)` and three live variants (`animateSweep` with each `ui::Sweep` style < `SW_COUNT` at `now` 5000/5333, `fx.on` with a filled spark/peak history, the palette's built-in clip as `video` where `pal::clip` has one): v1 `composeStripScene` body pixels (rows 44..273) equal the v2 frame drawing count x3, badge, channel, radar, spectrum at `uieng::builtinScan(480,320)`'s rects in that order (memcmp; on failure print theme, variant, first pixel).
  - `markers_clipped_small_radar`: radar `[0,44,53,53]` and `[427,221,53,53]`, 64 blips at dist 100 and every band, animated: no pixel outside the rect changes.
  - `radar_sizes`: radius 24..102 every 7 px: nothing outside the rect, `radargeometry::fallbackCalls()` unchanged, the frame differs from an empty radar.
  - `count_long_values`: 99999, 106000, 1200000 in a 48x44 tile: nothing outside.
  - `sources_read`: `wifi.count` with 1665 -> `"1665"`; `scan.channel` -> `"CH 06"`; with `ctx.scan == nullptr` -> `""`.
- [ ] **Step 2: RED:** `make -C sim test_v2_scan_draw` fails to build.
- [ ] **Step 3: Implement** per Decisions 1, 5, 12. Keep `PieceScope`/`pieceArt` out (v1 layout looks only exist in the fallback).
- [ ] **Step 4: GREEN:** `sim/test_v2_scan_draw`, `sim/test_v2_draw`, `make -C sim v2-nofloat-check`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): count, badge, channel, radar and spectrum blocks`.

### Task 3: The built-in Scan as blocks; whole-screen compose

**Files:**
- Modify: `ui/v2/builtin/screens/scan.json`, `ui/v2/builtin_theme.inc` (regenerate), `ui/v2/compose.h`
- Test: `sim/test_v2_pixels.cpp` (adapt and extend), `sim/test_v2_builtin.cpp`

**Interfaces:**
- Produces: `void v2draw::compose(scanr::S&, const Theme&, int screen, const BlockState*, const v2data::Ctx&, const Assets&, const Ring&);` for a screen with no classic block: fills the strip (its columns only) with the screen's `bg`, draws every block meeting the strip in file order, then the ring. `over()` keeps its stage-2 job on classic screens.
- `scan.json` (rects from `uieng::builtinScan(480,320)`): `"engine": "scan"`, `bg` void; `count [16,52,100,68] wifi.count on_tap filter:wifi`, `count [16,124,100,68] wifi5.count on_tap filter:wifi5`, `count [16,196,100,68] ble.count on_tap filter:ble`; `badge [124,52,62,62]`; `channel [364,52,100,24]`; `radar [188,56,209,209]`; `spectrum [398,194,66,74]`; `group [124,52,340,44] on_tap open:threat` (no children, no bg); `{"include": "bars"}`. The test decides every number; z-order matches v1's drawing order.

- [ ] **Step 1: Write the failing tests:**
  - `builtin_matches_v14` (existing): Scan now composes through `compose` with `Ctx{chromeOf, &scene}`; still 110/110 (Scan's 10 included).
  - `scan_live_matches_v1`: the Task 2 live variants, full frames: built-in Scan via `compose` == v1 `composeStrip` (memcmp), every palette.
  - `scan_hits_match_v1`: built-in Scan, not in fallback, `HitCtx` with a match key: the runner's hit rects and actions equal `uieng::scanHits(480,320,ctx)` as a set, translated (`filter:*` -> `CodexFilter` payload, `open:threat` -> `OpenThreatDetail`).
  - `builtin_no_classic_scan`: `classicBlock(screenFor(C_SCAN)) == -1`, `wraps == C_SCAN` (replaces the stage-2 check at line 247).
- [ ] **Step 2: RED:** `make -C sim test_v2_pixels && sim/test_v2_pixels` fails (no `compose`; Scan still classic).
- [ ] **Step 3: Implement** `compose`, write `scan.json`, `python3 tools/embed_v2_builtin.py`. Any pixel that cannot match: record under "Listed differences" in `docs/v2/format.md` with screen, rows and count, and flag it; never change v1.
- [ ] **Step 4: GREEN:** `sim/test_v2_pixels`, `sim/test_v2_builtin`, `make -C sim v2-builtin-check`, `sim/test_engine_pixels` (unchanged); `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): built-in Scan rebuilt from blocks, pixel-identical to v1.4`.

### Task 4: Runner: Scan present step, regions, translation

**Files:**
- Modify: `ui/v2/runner.h` (split to `ui/v2/runner.cpp` if it passes ~300 lines), `ui/v2/draw.h` (`BlockState` gains `uint32_t motion, at`)
- Test: `sim/test_v2_runner.cpp` (extend)

**Interfaces:**
- Consumes: Tasks 1-3; `scanr::sweepRects`, `scanr::liveStyle`, `scanr::placeMarker`, `scanr::videoFrame`, `scanr::kFxMs`.
- Produces (`v2run::Runner`):
  - `void present(const v2data::Ctx& d, uint32_t now, bool down, int x, int y, bool v1Chrome, const v2esc::Detector& esc);` (replaces the ChromeState form). Signatures: count = value, label, and with `fx.on` its spark row and `now / kFxMs`; channel = `ch`; spectrum = the 21 loads and with fx the peaks and tick; badge = palette; radar `sig` = markers placed at the block's own radius, `video` frame, `animateSweep`, live style; radar `motion` = `sweepAngle(now)` (radar style) or `now` (others). A radar whose `sig` is unchanged and `motion` changed marks `sweepRects(style, rect, st.at, now)`; any other change marks the block's rect.
  - `bool engine() const;` (current screen has `engine`) `int regions(uieng::Rect* out, int cap) const;` (0 = full-width rows; Decision 4) `void compose(scanr::S& s, const v2data::Ctx& d) const;` (calls `v2draw::compose`).
  - `tap`/`hold` take `const v2data::Ctx&` instead of ChromeState. Translation adds: `filter:k` -> `{slot "v2-filter", CodexFilter, k}`; `open:threat` -> `{slot "v2-threat", OpenThreatDetail}` (key left null); `theme.prev|next` step the picker, false; `theme.use` -> false and `takeUse()` true once.
  - `back()` skips history entries whose screen wraps Detail.

- [ ] **Step 1: Write the failing tests** (Task 5 of stage 2's harness, now with a Scan scene sequence: sweep animating, counts changing every 10th frame, a blip appearing and expiring, fx ticks):
  - `incremental_equals_full_builtin`: 300 frames; after each, the frame built from only the returned regions/rows equals a full `compose` (memcmp).
  - `incremental_equals_full_moved`: the same with a test theme whose radar is `[8,60,101,101]` and tiles on the right.
  - `sweep_only_marks_wedge`: only `now` advances 16 ms: regions equal `sweepRects(SW_RADAR, radarRect, t0, t1)`; nothing else pending.
  - `counts_mark_tile`: only `wifi` changes: one region, the WIFI tile's rect.
  - `regions_cap`: 14 changed blocks -> 12 regions whose union covers all 14 rects.
  - `pending_then_marks_rows`: a new change while pending -> `regions() == 0`.
  - `fallback_flip_repaints`: `v1Chrome` false -> true -> false: each flip invalidates all; in fallback `present` marks nothing but the ring.
  - `tap_translation_scan`: each new row of the table; `open:threat` hit has `key == nullptr`.
  - `back_skips_detail`: scan -> (follow) detail -> about -> back -> back lands on scan, never on detail.
- [ ] **Step 2: RED:** `make -C sim test_v2_runner` fails to build.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: GREEN:** `sim/test_v2_runner`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): runner signs Scan blocks, sweeps by wedge and hands out regions`.

### Task 5: Speed gate on the host

**Files:**
- Create: `sim/bench_v2_scan.cpp`; Modify: `sim/Makefile` (`bench_v2_scan` target; `bench` runs it after `bench_draw`; not in `TESTS`)

**Interfaces:**
- Consumes: Task 4's runner; `scanpres::Engine` + `scanframe::slice` (v1 path) as the reference; `uimeter::Count`.

- [ ] **Step 1: Write the bench** (it is the test): the Task 4 300-frame sequence on palettes UMBRAVOX, BAPH0MAU5, COSMICMUFFIN with a PSRAM-like mirror (`FramePresenter` valid after the first frame). Per frame: v1 = `Engine::commit` + `scanframe::slice`; v2 = `Runner::present` + the v2 region loop (the same loop Task 8 puts on the device, in `ui/v2/frame.h` as `v2frame::slice`, template on Stage, shared by both). Print per palette: frames, drawn px total, max per frame, median compose us, for v1 and v2. Exit 1 when v2 drawn px total > v1, any frame's v2 drawn px > v1's for that frame plus the ring and header blocks that changed, or v2 median > 1.08 x v1 median (best of 3 runs).
- [ ] **Step 2: RED:** before `v2frame::slice` exists the target fails to build; then run once with the radar marking its whole rect (Task 4's wedge path disabled locally, not committed) and show the drawn-px gate fails.
- [ ] **Step 3: Implement** `ui/v2/frame.h` (`template <class Stage, class Compose> void slice(const uieng::Rect* rg, int nr, int W, int y0, int y1, uint16_t* buf, bool mirrorValid, Stage&, Compose&, uimeter::Count&)`, the shape of `scanframe::slice` without the window case).
- [ ] **Step 4: GREEN:** `make -C sim bench` prints both tables and exits 0. Record the numbers in the task report.
- [ ] **Step 5: Commit** `test(v2): host speed gate for the block Scan against v1`.

### Task 6: Theme picker (logic, sources, built-in THEMES screen)

**Files:**
- Create: `ui/v2/picker.h`, `ui/v2/builtin/screens/themes.json`
- Modify: `ui/v2/builtin/theme.json` (`themes` listed), `ui/v2/builtin/screens/menu.json` (THEMES button), `ui/v2/draw.cpp` (picker sources), `ui/v2/runner.h` (owns a `Picker`), regenerate `ui/v2/builtin_theme.inc`
- Test: `sim/test_v2_picker.cpp` (new; ASan; `TESTS`), `sim/test_v2_pixels.cpp` (MENU listed difference)

**Interfaces:**
- Produces (`v2pick`, header-only, no I/O): `constexpr int MAX = 16;` `enum Status : uint8_t { ST_NONE, ST_NO_CARD, ST_IN_USE, ST_WRITE_FAILED, ST_RESTARTING };` `struct Use { bool builtin; char folder[32]; };` `class Picker { void reset(const char* configured /* "" = built-in */, bool card); bool add(const char* folder); /* false: bad name or full */ void sort(); void step(int d); /* wraps */ const char* shown() const; /* "BUILT-IN" or upper-cased folder */ const char* configured() const; bool shownIsConfigured() const; bool use(Use& out); /* false and status set when nothing to do */ void setStatus(Status); Status status() const; };`
- Runner: `v2pick::Picker& picker();` `bool takeUse(v2pick::Use& out);` `bool wantsPicker() const;` (current screen reads a `themes.*` source; the device lists the card on entry).
- `themes.json` (block-only, bg void, rects final unless the render reads badly): `text [16,48,448,24] "THEMES" scale 2 bright align left`; `value [16,74,448,16] themes.active template "NOW {}" dim align left`; `button [16,96,64,64] "<" scale 3 bg panel on_tap theme.prev`; `value [88,96,304,64] themes.pick fit 3 bg panel`; `button [400,96,64,64] ">" scale 3 bg panel on_tap theme.next`; `value [16,166,448,20] themes.status`; `button [16,196,216,64] "USE" fit 2 bg panel on_tap theme.use`; `button [248,196,216,64] "BACK" fit 2 bg panel on_tap back`; `{"include":"bars"}`.
- `menu.json`: after `{"include":"bars"}`, `button [44,0,164,44] label "THEMES" fit 2 bg panel ink text, selected underline as the tabs, on_tap go:themes`.

- [ ] **Step 1: Write the failing tests:**
  - `list_rules`: `add` refuses `""`, 32 chars, `a b`, `../x`; 15 folders fit, the 16th refused; `sort` orders `b`, `A_x`, `a-y` by upper-cased bytes; `shown()` upper-cases.
  - `step_wraps`: from BUILT-IN, `step(-1)` -> last folder; `step(+1)` from last -> BUILT-IN.
  - `starts_on_configured`: `reset("demo", true)` + adds -> `shown() == "DEMO"`, `shownIsConfigured()`.
  - `use_cases`: shown == configured -> false, `ST_IN_USE`; folder -> `{false, "demo"}`; BUILT-IN while a folder is configured -> `{true, ""}`; no card and a folder shown -> false, `ST_NO_CARD`.
  - `use_write_fails` (runner + picker): `takeUse` true once; after `setStatus(ST_WRITE_FAILED)` the `themes.status` value block reads `WRITE FAILED` with tone warn and the configured choice is unchanged.
  - `themes_reachable`: built-in loads; `themes` reachable from start via MENU; `wantsPicker()` true only on it.
  - `menu_listed_difference` (test_v2_pixels): every palette's built-in MENU differs from v1.4 only inside x 44..207, rows 0..43; the other 10 screens still match their hashes (Scan through `compose`).
- [ ] **Step 2: RED:** `make -C sim test_v2_picker` fails to build.
- [ ] **Step 3: Implement**; write the two JSON files; regenerate the `.inc`. Render MENU and THEMES with `sim/v2_png ui/v2/builtin <screen> private/renders/v2-<screen>.png` for the owner (not committed).
- [ ] **Step 4: GREEN:** `sim/test_v2_picker`, `sim/test_v2_pixels`, `sim/test_v2_builtin`, `make -C sim v2-builtin-check`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): choose a format-2 theme on the device (MENU > THEMES)`.

### Task 7: Format doc, example theme, preview

**Files:**
- Modify: `docs/v2/format.md` (stage 3), `docs/v2/examples/blocks-demo/screens/scan.json` (an engine screen with a moved, smaller radar), `sim/v2_frames.h` and `sim/v2_png.cpp` (a Scan scene for engine screens), `ui/v2/loader.cpp` (the 19-char comment)
- Test: `sim/test_v2_example.cpp` (extend)

- [ ] **Step 1: Write the failing test:** the demo's `scan` is an engine screen; its radar is not at the built-in rect; composing it leaves no pixel outside its blocks' rects that differs from `bg`; every screen still renders.
- [ ] **Step 2: RED:** `make -C sim test_v2_example && sim/test_v2_example` fails (demo Scan is still classic).
- [ ] **Step 3: Write** the demo `scan.json` (radar `[8,60,153,153]`, the three counts stacked on the right, spectrum under them, channel over the radar's top right, bars include); update `format.md`: status stage 3, engine screens, the five block types and their keys and sizes (Decision 5), new sources and actions, per-classic tap limits, art/font names 19, the THEMES screen and how the choice persists (Decision 7), the MENU listed difference. Keep it under 210 lines.
- [ ] **Step 4: GREEN:** `sim/test_v2_example`; `make -C sim v2_png && sim/v2_png docs/v2/examples/blocks-demo scan "$(mktemp -d)/scan.png"`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `docs(v2): stage-3 format (Scan blocks, engine screens, theme choice) and a moved-radar example`.

### Task 8: Device: engine screens, picker I/O, builds, hardware gate

**Files:**
- Modify: `device/engine_adapter.h/.cpp`, `device/v2dev.h/.cpp`, `device/main.cpp` (all under `#if defined(UMBRAVOX_V2)`)

**Interfaces:**
- `V2Hooks` changes: `snapshot(const scanr::ChromeState&, const scanr::ScanScene* scan, bool v1Chrome)` (scan = `&eScan_.scene()` when `cur_ == Scan`, after commit); adds `bool (*engine)()`, `int (*regions)(uieng::Rect*, int)`, `void (*compose)(scanr::S&)`; `tap` keeps its stage-2 form, and the adapter sets `out.key = ctx.matchKey` on `OpenThreatDetail` (dropping the tap when `!uieng::validKey`).
- Adapter, when the runner's screen has no classic block and `!v1Chrome_`: after each v1 commit, `while (eX_.pending()) eX_.nextSlice(H_)` with no compose (Decision 2, 15); `pending()` = the runner's; `service()` composes the runner's slice with `v2frame::slice` and `hooks.compose`, staging with `frame_.stageRegion` (ids 0..11) or `stage`; FRAMELOG and `metrics_.work` count these passes on Scan as they count v1's.
- `v2dev`: `Live` gains the `Ctx` (scene pointer refreshed every snapshot; null off Scan) and the picker's card listing (`sdlog::listDirSized("/themes", ...)`, each `theme.json` measured, read into the loader scratch only when <= 8192 bytes, `formatOf == 2`) run once in `tick` when `takeChanged()` lands on a `wantsPicker()` screen; `tick` handles `takeUse`: delete `/themes/v2.txt` (BUILT-IN) or write it with `upOpen/upWrite/upClose`; on failure `ST_WRITE_FAILED`; on success `ST_RESTARTING`, `elog` `v2: chosen on the device: <folder>`, and `bool v2dev::rebootWanted()` turns true. `main.cpp` polls it after `tick` and calls `rebootNow(set)`.

- [ ] **Step 1: Baseline:** record `ws-c5-35-v2` flash and `.dram0.bss` at the branch base (stage 2: 4051766, 94800) and `ws-c5-35-engine` (94728, 4016058).
- [ ] **Step 2: Wire it.** `~/.platformio/penv/bin/pio run -e ws-c5-35-v2` succeeds; `.dram0.bss` within 64 bytes of 94800; app under the 0x600000 slot; record flash growth.
- [ ] **Step 3: All builds:** `~/.platformio/penv/bin/pio run -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator -e ws-c5-35-engine -e ws-c5-35-v2` all SUCCESS; `ws-c5-35-engine` sizes unchanged.
- [ ] **Step 4: Host:** `make -C sim test` exit 0; regress "unchanged"; `make -C sim bench` exit 0.
- [ ] **Step 5: Commit** `feat(v2): ws-c5-35-v2 draws Scan from blocks and picks themes on the device`.
- [ ] **Step 6: Hardware (OWNER-RUN unless a board is attached; never claim it otherwise).** `stty -F PORT -hupcl`; flash with `esptool --no-stub`; `~/.platformio/penv/bin/python tools/bootprobe.py`: 12 clean resets, median Scan draw below 14 ms and within 1 ms of `ws-c5-35-engine`, boot heap above 55 KB. By hand: (a) no card: Scan looks and taps as `ws-c5-35-engine` (tiles open Codex filtered, a matched device's threat band opens its detail, header and footer as before); MENU shows THEMES; (b) `tools/sdput.py PORT put docs/v2/examples/blocks-demo`, then on the device MENU > THEMES > BLOCKS-DEMO > USE: it restarts into the demo with the moved radar sweeping smoothly; `/themes/v2.txt` reads `blocks-demo` (`sdput.py PORT ls`); (c) THEMES > BUILT-IN > USE: restarts to the built-in, `v2.txt` gone; (d) `AlertTest` (ASPECT) on the demo's Scan: today's whole Scan with the card, a tap dismisses, the demo's Scan repaints whole; (e) hold 3 s on the demo's Scan: built-in MENU, THEMES reachable; (f) FRAMELOG 60 s on the demo's Scan and on the built-in Scan: medians within 1 ms of (a); (g) a theme folder whose `theme.json` is format 1 is not listed; skips read from `diag.log`. Record pass/fail per item and the numbers.
- [ ] **Step 7:** commit any fixes from step 6 (owner session), then report.

---

## Deferred (with their stage)

- Lists, row templates, general `filter`, `open(row)`, `selected.*`, `go:detail`; Codex/Domain/POI/Omens/Echoes/Files/mesh converted: 4. Settings controls, generic `set`, the refusal reason on the theme screen, Domain/Attune/Aspect/Detail/menu converted, classic block retired, a picker row in the converted ASPECT: 5. Alert screens and ending the engine-screen fallback: 6. v2 designer mode and the per-screen meter: 7. Stage-2 minors still open: a tap lost right after an alert starts; hold target one pass late; `incremental_equals_full` never flips `v1Chrome` on a classic screen (Task 4 covers the engine screen). Measured limits: Task 5's numbers are the first input; the block/screen limits stay provisional until stage 7's meter.

## Self-review notes

- Spec stage 3: radar, spectrum, channel, badge, count tile (Tasks 1, 2); Scan converted with no classic (Task 3); per-block present with animated blocks declaring their own rects (Task 4, the sweep wedge); radar resizable within today's limits (Decision 5); speed designed in and gated (Tasks 5, 8). Owner request: on-device choice, its place, persistence, guard and escape (Decisions 6-8, Tasks 6, 8). Brief facts: pixel identity + bench + bootprobe (Tasks 3, 5, 8); no `.dram0.bss` (Global Constraints, Task 8); skips from `diag.log`, `-hupcl`, `sdput put/select` (Task 8); 18 vs 19 (Decision 13).
- Anti-goals: stranding (escape unchanged, THEMES reachable from the built-in MENU); hidden alerts (Decision 3); slow drawing (Decisions 4, 14; Task 8 f); built-in changing (one listed difference, Decision 6).
- Types: `v2data::Ctx`, `v2scan::*`, `v2draw::compose`, `v2frame::slice`, `v2pick::Picker/Use/Status`, `Runner::regions/engine/compose/picker/takeUse/wantsPicker`, `Theme::wraps`, `v2nav::kBodyHits` are each defined once and used under these names.
