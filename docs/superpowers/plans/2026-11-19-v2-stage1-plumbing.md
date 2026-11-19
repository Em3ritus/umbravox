# UMBRAVOX 2.0 Stage 1 (format 2 plumbing) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A `ws-c5-35-v2` Waveshare build that boots a format-2 theme (built-in from flash, or one named on the SD card), runs every screen through a screen runner as one "classic" block, has the firmware-owned hold-to-escape, and looks identical to `ws-c5-35-engine`.

**Architecture:** New code lives in `ui/v2/` (host-tested in `sim/`) and `device/v2dev.*`. A small JSON pull reader feeds a strict loader that turns `theme.json` + `screens/*.json` into one compact `Theme` struct (PSRAM on the device). In stage 1 the only block type is `classic`: it fills the panel and names one of today's 11 engine screens, which `device/engine_adapter.cpp` keeps drawing exactly as now. The runner is the navigation layer on top: it maps the router's destination to the theme screen that wraps it, and owns the way out. Per-block present/compose arrives in stage 2 with the first real blocks; stage 1 proves the files, the loader, the fallback and the escape.

**Tech Stack:** C++17 (host g++ with ASan/UBSan; ESP32-C5 via PlatformIO/pioarduino), Python 3 for the embed tool.

**Spec:** `docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md` (stage 1 = "Stages" item 1; read "What a 2.0 theme is", "Navigation", "Device behaviour", "Settled after the builder check").

## Global Constraints

- Waveshare 3.5" only: panel 480x320, board name `"waveshare35"`. The CYD envs, v1 tests and `make -C sim regress` stay green and unchanged.
- v1 code is not refactored for 2.0. Allowed v1 touches in this plan: one exported mapping function in `device/engine_adapter.*`, a `#if defined(UMBRAVOX_V2)` hook in `device/main.cpp`, and the quiet format-2 skip in `device/themeload.cpp`. Nothing else under `ui/` or `device/` outside `ui/v2/` and `device/v2dev.*`.
- Data, not scripting: a theme is files the device reads. Nothing parses JSON per frame; themes are parsed once at boot.
- `ws-c5-35-engine` `.dram0.bss` is at its cap and boot heap must stay above 55 KB: `Theme` structs and the loader's scratch buffer live in PSRAM (`heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`); no new static arrays bigger than a pointer in device code.
- Untrusted input: every SD file is size-checked before reading and the parser never reads past `n`; all host tests that touch parsing build with `-fsanitize=address,undefined -fno-sanitize-recover=undefined` (as `test_themelayout`).
- Passive only; no new radio behaviour.
- Feature work in `git worktree add .worktrees/v2-stage1 -b v2-stage1`. Commits are `Em3ritus <152051018+Em3ritus@users.noreply.github.com>` and end with exactly one trailer: `Co-Authored-By: Claude <noreply@anthropic.com>` (no model name, no session line). Never push.
- Tests first: show the RED run before the implementation. Run tests as `make -C sim test_x && sim/test_x`.
- Hardware gate after the firmware task: Waveshare flashes with `esptool --no-stub` (`docs/lessons.md` #15), then `~/.platformio/penv/bin/python tools/bootprobe.py`; median scan draw ~12 ms, a rise past ~14 ms is a regression. Never claim a hardware check that was not run.

## Decisions this plan makes (spec: "left to the builder")

1. **Field names.** Manifest: `format`, `board`, `name`, `author`, `start`, `screens` (array of ids). Screen file: `blocks` (array). Block: `type`, `rect` (`[x,y,w,h]` array), and for classic `screen`. Unknown keys are refused (strict; each later stage adds its keys).
2. **Ids.** A screen id is `^[a-z0-9_]{1,15}$` and is also its file name: `screens/<id>.json`.
3. **Classic block rule (stage 1 only).** Today's screens draw at a fixed size, so a classic block must be `[0,0,480,320]` and the only block on its screen; each classic screen may be wrapped at most once; a theme of classic screens must wrap all 11 (they link to each other through today's router). Reachability and action checks start in stage 2, when `go(screen)` exists.
4. **Classic names**, in `uinav::Screen` order: `scan domain codex menu mesh omens echoes attune aspect detail files`.
5. **Provisional limits** (`ui/v2/limits.h`, replaced by measured numbers in a later stage): manifest 8192 bytes, screen file 16384 bytes, 32 screens, 48 blocks per screen, 512 blocks per theme, name 20 chars, author 24 chars.
6. **Choosing an SD theme in stage 1:** `/themes/v2.txt` holds one folder name (surrounding whitespace and CR/LF trimmed). Absent or empty: built-in theme. The theme switcher takes over when Aspect is converted (stage 5).
7. **Failure reporting in stage 1:** the reason goes to the serial log and `elog` (`"v2: <folder>: <why>"`), and the refused theme adds 1 to `s.packsSkipped`, which ASPECT already shows. The one-line reason on the theme screen lands with the Aspect conversion (stage 5).
8. **Boot-loop guard:** Preferences namespace `aether`, key `v2load`, holding the folder name while it loads; found set at boot means a reset happened mid-load, so that boot uses the built-in theme and clears the key.
9. **Escape:** a still finger for 3000 ms; moving more than 16 px from the touch-down point in x or y cancels until lift; fires once per press. It switches to the built-in theme's menu screen for the rest of the boot. No ring feedback in stage 1: drawing an overlay needs the runner to own strip composition, which arrives in stage 2.

