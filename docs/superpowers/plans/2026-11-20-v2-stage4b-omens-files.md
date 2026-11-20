# UMBRAVOX 2.0 Stage 4b (Omens, Files, screen modes) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Omens and Files become engine screens drawn from blocks on `ws-c5-35-v2`, pixel-identical to v1.4 in every state
(lists, Omens' alert detail, Files' delete confirm) and as fast, through two general additions a theme can use: screen
**modes** (blocks shown only while the screen is in a mode) and a **paragraph** block (firmware multi-line text, paged).

**Architecture:** As 4a's Codex/Echoes: `"engine": "omens" | "files"` keeps the v1 router, engine, adapter state and touch
gate on that screen, and the runner draws it from blocks. The Omens detail and the Files confirm stay where v1 keeps
them (adapter statics, `ui::Nav`); the scene says which mode is on, and any block may carry `"when": "<mode>"` or
`"when": "!<mode>"`. 4a's list machinery is generalised from two typed scenes to a `v2data::Scenes` set, so a list
source, its fields, its row action and its window are table entries rather than `codex ? : echoes` branches.

**Tech Stack:** C++17 (host g++ with ASan/UBSan; ESP32-C5 via PlatformIO/pioarduino), Python 3 (the embed tool).

**Spec:** `docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md` (stage 4; binding: "Blocks", "Navigation",
"Settled after the builder check", "Speed", "Anti-goals"). As built: `docs/superpowers/plans/2026-11-22-v2-stage4-lists.md`
(4a; its Decisions 1-19 hold here unless restated), `docs/v2/format.md`. Facts with file:line: `private/agent/notes/4b-survey.md`
(local; v1 geometry, inks, handlers, fixtures). Owner calls 2026-11-19 (Engram `umbravox/decision/v2-stage4b-owner-calls`):
Mesh and `domain.rows` move to stage 5; modes, not a separate Detail screen; the v1 Files confirm fix landed first (b0d7935).

## Global Constraints

- Waveshare 3.5" only (480x320). CYD envs, every v1 test, `test_engine_pixels` and the regress run stay green and unchanged.
- **v1 code is not touched.** Allowed outside `ui/v2/`, `device/v2dev.*`, `sim/`, `tools/embed_v2_builtin.py`, `docs/v2/`:
  `device/engine_adapter.h/.cpp`, `device/main.cpp`, `device/alertlog.cpp`, only under `#if defined(UMBRAVOX_V2)`. No file
  under `ui/` outside `ui/v2/` changes; a v1 function needed with a new parameter is copied into `ui/v2/`. Including a
  v1 header from `ui/v2/` to call an unchanged function (a splitter, a formatter) is allowed.
- **Pixel identity:** the built-in theme hashes to the 480-wide entries of `sim/engine_pixels.inc` on every screen and
  palette (MENU's stage-3 difference stays the only one). Omens and Files through blocks equal v1 `composeStrip` over
  the whole panel for every fixture state of Tasks 6-7 on all 10 palettes. Never fixed by editing `engine_pixels.inc`.
- **Speed:** hardware draw median within 1 ms of `ws-c5-35-engine` on the same palette (perf.csv column 25), on Omens
  and on Files, idle and while paging; Scan still below 14 ms. Host: Task 8's gate (1.08x of v1). Integer maths only in
  `ui/v2/` (`make -C sim v2-nofloat-check`): Files' size text is an integer formatter (v1's `uiproj::fmtBytes` uses `%.1f`).
- **Memory:** boot heap above 55 KB; `.dram0.bss` does not grow (`ws-c5-35-v2` 94768). New state in the runner or
  `v2dev` Live (PSRAM); no new static object in device code bigger than a pointer.
- Untrusted input: every new key bounded and refused on a malformed value; parsing tests build with ASan/UBSan.
- Device builds use `-Werror=format-truncation` (`%.Ns`). `device/*.cpp` compiles in every env.
- Passive only. New actions reach only what today's taps reach (open an alert, test alert, page, select, delete, confirm).
- Work in `.worktrees/v2-stage4b` (branch `v2-stage4b`, cut from `main` b0d7935). Commits as
  `Em3ritus <152051018+Em3ritus@users.noreply.github.com>`, exactly one trailer `Co-Authored-By: Claude <noreply@anthropic.com>`.
  Never push or merge. No absolute home paths in tracked files. No bare `git stash`.
