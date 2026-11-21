# UMBRAVOX 2.0 Stage 6a (Menu, Detail) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Menu and Detail become engine screens drawn from blocks on `ws-c5-35-v2`, pixel-identical to v1.4 in every
state and as fast. Detail uses firmware-worded value sources, page modes and a new `chart` block that draws with today's
chart code. The runner's mode mask becomes 64 bits.

**Architecture:** This is stage 5's pattern. `"engine": "menu" | "detail"` keeps v1's router, engine, adapter state and
touch gate on that screen, and the runner draws the screen from blocks. Detail page and client offset stay where v1 keeps
them (`nav.detailPage`, `clientOffset`); the actions emit v1's `DetailPage` / `ClientPage` hits. The Detail wording and
the RSSI chart are **extracted** from `ui/detail_render.h` into functions v1 and v2 both call, so each exists once. The
Menu's label mode comes from `menr::MenuScene::plain`.

**Tech Stack:** C++17 (host g++ with ASan/UBSan; ESP32-C5 via PlatformIO/pioarduino), Python 3 (the embed tool).

**Spec:** `docs/superpowers/specs/2026-11-21-v2-stage6a-menu-detail-design.md` (binding: Goals, Anti-goals, "The design",
"Answers from the builder check", owner decisions approved 2026-11-21). Parent: `docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md`.
As built: stage 5 plan `docs/superpowers/plans/2026-11-20-v2-stage5-mesh-domain.md` (its Global Constraints and Decisions
hold unless restated), `docs/v2/format.md`. Facts with file:line: `private/agent/notes/stage6-survey.md` §1.3, §1.4, §4, §6
(local). Owner calls: Engram `umbravox/decision/v2-stage6-owner-calls`.

## Global Constraints

- All of stage 5's Global Constraints, verbatim, with these changes. Worktree: `.worktrees/v2-stage6a`, branch `v2-stage6a`, cut
  from `main` at the commit that adds this plan.
- **v1 code exception (this stage only):** `ui/detail_render.h` may be refactored to extract `detr::detailText` and
  `detr::drawChart` (Task 1). The refactor changes no pixel: `test_engine_pixels`, every v1 test and the CYD regress stay
  unchanged. No other file under `ui/` outside `ui/v2/` changes.
- **Integer maths in `ui/v2/`** (`make -C sim v2-nofloat-check`).
- **Pixel identity:** the built-in theme hashes to the 480-wide `sim/engine_pixels.inc` entries on every screen and palette,
  and Menu and Detail through blocks equal v1 `composeStrip` over the whole panel for every Task 6-7 fixture state on all 10
  palettes. Never fixed by editing `engine_pixels.inc`.
- **Speed:** hardware draw median within 1 ms of `ws-c5-35-engine` on Menu and on Detail, each timed on its own (PERF dump,
  `[eng]`). Scan `draw_avg` and `[eng]` measured on this branch's merge base first (`docs/lessons.md` #20) and not worse by
  more than 0.3 ms. Host: 1.08x of v1 or better.
- **Memory:** `.dram0.bss` does not grow (94768); boot heap_min within 256 B of 47684. Report both per device task.
- **Taps:** at most `MAX_TAPS` 22 per screen; every v1 Menu/Detail tap is re-made by exactly one block.
- Passive only. New actions reach only what today's taps reach (MORE, client prev/next, BACK, the six menu tiles).
- Commits: `Co-Authored-By: Claude <noreply@anthropic.com>` only.

## Decisions this plan makes (owner: overrule here; least certain first). None changes pixels vs v1.4.

1. **Value `clip` key** (`"clip": N`, 4..95): before `fit`, a string longer than N chars becomes its first N-3 chars plus
   `...`, as v1's fact and client lines (survey §4.10). The theme sets N; the built-in uses v1's `(w-6)/6` for its rects. A
   char count, not a pixel rule, so it is exact and cheap.
2. **Detail text is one projection** `detr::DetailText`, formatted once per present by the runner (as `mshr::PageText`).
   Sources read it; none calls `snprintf` itself.