## Review Focus

1. Holding a finger on a button: today a tap fires on touch-down (e.g. REC toggles), and 3 s later the escape must still open the menu, and lifting the finger on the menu must not tap whatever is under it. (Task 4: `escape_after_navigate_no_click_through`.)
2. Holding the header bridge chip: its own hold fires at 600 ms and changes screen; the escape must still fire at 3000 ms (the detector ignores screen changes). (Task 4: `escape_survives_screen_change` and the `static_assert` against `PressQueue::HOLD_MS`.)
3. A truncated or garbled file from a half-copied SD card: every prefix of a valid manifest and screen file is refused with a reason, never a crash or out-of-bounds read. (Task 1: `every_prefix_refused`; Task 2: `truncated_screen_file`.)
4. Sizes at the edge: a file exactly at its cap loads, one byte over is refused before parsing; 33 screens and 49 blocks are refused; numbers past ±2^31 are refused, not wrapped. (Tasks 1 and 2.)
5. A messy `/themes/v2.txt` (CRLF, trailing spaces, a bad folder name, a folder that does not exist) or a reset mid-load: the device always ends up on a working theme. (Task 5: `boot_choice_*`.)

---

### Task 1: JSON pull reader

**Files:**
- Create: `ui/v2/json.h`, `ui/v2/json.cpp`
- Test: `sim/test_v2_json.cpp`; Modify: `sim/Makefile` (rule with the ASan flags of `test_themelayout`, add to `TESTS`)

**Interfaces:**
- Produces (namespace `v2json`):
  - `constexpr int MAX_DEPTH = 8;`
  - `class Reader { public: Reader(const char* s, size_t n); bool objectBegin(); bool nextKey(char* key, size_t cap); bool arrayBegin(); bool nextItem(); bool str(char* out, size_t cap); bool integer(long& v); bool skip(); bool end(); bool ok() const; const char* error() const; size_t offset() const; };`
  - `nextKey` / `nextItem` return false at the closing bracket (consumed) or on error; they consume the separating commas. After any false, `ok()` says which. The first error sticks: every later call returns false.
  - `str` accepts the escapes `\" \\ \/ \n \t` and refuses `\u`, raw control bytes, and strings longer than `cap-1`. `integer` accepts `-?[0-9]+` within `[-2147483648, 2147483647]`; fractions and exponents are errors. `skip` skips any value (including true/false/null and fractional numbers), depth-limited by `MAX_DEPTH`. `end` is true when only whitespace remains.
  - Error texts (exactly): `"unexpected end"`, `"expected string"`, `"expected ':'"`, `"expected ',' or end"`, `"expected integer"`, `"number out of range"`, `"string too long"`, `"bad escape"`, `"nested too deep"`, `"trailing data"`, `"expected '{'"`, `"expected '['"`.

