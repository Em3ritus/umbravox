# UMBRAVOX 2.0 Stage 2 (core blocks) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Format-2 themes get the core blocks (text, value, picture/clip, button, group), the built-in header and footer are rebuilt from them and still draw pixel-identical to v1.4, themes can add block-only screens, and taps run a fixed list of navigation actions, on the `ws-c5-35-v2` build.

**Architecture:** Everything new is in `ui/v2/` (host-tested in `sim/`) and `device/v2dev.*`. A classic block now covers only the body band; the runner draws every other block **over** the classic's composed strip (the classic's own chrome rows are repainted with the screen background, then the blocks, then the escape ring), so the v1 screens stay untouched. The runner owns a per-block present step (a signature per block, dirty rows into its own `StripScheduler`), the hit list for the screen, and the translation of v2 actions into today's `uieng::Hit`s, so the router and `dispatchTouch` keep doing the work. `device/engine_adapter.cpp` gets one hook table (`engineadapter::V2Hooks`) and calls it at four points; nothing under `ui/` outside `ui/v2/` changes.

**Tech Stack:** C++17 (host g++ with ASan/UBSan; ESP32-C5 via PlatformIO/pioarduino), Python 3 (the embed tool).

**Spec:** `docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md` (stage 2 = "Stages" item 2; binding: "Blocks", "Navigation", "Device behaviour", "Speed", "Settled after the builder check", "Anti-goals"). Stage 1 as built: `docs/superpowers/plans/2026-11-19-v2-stage1-plumbing.md` (its Decisions are now the format) and `docs/v2/format.md`.

## Global Constraints

- Waveshare 3.5" only (480x320, board `"waveshare35"`). The CYD envs, every v1 test, `test_engine_pixels` and the regress run stay green and unchanged.
- **v1 code is not refactored for 2.0.** Allowed v1 touches in this plan: `device/engine_adapter.h/.cpp` (the `V2Hooks` table and its call sites, all under `#if defined(UMBRAVOX_V2)`) and the existing `UMBRAVOX_V2` hooks in `device/main.cpp`. Nothing else outside `ui/v2/`, `device/v2dev.*`, `sim/`, `tools/embed_v2_builtin.py`, `docs/v2/`.
- **The built-in theme is pixel-identical to v1.4** on all 11 screens for every built-in palette (`pal::TH_COUNT`) at 480x320: its renders hash to the 480-wide entries of `sim/engine_pixels.inc`. Any pixel that cannot match is listed under "Listed differences" in `docs/v2/format.md` and left for the owner to approve; it is never fixed by changing `engine_pixels.inc`.
- Data, not scripting. Themes are parsed once at boot; nothing parses JSON or formats a template string per strip (values are formatted once per present step).
- Memory: `ws-c5-35-engine` `.dram0.bss` is at its cap and boot heap must stay above 55 KB. `Theme`, the runner (its block states and scheduler), theme pictures and fonts are allocated in PSRAM (`heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`); no new static object in device code bigger than a pointer. `ws-c5-35-v2` `.dram0.bss` stays within 64 bytes of stage 1's 94776.
- Speed: integer maths only in `ui/v2/` (the C5 has no FPU; a `v2-nofloat-check` target enforces it). Hardware gate: median scan draw ~12 ms, a rise past ~14 ms is a regression.
- Untrusted input: every new file kind (set files, pictures, fonts) is size-checked before reading and refused on any prefix; parsing tests build with `-fsanitize=address,undefined -fno-sanitize-recover=undefined`.
- Device builds use `-Werror=format-truncation`: `snprintf("%s")` into a smaller buffer fails; use `%.Ns`. `device/*.cpp` compiles in every env, so v2-only code stays inside `#if defined(UMBRAVOX_V2)`.
- Passive only; no new radio behaviour. Actions only reach what today's taps reach.
- Work in `.worktrees/v2-stage2` (branch `v2-stage2`). Commits are `Em3ritus <152051018+Em3ritus@users.noreply.github.com>` with exactly one trailer, `Co-Authored-By: Claude <noreply@anthropic.com>` (no model name, no session line). Never push or merge.
- Tests first: show the RED run before each implementation. Run tests as `make -C sim test_x && sim/test_x`. Every task ends with `make -C sim test` (exit 0) and the regress run against the main checkout's baseline, `make -C sim regress MANIFEST="$(git rev-parse --path-format=absolute --git-common-dir)/../private/baseline/MANIFEST.md5"` ("unchanged"; "the regress command" below). Never write an absolute home path into a tracked file.

## Decisions this plan makes (spec: "left to the builder"; overrule here)

