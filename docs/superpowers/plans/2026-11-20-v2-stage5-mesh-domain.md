# UMBRAVOX 2.0 Stage 5 (Mesh pager, Domain) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Mesh and Domain become engine screens drawn from blocks on `ws-c5-35-v2`, pixel-identical to v1.4 in every
state and as fast. The Mesh pager uses firmware-worded page sources and screen modes. Domain uses a `domain.rows` list
and a new `map` block that draws with today's map code.

**Architecture:** This is 4b's pattern. `"engine": "mesh" | "domain"` keeps v1's router, engine, adapter state and touch
gate on that screen, and the runner draws the screen from blocks. Mesh page state stays where v1 keeps it
(`nav.meshPage`, with the clamp in `uieng::meshPage/meshNavigate`). The scene says which modes are on, and the Mesh
sources are filled from one projection of the current page. The page wording and the map drawing are **extracted**
from `ui/mesh_render.h` / `ui/domain_render.h` into functions that v1 and v2 both call, so each exists only once.

**Tech Stack:** C++17 (host g++ with ASan/UBSan; ESP32-C5 via PlatformIO/pioarduino), Python 3 (the embed tool).

**Spec:** `docs/superpowers/specs/2026-11-20-v2-stage5-mesh-domain-design.md` (binding: Goals, Anti-goals, "The design",
"Answers from the builder check" including its corrections). Parent: `docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md`.
As built: 4b plan `docs/superpowers/plans/2026-11-20-v2-stage4b-omens-files.md` (its Global Constraints and Decisions
hold unless restated), `docs/v2/format.md`. Facts with file:line: `private/agent/notes/5-survey.md` (local; v1 rects, inks,
y per page kind, hit lists, the float path, fixtures, 14 risks). Owner calls 2026-11-20 (Engram `umbravox/decision/v2-stage5-owner-calls`).

## Global Constraints

- All of 4b's Global Constraints, verbatim, with these changes. Worktree: `.worktrees/v2-stage5`, branch `v2-stage5`, cut from
  `main` at the commit that adds this plan. The allowed device files add `device/capture.cpp` (plotproj radius only, under `UMBRAVOX_V2`).
- **v1 code exception (this stage only):** `ui/mesh_render.h` and `ui/domain_render.h` may be refactored to extract
  `mshr::pageText` and `domr::drawMap` (Task 1). The refactor changes no pixel: `test_engine_pixels`, every v1 test and the CYD
  regress stay unchanged. No other file under `ui/` outside `ui/v2/` changes.
- **Integer maths in `ui/v2/`** (`make -C sim v2-nofloat-check`). The map's `double` trig stays in `ui/domain_render.h`.
  `ui/v2/` calls `domr::drawMap` and contains no float itself.
- **Pixel identity:** the built-in theme hashes to the 480-wide `sim/engine_pixels.inc` entries on every screen and palette,
  and Mesh and Domain through blocks equal v1 `composeStrip` over the whole panel for every Task 6-7 fixture state on all
  10 palettes. Never fixed by editing `engine_pixels.inc`.
- **Speed:** hardware draw median within 1 ms of `ws-c5-35-engine` on the same palette, on Mesh and on Domain, each timed on
  its own (the PERF dump, `[eng]` lines); Scan still below 14 ms. Host: Task 8's gate (1.08x of v1).
- **Memory:** `.dram0.bss` does not grow (94768); boot heap above 55 KB. Report bss per task that touches the device.
- Passive only. New actions reach only what today's taps reach (page, tabs, network page, enroll, reset, fleet settings, range).

## Decisions this plan makes (owner: overrule here; least certain first). None changes pixels vs v1.4.

1. **Extract instead of copy** (above). Copying 60 lines of wording into `ui/v2/` would break the spec's "one copy" anti-goal.
   The v1 pixel tests guard the extraction.
2. **Block budget:** `MAX_BLOCKS_PER_SCREEN` 48 → 64. `bars` takes 22, which leaves 26 for the body, and Mesh's three page
   kinds need more (Task 1 counts them and records the number). The 512-per-theme limit is unchanged. If any per-screen array
   sized by it sits in internal RAM, it moves to the runner's PSRAM state in the same task.