- [ ] **Step 1: Write the failing tests** (`expect(bool,const char*)` style of `sim/test_router.cpp`):
  - `object_walk`: `{"a":1,"b":"x","c":[1,2]}` yields keys a,b,c; `integer` 1; `str` "x"; `arrayBegin` + two `nextItem`/`integer` 1,2 then `nextItem` false with `ok()`; `end()` true.
  - `empty_containers`: `{}` and `[]` → first `nextKey`/`nextItem` false, `ok()` true.
  - `int_range`: `2147483647` ok, `-2147483648` ok, `2147483648` → false, `error()=="number out of range"`; `1.5` with `integer` → `"expected integer"`; `1.5` with `skip` → ok.
  - `string_rules`: `"a\"b"` → `a"b`; `"A"` → `"bad escape"`; a 16-char string into `cap=16` → `"string too long"`; cap 17 ok.
  - `depth_limit`: 8 nested `[` closed properly → `skip` ok; 9 → `"nested too deep"`.
  - `trailing`: `{} x` → `end()` false, `"trailing data"`.
  - `sticky_error`: after an error, `objectBegin()` on the same reader returns false and `error()` is unchanged.
  - `every_prefix_refused`: for the doc `{"format":2,"screens":["scan","menu"],"x":{"y":[true,null,-3]}}`, a walker that reads the doc fully (keys, `skip` for values) succeeds on the whole doc and fails with `ok()==false` on every shorter prefix `n = 0..len-1` (ASan catches over-reads).
- [ ] **Step 2: Run to verify RED:** `make -C sim test_v2_json` fails (no `ui/v2/json.h`).
- [ ] **Step 3: Implement `v2json::Reader`** in `ui/v2/json.h/.cpp`. No allocation; the reader only holds `s`, `n`, `i`, depth and the error pointer. Overflow check before multiplying (`v > (LIMIT - d) / 10`).
- [ ] **Step 4: Run to verify GREEN:** `make -C sim test_v2_json && sim/test_v2_json` prints no `FAIL` and exits 0.
- [ ] **Step 5: Commit** `feat(v2): JSON pull reader for format-2 theme files`.

### Task 2: Theme model, limits and loader

**Files:**
- Create: `ui/v2/limits.h`, `ui/v2/theme.h`, `ui/v2/loader.cpp`
- Test: `sim/test_v2_loader.cpp` (in-memory `Source` over a small table of path→text); Modify: `sim/Makefile` (ASan rule, `TESTS`)

**Interfaces:**
- Consumes: `v2json::Reader` (Task 1).
- Produces (namespace `v2theme`, `ui/v2/theme.h`):
  - `enum Classic : uint8_t { C_SCAN, C_DOMAIN, C_CODEX, C_MENU, C_MESH, C_OMENS, C_ECHOES, C_ATTUNE, C_ASPECT, C_DETAIL, C_FILES, C_N };`
  - `const char* classicName(Classic c); bool classicFrom(const char* name, Classic& out);`
  - `enum BlockType : uint8_t { B_CLASSIC };`
  - `struct Rect16 { int16_t x, y, w, h; }; struct Block { BlockType type; Classic classic; Rect16 r; };`
  - `struct Screen { char id[v2lim::MAX_ID + 1]; uint16_t first; uint8_t n; };`
  - `struct Theme { char name[v2lim::MAX_NAME + 1]; char author[v2lim::MAX_AUTHOR + 1]; uint8_t nScreens, start; uint16_t nBlocks; Screen screens[v2lim::MAX_SCREENS]; Block blocks[v2lim::MAX_BLOCKS]; int screenFor(Classic c) const; };` (`screenFor` returns the screen index whose classic block is `c`, or -1.)
  - `using ReadFn = long (*)(void* ctx, const char* path, char* buf, size_t cap);` returns bytes read, `-1` missing, `-2` larger than `cap`. Paths are theme-relative: `"theme.json"`, `"screens/<id>.json"`.
  - `struct Source { ReadFn read; void* ctx; };`
  - `bool load(const Source& src, Theme& out, char* scratch, size_t scratchCap, char* why, size_t whyCap);` (`scratchCap` must be at least `v2lim::MAX_SCREEN_FILE`; `out` is fully rewritten; on false `why` holds one line.)
  - `int formatOf(const char* json, size_t n);` the manifest's top-level `format` integer, 0 when absent or unreadable.
- `ui/v2/limits.h` (namespace `v2lim`): `PANEL_W=480, PANEL_H=320, MAX_MANIFEST=8192, MAX_SCREEN_FILE=16384, MAX_SCREENS=32, MAX_BLOCKS_PER_SCREEN=48, MAX_BLOCKS=512, MAX_ID=15, MAX_NAME=20, MAX_AUTHOR=24`, with a comment that the numbers are provisional until measured. `name`/`author` use v1's character rules (`themepack` "nameChars": `A-Z 0-9 space - .` for name; author any printable ASCII).
- Refusal reasons (exactly; `%s` is the id or key, `%d` a number):