1. **Classic block, stage 2 form.** A classic rect is either `[0,0,480,320]` (the classic draws today's chrome itself, as in stage 1) or the body band `[0,44,480,230]` (rows 44..273; the header is rows 0..43, the footer rows 274..319, matching `drawChrome`'s bands and the H-46 divider). A classic block must be the first block of its screen, and no other block may overlap its rect. The stage-1 whole-set rule stays: every theme wraps all 11 classic screens exactly once (their bodies still link to each other through today's router).
2. **How a classic draws only its body (the pixel-identity mechanism).** For each strip the classic screen's own `composeStrip` runs unchanged; then `v2draw::over` fills the strip's rows outside the classic rect with the screen's `bg` (default `void`), draws the other blocks in file order, then the escape ring. Today's chrome pixels are therefore always overwritten, never shown, and v1 code needs no "skip chrome" mode. Cost: header/footer strips draw chrome twice when they change (about 1 Hz); radar frames are untouched.
3. **v1-chrome fallback.** `over` draws only the ring (no fill, no blocks) and the hit list passes through unchanged while (a) the Scan alert takeover is shown (stage 6 owns alert screens; an alert must never be hidden), or (b) a v1 layout pack is active (`uieng::activeLayout()` non-null; its pieces would not match the blocks). A flip into or out of fallback forces a full repaint.
4. **Block types and fields** (JSON keys; unknown keys refused): common `type`, `rect`, `bg`, `frame` (`{"art": file, "slice": [l,t,r,b]}`, nine-slice by repetition), `on_tap`, `on_hold`. `text`: `text`, `ink`, `font`, `scale` (1-4) or `fit` (1-4: largest scale that fits `w-8`, as v1 `fitScale`), `align` (`left|center|right`, default `center`: x = `r.x + (r.w - textW)/2`), `valign` (`top|middle|bottom`, default `middle`), `underline` (`{"y": dy, "ink": colour, "when": "always|on|selected"}`, label-wide, 2 px). `value`: the text fields plus `source` (required), `template` (default `"{}"`, `{}` is the source's text; a template without `{}` is a fixed label coloured by the source's tone), `tones` (map `good|warn|off|on|alert` to colours; defaults `green amber dim bright red`; neutral uses `ink`), `show` (`text` default, or a firmware indicator `title|battery|sd|poi|rec` that draws exactly as v1.4 draws that piece, at offsets from the block's rect). `picture`: `art` (its rect must be the picture's exact size; more than one frame animates, as v1 decor). `button`: the text fields with `label`, `icon` (`none|menu`), looks `pressed` and `selected` (`{"bg", "ink"}`), `on_tap` required; selected while its `on_tap` targets the current screen. `group`: `blocks` (children with rects relative to the group, inside it; no group inside a group). Colours are a v1 role name (`void panel grid edge edgeLit dim text bright witch witchHi bone sweep sweepHi live liveHi magenta ice green amber red`, resolved from `pal::` at draw time, so palette packs still recolour) or `#rrggbb`. `font` is `"5x7"` (default) or a file listed in the manifest's `fonts`. Strings: printable ASCII, at most 31 characters.
5. **Shared chrome sets.** Manifest `sets` lists ids; each is `sets/<id>.json` = `{"blocks":[...]}` (no classic, no include). A screen places a set with an `{"include": "<id>"}` entry in its `blocks` array; the set's blocks are copied there at load (z-order = position) and count against the per-screen and per-theme block limits.
6. **Actions** (strings; a fixed list, no expressions): `go:<screen>`, `back`, `menu`, `mark_poi`, `record.start`, `record.stop`, `record.toggle`, `set:bridge=on|off|toggle`, `open:gps`, `open:power`, `open:bridge`. `go:detail` is refused (Detail needs a tapped row; stage 4). `menu` opens the manifest's `menu` screen (default: the screen that wraps classic `menu`). `back` pops the runner's history (8 deep; empty: the start screen); on classic Detail it is v1 `Back` (keeps list scope and scroll). `record.*` and `set:bridge` do nothing when the state already matches, and `record.*` nothing while saving (as `scanpres::recordingHits`). `open:*` are today's header taps (`OpenGps`, `PowerDetail`, the bridge chip's hold to ATTUNE > BRIDGE). `filter`, `open(row)`, `dismiss_alert` and generic `set` arrive with lists (4), settings (5) and alerts (6).
7. **Data sources, stage 2** (only what the header and footer show; read from the same `scanr::ChromeState` `drawChrome` receives): `gps.fix` (`3D|2D|FIX` good, `STALE` warn, `ACQ` off), `mesh.nodes` (count, neutral), `bridge.state` (`ON` on, `OFF` off), `power.battery` (`NN%` or `?`; good when charging, warn at 20% or less, off with no cell, else neutral), `sd.state` (`READY` good, `ERROR` warn, `NONE` off), `rec.state` (`scanr::recLabel`, `REC` when off; alert when recording, warn for no card/saving/unsaved, else off), `poi.state` (empty when ready; `ui::poiLabel`, good when saved, else warn), `theme.title` (`pal::header(theme)`).
8. **Taps.** A block with `on_tap`/`on_hold` must be at least 44x44 px; its hit rect is its draw rect. At most one `on_hold` block per screen (the touch sampler has one hold target). Because `uieng::HitList` holds 22 items and today's chrome uses 10, a screen with a classic block may have at most 10 tap blocks; a block-only screen at most 22. v1 hits outside the classic rect are dropped; block hits are added topmost first, as `Hit{slot "v2", action OrientToggle (a router no-op), payload = block index}`, and translated when the tap commits.
9. **Reachability.** Every screen must be reachable from `start` through `go`/`menu` actions plus the fixed edges today's screen bodies provide (`v2nav::kClassicEdges`, a bitmask per classic screen, checked against the v1 hit functions by a test). Reported as `screen "%s" cannot be reached from "%s"`.
10. **Assets.** Manifest `art` (up to 16 `.art` files under `art/`) and `fonts` (up to 4 `.fnt` files under `fonts/`) are read once at boot into PSRAM and validated with `artpack::parse` / `fontpack::parse`; art total per theme `artpack::MAX_ART_TOTAL` (393216), animated picture area per screen at most 25600 px (v1 `animAreaMax(480)`), frame delays floored at 50 ms (v1 `artMinDelay(480)`). The built-in theme has none.
11. **Escape ring.** Shown from 1000 ms of a still hold until the 3000 ms fire: a ring centred on the touch-down point, outer radius 22, 4 px thick, `dim` track and `witchHi` arc filling clockwise from 12 o'clock in 16 steps (one per 125 ms), its 45x45 rect clamped inside the panel. Lifting, moving past the slop or firing erases it (its rows are recomposed). Drawn in every mode, including the v1-chrome fallback.
12. **Pressed look.** A button shows `pressed` while the finger is down inside it (from `touch::observed()`), so a tap that fires on touch-down still flashes.
13. **Provisional limits** (added to `ui/v2/limits.h`): strings pool 8192 bytes per theme, 4 sets, set file 16384 bytes, 16 pictures, 4 fonts, file names 23 chars (`^[a-z0-9_-]{1,18}\.(art|fnt)$`), history 8, `MIN_TAP` 44, `MAX_TAPS_CLASSIC` 10, `MAX_TAPS` 22, minimum block size 8x8 (tap blocks 44x44; picture = its art; group 1x1).

## Review Focus

1. **Many tap blocks on a classic screen.** A theme with 11+ tap blocks next to a classic body must be refused at load, and at runtime the hit list must never write past its 22 items. (Task 2: `taps_limit_classic`; Task 5: `hits_never_overflow`.)
2. **An alert while an SD theme with a moved header is on Scan.** The alert must show exactly as v1.4 (whole screen for HIGH) and a tap must dismiss it; the header blocks must not draw over it. (Task 4: `alert_frame_is_v1`; Task 5: `alert_hits_pass_through`.)
3. **Text longer than its block** (a 31-char template, `STALE` in a narrow block, 99999 nodes, a pack font wider than 5x7): nothing may draw outside the block's rect, or the dirty-rect present leaves stale pixels. (Task 3: `text_clipped_to_rect`.)
4. **Go to a block-only screen and back to the same classic** (scan -> about -> scan): the classic must repaint fully, the hold target must follow the screen, and a pending tap from the old screen must not fire on the new one. (Task 5: `go_block_only_and_back`; Task 7 hardware item c.)
5. **Incremental drawing equals a full redraw** over a sequence of chrome changes, presses and an escape hold that is lifted: no stale pixels from the per-block present step or the ring. (Task 5: `incremental_equals_full`.)

---

### Task 1: Block model and loader (text, value, picture, button, group, sets)

