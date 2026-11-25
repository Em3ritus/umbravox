# UMBRAVOX 2.0 Stage 6c (retire the classic block) Implementation Plan

> **DRAFT: waiting on owner approval of the spec.** The spec below is itself a draft. Do not start Task 1 until the owner
> approves it; Task 7 also waits on the owner's answer to the spec's open question 1.

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A format-2 theme with a `classic` block is refused with one clear line, the code that only existed for the
classic block is gone (compose band, nav classic edges, body-hit tap cap, hit filtering, `blockOnly`), and the dead
halves of v1 Attune (knob rows) and Aspect (dial preview) are deleted, with no pixel change on any live screen.

**Architecture:** Deletion in a safe order. A pure rename first; then every test fixture moves to a shared classic-free
minimal theme while classic still loads, so the new fixtures are proven green before anything is deleted; then the
loader refuses classic (the behaviour change, RED first); then the now-unreachable code goes, layer by layer
(theme/nav/compose/runner, then the device hooks); docs; the dead v1 halves (gated); hardware last.

**Tech Stack:** C++17 (host g++ with ASan/UBSan; ESP32-C5 via PlatformIO/pioarduino), Node (designer wasm tests).

**Spec:** `docs/superpowers/specs/2026-11-25-v2-stage6c-retire-classic-design.md` (binding: Goals, Non-goals, Anti-goals,
Constraints, "The design", "Order of work", Testing; **DRAFT, not yet approved**). Facts with file:line:
`private/agent/notes/stage6c-survey.md` (§1 site table, §4 test table, §5 dead halves) and
`private/agent/notes/stage6c-builder-check.md` (local). Owner calls: Engram `umbravox/decision/v2-stage6-owner-calls`.
Previous stage: `docs/superpowers/plans/2026-11-24-v2-stage6b-attune-aspect.md`. Line numbers below were re-checked on
main @ 177649b (code identical to the survey's 33adfb5).

## Global Constraints

- Worktree: `git worktree add .worktrees/v2-stage6c -b v2-stage6c`, cut from `main` at the commit that adds this plan.
  Then, from the worktree root, `cp -r ../../private/baseline private/` (regress needs a real copy; `private/` is
  gitignored). Remove the worktree when merged. Never push, merge or comment on GitHub.
- Commits: author `Em3ritus <152051018+Em3ritus@users.noreply.github.com>`; the message ends with exactly one trailer,
  `Co-Authored-By: Claude <noreply@anthropic.com>` (no model name, no session line). No bare `git stash`.
- **Pixel identity:** `make -C sim regress` unchanged in every task. `test_v2_pixels` (`*_matches_v1`, `alert_frame_is_v1`,
  `v1_layout_falls_back`), the Aspect 128-hash gold table (`sim/test_aspect_render.cpp:86-98`) and `sim/engine_pixels.inc`
  stay as they are, except the one deliberate re-capture of engine_pixels screens 7 and 8 in Task 7. Never fix a pixel test
  by editing its golden.
- **Enum order:** the `C_*` constants keep their names and order (`ui/v2/runner.h:44-50` static_assert against
  `uinav::Screen`, the moveTo Nav payload, the Files special case).
- **The rename is its own commit** (Task 1) and changes no behaviour; no later task mixes renames into logic diffs.
- **v1 code:** no file under `ui/` outside `ui/v2/` changes before Task 7, except `ui/v2`-adjacent comments named in a task.
  `ui/screen_*.cpp`, `ui/layout_engine.h` (`uieng::attune/aspect`, `attuneHits/aspectHits`, `kAttuneKnobs`) and
  `ui/settings_controls.h` do not change at all (the v1 Attune `text()` speed fix is **not** in this stage).
- **Integer maths in `ui/v2/`** (`make -C sim v2-nofloat-check`, part of `make -C sim test`).
- **Taps:** `MAX_TAPS` (22) on every screen (per view on Attune and Aspect, as today).
- **Builds** (every task that touches `ui/` or `device/`, unless the task says fewer): `~/.platformio/penv/bin/pio run
  -e ws-c5-35-v2 -e ws-c5-35-engine -e ws-c5-28-engine -e nm-cyd-c5 -e nm-cyd-c5-engine -e nm-c5-node -e nm-c5-coordinator`.
  Never edit `platformio.ini`; profiling flags only through `PLATFORMIO_BUILD_FLAGS`.
- **Hardware (Task 8 only):** the Waveshare on `/dev/ttyACM0`, flashed with esptool `--no-stub` at 460800, never
  `pio -t upload`. Only `ws-c5-35-v2` is flashed and bootprobed. **Never change the SD card** (no `tools/sdput.py put/del`).
- Passive only. Tests first with RED shown for logic changes; never claim a hardware check that was not run. Run tests
  as `make -C sim X && ./sim/X` from the worktree root, and show `git diff --stat` before saying a file changed.

## Decisions this plan makes (owner: overrule here; least certain first). None changes a live pixel.

1. **The min fixture gives Detail two edges, not one** (spec: "codex holding one list"). `test_v2_list_draw.cpp:144` and
   `:485` load a Codex list with no `open` through `v2lfix::load`; with Codex as Detail's only edge those themes would be
   refused `unreachable`. So `domain` also holds one `domain.rows` list with `"on_tap": "open"`. No fixture user
   overrides both Codex and Domain (checked: `v2lfix::load` overrides codex+echoes; `loadEngines` callers override one of
   files, omens, mesh, domain, detail, attune, aspect).
2. **The kTypes/kAllowed "classic" rows go in Task 4 with `B_CLASSIC`, not in Task 3.** `kTypes` is in BlockType order
   (`ui/v2/loader.cpp:122`, `b.type = (BlockType)t` at :673); deleting the row while `B_CLASSIC` is still first in the enum
   would shift every type. Task 3 refuses `"classic"` before `pick()`, so the row is unreachable from Task 3 on.
3. **Classic-subject tests are deleted in Task 3**, the task that makes their fixtures fail to load (spec step 4 lists
   them). Task 4 only rewrites asserts and helpers that read the symbols it deletes (`classicBlock`, `B_CLASSIC`,
   `Block::classic`, `kClassicEdges`, `kBodyHits`).
4. **`Runner::blockOnly()` lives until Task 5.** Task 4 leaves it as `return true;` (comment: "removed with its device hook,
   Task 5"), so every commit still builds `ws-c5-35-v2`; Task 5 deletes it with `hookBlockOnly` and `V2Hooks::blockOnly`.
5. **`hits()`, nav and `over()` tests are pins, not RED.** On every theme that loads after Task 3 their behaviour is already
   the post-6c behaviour (builder check: `cb < 0` gives `n = 0`; `over()` without a classic equals `compose()`). They are
   written first and shown GREEN on the pre-deletion code, then stay GREEN. The RED rule applies to Task 3 (and the
   example's echoes check).
6. **Messages:** `engine screen "%s" twice` and `engine screen "%s" missing` (`%s` from `kKinds`), replacing
   `%s is wrapped twice` / `classic screen "%s" used twice` and `classic screen "%s" missing`.
7. **Dead-half scene flags:** both `AttuneScene::controls` and `AspectScene::controls` are deleted (the spec names only
   Attune's); `AttuneStore::controls(d)` and `AspectStore::controls(v, set)` stay as setters of `control` (and the settings
   values) without the flag. `uiproj::attune(st, s, c)` loses `page, rowsPerPage`. `uiproj::attuneKnob` and
   `attuneActiveChannels` are deleted with the two-line check at `sim/test_ble_bridge.cpp:202-204` (it pins the dead knob
   row's wording; the live BRIDGE card is pinned by `test_settings_controls`).
8. **Fixture signatures in Task 7:** `atnfix::demo(uint8_t theme, uint32_t now = 5000)` (W, H, page dropped so every old
   call fails to compile and gets looked at); `aspfix::demo(uint8_t theme, bool alertLive = true, uint32_t now = 5000)`.
9. **The designer ASPECT preview** (`ui/preview_ws.h:106`) calls `st.controls(displayctl::State{}, s.set)` after
   `uiproj::aspect`, so the preview shows the cards view with the settings' brightness and idle values. Only if the owner
   says yes to open question 1.

## Names (Interfaces shared by all tasks)

- Rename (Task 1): `v2theme::Classic` -> `v2theme::ScreenKind`; `classicName/classicFrom` -> `kindName/kindFrom`
  (`ui/v2/theme.h:28-29`, `ui/v2/loader.cpp:921-923`); loader `kClassic` -> `kKinds` (`loader.cpp:24`); runner `classic()`
  -> `v1Screen()` (`runner.h:95`), `lastClassic_` -> `lastV1_` (`runner.h:672`); `test_v2_loader` `classic_names` ->
  `kind_names`. Scope: `v2theme` and its users only (`ui/signatures.cpp:233` "Classic Bluetooth" is unrelated).
- `sim/v2_min_fixture.h`, namespace `v2min` (Task 2):
  - `using Files = std::map<std::string, std::string>;` `inline long readMem(void*, const char*, char*, size_t);`
  - `inline const char* const kIds[11]` in `C_*` order; `inline std::string ids()` (`"scan","domain",...,"files"`).
  - `inline std::string scanGo()`: nine buttons, comma-joined, no brackets, button k at `[8 + 52*k, 52, 44, 44]`, label `"B"`,
    `on_tap` `go:` domain, codex, menu, mesh, omens, echoes, attune, aspect, files (k = 0..8).
  - `inline std::string codexOpen()`: `codex.filtered` list `[8,104,380,176]`, `row_h` 44, `on_tap` `open`, one text cell
    (`field` `name`). `inline std::string domainOpen()`: `domain.rows` list `[8,104,312,132]`, `row_h` 44, `on_tap` `open`,
    one text cell (`field` `label`).
  - `inline std::string engineFile(const std::string& id, const std::string& blocks)` -> `{"engine":"<id>","blocks":[<blocks>]}`.
  - `inline Files files(const std::string& manifestJson, const std::map<std::string, std::string>& blocks = {})`: the
    manifest as `theme.json` plus 11 engine screens; scan holds `scanGo()`, codex `codexOpen()`, domain `domainOpen()`, the
    rest no blocks. An entry in `blocks` **replaces** that screen's blocks (engine key kept); an id not in `kIds` becomes a
    plain screen `{"blocks":[...]}`.
- Loader (Task 3): refusal text `"%s: block %d: the classic block is retired; use \"engine\""` with `c.label`
  (`screen "x"` or `set "bars"`, `loader.cpp:168`) and `bi`; `bool engineOnce(Ctx&, const Screen&, bool (&used)[C_N])`
  replaces `classicRules` (`engineRules` already exists, :188).
- `Theme::wraps(int s)` (Task 4): `s >= 0 && s < nScreens && screens[s].engine < C_N ? screens[s].engine : -1`.
- `v2draw::over(...)` (Task 4): `if (v1Chrome) drawRing(s, ring); else compose(s, t, screen, st, c, a, ring);`
- Adapter (Task 5): `bool v2Owned() { return v2_ && !v1Chrome_; }`; renderSliceT `if (!v2Owned()) cs(s, W_, H_, sc);`.

## Review Focus

1. **A classic block nested in a group, or in a set, or with `"screen"` before `"type"`:** the retired-block line, never
   `unknown key "screen"` or `unknown block type`. (Task 3: `classic_refused`, `classic_refused_in_set`, `classic_refused_in_group`.)
2. **The real SD case:** the owner's `blocks-demo` with a classic `echoes.json`, and a 15-character screen id: the full line
   fits the device's 96-byte `why` (`device/v2dev.cpp:237`) and the device falls back to the built-in theme.
   (Task 3: `classic_why_fits`; Task 8 serial log.)
3. **A theme that loses Detail's only edge** (no list `open` anywhere): refused with `unreachable` naming `detail`, not
   loaded with a dead Detail. (Task 4: `unreachable_names_detail`.)
4. **The v1-pending path** (a palette change while the runner owns the screen goes through `over()`, not `compose()`):
   the frame equals `compose()` on every built-in screen. (Task 4: `over_equals_compose`.)
5. **A visit to a plain block screen (`themes`, `about`) and back:** the router stays on the v1 screen left behind
   (`v1Screen()` unchanged), and the Scan alert takeover keeps its ring, its v1 taps and its bridge hold.
   (Task 4: `v1_screen_stays_on_plain_screen`, `hits_fallback_untouched`; Task 8 hand checks 1-2.)

---

### Task 1: Rename the screen-kind type and the runner's v1 screen (no behaviour change)

**Files:** Modify `ui/v2/theme.h`, `ui/v2/loader.cpp`, `ui/v2/nav.h`, `ui/v2/data.h` (:143, :177, :210), `ui/v2/runner.h`,
`device/v2dev.cpp` (:310, :334), and the sim users: `sim/test_v2_nav.cpp`, `test_v2_runner.cpp`, `test_v2_pixels.cpp`,
`test_v2_loader.cpp`, `test_v2_list_draw.cpp`, `test_v2_example.cpp`, `test_v2_builtin.cpp`, `v2_frames.h`, `v2_png.cpp`,
`bench_v2_lists.cpp`, `bench_v2_settings.cpp`, `bench_v2_menu_detail.cpp`.

**Interfaces:** Produces the rename in Names. Every later task uses the new names.

- [ ] **Step 1:** Rename with word-boundary edits (`\bClassic\b` only inside `v2theme` users, `classicName`, `classicFrom`,
  `kClassic\b`, `lastClassic_`, `.classic()`); the field `Block::classic`, `classicBlock`, `B_CLASSIC`, `classicRules` and
  all comments stay as they are (they go in Tasks 3-4).
- [ ] **Step 2: GREEN:** `make -C sim test` (all pass, the same check counts as on main: compare the `N/N checks passed`
  lines with a main run), `make -C sim regress`, `~/.platformio/penv/bin/pio run -e ws-c5-35-v2`.
  `git grep -nE '\bv2theme::Classic\b|classicName|classicFrom|lastClassic_|\.classic\(\)'` prints nothing.
- [ ] **Step 3: Commit** `refactor(v2): ScreenKind, kindName/kindFrom, v1Screen (rename only)`.

### Task 2: A shared classic-free fixture; migrate every fixture while classic still loads

**Files:** Create `sim/v2_min_fixture.h`. Modify `sim/test_v2_loader.cpp` (`valid()` :40-45 and its helpers `withX` :219,
`withSet` :281, `withEngine` :447, `withCodex` :565 ... `withMesh` :901), `sim/test_v2_nav.cpp` (`shape()` :40-46,
`withAbout`), `sim/test_v2_assets.cpp` (`theme()` :43-57), `sim/v2_list_fixture.h` (`loadEngines`, `load` :50-88),
`sim/test_v2_runner.cpp` (`makeBlocks` :158-182: Menu becomes the built-in engine `menu.json` plus a `go:about` button),
`sim/Makefile` (add `v2_min_fixture.h` to the prerequisites of `test_v2_loader`, `test_v2_nav`, `test_v2_assets`,
`test_v2_list_draw`, `test_v2_runner`, `test_v2_gesture`).

**Interfaces:** Produces `v2min` (Names). Consumes Task 1's names.

- [ ] **Step 1:** Write `v2_min_fixture.h`. Add `min_fixture_loads` to `test_v2_loader.cpp`: `v2min::files(manifest(allIds()))`
  loads; 11 screens, each `engine == i` in `kIds` order; 11 blocks; `v2nav::unreachable(T) == -1`; removing scan's
  `go:omens` button gives `unreachable` == omens' index; replacing codex's blocks with `""` still loads (Domain's edge).
- [ ] **Step 2:** Point the fixtures above at `v2min`. Rules: a test whose subject is a plain block screen uses `withX`
  (x reached by a `go:x` button on the engine menu); a test that wrote its own `screens/scan.json` keeps scan an engine
  screen with its blocks first and `scanGo()` after them (block numbers in pinned messages unchanged); a test that counts
  taps or blocks on a screen uses `withX`. `valid_theme_loads` asserts the new shape (11 engine screens; scan 9 blocks,
  codex 1, domain 1). Tests whose subject is the classic block itself (survey §4 "Delete" column) keep a local
  `classicValid()` (today's `valid()`) until Task 3 deletes them. `makeBlocks` keeps the 22-tap `many` screen and its
  ABOUT/THEMES links; it must still load under the 22-tap cap.
- [ ] **Step 3: GREEN:** `make -C sim test_v2_loader test_v2_nav test_v2_assets test_v2_list_draw test_v2_runner test_v2_gesture
  && for t in test_v2_loader test_v2_nav test_v2_assets test_v2_list_draw test_v2_runner test_v2_gesture; do ./sim/$t || break; done`,
  then `make -C sim test`. Every refusal message a test pins is unchanged, except ones whose screen name changed because
  the test moved to `withX`: list each such change in the commit body.
  `grep -c 'classic' sim/v2_list_fixture.h sim/test_v2_assets.cpp` prints 0 for both.
- [ ] **Step 4: Commit** `test(v2): a classic-free minimal theme for the loader, nav, assets and list fixtures`.

### Task 3: The loader refuses the classic block

**Files:** Modify `ui/v2/loader.cpp` (refusal before `pick(type, kTypes)` :671; delete the classic parse :680-691,
`BODY_Y/BODY_H` :22, the `engines` bitmask :175, `classicRules` :898-917 -> `engineOnce` (called at :1125); tap cap :893-894 -> `taps >
v2lim::MAX_TAPS`; :655 message -> `a set cannot hold an include`; :1129 missing message; header comment :5). Keep
`"screen"` in `kKeys` and the `cls` buffer. Convert `docs/v2/examples/blocks-demo/screens/echoes.json` to `"engine":
"echoes"` with the body blocks of `ui/v2/builtin/screens/echoes.json` (not its bars) plus `{"include": "bars"}`.
Tests: `sim/test_v2_loader.cpp`, `sim/test_v2_example.cpp`; deletions in `sim/test_v2_nav.cpp`, `sim/test_v2_runner.cpp`.

**Interfaces:** Consumes `v2min`. Produces the refusal text and `engineOnce` (Names); Decision 6 messages.

- [ ] **Step 1: RED** in `test_v2_loader.cpp`:
  - `classic_refused`: x holding `{"type":"classic","rect":[0,0,480,320],"screen":"scan"}` -> exactly
    `screen "x": block 0: the classic block is retired; use "engine"`; the same with key order `screen, rect, type`, with
    `rect` missing, and as block 2 after two text blocks (`block 2`).
  - `classic_refused_in_set`: a set `bars` holding one -> `set "bars": block 0: the classic block is retired; use "engine"`.
  - `classic_refused_in_group`: a group child classic -> the retired line with the same label and block number an existing
    bad-child refusal in that position prints (copy that test's expectation shape).
  - `classic_why_fits`: screen id `abcdefghijklmno` (15 chars), classic as block 12; `run(f, why, 96)` gives the whole line
    (strlen < 96, equals the 160-byte run).
  - `engine_twice`: two screens with `"engine":"codex"` -> `engine screen "codex" twice`.
  - `engine_missing`: no files screen in the manifest -> `engine screen "files" missing`.
  - `taps_22_everywhere` (pin, not RED): an engine menu with 22 tap blocks loads; 23 -> `screen "menu": too many taps`.
  - `test_v2_example`: `example_echoes_engine`: `T.screens[indexOf("echoes")].engine == C_ECHOES` (fails while the file is a classic).

  Run `make -C sim test_v2_loader && ./sim/test_v2_loader`: the new checks FAIL (classic loads; old texts).
- [ ] **Step 2:** Delete the classic-subject tests (their fixtures no longer load): loader `classic_body_rect` :267-281,
  `stage1_themes_still_load` :403-408, the classic cases in `refusals` (:146, :154, :158, :159), `sets_include` :297,
  `engine_rules` :466-473, `engine_codex_echoes` :610, `engine_menu_detail` :1105, the classic case in `stage3_messages` :703,
  and the local `classicValid()`; nav `classic_edges_match_v1_hits` :103, `taps_limit_classic` :170,
  `stage1_full_classics_reachable` :200, `body_hits_match_v1` :209, `taps_limit_per_classic` :245 and `hitTarget`;
  runner: first write `hits_fallback_untouched` (with `v1Chrome` true, a pre-filled `HitList` of 5 v1 hits is unchanged
  after `hits()` on an engine screen) and show it GREEN, then delete `hits_filter` :319-339, `makeClassicAspect` :303-319,
  the classic half of `hits_never_overflow`, and turn `touchpad_rect_cases`' classic case (:2464) into the `themes` plain
  screen (false, `out` keeps `l.pad`).
- [ ] **Step 3:** Implement the loader changes and convert `echoes.json`.
- [ ] **Step 4: GREEN:** `make -C sim test_v2_loader test_v2_example test_v2_builtin && ./sim/test_v2_loader && ./sim/test_v2_example
  && ./sim/test_v2_builtin`, then `make -C sim test`, `make -C sim regress`, `~/.platformio/penv/bin/pio run -e ws-c5-35-v2`.
  `grep -c '"classic"' sim/*.cpp sim/*.h docs/v2/examples/blocks-demo/screens/*.json` shows only the refusal tests.
- [ ] **Step 5: Commit** `feat(v2): refuse the retired classic block; every engine screen exactly once`.

### Task 4: Delete the classic code from theme, nav, compose, draw and runner

**Files:** Modify `ui/v2/theme.h` (delete `B_CLASSIC` :33, `Block::classic` :62, `classicBlock` :137-141; `wraps` :131-135;
comments :9-11, :18, :111-113), `ui/v2/loader.cpp` (kTypes "classic" :122 and kAllowed row :125, Decision 2; the classic
refusal stays), `ui/v2/nav.h` (delete `classicBit` :146, `kClassicEdges` :151-163, `kBodyHits` :167-170, `kChromeEdges`
:172, the classic block in `unreachable` :201-207; comments :1-3, :186-188), `ui/v2/compose.h` (`over` :93-116 per Names;
comments :1-8, :119), `ui/v2/draw.cpp:695` (delete), `ui/v2/runner.h` (`regionsOk_` :158, :200 -> `true`; `regions()` :301 drop
the classic test; `hits()` :319-334 -> `h.count = 0` then block taps, fallback early-out kept; `blockOnly()` :90 per
Decision 4; comments :5-8, :94, :107, :271, :276, :298, :319, :457, :485, :711-714), `ui/v2/limits.h:30-31`, `ui/v2/frame.h`
(:5, :18 comments). Tests: `sim/test_v2_nav.cpp`, `sim/test_v2_pixels.cpp`, `sim/test_v2_runner.cpp`,
`sim/test_v2_example.cpp`, `sim/test_v2_draw.cpp:36`, `sim/test_v2_builtin.cpp`, `sim/test_v2_picker.cpp:94`,
`sim/v2_frames.h:79-121`, `sim/v2_png.cpp:28-35`, `sim/bench_v2_*.cpp`.

**Interfaces:** Consumes Task 3. Produces `wraps`, `over` (Names); `blockOnly()` still present (Decision 4).

- [ ] **Step 1: Pins first (Decision 5), each GREEN on the pre-deletion code:**
  - `test_v2_nav`: `reach_go_and_open_only` (`v2min` theme: every screen reached; Detail only through the list `open`
    rows); `unreachable_names_omens` (scan without `go:omens`); `unreachable_names_detail` (codex and domain lists without
    `on_tap`; the loader refuses it naming detail).
  - `test_v2_runner`: `hits_block_taps_only` (built-in Scan, a `HitList` pre-filled with 5 v1 hits: after `hits(h, false)`
    every item is a `{"v2", OrientToggle}` block tap, count = Scan's shown tap blocks); `v1_screen_stays_on_plain_screen`
    (built-in: from Codex go to `themes`, `v1Screen()` stays `Codex`; back to Scan, `Scan`; with the demo-shaped `about`
    in `makeBlocks` likewise).
  - `test_v2_pixels`: `over_equals_compose`: for every built-in screen at palettes 0 and 1, strips through
    `v2draw::over(..., false)` equal `v2draw::compose(...)` over the whole panel.
- [ ] **Step 2:** Delete and simplify per Files. Test rewrites: `test_v2_pixels` `frame()` :106-117 composes whole when `t`;
  the "no classic block" asserts (:277, :316, :420, :528, :596, :643, `builtin_no_classic_scan` :862-868) become engine
  checks (`screens[s].engine == C_x`); delete `other_theme_hides_v1_chrome` :844-862 and `bare`, and the `B_CLASSIC` filter
  in `moved` (:1037); header comment :1-5. `test_v2_runner`: `Harness::rows` :199-216 drops its classic branch (keeps the
  fallback); `tap_translation` :402 message; `go_block_only_and_back`, `stale_tap_refused`, `menu_tiles_navigate` use
  `!r.engine()` / `screens[s].engine` instead of `blockOnly()` / `classicBlock`. `test_v2_example` :1-3, :29, :54, :114 ->
  engine checks. `v2_frames.h`: compose whole when `t`, else the v1 frame. `test_v2_nav`: `shape()` helpers lose `body()`.
- [ ] **Step 3: GREEN:** `make -C sim test` (the Step 1 pins and every `*_matches_v1` unchanged), `make -C sim regress`,
  `make -C sim bench` (all PASS), `~/.platformio/penv/bin/pio run -e ws-c5-35-v2`.
  `git grep -nE 'B_CLASSIC|classicBlock|kClassicEdges|kBodyHits|kChromeEdges|\.classic\b' ui sim` prints nothing.
- [ ] **Step 4: Commit** `refactor(v2): delete the classic block from theme, nav, compose and runner`.

### Task 5: Device hooks

**Files:** Modify `device/engine_adapter.h` (:77-81, :95-96 delete `blockOnly`, :104 comments), `device/engine_adapter.cpp`
(:83-84 per Names, :187 per Names, :546, :711 comments), `device/v2dev.cpp` (:107 delete `hookBlockOnly`, :123 `kHooks`
positional list without it, :121 comment), `ui/v2/runner.h:90` (delete `blockOnly()`).

**Interfaces:** Consumes Task 4. Produces the adapter's `v2Owned()` (Names). No host test reaches the adapter; the truth
table is unchanged (builder check: `!v2BlockOnly() || v1Chrome_` equals `!v2Owned()` once `blockOnly` is always true).

- [ ] **Step 1:** Implement. `git grep -n 'blockOnly\|BlockOnly' ui device sim` prints nothing.
- [ ] **Step 2: GREEN:** `make -C sim test`; all seven envs build (Global Constraints). Report `.dram0.bss` for
  `ws-c5-35-v2` beside main's (must not grow).
- [ ] **Step 3: Commit** `refactor(device): drop the blockOnly hook; the runner owns every non-fallback screen`.

### Task 6: Docs

**Files:** Modify `docs/v2/format.md` (:31, :39 example -> an engine screen, :44, :46, :56 type-table row, delete "The
classic block" :95-105 and reword :106-107, :343, :353, :366-369, :384), `docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md`
(one line at :142 and :220: "retired in stage 6c; refused since").

- [ ] **Step 1:** format.md gains one paragraph: a `classic` block is refused with
  `screen "x": block N: the classic block is retired; use "engine"`; every one of the 11 engine ids has exactly one engine
  screen (`engine screen "x" missing` / `twice`); Detail is reached only through a list's `open` rows (`go:detail` is
  refused). Tap limit row: 22 per screen, per view on Attune and Aspect.
- [ ] **Step 2: GREEN:** `make -C sim test_v2_example && ./sim/test_v2_example`; `grep -n classic docs/v2/format.md` shows
  only the new paragraph.
- [ ] **Step 3: Commit** `docs(v2): the classic block is retired`.

### Task 7: Dead halves of v1 Attune and Aspect, engine_pixels re-capture, designer preview (GATED)

**Gate:** start only after the owner answers the spec's open question 1. If the answer is "keep the dead Aspect code for
the preview", do the Attune half and the Aspect `packsSkipped`-free parts only, and stop to re-plan the Aspect half.

**Files:** Modify `ui/attune_render.h` (delete `AttuneRow` :27, `stepBtn` :44-49, knob rows and footer :60-81, scene fields
`controls` :30, `page/nPages` :39, `rows/nRows` :40; `settingsctl::draw` unconditional :58), `ui/attune_present.h`
(`paging` :32, `addRow` :33-38, `rows_/lBuf_/vBuf_/nr_`, `rowCount`, `MAXROWS/STRMAX` if unused, `sceneDirty` row compare
:59-62, unused `L` :82), `ui/project.h` (`attune` :193-209 -> `attune(st, s, c)` keeping the chrome lines :194-196; delete
`attuneKnob` :168-190 and `attuneActiveChannels` :167, Decision 7), `ui/aspect_render.h` (delete :117-149, `controls` :27,
`packsSkipped` :42; `drawControls` unconditional :115), `ui/aspect_present.h` (`appearance` without `packsSkipped` :31-34,
`sceneDirty` :53, unused `L` :77), `ui/project.h:233`, `device/engine_adapter.cpp:437` (`uiproj::attune(eAttune_.back(), s, c)`),
`ui/preview_ws.h:106` (Decision 9). Sim: `attune_fixture.h`, `aspect_fixture.h` (Decision 8), `test_attune_render.cpp`,
`test_aspect_render.cpp` (delete :62-78, rewrite :50-61 and :79-85, keep :86-98), `test_screen_style.cpp` (:48, :59-62, :113:
drop `ASPECT_TABS`, now equal to `ASPECT`), `test_attune_engine.cpp` (:18-19, :31-46), `test_aspect_engine.cpp` (:19, :41),
`test_project.cpp` (:51, :155, :173), `test_ble_bridge.cpp:202-204`, `test_engine_pixels.cpp:73-74`, `engine_pixels.inc`,
`v2_settings_fixture.h` (:66, :78), `test_aspect_render.cpp:28, :101` (drop `controls=true`), `bridge_png.cpp:12-13` and
`ui_review_png.cpp:41` (render the BRIDGE / RAW PCAP cards: `controls(d)` with `d.view.tab` set to the tab that holds card
id 8 / id 12 in `settingsctl`'s tab table).

**Interfaces:** Consumes nothing new. Produces `uiproj::attune(atnpres::AttuneStore&, const ui::State&, const Chrome&)`,
the fixture signatures of Decision 8.

- [ ] **Step 1: RED (the golden shows what changes):** make the deletions in `ui/` and the fixtures, then
  `make -C sim test_engine_pixels && ./sim/test_engine_pixels`: FAIL listing exactly 40 `changed:` lines, all `attune` or
  `aspect`, 10 themes x 480x320 and 320x240; no other screen. Any other changed line is a bug: stop.
- [ ] **Step 2:** Rewrite the tests: `test_attune_render` against the cards view (`attune_controls_no_oob`,
  `attune_controls_tiling`, `attune_gps_cell_region`, both sizes); `test_aspect_render` keeps its 128-hash table byte for
  byte and must pass it unchanged; trim the engine/project tests (no knob rows, no paging, no `packsSkipped`).
- [ ] **Step 3: Re-capture:** `cd sim && ./test_engine_pixels --write > engine_pixels.inc && cd ..`;
  `git diff --stat sim/engine_pixels.inc` shows 40 lines changed and `git diff sim/engine_pixels.inc | grep '^[-+] ' |
  awk -F, '{print $2}' | sort -u` prints only ` 7` and ` 8`. Put the 40 entries (theme, screen, size, old -> new hash) in the
  commit body.
- [ ] **Step 4: GREEN:** `make -C sim test`, `make -C sim regress` (unchanged), `make -C sim bench` (all PASS; report
  `bench_v2_settings` medians beside Task 4's), `make -C sim bridge_png ui_review_png ws_preview_png`, `npm test` (the
  Waveshare "not vacuous" test still counts 18 distinct images; if ASPECT now equals another image, stop and report),
  all seven envs build.
- [ ] **Step 5: Commit** `refactor: delete the dead halves of v1 Attune and Aspect` (body: the 40 re-captured entries and
  the designer preview change).

### Task 8: Hardware gate and owner hand checks

**Files:** none (a fix found here becomes its own task with a RED test).

- [ ] **Step 1:** Build: `~/.platformio/penv/bin/pio run -e ws-c5-35-v2`.
- [ ] **Step 2:** Flash the Waveshare (lesson #15):
  `~/.platformio/penv/bin/python -m esptool --chip esp32c5 --port /dev/ttyACM0 --baud 460800 --before default-reset
  --after hard-reset --no-stub write-flash --flash-mode dio --flash-freq 80m 0x2000 .pio/build/ws-c5-35-v2/bootloader.bin
  0x8000 .pio/build/ws-c5-35-v2/partitions.bin 0xe000 ~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin
  0x10000 .pio/build/ws-c5-35-v2/firmware.bin`.
- [ ] **Step 3:** `~/.platformio/penv/bin/python tools/bootprobe.py --port /dev/ttyACM0`: 12/12 clean resets. From the
  boot log, report which theme loaded: with the owner's SD as it is (`/themes/v2.txt` selects `blocks-demo`, whose SD
  `echoes.json` is a classic) expect `v2: blocks-demo: screen "echoes": block 0: the classic block is retired; use "engine"`
  and the built-in theme. Report the frame median beside the last recorded `ws-c5-35-v2` number (Engram `umbravox/state`
  or `private/agent/HANDOFF.md`); a rise over 0.3 ms is reported to the owner, not fixed in 6c. Do not touch the SD.
- [ ] **Step 4: Owner hand checks** (hand over; record the answers): (1) the Scan alert takeover still shows the escape
  ring and its taps work; (2) the `themes` screen and back; (3) Attune and Aspect look and act as before; (4) the old
  blocks-demo is refused with the retired-block line and the built-in shows (agent has the log from Step 3); (5) after the
  owner re-uploads the updated blocks-demo with `tools/sdput.py put` (their choice), its Echoes screen works.
- [ ] **Step 5:** No commit unless a check found something; record the results in the handoff.

## Self-review notes

- **Spec coverage:** Goal 1 (Task 3, Review Focus 1-2); Goal 2 (Tasks 3-5); Goal 3 (Task 3 `engine_twice/missing`);
  Goal 4 (Task 3 cap, `taps_22_everywhere`); Goal 5 (Task 1); Goal 6 (Task 7); Goal 7 (not in this stage, as the spec
  now says); Goal 8 (Task 3); Goal 9 (Task 6). Testing list: loader (3), nav (4), runner (3, 4), pixels (4, 7),
  regress/bench/npm/builds (every task, 7), hardware and hand checks (8). Open question 1 (Task 7 gate).
- **Where the plan departs from the spec (Decisions 1-4):** two Detail edges in the fixture; kTypes row deleted with the
  enum; classic-subject tests deleted when they stop loading; `blockOnly()` kept one task longer so every commit builds.
  The spec's Testing says "pio builds of all five envs" but its Constraints name seven: the plan builds the seven.
- **Found beyond the survey:** `sim/bridge_png.cpp:13` and `sim/ui_review_png.cpp:41` call `uiproj::attune` with paging and
  render the dead knob rows (Task 7 Files); `sim/v2_settings_fixture.h:66,78` and `sim/test_aspect_render.cpp:28,101` set
  the `controls` flag that Decision 7 deletes.
- **Left to the implementer, with the rule:** exact test bodies from the names and assertions above; comment wording;
  which loader tests move to `withX` (Task 2 rule); the tab index for the two review renders (from `settingsctl`'s table).