| Case | why |
|---|---|
| manifest read -1 / -2 | `theme.json missing` / `theme.json over 8192 bytes` |
| screen read -1 / -2 | `screens/%s.json missing` / `screens/%s.json over 16384 bytes` |
| JSON error | `theme.json: <error> at byte %d` / `screens/%s.json: <error> at byte %d` |
| format absent or != 2 | `format must be 2` |
| board != waveshare35 | `board must be waveshare35` |
| unknown key | `unknown key "%s"` (in a screen file: `screens/%s.json: unknown key "%s"`) |
| missing name, start or screens | `missing "%s"` |
| bad name / author | `bad name` / `bad author` |
| bad id, duplicate, >32 | `bad screen id "%s"` / `screen "%s" listed twice` / `too many screens` |
| start not listed | `start screen "%s" not listed` |
| blocks: >48 on a screen, >512 total, none | `screen "%s": too many blocks` / `too many blocks` / `screen "%s": no blocks` |
| unknown type / classic name | `screen "%s": unknown block type "%s"` / `screen "%s": unknown classic screen "%s"` |
| rect not 4 ints, w/h < 1, outside 480x320 | `screen "%s": block %d: bad rect` |
| classic rules (Decision 3) | `screen "%s": a classic block must fill the screen` / `screen "%s": a classic block must be the only block` / `classic screen "%s" used twice` / `classic screen "%s" missing` |

- [ ] **Step 1: Write the failing tests:** a helper builds the valid 11-screen classic theme (manifest + 11 screen files) in memory; each test mutates one file.
  - `valid_theme_loads`: `load` true; `nScreens==11`, `start` is the index of `"scan"`, `screenFor(C_MENU)` is the index of `"menu"`, every block `{0,0,480,320}`.
  - `start_not_first`: manifest lists `menu` first and `start:"files"` → loads, `start` = index of files.
  - One test per table row above, asserting `load` false and `strcmp(why, ...)==0` (for JSON errors, `strncmp` on the prefix up to `at byte`).
  - `manifest_at_cap`: a manifest padded with spaces to exactly 8192 bytes loads; the fake `Source` returns -2 for 8193 and `why=="theme.json over 8192 bytes"`.
  - `limits`: 33 screens → `too many screens`; 49 classic blocks on one screen → `screen "x": too many blocks` (the count is checked before the classic-only rule, so this reason wins).
  - `truncated_screen_file`: every prefix of `screens/scan.json` is refused without an ASan report.
  - `why_truncates`: `whyCap=8` gives a NUL-terminated 7-char reason.
  - `format_of`: `formatOf` returns 2 for the manifest, 1 for `{"format":1}`, 0 for `garbage` and for `{}`.
- [ ] **Step 2: Run to verify RED:** `make -C sim test_v2_loader` fails to build.
- [ ] **Step 3: Implement** `ui/v2/limits.h`, `ui/v2/theme.h`, `ui/v2/loader.cpp` (`load`, `formatOf`, `classicName`, `classicFrom`, `Theme::screenFor`). Order of checks: manifest fully parsed and validated before any screen file is read; screen files in manifest order; the whole-set rule last.
- [ ] **Step 4: Run to verify GREEN:** `make -C sim test_v2_loader && sim/test_v2_loader`; also `make -C sim test_v2_json && sim/test_v2_json`.
- [ ] **Step 5: Commit** `feat(v2): format-2 theme model and strict loader`.

### Task 3: The built-in theme as format-2 data in flash

**Files:**
- Create: `ui/v2/builtin/theme.json`, `ui/v2/builtin/screens/{scan,domain,codex,menu,mesh,omens,echoes,attune,aspect,detail,files}.json`, `tools/embed_v2_builtin.py`, generated `ui/v2/builtin_theme.inc`, `ui/v2/builtin.h`, `ui/v2/builtin.cpp`, `docs/v2/format.md`
- Test: `sim/test_v2_builtin.cpp`; Modify: `sim/Makefile` (rule, `TESTS`, and a `v2-builtin-check` target added to the `test:` prerequisites next to `oui-generator-check`)

