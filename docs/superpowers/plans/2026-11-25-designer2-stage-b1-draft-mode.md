# Designer 2.0 stage (b1): the loader's draft mode — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The shared v2 loader gains a draft mode that lists every problem in a theme and still fills a drawable Theme; the viewer shows that list and draws a refused theme's screens.

**Architecture:** `v2theme::load` (strict, the device's only entry) and a new `v2theme::loadDraft` share one internal `loadImpl(..., Draft* d)`. Every rule stays where it is and still fails through `say()`; draft mode adds *catch points* (manifest key loop, file key loop, block item loop, per-screen rules, the graph checks) that record the reason and recover instead of returning. Strict passes `d == nullptr` and runs the same code as today. Stage (b) of the design is split: (b1) is this plan; (b2), the canvas editor, gets its own plan once b1 is merged.

**Tech Stack:** C++17 (integer-only `ui/v2`), host tests in `sim/` (ASan/UBSan), emscripten wasm bridge, plain ES modules + node tests.

**Spec:** `docs/superpowers/specs/2026-11-25-designer2-design.md` (sections "Drafts: the loader's draft mode", "Verdict parity", "The bridge").

## Global Constraints

- Strict mode is today's `load`, unchanged in behaviour: its verdict and reason for every existing case stay byte-identical (the C++ loader tests and the case corpus prove it).
- A theme is downloadable only when strict mode accepts it; draft mode never decides that.
- Nothing on the device calls draft mode. If the strict path gets slower or bigger in RAM, stop and ask the owner.
- No rule is written twice: draft mode reports the loader's own reasons, never a JS or bridge-side rule.
- `ui/v2` stays integer-only; no heap in the loader; `Draft` is caller-owned (static in the bridge and tests).
- Worktree `.worktrees/designer2-b1` (branch `designer2-b1` from main). Copy `private/baseline` into it before `make -C sim regress`.
- Host tests: always `make -C sim -j$(nproc) test` in the foreground (serial takes over an hour).
- Commits: `Em3ritus <152051018+Em3ritus@users.noreply.github.com>`, one trailer `Co-Authored-By: Claude <noreply@anthropic.com>`. No push.

## Decisions taken here (owner may overrule)

1. **What draft mode drops vs keeps.** A block that fails a parse rule (`parseBlock`/`blockKey`: keys, values, sizes, includes) or a per-block engine rule (`engineRules`: map off the domain screen, a second radar, ...) is left out of the Theme and listed. Tap and navigation rules (`tapRules`: 44 px taps, open needs a list, too many taps), a duplicate or missing engine screen, an empty screen and unreachable screens are listed and nothing is dropped. Reason: the tap rules are what an author fixes by dragging; hiding the block would hide the thing being fixed.
2. **A bad child drops its whole group** (recovery is at the top-level item of the file's `blocks` array).
3. **Problem location** is the file plus the top-level item index in that file's `blocks` array (and the child index inside a group), not the Theme's block index: that is what the editor's model has. A problem in a set's block found while checking a screen points at the screen's `include` item.
4. **Assets in draft mode:** after `loadDraft`, the bridge runs `v2assets::load` as the device does; if it refuses, its reason is added as a problem and the screens are drawn with no pictures or fonts loaded.

## File Structure

- `ui/v2/theme.h` — add `Problem`, `Origin`, `Draft`, `kMaxProblems`, `loadDraft`.
- `ui/v2/loader.cpp` — `loadImpl` with catch points; `engineRules` / `tapRules` split into per-block + totals; `dropBlock`.
- `ui/v2/nav.h` — `reachable(t, seen)` shared by `unreachable()` and draft mode.
- `sim/test_v2_loader.cpp` — the draft invariant in `run()`; new `draft_*` tests.
- `sim/test_v2_cases.cpp`, `web/designer/wasm/bridge_v2.cpp` — a zero-byte file reads as missing (as `device/v2dev.cpp:62`); assets always loaded (as the device).
- `sim/v2_cases/file-zero-bytes/` — new corpus case.
- `web/designer/wasm/bridge_v2.cpp`, `web/designer/v2/js/bridge.js`, `viewer.js`, `index.html`, `v2.css` — draft exports and the problem list.
- `web/designer/test/v2-bridge.test.mjs`, `v2-viewer.test.mjs` — node tests.

## Review Focus

1. **Strict path changes behaviour by accident** (a catch point that runs when `d == nullptr`, a reordered check). Expected: every strict reason byte-identical. Pinned by the invariant in Task 2 over every loader test and corpus case.
2. **Rewind leaves debris** after a dropped block: strings, row cells or group indices from the failed block stay in the Theme. Expected: an accepted theme with one extra bad block draws exactly like the theme without it. Test in Task 3 (`draft_dropped_block_leaves_nothing`).
3. **A JSON syntax error inside a block** makes the rewind-and-skip loop spin or read past the file. Expected: one problem, the file's earlier blocks kept, the load ends. Test in Task 3 (`draft_syntax_error_mid_file`).
4. **A theme with hundreds of problems** overruns the list. Expected: 64 problems kept, `more` set, no overrun under ASan. Test in Task 3 (`draft_problem_cap`).
5. **Drawing a draft Theme crashes the compose** (missing menu screen = 255, a picture whose art never loaded, start screen defaulted). Expected: every screen renders. Test in Task 5 (`draft_renders_every_screen`, native under ASan, and the node render).

---

### Task 1: A zero-byte file is missing, everywhere

The device's reader treats a zero-byte file as missing (`device/v2dev.cpp:62`, `sizeSd` likewise); the native corpus runner and the bridge read it as present and empty, so the reason differs. Also fold the deferred minor: the corpus runner loads assets only when the theme lists some, while the device always does.

**Files:**
- Create: `sim/v2_cases/file-zero-bytes/screens/omens.json` (empty, 0 bytes), `sim/v2_cases/file-zero-bytes/expect`
- Modify: `sim/test_v2_cases.cpp` (`readFn`, `sizeFn`, `verdict`), `web/designer/wasm/bridge_v2.cpp` (`vread`, `vsize`), `sim/v2_cases/README.md` (one line: zero bytes = missing, as the device)

**Interfaces:** Produces nothing new; the corpus contract becomes "a 0-byte file reads as missing".

- [ ] **Step 1:** Write the case. `expect` holds the reason strict `load` gives for a missing `screens/omens.json` (take the exact text from `readFile` in `ui/v2/loader.cpp:68`; e.g. run `sim/v2_png` on a folder without the file).
- [ ] **Step 2:** `make -C sim test_v2_cases && (cd sim && ./test_v2_cases)` → FAIL on `file-zero-bytes` (got a JSON error). Run the node corpus test (`npm test`, the v2 corpus test in `v2-bridge.test.mjs`) → FAIL the same way.
- [ ] **Step 3:** In both readers: a file whose size is 0 → read returns -1 and size returns -1. Make `verdict()` call `v2assets::load` always (release after).
- [ ] **Step 4:** Both runs PASS; every other case unchanged.
- [ ] **Step 5:** Commit `fix(designer2): a zero-byte file reads as missing, as on the device`.

### Task 2: `loadDraft` and the manifest/file-level catch points, with the strict-parity invariant

**Files:**
- Modify: `ui/v2/theme.h`, `ui/v2/loader.cpp` (`load`, `Ctx`, `readFile` call sites, manifest loop, `fileList`, `blockFile`'s key loop)
- Test: `sim/test_v2_loader.cpp`

**Interfaces — Produces:**
```cpp
namespace v2theme {
constexpr int kMaxProblems = 64;
struct Problem {
    char file[32];      // "theme.json", "screens/<id>.json", "sets/<id>.json", "art/<f>" ; "" when the reason names no file
    int8_t screen;      // Theme screen index, -1 for the manifest and sets
    int16_t item;       // top-level index in the file's "blocks" array, -1 for a file- or theme-level problem
    int16_t child;      // index inside that item's group, -1 otherwise
    char key[16];       // the key being read when the rule failed; "" for rules checked after a block's keys
    char reason[160];   // exactly the line strict load would give
};
struct Origin { int16_t item, child; };   // per Theme block: where it came from in its file (-1, -1 for none)
struct Draft { Problem p[kMaxProblems]; uint8_t n; bool more; Origin origin[v2lim::MAX_BLOCKS]; };
// Checks every rule load() checks, in the same order, records each problem instead of stopping, and fills out with
// everything that can be drawn. True when out is drawable (theme.json read as an object and at least one screen listed);
// false otherwise, with the reason in d.p[0]. Never decides acceptance: only load() does.
bool loadDraft(const Source& src, Theme& out, char* scratch, size_t scratchCap, Draft& d);
}
```
`load()` keeps its exact signature and becomes `return loadImpl(src, out, scratch, scratchCap, why, whyCap, nullptr);`. In draft mode `why` points at a 160-byte buffer inside `loadImpl`, and a private `note(Ctx&/Draft&, file, screen, item, child, key)` copies it into the next `Problem` (or sets `more`).

**The invariant (the core test of this whole plan):** for any input, `loadDraft` records zero problems iff `load` accepts; when `load` refuses, `d.p[0].reason` equals its `why` (read into a 160-byte buffer); when `load` accepts, the two Themes are `memcmp`-equal.

- [ ] **Step 1:** In `sim/test_v2_loader.cpp` `run()`, after the strict call, call `loadDraft` on the same files (into a second static `Theme TD` and a static `Draft D`) and `expect` the invariant (name the failing case in the message). Add `draft_manifest_lists_all`: a manifest with no `name`, an unknown key `"colour"` and `"start":"nowhere"` → `loadDraft` true, `D.n == 3`, reasons in that order: `unknown key "colour"`, `missing "name"`, `start screen "nowhere" not listed`; `TD.start == 0`; every screen loaded (a missing name is not also reported as `bad name`). Add `draft_missing_manifest`: no `theme.json` → false, `D.n == 1`, reason equals strict's.
- [ ] **Step 2:** `make -C sim test_v2_loader && (cd sim && ./test_v2_loader)` → fails to build (`loadDraft` undeclared).
- [ ] **Step 3:** Add the declarations; split `load` into `loadImpl`; add `Draft* d` (and `char failKey[16]`) to `Ctx`. Catch points in this task, each guarded by `if (d)`: manifest key loop (record, `r.skip()` the value, continue; a syntax error ends the manifest), each post-manifest check (record, continue with a default: empty name, `start = 0`, `menu` unset), a set or screen file that cannot be read (record, the set/screen gets 0 blocks), `blockFile`'s key loop (unknown key, bad `bg`, bad `engine`: record, skip, continue), `no blocks` (record). Block-level failures still end the file in this task (Task 3 adds their recovery); graph checks still return on the first (Task 4).
- [ ] **Step 4:** `make -C sim -j$(nproc) test` → exit 0 (the invariant holds over every existing case; the two new tests pass).
- [ ] **Step 5:** Commit `feat(v2): loadDraft records manifest and file problems and keeps going`.

### Task 3: Block-level recovery (rewind, skip, origins)

**Files:**
- Modify: `ui/v2/loader.cpp` (`blockFile`'s item loop, `parseBlock`/`blockKey` key capture, origin recording)
- Test: `sim/test_v2_loader.cpp`

**Interfaces — Consumes:** Task 2's `Draft`, `Problem`, `Origin`, `Ctx::d`, `note()`. **Produces:** `d->origin[i]` filled for every Theme block in draft mode.

Recovery at the top-level item: before `parseBlock`, keep a copy of the reader (`v2json::Reader mark = r;`, the reader is a plain value type) and `n`, `out.nStrings`, `out.nCells`. On failure: if `!r.ok()` (a syntax error) record and end the file keeping the blocks parsed so far; else record (key = the key being read, item = this item's index, child = the child index when the failure was inside a group), restore `n`/`nStrings`/`nCells`, `r = mark; r.skip();` and continue. A block copied in by an `include` gets the include item's origin.

- [ ] **Step 1:** Tests: `draft_bad_block_dropped` (screen `scan` with 3 top-level blocks, item 1 has `"colour":1` → one problem `{file "screens/scan.json", item 1, child -1, key "colour"}`, scan's Theme screen has 2 blocks, `D.origin` of them = items 0 and 2); `draft_bad_child_drops_group` (a group whose child 2 has a bad rect → problem item = the group's index, child = 2, the group and all its children absent); `draft_dropped_block_leaves_nothing` (theme A = valid; theme B = A plus one extra bad text block whose text is a long string → `TD` from B is `memcmp`-equal to strict `T` from A); `draft_syntax_error_mid_file` (scan's file truncated inside item 2 → one problem, items 0 and 1 kept, load returns true); `draft_problem_cap` (a screen with 200 bad blocks → `D.n == 64`, `D.more`); `draft_include_unknown_set` (an `include` of an unlisted set → problem at that item, the rest of the screen kept).
- [ ] **Step 2:** Run `test_v2_loader` → the new tests FAIL (the file ends at the first bad block).
- [ ] **Step 3:** Implement the item-loop catch point and origin recording as above. `parseBlock` copies its current `key` into `c.failKey` only when `c.d`.
- [ ] **Step 4:** `make -C sim -j$(nproc) test` → exit 0.
- [ ] **Step 5:** Commit `feat(v2): draft mode drops a bad block and carries on`.

### Task 4: Screen and graph rules list every problem

**Files:**
- Modify: `ui/v2/loader.cpp` (`engineRules`, `tapRules`, `engineOnce`, the missing-engine loop, the reachability check), `ui/v2/nav.h`
- Test: `sim/test_v2_loader.cpp`, `sim/test_v2_nav.cpp`

**Interfaces — Produces:**
```cpp
namespace v2nav { void reachable(const v2theme::Theme& t, bool (&seen)[v2lim::MAX_SCREENS]); }   // unreachable() uses it
```
Inside `loader.cpp` (anonymous namespace): `bool engineBlock(Ctx&, const Screen&, int i)` and `bool engineTotals(Ctx&, const Screen&, int& bad)` (bad = screen-relative index of the second radar/list/map/chart/touchpad); `bool tapBlock(const Theme&, int s, int i, int& taps, int& holds, int (&perView)[8], ...)` and `bool tapTotals(...)`; `void dropBlock(Ctx&, Screen&, int i)` (removes block i, and its children when it is a group; shifts later blocks, their absolute `group` indices and `d->origin` down; updates `sc.n` and `out.nBlocks`). `engineRules`/`tapRules` keep their names and become "loop over the per-block check, then the totals", returning on the first failure, so the strict order is unchanged.

Draft behaviour (Decision 1): `engineBlock` failure → record, `dropBlock`, recheck the same index; `engineTotals` failure → record, drop `bad`, recheck; `tapBlock`/`tapTotals` failures → record, keep going; `engineOnce` → record; every missing engine screen recorded (not only the first); every unreachable screen recorded in manifest order with strict's text.

- [ ] **Step 1:** Tests: `draft_engine_rule_drops` (a map on `codex` and a second radar on `scan` → 2 problems, both blocks absent, both screens otherwise intact); `draft_taps_listed_not_dropped` (two 40 px buttons on one screen → 2 problems `taps need 44x44`, both blocks present); `draft_all_missing_engines` (manifest lists only scan, codex, menu → 8 `engine screen "..." missing` problems in `kKinds` order); `draft_all_unreachable` (three plain screens nothing links to → 3 problems in manifest order); `reachable_matches_unreachable` in `test_v2_nav.cpp` (on the existing nav fixtures, the first false in `seen` equals `unreachable()`).
- [ ] **Step 2:** Run `test_v2_loader` and `test_v2_nav` → new tests FAIL / do not build.
- [ ] **Step 3:** Implement the split, `dropBlock`, `reachable`, and the draft branches.
- [ ] **Step 4:** `make -C sim -j$(nproc) test` → exit 0; `make -C sim regress` unchanged; `make -C sim bench` v2 benches within noise of main (note the numbers in the report).
- [ ] **Step 5:** Commit `feat(v2): draft mode lists every screen and navigation problem`.

### Task 5: Bridge and viewer show a refused theme's problems and screens

**Files:**
- Modify: `web/designer/wasm/bridge_v2.cpp`, `web/designer/v2/js/bridge.js`, `web/designer/v2/js/viewer.js`, `web/designer/v2/index.html`, `web/designer/v2/v2.css`
- Test: `sim/test_v2_view.cpp` (native draw of a draft Theme), `web/designer/test/v2-bridge.test.mjs`, `web/designer/test/v2-viewer.test.mjs`

**Interfaces — Consumes:** `v2theme::loadDraft`, `Draft`, `Problem`. **Produces:**
```c
int uv2_load();                 // unchanged meaning: 1 accepted, 0 refused (uv2_why). On 0 it then runs loadDraft (+ v2assets::load as the device; its refusal becomes a problem; on refusal no pictures/fonts are held)
int uv2_drawable();             // 1 when screens can be rendered (accepted, or the draft is drawable)
int uv2_problem_count();        // 0 when accepted
int uv2_problems_more();        // 1 when the list was cut at 64
const char* uv2_problem(int i); // one line of JSON: {"file":..,"screen":..,"item":..,"child":..,"key":..,"reason":..}
```
`uv2_screen_*`, `uv2_render`, `uv2_meter`, `uv2_name`, `uv2_start` work whenever `uv2_drawable()`. JS `load(files)` returns `{ ok, why, drawable, problems: [...], more, name, author, screens, start }`; `ok` still means strict accepted.

Viewer: when refused but drawable, the verdict line stays (strict's one line, red), a list under it shows every problem as `<file> · item <n> · <key>: <reason>` (item/key parts only when set), "and more" when cut, and the screens draw as usual. Download/install do not exist yet; nothing new is enabled by a draft.

- [ ] **Step 1:** Tests. Native `draft_renders_every_screen` in `sim/test_v2_view.cpp`: the built-in theme's files with scan's `engine` removed, the menu screen's file deleted, and a picture whose art is over the cap → `loadDraft` true, `v2view::draw` every screen with empty assets, no ASan error. Node: for every corpus case, `load()` gives `problems[0].reason === expect` when refused and `problems.length === 0` when accepted; a refused-but-drawable case renders every screen to 480x320; `uv2_problem` output parses as JSON for a reason containing `"` (e.g. `unknown key "colour"`). Viewer test: a refused draft shows N list rows and N canvases' worth of screens.
- [ ] **Step 2:** Run `make -C sim test_v2_view && (cd sim && ./test_v2_view)` and `tools/build-designer-wasm.sh && npm test` → new tests FAIL.
- [ ] **Step 3:** Implement. JSON-escape `"` and `\` in `uv2_problem` (reasons are printable ASCII by construction).
- [ ] **Step 4:** Both runs PASS; `npm test` count = previous 492 + new.
- [ ] **Step 5:** Commit `feat(designer2): the viewer lists every problem and draws a refused theme`.

### Task 6: Firmware gate, docs, local hosting (controller, not a subagent)

**Files:** `docs/v2/format.md` (one paragraph: the designer's draft mode exists, the device never uses it), the spec's status line.

- [ ] **Step 1:** `~/.platformio/penv/bin/pio run -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator -e ws-c5-35-engine -e ws-c5-35-v2` → all SUCCESS. Record flash and RAM size of `ws-c5-35-v2` against main's (static RAM must not grow; flash growth noted).
- [ ] **Step 2:** Flash `ws-c5-35-v2` to the Waveshare with `esptool --no-stub` (`docs/lessons.md` #15), then `~/.platformio/penv/bin/python tools/bootprobe.py --port /dev/ttyACM0` → 12/12 boots, boot heap and scan frame time within noise of the post-6c baseline measured in the same session on main first (Engram lesson: timings comparable only within one session).
- [ ] **Step 3:** `git grep -nE "/home/[a-z]+"` empty. Whole-branch review (opus: parser and loader change).
- [ ] **Step 4:** `tools/build-designer-wasm.sh && tools/assemble-designer.sh web/dist && python3 -m http.server -b 127.0.0.1 -d web/dist 8000` for the owner to try a broken theme (e.g. `docs/v2/examples/` with a screen removed).
- [ ] **Step 5:** Commit docs; merge on the owner's word.
