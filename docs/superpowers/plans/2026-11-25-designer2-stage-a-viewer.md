# Designer 2.0 stage (a): the viewer. Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A local web page that opens a format-2 theme (folder, zip or the built-in), shows every screen drawn by the
device's own code with sample data, the device loader's verdict, and a speed meter per screen with its budget.

**Architecture:** `ui/v2` is compiled into the designer's existing wasm module next to v1 (`uv2_*` exports added, v1
exports unchanged). Sample scenes come from the sim fixtures, screens are drawn through the device runner's loop
(moved from `sim/v2_loop.h` to `ui/v2/loop.h`), the meter weights the pixels the loop composes by block type and
compares with the built-in theme. Native tests and node tests share one loader case corpus and one goldens file, so
the browser and the device can never disagree silently. The page is `web/designer/v2/`, plain ES modules.

**Tech Stack:** C++17 (integer only in `ui/v2`), emscripten 6.0.11 (pinned), node test runner (`npm test`), plain ES
modules, no framework.

**Spec:** `docs/superpowers/specs/2026-11-25-designer2-design.md` (approved 2026-11-25). Read its "Stage (a)",
"The bridge", "Verdict parity" and "The meter (v2)" parts before any task.

## Global Constraints

- Work in `git worktree add .worktrees/designer2-a -b designer2-a`; merge to `main` only when the owner says so.
- Commits: `Em3ritus <152051018+Em3ritus@users.noreply.github.com>`, one trailer `Co-Authored-By: Claude <noreply@anthropic.com>`,
  no model name, no `Claude-Session:` line. Never push.
- The designer never re-implements a device rule. Any verdict is `v2theme::load`'s; any pixel is the runner's.
- `ui/v2` stays integer-only (`make -C sim v2-nofloat-check`). New host/wasm-only headers in `ui/v2` say so in their
  first comment, as `ui/meter.h` does.
- `make -C sim test` and `npm test` green at the end of every task; tests first, show RED before GREEN.
- Run tests as `make X && ./X`; show `git diff --stat` before claiming a file changed.
- v1 designer behaviour unchanged: `createUvPreview`, every existing export and every existing node test untouched.
- No firmware source changes in this stage. Task 8 still runs the firmware builds to prove that.
- Never write the owner's home path into a tracked file (`git grep -nE "/home/[a-z]+"` empty).
- Budgets (spec): engine screen entry ≤ built-in same-engine entry × 115/100; plain screen entry ≤ max built-in
  entry × 115/100; amber when cost > budget × 90/100; red when over.

## Review Focus

1. **A zip whose theme sits one folder down** (`mytheme/theme.json`) or a picked folder with stray files
   (`.DS_Store`, `README.md`): the viewer finds the theme root and feeds the loader only theme paths. Test in Task 7.
2. **A huge or over-cap file** (a 50 MB `.art`): the page must not copy it whole into wasm; the loader still gives
   its own "too big" reason. Test in Task 5 (the `size` argument) and Task 7.
3. **Loading a second theme after a first** (accepted then refused, or two different themes): no screen, block or
   meter number from the first one survives. Test in Task 5.
4. **A refused theme**: the reason shows, no screen list, no canvas draw, no crash; then a good theme works. Test in
   Task 7.
5. **Palette switch** re-renders every screen with the same verdict and meter. Test in Task 5.

---

### Task 1: One copy of the runner loop, one v2 source list

**Files:**
- Move: `sim/v2_loop.h` → `ui/v2/loop.h` (`git mv`), update its 7 includers in `sim/` and the Makefile deps.
- Modify: `sim/Makefile` (add `V2_SRC := $(sort $(wildcard ../ui/v2/*.cpp))`)
- Modify: `tools/build-designer-wasm.sh` (add V2_SRC to SRC; add `-I$(ROOT)` to CXXFLAGS)
- Test: `web/designer/test/v2-build.test.mjs`

**Interfaces:**
- Produces: `#include "ui/v2/loop.h"` (namespace `v2loop` unchanged: `W`, `H`, `Frame`, `Stats`, `Mirror`, `run(...)`);
  Make variable `V2_SRC` in `sim/Makefile`.