**Interfaces:**
- Consumes: `v2theme::Source`, `v2theme::load` (Task 2).
- Produces: `v2theme::Source v2builtin::source();` (reads from the embedded table; same -1/-2 contract), and `bool v2builtin::load(v2theme::Theme& out, char* scratch, size_t scratchCap);`.
- Manifest content: `{"format":2,"board":"waveshare35","name":"UMBRAVOX","author":"Em3ritus","start":"scan","screens":[<the 11 ids in Decision 4 order>]}`. Each screen file: `{"blocks":[{"type":"classic","rect":[0,0,480,320],"screen":"<same id>"}]}`.
- `tools/embed_v2_builtin.py [--check]`: reads `ui/v2/builtin/**.json` in sorted path order and writes `ui/v2/builtin_theme.inc` as a `static const v2builtin::File kFiles[] = { {"theme.json", "<C string literal>", <len>}, ... };` with a "generated, do not edit" header; `--check` regenerates to memory and exits 1 with a one-line message if the file on disk differs.

- [ ] **Step 1: Write the failing test** `sim/test_v2_builtin.cpp`:
  - `builtin_loads`: `v2builtin::load` true, `nScreens==11`, `start` → `"scan"`.
  - `builtin_wraps_each_classic_once`: for every `c < C_N`, `screenFor(c) >= 0` and the screen's id equals `classicName(c)`.
  - `builtin_missing_file`: `source().read(ctx, "screens/nope.json", ...)` returns -1.
  - `builtin_size`: total embedded bytes < 4096 (print the number).
- [ ] **Step 2: Run to verify RED:** `make -C sim test_v2_builtin` fails.
- [ ] **Step 3: Write the 12 JSON files, the embed tool, `builtin.h/.cpp`; run** `python3 tools/embed_v2_builtin.py` to produce the `.inc`.
- [ ] **Step 4: Add the check target:** `v2-builtin-check:` runs `python3 -I ../tools/embed_v2_builtin.py --check`. Verify it fails after editing a screen file by one space, then restore and verify it passes.
- [ ] **Step 5: Write `docs/v2/format.md`:** the stage-1 format (folder layout, the fields of Decision 1 with one example manifest and one screen file, the classic rule, the limits, `/themes/v2.txt`, the escape). Mark it "stage 1; grows each stage". Under 80 lines.
- [ ] **Step 6: Run to verify GREEN:** `make -C sim test_v2_builtin && sim/test_v2_builtin` and `make -C sim v2-builtin-check`.
- [ ] **Step 7: Commit** `feat(v2): built-in UMBRAVOX theme as format-2 data`.

### Task 4: Screen runner, escape detector and boot choice

**Files:**
- Create: `ui/v2/runner.h`, `ui/v2/escape.h`, `ui/v2/boot_choice.h`
- Test: `sim/test_v2_runner.cpp`; Modify: `sim/Makefile` (rule; links `ui/v2/loader.cpp`, `ui/v2/json.cpp`, `ui/v2/builtin.cpp`; add to `TESTS`)

**Interfaces:**
- Consumes: `v2theme::Theme`, `v2builtin::load`, `uinav::Screen` (`ui/router.h`), `inputevents::PressQueue` (`ui/input_events.h`, for the click-through test and `HOLD_MS`).
- Produces:
  - `ui/v2/runner.h`, namespace `v2run`: `class Runner { public: void begin(const v2theme::Theme* active, const v2theme::Theme* builtin); const v2theme::Theme& theme() const; bool onBuiltin() const; int screen() const; uinav::Screen classic() const; void follow(uinav::Screen s); void escape(); };` `begin` sets the current screen to `active->start`; `follow` moves to `theme().screenFor(s)` (a no-op if -1, which the loader rules out); `escape` sets the theme to `builtin` and the screen to its `screenFor(C_MENU)`. A `static_assert` per value ties `v2theme::Classic` to `uinav::Screen` order.
  - `ui/v2/escape.h`, namespace `v2esc`: `constexpr uint32_t HOLD_MS = 3000; constexpr int SLOP_PX = 16; class Detector { public: bool sample(bool down, int x, int y, uint32_t now); void reset(); };` `sample` returns true exactly once per press, when the finger has stayed down within `SLOP_PX` of its touch-down point (|dx| and |dy|) for `HOLD_MS`; movement past the slop disarms until lift; uses unsigned `now - start` so `millis()` wrap is safe. `static_assert(v2esc::HOLD_MS > inputevents::PressQueue::HOLD_MS)`.
  - `ui/v2/boot_choice.h`, namespace `v2boot`: `struct Choice { bool loadSd; char folder[32]; char why[96]; }; Choice choose(const char* v2txt, size_t n, const char* guardFolder);` `v2txt` is the content of `/themes/v2.txt` (`nullptr` = absent), `guardFolder` the `v2load` key (`nullptr` or empty = clear). Folder rule: v1's `^[A-Za-z0-9_-]{1,31}$`.