3. **Modes widen** from an 8-bit to a 16-bit mask (`v2run::Runner` mode bits, `draw.cpp`). `Block::mode` stays a `uint8_t` index.
   The new modes are `mesh.handheld`, `mesh.node`, `mesh.node_ok`, `mesh.node_stale`, `mesh.network`, `mesh.scanning`,
   `mesh.connection` and `mesh.pairing`. `node_ok` and `node_stale` split `node` by v1's amber rule (`!d.known || d.ageS >= 10`),
   because a block has one `when` and AND cannot be written.
4. **Mesh sources:** `mesh.title`, `mesh.hint` and `mesh.enroll` are values (at most 31 chars, true of every v1 string; Task 3 tests
   the longest). `mesh.line0` (handheld only, BRIGHT) is a value. `mesh.lines` (lines 1-4 on node pages; 1-4 on handheld) and `mesh.help`
   (one line) are para sources.
5. **Para `"fit": true`:** each line is drawn at `scanr::fitScale(line, rect.w - 2*text_x, scale)`. Without the key, para draws as in 4b.
6. **FLEET SETTINGS** is a new action, `open:fleet` (Attune on its NODES tab, as `node-tune` does today). `go:attune` would
   open Attune on its first tab.
7. **Mesh actions:** `mesh:prev`, `mesh:next`, `mesh:scanning`, `mesh:connection`, `mesh:network`, `mesh:enroll`, `mesh:reset`,
   allowed only on the Mesh engine screen. **Domain actions:** `range:-`, `range:+`, allowed only on the Domain engine screen.
   `filter:located` (existing) on the header band.
8. **No threat row on Domain** (spec correction c). The `domain.rows` fields are `label`, `band`, `rssi`, `chan`, `mac` and
   `key` (read the cells from the survey §2). `open` on a row opens device detail by key.
9. **Map block keys:** `rect` only, plus the ink roles v1 uses (survey §2), all defaulting to v1's colours. Refused: width under
   104 or over the body, or height under 80 (Task 2 confirms both bounds against `radarGeom`). The device projects dots and the track
   with the **map block's radius** (`v2dev::mapRadius()`, which is v1's 65 for the built-in theme). Without that, a themed map
   would scale wrongly.
10. **MESHDEMO n** console command (fake nodes in the Mesh store, like OMENSDEMO), because the bench has no nodes.

## Review Focus

1. **The node count changes while a node page is showing** (a node drops off, or MESHDEMO 0): the page clamps as v1 does,
   the modes follow the clamped page, and no stale node text stays on screen. (Task 5: `mesh_node_vanishes`.)
2. **A mode flip under a finger** (NETWORK pressed, so ENROLL appears where the finger is): no tap fires until the finger lifts.
   (Task 5: `mesh_mode_flip_cancels_press`.)
3. **The Domain list reorders or shrinks between touch-down and lift:** the lift opens the row it went down on, by key, or
   nothing. (Task 5: `domain_open_after_reorder`.)
4. **Range at its ends** (−at the smallest, +at the largest): it clamps, the label and the map stay identical to v1, and no
   redraw storm follows. (Task 5: `range_clamps`.)
5. **The longest real strings** (a node line of 47 chars, `PAIR 120S`, a 4-digit node count in the hint): they fit as v1 does
   and are never cut at 31. (Task 3: `mesh_longest_strings`.)

---

### Task 1: Extract v1 page text and map drawing; widen modes; block budget (no pixel change)

**Files:** Modify `ui/mesh_render.h`, `ui/domain_render.h`, `ui/v2/limits.h`, `ui/v2/runner.h/.cpp`, `ui/v2/draw.cpp`. Test: `sim/test_v2_draw.cpp`, the existing v1 tests.

