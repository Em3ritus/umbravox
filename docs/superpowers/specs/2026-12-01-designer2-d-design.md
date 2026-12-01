# Designer 2.0 stage (d): try it, checks, starting points, install

Parent spec: `docs/superpowers/specs/2026-11-25-designer2-design.md` ("Shape of the work" (d), "The bridge", "The meter
(v2)", "Files and install", "Verification"). Stage (c) spec: `2026-12-01-designer2-c-design.md`. This document narrows
the parent's (d) item to what is left after (a)-(c2) and records the owner's two decisions from the 2026-12-01
brainstorm.

## Intent

Stage (c) let an author build a theme from nothing. Stage (d) closes the loop before the board: the author taps through
the theme in the browser as on the device, sees every problem and every screen's cost in one place, can start from the
example theme, and installs over USB without pulling the SD card. After (d), the only 2.0 designer work left is alerts.

## What exists already (do not rebuild)

- Starting points: Built-in, New blank, Open folder / zip (`web/designer/v2/index.html`, `viewer.js` `fetchBuiltin`).
- Problems: the draft-mode problem list (`viewer.js` `showProblems`), problems on blocks, unreachable screens on the map.
- Meter: `uv2_meter` / `uv2_meter_value` per screen; status shown for the selected screen (`m-status`) and as each
  screen button's tooltip.
- Zip download gated on the strict loader. Autosave in IndexedDB.
- Runner: `ui/v2/runner.h` (`present`, `hits`, `tapHit`, `hold`, `listPress`/`takeScroll`/`takeListTap`, `back`,
  `escape`, `follow`), the escape detector (`ui/v2/escape.h`, ring from 1 s, built-in menu at 3 s), the list gesture
  tracker (`ui/v2/gesture.h`), and v1's press queue (`ui/input_events.h`). Host tests drive these in
  `sim/test_v2_gesture.cpp` and `sim/test_v2_runner.cpp`.
- USB protocol pieces in `web/designer/js/usbinstall.js` (`putSteps`, `parseReply`, `parseLs`, `LineReader`,
  `wrapWebSerial`, `isAllowedCommand`, `uploadBudgetMs`, `folderOk`, `CH340`, `ESP_NATIVE_USB`).

## Goals

1. **Try it** (owner's pick: a mode of the existing canvas). An Edit / Try it switch above the canvas. In Try it:
   editing is locked (no selection, no overlay handles, panel read-only); the mouse is the finger (down / move / up,
   so taps, holds, list drags, paging, the 1 s ring and the 3 s way out to the built-in menu behave as on the board);
   time is real (`requestAnimationFrame`, `now` = ms since Try it began). A strip under the canvas shows the current
   screen id, a Back button (the runner's `back`), a Restart button (back to the theme's start screen), the sample
   set in use, and the last device note. Leaving Try it returns to Edit on the screen it was on when Try it began.
2. **Device actions are announced, not simulated** (owner's pick, option (a)). Moves between screens (theme taps,
   back, menu, the way out, Nav hits to engine screens) happen for real. Every tap or hold that on the board would do
   a device thing (a `settings:*` / `display:*` / `mesh:*` hit, scan start/stop, file delete/confirm, picker USE,
   orient toggle, any other v1 action the runner returns) changes nothing and shows one line in the strip:
   "On the board this would: <plain description>". The description comes from a table keyed by the hit's slot and
   action (`uieng::Action` + slot string), with a generic fallback naming the slot. Sample data never changes.
   The way-out hold onto the built-in menu shows the built-in menu (the runner's `escape`), as on the device.
3. **Checks panel.** One table in the side column, one row per screen: screen id, kind (plain / engine name),
   reachable, problem count (draft mode's problems attributed to that screen; theme-wide problems in a first row
   "Theme"), meter status (green / amber / red) with entry and slow cost as a percentage of the budget. Clicking a row
   selects that screen in Edit. A header line gives the verdict: "Ready to download and install" (strict accepts) or
   "N problems" / "M screens over budget". The existing problem list and the per-screen tooltips stay; the table is
   the summary. Recomputed on the same refresh as today's problems (no extra loads); meter values reuse the existing
   per-refresh meter calls (cache per refresh, do not call `uv2_meter` twice per screen).
4. **Example starting point.** A third button "Example" beside Built-in and New blank, loading
   `docs/v2/examples/blocks-demo` (copied by `tools/assemble-designer.sh` to `web/dist/designer/v2/example/`, as
   `blank` is today). A node test loads the copy and requires the strict loader to accept it.
5. **USB install.** An "Install over USB" button beside Download, enabled only when the strict loader accepts the
   exact bytes to be written and Web Serial exists. A new `web/designer/v2/js/v2install.js` reuses the v1 protocol
   pieces, asks for the folder name (checked with `folderOk`, default from the theme name), lists `/themes` with
   `SDLS` to warn before overwriting an existing folder (confirm), sends every file (subfolders first, `theme.json`
   last, as `tools/sdput.py`), then writes `/themes/v2.txt` (the folder name line, `SDPUT`, the same file THEMES > USE
   writes), then says: "Installed. Restart the board (reset button or unplug) to use it." It waits out the reset on
   port open (`docs/lessons.md` #8), sizes its time limit from the bytes (`uploadBudgetMs` with a base fitted to the
   byte count, not v1's 110 s cap), shows progress (file n of N, bytes), and can be cancelled (`ABORT`). It only ever
   sends `isAllowedCommand` lines: no delete, no restart.
6. **Hardware check** (stage gate, owner present): install a designer-made theme on the Waveshare from the page, the
   owner restarts the board, bootprobe 12/12, the owner looks at it. The relative meter gate is confirmed by a theme
   whose Scan screen the meter puts near its budget: bootprobe's scan frame timing on that theme against the built-in
   in the same session lands within the budget (+15%).

## Non-goals

- No simulated device state: no settings flipping, no scan start/stop, no file deletion in Try it (owner's pick (a)).
- No live data feed in Try it: the sample set is static (lists scroll and page over it; nothing arrives).
- No millisecond figures (needs a board fit; parent spec says later).
- No restart from the page (the security rule stays).
- No firmware change. No change to `ui/v2/runner*`, `loader.cpp`, or anything compiled into `device/`. If Try it
  turns out to need one, stop and ask.
- No second window or overlay for Try it (owner rejected options 2 and 3).

## Anti-goals (would be a failure even if it works)

- Try it behaving differently from the board on navigation: a tap, hold or back that moves somewhere the device
  would not. The dispatch must be the runner's own; the JS only feeds input and reads results.
- Install writing anything the strict loader has not accepted, or sending a command outside the v1 allow list.
- A Try-it loop that keeps running (and burning CPU) when the tab is hidden or the author is back in Edit.

## Approaches considered (try it)

1. **A mode of the existing canvas** (picked by the owner). Reuses the page; no theme sync between pages; cost: no
   editing while trying.
2. **A separate board-sized window** beside the editor. Rejected: two pages sharing one theme (sync, autosave
   clashes), a second wasm instance.
3. **A full-screen overlay.** Rejected: hides the checks and the map, which are what an author glances at while trying.

## Shape of the build

### The try-it driver (C++, host and wasm only)

- A new header `ui/v2/tryit.h`, marked HOST AND WASM ONLY like `ui/v2/loop.h` (never included by `device/`). It owns
  a `v2run::Runner`, a `v2esc::Detector`, the list gesture and the press queue, and does what the device's main loop
  does with them for one input sample: `step(now, down, x, y)` presents, routes a press to the list or to the hit
  list, turns a tap into `tapHit` and a hold into `hold`, follows Nav hits (`follow` / `go`), fires the way out, and
  returns either nothing, "moved", or "device action" with the `uieng::Hit` (slot, action, payload). It composes the
  frame the same way `loop.h` does (whole frame per step is fine; the meter, not Try it, cares about slices).
- The order of operations must match the device's. The dispatch is split across `device/main.cpp` (press queue,
  tap vs hold), `device/engine_adapter.cpp` (`hookTap`, `hookHold`, `hookListPress`, `takeScroll`, `takeListTap`) and
  `device/v2dev.cpp` `tick` (escape sampling, `takeChanged`, following `nav.screen` into `runner.follow`). The builder
  reads all three, mirrors them, and writes down any place where it cannot.
- Nav hits go through the real v1 router (`ui/router.h`, `ui/nav.h`; already host-tested by `sim/test_router.cpp`
  and used in `sim/test_v2_runner.cpp`), then `follow` as `v2dev::tick` does. No re-implemented hit-to-screen table.
- "Moved" vs "device action" (designer's call): after a step, if `runner.screen()` or the active theme changed, or
  the router changed `nav.screen`, it moved (this covers alert.test, FLEET SETTINGS, list-row taps that open Detail,
  picker folder steps). Otherwise a returned hit is a device action and goes to the note table. `takeUse` and
  `takeScroll` are drained every step so the runner never waits on them (a picker USE is announced).
- `v1Chrome` is always false in Try it (2.0 is Waveshare only; the wasm has no v1 chrome), and `setIdlePeriod(0)`.
- The scene is `v2sample::demo(palette)` (the same set the canvas draws), static: no scan rows arrive, so Scan shows
  its sample state, and that is fine.
- Host test `sim/test_v2_tryit.cpp` (in `sim/Makefile`, ASan/UBSan): on the built-in theme and the example theme,
  scripted inputs reach the same screens the runner reaches in the existing runner/gesture tests (tap to menu, menu to
  each screen, back, list drag scrolls, list row tap, hold opens the ring then the built-in menu at 3 s, a settings tap
  reports a device action and does not move). Tests first, RED shown.
- Bridge exports in `bridge_v2.cpp` (names are the builder's): try-it begin (start screen, chosen palette and sample
  set), step (now, down, x, y → result code), the frame (RGB565 480x320), current screen index, last hit's slot /
  action / payload, back, restart, end. The runner uses the same loaded theme and builtin as everything else; any
  edit or load ends Try it.

### JS

- `web/designer/v2/js/tryit.js`: the mode (switch, rAF loop that stops on Edit and on `visibilitychange` hidden,
  pointer events with capture so a drag leaving the canvas still lifts), the strip, and the device-note table
  (pure, unit-tested: every slot/action the runner can return maps to a line or the fallback).
- `checks.js`: pure table builder from the load result and the meter results (unit-tested), plus its DOM.
- Install allow list (designer's call): v1's `isAllowedCommand` and its regexes only accept v1 pack files, so
  `v2install.js` has its own exact allow list mirroring `device/sdcmd.h`'s format-2 paths (`/themes/<f>/theme.json`,
  `screens/<id>.json`, `sets/<id>.json`, `art/<f>.art`, `fonts/<f>.fnt`, and `/themes/v2.txt`) with the loader's
  id and file-name rules, same commands only (`SDLS /themes`, `SDPUT`, `D`, `END`, `ABORT`). v1's list and tests stay
  untouched. `_fakedevice.mjs` learns the format-2 paths and limits from `sdcmd.h` (v1 cases keep passing).
- Time limits (designer's call): per file, the device's own formula (`sdcmd.h` `totalMsFor(size)`) less a margin;
  overall, their sum. The device's 10 s idle abort means the page never pauses mid-file.
- Overwrite (designer's call): installing into an existing folder warns that files the new theme no longer uses stay
  on the card (the page cannot delete) but are ignored, since the loader reads only what `theme.json` lists; the
  author can pick a new folder name instead. Install always selects the theme it just wrote (that is the point).
- Tests are `web/designer/test/v2-*.test.mjs` (a v1 `checks.test.mjs` exists already).
- `v2install.js`: pure step planner (file order, `v2.txt` last, folder check, time budget; unit-tested) and the serial
  run tested against `web/designer/test/_fakedevice.mjs` (success, overwrite prompt, a chunk retry, cancel, timeout,
  a refused command never sent).
- `index.html` / `viewer.js`: the Edit / Try it switch, the strip, the Example button, the Install button, the checks
  table. Layout stays within the (c1) three-column page; nothing new below the fold.

## Constraints

- No `ui/` change that reaches the firmware; `ui/v2/tryit.h` is host/wasm only. Therefore no hardware gate for code,
  only the stage's install check (goal 6).
- `npm test` and `make -C sim test` stay green; render parity goldens unchanged.
- Web Serial is Chromium-only: the Install button explains that where it is missing, as v1 does.
- Waveshare is the target board (2.0 is Waveshare only): the port filter is `ESP_NATIVE_USB` from `usbinstall.js`
  (no board selector on the v2 page).

## Left to the builder

- Export names, result codes, the device-note wording (plain, no jargon), strip and table styling.
- Where in the side column the checks table sits (keep everything visible without long scrolling, per the owner's
  (c1) layout feedback).
- Whether Try it composes per step or only when the runner marks a frame.

## Verification

- `make -C sim test` (with the new `test_v2_tryit`), `npm test` (new tests above), both run by the implementer.
- One final Opus whole-branch review; owner checks Try it, checks and Example in the browser; goal 6 on the board
  before merge.
