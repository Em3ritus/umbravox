# GRIMOIRE showcase theme and the live seal block: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A GRIMOIRE theme for the Waveshare handheld that restyles every screen in the T-Display's Grimoire look, built on a new
live `seal` block, as the showcase of what the theme builder can do.

**Architecture:** Part A adds a format-2 block type `seal` (scan engine screen only) that draws the Grimoire Seal from live data:
the seal's state machine (`ui/seal_present.h`, taken unchanged from branch `tdisplay-coord`) is fed from the scan scene (nodes,
contacts), and a new renderer draws it into any square rect through the scan strip surface (`scanr::S`). Part B is the theme:
a bundled GRIMOIRE palette, a generated asset set (rune font, nine-slice frames, sigils, candle), and all 12 screens.

**Tech Stack:** C++17 header/impl in `ui/` (host-tested in `sim/`, WASM for the designer), ES modules in `web/designer/`, Node
for the asset generator, PlatformIO for the device.

**Spec:** this plan carries the design (owner chose option B, "dive in", 2026-12-20; Engram `umbravox/decision/grimoire-theme`).
The look comes from Rune's `docs/superpowers/specs/2026-12-17-rites-grimoire-seal-design.md` (palette, seal parts) and the
T-Display seal on branch `tdisplay-coord` (`ui/seal_render.h`, `ui/seal_present.h`).

## Global Constraints

- Work in `.worktrees/grimoire` (branch `grimoire`). Commits: `Em3ritus <152051018+Em3ritus@users.noreply.github.com>`, one trailer
  only: `Co-Authored-By: Claude <noreply@anthropic.com>`. Never push.
- Integer maths only in `ui/` (the C5 has no FPU). No Arduino includes in `ui/`.
- Tests first, RED shown, for every logic change. Run tests as `make -C sim X && ./sim/X` (never grep a stale binary).
- Grimoire colours (exact): ground `#030203`, bone `#C9B897`, ember `#E0412A`, blood `#B8182A`, amber `#B5720B`, error `#FF3B3B`.
- Theme strings: printable ASCII, at most 31 characters; name `GRIMOIRE`, author `Em3ritus`.
- Every theme limit in `docs/v2/format.md` (Limits, Pictures and fonts) holds: animated pictures at most 25600 px per screen,
  art 196608 bytes each and 393216 together, fonts 12800 bytes each, at most 96 blocks per screen.
- The handheld scan frame stays at a median of about 12 ms on the Waveshare; above 14 ms is a regression.
- Nothing transmits: the seal only reads what the handheld already hears.

## Review Focus

1. **No nodes at all (no mesh, fresh boot):** the seal draws its "seeking" form (all ash, still, no core) and never reads past
   `nSealNodes`. Test in Task 3 (`seal_seeking_with_no_feed`).
2. **More than 12 nodes:** only 12 sigil slots exist; a 13th live node takes no slot and nothing is written out of bounds; a node
   keeps its slot while live. Test in Task 3 (`seal_thirteen_nodes_keep_twelve_slots`).
3. **Strip boundaries and clipping:** the seal drawn in 16-row strips equals the seal drawn whole, and no pixel lands outside its
   rect, including a rect touching the panel edge. Tests in Task 3 (`seal_strips_equal_whole`, `seal_stays_in_rect`).
4. **Leaving and returning to Scan, or changing theme while the seal is up:** the state is reset, so no embers from the old rect or
   old palette show. Test in Task 5 (`seal_state_resets_on_enter_and_theme`).
5. **millis() wrap in node ages and the seal's clock:** unsigned differences only; a `now` older than the last step does not jump the
   rotation. Test in Task 3 (`seal_clock_wrap_no_jump`).

---

## Part A: the `seal` block

### Task 1: Bring the seal state machine to main

