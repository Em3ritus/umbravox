# Designer 2.0: build a whole format-2 theme in the browser

Status: approved (2026-11-25). Stage (a) viewer merged; stage (b1) loader draft mode + viewer problem list built on branch `designer2-b1` (hardware gate passed); stage (b2) is split: (b2a) canvas editor (select, move, resize, reorder, delete, duplicate, undo, zip) built on branch `designer2-b2a`, then (b2b) property panel, raw JSON tab, pictures and fonts, autosave. Parent spec: `2026-11-19-v2-theme-engine-design.md` (its
"The designer (2.0)" section is the brief; this document is the how). Format reference: `docs/v2/format.md`.

## Intent

UMBRAVOX 2.0 lets a theme rebuild the whole Waveshare interface as data: its own screens, blocks, navigation,
pictures and fonts. Today the only way to make one is to hand-write JSON and preview it with `sim/v2_png`. The owner's
goal for 2.0 is **full customisation: build an entire new theme from nothing in the browser**, with nothing on the
device that a user could not have made in the designer. Alerts (new alert screens, user-invented rites) were deferred
until this designer is live so they do not hold it up (Engram `umbravox/decision/designer2-before-alerts`); the
designer must leave room for them.

Who it is for: theme authors (the owner first, then the community gallery). They know the device, not the JSON.

## Goals

- Start from the built-in theme, from another theme's folder or zip, or from a blank theme, and end with a theme the
  device accepts, on the card, selected.
- See every screen drawn by the device's own code with sample data, while editing.
- Edit everything the format can express: screens (add, duplicate, delete, rename, start screen, menu screen,
  background, engine), sets, blocks of every type and every key, row templates, modes (`when`), taps and holds,
  pictures and fonts.