- Tests first, RED shown. Run as `make -C sim X && sim/X`. Every task ends with `make -C sim test` (exit 0) and
  `make -C sim regress MANIFEST="$(git rev-parse --path-format=absolute --git-common-dir)/../private/baseline/MANIFEST.md5"`
  ("unchanged"; "the regress command").
- Hardware: `stty -F PORT -hupcl` first; flash with `esptool --no-stub` (`docs/lessons.md` #15); `tools/bootprobe.py --port /dev/ttyACM0`;
  install with `tools/sdput.py PORT put <folder>` (a stage that changes `docs/v2/examples/blocks-demo` re-puts it before
  any hand check), choose with `sdput.py PORT select`; skips from `diag.log`.

## Decisions this plan makes (owner: overrule here; least certain first). None changes pixels vs v1.4.

1. **Modes are a common block key.** `"when": "omens.detail"` / `"!omens.detail"` / `"files.confirm"` / `"!files.confirm"`
   on any block of that engine screen (refused elsewhere: `block %d: %s needs the %s screen`). A hidden block draws
   nothing and has no tap. A mode flip repaints the whole screen once (the runner marks every block) and cancels a
   press in progress (the finger must lift before anything on the new mode can be pressed). `v2data::Mode { M_OMENS_DETAIL,
   M_FILES_CONFIRM, M_N }`, `v2data::modeOn(Mode, const Ctx&)` reads the scene (`omnr::OmenScene::detail != nullptr`,
   the Files scene's `confirm`). Cells keep their own `when` (a row field); a cell `when` may now be negated too (`"!selected"`).
2. **A `para` block draws firmware multi-line text, paged.** Keys: `source` (a para source), text keys (`ink`, `font`,
   `scale`), `text_x` (default 0), `line_h` (8-64), `lines` (1-16: lines per page). Columns = `(w - 2*text_x) / (6*scale)`
   (v1 Omens: rect = body, text_x 4, scale 2 -> 38; Files: rect = list, text_x 6, scale 1 -> 75). The split is the
   source's v1 splitter (Omens: `omnr::detailLines` in `ui/omens_render.h`, fixed-width, every character kept; Files: v1's two-line name split), so
   the block only decides columns, line height, position and page size. The device pages Omens' detail by the theme's
   `lines` (`Runner::paraLines()`, 0 when the screen has none), as 4a pages lists by `listRows()`.
3. **Files rows are keyed by their absolute index at touch-down.** The hit is `FileSelect` with payload = index - offset
   at touch-down and key = the absolute index in decimal; the device applies it only if the index is still `< filesN`
   and the offset still equals the one at touch-down (else nothing). Rescans happen only after REFRESH, DELETE/YES or
   entering Files, none of which can fire during a press on the list. Row selection fires on lift (4a Decision 4).
4. **Row colours:** the cell colour `band` (Codex) gains a sibling `conf` (Omens: ICE for a test row, else red HIGH,
   amber MEDIUM, witch otherwise, exactly v1's `cc`). Same `Color.kind` 4 ("the row's colour"), refused on the wrong source.
5. **Two-line empty words.** A list may set `empty_y2` (the second line's top, relative to the list) and `ink2`; the
   source supplies both lines (Omens: `NO MATCHES RECORDED` / `THIS BOOT / FILTERED HISTORY`, or `ALERTS DISABLED` /
   `CHANGE LEVEL IN SETTINGS` at level OFF; Files: `NO CARD` or `NO LOGS`, one line, and its ink comes from the tone:
   `NO CARD` alert (red), `NO LOGS` neutral (`ink`)).
6. **A text cell can sit before another field:** `"before": "<field>", "gap": n` (0-32, default 8): right-aligned so it
   ends `gap` px left of where that field's right-aligned text starts in the same rect (v1 Files' `IN USE` left of the
   size). The named field must be a text field of the same source.
7. **A list scrollbar:** `"scrollbar": {"x": dx, "w": 1-4, "track": colour, "thumb": colour}`, drawn only when total >
   shown, thumb maths copied from v1 `ui/files_render.h:110-118`. Any list may use it.
8. **New actions** (engine screen only, else refused): `alert.test` (v1 AlertTest: pushes the test alert and moves to
   Scan; the runner follows the device's screen as stage 3's `moved`), `alert.close` (AlertClose), `files.refresh`,
   `files.delete`, `files.yes`, `files.no` (v1's, through `ui::filesConfirmOpen/Answer` from b0d7935), and the row action
   `select` (a `files.rows` list's `on_tap`; `open` stays the row action on `codex.filtered` and now `omens.rows`: AlertOpen
   with key = the alert id). `page:prev|next` on Omens pages the detail text while `omens.detail` is on (v1 AlertPage);
   on Files it is v1 FilePage (clears the selection). Disabled looks: Omens' `<`/`>` are never disabled (v1 draws them
   the same); Files' follow `first > 0` / `first + shown < total`; `files.delete` is disabled when nothing deletable is selected.
9. **Fields.** `omens.rows`: `omen` (`TEST ALERT` for a test row), `source`, `conf` (`SIMULATED` `HIGH` `MEDIUM` `LOW`),
   `ago` (`42S` `5M` `2H`), `test` (flag), `located` (flag; v1 Waveshare does not draw it). `files.rows`: `title` (v1
   `fileTitle`), `kind` (`CAPTURES` `SESSION FOLDER` `LEGACY ROOT`), `size` (v1 Files' format, integer), `active` (flag),
   `selected` (flag).
10. **Sources.** Omens screen: `omens.level` (`LEVEL LOW|MEDIUM|HIGH|OFF`; warn at OFF, else neutral), `omens.detail`
    (para), `omens.detail_page` (`1 / 3`). Files screen: `files.status` (`REFRESH`, `DELETED` good, `FAILED` alert),
    `files.range` (`1-3 / 9`, or `PARTIAL` warn), `files.delete` (`DELETE` / `IN USE`; alert when deletable, else off),
    `files.confirm_name` (para, at most 2 lines), `files.confirm_size` (`820K - CANNOT UNDO`). Windows: `omens.rows` 6
    (`ui::MAX_OMEN_ROWS`), `files.rows` 4 (FilesStore MAXROWS).
11. **`v2data::Scenes`** `{scan, codex, echoes, omens, files}` replaces the typed scene arguments of `V2Hooks::snapshot`
    and `v2dev` Live; `v2data::Ctx` holds a `Scenes`. Per list source a `v2list::Spec` row (window, keyed, fields, row
    action, engine screen) replaces the branches in `runner.cpp` (`syncContext`, `listPress`, `listMeta`, `signRows`,
    `listEnded`) and `loader.cpp`. Task 1 is that refactor with no behaviour change.
12. **Omens' title and centre button change with the mode** by `when` blocks (`OMENS` / `OMEN DETAIL`; `TEST ALERT` +
    `SIMULATED / NO RF` / `BACK TO OMENS` + `omens.detail_page`), and the detail's `<`/`>` are unframed (two button
    pairs, one per mode). The title uses the title font role as 4a's built-in Codex title does.

## Review Focus

1. **The alert behind an open detail leaves the log** (evicted, or a test alert re-pushed): the detail keeps showing the
   copy v1 holds, its page count does not change, BACK returns to the list at its offset. (Task 5: `detail_survives_evict`.)
2. **A mode flip under a finger** (DELETE pressed, the confirm appears where the finger is; YES under a finger still
   down): no tap fires on the new mode until the finger lifts, and v1's 400 ms arm still applies. (Task 5: `mode_flip_cancels_press`.)
3. **The Files list changes between touch-down and lift** (a page, a rescan after a delete result, the active log
   rolling over): the lift selects the row it went down on, or nothing. (Task 5: `select_after_shrink`, `select_after_page`.)
4. **TEST ALERT from a theme's Omens** moves to Scan with the alert showing; BACK from Scan reaches the theme's Omens,
   not v1's. (Task 5: `alert_test_moves_to_scan`.)
5. **A theme's Omens list with more or fewer rows than v1** (6 rows of 22 px, 1 row, empty at level OFF, offset past
   the end after alerts expire): rows drawn = rows projected, paging by rows shown, the offset clamps. (Tasks 4, 10: `omens_rows_window`.)