- [ ] **Step 1:** Write `v2-build.test.mjs`: it reads `sim/Makefile` through `make -s -C sim --eval 'p: ; @echo $(V2_SRC)' p`
  and asserts the list equals `ls ui/v2/*.cpp`; it loads `web/designer/wasm/uv_preview.js` and asserts every v1 export
  the current tests use still exists. Run `npm test`: FAIL (no V2_SRC).
- [ ] **Step 2:** Add `V2_SRC`; `git mv` the loop header and fix includes (`#include "../ui/v2/loop.h"`); add V2_SRC to
  the wasm source list. `ui/v2/loop.h` first line: host and wasm only, never compiled into the firmware.
- [ ] **Step 3:** `make -C sim test` and `make -C sim bench` build (bench numbers not compared); `tools/build-designer-wasm.sh && npm test` PASS.
  Record the wasm size before/after in the commit message.
- [ ] **Step 4:** Commit `build(designer2): ui/v2 in the designer wasm; one runner loop`.

### Task 2: Sample scenes and the screen view

**Files:**
- Create: `sim/v2_samples.h` (fixtures assembled into one sample set)
- Create: `ui/v2/view.h` (host/wasm only: draw one screen of a theme through the runner)
- Test: `sim/test_v2_view.cpp` (add to `TESTS`)

**Interfaces:**
- Consumes: `v2loop::run`, `v2run::Runner::{begin, go, present}`, fixtures `scanfix::demo`, `codfix::demo`,
  `domfix::demo`, `menfix::demo`, `mshfix::demo`, `omnfix::demo`, `echfix::demo`, `atnfix::demo`, `aspfix::demo`,
  `detfix::demo`, `flsfix::demo` (as `sim/test_v2_pixels.cpp` `withScene` uses them).
- Produces:
  - `namespace v2sample { struct Set; Set demo(uint8_t palette, uint32_t now = 5000); v2data::Ctx ctx(const Set&, int engine); }`.
    `Set` owns one scene of every engine kind plus the chrome. `ctx(set, engine)` fills `Ctx` the way the device's
    `Live::ctx()` (`device/v2dev.cpp:44`: chrome, every scene, omenOffset; the runner adds picker and context) does for a screen of that engine (`engine` = `ScreenKind`, or -1 for a plain
    screen); read that function and copy its rules, do not invent them.
  - `namespace v2view { bool draw(const v2theme::Theme& t, const v2theme::Theme& builtin, int screen, const v2sample::Set& s, uint16_t* fb480x320); }`
    Runner begin(&t, &builtin), go(screen), `v2loop::run` until the first frame finishes; copies the mirror. false: bad screen.