- Know before downloading whether the device will take it (the loader's own verdict) and whether it is fast enough
  (the meter, per screen).
- Tap through the theme in the preview ("try it") as on the device.
- Download a zip, or install over USB (card stays in the board) and select it.

## Non-goals

- Alerts and rites (next feature, after this one is live). The v1 designer keeps the v1 alert cards.
- The CYD and v1 packs: the v1 designer stays as it is, at its own entry, untouched except for shared modules.
- Scripting, expressions, animation timelines (the format has none).
- Publishing to the community gallery (stage 8 pipeline). Hosting on GitHub Pages before 2.0 ships: no push until
  2.0 is done, so the designer runs locally (`python3 -m http.server -d web/dist`) until then.
- Converting v1 layout packs into format-2 themes.

## Anti-goals (a failure even if it works)

- **The designer deciding anything the device decides.** No rule (limits, rects, taps, reachability, colours) is
  written twice. (The v2 loader has no contrast check today; v1's `ui/contrast.h` is v1-only. Contrast is not part
  of this work; alert words get theirs with the alerts feature.) Every verdict is the device loader's, run in wasm; every pixel is the device's
  compose. If the designer and the device ever disagree, that is a bug in the bridge, never a second rule set.
- A theme the designer approves that the device refuses, or that draws slower on the board than the meter said.
- An editor that silently changes a hand-written theme on load-then-save (reordering is fine; dropping keys or
  changing meaning is not).
- Losing an author's work (closing the tab, a refused import, a crash in wasm).

## Constraints

- The format, limits and engine are fixed by `docs/v2/format.md` and `ui/v2/limits.h`. The designer adds no
  format keys. If it needs one (it should not), that is a firmware change through the normal stage process.
- `ui/v2` is integer-only and host-tested (`make -C sim test`). The spike (2026-11-25, Engram "Designer 2.0 spike")
  compiled every `ui/v2/*.cpp` with the pinned emscripten (6.0.11) with no errors. The wasm frame for the built-in
  Scan matched the native frame byte for byte (FNV 823f096f). Load + verdict took 1.3 ms and a full-screen
  compose 1.3 ms. Spike sources: `private/agent/notes/designer2-spike/`.
- The existing site is plain ES modules with no framework and no bundler, tested with node (`npm test`). The wasm
  build reads its source list from `sim/Makefile`, so the preview never gains code the simulator does not test.
- Speed: the board has no FPU. The parent spec's budget stands: a built-in screen may cost its built-in cost +15%; a
  new screen may cost the most expensive built-in screen's slow frame +15%. Over budget: no download. Device timings
  are only comparable within one session on one board state (lesson 2026-11-25), so the meter's fit is measured
  once, under a written, pinned setup.
- Touch is resistive: 44 px taps (the loader enforces it).
- **What "from nothing" means under the format.** Every theme has exactly one screen for each of the 11 engine ids
  (scan, domain, codex, menu, mesh, omens, echoes, attune, aspect, detail, files): they stand for device features,
  so they cannot be added, duplicated or deleted, only rebuilt (their blocks, background, look, taps are the
  author's). Every screen holds at least one block and is reachable from the start screen; Detail is reached only
  through a list's `open` rows. An author adds up to 21 plain screens of their own. "Blank" is the smallest theme the
  loader accepts: the 11 engine screens, each with the fewest blocks that make it valid and reachable (the shape of
  `sim/v2_min_fixture.h`), in plain boxes and text.
- **Colours come from the device's active palette.** Role colours (`void`, `ice`, ...) resolve through whichever
  palette the board has selected; a theme has no palette key. The preview has a palette picker over the built-in
  palettes (default: the board's default palette); the meter and all parity tests run on the default palette.

## Approaches considered

1. **A separate v2 entry in the same site, sharing modules (picked).** `web/designer/v2/` (its own `index.html` and
   `js/`), reusing the v1 designer's pure modules that are not v1-specific: `zip.js`, `usbinstall.js`,
   `artfmt.js`, `fontfmt.js`, `boards.js`, the wasm loader pattern in `preview.js`, `gate.js`'s shape. One wasm
   module carries both engines (the spike's combined build was 288 KB). Trade-off: two entry pages to keep
   consistent in look; in return v1 stays untouched for the CYD and v2 has no v1 state in its way.
2. **A v2 mode inside today's `app.js`.** One page, one URL. Rejected: `app.js` (1190 lines) is built around one v1
   pack's state (palette, emblem, clip, sounds, layout pieces). Threading a second, very different model through it
   risks the v1 designer, which the CYD still needs.
3. **A new app on a framework (React or similar) with a bundler.** Faster for a large editor UI. Rejected: it adds a
   build step and a dependency tree to a site that has none, and the canvas editor needs only a modest amount of
   DOM. If plain modules prove too painful in stage (b), revisit then, with numbers.

## The design

### Shape of the work: four stages, each usable on its own

**(a) Viewer.** Open a theme (folder, zip, or the built-in), see every screen drawn by the device code with sample
data, the loader's verdict (or its one-line refusal), and the meter per screen. Nothing editable yet. This stage
builds the v2 bridge, the sample-data feed and the v2 meter, which everything later stands on.

**(b) Edit and download.** First the loader's draft mode (below, a firmware change with its hardware gate). Then canvas editing of existing screens: select, move, resize (snap to 4 px and to other
blocks' edges, guides), z-order, delete, duplicate, a property panel for every key of every block type, pictures and
fonts imported (re-using the v1 encoders). Download a zip that `tools/sdput.py put` and the device accept. Undo/redo;
autosave in the browser.

**(c) Build from nothing.** Blank theme; screens panel (plain screens: add, duplicate, delete, rename; any screen:
start, menu, background; engine screens are fixed, see Constraints); sets and includes; block palette with every type; lists and row templates; modes; taps and holds with an
action picker that only offers screens that exist; the navigation map (screens as boxes, taps as arrows,
unreachable screens flagged from the loader's verdict). This is the stage that meets the owner's 2.0 goal.

**(d) Try it, checks, starting points, install.** Try-it mode (the device's runner in wasm: taps, holds, back,
menu, modes, lists scrolling on sample data); a checks panel collecting the verdict and meter per screen in one
place; starting points (built-in, blank, the example in `docs/v2/examples/`); USB install with folder upload and
selection (writing `/themes/v2.txt`), after which the author restarts the board (see Files and install).

### The bridge (`web/designer/wasm/`)

- One wasm module built by `tools/build-designer-wasm.sh` (still `createUvPreview` / `uv_preview.*`, every v1 export
  unchanged, so the v1 designer and `tools/assemble-designer.sh` keep working): today's v1 sources, plus every
  `ui/v2/*.cpp`, plus a new `bridge_v2.cpp` beside `bridge.cpp` adding `uv2_*` exports. The v2 source list must come from `sim/Makefile` like the v1 list (add a
  `V2_SRC` variable there that the v2 tests also use), so the simulator and the preview can never compile different
  v2 code.
- The theme reaches the loader as files: JS fills an in-memory map of theme-relative paths
  (`theme.json`, `screens/<id>.json`, `sets/<id>.json`, `art/<f>.art`, `fonts/<f>.fnt`) and the bridge serves them
  through `v2theme::Source` (read and size callbacks, the spike's shape). The designer edits a JS model and
  serialises it to these files before every load; it never sends the loader anything the device would not read.
- Calls (names are the builder's): clear/add file, load (verdict + one-line reason), theme summary (screens, block
  counts), render screen *i* (RGB565 480x320) with a chosen sample scene and mode set, hit list of screen *i* (the
  runner's tap rects, for selection and try-it), meter of screen *i*, and the try-it runner (present, tap at x,y,
  hold, current screen).
- Sample data: the sim fixtures (`sim/*_fixture.h` and `sim/v2_*_fixture.h`), as the parent spec says, assembled
  by the bridge into one sample scene set (every engine scene, a picker folder list, a screen context with a
  selected row so Detail and `selected.*` have data). Where the sim has no fixture for something a screen reads, the
  bridge adds one in a sim header (so host tests can use it too), never in JS. Several named sample sets where useful
  (an empty list, a full list, a long name), so authors see the edge cases.
- Starting from the built-in: the site carries `ui/v2/builtin/` (the JSON sources of the generated `.inc`), copied
  by `tools/assemble-designer.sh`; a node test checks the copy loads to the same Theme as `v2builtin::load`.
- Assets: art and fonts are read through `size` + `read` like the device, so the caps and the 25600 px animation
  rule are the loader's.

### Drafts: the loader's draft mode (owner's call, 2026-11-25)

A theme being built is refused most of the time (a screen not linked yet, an empty screen, a 40 px button). Today
`v2theme::load` stops at the first problem, returns one line, and leaves no drawable Theme. So the shared loader
gains a **draft mode**, used only by the designer:

- Strict mode is today's `load`, unchanged in behaviour: the device calls only it, and its verdict and reason for
  every existing case stay byte-identical (the C++ loader tests and the case corpus prove it).
- Draft mode checks the same rules in the same code and, instead of stopping, records every problem as
  `{file, screen, block index, key, reason}` (the reason is the exact line strict mode would give), up to a fixed
  count, and still fills the Theme with everything that can be drawn: a block that breaks a per-block rule is left
  out (and listed); graph-level problems (unreachable screens, a missing engine screen, an empty screen) are listed
  without dropping anything. Every unreachable screen is listed, not just the first.
- A theme is downloadable only when strict mode accepts it; draft mode never decides that.
- It is a change to `ui/v2/loader.cpp`, so it goes through the normal firmware process at the start of stage (b):
  tests first, `make -C sim test`, the four firmware builds, and the Waveshare hardware gate (bootprobe; no change in
  boot heap or scan frame time beyond noise). The cost on the device is flash only; nothing on the device calls
  draft mode. If the shape of the code makes the strict path slower or bigger in RAM, that is a stop-and-ask.
- The designer shows each problem on its block (outline + the reason on that field), lists them in the checks
  panel, and flags every unreachable screen on the navigation map.

### Verdict parity

- A shared case corpus: today `sim/test_v2_loader.cpp` builds its ~470 cases in C++. Stage (a) adds a data corpus
  (`sim/v2_cases/`: each case a small theme folder or an edit of the minimum fixture, plus its expected verdict and
  reason) that a native test and a node test both run, so a refused case refuses with the same reason in both.
  The C++ cases stay; the corpus covers each refusal reason at least once.
- Render parity: new goldens (frame hashes per screen, default palette, named sample set) generated natively by a
  sim tool and checked in; the wasm frames must equal them. Covers the built-in theme's 12 screens and the
  `docs/v2/examples/` theme. (The existing `sim/engine_pixels.inc` hashes are v1-engine goldens and stay as they are.)
- The designer gates download and install on the wasm loader accepting the exact bytes it is about to write.

### The meter (v2)

- The v1 meter (`ui/meter.h`) replays only v1's Scan. A v2 meter runs a screen through the runner's loop exactly as
  `sim/v2_loop.h` does (present, regions, slices) for a fixed number of passes over a sample feed that changes like
  the board's (scan rows arriving, a list scrolling), and counts pixels composed and pushed per frame.
- **The gate is relative, so it needs no board calibration.** Both budgets are the built-in theme's own cost +15%,
  so the meter compares a screen's counted cost with the built-in's, both counted the same way in wasm. Budget per
  screen: an engine screen gets the built-in's same engine screen's cost +15%; a plain screen gets the most expensive
  built-in screen's slow frame +15%. Green / amber (within 10% of the budget) / red (over: no download). The cost unit
  is composed pixels weighted per block type (a radar pixel is dearer than a text pixel); the weights come from the
  sim benches (`make -C sim bench`, host-relative), not from the board.
- Milliseconds are shown only once a board fit exists. Measuring one needs a way to hold the board on any screen
  with sample data (today FRAMELOG and `tools/meterprobe.py` cover only Scan), i.e. firmware work; that is a later,
  separate item, not part of these four stages.
- Stage (d)'s hardware check confirms the relative gate: a designer-made theme with one screen near its budget,
  timed on the board in one session against the built-in theme, lands within its budget.
- The meter shares one loop with the sim's benches (move `v2_loop.h` into `ui/v2/` or make the meter include it), so
  the benches and the meter cannot drift.

### The editor model (JS)

- The model is the theme's own JSON, parsed (manifest, screens, sets, art and font bytes), with the designer's
  per-block metadata (selection, lock) kept outside it. Editing changes the JSON; nothing is generated from a
  parallel structure. Load-then-save of a hand-written theme keeps every key and value (key order may change).
- Every edit re-serialises the touched files and re-runs the wasm load; at these sizes (1.3 ms load, 1.3 ms compose
  in the spike) that is fast enough to do on every drag end, and on every drag frame for the moved block's screen.
- Property panel fields come from one table per block type (key, kind, range, help) checked in node tests against
  `docs/v2/format.md`'s tables. The loader stays the judge: the table only shapes the input, and a value the panel
  allows but the loader refuses shows the loader's reason on that field.
- A raw JSON tab per screen and set, for authors who want it, edited through the same load (a refused file keeps
  the last good model and shows the reason).
- Sets: a block that came from an `include` is shown as part of its set; editing it edits the set (every screen
  that includes it changes, and the panel says so). "Detach" copies the set's blocks into this screen in place of
  the include.
- Try-it runs the device runner on real time (driven by `requestAnimationFrame`, `now` in ms since try-it began),
  with mouse down/move/up as the finger, so holds, list drags and the firmware's way-out hold (ring after 1 s,
  built-in menu at 3 s) behave as on the board. The meter never uses real time.

### Files and install

- Download: a zip of the theme folder (`theme.json`, `screens/`, `sets/`, `art/`, `fonts/`), names checked with the
  same rules `tools/sdput.py` and `device/sdcmd.h` apply; unzipped, `tools/sdput.py put <folder>` accepts it.
- USB install keeps the serial-console security rule (`web/designer/js/usbinstall.js`: the page sends only
  `SDLS /themes`, `SDPUT`, `D`, `END`, `ABORT`; never delete or restart). A new `v2install.js` reuses the protocol
  pieces (`putSteps`, `parseReply`, `wrapWebSerial`, `isAllowedCommand`) and sends the folder's files (subfolders
  first, `theme.json` last, as `sdput.py`), then selects the theme by writing `/themes/v2.txt` with `SDPUT` (the
  same atomic file the device's THEMES > USE writes). It then tells the author to restart the board (reset button
  or power). v1's `plan.js` tables (a0.art, layout.json) are not used. It accounts for the board resetting when the
  port opens (`docs/lessons.md` #8: wait for boot) and sizes its time limit from the bytes to send (a theme with
  full art is several MB, far past v1's 110 s cap).
- Autosave: the current theme in IndexedDB, restored on load, with "start over" behind a confirm.

### Where it lives

- `web/designer/v2/index.html`, `web/designer/v2/js/*.js`, tests in `web/designer/test/v2-*.test.mjs` (run by the
  existing `npm test`). `tools/assemble-designer.sh` copies it to `web/dist/designer/v2/`. The v1 entry gets one
  link to the v2 designer ("Waveshare 2.0 themes").
- Feature work in worktrees per stage (`.worktrees/designer2-a` ...), merged when the stage's tests pass, as the
  engine stages were.

## Testing

- Host: `make -C sim test` stays green; any shared code moved into `ui/v2/` keeps its tests.
- Designer: `npm test` (node + the built wasm): verdict parity, render parity hashes, meter replay determinism, the
  property tables vs the format doc, zip contents, USB install against `_fakedevice.mjs`, load-then-save round trip
  of the built-in theme and the example theme (byte-equal after normalising key order).
- Hardware: stage (a) measures the meter fit on the Waveshare; stage (d) installs a designer-made theme over USB and
  boots it (bootprobe 12/12, owner looks at it).

## Left to the builder

- Exact bridge function names and signatures; how sample scenes are chosen and named.
- Snap and guide details, keyboard shortcuts, the panel layout and styling (match the v1 designer's look).
- How many passes the meter runs and what its feed changes per pass (it must be deterministic).
- Where `v2_loop.h` ends up, as long as the sim benches and the meter use one copy.

## Author's calls (flag any that are wrong)

- (Owner's call, not mine: the loader gets a draft mode; see Drafts.)
- Separate v2 entry in the same site, sharing modules; one wasm module for both engines, v1 exports unchanged.
- Four stages in the order viewer, edit, build from nothing, try-it/install; each merges on its own.
- The meter blocks download when red (as the parent spec says); amber only warns. The gate is relative to the
  built-in theme in block-weighted pixels, so no board calibration is needed now; milliseconds come later.
- Raw JSON tab included in stage (b).
- Local-only until 2.0 ships (follows the no-push rule).
- USB install keeps the no-restart security rule: it selects the theme, the author restarts the board.
- Preview palette picker over the built-in palettes; tests and meter on the default palette.
- Blank = the smallest valid theme (11 engine screens, minimal blocks); engine screens cannot be added or deleted.
- Editing a block from a set edits the set; "detach" copies it into the screen.
- A data corpus of loader cases shared by native and node tests; new render goldens for v2.