3. **`band` ink** (a new `Color` kind, name `"band"`): the device's band colour (`domr::bandColor` of the Detail scene's
   band), allowed on the Detail screen only. Used by `detail.band`'s block and the chart's bars.
4. **Chart block keys:** `rect` plus inks `panel`, `edge`, `text` (defaults v1's). Refused: height under 16, outside the body,
   more than one per screen, off the Detail screen.
5. **Client rows are value sources, not a list:** `detail.client0.l0..l2`, `detail.client1.l0..l2` (six values). A list block
   would bring row taps, an offset and a frozen order that Detail does not have; six values are simpler and cannot open anything.
6. **Mask `uint64_t`** in `v2draw::modeBits`, `shownUnder`, `compose.h` and `Runner::modeBits_`; `static_assert(M_N <= 64)`.

## Names (Interfaces shared by all tasks)

- `struct detr::DetailText { char name[40], addr[32], band[16], rssi[12], page[6], auth[48], cipher[48], where0[48], where1[48],
  seen[48], threat[48], why[64], fact[7][96], cHead[40], cRange[40], cDrops[40], client[2][3][96]; uint8_t authTone, cipherTone,
  threatTone, dropsTone; }` (tones are `v2data` tone indices); `void detr::detailText(const DetailScene&, DetailText&)`;
  `void detr::drawChart(scanr::S&, uieng::Rect r, const DetailScene&, Color panel, Color edge, Color text)`. Task 1 fixes the
  array sizes from the longest v1 strings and records them.
- `Src`: `S_DETAIL_NAME, _ADDR, _BAND, _RSSI, _PAGE, _AUTH, _CIPHER, _WHERE0, _WHERE1, _SEEN, _THREAT, _WHY, _FACT0.._FACT6,
  _CHEAD, _CRANGE, _CDROPS, _C0L0.._C1L2`, named `detail.name` ... `detail.fact6`, `detail.clients.head`, `.range`, `.drops`,
  `detail.client0.l0` ... `detail.client1.l2`. The prefix `detail.raw.` is reserved (refused as unknown).
- `Mode`: `M_MENU_BRAND, M_MENU_PLAIN` (`labels.brand`, `labels.plain`; engine menu); `M_DETAIL_GONE, M_DETAIL_PAGE0, _PAGE1,
  _PAGE2, M_DETAIL_BLE, M_DETAIL_LOCATED, M_DETAIL_C_UNAVAIL, M_DETAIL_C_NONE, M_DETAIL_C_DROPS, M_DETAIL_C_PREV,
  M_DETAIL_C_NEXT` (`detail.gone`, `detail.page0..2`, `detail.ble`, `detail.located`, `detail.clients.unavailable`, `.none`,
  `.drops`, `.prev`, `.next`; engine detail). M_N = 25.
- `v2nav::ACT_DETAIL` (arg 0 `detail:more`, 1 `client:prev`, 2 `client:next`), Detail screen only.
- `B_CHART`, `Block::chart { Color panel, edge, text; }`; `Block::value.clip` (`uint8_t`, 0 = none).
- `v2data::Scenes::menu` (`const menr::MenuScene*`), `Scenes::detail` (`const detr::DetailScene*`); `Ctx::dtext`
  (`const detr::DetailText*`, null: sources format from `sc.detail` themselves, slower but equal).

## Review Focus

1. **The device goes away while Detail is showing** (it ages out): `detail.gone` turns on, only BACK and `GONE` remain, no
   stale header or chart pixels, and a tap where MORE was does nothing. (Task 5: `detail_goes_gone`.)
2. **The client list shrinks under its offset on page 2** (clients age out between presents): the offset clamps as v1 does,
   `.prev`/`.next` follow, and the range line matches v1. (Task 5: `clients_shrink_under_offset`.)
3. **LABELS flipped on Aspect, then back to Menu:** the other label set shows on the first frame, with no pixels left from the
   old words. (Task 6: `menu_label_flip`.)
4. **Longest real strings:** a 32-char SSID, `<HIDDEN>`, a fact line longer than the clip, a 3-digit client count: each
   fits or clips exactly as v1 and nothing is cut by a `DetailText` array. (Task 3: `detail_longest_strings`.)
5. **BACK from Detail opened from Domain, and from a Scan threat:** each returns to its origin with scope, scroll and range
   as before; BACK never pops the v2 history instead. (Task 5: `detail_back_origins`.)

---

### Task 1: Extract Detail text and chart; widen the mode mask (no pixel change)

**Files:** Modify `ui/detail_render.h`, `ui/v2/data.h`, `ui/v2/draw.h`, `ui/v2/draw.cpp`, `ui/v2/compose.h`, `ui/v2/runner.h`.
Test: `sim/test_detail_render.cpp` (or the existing Detail test), `sim/test_v2_draw.cpp`, the existing v1 tests.

**Interfaces:** Produces `detr::DetailText`, `detr::detailText`, `detr::drawChart` (Names); the 64-bit mask (Decision 6).

- [ ] **Step 1: RED:** `detail_text_matches_draw`: for Wi-Fi pages 0/1/2, BLE 0/1 and GONE, `detailText` gives the strings
  `composeStrip` paints (compare with a recording canvas or by rendering text-only). `mode64`: a block under a mode index 40
  shows and hides. Both fail to compile.
- [ ] **Step 2:** Extract both functions; `composeStrip` calls them. Keep the chart step quirk `span/(histN-1>0?histN:1)`.
- [ ] **Step 3:** Widen the mask (Decision 6). Size the `DetailText` arrays from the longest v1 strings; write them in the commit body.
- [ ] **Step 4: GREEN:** `make -C sim test`; `test_engine_pixels` unchanged; regress unchanged; `make -C sim v2-nofloat-check`;
  `pio run -e ws-c5-35-v2 -e ws-c5-35-engine -e nm-cyd-c5`; bss unchanged.
- [ ] **Step 5: Commit** `refactor: detail text and chart as functions; v2 mode mask 64 bits`.

### Task 2: Format: engine menu/detail, sources, modes, actions, chart block, band ink, value clip

**Files:** Modify `ui/v2/theme.h` (`B_CHART`, `Block::chart`, `Block::value.clip`, band `Color` kind), `ui/v2/data.h`
(`Src`, `Mode`, `engineOf`), `ui/v2/nav.h` (`ACT_DETAIL`, `actionEngine`), `ui/v2/loader.cpp` (`kEngines` :753, its error text),
`ui/v2/limits.h` (chart bound 16). Test: `sim/test_v2_loader.cpp`.

**Interfaces:** Consumes Names. Produces the loader accepting every name in Names.

- [ ] **Step 1: RED** in `test_v2_loader.cpp`:
  - `engine_menu_detail`: both accepted; `"engine": "attune"` refused, the message listing the accepted names.
  - `menu_detail_modes`: `"when": "labels.plain"` loads on Menu; `detail.page2` on Menu is refused with `needs the detail screen`.
  - `detail_sources`: `detail.fact6` on a value block loads; on a para block refused; `detail.raw.ssid` refused as unknown;
    `detail.name` on Codex refused.
  - `detail_actions`: `detail:more` and `client:next` on Codex refused; on Detail accepted.
  - `chart_keys`: height 15 refused, 16 accepted, outside the body refused, two charts refused, a chart on Domain refused.
  - `band_ink`: `"ink": "band"` on Detail loads, on Scan refused.
  - `value_clip`: `"clip": 61` loads; `3`, `96` and `"61"` refused.

  It fails.
- [ ] **Step 2:** Implement with stage 5's message shapes.
- [ ] **Step 3: GREEN:** `test_v2_loader` (ASan/UBSan); `make -C sim test`; regress.
- [ ] **Step 4: Commit** `feat(v2): format for menu/detail engine screens, chart block, band ink, value clip`.

### Task 3: Sources, modes and projections

**Files:** Create `sim/v2_menu_detail_fixture.h` (every state in the spec's Testing list: Menu brand/plain; Detail Wi-Fi
pages 0/1/2, BLE 0/1, GONE, open auth, located and not, threat HIGH/MED/LOW/none, history 0 and 28, clients
unavailable/none/1/2/paged, drops nonzero, the Review Focus 4 strings). Modify `ui/v2/data.h` (`Scenes`, `Ctx::dtext`),
`ui/v2/draw.cpp` (`read()`, `modeBits`), `ui/v2/project.h` (`v2proj::menu`, `v2proj::detail`). Test: `sim/test_v2_draw.cpp`.

**Interfaces:** Consumes Tasks 1-2. Produces `v2proj::menu(menpres::MenuStore&, ...)` and `v2proj::detail(detpres::DetailStore&, ...)`
equal to `uiproj::menu`/`uiproj::detail` (`ui/project.h:124`, `:237`); the runner fills `Ctx::dtext` once per present.

- [ ] **Step 1: RED:**
  - `detail_sources_per_state`: for each fixture state, every source string equals `detailText`, tones as v1's inks, and exactly
    the right modes are on (page modes exclusive; none but `gone` when gone).
  - `menu_modes`: exactly one of `labels.brand`/`labels.plain` is on, from `MenuScene::plain`.
  - `detail_longest_strings` (Review Focus 4).
  - `projection_matches_v1`: Menu and Detail, as stage 5.

  It fails.
- [ ] **Step 2:** Implement. `clients.prev`/`.next` follow v1's arrow gating (`layout_engine.h:762-770`).
- [ ] **Step 3: GREEN**, `make -C sim test`, regress. **Commit** `feat(v2): menu and detail sources, modes, projections`.

### Task 4: Drawing: chart block, band ink, value clip

**Files:** Modify `ui/v2/draw.cpp`, `ui/v2/compose.h`. Test: `sim/test_v2_draw.cpp`.

- [ ] **Step 1: RED:**
  - `chart_block_equals_v1`: a lone chart at v1's spark rect (480 wide: h 44) equals v1's chart area, history 0, 1, 2 and 28.
  - `chart_block_moved`: at a 16 px high and a 200 px wide legal rect, the drawing stays inside the rect.
  - `band_ink`: `detail.band` in `band` ink paints each band's `domr::bandColor`.
  - `value_clip`: a 70-char line with clip 61 draws its first 58 chars plus `...`, then fits as v1.

  It fails.
- [ ] **Step 2:** Implement. The chart reports a change when `histN`, the last sample or the band changes.
- [ ] **Step 3: GREEN**, `make -C sim test`, regress, `make -C sim v2-nofloat-check`. **Commit** `feat(v2): chart block, band ink, value clip`.

### Task 5: Touch and actions

**Files:** Modify `ui/v2/runner.h` (re-key the classic-detail cases at :421 and :442 to "engine detail"), `ui/v2/runner.cpp`,
`ui/v2/loader.cpp` (:806 `go:detail` refusal keeps its meaning), `ui/v2/nav.h` (Menu's six `go:` edges count for reachability).
Test: `sim/test_v2_nav.cpp`, `sim/test_v2_runner.cpp`.

- [ ] **Step 1: RED:**
  - `detail_actions`: `detail:more` cycles 3 pages (BLE 2) as v1's `DetailPage`; `client:prev`/`next` page by `nRows` and stop
    at the ends, as v1's `ClientPage`.
  - `menu_tiles_navigate`: each of the six tiles lands on its screen; THEMES still lands on Themes.
  - Review Focus 1, 2 and 5 (`detail_goes_gone`, `clients_shrink_under_offset`, `detail_back_origins`, including Codex row ->
    Detail -> BACK with scope and scroll kept).

  It fails.
- [ ] **Step 2:** Implement. **Step 3: GREEN**, `make -C sim test`, regress. **Commit** `feat(v2): menu and detail actions`.

### Task 6: Built-in Menu from blocks

**Files:** Modify `ui/v2/builtin/screens/menu.json`, `ui/v2/builtin_theme.inc` (regenerate with `tools/embed_v2_builtin.py`).
Test: `sim/test_v2_builtin.cpp`.

- [ ] **Step 1: RED:** `menu_matches_v1` (brand and plain, all 10 palettes, whole panel vs v1 `composeStrip`) and
  `menu_label_flip` (Review Focus 3). They fail on the classic file.
- [ ] **Step 2:** Write the blocks from survey §1.4: six buttons at `uieng::menu`'s tile rects, a label text under each mode and
  one description per tile, centred as v1 with no icon; keep the THEMES button. Taps: 7.
- [ ] **Step 3: GREEN**, `test_engine_pixels` unchanged, `make -C sim test`, regress. **Commit** `feat(v2): built-in Menu from blocks`.

### Task 7: Built-in Detail from blocks

As Task 6, for `detail.json` from survey §1.3 (rects from `uieng::detail` at 480x320; BACK has no `when`; every other block is
under a page or state mode). `detail_matches_v1` covers every Detail fixture state on all palettes. Taps: BACK, MORE, prev, next.
**Commit** `feat(v2): built-in Detail from blocks`.

### Task 8: Host speed gate

Extend stage 5's gate (`make -C sim bench`, its v2 vs v1 table) to Menu (both label modes) and Detail (page 0 with 28 samples,
page 1, page 2 with 2 clients). Each must be 1.08x of v1 or better. **Commit** `test(v2): speed gate for menu and detail`.

### Task 9: Format doc and example theme

`docs/v2/format.md`: engines `menu`/`detail`, the sources, modes, actions, the chart block, `band` ink, value `clip`, the reserved
`detail.raw.` prefix. `docs/v2/examples/blocks-demo`: its `menu.json` and `detail.json` move from classic to blocks (a restyled
Menu, a Detail with the chart moved), and must pass `test_v2_example`. **Commit** `docs(v2): menu and detail in the format`.

### Task 10: Device: engine Menu/Detail, builds, hardware gate

**Files:** `device/engine_adapter.h/.cpp` (branch the Menu and Detail snapshots on `v2_`, set `Scenes.menu/detail`; keep
`eDetail_.enter()`), `device/v2dev.cpp` if `uiScreenOf` needs the new engines. All under `UMBRAVOX_V2`.

- [ ] **Step 0 (before any device change):** on the merge base, flash `ws-c5-35-v2`, record Scan `draw_avg` and `[eng]`, Menu and
  Detail timings, heap_min and bss, with the commit hash beside each number (lesson #20).
- [ ] **Step 1:** Build all five envs. Report `.dram0.bss` (must stay 94768).
- [ ] **Step 2:** Hardware: flash `ws-c5-35-v2` (esptool `--no-stub`), bootprobe `--port /dev/ttyACM0` (12/12), then time Menu and
  Detail on their own against `ws-c5-35-engine` on theme 1, and Scan against Step 0.
- [ ] **Step 3:** Owner hand checks: (a) Menu brand and plain (Aspect LABELS); every tile and THEMES; (b) Detail from Codex and
  from Domain, MORE through all pages, client pages on a busy AP, BACK keeps scope and scroll; (c) blocks-demo Menu and Detail.
- [ ] **Step 4: Commit** `feat(v2): device runs Menu and Detail from blocks`.

## Self-review notes

- **Spec coverage:** mask (Task 1); Menu engine, modes, tiles (Tasks 2, 3, 5, 6); Detail sources, modes, actions, chart, band ink,
  clipping, BACK re-key (Tasks 1-5, 7); built-in and example (6, 7, 9); testing list (fixture in 3); speed and RAM (8, 10); hand
  checks (10). Builder-check answers: label source = `MenuScene::plain` (Task 3); Menu is an engine (Task 2); one value per line
  and client values (Decision 5); `Scenes.detail` and nav-owned page state (Architecture, Task 5); chart limits and band ink
  (Decisions 3-4); client modes (Names).
- **Left to the implementer, with the rule:** exact rects, inks and y values come from survey §1.3-1.4 and must match v1;
  `DetailText` array sizes from the longest v1 strings (Task 1).