**Files:**
- Create (from `tdisplay-coord`, unchanged): `ui/seal_present.h`, `ui/coord_view.h`, `sim/test_seal_present.cpp`, `sim/test_coord_view.cpp`
- Modify: `sim/Makefile` (the `test_coord_view` and `test_seal_present` rules from `tdisplay-coord`'s Makefile lines 494 and 502; add both to `TESTS`)

**Interfaces:**
- Produces: `sealp::State`, `sealp::step(State&, const cview::CoordView&, uint8_t activity, uint32_t nowMs)`, `cview::CoordView`,
  `cview::NodeView`, `cview::MAX_NODES` (12), `cview::SlotMap`, exactly as on `tdisplay-coord` a7118ea.

- [ ] **Step 1:** `git checkout tdisplay-coord -- ui/seal_present.h ui/coord_view.h sim/test_seal_present.cpp sim/test_coord_view.cpp`, then add the two Makefile rules.
- [ ] **Step 2:** Run `make -C sim test_seal_present test_coord_view && ./sim/test_seal_present && ./sim/test_coord_view`. Expected: both exit 0.
- [ ] **Step 3:** Run `make -C sim test`. Expected: exit 0.
- [ ] **Step 4:** Commit `feat(seal): bring the Grimoire seal state machine to main (from tdisplay-coord)`. The files are byte-identical to the branch so its later rebase is clean; say so in the body.

### Task 2: The scan scene carries the node list

**Files:**
- Modify: `ui/scan_render.h` (`ScanScene`), `ui/scan_present.h` (presenter setter), `ui/project.h` (`uiproj::scan`)
- Test: `sim/test_project.cpp`

**Interfaces:**
- Produces: in `scanr`: `struct SealNode { uint8_t id[3]; bool live; uint32_t ageS; };` and on `ScanScene`:
  `const SealNode* sealNodes = nullptr; int nSealNodes = 0;` (caller-owned, like `blips`). Presenter:
  `void sealNodes(const SealNode* rows, int n)` on the scan presenter. `uiproj::scan` fills it from the same node source
  `uiproj::mesh` uses for `addNode`, at most `cview::MAX_NODES` rows, into storage owned by the presenter.

- [ ] **Step 1: Write the failing test** `project_scan_carries_seal_nodes` in `sim/test_project.cpp`: a state with 3 nodes
  (ids `..:01`, `..:02`, `..:03`; the second not live, age 75 s) projects to `nSealNodes == 3`, `sealNodes[1].live == false`,
  `sealNodes[1].ageS == 75`, ids equal the mesh page's rows. A state with 14 nodes gives `nSealNodes == 12`.
- [ ] **Step 2:** `make -C sim test_project && ./sim/test_project`. Expected: FAIL (no member `sealNodes`).
- [ ] **Step 3:** Implement the fields, the setter and the projection.
- [ ] **Step 4:** `make -C sim test_project && ./sim/test_project` then `make -C sim test`. Expected: exit 0.
- [ ] **Step 5:** Commit `feat(scan): the scan scene carries the node list for the seal`.

### Task 3: The seal renderer for any square rect

**Files:**
- Create: `ui/v2/seal_block.h`, `ui/v2/seal_block.cpp`
- Modify: `sim/Makefile` (`V2_FRAME_SRC`/deps gain `seal_block.cpp`; new test and bench rules), `tools/build-designer-wasm.sh` (source list)
- Test: `sim/test_seal_block.cpp`; bench `sim/bench_seal_block.cpp`

**Interfaces:**
- Consumes: Task 1's `sealp::State`/`step`, Task 2's `ScanScene::sealNodes`.
- Produces (namespace `v2seal`):
  - `struct Inks { uint16_t ground, bone, ember, blood, ash, violet; };`
  - `Inks defaultInks();` (from the active palette: ground `void`, bone `bone`, ember `liveHi`, blood `sweep`, ash `dim`, violet `witch`)
  - `uint8_t activity(const scanr::ScanScene& sc);` contacts heard in the last 10 s (`blips` with age < 10000 ms), sqrt curve, 0 at none, 255 at 40 or more.
  - `struct Feed { cview::SlotMap slots; };` owned by the caller (no statics: one per runner).
  - `void feed(Feed& f, sealp::State& st, const scanr::ScanScene& sc, uint32_t nowMs);` builds a `cview::CoordView` from
    `sealNodes` (assigned = linked = `nSealNodes > 0`; per node `live`, `sinceReportMs = ageS * 1000` saturating at
    `UINT32_MAX`, slot from `f.slots.slotFor`, a node with no free slot is skipped) and calls `sealp::step(st, view, activity(sc), nowMs)`.
  - `void draw(scanr::S& s, const v2theme::Rect16& r, const sealp::State& st, const Inks& k);` draws only rows of `s` inside `r`.
  - `constexpr int MIN_SIDE = 120, MAX_SIDE = 300;` radius `R = (side - 4) / 2`; every T-Display measurement (radius 80) scales by `R/80` in integer maths.

**What it draws** (the T-Display seal, scaled; T-Display parts in `tdisplay-coord:ui/seal_render.h` lines 260-330 are the reference):
outer double ring (R bone, R-2 ash); 24 runes of inscription at 0.89R turning with `st.rotOuter` (runes from the radar's existing
rune glyphs in `ui/scan_render.h`); a tick ring at 0.8R (120 ticks, every 5th long) and a ring at 0.7R turning with `st.rotInner`;
a faint bone {7/2} under a blood {7/3} at 0.675R brightening to ember with activity; an inner ring at 0.325R with 12 runes; the
ember core sized by activity; `st`'s embers and sparks; 12 node sigils (a rune in a small circle on violet) on a ring at 0.93R
inside the rect corners' room, lit ember on a fresh report, bone when live, ash and dashed when quiet; final form and seeking as
`st` says. No per-pixel haze table: the ground is flat `k.ground` with a blood glow drawn as 3 concentric filled discs of
decreasing blend (cost budget).

- [ ] **Step 1: Write the failing tests** in `sim/test_seal_block.cpp`:
  - `seal_seeking_with_no_feed`: empty scene, side 208: draw succeeds, no ember or blood pixel inside the rect (all ash/bone/ground).
  - `seal_lights_live_nodes`: 5 live nodes: exactly 5 sigil discs hold the bone or ember ink, 7 hold ash.
  - `seal_thirteen_nodes_keep_twelve_slots`: 13 live rows (ASan build): no fault, 12 lit sigils; then node 3 drops out and a new one
    appears: the other 11 keep their slots (compare sigil centres' ink before and after).
  - `seal_strips_equal_whole`: one frame drawn into a 480x320 buffer whole and again in 16-row strips: identical pixels.
  - `seal_stays_in_rect`: a rect at `[280, 116, 200, 204]` (touching the right and bottom edges): every pixel outside it is the
    sentinel fill.
  - `seal_inks_follow_the_block`: changing `Inks::ember` changes pixels; changing nothing gives the same hash.
  - `seal_clock_wrap_no_jump`: feed at `now = 0xFFFFFF00` then `now = 0x00000040`: `rotOuter` advances by the 0x140 ms step only.
  - `seal_golden`: hashes for side 208 at seeking, 5 live and 12 live (final form) frames; fill in the hash values from the first
    green run and write the PNGs to `private/renders/seal-block-*.png` for the owner (tooling as `tdisplay-coord:sim/seal_png.cpp`).
- [ ] **Step 2:** `make -C sim test_seal_block && ./sim/test_seal_block`. Expected: FAIL (no `ui/v2/seal_block.h`).
- [ ] **Step 3:** Implement `seal_block.{h,cpp}`.
- [ ] **Step 4:** Run the test. Expected: all pass. Look at the PNGs; if the seal does not read as the T-Display seal, fix before going on.
- [ ] **Step 5: Bench** `sim/bench_seal_block.cpp`: median ms to draw side 208 at 12 live, and the radar block at its largest
  (`v2scan::radar` at side 209) for comparison. `make -C sim bench_seal_block && ./sim/bench_seal_block`. Expected: seal ≤ 1.5x the
  radar. If not, cut cost (fewer runes per frame redraw, cached ring trig) before going on.
- [ ] **Step 6:** `make -C sim test`; commit `feat(v2): the seal block's renderer, the Grimoire seal in any square`.

### Task 4: The loader accepts `seal`

**Files:**
- Modify: `ui/v2/theme.h` (`B_SEAL` after `B_ALERT`, its inks on `Block`), `ui/v2/loader.cpp` (kTypes, kAllowed, size and
  screen checks, "one per screen" list), `ui/v2/limits.h` (`MIN_SEAL_BOX 120`, `MAX_SEAL_BOX 300`)
- Test: `sim/test_v2_loader.cpp`

**Interfaces:**
- Produces: `v2theme::B_SEAL`; JSON `{"type":"seal","rect":[x,y,s,s],"when":..,"inks":{"ground","bone","ember","blood","ash","violet"}}`,
  each ink any colour the loader takes (role, `#rrggbb`, `mix:`), missing inks default as Task 3's `defaultInks`.

- [ ] **Step 1: Write the failing tests** (exact refusal strings):
  - accepts a scan engine screen with `{"type":"seal","rect":[136,56,208,208]}`.
  - `screen "x": block N: seal needs the scan screen` (seal on the mesh screen).
  - `screen "x": block N: seal must be square` (`[0,0,200,208]`).
  - `screen "x": block N: seal must be 120 to 300 px` (side 100 and side 310 inside the panel).
  - a second seal on a screen is refused like a second radar (same message form the one-per-screen check uses).
  - `screen "x": block N: bad inks` for `{"inks":{"glow":"red"}}`; `bg`, `on_tap` on a seal refused as unknown keys.
- [ ] **Step 2:** `make -C sim test_v2_loader && ./sim/test_v2_loader`. Expected: FAIL.
- [ ] **Step 3:** Implement. Keep `kNTypes == B_SEAL + 1` in the static_assert.
- [ ] **Step 4:** Run the loader test, then `make -C sim test`. Expected: exit 0.
- [ ] **Step 5:** Commit `feat(v2): the loader takes a seal block on the scan screen`.

### Task 5: The runner draws the seal and repaints it only when it moves

**Files:**
- Modify: `ui/v2/draw.cpp` (`case B_SEAL`), `ui/v2/draw.h` (draw gets the runner's seal state), `ui/v2/runner.h`
  (one `sealp::State` and one `v2seal::Feed` per runner; `feed` once per present; signature and motion for the seal)
- Test: `sim/test_v2_runner.cpp`, `sim/test_v2_draw.cpp`

**Interfaces:**
- Consumes: Task 3's `feed`, `draw`, Task 4's `B_SEAL`.
- Produces: the seal's motion value is `st.rotOuter ^ (st.rotInner << 10) ^ frame tick` where the tick advances every 66 ms (the
  T-Display's cadence): the seal's rect repaints at most ~15 times a second, and not at all while the state is unchanged (seeking).

- [ ] **Step 1: Write the failing tests:**
  - `seal_repaints_on_its_tick` (runner): two presents 10 ms apart: the seal rect is clean the second time; 70 ms later it is dirty.
  - `seal_still_when_seeking`: no nodes, no contacts: after the first frame, presents 1 s apart leave the seal rect clean.
  - `seal_state_resets_on_enter_and_theme`: present with 12 live (embers alive), leave Scan, enter again: the state equals a fresh
    `sealp::State`; same after a theme change.
  - `v2_draw_seal_matches_block` (draw): a screen holding only the seal draws the same pixels as Task 3's `draw` for that rect.
- [ ] **Step 2:** Run both tests. Expected: FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** Run them, then `make -C sim test` and `make -C sim regress` (the baseline must not change: no built-in screen has a seal). Expected: exit 0, 0 images changed.
- [ ] **Step 5:** Commit `feat(v2): the runner draws the seal and repaints it on its own tick`.

### Task 6: The speed meter counts the seal

**Files:**
- Modify: `ui/v2/meter.h`, `ui/v2/meter_weights.inc`, `sim/bench_v2_weights.cpp`
- Test: `sim/test_v2_meter.cpp`

**Interfaces:**
- Produces: a seal weight measured the way the radar's was (`bench_v2_weights`), so a scan screen with a seal meters its true cost.

- [ ] **Step 1: Write the failing test** `meter_counts_the_seal`: the built-in scan screen with its radar replaced by a seal of the
  same side meters no lower than the radar version and is not "too slow" at side 208.
- [ ] **Step 2:** Run `make -C sim test_v2_meter && ./sim/test_v2_meter`. Expected: FAIL.
- [ ] **Step 3:** Measure with `make -C sim bench_v2_weights && ./sim/bench_v2_weights`, add the weight, comment its source and date like the radar's.
- [ ] **Step 4:** Run the test and `make -C sim test`. Expected: exit 0.
- [ ] **Step 5:** Commit `feat(v2): the speed meter weighs the seal`. Board refit is Task 12.

### Task 7: The designer offers the seal

**Files:**
- Modify: `web/designer/v2/js/newblock.js` (a "Seal" entry on the scan screen, default rect `[136,56,208,208]`),
  `web/designer/v2/js/props.js` (six ink pickers, square-lock on resize), `web/designer/v2/js/panel.js`, friendly names
- Test: `web/designer/test/v2-props.test.mjs`, `web/designer/test/v2-friendly.test.mjs`

- [ ] **Step 1: Write the failing tests:** the new-block menu on a scan screen lists "Seal" and inserts the default rect; on the
  mesh screen it does not; the props panel shows the six inks; resizing keeps w == h; the loader refusals of Task 4 read friendly.
- [ ] **Step 2:** `tools/build-designer-wasm.sh && npm test`. Expected: the new tests FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `npm test`. Expected: all pass.
- [ ] **Step 5:** Commit `feat(designer): place and style a seal block`.

### Task 8: Document the seal block

**Files:** Modify `docs/v2/format.md` (block table row and a `### The seal block` section: keys, inks and defaults, size, scan only,
one per screen, what it shows, its repaint cadence), `CHANGELOG.md`.

- [ ] **Step 1:** Write the section from Tasks 3-5's interfaces (no new claims).
- [ ] **Step 2:** Commit `docs(v2): the seal block`.

## Part B: the GRIMOIRE theme

### Task 9: The GRIMOIRE palette, bundled

**Files:**
- Create: the palette pack source in the folder `tools/generate_bundled_themes.py` reads (same layout as `glacier`)
- Modify: `tools/generate_bundled_themes.py` (`FOLDERS` gains `grimoire`), `ui/palette.h` (`TH_GRIMOIRE` before `TH_COUNT`),
  the generated tables, `docs/theme-packs.md` (bundled list)
- Test: `sim/test_bundled_themes.cpp`, `sim/test_contrast.cpp`, `sim/test_palette.cpp`

**Role colours** (the 20 roles; data colours stay apart from each other and from the chrome):
`void #030203, panel #0D0708, grid #1A1012, edge #3A2420, edgeLit #6E3A2A, dim #6A5E52, text #C9B897, bright #EFE3C8,
witch #3C1A48, witchHi #7A3E90, bone #C9B897, sweep #B8182A, sweepHi #E0412A, live #E0412A, liveHi #FF7A3A,
magenta #E05A7A, ice #8FB0C8, green #8DAA5A, amber #B5720B, red #FF3B3B`.

- [ ] **Step 1: Write the failing tests:** `TH_GRIMOIRE` exists, `themeName(TH_GRIMOIRE)` is `"GRIMOIRE"`, its `VOID` and `TEXT`
  are the colours above, and it passes the readability check every bundled palette passes.
- [ ] **Step 2:** Run the three tests. Expected: FAIL.
- [ ] **Step 3:** Add the pack, regenerate, add the enum value. If the readability check refuses a colour, lighten that one colour only and note it.
- [ ] **Step 4:** `make -C sim test`. Expected: exit 0. Note in `CHANGELOG.md`: SD palette packs' ids move up by one (a saved SD pack choice falls back once).
- [ ] **Step 5:** Commit `feat(palette): GRIMOIRE, the T-Display seal's palette, bundled`.

### Task 10: The asset generator

**Files:**
- Create: `tools/gen-grimoire.mjs` (writes `docs/v2/examples/grimoire/art/*.art` and `fonts/*.fnt` through
  `web/designer/js/artfmt.js` `imageToArt`/`artToBin` and `web/designer/js/fontfmt.js` `encodeFont`), the generated files
- Test: `web/designer/test/gen-grimoire.test.mjs`

**Assets** (drawn in code, palette indices from the colours above; all original):
- `carved.fnt`: a 12 px carved-capital face (A-Z, 0-9, `.-:/%+` and space; serifed, angular, chisel cuts) for titles.
- `runes.fnt`: a 9 px face whose letters are angular rune shapes (one per A-Z) for inscriptions and decoration.
- `frame.art`: nine-slice panel frame, double rule (bone over ash) with a small cross at each corner; slice `[6,6,6,6]`.
- `rule.art`: title underline, 240x6: double rule with inscription ticks every 6 px.
- `sigil.art`: 28x28 menu sigil disc (rune ring in a circle on violet), nine-slice-free.
- `candle.art`: 16x40, 4 frames at 120 ms, a flickering candle (animated area 640 px).
- `embers.art`: 120x60, 6 frames at 100 ms, rising embers for idle screens (7200 px).

- [ ] **Step 1: Write the failing tests:** the script run twice gives byte-identical files; each file is under its cap and the art
  total under 393216; each font has every glyph listed above; `frame.art` reads back (`readArt`) at its size with 1 frame.
- [ ] **Step 2:** `npm test`. Expected: FAIL (no script).
- [ ] **Step 3:** Write the script, run it, write a contact sheet PNG of every asset to `private/renders/grimoire-assets.png`.
- [ ] **Step 4:** `npm test`. Expected: pass.
- [ ] **Step 5:** Commit `feat(themes): GRIMOIRE's generated runes, frames and sigils`.

### Task 11: The theme's screens

**Files:**
- Create: `docs/v2/examples/grimoire/theme.json`, `sets/crown.json` (header), `sets/altar.json` (footer nav),
  `screens/{scan,domain,codex,menu,mesh,omens,echoes,attune,aspect,detail,files,themes}.json`
- Modify: `sim/test_v2_gallery.cpp` (gallery entry `{"grimoire", "GRIMOIRE", pal::TH_GRIMOIRE}`), `sim/Makefile` (its JSON deps),
  `tools/assemble-designer.sh` (gallery loop gains `grimoire`), `tools/v2-preview.mjs` and the WASM preview's palette list (GRIMOIRE
  selectable by its id, the usage line updated, `web/designer/test/v2-preview-tool.test.mjs` extended), `docs/v2/examples/README` or the gallery list in `docs/theme-packs.md`

**Layout** (every screen in the carved font for titles, `frame.art` panels, `rule.art` under titles; nothing laid out like the
built-in, cvlt, slick or cosmic-muffin):
- **crown** (top 36 px): screen title centred in `carved.fnt` between two `rule.art` halves; battery and SD indicators as small
  rune-framed values at the corners.
- **altar** (bottom 40 px): five `sigil.art` buttons on an arc of baseline offsets (centre highest), labels in `runes.fnt` under
  each: scan, codex, mesh, omens, menu.
- **scan:** the seal centred (`[136,38,208,208]`, side 208 fits between crown and altar), counts as three carved tablets left
  (2.4, 5 GHz, BLE in the band inks) and channel and spectrum right in frames; alert blocks use the `ward` and `summon` rites.
- **menu:** a circle of 8 sigil buttons round a still seal picture made from `embers.art`, each labelled in carved caps.
- **codex, echoes, omens, files:** lists in a single tall `frame.art` "page" with rune ticks as the scrollbar, row ink bone, the
  band ink in the first cell, `candle.art` at the page's top corners.
- **mesh:** para in a framed page, node count in a large carved value.
- **domain:** the map with blood and ember inks inside a frame. **detail:** chart in ember, facts in bone.
- **attune, aspect:** controls as framed tablets; the touchpad edged in ember.
- **themes:** the theme picker in a framed page.

- [ ] **Step 1: Write the failing test:** add the gallery entry; `make -C sim test_v2_gallery && ./sim/test_v2_gallery`. Expected:
  FAIL (no folder).
- [ ] **Step 2:** Write the theme. Render it: `tools/build-designer-wasm.sh && node tools/v2-preview.mjs docs/v2/examples/grimoire --palette <GRIMOIRE id> --out private/renders/grimoire`.
  Expected: exit 0, every screen's meter status not "too slow".
- [ ] **Step 3:** Run the gallery test (load, reach, fit, meter, differ). Expected: exit 0. Then `make -C sim test` and `npm test`.
- [ ] **Step 4:** Commit `feat(themes): GRIMOIRE, every screen in the seal's look`.

### Task 12: On the handheld

- [ ] **Step 1:** `~/.platformio/penv/bin/pio run -e ws-c5-35-engine -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator`. Expected: SUCCESS.
- [ ] **Step 2:** Flash the Waveshare with `esptool --no-stub` (`docs/lessons.md` #15; Rune closed). Install the theme:
  `tools/sdput.py /dev/ttyACM0 put` each file under `/themes/grimoire/`, then `reboot`.
- [ ] **Step 3:** `~/.platformio/penv/bin/python tools/bootprobe.py --port /dev/ttyACM0` with the GRIMOIRE theme and palette
  chosen, touching the screen during the probe. Expected: 12/12 clean, scan median ≤ 14 ms. Over 14 ms: cut the seal's cost (Task 3
  Step 5), not the budget.
- [ ] **Step 4:** If the meter's estimate and the board differ by more than its stated accuracy, refit the seal weight from the
  board numbers (`tools/meterprobe_v2.py`) and commit.
- [ ] **Step 5:** The owner looks at every screen on the device; fix what they call out; then the branch review.