---

### Task 1: Scenes and list specs (refactor, no behaviour change)

**Files:**
- Modify: `ui/v2/data.h`, `ui/v2/lists.h/.cpp`, `ui/v2/runner.h/.cpp`, `ui/v2/loader.cpp`, `ui/v2/compose.h`,
  `ui/v2/draw.cpp`, `device/v2dev.h/.cpp`, `device/engine_adapter.h/.cpp`, the sim tests that build a `Ctx` or call `snapshot`.
- Test: `sim/test_v2_lists.cpp`

**Interfaces:**
- Produces: `struct v2data::Scenes { const scanr::ScanScene* scan; const codr::CodexScene* codex; const echr::EchoScene* echoes;
  const omnr::OmenScene* omens; const flsr::FilesScene* files; }` (null off that screen); the v1 types are
  `omnr::OmenScene`, `flsr::FilesScene`; `v2data::Ctx { const scanr::ChromeState* chrome; Scenes sc;
  const v2pick::Picker* pick; const v2ctx::Context* ctx; int listRows; int paraLines; }`;
  `struct v2list::Spec { v2data::Src src; v2theme::Classic engine; uint8_t window; bool keyed; uint8_t nFields;
  const char* const* fieldNames; uint32_t flagMask; uint8_t rowAction; }` and `const v2list::Spec* v2list::spec(v2data::Src)`
  (null for a non-list source); `V2Hooks::snapshot(const scanr::ChromeState&, const v2data::Scenes&, bool v1Chrome)`.