**Interfaces:**
- Produces: `struct mshr::PageText { char title[32], hint[32], enroll[32], line[5][96], help[96]; uint8_t nLines; uint8_t kind; bool stale, pairing; }`,
  where `kind` is 0 handheld, 1 node scanning, 2 node connection, 3 network; `void mshr::pageText(const MeshScene&, PageText&)`;
  `void domr::drawMap(scanr::S&, uieng::Rect map, const DomainScene&)`, which draws the panel, lattice, rings, crosshair, track, dots,
  counts and range label inside `map` exactly as `composeStrip` does today. `v2run::Runner` mode mask is `uint16_t`.
  `MAX_BLOCKS_PER_SCREEN = 64`.

- [ ] **Step 1: RED:** `page_text_matches_draw` (new, in `sim/test_mesh_render.cpp` or the existing Mesh test): for each survey §1 page kind,
  `pageText` gives the strings `composeStrip` paints. It fails to compile.
- [ ] **Step 2:** Extract both functions. `composeStrip` calls them.
- [ ] **Step 3:** Widen the mode mask, and set the limit to 64. Count the blocks of the Task 6 Mesh file draft (survey §1) and write
  the number in the commit message.
- [ ] **Step 4: GREEN:** `make -C sim test`; `test_engine_pixels` unchanged; regress unchanged; `pio run -e ws-c5-35-v2 -e ws-c5-35-engine -e nm-cyd-c5`;
  bss unchanged.
- [ ] **Step 5: Commit** `refactor: mesh page text and domain map as functions; v2 mode mask 16 bits`.

### Task 2: Format: engine mesh/domain, sources, modes, actions, map block, para fit

**Files:** Modify `ui/v2/theme.h` (`B_MAP`, `Block::para.fit`), `ui/v2/data.h` (`Src`, `Mode`, `engineOf`, `paraSrc`), `ui/v2/nav.h`,
`ui/v2/loader.cpp`, `ui/v2/limits.h` (map bounds). Test: `sim/test_v2_loader.cpp`.