**Files:**
- Create: `ui/v2/data.h` (source names only here: `enum Src`, `srcFrom`; Task 3 adds the readers)
- Modify: `ui/v2/theme.h`, `ui/v2/loader.cpp`, `ui/v2/limits.h`
- Test: `sim/test_v2_loader.cpp` (extend); Modify: `sim/Makefile` (deps)

**Interfaces:**
- Consumes: `v2json::Reader`, stage-1 `load`/`Source`/`Theme`.
- Produces (namespace `v2theme`):
  - `enum BlockType : uint8_t { B_CLASSIC, B_TEXT, B_VALUE, B_PICTURE, B_BUTTON, B_GROUP };`
  - `struct Color { uint8_t kind; uint16_t v; };` (0 none, 1 role = `themepack` role index, 2 RGB565; same meaning as `uieng::ColorRef`)
  - `enum Align : uint8_t { AL_LEFT, AL_CENTER, AL_RIGHT }; enum VAlign : uint8_t { VA_TOP, VA_MIDDLE, VA_BOTTOM };`
  - `enum Show : uint8_t { SH_TEXT, SH_TITLE, SH_BATTERY, SH_SD, SH_POI, SH_REC }; enum Icon : uint8_t { IC_NONE, IC_MENU };`
  - `enum UnderWhen : uint8_t { UW_NEVER, UW_ALWAYS, UW_ON, UW_SELECTED }; enum Tone : uint8_t { T_NEUTRAL, T_GOOD, T_WARN, T_OFF, T_ON, T_ALERT, T_N };`
  - `struct Action { uint8_t kind; uint8_t arg; };` (kinds defined in Task 2; `kind 0` = none)
  - `struct Look { Color bg, ink; }; struct Frame9 { uint8_t art; uint8_t slice[4]; };` (`art 0xFF` = none)
  - `struct Block { BlockType type; Classic classic; Rect16 r; int16_t group; uint16_t str; uint8_t source, show, icon, font, scale, fit; Align align; VAlign valign; uint8_t art; Color bg, ink; Color tone[T_N]; int8_t ulY; Color ulInk; UnderWhen ulWhen; Look pressed, selected; Frame9 frame; Action tap, hold; };` `r` is absolute (group children resolved); `str` indexes `Theme::strings` (`0xFFFF` none); `font 0xFF` = built-in 5x7.
  - `Theme` gains `char strings[v2lim::MAX_STRINGS]; uint16_t nStrings; uint8_t menu, nArt, nFonts; char art[v2lim::MAX_ART_FILES][v2lim::MAX_FILE + 1]; char fonts[v2lim::MAX_FONT_FILES][v2lim::MAX_FILE + 1]; const char* str(uint16_t i) const; int classicBlock(int screen) const;` (`classicBlock`: the block index of the screen's classic, or -1).
  - `struct Source { ReadFn read; void* ctx; }` is unchanged in this task.
- Refusals added (exact): `screen "%s": block %d: bad colour "%s"`, `screen "%s": block %d: bad %s` (for align/valign/show/icon/scale/fit/when), `screen "%s": block %d: text too long`, `strings over 8192 bytes`, `screen "%s": block %d: too small`, `screen "%s": a classic block must be first`, `screen "%s": a classic block must fill the screen or the body`, `screen "%s": block %d overlaps the classic block`, `screen "%s": block %d: outside its group`, `screen "%s": group inside a group`, `unknown set "%s"`, `sets/%s.json: a set cannot hold a classic block or an include`, `too many sets`, `art "%s" not listed` / `font "%s" not listed`, `bad art file "%s"` / `bad font file "%s"`, `menu screen "%s" not listed`, `screen "%s": block %d: missing "%s"`, `screen "%s": block %d: unknown source "%s"`.

- [ ] **Step 1: Write the failing tests** (in-memory theme helpers as stage 1; each mutates one file):
  - `blocks_parse`: a screen with one block of each type loads; check `type`, absolute `r`, `str` text via `Theme::str`, `ink` role `bright` -> `{1, R_BRIGHT}`, `#ff0000` -> `{2, 0xF800}`, defaults `align==AL_CENTER`, `valign==VA_MIDDLE`, `font==0xFF`, `scale==1`.
  - `group_relative`: group `[100,100,200,60]` with child `[10,5,50,20]` -> child `r == {110,105,50,20}`, `group` = the group's index; a child `[190,5,20,20]` -> `block 1: outside its group`; a group in a group -> refused.
  - `classic_body_rect`: `[0,44,480,230]` loads; `[0,40,480,230]` -> `must fill the screen or the body`; classic second -> `must be first`; a text block at `[0,200,100,60]` on that screen -> `overlaps the classic block`; at `[0,274,96,46]` loads.
  - `sets_include`: manifest `sets:["bars"]`, `sets/bars.json` with 2 blocks, screen `[classic, {"include":"bars"}]` -> 3 blocks in that order; `{"include":"nope"}` -> `unknown set "nope"`; a set with a classic -> refused; every prefix of `sets/bars.json` refused (ASan clean); 49 blocks after include -> `screen "x": too many blocks`.
  - `strings_limit`: 300 text blocks of 31 chars across screens -> `strings over 8192 bytes`; a 32-char text -> `text too long`.
  - `sizes`: a 7x8 text block -> `too small`; picture rect checks wait for Task 6.
  - `assets_listed`: a `font:"big.fnt"` not in manifest `fonts` -> `font "big.fnt" not listed`; `art:["Big.ART"]` -> `bad art file "Big.ART"`.
  - `menu_key`: `menu:"hub"` not listed -> `menu screen "hub" not listed`; absent -> `menu` = the screen wrapping classic menu.
  - `stage1_themes_still_load`: the stage-1 all-classic theme (full-panel rects) still loads unchanged.
  - `theme_size`: `sizeof(v2theme::Theme) <= 65536` (print it).
- [ ] **Step 2: RED:** `make -C sim test_v2_loader && sim/test_v2_loader` fails to build (no `B_TEXT`, no `Color`).
- [ ] **Step 3: Implement** the model and parsing in `theme.h`/`loader.cpp`; limits per Decision 13 in `limits.h`. Order: manifest (now with `sets`, `menu`, `art`, `fonts`), set files in manifest order, screen files; whole-set classic rule last (unchanged). Role names come from `themepack::ROLE_KEYS` (link `ui/themepack.cpp` or copy the 20 names with a test that they equal `ROLE_KEYS`; pick the one that keeps the test binary small).
- [ ] **Step 4: GREEN:** `make -C sim test_v2_loader && sim/test_v2_loader`, `make -C sim test_v2_builtin && sim/test_v2_builtin`, then `make -C sim test` and the regress command.
- [ ] **Step 5: Commit** `feat(v2): text, value, picture, button and group blocks; shared sets`.

### Task 2: Actions and navigation checks

**Files:**
- Create: `ui/v2/nav.h` (action kinds, parsing, `kClassicEdges`, reachability)
- Modify: `ui/v2/loader.cpp` (parse `on_tap`/`on_hold`, run the checks after all screens are read)
- Test: `sim/test_v2_nav.cpp`; Modify: `sim/Makefile` (ASan rule, `TESTS`)

**Interfaces:**
- Consumes: Task 1 model; `uieng::*Hits` (`ui/layout_engine.h`) in the test only.
- Produces (namespace `v2nav`):
  - `enum ActionKind : uint8_t { ACT_NONE, ACT_GO, ACT_BACK, ACT_MENU, ACT_MARK_POI, ACT_REC_START, ACT_REC_STOP, ACT_REC_TOGGLE, ACT_BRIDGE_ON, ACT_BRIDGE_OFF, ACT_BRIDGE_TOGGLE, ACT_OPEN_GPS, ACT_OPEN_POWER, ACT_OPEN_BRIDGE };`
  - `bool parseAction(const char* s, const char* const* ids, int nIds, v2theme::Action& out, char* why, size_t cap);` (`ACT_GO` arg = screen index)
  - `extern const uint16_t kClassicEdges[v2theme::C_N];` bit `c` set = today's body of that screen can open classic `c`.
  - `int unreachable(const v2theme::Theme& t);` the first screen index not reachable from `start`, or -1.
  - `int target(const v2theme::Theme& t, int screen, const v2theme::Action& a);` the screen an action opens (`go`, `menu`), else -1.
- Refusals (exact): `screen "%s": block %d: unknown action "%s"`, `screen "%s": block %d: go to unknown screen "%s"`, `screen "%s": block %d: go:detail needs a row (stage 4)`, `screen "%s": block %d: taps need 44x44`, `screen "%s": a button needs on_tap`, `screen "%s": more than one on_hold`, `screen "%s": too many taps`, `screen "%s": a group with on_tap cannot hold taps`, `screen "%s" cannot be reached from "%s"`.

- [ ] **Step 1: Write the failing tests:**
  - `parse_actions`: every string of Decision 6 parses to its kind; `go:files` -> `{ACT_GO, index of files}`; `go:` / `go:nope` / `Go:scan` / `set:bridge=maybe` / `record` / `` -> refused with the reasons above.
  - `classic_edges_match_v1_hits`: build each classic screen's v1 hit list at 480x320 with a `HitCtx` that has rows, a fix and a match key; drop the chrome slots (`gps mesh power bridge nav-menu nav-scan nav-domain nav-codex mark-poi stop`); map `Nav`/`CodexFilter`/`OpenLocatedCodex`/`OpenMesh`/`OpenDeviceDetail`/`OpenThreatDetail` to their screens; the resulting bitmask equals `kClassicEdges[c]` for every `c`.
  - `reachable_builtin_shape`: the 11 classic screens with a header `menu` button on each -> `unreachable == -1`.
  - `unreachable_reported`: add block-only `about` with no `go:about` anywhere -> `screen "about" cannot be reached from "scan"`; add `go:about` on menu -> loads.
  - `tap_size`: a button `[0,0,43,44]` -> `taps need 44x44`; a value block with `on_tap` at 44x44 loads; a group with `on_tap` holding a child with `on_tap` -> `screen "x": a group with on_tap cannot hold taps`.
  - `taps_limit_classic`: 10 tap blocks beside a classic load; 11 -> `screen "x": too many taps`; 22 on a block-only screen load, 23 refused.
  - `one_hold`: two blocks with `on_hold` -> `more than one on_hold`.
  - `button_needs_tap`: a button without `on_tap` -> refused.
- [ ] **Step 2: RED:** `make -C sim test_v2_nav` fails (no `ui/v2/nav.h`).
- [ ] **Step 3: Implement** `ui/v2/nav.h` (header-only; the edge table as a `constexpr` array filled from the test's first RED run output, then frozen) and the loader calls. Reachability: BFS over `go`/`menu` targets and, for classic screens, `kClassicEdges`. Checks run after the whole set is loaded, so the reason names the first failing screen in manifest order.
- [ ] **Step 4: GREEN:** `make -C sim test_v2_nav && sim/test_v2_nav`; `sim/test_v2_loader`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): navigation actions with target, reachability and tap-size checks`.

### Task 3: Data sources and block drawing

**Files:**
- Create: `ui/v2/data.h` (sources), `ui/v2/draw.h`, `ui/v2/draw.cpp` (blocks, indicators, ring, clipping)
- Test: `sim/test_v2_draw.cpp`; Modify: `sim/Makefile` (rule; add `v2-nofloat-check` to `test:` prerequisites: `! grep -nE '\b(float|double)\b|<cmath>|math\.h' ../ui/v2/*.h ../ui/v2/*.cpp`)

**Interfaces:**
- Consumes: Task 1 model; `scanr::S`, `box`, `frame`, `txt`, `textW`, `lineH`, `fitScale`, `FontScope`, `resetText`, `nineInto`, `artInto`, `gpsState`, `recLabel`, `ChromeState` (`ui/scan_render.h`); `pal::header`, `pal::diamondBadge`; `ui::poiLabel`.
- Produces:
  - `ui/v2/data.h`, namespace `v2data` (Task 1 created `enum Src : uint8_t { S_GPS_FIX, S_MESH_NODES, S_BRIDGE, S_BATTERY, S_SD, S_REC, S_POI, S_TITLE, S_N }` and `bool srcFrom(const char* name, Src& out)` over the names of Decision 7): `void read(Src s, const scanr::ChromeState& c, char* text, size_t cap, v2theme::Tone& tone);` and `template <class Scene> scanr::ChromeState chromeOf(const Scene& sc);` (the exact field list every `*_render.h` passes to `drawChrome`).
  - `ui/v2/draw.h`, namespace `v2draw`: `struct BlockState { uint32_t sig; char text[32]; uint8_t tone; bool pressed, selected, on; uint8_t frame; };` `struct Assets { const artpack::Art* art[v2lim::MAX_ART_FILES]; const fontpack::Font* font[v2lim::MAX_FONT_FILES]; };` `scanr::S clipTo(const scanr::S& s, const v2theme::Rect16& r);` (same buffer, narrowed rows and columns, stride kept; empty when disjoint) `void drawBlock(scanr::S& s, const v2theme::Theme& t, int block, const BlockState& st, const scanr::ChromeState& c, const Assets& a);` `struct Ring { bool on; int16_t x, y; uint8_t step; };` (`step` 0..16) `v2theme::Rect16 ringRect(int x, int y);` `void drawRing(scanr::S& s, const Ring& r);` `int turn(int dx, int dy);` (0..1023 clockwise from 12 o'clock, integer octant approximation, monotonic).
  - Indicators draw the v1.4 piece at constant offsets from the block's rect: `SH_TITLE` = the wordmark rules (two-line split for `CVLT OF / BAPH0MAU5` and `COSMIC / MUFFIN|MVFFIN`, fit scale 2, `...` clip, diamond badge); `SH_BATTERY` = the battery glyph at `x+10` with the `%` line at `y+27` (from `bx = pw.x + (bc.sd.x + iconGap + 14 + iconGap - bc.statusCells[2].x)` with `iconGap = 22` at 480 wide); `SH_SD` = the card glyph at `x+22, y+13`; `SH_POI` and `SH_REC` = the footer readouts offset from the rect's bottom (`mb-36/-30/-16`, `rb-30/-8/-12`). Offsets are named constants with a comment pointing at the `drawChrome` line they copy.

- [ ] **Step 1: Write the failing tests:**
  - `sources_text_and_tone`: table-driven over `ChromeState`s: gps mode 3 fresh -> `"3D"`/`T_GOOD`; stale -> `"STALE"`/`T_WARN`; none -> `"ACQ"`/`T_OFF`; batt 15 cell -> `"15%"`/`T_WARN`; charging 50 -> `T_GOOD`; no cell -> `T_OFF`; rec `On` -> `T_ALERT`, `Saving` -> `T_WARN`, `Off` -> `"REC"`/`T_OFF`; poi `Ready` -> `""`; bridge on -> `"ON"`/`T_ON`; title on `TH_UMBRAVOX` -> `pal::header(0)`.
  - `text_align`: a 5x7 text `"AB"` scale 1 in `[10,0,60,16]`: left ink starts at x 10, center at `10 + (60 - textW)/2`, right ends at 69; middle valign top row at `(16 - lineH(1))/2`.
  - `text_clipped_to_rect`: a 31-char template in a `[100,8,30,8]` block over a strip pre-filled with a sentinel: no pixel outside `[100,8,30,8]` changes, for strip windows `lo/hi` cutting the block and for a pack font (`sim/fontfix.h`).
  - `underline_when`: `UW_SELECTED` draws the 2 px label-wide line only when `st.selected`; `UW_ON` only when `st.on`.
  - `button_looks`: normal/pressed/selected fill and ink come from `bg/ink`, `pressed`, `selected` respectively; `IC_MENU` draws three 16x2 bars at `x+14, y+8/13/18`.
  - `picture_frames`: a 2-frame art from `sim/artfix.h` drawn with `st.frame` 0 and 1 gives the two frames' pixels at the rect.
  - `ring_steps`: `drawRing` step 0 draws only the track; inked arc pixel count rises strictly with step; step 16 inks the full circle; nothing outside `ringRect`; `ringRect(2,2)` and `ringRect(478,318)` lie inside the panel; `turn(0,-10)==0`, `turn(10,0)==256`, `turn(0,10)==512`, `turn(-10,0)==768`.
- [ ] **Step 2: RED:** `make -C sim test_v2_draw` fails to build.
- [ ] **Step 3: Implement** `data.h`, `draw.h/.cpp`. `drawBlock` applies `FontScope` for pack fonts and always draws through `clipTo(s, block rect)`.
- [ ] **Step 4: GREEN:** `make -C sim test_v2_draw && sim/test_v2_draw`; `make -C sim v2-nofloat-check`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): data sources and block drawing (text, value, picture, button, group, ring)`.

### Task 4: Compose over a classic; the built-in header and footer as blocks

**Files:**
- Create: `ui/v2/compose.h`, `ui/v2/builtin/sets/bars.json`
- Modify: `ui/v2/builtin/theme.json` (`sets:["bars"]`), `ui/v2/builtin/screens/*.json` (classic rect `[0,44,480,230]` then `{"include":"bars"}`), regenerate `ui/v2/builtin_theme.inc`, `sim/test_v2_builtin.cpp` (size bound 4096 -> 16384)
- Test: `sim/test_v2_pixels.cpp`; Modify: `sim/Makefile` (rule with the deps of `test_engine_pixels`, `TESTS`)

**Interfaces:**
- Consumes: Tasks 1-3; the 11 `*_render.h` `composeStrip`s and `sim/*_fixture.h`; `GOLDEN` from `sim/engine_pixels.inc`.
- Produces (namespace `v2draw`, `ui/v2/compose.h`): `void over(scanr::S& s, const v2theme::Theme& t, int screen, const BlockState* st, const scanr::ChromeState& c, const Assets& a, const Ring& ring, bool v1Chrome);` per Decisions 2-3 (fill rows of the strip outside the classic rect with the screen's `bg`, or all rows when the screen has no classic; then blocks `first..first+n` except the classic, each only if its rect meets the strip; `scanr::resetText()` first; ring last). `bool v1ChromeFor(bool alertShown, bool v1Layout);`
- `bars.json` content (rects at 480x320; pieces from `uieng::builtinChrome(480,320)`): `group [0,0,480,44] bg panel`; `group [0,43,480,1] bg edge`; `group [0,276,480,44] bg panel`; `group [0,274,480,1] bg edge`; `button [0,0,44,44] icon menu label "MENU" ink text, selected ink bright, underline y 39 witchHi when selected, on_tap "menu"`; `value [44,0,164,44] source theme.title show title`; GPS `group [208,0,56,44] on_tap "open:gps"` holding `text "GPS" ink dim` and `value gps.fix`; NODES `group [264,0,48,44] on_tap "go:mesh"` (`text "NODES"` dim, `value mesh.nodes` ink text); BRIDGE `group [312,0,64,44] on_tap "set:bridge=toggle" on_hold "open:bridge"` (`value bridge.state template "BRIDGE"` with underline y 37 witchHi when on, `value bridge.state`; tones on bright, off dim); `value [376,0,48,44] sd.state show sd`; `value [424,0,56,44] power.battery show battery on_tap "open:power"`; tabs `button [0|96|192,276,96,44] label SCAN|DOMAIN|CODEX fit 2 on_tap go:scan|go:domain|go:codex`, selected bright with underline y 36 witchHi; `value [288,276,96,44] poi.state show poi on_tap "mark_poi"`; `value [384,276,96,44] rec.state show rec on_tap "record.toggle"`. Text rows (y offsets 10 and 26 inside status cells) are child rects sized to land on `drawChrome`'s pixels; where v1 centres with `cx - textW/2`, the JSON rect is widened by 1 px so `(w - textW)/2` lands on the same pixel. The pixel test decides every number.

- [ ] **Step 1: Write the failing tests** (`sim/test_v2_pixels.cpp`; full 480x320 frames composed in 16-row strips: classic `composeStrip` with the fixture scene, then `over` with `chromeOf(scene)` and the built-in theme's screen for that classic):
  - `builtin_matches_v14`: for every `t < pal::TH_COUNT` and all 11 screens the FNV-1a hash equals the `GOLDEN` entry with `W == 480` (110 images); on failure print theme, screen and the first differing pixel against the v1 frame.
  - `chrome_states_match_v1`: on Scan and Menu, for `TH_UMBRAVOX`, `TH_BAPH0MAU5`, `TH_COSMICMUFFIN` and a badge theme, sweep gps {acq, stale, 2D, 3D}, battery {no PMU, no cell, 15, 50 charging, 100}, rec (every `scanr::Rec`), poi (every `ui::PoiStatus`), sd (every `ui::StorageState`), bridge {off, on}, nodes {0, 12, 99999}, one field at a time: v2 frame == v1 frame (memcmp).
  - `alert_frame_is_v1`: Scan fixture with an alert at levels LOW and HIGH: with `v1Chrome = v1ChromeFor(true, false)` the v2 frame equals the v1 frame; with a moved-header test theme likewise.
  - `v1_layout_falls_back`: with a layout built the way `sim/test_engine_pixels.cpp` `buildLayout` builds one and installed in `uieng::activeLayout()`, `v1ChromeFor(false, true)` and the v2 frame equals the v1 frame.
  - `other_theme_hides_v1_chrome`: a theme whose screens are `[classic body]` only: rows 0..43 and 274..319 are all `pal::VOID` for every screen.
- [ ] **Step 2: RED:** `make -C sim test_v2_pixels` fails (no `compose.h`, no `bars.json`).
- [ ] **Step 3: Implement** `compose.h` and write `bars.json` and the 11 screen files; `python3 tools/embed_v2_builtin.py` (it already walks `ui/v2/builtin/**.json`; check `sets/` is picked up). Tune rect numbers until `builtin_matches_v14` passes. If a screen's body draws ink into rows 0..43 or 274..319 (so `over` erases it), do not change v1: record the screen, rows and pixel count under "Listed differences" in `docs/v2/format.md`, mark that image as an expected difference in the test with the exact count, and flag it in the task report for the owner.
- [ ] **Step 4: GREEN:** `make -C sim test_v2_pixels && sim/test_v2_pixels`; `sim/test_v2_builtin`; `make -C sim v2-builtin-check`; `make -C sim test_engine_pixels && sim/test_engine_pixels` (unchanged); `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): built-in header and footer rebuilt from blocks, pixel-identical to v1.4`.

### Task 5: Runner: present step, hits, actions, history, ring

**Files:**
- Modify: `ui/v2/runner.h` (grows; split to `ui/v2/runner.cpp` if over ~250 lines), `ui/v2/escape.h` (expose progress)
- Test: `sim/test_v2_runner.cpp` (extend)

**Interfaces:**
- Consumes: Tasks 1-4; `scanpres::StripScheduler` (`ui/scan_present.h`); `uieng::Hit/HitList/Action/ScreenId`; `uinav::Screen`.
- Produces:
  - `v2esc::Detector::progress(uint32_t now, int& x, int& y, uint32_t& heldMs) const` -> true while armed and down.
  - `v2run::Runner` keeps stage 1's `begin/theme/onBuiltin/screen/classic/escape` and adds:
    - `bool blockOnly() const;` (current screen has no classic) `int menuScreen() const;`
    - `void go(int screen);` (pushes history, resets block states, `sched.invalidateAll()`) `bool follow(uinav::Screen s);` (now edge-triggered by the caller; returns true when the screen changed) `bool takeChanged();` (true once after any screen change, for the device to call `enter`)
    - `void present(const scanr::ChromeState& c, uint32_t now, bool down, int x, int y, bool v1Chrome, const v2esc::Detector& esc);` formats values, computes `sig` per block (FNV-1a of text, tone, pressed, selected, on, frame), invalidates the rows of every changed block's rect, and of the old and new ring rects when the ring step or position changes; a `v1Chrome` flip invalidates all.
    - `bool pending() const; scanpres::StripScheduler::Slice nextSlice(int budget);`
    - `void over(scanr::S& s, const scanr::ChromeState& c, bool v1Chrome) const;` (calls `v2draw::over` with its states, assets and ring)
    - `void hits(uieng::HitList& h, bool v1Chrome) const;` (Decision 8; never exceeds `sizeof h.items / sizeof h.items[0]`)
    - `bool tap(int block, const scanr::ChromeState& c, uieng::Hit& out);` and `bool hold(const scanr::ChromeState& c, bool v1Chrome, uieng::Hit& out);` translate per Decision 6 and move the runner's own screen for `go/menu/back`; false = nothing for v1 to do.
    - `v2theme::Rect16 holdRect(bool v1Chrome) const;` (the screen's `on_hold` block, or `uieng::chrome(480,320).bridge` in fallback, or empty)
  - Translation table (`out` fields): `go`/`menu` to a classic `c` -> `{slot "v2-go", Nav, ScreenId of c}` (Files = 10); to a block-only screen -> false; `back` on classic Detail -> `Back`; `mark_poi` -> `MarkPoi`; `record.*` -> `ToggleLogging` (or false per Decision 6); `set:bridge=*` -> `{SettingStep, 9}` (or false); `open:gps` -> `OpenGps`; `open:power` -> `PowerDetail`; `open:bridge` -> `{slot "bridge-hold", Nav, Attune}`.
  - The runner is allocated in PSRAM on the device; it holds no pointer into a strip buffer between calls.

- [ ] **Step 1: Write the failing tests** (a small harness composes full frames with Task 4's classic+`over` path, and an "incremental" frame that recomposes only the rows `nextSlice` returns):
  - `present_marks_changed_rows`: on built-in Scan, change only `batt` -> pending rows cover exactly the strips of the battery block's rect (0..47); no change -> not pending.
  - `incremental_equals_full`: 40 steps of random (seeded) chrome changes, presses on buttons, a still hold reaching step 8 then lifted, a hold that fires: after each step the incremental frame equals a full recompose (memcmp).
  - `selected_follows_screen`: on menu the MENU button state is `selected`; after `go(scan)` the SCAN tab is and MENU is not.
  - `pressed_flash`: `down` inside the CODEX tab -> its state `pressed`; lift -> not.
  - `hits_filter`: on built-in Codex the v1 list from `codexHits` keeps only items inside `[0,44,480,230]`, then the 10 bar taps follow, topmost first; in fallback the list is unchanged.
  - `hits_never_overflow`: a v1 list already at 22 items and a block-only screen with 22 taps: `count` never exceeds 22 (ASan).
  - `tap_translation`: each row of the translation table, including `record.start` while `Rec::On` -> false, any `record.*` while `Rec::Saving` -> false, `set:bridge=on` while on -> false, `menu` -> Nav 3.
  - `history_back`: scan -> menu -> about(block-only) -> back -> menu -> back -> scan -> back -> scan (empty history = start); 9 pushes keep the last 8.
  - `go_block_only_and_back`: from Scan `tap(go:about)` returns false and `takeChanged()` is true with `blockOnly()`; `tap(go:scan)` gives Nav 0 and `takeChanged()` is true again (the device must re-enter Scan even though the v1 screen did not change).
  - `alert_hits_pass_through`: fallback on Scan with the alert HIGH list (one full-screen `alert` hit) -> unchanged, and `holdRect(true)` is the v1 bridge chip.
  - `ring_from_1000`: hold still at (240,160): no ring rows pending before 1000 ms; at 1000 the ring rect rows; step changes every 125 ms; lift at 2000 -> ring rows pending once more and the next full frame has no ring pixels.
  - stage-1 runner tests stay green (`follow`, `escape` to the built-in menu).
- [ ] **Step 2: RED:** `make -C sim test_v2_runner` fails to build.
- [ ] **Step 3: Implement.** Block states for the current screen only (`v2lim::MAX_BLOCKS_PER_SCREEN` entries).
- [ ] **Step 4: GREEN:** `make -C sim test_v2_runner && sim/test_v2_runner`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): runner present step, hits, actions, history and escape ring`.

### Task 6: Theme pictures and fonts

**Files:**
- Create: `ui/v2/assets.h`, `ui/v2/assets.cpp`
- Modify: `ui/v2/theme.h` (`Source` gains `long (*size)(void* ctx, const char* path)`, nullptr for the built-in), `ui/v2/builtin.cpp`
- Test: `sim/test_v2_assets.cpp`; Modify: `sim/Makefile` (ASan rule, `TESTS`)

**Interfaces:**
- Consumes: Task 1 (`Theme::art/fonts` names, `Block::art/font/frame.art`), Task 3 `v2draw::Assets`; `artpack::parse`, `fontpack::parse`.
- Produces (namespace `v2assets`): `using AllocFn = void* (*)(size_t); using FreeFn = void (*)(void*);` `struct Loaded { v2draw::Assets view; artpack::Art art[v2lim::MAX_ART_FILES]; fontpack::Font font[v2lim::MAX_FONT_FILES]; void* bytes[v2lim::MAX_ART_FILES + v2lim::MAX_FONT_FILES]; };` `bool load(const v2theme::Source& src, const v2theme::Theme& t, Loaded& out, AllocFn alloc, FreeFn free, char* why, size_t cap);` `void release(Loaded& l, FreeFn free);` Picture checks run here: a picture block's rect equals its art's `w x h`, animated area per screen <= 25600.
- Refusals (exact): `art/%s missing`, `art/%s over %u bytes`, `art/%s: <artpack reason>`, `fonts/%s: <fontpack reason>`, `art over 393216 bytes`, `screen "%s": block %d: picture must be %dx%d`, `screen "%s": animated pictures over 25600 px`, `no memory for art/%s`.

- [ ] **Step 1: Write the failing tests:** `picture_loads` (a 2-frame art from `sim/artfix.h` loads and `view.art[0]->frames == 2`); `font_loads` (`sim/fontfix.h`); `art_missing`; `art_size_checked_before_read` (the fake `size` returns 196609 -> refused, `read` never called); `art_total` (three 150000-byte arts -> `art over 393216 bytes`); `picture_wrong_size`; `anim_area` (two animated 160x100 pictures on one screen -> refused); `alloc_fails` (alloc returns nullptr on the second call -> refused, everything freed: an allocation counter returns to zero); `every_prefix_refused` for the art bytes; `builtin_has_no_assets` (built-in `load` with `size == nullptr` succeeds with nothing allocated).
- [ ] **Step 2: RED:** `make -C sim test_v2_assets` fails to build.
- [ ] **Step 3: Implement.** Measure with `size`, allocate exactly, then `read`; parse in place (the bytes outlive the parsed views until `release`).
- [ ] **Step 4: GREEN:** `make -C sim test_v2_assets && sim/test_v2_assets`; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `feat(v2): theme pictures and fonts loaded once into PSRAM`.

### Task 7: Example theme, format doc, PNG preview

**Files:**
- Create: `docs/v2/examples/blocks-demo/theme.json`, `.../sets/bars.json`, `.../screens/*.json` (the 11 classics plus block-only `about`), `sim/v2_png.cpp`
- Modify: `docs/v2/format.md` (stage 2), `sim/Makefile` (`v2_png` target, not in `TESTS`; `test_v2_example` in `TESTS`)
- Test: `sim/test_v2_example.cpp`

**Interfaces:**
- Consumes: everything above; `sim/png_writer.h`; the fixtures.
- Produces: `sim/v2_png <themeDir> <screenId> <out.png> [--theme N]` renders one screen of a theme folder through the loader and `over` with fixture data (owner previews; output goes to `private/renders/`).
- The demo: name `BLOCKS DEMO`; header in a single 44 px bar with GPS moved to the right end and the title on the left; footer with SCAN, DOMAIN, CODEX, MENU and REC buttons (no POI); `menu` screen = the classic menu; `about` screen (block-only, `bg` `panel`): a title text, two value blocks (`gps.fix`, `rec.state`), buttons `go:scan` and `back`; MENU screen gets an extra `button` `go:about` in the footer.

- [ ] **Step 1: Write the failing test** `test_v2_example`: the demo folder loads through a directory `Source` (host `fopen`, size-checked); `screenFor(C_SCAN) >= 0`; `about` is block-only and reachable; rendering every screen with `over` leaves no v1 chrome pixel (rows 0..43 differ from the v1 frame somewhere on every classic screen) and nothing outside the panel.
- [ ] **Step 2: RED:** `make -C sim test_v2_example` fails (no demo folder).
- [ ] **Step 3: Write the demo files, `v2_png.cpp`, and update `docs/v2/format.md`** to stage 2 (block types and keys of Decision 4, sets, actions, sources, taps, assets, limits, the classic rule, listed differences if Task 4 found any). Keep it under 170 lines.
- [ ] **Step 4: GREEN:** `make -C sim test_v2_example && sim/test_v2_example`; `make -C sim v2_png && sim/v2_png docs/v2/examples/blocks-demo about "$(mktemp -d)/about.png"` writes a PNG; `make -C sim test`; regress.
- [ ] **Step 5: Commit** `docs(v2): stage-2 format, example theme with a block-only screen, PNG preview`.

### Task 8: Device: hooks, `ws-c5-35-v2` build, hardware gate

**Files:**
- Modify: `device/engine_adapter.h/.cpp` (under `#if defined(UMBRAVOX_V2)` only), `device/v2dev.h/.cpp`

**Interfaces:**
- Consumes: Tasks 1-7; `touch::setHoldTarget`, `touch::observed`, `touch::touchDowns`, `sdlog::sizeOf/readFile`.
- Produces (`device/engine_adapter.h`, `UMBRAVOX_V2` only):
  ```cpp
  struct V2Hooks {
      void (*snapshot)(const scanr::ChromeState& c, bool v1Chrome);   // after every snapshot(); chromeOf(the current scene)
      void (*over)(scanr::S& s, bool v1Chrome);                        // after the classic's composeStrip, before staging
      bool (*blockOnly)();                                             // service() skips the v1 engine and composes v2 rows alone
      bool (*pending)();
      scanpres::StripScheduler::Slice (*nextSlice)(int budget);        // the runner's dirty rows
      void (*hits)(uieng::HitList& h, bool v1Chrome);                  // after scanpres::recordingHits
      bool (*tap)(int block, uieng::Hit& out);                         // a committed "v2" hit; false: no v1 hit
      bool (*hold)(bool v1Chrome, uieng::Hit& out);                    // replaces the fixed bridge-hold hit
  };
  void setV2(const V2Hooks* h);   // nullptr: today's behaviour
  ```
- Call sites: `renderSliceT` and `ScanStage::full/window/region` call `over` on the composed strip before staging; `service()` composes the runner's slice (per strip: the current classic's `composeStrip` unless `blockOnly()`, then `over`) when the v1 engine has nothing pending, and counts both in `done`; `snapshot()` computes `v1Chrome = (cur_ == Scan && alertShown(s)) || uieng::activeLayout() != nullptr` and calls `themeChanged()` when it flips; `dispatchTouch` calls `hits`, and on a committed hit with slot `"v2"` calls `tap` before the router (no v1 hit: skip the router); `holdToBridge_` asks `hold`.
- `v2dev`: `boot()` allocates the runner and the asset set in PSRAM and loads assets for an SD theme (a failure refuses the theme as in stage 1); `tick()` follows `nav.screen` only when it changed since the last tick, calls `takeChanged()` and returns true for it, updates `touch::setHoldTarget` on every screen change and fallback flip, and passes `touch::observed()` to `present` through the `snapshot` hook.

- [ ] **Step 1: Baseline:** record `ws-c5-35-v2` flash size and `.dram0.bss` at the branch base (stage 1: 4025934, 94776).
- [ ] **Step 2: Hooks and wiring.** `~/.platformio/penv/bin/pio run -e ws-c5-35-v2` succeeds; `.dram0.bss` within 64 bytes of the baseline; app under the 0x600000 slot; record both and the flash growth.
- [ ] **Step 3: All firmware builds:** `~/.platformio/penv/bin/pio run -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator -e ws-c5-35-engine -e ws-c5-35-v2` all SUCCESS (`ws-c5-35-engine` unchanged in size: the hooks compile out).
- [ ] **Step 4: Host suite and renders:** `make -C sim test` exit 0; the regress command "unchanged".
- [ ] **Step 5: Commit** `feat(v2): ws-c5-35-v2 draws blocks over classic screens and runs block actions`.
- [ ] **Step 6: Hardware (OWNER-RUN: no board attached tonight; do not claim it).** Flash `ws-c5-35-v2` with `esptool --no-stub` (`docs/lessons.md` #15); `~/.platformio/penv/bin/python tools/bootprobe.py`: 12 clean resets, median scan draw within 1 ms of `ws-c5-35-engine` and below 14 ms, boot heap above 55 KB. By hand: (a) no card: looks exactly like `ws-c5-35-engine` on all 11 screens; every header and footer tap does what it does there (MENU, GPS, NODES, bridge tap and 600 ms hold, battery, SCAN/DOMAIN/CODEX, POI, REC/STOP); (b) `tools/sdput.py PORT put` the demo as `/themes/blocks-demo/` with `/themes/v2.txt` = `blocks-demo`: the moved header shows on every screen and no v1 chrome peeks through; (c) MENU -> ABOUT -> SCAN and ABOUT -> BACK repaint fully; (d) raise an alert (`AlertTest` from ASPECT) on the demo's Scan: the v1.4 alert shows whole and a tap dismisses it; (e) hold a still finger 3 s on SCAN, on a button and on ABOUT: the ring fills from 1 s, MENU of the built-in opens at 3 s, lifting at 2 s erases the ring; (f) FRAMELOG on Scan for 60 s with the demo: median frame within 1 ms of (a). Record pass/fail per item and the numbers.
- [ ] **Step 7:** commit any fixes from step 6 (owner session), then report numbers and items.

---

## Deferred (with their stage)

- Scan's own blocks (radar, spectrum, channel, badge, count tiles) and Scan converted: 3. Lists, row templates, `open(row)`, `filter`, `selected.*`, `go:detail`: 4. Settings controls, generic `set(...)`, the refusal reason on the theme screen and the format-2 theme switcher: 5. Alert screens, `dismiss_alert`, the alert-words block, ending the alert fallback: 6. v2 designer mode and the v2 meter per screen (the spec's per-screen budget): 7. v1 (format-1) layout packs mapped onto 2.0 (until then: fallback, Decision 3): 5 or 8. Measured limits replace the provisional ones once Scan's blocks exist (3).

## Self-review notes

- Spec stage 2 coverage: text, value, picture/clip, button, group (Tasks 1, 3, 6); header and footer rebuilt from them, pixel-identical (Task 4); navigation actions with real targets, reachability and 44 px taps (Tasks 2, 5); per-block present step and strip composition in the runner (Tasks 4, 5, 8); escape ring (Tasks 3, 5); data sources as a fixed named list (Task 3); shared chrome sets (Task 1); overlap and z-order = file order (Tasks 1, 4); sizes per block type (Tasks 1, 6); hold stays a block option (Decision 8); stage-1 deferred items (reachability and action checks, ring) closed.
- Anti-goals: stranding (escape unchanged, reachability check); hidden alerts (Decision 3, Task 4 `alert_frame_is_v1`); slow drawing (no per-strip formatting, integer only, hardware item f); the built-in visibly changing (Task 4 against `engine_pixels.inc`, listed differences only).
- Types: `v2theme::Block/Action/Color/Tone`, `v2nav::ActionKind`, `v2data::Src/read/chromeOf`, `v2draw::BlockState/Assets/Ring/over`, `v2assets::Loaded`, `engineadapter::V2Hooks` are each defined once and used under the same names.