- `listSrc`, `listWindow`, `listKeyed`, `fieldName`, `fieldFrom`, `fieldIsFlag` become one-line reads of `spec()`.

- [ ] **Step 1: RED:** `spec_table` in `test_v2_lists.cpp`: `spec(S_CODEX_ROWS)->window == 8 && keyed`, `spec(S_ECHO_ROWS)->window == 6 && !keyed`,
  `spec(S_GPS_FIX) == nullptr`, every field name round-trips through `fieldFrom` for both sources. Fails to compile.
- [ ] **Step 2:** Add `Scenes`, `Spec`, `spec()`; move `Ctx` to hold `Scenes`; replace each `codex ? : echoes` branch in
  `runner.cpp` and `loader.cpp` (survey "4a extension points") with `spec()` reads; change the hook and `v2dev` Live.
- [ ] **Step 3: GREEN:** `spec_table`; every existing v2 test unchanged; `make -C sim test`; regress unchanged;
  `pio run -e ws-c5-35-v2 -e ws-c5-35-engine -e nm-cyd-c5` succeeds.
- [ ] **Step 4: Commit** `refactor(v2): list sources as a spec table; scenes as one set`.

### Task 2: Format: engine omens/files, modes, para, list extensions, sources, actions

**Files:**
- Modify: `ui/v2/theme.h` (Block `when` mode + negate bit, `B_PARA` and its keys, list `empty_y2`/`ink2`/scrollbar,
  Cell `before`/`gap` and negated `when`), `ui/v2/data.h` (new `Src` values and names, `Mode`, `engineOf`), `ui/v2/nav.h`
  (new actions, `select`), `ui/v2/loader.cpp`, `ui/v2/limits.h`
- Test: `sim/test_v2_loader.cpp`