- [ ] **Step 1: Write the failing tests:**
  - `runner_starts_at_start`: a loaded theme with `start:"files"` → `classic()==Screen::Files`.
  - `runner_follows_router`: drive a real `uinav::Router` with the `nav-menu` hit from `uieng::scanHits(480,320,{})`, `follow(router.screen())` → `classic()==Screen::Menu`.
  - `escape_goes_to_builtin_menu`: from an SD theme on Files, `escape()` → `onBuiltin()`, `classic()==Screen::Menu`; a second `escape()` stays there.
  - `escape_fires_at_3000`: down at (100,100) t=0, samples every 20 ms → false at 2980, true at 3000, false at 3020 and after while held; lift then a new press fires again at +3000.
  - `escape_slop`: moving to (116,100) keeps it armed; (117,100) disarms (no fire at 3000 while held); lift re-arms.
  - `escape_wrap`: start at `now = 0xFFFFF000`, fires at `start + 3000`.
  - `escape_survives_screen_change`: calling `Runner::follow` between samples does not affect the detector (it has no screen input; the test documents that the hook must not `reset()` on navigation).
  - `escape_after_navigate_no_click_through`: a `PressQueue` with the finger down, `navigate()` (what the screen change does), then the lift and the next sample → `takePress` gives nothing for the old press. (If `PressQueue`'s API needs an extra step, read `ui/input_events.h` and mirror what `device/touch*.cpp` calls on a screen change.)
  - `boot_choice_*`: absent → built-in, `why` empty; `"mytheme\r\n  "` → `loadSd`, folder `mytheme`; `""`/whitespace only → built-in, `why` empty; `"bad/name"` → built-in, `why=="v2.txt: bad folder name"`; guard `"mytheme"` set → built-in, `why=="mytheme: skipped, a reset happened while loading it"`.
- [ ] **Step 2: Run to verify RED:** `make -C sim test_v2_runner` fails.
- [ ] **Step 3: Implement** the three headers.
- [ ] **Step 4: Run to verify GREEN:** `make -C sim test_v2_runner && sim/test_v2_runner`.
- [ ] **Step 5: Commit** `feat(v2): screen runner, hold-to-escape and boot choice`.

### Task 5: Device build `ws-c5-35-v2`

**Files:**
- Modify: `platformio.ini` (new env after `ws-c5-35-engine-coexbal`), `device/engine_adapter.h/.cpp` (export the screen mapping), `device/main.cpp` (`#if defined(UMBRAVOX_V2)` hooks at the `themeload::scan()` call ~line 832, the `s.packsSkipped` line ~1620 and after `engineadapter::dispatchTouch` ~1776), `device/themeload.cpp` (`loadPack`/`visit`)
- Create: `device/v2dev.h`, `device/v2dev.cpp`; the `ui/v2/*.cpp` sources must be in the env's build (add them via `build_src_filter` `+<../ui/v2/*.cpp>` or the same mechanism the env already uses for `ui/*.cpp`; check how `ui/themepack.cpp` reaches the device build and copy it)

**Interfaces:**
- Consumes: Tasks 2-4; `engineadapter::enter`, `engineadapter::cancelInput`, `touch::observed()`, `sdlog::readFile`, `Preferences`, `elog::event`.
- Produces:
  - `uint8_t engineadapter::uiScreenOf(int navScreen); int engineadapter::navScreenOf(uint8_t uiScreen);` thin wrappers over the existing `fromNav`/`toNav`.
  - `device/v2dev.h`, namespace `v2dev`: `void boot();` (after `themeload::scan()`; never fails), `uint8_t startScreen();` (the `ui::Screen` of the active theme's start), `int skipped();` (0 or 1, added to `s.packsSkipped`), `bool tick(ui::Nav& nav, uint32_t now);` (true when it changed `nav.screen`).
- Env:
  ```ini
  ; UMBRAVOX 2.0 (format-2 themes, docs/v2/format.md). Stage 1: every screen is a classic block; looks like ws-c5-35-engine.
  [env:ws-c5-35-v2]
  extends = env:ws-c5-35-engine
  build_flags =
      ${env:ws-c5-35-engine.build_flags}
      -DUMBRAVOX_V2
  ```
- `boot()`: allocate two `Theme` and one `MAX_SCREEN_FILE` scratch in PSRAM (on failure: log, run with no runner, i.e. today's behaviour); `v2builtin::load` into the first (a failure here is a firmware bug: log `ERR`); read `/themes/v2.txt` (cap 64 bytes) and the `v2load` key, `v2boot::choose`; if `loadSd`, set `v2load`, `load` through an SD `Source` (prefix `/themes/<folder>/`, measure the file size first and return -2 when over cap without reading), clear `v2load`; on refusal log `"v2: <folder>: <why>"` (serial + `elog::WARN`) and count it in `skipped()`. `Runner::begin(sdOk ? sd : builtin, builtin)`.
- `tick()`: `runner.follow(navScreenOf(nav.screen))`; feed `touch::observed()` (`any`, `panelX`, `panelY`) to the `Detector`; on fire: `runner.escape()`, `nav.screen = uiScreenOf(runner.classic())`, `engineadapter::cancelInput()`, log `"v2: escape"`, return true. In `main.cpp` the hook ORs the result into `switched` so the existing switch path calls `enter()`.
- `themeload.cpp`: in `UMBRAVOX_V2` builds, `loadPack` returns false with `why` empty when `v2theme::formatOf(json, n) == 2`, and `visit` calls `skip()` only when `why` is non-empty, so format-2 folders are neither loaded as v1 packs nor counted as skipped. Non-v2 builds compile exactly as before (check with the CYD env).

- [ ] **Step 1: Baseline numbers on `main`:** `~/.platformio/penv/bin/pio run -e ws-c5-35-engine` and record flash size and `.dram0.bss` (`~/.platformio/penv/bin/pio run -e ws-c5-35-engine -t size` or the `size` tool on the ELF, whichever prints `.dram0.bss`). Write them in the task report.
- [ ] **Step 2: Add the env, `v2dev.*`, the adapter wrappers and the hooks.** Build: `~/.platformio/penv/bin/pio run -e ws-c5-35-v2` succeeds; `.dram0.bss` is within 64 bytes of the baseline; app size is under the 0x600000 `app0` slot; record both and the flash growth.
- [ ] **Step 3: All firmware builds still pass:** `~/.platformio/penv/bin/pio run -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator -e ws-c5-35-engine -e ws-c5-35-v2`.
- [ ] **Step 4: Host suite and renders unchanged:** `make -C sim test` exits 0 and `make -C sim regress` reports no changed images.
- [ ] **Step 5: Commit** `feat(v2): ws-c5-35-v2 build boots format-2 themes with the way out`.
- [ ] **Step 6: Hardware (needs the Waveshare on USB; skip and say so if absent):** flash `ws-c5-35-v2` with `esptool --no-stub` per `docs/lessons.md` #15; run `~/.platformio/penv/bin/python tools/bootprobe.py`: 12 clean resets, median scan draw within 1 ms of the `ws-c5-35-engine` number and below 14 ms, boot free heap above 55 KB. Then by hand: (a) no card → built-in, looks like the engine build; (b) `tools/sdput.py PORT put` a copy of `ui/v2/builtin/` as `/themes/v2test/` with `start:"menu"` and `v2.txt` = `v2test` → boots on MENU; (c) a broken copy (`format:3`) → built-in, `v2: v2test: format must be 2` in the log, ASPECT shows 1 skipped; (d) hold a still finger 3 s on SCAN and on the bridge chip → MENU each time, lifting taps nothing. Record pass/fail per item.
- [ ] **Step 7: Commit** any fixes, then report the numbers (flash, bss, heap, median draw) and items (a)-(d).

---

## Self-review notes

- Spec stage 1 coverage: manifest + screen files (Tasks 2-3), loader with fallback and reason (Tasks 2, 5), screen runner with the classic block (Tasks 4-5), built-in theme as format-2 data in flash and its size measured against the app partition (Tasks 3, 5), the way out (Tasks 4-5), v1 firmware skipping format 2 (already true: `themepack::parse` refuses format > 1; covered by Task 2's `format_of` and unchanged v1 tests), looks identical (Task 5 steps 4 and 6).
- Deferred on purpose, each with its stage: reachability and action checks (2), ring feedback for the escape (2), the refusal reason on the theme screen and the theme switcher for format-2 packs (5), measured limits (when real blocks exist), designer parity (7).
