# UMBRAVOX 2.0 stage 6c: retire the classic block (design)

Date: 2026-11-25. Status: **approved by the owner 2026-11-25** (with every author's call below; open question 1: the designer preview switches to the live view). The scope
rulings it builds on were made by the owner on 2026-11-21 (Engram `umbravox/decision/v2-stage6-owner-calls`). Every call
marked *(author's call)* is open to correction. Written from a fresh survey of main @ 33adfb5
(`private/agent/notes/stage6c-survey.md`, which has every file:line). Parent spec:
`docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md`; previous stage: `2026-11-24-v2-stage6b-attune-aspect-design.md`.

## Intent

The `classic` block let a 2.0 screen show a whole v1 engine screen while that screen had no blocks of its own. Stages
1-6b replaced every built-in use, so the built-in theme now has none. 6c removes the block and the code that only
existed for it: the classic band in compose, the classic-edge tables in nav, the body-hit tap cap, and hit filtering
around a classic rect. After 6c, every 2.0 screen is either an engine screen or a plain block screen, so a theme
author has one model to learn and the runner has one drawing path. 6c also does the owner's second 2026-11-21 ruling:
delete the dead halves of v1 Attune (knob rows) and Aspect (dial preview and THEME/SWEEP/ALERT rows). The device
never draws them, because the adapter always turns on the settings controls.

## Goals

1. A format-2 theme with a `classic` block is **refused** with one clear line (owner ruling, 2026-11-21):
   `screen "x": block N: the classic block is retired; use "engine"`. The device logs it and falls back to the built-in
   theme (the existing `skipped()` path). This holds whatever order the keys come in.
2. Delete `B_CLASSIC`, `Block::classic`, `Theme::classicBlock`, the classic parse and `classicRules`, the `engines`
   bitmask, `kClassicEdges` / `kBodyHits` / `kChromeEdges`, the runner's `blockOnly()` and the adapter's `blockOnly`
   hook. Simplify `wraps()` to "the screen's engine, or -1", and `hits()` to "block taps only" outside the fallback.
3. Keep the whole-set rule, reworded: every one of the 11 engine ids must have exactly one engine screen
   (`engine screen "x" missing` / `... twice`). v1 fallback hits and the router's `follow()` can route to any of them.
4. Keep the tap cap at `MAX_TAPS` (22) on every screen. Today the cap is lower beside a classic block.
5. Rename the screen-id **type** `v2theme::Classic` to `ScreenKind`, `classicName/classicFrom` to `kindName/kindFrom`,
   and the loader's `kClassic` to `kKinds`. Rename the runner's `classic()` / `lastClassic_` to `v1Screen()` / `lastV1_`.
   The `C_*` constants and their **order** stay *(author's call: the type name is wrong once classic is gone; the
   constants are neutral, and renaming 466 of them buys nothing)*.
6. Delete the dead halves (owner ruling b): `ui/attune_render.h` knob rows, `stepBtn` and the PG/ATTUNE/CLEAR footer;
   `ui/aspect_render.h` preview artwork, SKIP badge, LABELS box and THEME/SWEEP/ALERT rows. Also delete the scene fields,
   present code and projection code that only they use, and their tests (survey §5).
7. *(Moved to the speed stage, author's call after the builder check.)* The v1 Attune +0.9 ms per frame from 6b
   (6b final review, Minor 2) is in the LIVE half (`settingsctl::draw` calls `text()` per strip), so 6c does not remove
   it. It has two parts: cards formatted while the editor is open, and titles and hints copied with snprintf on every
   strip in every view. The measurement does not say which part dominates, and making v1 faster moves the
   `bench_v2_settings` v2/v1 ratio gate (108%). That is measure-first speed work, not deletion.
8. `docs/v2/examples/blocks-demo/screens/echoes.json`, the last classic in the repo, becomes an `"engine": "echoes"`
   screen.
9. `docs/v2/format.md` loses "The classic block" section. It gains one paragraph covering: classic refused (the
   message), every engine id once, and Detail reachable only through a list `open`.

## Non-goals

- The v1 engine (`ws-c5-35-engine`), the CYD screens (`ui/screen_*.cpp`), v1 packs and the v1-chrome fallback all stay.
  The fallback is the Scan alert takeover, or a v1 layout pack: there the device draws today's whole v1 screen and
  the runner adds only the escape ring.
- `uieng::attune/aspect` layouts, `attuneHits/aspectHits`, `attunePages`, `kAttuneKnobs` in `ui/layout_engine.h` stay.
  They are dead on the device but still used by v1 tests (router, BLE bridge, layout override, header). Deleting them
  is an optional later tidy *(author's call: keeps 6c's v1 diff small and the regress baseline untouched)*.
- No speed work. The v1 Attune `text()` cost (goal 7), the Scan `modeBits` work and per-compose mode reuse all belong
  to the speed stage.
- No new blocks, sources, modes or actions.
- No change to what any built-in v2 screen draws.

## Anti-goals (a failure even if it works)

- Any change to `make -C sim regress` (the CYD baseline) or to a built-in v2 pixel test (`*_matches_v1`, the Aspect
  128-hash gold table). The only golden change allowed is the deliberate re-capture of the dead-half renders (below).
- A classic block reported as `unknown key "screen"` or `unknown type` instead of the retired-block line.
- The Scan alert takeover or a v1 layout pack losing its escape ring, its v1 taps or its bridge hold.
- The `themes` / `about` plain block screens losing "the router stays on the v1 screen left behind". This is why
  `lastV1_` stays and `wraps()` cannot replace it.
- Reordering the `C_*` enum (the `runner.h` static_assert against `uinav::Screen`, the moveTo Nav payload and the
  Files special case all rely on it).
- Mixing the rename into a logic diff. The rename is its own commit, so the reviews stay readable.

## Constraints

- Tests first, RED shown, for each logic change (loader refusal, engine-twice/missing, hits()).
- `make -C sim test` green, `make -C sim regress` unchanged, `make -C sim bench` all PASS, `npm test` green, and all
  these pio envs build: `ws-c5-35-v2`, `ws-c5-35-engine`, `ws-c5-28-engine`, `nm-cyd-c5`, `nm-cyd-c5-engine`,
  `nm-c5-node`, `nm-c5-coordinator`. These are the ones that compile `ui/` or the adapter; `ws-c5-28-engine` is a
  release target. Only `ws-c5-35-v2` is flashed and bootprobed, because it is what the board runs. The v1 engine
  envs are build-only *(author's call: their only change is deleted dead code, and the pixel tests pin the rest)*.
- Hardware: bootprobe 12/12 on `ws-c5-35-v2`. The board is the Waveshare on `/dev/ttyACM0`, flashed with esptool
  `--no-stub` at 460800, never `pio -t upload`. Profiling flags go in through `PLATFORMIO_BUILD_FLAGS`; never edit
  platformio.ini. Before timing, read the boot log for which theme loaded.
- The SD card is the owner's. Do not change it unasked. **Note for the owner:** `/themes/v2.txt` selects
  `blocks-demo`, and the SD copy of `blocks-demo/screens/echoes.json` is a classic. After 6c is flashed, the board
  refuses that pack and shows the built-in theme until the updated example is re-uploaded with `tools/sdput.py put`.
  `/themes/v2test` (the stage-1 all-classic test theme, local copy in `private/v2-card/`) will also be refused. That
  is the intended behaviour, and it makes a ready-made hand check.
- Branch: `.worktrees/v2-stage6c`, branch `v2-stage6c`. Commit trailer per CLAUDE.md.

## How it works today (for the builder)

- `over()` (`ui/v2/compose.h:94-115`) runs after v1's composeStrip. In the fallback it draws only the ring. Otherwise it
  refills the band around a body classic and draws the blocks. The non-classic branch is **still live after 6c**: it
  runs when the v1 engine is pending while the runner owns the screen (for example a palette change). With no classic
  it equals `compose()`. So `over()` becomes `v1Chrome ? drawRing : compose(...)`, and it is not deleted.
- `lastClassic_` (`runner.h:418-419`) remembers the engine of the last engine screen entered. Plain block screens leave
  it alone, and `v2dev.cpp:310,334` sync the router from it.
- Detail has no `go:` action (refused). Without classic edges, the only way to reach it is a list `open` row (nav.h
  `target()`).

## Approaches considered

1. **Refuse classic in the loader and delete the code (chosen; this is the owner's ruling).** One model, one drawing
   path, and less code (net about -550 lines).
2. *Accept `classic` as a no-op alias until a later format number.* The owner rejected this on 2026-11-21. It would
   also leave a block that silently draws nothing, which is worse than a clear refusal.
3. *Keep the classic code but stop documenting it.* It would keep the nav and hit special cases alive, and their tests,
   for no user.

Test fixtures:

- **A. A shared minimal fixture, `sim/v2_min_fixture.h` (chosen, author's call).** It has 11 empty engine screens, scan
  holding nine 44x44 `go:` buttons, and codex holding one list with `on_tap: open`, which is Detail's only edge. The
  loader, nav, assets and list fixtures use it. It is small, explicit and independent of the built-in theme.
- B. Overlay `v2builtin::source()`, as `test_v2_runner` `makeBlocks` does. It needs builtin.cpp linked into four more
  test binaries, and it makes loader tests depend on the built-in theme's contents.

Migrate the fixtures **first, while classic still loads**, so the rewritten tests are proven green before any
deletion.

## The design

### Loader

- Keep `"screen"` in `kKeys` (the key parse runs before the type check). Then, before `pick(type, kTypes)`, refuse
  `type == "classic"` with the retired-block line. It must fit the 96-byte `why` with a 15-character screen id; test
  that.
- Delete the `kTypes` "classic" row and its `kAllowed` row; this renumbers `BlockType`. Nothing persists the numbers:
  builtin_theme.inc is JSON text, and signatures are computed at runtime.
- `classicRules` becomes about 5 lines: an engine id used twice is refused. Delete the `engines` bitmask.
- Tap cap: `taps > MAX_TAPS`.
- "a set cannot hold a classic block or an include" becomes "a set cannot hold an include".

### Theme, nav, compose, draw

- Delete `B_CLASSIC`, `Block::classic`, `classicBlock()` and draw.cpp's `B_CLASSIC` early return.
- `wraps(s)` becomes `screens[s].engine < C_N ? screens[s].engine : -1`. The name stays *(author's call: 30 sites, and
  the meaning still reads right)*.
- nav: delete `classicBit`, `kClassicEdges`, `kBodyHits` and `kChromeEdges`. `unreachable()` counts only the blocks'
  actions as edges.

### Runner and device

- `regionsOk_` is always true after a full present; `regions()` drops its classic test.
- `hits()`: outside the fallback, `h.count = 0`, then the block taps. In the fallback it still returns early and leaves
  the v1 hits alone.
- `moveTo` / Back logic is unchanged: a plain block screen gets no v1 hit, and Detail's Back is v1's Back. Only the
  comments change.
- Adapter: drop the `blockOnly` hook. `v2Owned()` becomes `v2_ && !v1Chrome_`. `if (!v2BlockOnly() || v1Chrome_)`
  becomes `if (!v2Owned())`, with the same truth table.

### Dead halves (survey §5)

- attune_render.h: delete :44-49 and :60-81. The `controls` test becomes unconditional. Delete the scene fields only the
  knob rows use (`AttuneRow`, `page/nPages`, `rows/nRows`, `controls`), attune_present.h's paging and row code, and
  project.h's knob loop and paging (keep the chrome lines). `uiproj::attuneKnob` goes when its last user,
  `test_ble_bridge.cpp:203`, no longer needs it; otherwise it stays.
- aspect_render.h: delete :117-149, make `controls` unconditional, and delete `packsSkipped` with its plumbing.
- Tests: rewrite `test_attune_render.cpp` and `test_aspect_render.cpp` against the controls view. **Keep** the Aspect
  128-hash gold table, which pins the live half. Point `test_screen_style.cpp`'s atnfix/aspfix at the controls view.
- `engine_pixels.inc` screens 7 and 8 (40 entries: 10 themes x 2 sizes x 2 screens) are dead-half renders. Re-capture
  them deliberately with controls fixtures, and list every changed entry in the commit message *(author's call:
  re-capture rather than drop, so the v1 engine keeps a pixel pin at both sizes)*.
- **The designer's Waveshare preview** (`ui/preview_ws.h:106`) draws the dead Aspect half today. After 6c the ASPECT
  preview shows the live tabs/cards view, which is what the device shows. **Owner nod needed** (open question 1). The
  wasm-parity test stays green, but recheck its "not vacuous" distinct-image count.

### Order of work

1. Rename (pure, its own commit).
2. Shared min fixture and fixture migration (classic still loads).
3. Loader: refuse classic, engine twice/missing, cap. This task also converts the example echoes.json, because
   test_v2_example would fail otherwise.
4. Theme/nav/compose/runner cleanup, plus the test deletions and rewrites.
5. Device hooks; all envs build.
6. Docs (format.md, a one-line note in the parent spec).
7. Dead halves, the engine_pixels re-capture and the designer preview, after the owner's nod.
8. Hardware gate (bootprobe on ws-c5-35-v2), then owner hand checks.

## Testing

- New loader tests: classic refused in any key order and inside a set; the exact message, with a 15-character id
  inside 96 bytes; engine twice; engine missing; 22 taps accepted on a screen that used to cap lower.
- Nav: reachability through `go:` and list `open` only. `unreachable` names a screen whose only link was a deleted
  classic edge.
- Runner: hits() is block taps only outside the fallback, and leaves the v1 hits alone in the fallback (move the
  fallback half of `hits_filter` into its own test). `v1Screen()` stays put across a `themes`/`about` visit.
- Pixels: every `*_matches_v1`, `alert_frame_is_v1` and `v1_layout_falls_back` unchanged. Delete
  `other_theme_hides_v1_chrome` (vacuous without classic).
- `make -C sim regress` unchanged; `make -C sim bench` PASS; `npm test`; pio builds of the seven envs in Constraints.
- Hardware (agent): bootprobe 12/12 on ws-c5-35-v2; the boot log shows `v2: built-in` (or the refusal line if
  blocks-demo is still on the SD).
- **Owner hand checks:** (1) the Scan alert takeover still shows the escape ring, and its taps work; (2) the
  `themes` screen and back; (3) Attune and Aspect look and act as before; (4) the old blocks-demo on the SD is refused
  with the retired-block line (serial log) and the built-in theme shows; (5) after re-uploading the updated
  blocks-demo, its Echoes screen works.

## Open questions for the owner

1. **Designer ASPECT preview.** Today the theme designer's Waveshare preview of ASPECT shows the dead dial-preview
   layout, which the device never draws. Deleting the dead half (your ruling) means the preview switches to the
   tabs/cards view the device really shows. Two things change in the designer: this is the only place its ASPECT
   preview shows the pack's emblem (the preview artwork), and the 320x240 Waveshare board preview changes as well as
   the 480x320 one. I recommend the switch, because the preview should show what the device draws. The alternative is
   to keep the dead Aspect code only for the preview. Task 7 waits on your answer; everything else can go ahead.
   **Answered 2026-11-25: switch to the live tabs/cards view.**

## Answers from the builder check (2026-11-25)

The check found the rest consistent with main. Its three questions, and what was done with them:
- Q1 and Q2, which part of the +0.9 ms does a by-view split remove, and the clash with the 108% ratio gate: goal 7 moved
   to the speed stage (above).
- Q3, which envs must build, and whether the v1 engine needs a bootprobe: the env list is named in Constraints, and only
   ws-c5-35-v2 is bootprobed.
Also: the dead Aspect half is the designer's only emblem preview, and the 320x240 preview changes too. Both are now in
open question 1.

## Left to the builder

Exact test names; whether `uiproj::attuneKnob` survives for `test_ble_bridge`; the wording of comments; the fixture's
exact button rects; whether to split `text()` or add the early-out inside `draw()`.