**Interfaces:**
- Produces: `v2theme::Block::mode` (`uint8_t`, `v2data::M_N` = none) and `Block::modeNot` (bool); `B_PARA` with
  `Block::para { uint8_t lineH, lines, textX; }`; `Block::list.empty2Y`, `list.ink2`, `list.bar { int8_t x; uint8_t w; Color track, thumb; bool on; }`;
  `Cell::whenNot`, `Cell::before` (field index or 0xFF), `Cell::gap`; `Src` `S_OMEN_ROWS, S_FILE_ROWS, S_OMEN_LEVEL,
  S_OMEN_DETAIL, S_OMEN_DPAGE, S_FILE_STATUS, S_FILE_RANGE, S_FILE_DELETE, S_FILE_CNAME, S_FILE_CSIZE` with the names of
  Decision 10 and `"omens.rows"`, `"files.rows"`; `v2data::paraSrc(Src)` true for `S_OMEN_DETAIL`, `S_FILE_CNAME`;
  `v2nav::ACT_ALERT_TEST, ACT_ALERT_CLOSE, ACT_FILES_REFRESH, ACT_FILES_DELETE, ACT_FILES_YES, ACT_FILES_NO, ACT_SELECT`.

- [ ] **Step 1: RED:** in `test_v2_loader.cpp`: `engine_omens_files` (both accepted; `"engine": "mesh"` refused with the
  accepted names in the message); `mode_keys` (`"when": "!files.confirm"` loads with mode/negate set; `"omens.detail"` on a
  files screen refused `needs the omens screen`; unknown mode refused); `para_keys` (`line_h` 7 and 65 refused, `lines` 0
  and 17 refused, a non-para source refused, a para source on a value block refused); `list_ext_keys` (`empty_y2`, `ink2`,
  scrollbar `w` 0 and 5 refused, `before` naming a flag field refused, `gap` 33 refused, `conf` colour on `codex.filtered`
  refused and `band` on `omens.rows` refused); `row_actions` (`select` only on `files.rows`, `open` on `omens.rows` accepted,
  `open` on `files.rows` refused); `new_actions_need_screen` (`alert.test` on Codex refused). Fails.
- [ ] **Step 2:** Implement the keys and refusals with stage 3's message shapes; each bound from Decisions 1-10.
- [ ] **Step 3: GREEN:** `test_v2_loader` (ASan/UBSan); `make -C sim test`; regress.
- [ ] **Step 4: Commit** `feat(v2): format for omens/files engine screens, modes, para blocks, list extensions`.

### Task 3: Sources: Omens and Files rows, values, para text, projections

**Files:**
- Create: `sim/v2_omens_files_fixture.h` (the states of Tasks 6-7, built from `sim/omens_fixture.h` and `sim/files_fixture.h`)
- Modify: `ui/v2/lists.cpp`, `ui/v2/draw.cpp` (`read()`), `ui/v2/project.h` (+ `.cpp` if needed: `v2proj::omens(..., int rows)`,
  `v2proj::files(..., int rows)`, `v2proj::fmtSize(uint32_t bytes, char* out, size_t cap)` integer)
- Test: `sim/test_v2_lists.cpp`

**Interfaces:**
- Consumes: Task 1 `spec()`, `Scenes`; Task 2 `Src` values.
- Produces: `v2list::rows/field/key/page/emptyText` for `S_OMEN_ROWS` and `S_FILE_ROWS`; `const char* v2list::emptyText2(Src, const Ctx&)`;
  `int v2data::paraLine(Src, const Ctx&, int cols, int line, char* out, size_t cap)` (returns the line count; `line` out
  of range writes ""); `bool v2data::modeOn(Mode, const Ctx&)`.

