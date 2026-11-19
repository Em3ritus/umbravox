# UMBRAVOX 2.0 Stage 4 (lists, row templates, screen context) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Stage 4 is split.** Converting seven screens at stage-3 detail does not fit one plan of 8-10 tasks. **4a** (this plan, in full)
builds the list machinery once (list block, row templates, list sources, screen context, drag/tap gestures, scroll) and
converts the two screens that prove it: **Codex** (filters, row taps, `selected.*`) and **Echoes** (read-only, tall
multi-line rows). **4b** (outline at the end) converts Omens, Files and Mesh and delivers Domain's row source.

**Goal:** A theme can place a scrolling list of a firmware data source with its own row template, scroll it by dragging,
open a row, and read the screen context; the built-in Codex and Echoes are rebuilt from blocks, pixel-identical to v1.4
and as fast, on `ws-c5-35-v2`.

**Architecture:** Codex and Echoes become engine screens (`"engine": "codex" | "echoes"`, as stage 3's Scan): the router
and the v1 engine stay on that screen (paging, row keys, touch gate, scene build), the runner draws it from blocks. A
`list` block draws the visible rows of a list source (rows the device already projects into the v1 scene; the
projection is asked for as many rows as the theme's list shows) through a **row template**: a short list of cells
(text, box, frame, meter) placed relative to the row and bound to named, firmware-formatted row fields. Scrolling is in
whole rows and writes the same offset the v1 pager writes. A pure gesture tracker in the runner owns presses that land
on a list: tap on lift if the finger stayed within the slop, drag past it (never both), and it disarms the 3 s way out
as soon as a drag starts. A small screen context (filter, selected row) is set by `filter`/`open` and read by sources.

**Tech Stack:** C++17 (host g++ with ASan/UBSan; ESP32-C5 via PlatformIO/pioarduino), Python 3 (the embed tool).

**Spec:** `docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md` (stage 4 = "Stages" item 4; binding: "Blocks"
(list row), "Navigation", "Settled after the builder check" (gestures, screen context), "Speed", "Anti-goals"). As built:
the stage 1-3 plans in `docs/superpowers/plans/2026-11-19..21-*` (their Decisions are the format), `docs/v2/format.md`,
stage 3's summary `.superpowers/sdd/v2-stage4-plan/stage3-SUMMARY.md` (local).

## Global Constraints

- Waveshare 3.5" only (480x320). CYD envs, every v1 test, `test_engine_pixels` and the regress run stay green and unchanged.
- **v1 code is not touched.** Allowed outside `ui/v2/`, `device/v2dev.*`, `sim/`, `tools/embed_v2_builtin.py`, `docs/v2/`:
  `device/engine_adapter.h/.cpp`, `device/main.cpp`, `device/capture.cpp`, `device/blescan.cpp`, only under
  `#if defined(UMBRAVOX_V2)`. No file under `ui/` outside `ui/v2/` changes (a v1 function needed with a new parameter
  is copied into `ui/v2/`, as stage 3's Scan glue).
- **Pixel identity:** the built-in theme hashes to the 480-wide entries of `sim/engine_pixels.inc` on every screen and
  palette, except stage 3's one listed difference (MENU x 44..207, rows 0..43). Codex and Echoes through blocks equal v1
  `composeStrip` for every fixture state (Task 6). Never fixed by editing `engine_pixels.inc`.
- **Speed:** per converted screen, hardware draw median within 1 ms of `ws-c5-35-engine` **on the same palette**
  (perf.csv column 25 "theme"), Scan below 14 ms (stage 3 measured palette 0: 10 vs 12 ms, palette 1: 13 vs 16 ms).
  Host: Task 7's gate. Integer maths only in `ui/v2/` (`make -C sim v2-nofloat-check`).
- **Memory:** boot heap above 55 KB; `.dram0.bss` does not grow (`ws-c5-35-v2` 94768, `ws-c5-35-engine` 94712). Row
  templates live in the `Theme` (PSRAM); gesture, scroll and context state in the runner (PSRAM, `v2dev` Live). No new
  static object in device code bigger than a pointer.
- Untrusted input: every new key bounded and refused on a malformed value; parsing tests build with ASan/UBSan.
- Device builds use `-Werror=format-truncation` (`%.Ns`). `device/*.cpp` compiles in every env.
- Passive only. New actions reach only what today's taps reach (open a device detail, page, filter).
- Work in `.worktrees/v2-stage4` (branch `v2-stage4`). Commits as `Em3ritus <152051018+Em3ritus@users.noreply.github.com>`,
  exactly one trailer `Co-Authored-By: Claude <noreply@anthropic.com>`. Never push or merge. No absolute home paths in tracked files. No bare `git stash`.
- Tests first, RED shown. Run as `make -C sim X && sim/X`. Every task ends with `make -C sim test` (exit 0) and
  `make -C sim regress MANIFEST="$(git rev-parse --path-format=absolute --git-common-dir)/../private/baseline/MANIFEST.md5"`
  ("unchanged"; "the regress command").
- Hardware: `stty -F PORT -hupcl` before any tool opens the port; flash with `esptool --no-stub` (`docs/lessons.md` #15),
  never `pio -t upload`; install with `tools/sdput.py PORT put <folder>`, choose with MENU > THEMES or `sdput.py PORT select`;
  skips from `diag.log` (ASPECT never shows "N SKIP" on the Waveshare).

## Decisions this plan makes (owner: overrule here; least certain first). None changes pixels vs v1.4.

1. **Drag direction: the content follows the finger** (drag up shows later rows), as on a phone. The CYD's v1 list
   (`ui/nav.cpp` navTouch) does the opposite ("the finger pushes the viewport"); the Waveshare v1 has no drag at all
   (pager only), so there is no Waveshare habit to keep. One constant `v2touch::FOLLOW_FINGER` flips it. Not pixels.
2. **Scrolling is in whole rows**, one row per `row_h` of finger travel, with the remainder carried (v1's `dragAccum`).
   No pixel-offset scrolling: rows stay aligned, each step redraws only the list rect, and it reuses v1's offset and
   projection. Cost: not the smooth glide of a phone. Drag clamps the offset to `[0, max(0, total - shown)]`, but never
   moves it forward when the pager left it on a short last page. A drag can show offsets v1 never shows (rows 2-4); not
   a difference, a new state.
3. **Gesture thresholds:** one slop, `v2touch::SLOP_PX = 6` (v1 measured `TAP_SLOP 6` / `DRAG_START 5` on these panels).
   A press on a list is a tap only if the finger's **largest** excursion stayed within 6 px in x and y (returning to the
   start does not make a drag a tap); a vertical excursion past 6 px makes it a drag. The way-out slop stays 16 px.
4. **Row taps fire on lift, not on touch-down** (every other tap still fires on touch-down as v1). Required so a drag
   can start on a row. The row's key is copied when the finger goes down; the lift opens that key even if the list
   reorders meanwhile (v1 `HitCtx` rule: keys held stable from touch-down through the gesture). Not pixels.
5. **The way out vs lists:** a drag disarms the 3 s escape for that press (`Detector::reset()`), so a slow drag never
   fires it; a still finger on a row for 3 s fires the escape and the lift then taps nothing. A list may not have
   `on_hold`, and may not overlap a block with `on_tap`/`on_hold` (load refusal), so press routing has one owner.
6. **Domain's list is delivered as a source + row template in 4b; the Domain screen converts in stage 5** with its map,
   not in stage 4. An engine screen cannot hold a classic block (stage 3), so a Domain whose list is blocks needs its
   map as a block, which is stage 5's map/plot. Cost: the spec lists "Domain list" under stage 4; only its screen
   moves. Alternative: a temporary `domain.map` block copied from v1 in 4b, retired in stage 5.
7. **POI: no list.** The device keeps no list of marks (`device/poi.cpp` only writes them to the log); a `poi.list`
   source would change what the firmware records (spec non-goal). The context's "current POI" is therefore not added;
   `poi.state` (stage 2) stays the only POI source.
8. **One list per screen** (load refusal for a second). The gesture, the scroll offset and the device's projection are
   per screen; v1 never shows two lists. Visible rows `= h / row_h` (rounded down), at most the source's window:
   `codex.filtered` 8 (`ui::MAX_SIGHTS`), `echoes.rows` 6 (`ui::MAX_ECHO_ROWS`).
9. **The device projects as many rows as the theme's list shows.** On an engine Codex/Echoes, the projection uses
   `Runner::listRows()` instead of v1's layout count (built-in: 3 and 2, as v1), through copies of `uiproj::codex/echoes`
   in `ui/v2/project.h` with a `rows` parameter, and the echo window's `limit` under `UMBRAVOX_V2` in `capture.cpp`.
   `page:prev|next` pages by `listRows()` (the device handles the `"v2-page"` hit itself; v1's handler uses v1's count).
10. **Row template format.** A list block has `source`, `row_h` (12..160; at least 44 when it has `on_tap`), `rows`
    (cells, at most 12; at most 256 per theme in a `Theme::cells` pool), `empty_y` (the empty-list words' top; default
    middle) and the common keys (`bg`, `ink` for the empty words, `frame`). A cell: `kind` `text|box|frame|meter`,
    `rect` relative to the row, `field` (text, meter), `when` (a field: draw only when it is non-empty / true),
    `skip_first` (not on the first visible row: dividers), `ink`, `off` (meter's unlit bars, default `edge`), and for
    text `scale` or `fit`, `wrap` (1 or 2 lines, split by `domr::nameBreak`), `align`. Words come from the firmware
    (fields), never the theme, except fixed `text` blocks.
11. **Fields** (firmware-formatted, per source): `codex.filtered`: `name` (SSID, "" when hidden), `hidden` (`<HIDDEN>` or
    ""), `chan` (`CH6` / `BLE`), `rssi` (meter), `band` (colour), `threat` (bool). `echoes.rows`: `seeking` (`<ANY NETWORK>`
    for a wildcard), `who` (`<mac> / LOCAL MAC|UNIVERSAL MAC`), `stats` (`<rssi> dBm CH<n> / <ago>S / <n> REQ`), `link`
    (or `NO OBSERVED AP LINK`). The empty-list words come from the source (`NOTHING YET`; `NO PROBES HEARD` /
    `PROBE CAPTURE UNAVAILABLE`).
12. **Two colour forms:** `"mix:<role>,<role>,<n>/<d>"` (= `ui::Canvas::mix(a, b, n, d)` at draw time, 1 <= n < d <= 8;
    v1 fills panels with these, so a role or RGB cannot match every palette) and, in cells only, `"band"` (the row's
    `domr::bandColor`). `Color.kind` 3 = mix (v packs a 5 bits, b 5 bits, n 3, d 3), 4 = band.
13. **Buttons gain `edge`** (a 1 px frame colour, also in `pressed`/`selected`) and a **`disabled` look** used when the
    button's action can do nothing now (`page:prev` at the top, `page:next` at the end); a `filter:k` button is
    `selected` when the context's filter is k (today `selected` is "opens this screen", which would light all four
    filter cells on Codex).
14. **Screen context** (`ui/v2/context.h`, owned by the runner): `filter` (0..3) and the selected row (`kind`, `key`,
    `name`, `band`). `filter:k` sets the filter; the Codex scene's filter overwrites it at each snapshot (v1 can change
    it too: Domain's all-contacts, Scan's fallback tiles). `open` sets the selected row from the key snapshot. Sources:
    `codex.filter` (`WIFI`/`5 GHZ`/`BLE`/`LOCATED`), `selected.name`, `selected.band`, readable anywhere; Detail (classic
    until stage 5) is opened as today, and stage 5 adds the `selected.*` fields it needs.
15. **New actions:** `open` (a list's row: `OpenDeviceDetail` with the row's key; only on `codex.filtered`, refused on a
    source without stable keys), `page:prev`, `page:next` (the screen's list), `filter:located` (arg 3 ->
    `OpenLocatedCodex`). Reachability: `open` reaches the screen wrapping Detail.
16. **Engine screens generalised:** `"engine"` accepts `scan`, `codex`, `echoes`; a block type or source tied to one
    (`v2data::engineOf(Src)`, Scan's part types) is refused elsewhere with stage 3's message shape
    `block %d: %s needs the %s screen`. The fallback (alert shown or v1 layout pack: today's whole screen, stage 3
    Decision 3) applies to every engine screen.
17. **Entry double compose (profiling item): fixed here**, because list screens are entered often. Task 1 reproduces it,
    finds the cause, and adds a general guard: when the regions marked in one present cover at least the area of the
    full-width rows they span, the frame is composed as rows (`regions()` returns 0). Suspected cause (unverified): the
    first present after entering signs Scan's blocks with no scene yet, the second re-marks every block as overlapping
    column regions.
18. **List signatures per row:** the runner keeps one signature per visible row; a changed row marks only that row's
    rect; a changed offset, total or empty state marks the whole list. Other blocks as stage 3.
19. **Stage-3 minors folded in:** M6 (the device's touch gate on an engine screen opens only after the runner's entry
    frame has been presented: `Runner::entryShown()`), M7 (benches run the device-loop shape: present every pass,
    slices by budget; shared `sim/v2_loop.h`). M1-M5 (picker) stay deferred.

## Review Focus

1. **A slow drag that lasts over 3 s** (a finger dragged 1 px per pass): the list scrolls, the escape never fires, the
   lift taps nothing. (Task 5: `slow_drag_never_escapes`.)
2. **A quick tap seen by no loop pass** (down and up between two samples): the queued press still opens the row it
   landed on, exactly once. (Task 5: `unsampled_tap_opens_row`.)
3. **The list changes under a finger** (a device ages out, the list reorders, the filter changes from v1) between
   press and lift: the press opens the key it went down on, or nothing if the screen changed. (Task 5: `key_snapshot`, `screen_change_cancels`.)
4. **A theme list showing more rows than v1** (5 Codex rows of 26 px, an empty list, a list with 1 row, offset past
   the end after devices expire): rows drawn = rows projected, the offset clamps, no row drawn outside the list. (Tasks 4, 9: `more_rows_than_v1`, `offset_after_shrink`.)
5. **Paging and scrolling interleaved** (NEXT, drag back 1 row, NEXT at the end, Back from Detail): the range text, the
   PREV/NEXT disabled looks and the offset agree with the rows shown. (Task 6: `page_then_drag`.)

---

### Task 1: Entry frames cost one panel; region cost guard; device-loop harness

**Files:**
- Create: `sim/v2_loop.h` (the device-loop shape: present every pass, `nextSlice` by a pixel budget, regions or rows, a PSRAM-like mirror; used by tests and benches)
- Modify: `ui/v2/runner.h`, `sim/bench_v2_scan.cpp` (use `v2_loop.h`; M7)
- Test: `sim/test_v2_runner.cpp` (extend)

**Interfaces:**
- Produces: `v2loop::Stats run(v2run::Runner&, Feed&, int passes, int budget)` (per frame: composed px, regions, rows); `bool Runner::entryShown() const` (true once the frame begun by `enter()` has been fully handed out).

- [ ] **Step 1: Failing tests:** `entry_composes_once`: built-in, enter Scan from MENU with the Scan scene fixture, device-loop shape: frame 1 composes at most 480x320 px, frame 2 at most the rects of blocks whose look changed (sweep wedge, ring), frames 1+2 below 1.1 x 480x320 (print per-frame px). `regions_never_cost_more_than_rows`: a theme whose 14 overlapping blocks all change: composed px <= the full-width rows they span. `entry_shown`: false after `go`, true after the last slice of that frame, false again after the next `go`.
- [ ] **Step 2: RED:** `make -C sim test_v2_runner && sim/test_v2_runner` fails `entry_composes_once` (print frame 2's px) or does not build (`entryShown`).
- [ ] **Step 3: Find the cause** (superpowers:systematic-debugging; record it in the commit message), fix it, and add the guard of Decision 17 in `markRect`/`regions()`.
- [ ] **Step 4: GREEN:** `sim/test_v2_runner`; `make -C sim bench` (Scan gate still passes, numbers recorded); `make -C sim test`; regress.
- [ ] **Step 5: Commit** `fix(v2): entering a screen composes the panel once; regions never cost more than rows`.

### Task 2: Format: list block, row cells, colours, button edge/disabled, engine codex/echoes, sources, actions

**Files:**
- Modify: `ui/v2/theme.h`, `ui/v2/loader.cpp`, `ui/v2/limits.h`, `ui/v2/data.h`, `ui/v2/nav.h`
- Test: `sim/test_v2_loader.cpp`, `sim/test_v2_nav.cpp` (extend)

**Interfaces:**
- Produces (`v2theme`): `B_LIST`; `enum CellKind : uint8_t { CK_TEXT, CK_BOX, CK_FRAME, CK_METER };` `struct Cell { CellKind kind; uint8_t field, when; bool skipFirst; Rect16 r; uint8_t scale, fit, wrap; Align align; Color ink, off; };` `Block` gains `uint8_t rowH, nCells; uint16_t firstCell; Color edge; Look disabled;` (`Look` gains `Color edge`); `Theme` gains `Cell cells[v2lim::MAX_CELLS]; uint16_t nCells;`; `Screen.engine` accepts `C_CODEX`, `C_ECHOES`; `Color.kind` 3 mix, 4 band (Decision 12).
- (`v2data`): `Src` gains `S_CODEX_ROWS ("codex.filtered"), S_ECHO_ROWS ("echoes.rows"), S_CODEX_RANGE ("codex.range": "1-3"), S_CODEX_TOTAL ("codex.total": "/ 12"), S_CODEX_FILTER ("codex.filter"), S_ECHO_PAGE ("echoes.page": "1-2 / 40"), S_ECHO_DROPS ("echoes.drops": "QDROP 0 / EVICT 0", tone warn when either > 0), S_ECHO_COUNT ("echoes.count": "12 MACS", the total, or ""), S_SEL_NAME ("selected.name"), S_SEL_BAND ("selected.band": "WIFI|5 GHZ|BLE")`; `bool listSrc(Src)`; `v2theme::Classic engineOf(Src)` (replaces `scanOnly`; `C_N` = any screen); `bool fieldFrom(Src list, const char* name, uint8_t& out)` (Decision 11); `bool fieldIsFlag(Src, uint8_t)`.
- (`v2nav`): `ACT_OPEN_ROW ("open")`, `ACT_PAGE ("page:prev" arg 0, "page:next" arg 1)`; `filter:located` = `ACT_FILTER` arg 3; `target()` maps `open` to `screenFor(C_DETAIL)`.
- Limits: `MAX_CELLS 256`, `MAX_ROW_CELLS 12`, `MIN_ROW_H 12`, `MAX_ROW_H 160`, `MAX_LIST_ROWS 8`.
- Refusals (exact): `screen "%s": block %d: %s needs the %s screen`, `screen "%s": more than one list`, `screen "%s": block %d: row_h must be 12 to 160`, `screen "%s": block %d: a list with on_tap needs row_h of 44 or more`, `screen "%s": block %d: %s shows at most %d rows`, `screen "%s": block %d: unknown field "%s"`, `screen "%s": block %d: cell %d outside the row`, `screen "%s": block %d: more than 12 cells`, `too many cells`, `screen "%s": block %d: a list cannot have on_hold`, `screen "%s": block %d: list overlaps block %d's tap`, `screen "%s": block %d: %s rows cannot be opened`, `bad colour "%s"`.

- [ ] **Step 1: Failing tests:** `list_loads` (a codex engine screen with list `[0,88,396,132]`, `row_h` 44, codex cells, `on_tap` open: `Theme` fields as written, `cells` pool filled in order); `engine_codex_echoes` (`wraps == C_CODEX/C_ECHOES`, `screenFor`); `list_rules` (each refusal above, one case each; 8 codex rows of 16 px load, 9 refused; echoes 7 refused); `list_needs_engine` (`codex.filtered` on `about` refused with `needs the codex screen`); `colour_forms` (`mix:void,panel,1/3` -> kind 3 and the packed value; `mix:void,panel,3/3`, `mix:x,panel,1/3`, `mix:void,panel,0/3`, `band` outside a cell refused); `button_edge_disabled` parse; `parse_list_actions` (`open`, `page:prev|next`, `filter:located` arg 3; `page:up` refused); `reach_open` (codex screen reaches Detail only via a list with `open`); `theme_size` (`sizeof(Theme) <= 65536`, print it); `stage3_messages` (the stage-3 scan refusal text unchanged).
- [ ] **Step 2: RED:** `make -C sim test_v2_loader` fails to build (no `B_LIST`).
- [ ] **Step 3: Implement** per Decisions 5, 8, 10-16.
- [ ] **Step 4: GREEN:** `sim/test_v2_loader`, `sim/test_v2_nav`, `sim/test_v2_builtin`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): list blocks, row templates, codex and echoes engine screens, list sources and actions`.

### Task 3: Context, list sources and the projection copies

**Files:**
- Create: `ui/v2/context.h`, `ui/v2/lists.h`, `ui/v2/lists.cpp`, `ui/v2/project.h`
- Modify: `ui/v2/data.h` (`Ctx`), `ui/v2/draw.cpp` (`read` for the new value sources), `sim/Makefile`
- Test: `sim/test_v2_lists.cpp` (new; ASan; in `TESTS`)

**Interfaces:**
- Produces: `struct v2ctx::Context { uint8_t filter; bool hasSel; uint8_t selKind, selBand; char selKey[20]; char selName[33]; };`
  `v2data::Ctx` gains `const codr::CodexScene* codex; const echr::EchoScene* echoes; const v2ctx::Context* ctx;` (null off that screen: reads empty).
  (`v2list`): `int rows(v2data::Src, const v2data::Ctx&);` `void field(v2data::Src, const v2data::Ctx&, int row, uint8_t f, char* out, size_t cap, int& num);` (num: rssi, band, flag) `const char* key(v2data::Src, const v2data::Ctx&, int row);` (null for echoes) `void page(v2data::Src, const v2data::Ctx&, int& offset, int& shown, int& total);` `const char* emptyText(v2data::Src, const v2data::Ctx&);`
  (`v2proj`): `void codex(codpres::CodexStore&, const ui::State&, const uiproj::Chrome&, int rows);` `void echoes(echpres::EchoStore&, const ui::State&, const uiproj::Chrome&, int rows);` copies of `uiproj::codex/echoes` with the row count as a parameter.

- [ ] **Step 1: Failing tests:** `codex_fields` (fixture rows from `sim/codex_fixture.h`: `name`, `hidden` for an empty SSID, `chan` `CH6` and `BLE`, `rssi`, `band`, `threat`; key per row); `echo_fields` (wildcard -> `<ANY NETWORK>`, `who` with LOCAL/UNIVERSAL, `stats` exact string as `echr::composeStrip` formats it, `link` fallback); `page_values` (`codex.range` `4-6`, `codex.total` `/ 12`, `echoes.page`, `echoes.drops` tone warn only when non-zero, `echoes.count` three cases as v1's title); `empty_text` (three cases); `null_scene_reads_empty`; `projection_matches_v1` (`v2proj::codex(..., uieng::codex(480,320).nRows)` scene == `uiproj::codex` scene field by field; same for echoes; with `rows` 5 the scene has 5 rows); `context_sources` (`codex.filter` for 0..3, `selected.name`/`band` empty without a selection).
- [ ] **Step 2: RED:** `make -C sim test_v2_lists` fails to build.
- [ ] **Step 3: Implement** per Decisions 9, 11, 14. Field strings are formatted exactly as v1's `composeStrip` formats them (same `snprintf` formats).
- [ ] **Step 4: GREEN:** `sim/test_v2_lists`, `sim/test_v2_draw`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): screen context, codex and echoes list sources, projection with the theme's row count`.

### Task 4: Drawing lists, cells, edges and the new colours

**Files:**
- Create: `ui/v2/list_blocks.h`, `ui/v2/list_blocks.cpp`
- Modify: `ui/v2/draw.cpp` (`colour()` for kinds 3 and 4; button `edge` and `disabled`; `B_LIST` dispatch), `ui/v2/draw.h` (`BlockState` gains `bool disabled`)
- Test: `sim/test_v2_list_draw.cpp` (new; ASan; in `TESTS`)

**Interfaces:**
- Produces (`v2listdraw`): `void list(scanr::S&, const v2theme::Theme&, const v2theme::Block&, const v2data::Ctx&);` (bg over the block, then each visible row `i` at `r.y + i*rowH`, cells in file order, each clipped to the row and the block; no rows: the source's empty words centred in `ink` at `empty_y`). `uint16_t colour(const Color&, uint16_t fallback, uint8_t band)` (band used by kind 4).
- Meter: `codr::codexBars` lit count; bars 5 wide, gap 1, heights 4+4i, bottoms at the cell's bottom, lit `ink`, unlit `off`.

- [ ] **Step 1: Failing tests:** `codex_rows_match_v1`: a test list with Task 6's built-in Codex template at `uieng::codex(480,320).list`, for every palette and the fixture states (empty, 1 row, full page, hidden SSID, two-line name, threat, BLE row): the list rect's pixels equal v1 `codr::composeStrip`'s (memcmp, print first diff). `echo_rows_match_v1` likewise (unavailable, wildcard, long stats). `more_rows_than_v1`: 5 rows of 26 px: 5 drawn, nothing outside the block. `cells_clipped` (cells past the row edge, a `wrap` 2 name in a 40 px cell: nothing outside the row). `mix_and_band_colours` (equal `Canvas::mix` for 3 palettes; band = `domr::bandColor`). `button_edge_disabled` (frame pixels in `edge`; disabled ink).
- [ ] **Step 2: RED:** `make -C sim test_v2_list_draw` fails to build.
- [ ] **Step 3: Implement** per Decisions 10, 12, 13.
- [ ] **Step 4: GREEN:** `sim/test_v2_list_draw`, `sim/test_v2_draw`, `make -C sim v2-nofloat-check`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): list blocks draw rows from templates; mix and band colours; button edges`.

### Task 5: Gestures: drag to scroll, tap on lift, the way out

**Files:**
- Create: `ui/v2/gesture.h` (pure, no clock of its own)
- Modify: `ui/v2/runner.h` (owns a `ListGesture` and the context; split into `ui/v2/runner.cpp` now: it passes 450 lines)
- Test: `sim/test_v2_gesture.cpp` (new; ASan; in `TESTS`), `sim/test_v2_runner.cpp`

**Interfaces:**
- Produces (`v2touch`): `constexpr int SLOP_PX = 6; constexpr bool FOLLOW_FINGER = true;` `class ListGesture { void press(int x, int y, int row, const char* key); /* key copied */ enum Ev : uint8_t { EV_NONE, EV_DRAG, EV_TAP, EV_GONE }; Ev sample(bool down, int x, int y, uint32_t touchDowns); int takeRows(int rowH); /* whole rows moved since last take, remainder kept */ bool active() const; bool dragging() const; int row() const; const char* key() const; void cancel(); };`
- Runner: `bool listPress(int x, int y, const v2data::Ctx&);` (true when (x,y) is in the current screen's list: the press is the list's, the caller skips its hit list) ; `present(..., v2esc::Detector& esc)` (non-const: a drag start calls `esc.reset()`; `escape()` cancels the gesture); `int takeScroll();` (rows, signed, after Decision 1); `bool takeListTap(const v2data::Ctx&, uieng::Hit& out);` (`{slot "v2-row", OpenDeviceDetail, row, key}` and sets the context's selection); `int listRows() const;` `const v2ctx::Context& context() const;` `void syncContext(const v2data::Ctx&)` (the scene's filter, Decision 14).

- [ ] **Step 1: Failing tests** (gesture alone, then through the runner with `v2esc::Detector` sampled on the same inputs):
  - `tap_within_slop` (moves of 6 px: tap on lift); `jitter_then_back_is_not_tap` (out 7 px and back: no tap); `drag_rows` (44 px rows: 100 px up -> 2 rows, remainder 12 kept; down -> negative); `direction_constant`.
  - `slow_drag_never_escapes` (1 px per 20 ms pass for 4 s: rows move, `Detector` never fires, no tap); `still_hold_escapes_no_tap` (3 s still on a row: escape fires, lift taps nothing).
  - `unsampled_tap_opens_row` (press queued, no down sample, next sample up: one tap, the pressed row); `fast_double_tap` (touchDowns changes between samples: the first press ends as a tap, the second starts).
  - `key_snapshot` (rows reorder between press and lift: the pressed key opens); `screen_change_cancels` (`go` between press and lift: nothing).
  - `press_outside_list` (`listPress` false off the list; stage-3 taps unchanged); `drag_leaves_list` (finger leaves the rect mid-drag: still scrolls; lift taps nothing).
  - `clamp_scroll` (Decision 2: `[0, total - shown]`, never forward from a short last page); `filter_sets_context`, `context_follows_scene_filter`, `open_sets_selected`.
- [ ] **Step 2: RED:** `make -C sim test_v2_gesture` fails to build.
- [ ] **Step 3: Implement** per Decisions 1-5, 14. The clamp lives in the runner (`v2touch::clampScroll(total, shown, cur, want)`), the device applies the result.
- [ ] **Step 4: GREEN:** `sim/test_v2_gesture`, `sim/test_v2_runner`, `sim/test_v2_picker`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): drag lists by whole rows, tap rows on lift, a drag never fires the way out`.

### Task 6: Built-in Codex and Echoes from blocks; list signatures; translation

**Files:**
- Modify: `ui/v2/builtin/screens/codex.json`, `ui/v2/builtin/screens/echoes.json`, regenerate `ui/v2/builtin_theme.inc`; `ui/v2/runner.cpp` (list signing per row, `disabled`, filter `selected`, `page`/`open`/`filter:located` translation)
- Test: `sim/test_v2_pixels.cpp`, `sim/test_v2_runner.cpp`, `sim/test_v2_builtin.cpp`

**Interfaces:**
- `codex.json` (`"engine": "codex"`, bg void; rects from `uieng::codex(480,320)`): four filter buttons (`filter:wifi|wifi5|ble|located`, bg `mix:void,panel,1/2`, edge `edge`, ink `dim`, `fit` 2, `text_y` 15; selected bg `panel`, edge `witchHi`, ink `bright`); the list (`codex.filtered`, `row_h` 44, bg `mix:void,panel,1/3`, `on_tap` open, ink `dim` for `NOTHING YET`, cells: divider box `[4,0,w-8,1]` edge `skip_first`; swatch box `[0,2,3,40]` band; name text `[10,6,w-60,..]` scale 2 `wrap` 2 ink text; hidden text scale 1 dim; meter `[w-44,..]`; chan text right-aligned at `w-4`, y 6, dim; threat frame `[1,1,w-2,42]` red `when` threat); PREV/NEXT buttons (`page:prev|next`, bg panel, edge edge, label `text_y` 6 ink text, disabled ink dim) with `codex.range` / `codex.total` values at `text_y` 25 over them; `{"include": "bars"}`. `echoes.json` likewise from `uieng::echoes(480,320)` (title text, `echoes.count`, header text in `edgeLit`, list `echoes.rows` `row_h` = `L.rowH`, `<` `>` buttons `page:prev|next` with edge `edgeLit`, `echoes.page`, `echoes.drops`). The tests decide every number.
- Translation: `page:*` -> `{slot "v2-page", CodexPage|EchoPage, -1|+1}`; `filter:located` -> `{slot "v2-filter", OpenLocatedCodex}`.

- [ ] **Step 1: Failing tests:** `builtin_matches_v14` (existing) now composes Codex and Echoes through `compose` with their fixture scenes: 110 images, 100 hash, MENU's 10 the listed difference; `codex_live_matches_v1` / `echoes_live_matches_v1` (every fixture state x palette, full frames equal v1 `composeStrip`); `codex_hits_match_v1` (the runner's tap blocks plus the list rows equal `uieng::codexHits` as a set, translated; rows via `listPress`+lift); `incremental_equals_full_lists` (300 frames: rows age, one row's rssi changes, offset steps, filter changes, empty <-> rows: frame from regions == full compose); `one_row_marks_row` (only row 2's rssi changes: one region = row 2's rect); `page_then_drag` (Review Focus 5); `filter_cells_selected` (exactly one filter button selected); `builtin_no_classic_codex_echoes`.
- [ ] **Step 2: RED:** `make -C sim test_v2_pixels && sim/test_v2_pixels` fails (Codex still classic).
- [ ] **Step 3: Implement**; write both JSON files; `python3 tools/embed_v2_builtin.py`. A pixel that cannot match is recorded under "Listed differences" in `docs/v2/format.md` (screen, rows, count) and flagged for the owner; never change v1.
- [ ] **Step 4: GREEN:** `sim/test_v2_pixels`, `sim/test_v2_runner`, `sim/test_v2_builtin`, `make -C sim v2-builtin-check`, `sim/test_engine_pixels` (unchanged); `make -C sim test`; regress. Render `sim/v2_png ui/v2/builtin codex|echoes private/renders/v2-<screen>.png` for the owner (not committed).
- [ ] **Step 5: Commit** `feat(v2): built-in Codex and Echoes rebuilt from list blocks, pixel-identical to v1.4`.

### Task 7: Host speed gate for list screens

**Files:**
- Create: `sim/bench_v2_lists.cpp`; Modify: `sim/Makefile` (`bench` runs it after `bench_v2_scan`; not in `TESTS`)

- [ ] **Step 1: Write the bench** (it is the test), on `sim/v2_loop.h`: per screen (Codex, Echoes) and palette (UMBRAVOX, BAPH0MAU5, COSMICMUFFIN), 300 passes: entry, rows ageing, an rssi change every 10th pass, NEXT, a 3-row drag, PREV, leave and re-enter. v1 = the screen's `Engine::commit` + its strip slices; v2 = `Runner::present` + `v2frame::slice`. Print frames, drawn px total, max per frame, median compose us. Exit 1 when v2 drawn px total > v1's, or v2 median > 1.08 x v1 (best of 3).
- [ ] **Step 2: RED:** build fails before the target exists; then run once with per-row marking disabled locally (whole list on any change; not committed) and show the drawn-px gate fails.
- [ ] **Step 3: GREEN:** `make -C sim bench` exits 0; record the numbers in the task report.
- [ ] **Step 4: Commit** `test(v2): host speed gate for the block Codex and Echoes`.

### Task 8: Format doc and example theme

**Files:**
- Modify: `docs/v2/format.md` (stage 4), `docs/v2/examples/blocks-demo/` (theme.json, `screens/codex.json`: a codex engine screen with 5 rows of 26 px, one-line names, a different meter place)
- Test: `sim/test_v2_example.cpp` (extend)

- [ ] **Step 1: Failing test:** the demo's codex is an engine screen with a 5-row list; composing it with the Codex fixture draws 5 rows and nothing outside its blocks differs from `bg`; every screen still renders; the demo reaches Detail through `open`.
- [ ] **Step 2: RED:** `make -C sim test_v2_example && sim/test_v2_example` fails.
- [ ] **Step 3: Write** the demo screen; `format.md`: status stage 4, the list block and cells (Decision 10), fields (11), colour forms (12), button edge/disabled (13), context and its sources (14), actions (15), engine screens (16), gestures for theme authors (Decisions 1-5 in two sentences), limits. Keep it under 240 lines.
- [ ] **Step 4: GREEN:** `sim/test_v2_example`; `make -C sim v2_png && sim/v2_png docs/v2/examples/blocks-demo codex "$(mktemp -d)/codex.png"`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `docs(v2): stage-4 format (lists, row templates, context) and a five-row Codex example`.

### Task 9: Device: engine Codex/Echoes, projection, press routing, scroll, builds, hardware gate

**Files:**
- Modify (all under `#if defined(UMBRAVOX_V2)`): `device/engine_adapter.h/.cpp`, `device/v2dev.h/.cpp`, `device/main.cpp`, `device/capture.cpp` (echo window `limit`)

**Interfaces:**
- `V2Hooks` adds `bool (*listPress)(int x, int y)`, `int (*takeScroll)()`, `bool (*takeListTap)(uieng::Hit&)`, `int (*listRows)()`, `bool (*entryShown)()`; `snapshot` also passes `&eCodex_.scene()` / `&eEchoes_.scene()` when `cur_` is that screen (after commit).
- Adapter: on an engine Codex/Echoes, project with `v2proj::*` and `listRows()`; a queued press for which `listPress` is true skips `pendingHit_.observe`; `takeListTap` feeds the same `haveHit` path as the bridge hold (gated by `acceptsTouch()`); `takeScroll` rows -> `nav.scroll` via the runner's clamp, then the store is re-projected on the next pass; `"v2-page"` hits page by `listRows()`; `acceptsTouch()` also needs `entryShown()` on engine screens (M6); the v1 schedule drain and region staging of stage 3 apply to every engine screen.

- [ ] **Step 1: Baseline:** record `ws-c5-35-v2` (94768 / 4068310) and `ws-c5-35-engine` (94712 / 4017574) `.dram0.bss` and flash at the branch base (re-measure; use the measured numbers).
- [ ] **Step 2: Wire it.** `~/.platformio/penv/bin/pio run -e ws-c5-35-v2` succeeds; `.dram0.bss` unchanged; app under the 0x600000 slot; record flash growth.
- [ ] **Step 3: All builds:** `~/.platformio/penv/bin/pio run -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator -e ws-c5-35-engine -e ws-c5-35-v2` all SUCCESS; `ws-c5-35-engine` sizes unchanged.
- [ ] **Step 4: Host:** `make -C sim test` exit 0; regress "unchanged"; `make -C sim bench` exit 0; `test_v2_runner device_loop_completes_frames` passes on Codex and Echoes too (extend it).
- [ ] **Step 5: Commit** `feat(v2): ws-c5-35-v2 draws Codex and Echoes from list blocks, drag to scroll`.
- [ ] **Step 6: Hardware (OWNER-RUN unless a board is attached; never claim it otherwise).** `stty -F PORT -hupcl`; flash with `esptool --no-stub`; `~/.platformio/penv/bin/python tools/bootprobe.py`: 12 clean resets, boot heap above 55 KB, median Scan below 14 ms. Fix the palette (ASPECT THEME; check perf.csv column 25) and FRAMELOG 60 s on Codex and on Echoes on `ws-c5-35-v2` and `ws-c5-35-engine`, same palette, same card: medians within 1 ms. By hand, built-in theme: (a) Codex looks and pages as `ws-c5-35-engine` (filters, PREV/NEXT, the range text); (b) drag up 2 rows and down again: rows follow the finger, the range text follows; (c) a drag that ends on a row opens nothing; (d) a tap on a row opens its detail, BACK returns to the same offset and filter; (e) a slow drag for 5 s: no ring, no MENU; (f) a still finger on a row 3 s: the ring, then MENU, no detail; (g) Echoes pages and drags; (h) `tools/sdput.py PORT put docs/v2/examples/blocks-demo`, choose it: Codex shows 5 rows and drags; skips read from `diag.log`. Record pass/fail per item and the numbers.
- [ ] **Step 7:** commit any fixes from step 6 (owner session), then report.

---

## Stage 4b (outline; planned in full once 4a has passed on hardware)

Each converts one screen as an engine screen with Task 6's pixel tests, Task 7's bench rows and a hardware FRAMELOG item.
1. **Omens:** `omens.rows` (fields `omen`, `source`, `conf` (colour), `ago`, `located`, `test`), rows open the in-screen
   alert detail: decide then whether the detail mode is a second theme screen reading `selected.*` (preferred: the spec's
   "Detail is an ordinary screen") or a context mode on the same screen; AlertTest/AlertPage/AlertClose actions.
2. **Files:** `files.rows` (`name`, `size`, `active`), a row `select` action and a `selected` row look (cells gain a
   per-row selected ink), DELETE and the YES/NO confirm as a group shown by the context (`files.confirm`), timing as v1.
3. **Mesh:** `mesh.nodes` (`id`, `age`, `loss`, `live`), the device pager and the diagnostics pages; decide whether a
   node page is a list of one or value blocks over `selected.*`.
4. **Domain's rows:** `domain.rows` source and the built-in template, tested against v1's rows on a test screen; the
   screen converts in stage 5 (Decision 6). `selected.*` grows the fields Detail needs (stage 5 reads them).
5. 4b closes stage 4: format.md, example, all builds, hardware gate per converted screen.

## Deferred (with their stage)

Map/plot, settings controls, Detail, Domain, Attune, Aspect, MENU converted, classic block retired: 5. Alert screens and
ending the engine-screen fallback: 6. Designer 2.0 and the per-screen meter: 7. Stage-3 minors M1-M5 (picker: restart
status, `built-in` folder name, case of the configured name, 48-entry listing, listing time not logged). Stage-2 minors:
a tap lost right after an alert starts; hold target one pass late; `incremental_equals_full` never flips `v1Chrome` on a
classic screen. Pixel-offset (smooth) scrolling and fling: not planned (Decision 2).

## Self-review notes

- Spec stage 4: list + row templates (Tasks 2, 4), data sources (Task 3), Codex and Echoes converted (Task 6), Omens,
  Files, mesh, Domain list (4b; Domain's screen to stage 5, Decision 6), POI (Decision 7). Settled notes: drag to scroll
  (Task 5), screen context set by `open`/`filter` and read by `selected.*`/`codex.filtered` (Decisions 14-15, Tasks 3, 5),
  Detail reads `selected.*` (context ready; Detail converts in stage 5).
- Brief facts: same-palette gate (Task 9 step 6), heap and `.dram0.bss` (Global Constraints, Task 9), pixel identity per
  converted screen (Task 6), `-hupcl`/`sdput`/`diag.log` (Task 9), the touch interactions pinned by tests (Task 5 and
  Review Focus), the entry double compose (Decision 17, Task 1), stage-3 minors M6/M7 folded (Decision 19).
- Anti-goals: stranding (escape unchanged and tested against drags, Decision 5); hidden alerts (fallback, Decision 16);
  slow drawing (Decisions 17-18, Tasks 1, 7, 9); built-in changing (no new listed difference).
- Types defined once and used under these names: `v2theme::Cell/CellKind/B_LIST`, `v2data::engineOf/listSrc/fieldFrom`,
  `v2ctx::Context`, `v2list::*`, `v2proj::*`, `v2listdraw::list`, `v2touch::ListGesture/SLOP_PX/FOLLOW_FINGER/clampScroll`,
  `Runner::listPress/takeScroll/takeListTap/listRows/context/syncContext/entryShown`, `v2loop::run`.