**Interfaces:**
- Produces: `Src` `S_MESH_TITLE, S_MESH_HINT, S_MESH_LINE0, S_MESH_LINES, S_MESH_ENROLL, S_MESH_HELP, S_DOMAIN_ROWS, S_DOMAIN_RANGE`,
  named `mesh.title`, `mesh.hint`, `mesh.line0`, `mesh.lines`, `mesh.enroll`, `mesh.help`, `domain.rows`, `domain.range`.
  `paraSrc` is true for `S_MESH_LINES`, `S_MESH_HELP`. `Mode` gets `M_MESH_HANDHELD, M_MESH_NODE, M_MESH_NODE_OK, M_MESH_NODE_STALE, M_MESH_NETWORK,
  M_MESH_SCANNING, M_MESH_CONNECTION, M_MESH_PAIRING` (names in Decision 3). `v2nav::ACT_MESH` (arg 0..6 in Decision 7's order),
  `ACT_RANGE` (arg 0 = −, 1 = +), `ACT_OPEN_FLEET`. `B_MAP` with `Block::map { Color panel, edge, grid, ring, text, dim; }`.
  The name prefixes `mesh.node.`, `mesh.local.`, `mesh.net.` are reserved: the loader refuses them as unknown sources (the B door).

- [ ] **Step 1: RED** in `test_v2_loader.cpp`:
  - `engine_mesh_domain`: both accepted, and `"engine": "attune"` refused, its message listing the accepted names.
  - `mesh_modes`: `"when": "mesh.node_stale"` loads; `mesh.*` modes on a Domain screen are refused with `needs the mesh screen`.
  - `mesh_sources`: `mesh.lines` on a value block is refused; `mesh.help` on a para block is accepted; `mesh.node.dwell` is refused as unknown.
  - `screen_actions`: `mesh:enroll` on Codex and `range:+` on Mesh are refused; `open:fleet` is accepted anywhere.
  - `map_keys`: width 103 refused, width 104 accepted, width beyond the body refused, height under the bound refused, more than one map
    on a screen refused, a map off the Domain screen refused.
  - `para_fit`: `"fit": true` loads, and `"fit": 1` is refused.

  It fails.
- [ ] **Step 2:** Implement with 4b's message shapes.
- [ ] **Step 3: GREEN:** `test_v2_loader` (ASan/UBSan); `make -C sim test`; regress.
- [ ] **Step 4: Commit** `feat(v2): format for mesh/domain engine screens, map block, para fit`.

### Task 3: Sources and projections

**Files:** Create `sim/v2_mesh_domain_fixture.h` (every state in the spec's Testing list, built on the existing Mesh/Domain test stores).
Modify `ui/v2/data.h` (`Scenes` + `mesh`, `domain`), `ui/v2/lists.cpp` (the `domain.rows` Spec row), `ui/v2/draw.cpp` (`read()`),
`ui/v2/project.h` (`v2proj::mesh`, `v2proj::domain(..., int rows, int radius)`). Test: `sim/test_v2_lists.cpp`, `sim/test_v2_draw.cpp`.

**Interfaces:**
- Consumes: Task 1 `mshr::pageText`; Task 2 names.
- Produces: `v2data::Scenes::mesh` (`const mshr::MeshScene*`), `Scenes::domain` (`const domr::DomainScene*`); the runner fills
  the Mesh sources and modes from one `mshr::PageText` per present. `v2proj::domain` at v1's row count and radius 65 equals
  `uiproj::domain`.

- [ ] **Step 1: RED:**
  - `mesh_sources_per_page`: for each fixture page, the source strings equal `pageText`, and exactly the right modes are on.
  - `mesh_longest_strings` (Review Focus 5).
  - `domain_rows_spec`: window = v1's row bands at 56 px, keyed, the fields of Decision 8.
  - `projection_matches_v1`: Domain and Mesh, as in 4b.

  It fails.
- [ ] **Step 2:** Implement.
- [ ] **Step 3: GREEN**, `make -C sim test`, regress. **Commit** `feat(v2): mesh and domain sources, modes, projections`.

### Task 4: Drawing: map block, para fit, new modes

**Files:** Modify `ui/v2/draw.cpp`, `ui/v2/compose.h`. Test: `sim/test_v2_draw.cpp`.

- [ ] **Step 1: RED:**
  - `map_block_equals_v1`: a lone map block at v1's map rect equals the map area of v1 Domain for each fixture.
  - `map_block_moved`: at another legal rect, the drawing stays inside the rect and the lattice is drawn where v1 draws it.
  - `para_fit`: a 47-char line in a 200 px para shrinks to v1's `fitScale` result.
  - `mode16`: a block with `when` set to the 11th mode shows and hides.

  It fails.
- [ ] **Step 2:** Implement. The map block reports a change when its dots, track, range or fix state change, using the test in
  `ui/screen_domain.cpp` near line 117.
- [ ] **Step 3: GREEN**, `make -C sim test`, regress, `make -C sim v2-nofloat-check`. **Commit** `feat(v2): map block, para fit`.

### Task 5: Touch and actions

**Files:** Modify `ui/v2/runner.cpp` (the Domain row open by key beside Codex, survey risk 13), `ui/v2/nav.h`. Test: `sim/test_v2_nav.cpp`, `sim/test_v2_lists.cpp`.

- [ ] **Step 1: RED:**
  - `mesh_actions_navigate`: each `mesh:*` action gives `uieng::meshNavigate`'s page; enroll and reset raise the same request
    flags as v1's hits.
  - The Review Focus tests 1-4.
  - `open_fleet`: lands on Attune's NODES tab.

  It fails.
- [ ] **Step 2:** Implement. **Step 3: GREEN**, `make -C sim test`, regress. **Commit** `feat(v2): mesh and domain actions`.

### Task 6: Built-in Mesh from blocks

**Files:** Modify `ui/v2/builtin/screens/mesh.json`, `ui/v2/builtin_theme.inc` (regenerate with `tools/embed_v2_builtin.py`). Test: `sim/test_v2_builtin.cpp`.

- [ ] **Step 1: RED:** `mesh_matches_v1` covers every fixture page state on all 10 palettes, comparing the whole panel with v1 `composeStrip`.
  It fails on the classic file.
- [ ] **Step 2:** Write the blocks from survey §1 (rects at 480x320; use the rect-parity rule for scale-1 centred labels, risk 9).
  Use one invisible tap block per region, with the looks switched by mode (risk 4). Taps stay at 22 or fewer.
- [ ] **Step 3: GREEN**, `test_engine_pixels` unchanged, `make -C sim test`, regress. **Commit** `feat(v2): built-in Mesh from blocks`.

### Task 7: Built-in Domain from blocks

As Task 6, for `domain.json`. `domain_matches_v1` covers no fix; a fix with 0, 1 and full rows; and each range, on all palettes.
**Commit** `feat(v2): built-in Domain from blocks`.

### Task 8: Host speed gate

Extend 4b's Task 8 gate (`make -C sim bench`, its v2 vs v1 table) to Mesh (each page kind) and Domain (full rows, full dots). Each
must be 1.08x of v1 or better. **Commit** `test(v2): speed gate for mesh and domain`.

### Task 9: Format doc and example theme

`docs/v2/format.md`: the engine names, sources, modes, actions, the map block, para `fit`, and the reserved `mesh.node.*`/`mesh.local.*`/`mesh.net.*`
prefixes (later per-number sources). `docs/v2/examples/blocks-demo`: one restyled Mesh and one Domain with a moved map, which must
pass `test_v2_example`. **Commit** `docs(v2): mesh and domain in the format`.

### Task 10: Device: engine Mesh/Domain, map radius, MESHDEMO, builds, hardware gate

**Files:** `device/engine_adapter.h/.cpp` (branch the Mesh and Domain snapshots on `v2_` (survey risk 11); Domain `listRows`),
`device/v2dev.h/.cpp` (`mapRadius()`), `device/main.cpp` (map radius at :2074-2100, MESHDEMO), `device/capture.cpp` (plotproj cache key
covers the radius). All of these under `UMBRAVOX_V2`.

- [ ] **Step 1:** Build all five envs. Report `.dram0.bss` (must stay 94768).
- [ ] **Step 2:** Hardware: flash `ws-c5-35-v2`, run bootprobe (12/12, heap above 55 KB), then time Mesh and Domain on their own against
  `ws-c5-35-engine` on theme 1, and check Scan stays below 14 ms.
- [ ] **Step 3:** Owner hand checks:
  - (a) Mesh: page through MESHDEMO 3 (handheld, node scanning and connection, a stale node, network), and try ENROLL (PAIR countdown)
    and RESET on the bench.
  - (b) FLEET SETTINGS opens Attune on NODES.
  - (c) Domain with a fix: rows, a row tap opens detail, the header opens Codex located, range −/+ to both ends.
  - (d) blocks-demo: the restyled Mesh and the moved map, with dots placed correctly.
- [ ] **Step 4: Commit** `feat(v2): device runs Mesh and Domain from blocks`.

## Deferred (with their stage)

These move to a later stage: settings controls, Attune, Aspect, Detail, the menu and retiring the classic block (number set
when planned); per-number Mesh sources and the template features they need; a Domain threat row (new behaviour, spec correction c).
4a's and 4b's deferred minors stay deferred.

## Self-review notes

- **Spec coverage:** Mesh sources, modes and actions (Tasks 2-6); Domain rows, map and range (Tasks 2-5, 7); the B door (Task 2
  reserved prefixes, Task 9 doc); pixel identity (Tasks 6-7); speed (Tasks 8, 10); RAM (Tasks 1, 10); hand checks (Task 10).
- **Names used across tasks:** `mshr::PageText/pageText`, `domr::drawMap`, `S_MESH_*`, `S_DOMAIN_*`, `M_MESH_*`, `ACT_MESH/ACT_RANGE/ACT_OPEN_FLEET`,
  `B_MAP`, `Block::map`, `Block::para.fit`, `Scenes::mesh/domain`, `v2proj::mesh/domain`, `v2dev::mapRadius`.
- **Left to the implementer, with the rule:** exact rects, inks and y values come from survey §1-2 and must match v1; each Mesh page
  kind's block count is recorded in Task 1.