- [ ] **Step 1:** Test `view_draws_every_builtin_screen`: for each of the built-in theme's 12 screens, `draw` returns
  true, and the frame is not a single colour. Test `view_is_deterministic`: two draws of each screen are byte-equal.
  Test `view_scan_matches_compose`: the Scan frame equals `v2draw::compose` over the panel with the same scene (the
  spike's path, hash 823f096f on palette 0). Run: FAIL (no headers).
- [ ] **Step 2:** Implement both headers.
- [ ] **Step 3:** `make -C sim test_v2_view && ./sim/test_v2_view` PASS; `make -C sim test` PASS.
- [ ] **Step 4:** Commit `feat(designer2): sample scenes and v2view::draw`.

### Task 3: The v2 meter

**Files:**
- Create: `ui/v2/meter.h` (host/wasm only)
- Create: `sim/bench_v2_weights.cpp` (writes `ui/v2/meter_weights.inc`; add to `bench`, not to `test`)
- Create: `ui/v2/meter_weights.inc` (generated, checked in)
- Test: `sim/test_v2_meter.cpp` (add to `TESTS`)

**Interfaces:**
- Consumes: `v2view`/`v2loop` (Task 2), `v2sample::demo`.
- Produces:
  - `namespace v2meter { constexpr int PASSES = 120, STEP_MS = 100, BUDGET_PCT = 115, AMBER_PCT = 90;
    struct Cost { uint32_t entry, slow; }; enum Status { GREEN, AMBER, RED };
    Cost run(const v2theme::Theme& t, const v2theme::Theme& builtin, int screen, uint8_t palette);
    struct Budget { uint32_t entry, slow; }; Budget budget(const v2theme::Theme& builtin, int engine, uint8_t palette);
    Status judge(const Cost&, const Budget&); }`
  - `run`: `PASSES` presents through `v2loop::run`; the scene is `v2sample::demo(palette, 5000 + k*STEP_MS)` at pass
    k (so Scan moves and clocks tick). Each finished frame's cost = for every region, its area × `kWeightBg` plus,
    for every block of the screen, the area of (block rect ∩ region) × `kWeight[block.type]`, divided by 1000.
    `entry` = frame 0's cost; `slow` = the largest cost of frames 1..end.
  - `budget(builtin, engine, palette)`: `entry` = engine ≥ 0 ? built-in screen of that engine's entry : max over
    built-in screens' entry; `slow` = max over every built-in screen's slow (author's call below); both × BUDGET_PCT / 100.
  - `judge`: RED if either cost > its budget; AMBER if either > budget × AMBER_PCT / 100; else GREEN.
  - `meter_weights.inc`: `constexpr uint16_t kWeight[B_TOUCHPAD + 1] = {...};` (indexed by `BlockType`; `B_COUNT` is the count-tile block, not a size; a type the built-in does not use gets the largest measured weight); `constexpr uint16_t kWeightBg = ...;`
    (1000 = a text block's host cost per pixel).
- Author's call (in the commit message and the stage report): the slow-frame budget is the built-in theme's most
  expensive slow frame +15% for every screen, because most built-in screens are static (slow ≈ 0), so their own
  +15% would forbid any animation the format allows; that ceiling is the parent spec's rule for new screens.

- [ ] **Step 1:** `bench_v2_weights`: for each block type that the built-in theme uses, a one-screen theme made of
  that type's first built-in block alone, composed by `v2draw::compose` 200 times; host ns per pixel normalised to
  text = 1000; the background weight from an empty screen. It writes the `.inc`. Run it, check the file in.
- [ ] **Step 2:** Tests: `meter_deterministic` (two runs equal); `builtin_is_green` (every built-in screen judges
  GREEN against its own budget, ratio exactly 100% for entry); `heavier_is_red` (the built-in Scan with its radar
  block duplicated three times over the list area judges RED); `plain_screen_uses_ceiling` (a plain screen's budget
  entry = max built-in entry × 115/100). Run: FAIL.
- [ ] **Step 3:** Implement `ui/v2/meter.h`. Integer only.
- [ ] **Step 4:** `make -C sim test_v2_meter && ./sim/test_v2_meter` PASS; `make -C sim test` PASS.
- [ ] **Step 5:** Commit `feat(designer2): v2 meter, budgets relative to the built-in theme`.

### Task 4: Loader case corpus and render goldens (native side)

**Files:**
- Create: `sim/v2_cases/base/` (the minimum theme from `sim/v2_min_fixture.h`, as files) and `sim/v2_cases/<case>/`
- Create: `sim/v2_cases/README.md` (format; case → `loader.cpp` refusal it covers)
- Create: `sim/test_v2_cases.cpp` (add to `TESTS`)
- Create: `sim/v2_goldens.cpp` (tool: prints the goldens; `--check FILE` compares) and `sim/v2_goldens.json`
- Modify: `sim/Makefile` (`test` runs `./v2_goldens --check v2_goldens.json`; target `v2-goldens` rewrites it)

**Interfaces:**
- Produces:
  - Case format: a case is the `base/` files, overridden by every file in the case folder with the same relative
    path, minus the paths listed one per line in an optional `remove` file; the `expect` file holds one line:
    `ok`, or the exact reason `v2theme::load` gives (no trailing newline significance: compare trimmed).
  - `sim/v2_goldens.json`: `{"palette":0,"themes":{"<theme>":{"<screen id>":{"fnv":"xxxxxxxx","entry":N,"slow":N,"status":"green"}}}}`
    for `builtin` (`ui/v2/builtin/`) and `blocks-demo` (`docs/v2/examples/blocks-demo/`), keys sorted, one screen per line.
    `fnv` = FNV-1a 32 over the 480×320 RGB565 frame bytes (little-endian), as `sim/test_v2_pixels.cpp` `fnv`.

- [ ] **Step 1:** Write the case runner test and at least one `ok` case and one refusal; run: FAIL (no runner).
- [ ] **Step 2:** Implement the runner (reads folders with `<dirent.h>`, serves them through `v2theme::Source`).
- [ ] **Step 3:** Add cases until every `return say(why, ...)` in `ui/v2/loader.cpp` (37 today) has at least one;
  the README maps case → line. Include: an art file over its cap (Review Focus 2), a missing screen file, an
  unreachable screen, a missing engine screen, a 40 px tap.
- [ ] **Step 4:** Write `v2_goldens` (uses `v2view::draw` and `v2meter`); generate `v2_goldens.json`; `--check` exits 1
  on any difference and prints the first. If `blocks-demo` is refused by the loader, stop and report (do not edit the
  example to make it pass without saying so).
- [ ] **Step 5:** `make -C sim test` PASS (includes the cases and the goldens check).
- [ ] **Step 6:** Commit `test(designer2): shared loader case corpus and v2 render goldens`.

### Task 5: The wasm bridge

**Files:**
- Create: `web/designer/wasm/bridge_v2.cpp`
- Modify: `tools/build-designer-wasm.sh` (add it to SRC and the `_uv2_*` names to EXPORTS)
- Test: `web/designer/test/v2-bridge.test.mjs`

**Interfaces:**
- Consumes: `v2theme::load`, `v2builtin::load` (for the builtin reference Theme), `v2view::draw`, `v2meter::*`, `v2sample::demo`.
- Produces (C exports; strings are NUL-terminated, valid until the next call):
  - `void uv2_clear()` — forget every file and the loaded theme.
  - `void uv2_add_file(const char* path, const uint8_t* data, int n, int size)` — `size` is the file's real size;
    `n` may be smaller (JS sends at most 262144 bytes); the `size` callback answers `size`, a read of a file whose
    `n < size` answers -2.
  - `int uv2_load()` — 1 accepted, 0 refused. `const char* uv2_why()`.
  - `int uv2_screen_count()`, `const char* uv2_screen_id(int i)`, `int uv2_screen_engine(int i)` (-1 plain), `int uv2_start()`.
  - `const char* uv2_name()`, `const char* uv2_author()`.
  - `int uv2_palette_count()`, `const char* uv2_palette_name(int p)`.
  - `const uint16_t* uv2_render(int screen, int palette)` — null when nothing is loaded or bad args.
  - `int uv2_meter(int screen, int palette)` — status 0/1/2, -1 bad args; then `uint32_t uv2_meter_value(int k)`:
    k 0 entry, 1 slow, 2 budget entry, 3 budget slow.

- [ ] **Step 1:** Tests (node, against the built wasm): `corpus_parity` (every `sim/v2_cases` case: `uv2_load` and
  `uv2_why` equal `expect`); `goldens_parity` (every screen of both themes: render FNV, meter entry/slow/status equal
  `sim/v2_goldens.json`); `second_load_resets` (load blocks-demo, then a refused case: count 0, render null; then the
  built-in: 12 screens); `palette_switch` (render palette 0 and 1 differ for Scan; verdict and meter status unchanged);
  `oversize_file` (an art file with `size` 50 MB and n 16: refused with the corpus's over-cap reason). Run: FAIL.
- [ ] **Step 2:** Implement the bridge (the spike in `private/agent/notes/designer2-spike/bridge_v2.cpp` is a
  starting point; it is throwaway, do not copy its render path).
- [ ] **Step 3:** `tools/build-designer-wasm.sh && npm test` PASS; `make -C sim test` PASS.
- [ ] **Step 4:** Commit `feat(designer2): uv2 bridge in the designer wasm`.

### Task 6: The built-in theme on the site

**Files:**
- Modify: `tools/assemble-designer.sh` (copy `web/designer/v2/` to `$OUT/v2/` and `ui/v2/builtin/` to `$OUT/v2/builtin/`)
- Test: `web/designer/test/v2-builtin-copy.test.mjs`

**Interfaces:**
- Produces: the site paths `v2/builtin/theme.json`, `v2/builtin/screens/<id>.json`, `v2/builtin/sets/<id>.json`.

- [ ] **Step 1:** Test: assemble into a temp dir; load every file under `v2/builtin/` through the bridge; accepted,
  and each screen's render FNV equals `sim/v2_goldens.json` `builtin`. Run: FAIL.
- [ ] **Step 2:** Update the script. **Step 3:** `npm test` PASS. **Step 4:** Commit `build(designer2): built-in theme JSON in the site`.

### Task 7: The viewer page

**Files:**
- Create: `web/designer/v2/index.html`, `web/designer/v2/v2.css` (on top of `../designer.css`)
- Create: `web/designer/v2/js/files.js`, `web/designer/v2/js/bridge.js`, `web/designer/v2/js/viewer.js`
- Modify: `web/designer/index.html` (one link: "Waveshare 2.0 themes" → `v2/`)
- Test: `web/designer/test/v2-files.test.mjs`, `web/designer/test/v2-viewer.test.mjs`

**Interfaces:**
- Consumes: the `uv2_*` exports; `loadWasm` from `../../js/preview.js`; zip reading (`../../js/zip.js` only writes zips (`makeZip`, `crc32`), so
  add `readZip(bytes) -> Map<string, Uint8Array>` in `files.js` using `DecompressionStream('deflate-raw')`).
- Produces:
  - `files.js`: `themeFiles(entries: Map<string, {bytes: Uint8Array, size: number}>) -> {files: Map, ignored: string[]}`
    — finds the folder holding `theme.json` (root or one level down), keeps only `theme.json`, `screens/*.json`,
    `sets/*.json`, `art/*`, `fonts/*` relative to it, lists the rest as ignored; caps bytes at 262144 keeping `size`.
    `fetchBuiltin(base: string) -> Promise<Map>` reads `theme.json` then the screens and sets it names.
  - `bridge.js`: `createV2(M) -> { load(files) -> {ok, why, name, author, screens: [{id, engine}], start},
    render(i, palette) -> ImageData, meter(i, palette) -> {status: 'green'|'amber'|'red', entry, slow, budgetEntry, budgetSlow},
    palettes() -> string[] }`. RGB565 → RGBA as the v1 `preview.js` does.
  - `viewer.js`: the page: open folder (`<input webkitdirectory>`), open zip, "Built-in" button; a verdict line
    (accepted with name/author, or the refusal reason, shown with `textContent`); screen list (id, engine, start
    marker, meter dot); a 480×320 canvas at 2× CSS size; meter numbers and budgets for the selected screen; palette
    picker; the ignored-files note.
- [ ] **Step 1:** `v2-files.test.mjs`: nested zip root found (Review Focus 1); `.DS_Store` and `README.md` ignored and
  listed; a 50 MB entry kept with `size` 52428800 and 262144 bytes (Review Focus 2). `v2-viewer.test.mjs` (node, no
  DOM, `bridge.js` only): load refused then good (Review Focus 4): first `{ok:false, why}` with no screens, then 12
  screens. Run: FAIL.
- [ ] **Step 2:** Implement `files.js`, `bridge.js`, then `viewer.js` and the page (match the v1 designer's look).
- [ ] **Step 3:** `npm test` PASS. Assemble and serve (`tools/build-designer-wasm.sh && tools/assemble-designer.sh web/dist && python3 -m http.server -d web/dist 8000`);
  open `http://127.0.0.1:8000/designer/v2/` (path per the assemble script) and check by hand: built-in shows 12 screens,
  the example folder loads, a broken theme shows its reason. Put screenshots in `private/renders/` only if asked.
- [ ] **Step 4:** Commit `feat(designer2): read-only v2 viewer`.

### Task 8: Stage check and hand it to the owner

- [ ] **Step 1:** Full checks: `make -C sim test`, `make -C sim regress`, `npm test`; firmware builds
  `~/.platformio/penv/bin/pio run -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator -e ws-c5-35-engine -e ws-c5-35-v2`
  (no firmware source changed; this proves it). `git grep -nE "/home/[a-z]+"` empty.
- [ ] **Step 2:** Whole-branch review (most capable model) with the risks: device/designer verdict drift, v1 designer
  regressions, meter determinism, files.js path handling.
- [ ] **Step 3:** **Host it locally for the owner** (owner's request, 2026-11-25): build, assemble, run
  `python3 -m http.server -d web/dist 8000 --bind 127.0.0.1` in the background, give the owner the URL, and collect
  their tweaks and change requests. Tweaks that change the spec go back through the design; small ones become a
  follow-up task list in the stage report.
- [ ] **Step 4:** Stage report (wasm size, meter weights, the slow-budget call, anything the corpus found), then
  `/handoff`. Merge only on the owner's word.