- [ ] **Step 1: RED:** `omen_fields` (each fixture row's fields equal the strings v1 `composeStrip` draws: `FLOCK-CAM`, the age
  formats `42S`/`5M`/`2H`, `SIMULATED` on the test row); `file_fields` (title, kind by name substring, size, active, selected);
  `omen_keys` (key = decimal id, stable when a test alert moves to the front); `file_keys` (absolute index); `para_omens`
  (38 columns: the lines equal v1's detail lines on pages 1 and 2 of the long fixture); `para_files_name` (75 columns, 2 lines
  max, a 64-char path); `values` (`omens.level` at each level with its tone, `files.status`/`range`/`delete`/`confirm_size`
  per state); `modes` (`modeOn` follows `detail` and `confirm`; null scenes read off); `fmt_size_matches_v1` (v1 Files' size
  text for 0, 999, 1000, 1 MiB - 1, 4 GiB - 1); `projection_rows` (`v2proj::omens(rows=6)` projects 6, `files(rows=4)` 4, and
  rows=3 equals v1's projection byte for byte). Fails.
- [ ] **Step 2:** Implement, copying v1 formats exactly (survey section 1); `fmtSize` with integer maths only.
- [ ] **Step 3: GREEN:** `test_v2_lists`; `make -C sim v2-nofloat-check`; `make -C sim test`; regress.
- [ ] **Step 4: Commit** `feat(v2): omens and files sources, para text, projections`.

### Task 4: Drawing: modes, para, scrollbar, two-line empty, before-cells, conf colour

**Files:**
- Modify: `ui/v2/list_blocks.cpp/.h`, `ui/v2/draw.cpp/.h` (para), `ui/v2/runner.h/.cpp` (mode visibility, a mode flip
  marks every block, `paraLines()`, per-row signatures over the new sources)
- Test: `sim/test_v2_list_draw.cpp`, `sim/test_v2_draw.cpp`

**Interfaces:**
- Consumes: Task 3 readers. Produces: `int Runner::paraLines() const`; `void v2draw::para(Canvas&, const Block&, const Ctx&, int page)`.

- [ ] **Step 1: RED:** `hidden_block_draws_nothing` (a `when` block off its mode leaves its rect untouched); `mode_flip_repaints`
  (flip `confirm`: the next present marks the whole panel); `para_page` (page 2 draws lines 9-16, nothing below `lines`);
  `scrollbar_matches_v1` (Files list with 9 files at offsets 0, 3, 6: the bar's pixels equal v1's); `empty_two_lines`
  (Omens empty at level 2 and level 3, pixels equal v1's in the list rect); `before_cell` (`IN USE` ends 8 px left of the
  size text for sizes of 1-5 characters); `conf_colour` (each confidence and the test row); `omens_rows_window` (6 rows of
  22 px: 6 drawn, none outside the rect; 1 row; offset past the end clamps). Fails.
- [ ] **Step 2:** Implement.
- [ ] **Step 3: GREEN:** both tests; `make -C sim test`; regress.
- [ ] **Step 4: Commit** `feat(v2): draw modes, para blocks, scrollbars and the omens/files cells`.

### Task 5: Touch and actions on the new screens

**Files:**
- Modify: `ui/v2/runner.h/.cpp` (row action by `spec()->rowAction`, `select` hits, mode-hidden blocks out of the hit list,
  a mode flip cancels the press), `ui/v2/nav.h`
- Test: `sim/test_v2_gesture.cpp`, `sim/test_v2_runner.cpp`

**Interfaces:**
- Produces: `takeListTap` returns `AlertOpen` (key = id) on `omens.rows`, `FileSelect` (payload, key = absolute index)
  on `files.rows`, `OpenDeviceDetail` on `codex.filtered` as before; the new actions map to `uieng::Action::AlertTest,
  AlertClose, FileRefresh, FileDelete, FileConfirmYes, FileConfirmNo` hits handled by the device.

- [ ] **Step 1: RED:** `omen_row_opens_by_id`; `file_row_selects_on_lift`; `select_after_page` (page between down and lift:
  nothing); `select_after_shrink` (the device's `filesN` drops below the index: nothing); `mode_flip_cancels_press`;
  `hidden_blocks_have_no_taps` (in confirm: DELETE's rect taps nothing, YES/NO tap); `alert_test_moves_to_scan` (the hit,
  then the runner on Scan, `back` returns to the theme's Omens); `detail_survives_evict` (the scene's detail copy kept
  while the fixture's log evicts that alert; `omens.detail_page` stays `1 / 2`); `page_in_detail` (`page:next` in detail
  yields AlertPage +1 and does not move the list offset). Fails.
- [ ] **Step 2:** Implement.
- [ ] **Step 3: GREEN:** both tests; `make -C sim test`; regress.
- [ ] **Step 4: Commit** `feat(v2): omens and files row actions, mode-aware taps`.

### Task 6: Built-in Omens from blocks

**Files:**
- Modify: `ui/v2/builtin/screens/omens.json` (`"engine": "omens"`), `ui/v2/builtin_theme.inc` (regenerated by
  `tools/embed_v2_builtin.py`), `sim/test_v2_pixels.cpp`, `sim/test_v2_list_draw.cpp` (or a new `sim/test_v2_omens_files.cpp`
  added to the Makefile's `test:` list)
- Test: as above

- [ ] **Step 1: RED:** `omens_matches_v1`: for every palette (10) x state (list with 3 rows; total 9 at offset 3; a test row
  first; empty; empty at level OFF; detail page 1 of 2; detail page 2 of 2; a one-page detail), the whole panel drawn
  from the built-in blocks equals v1 `composeStrip`. `builtin_matches_v14` keeps passing. Fails (omens.json is still classic).
- [ ] **Step 2:** Write `omens.json` from the survey's geometry (Decisions 4, 5, 12): list `[8,84,464,140]`, `row_h` 44,
  `rows` = divider (`skip_first`), stripe (`conf`), omen, source, age (right), conf word; header text blocks; the two
  modes' title, buttons and para (`[8,52,464,172]`, `text_x` 4, scale 2, `line_h` 18, `lines` 8). Regenerate the include;
  `make -C sim v2-builtin-check`.
- [ ] **Step 3: GREEN:** `omens_matches_v1`, `builtin_matches_v14`, `make -C sim test`, regress.
- [ ] **Step 4: Commit** `feat(v2): built-in Omens as blocks`.

### Task 7: Built-in Files from blocks

**Files:** as Task 6 with `files.json` and `files_matches_v1`.

- [ ] **Step 1: RED:** `files_matches_v1`: every palette x state (3 rows, row 0 active and row 1 selected; nothing selected;
  the active row selected (DELETE shows `IN USE`); 9 files at offset 6 (scrollbar, NEXT disabled); `DELETED`; `FAILED`;
  `PARTIAL`; no card; no logs; the confirm with a 64-char name) equals v1 `composeStrip`. Fails.
- [ ] **Step 2:** Write `files.json`: list `[8,52,464,172]`, `row_h` 44, `select`, cells: highlight box + frame (`when:
  selected`), divider (`skip_first`, `when: !selected`), title twice (`selected` BRIGHT / `!selected` TEXT), kind, size
  (right), `IN USE` (`before: size`, `when: active`); scrollbar; bar buttons with `edge`/`disabled`; the `files.confirm`
  mode's frame, words, para name (`text_x` 6, scale 1, `line_h` 12, `lines` 2), size line, YES/NO. Regenerate; builtin check.
- [ ] **Step 3: GREEN:** `files_matches_v1`, `builtin_matches_v14`, `make -C sim test`, regress.
- [ ] **Step 4: Commit** `feat(v2): built-in Files as blocks`.

### Task 8: Host speed gate for Omens and Files

**Files:** Modify `sim/bench_v2_lists.cpp` (rows for Omens list, Omens detail page flips, Files list, Files confirm flip).

- [ ] **Step 1:** Add the rows with `sim/v2_loop.h`'s device-loop shape; gate each at 1.08x of v1's same-state frame.
- [ ] **Step 2: Run** `make -C sim bench`: every row within the gate; record the numbers in the commit message.
- [ ] **Step 3: Commit** `test(v2): host speed gate for omens and files`.

### Task 9: Format doc and example theme

**Files:** Modify `docs/v2/format.md` (Blocks table: `para`; common key `when`; Lists: the new sources, fields, `conf`,
`empty_y2`/`ink2`, `scrollbar`, `before`/`gap`, `select`; Sources; Actions; engine screens list), `docs/v2/examples/blocks-demo/`
(`screens/omens.json` and `screens/files.json` as engine screens with a different look: 5 Omens rows of 26 px with `before`
placing the age; Files with a 4 px scrollbar), `sim/test_v2_example.cpp`.

- [ ] **Step 1: RED:** `test_v2_example`: the demo's Omens and Files load and draw in every mode without a cell outside its row. Fails.
- [ ] **Step 2:** Write the docs and the two screens; `make -C sim v2_png && sim/v2_png docs/v2/examples/blocks-demo omens "$(mktemp -d)/omens.png"` (and `files`); look at both.
- [ ] **Step 3: GREEN:** `test_v2_example`; `make -C sim test`; regress.
- [ ] **Step 4: Commit** `docs(v2): omens, files, modes and para blocks in the format and the example`.

### Task 10: Device: engine Omens/Files, projection, actions, builds, hardware gate

**Files:** Modify `device/engine_adapter.cpp` (snapshot passes `omens`/`files` scenes on their engine screens; AlertPage
pages the detail by `paraLines()` and the list by `listRows()`; FilePage by `listRows()`; the new actions; FileSelect
checks index and offset per Decision 3), `device/main.cpp` (Omens fill and `nav.maxScroll` by `listRows()`, `filesPublish`
visible rows by `listRows()`), `device/v2dev.cpp`, all under `#if defined(UMBRAVOX_V2)`.

- [ ] **Step 1:** Builds: all five envs (`nm-cyd-c5 nm-c5-node nm-c5-coordinator ws-c5-35-engine ws-c5-35-v2`) succeed; record
  `.dram0.bss` (94768, no growth) and flash size.
- [ ] **Step 2:** `make -C sim test`; regress; `git grep -nE "/home/[a-z]+"` empty.
- [ ] **Step 3: Hardware (OWNER-RUN unless a board is attached; never claim it otherwise).** Flash `ws-c5-35-v2` with
  `esptool --no-stub`; `tools/bootprobe.py --port /dev/ttyACM0`: 12 clean resets, boot heap at least 55 KB. FRAMELOG 60 s
  on Omens and Files on `ws-c5-35-v2` and `ws-c5-35-engine`, same palette (perf.csv column 25): medians within 1 ms. By hand,
  built-in theme: (a) Omens looks as on `ws-c5-35-engine`, pages, drags; (b) tap a row: the detail, `<`/`>` page it, BACK
  returns to the same offset; (c) TEST ALERT: Scan with the alert; BACK reaches Omens; (d) Files looks the same, drags,
  a tap selects on lift, a drag selects nothing; (e) DELETE: the card stays up, NO, the 10 s timeout, YES on a spare log
  deletes it; (f) PREV/NEXT disabled looks at the ends. Then `sdput.py PORT put docs/v2/examples/blocks-demo`, select it:
  (g) the demo Omens (5 rows) and Files (scrollbar) work; `select -`. Record pass/fail per item and the numbers.
- [ ] **Step 4: Commit** `feat(v2): device runs Omens and Files from blocks`.

## Deferred (with their stage)

Mesh (a pager of text pages: value blocks over page sources) and `domain.rows` with the Domain screen: stage 5 (owner,
2026-11-19). Everything 4a deferred stays deferred (4a plan "Deferred"), plus 4a's 7 minors in its SUMMARY (first: two taps
on different rows in one loop pass drop the first).

## Self-review notes

- Outline coverage: Omens (Tasks 2-6, 10; the detail as a mode by owner call), Files (Tasks 2-5, 7, 10; select, selected
  look, confirm as a mode, timing as b0d7935), Mesh and Domain rows moved (owner), stage 4 closed by Tasks 9-10.
- Types used under these names: `v2data::Scenes/Mode/modeOn/paraSrc/paraLine`, `v2list::Spec/spec/emptyText2`,
  `v2proj::omens/files/fmtSize`, `Runner::paraLines`, `Block::mode/modeNot/para/list.empty2Y/list.ink2/list.bar`,
  `Cell::whenNot/before/gap`, the `S_OMEN_*`/`S_FILE_*` sources and `ACT_*` actions of Task 2.
- Unknowns left to the implementer, with the rule: the Files two-line name split (reuse v1's, do not reimplement);
  the Omens empty second line's y (read `ui/omens_render.h`).
