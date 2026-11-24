# UMBRAVOX 2.0 Stage 6b (Attune, Aspect) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Attune and Aspect become engine screens drawn from blocks on `ws-c5-35-v2`, pixel-identical to v1.4's live half
(tabs, cards, editor, touch pad) in every state and as fast, with every v1 tap re-made by a block. The block limits grow
(PSRAM only), taps are counted per exclusive view, and a palette change repaints a v2-owned screen.

**Architecture:** Stage 6a's pattern. `"engine": "attune" | "aspect"` keeps v1's router, adapter state (`settings_`,
`display_`, `forgetArm_`, `pendingSensitivity_`) and settings path; the runner draws from blocks. Four card **slots** per
screen read firmware-worded sources; modes say which view and which slot look is on; the actions emit v1's
`SettingsControl` / `DisplayControl` hits through slot-to-hit functions v1's `hits()` also calls. The wording is
**extracted** from `settingsctl::draw` and `aspr::drawControls` into `settingsctl::text` / `aspr::controlText`, formatted
once per present by the runner (as `detr::DetailText`, `Ctx::dtext`). A new `touchpad` block draws v1's pad through the
lifted `aspr::drawPad`, and its rect is what `displayctl::sample` hit-tests.

**Tech Stack:** C++17 (host g++ with ASan/UBSan; ESP32-C5 via PlatformIO/pioarduino), Python 3 (the embed tool).

**Spec:** `docs/superpowers/specs/2026-11-24-v2-stage6b-attune-aspect-design.md` (binding: Goals, Anti-goals, Constraints,
"The design", "Answers from the builder check"; approved 2026-11-24). As built: stage 6a plan
`docs/superpowers/plans/2026-11-21-v2-stage6a-menu-detail.md` (its Global Constraints and Decisions hold unless restated),
`docs/v2/format.md`. Facts: `private/agent/notes/stage6-survey.md` §1.1, §1.2, §3.1, §4 and
`private/agent/notes/stage6b-builder-check.md` (local). Owner calls: Engram `umbravox/decision/v2-stage6-owner-calls`.

## Global Constraints

- All of stage 6a's Global Constraints, with these changes. Worktree: `git worktree add .worktrees/v2-stage6b -b v2-stage6b`,
  cut from `main` at the commit that adds this plan. Remove it when merged.
- **v1 code exception (this stage only):** `ui/settings_controls.h`, `ui/display_controls.h` and `ui/aspect_render.h` may be
  refactored to extract the Names below (Tasks 1, 7), and `displayctl::sample` takes the pad rect (its one other caller,
  `sim/display_controls_preview.cpp`, follows). The refactor changes no pixel: `test_engine_pixels`, `test_settings_controls`,
  `test_display_controls`, `test_attune_render`, `test_aspect_render`, `test_ws28_touch` and the CYD regress stay green unchanged.
  The dead knob-row / dial-preview halves stay (6c deletes them). No other file under `ui/` outside `ui/v2/` changes.
- **Pixel identity:** the built-in theme still hashes to `sim/engine_pixels.inc` on every screen except Menu (listed
  difference), Attune and Aspect (Decision 2); Attune and Aspect through blocks equal v1 `composeStrip` with `controls` set,
  whole panel, for every fixture state on all 10 palettes. Never fixed by editing `engine_pixels.inc`.
- **Limits:** `MAX_BLOCKS` 1024, `MAX_BLOCKS_PER_SCREEN` 96, `sizeof(Theme)` <= 128 KB; `MAX_TAPS` and `uieng::HitList` stay 22.
- **Speed:** hardware draw median within 1 ms of `ws-c5-35-engine` on Attune and on Aspect, each timed on its own; Scan
  `draw_avg` not worse by more than 0.3 ms than this branch's merge base (`docs/lessons.md` #20); host 1.08x of v1 or better.
- **Memory:** `.dram0.bss` does not grow vs Task 15 Step 0; boot heap_min within 256 B of Step 0 (55 KB on 491f4cf). The
  Theme copies, `Live` and the runner's text structs are PSRAM (`device/v2dev.cpp:197, 230`).
- **Taps:** every v1 Attune/Aspect tap re-made by exactly one block, same action, payload and rect; none where v1 has none.
- Passive only. New actions reach only what today's Attune/Aspect taps reach.
- Commits end with exactly one trailer: `Co-Authored-By: Claude <noreply@anthropic.com>`.

## Decisions this plan makes (owner: overrule here; least certain first). None changes pixels vs v1.4.

1. **Palette repaint, two halves.** The spec's fix (adapter `themeChanged()` calls the runner's `invalidateAll`) cannot be
   host-tested, so the runner also repaints by itself when the chrome's palette id (`ChromeState::theme`) changes between
   presents (`Runner::lastTheme_`). The RED test pins the runner half; the adapter calls a new hook `V2Hooks::invalidate`
   too (covers a palette change that keeps the id). Cost: one compare per present.
2. **Attune and Aspect leave `builtin_matches_v14`.** Its goldens for those two screens are the dead half (`atnfix::demo` /
   `aspfix::demo` have `controls = false`, `sim/test_v2_pixels.cpp:131-132`), which the device never draws (survey §0).
   The check counts 8 screens x 10 palettes; the live half is owed and pinned by `attune_matches_v1` / `aspect_matches_v1`.
3. **No `highlight` ink.** The spec's Testing and Built-in lines name one, its "Inks and fonts" call drops it. Dropped.
4. **View implication for tap counting.** `v2data::viewOf(Mode)` gives the exclusive view a mode lives in (the card modes
   are on only in their cards view). A tap block counts in view V when the first `when` up its group chain whose mode has a
   view is V; `!V` counts in every other view; no such `when`: every view. Fewer than two views on the engine: today's total.
5. **One Attune slot mode for underline and tap:** `attune.card<k>.live`. v1's live set (`validEditor || 7 || 11 || 14`) and
   its hit set (`validEditor || 11 || 14`; 7 is a valid editor) are the same ids, so `attune.card<k>.tap` is not added.
   `attune.editor.tall` is dropped: the panel is fixed 480x320 (`v2lim::PANEL_H`), so the H>=320 note always shows.
6. **Empty Attune slots:** every slot has a panel group under `attune.cards`; the frame, texts and underline are under
   `attune.card<k>.on`. No `.empty` mode.
7. **Centring (6a `menu.json` precedent):** a fixed centred label uses `text_x` = v1's `cx - textW/2 - r.x`; centred
   variable text uses `"align": "center"` on a rect of odd width `2*(cx - x) + 1`. Where `fit` is on, the 1 px wider rect
   cannot change the scale (`textW` is `sc*(6n-1)`); the pixel tests pin it.
8. **Touch-pad rect in the adapter:** `V2Hooks::padRect(uieng::Rect&)` returns true when the runner owns the current screen
   (an engine screen, not the fallback, by the last snapshot's `v1Chrome`), with the touchpad block's rect, or a zero rect
   when it has none (samples nothing). False (classic Aspect, fallback, no runner): the adapter keeps `displayctl::layout().pad`.
   `Runner::touchpadRect()` ignores modes (the rect is static).
9. **Action args** index `kSettingsActs` / `kDisplayActs` (6a `kDetailActs` precedent); the card action resolves the card id
   through the scene's (clamped, Attune) tab at tap time.
10. **Aspect DEFAULT/CLEAR** is a text block `" "` with `edge` and `on_tap: display:default` plus a centred value block on
    `aspect.editor.default` (a button's label is fixed). DONE, the Attune DEFAULT/DONE and the tabs are buttons.

## Names (Interfaces shared by all tasks)

- **Tabs (confirmed, fixed button labels):** Attune `SCANNING, RECORDING, ALERTS, BRIDGE, NODES` (`settings_controls.h:102`),
  rects `settingsctl::tabRect`; Aspect `DISPLAY, TOUCH, APPEARANCE` (`aspect_render.h:69`), rects `displayctl::layout().tabs`.
- `settingsctl` (`ui/settings_controls.h`): `enum Ink : uint8_t { INK_BRIGHT, INK_AMBER, INK_GREEN, INK_DIM };`
  `bool live(int id)`; `Ink valueInk(const Data&, int id)` (v1's rule at :106, order kept); `const char* hintFor(const Data&, int id)`
  (BLE name for 8, :107); `struct Text { int8_t id[4]; char title[4][16], value[4][32], hint[4][48]; Ink ink[4];
  char edTitle[16], edValue[32], edHint[48]; }`; `void text(const Data&, Text&)` (tab clamped as :102);
  `bool cardHit(int tab, int i, uieng::Rect r, uieng::Hit& out)` (:45-49: Nav Mesh for 14, 40 for 11, 10+id, false otherwise);
  `kTabSlot[TABS]`, `kCardSlot[4]` (the slot names now inside `hits`).
- `displayctl` (`ui/display_controls.h`): `bool cardEnabled(int id, int sensitivity, bool alertLive)` (draw rule,
  `aspect_render.h:71`); `bool cardTaps(int tab, int i, int sensitivity, bool alertLive)` (hit rule, :46);
  `bool cardHit(const State&, bool alertLive, int i, uieng::Rect r, uieng::Hit& out)`;
  `void sample(State&, uieng::Rect pad, bool down, int x, int y)` (replaces the `(w, h)` form; a zero-size pad adds no dot);
  `kTabSlot[3]`, `kCardSlot[4]`.
- `aspr` (`ui/aspect_render.h`): `struct ControlText { char title[4][16], value[4][32]; bool enabled[4];
  char edTitle[16], edValue[32], edNote[48], status[48], dflt[8]; bool error; }`; `void controlText(const AspectScene&, ControlText&)`;
  `void drawPad(scanr::S&, uieng::Rect r, const displayctl::State&, uint16_t edge, uint16_t cross, uint16_t dot)` (:57-59).
- `Src` (appended): `S_ATTUNE_C0_TITLE, _C0_VALUE, _C0_HINT, ... _C3_HINT, S_ATTUNE_ED_TITLE, _ED_VALUE, _ED_HINT, _ED_NOTE`
  (`attune.card0.title|value|hint` ... `attune.editor.title|value|hint|note`); `S_ASPECT_C0_TITLE, _C0_VALUE, ... _C3_VALUE,
  S_ASPECT_ED_TITLE, _ED_VALUE, _ED_NOTE, _ED_DEFAULT, S_ASPECT_PAD_STATUS` (`aspect.card0.title|value` ...
  `aspect.editor.title|value|note|default`, `aspect.pad.status`). Prefixes `attune.raw.`, `aspect.raw.` reserved (unknown).
  Tones: Attune value `INK_AMBER`->warn, `INK_GREEN`->good, `INK_DIM`->off; Aspect value off when not enabled; note warn on error.
- `Mode` (appended): `M_ATTUNE_CARDS, M_ATTUNE_EDITOR, M_ATTUNE_C0_ON..C3_ON, M_ATTUNE_C0_LIVE..C3_LIVE` (`attune.cards`,
  `attune.editor`, `attune.card0.on`, `attune.card0.live` ...); `M_ASPECT_CARDS, M_ASPECT_EDITOR, M_ASPECT_PAD,
  M_ASPECT_C0_ENABLED..C3_ENABLED, M_ASPECT_C0_TAP..C3_TAP` (`aspect.cards`, `.editor`, `.pad`, `aspect.card0.enabled`,
  `aspect.card0.tap` ...). M_N = 48. `Mode v2data::viewOf(Mode)` (Decision 4; M_NONE: no view).
- `v2nav::ACT_SETTINGS` (`kSettingsActs[13]`: `settings:tab=0..4`, `settings:card=0..3`, `settings:minus`, `:plus`,
  `:default`, `:done`), `v2nav::ACT_DISPLAY` (`kDisplayActs[11]`: `display:tab=0..2`, `display:card=0..3`, `display:minus`,
  `:plus`, `:default`, `:done`); `actionEngine` C_ATTUNE / C_ASPECT.
- `B_TOUCHPAD` (`"touchpad"`, after `B_CHART`), `Block::pad { Color edge, cross, dot; }` (inks `edge`, `cross`, `dot`,
  defaults `EDGE`, `WITCH_HI`, `GREEN`); `v2lim::MIN_PAD_W = MIN_PAD_H = 64`.
- `v2data::Scenes::attune` (`const atnr::AttuneScene*`), `::aspect` (`const aspr::AspectScene*`); `Ctx::stext`
  (`const settingsctl::Text*`), `Ctx::atext` (`const aspr::ControlText*`); null: sources format from the scene (equal, slower).
- Runner: `settingsText_`, `aspectText_` (formatted once per present beside `detailText_`, `runner.h:170-173`);
  `uint8_t lastTheme_`; `v2theme::Rect16 touchpadRect() const`; `bool v2run::padRectFor(const Runner*, bool v1Chrome, uieng::Rect& out)`
  (Decision 8 as a pure function: true with the block rect or a zero rect when the runner owns the screen; false leaves `out`). `V2Hooks::invalidate` (`void()`), `V2Hooks::padRect`
  (`bool(uieng::Rect&)`), both after `mapRadius` (`device/engine_adapter.h:112`, `device/v2dev.cpp:119-121`).

## Review Focus

1. **THEME step across COSMICMUFFIN in the Aspect THEME editor:** `alertLive` flips while the editor is open; after DONE the
   ALERT STYLE card's ink, underline and tap follow on the first frame, in the new palette. (Task 12: `aspect_alert_live_flip`.)
2. **The THEME step lands on a v1 layout pack mid-edit:** the screen falls back to v1 chrome, the pad samples at `l.pad`, and
   on the way back every block repaints. (Task 11: `pad_rect_fallback`.)
3. **An out-of-range Attune tab** (`settings_.tab` 7): NODES is selected, tab 4's cards show and tap, as v1 clamps. (Task 5:
   `attune_tab_clamped`.)
4. **A card press queued before the editor opened** lands after the flip: refused (no second editor, no FORGET).
   (Task 5: `stale_card_tap_after_flip`.)
5. **Longest real strings:** a 23-char BLE name as the BRIDGE hint, `PIN 999999`, `99 PHONES`, a 23-char pcap status, a
   20-char pack theme name on THEME: each fits as v1 and no `Text` array cuts it. (Tasks 4, 9: `*_longest_strings`.)

---

## Part A: Attune and the shared prerequisites

### Task 1: Extract Attune wording and slot hits (no pixel change)

**Files:** Modify `ui/settings_controls.h` (`draw` :92-110 and `hits` :32-51 call the new functions). Test: `sim/test_settings_controls.cpp`.

**Interfaces:** Produces the `settingsctl` Names.

- [ ] **Step 1: RED** `settings_text_matches_draw`: for every tab and every valid editor (0-9, 12, 13, 16), with bridge on/off,
  PIN, forget armed, discovery active/paused, `text()` gives the strings and `valueInk` the inks `draw` paints (compare a
  frame drawn from `Text` against today's `draw`, whole panel). `card_hit_equals_hits`: `cardHit` for every tab x slot equals
  `hits()`'s card entries (slot, rect, action, payload), and is false for 10, 15 and empty slots; `live(id)` equals that
  hit set for ids 0-16 (Decision 5). Fails to compile.
- [ ] **Step 2:** Extract. `Text` array sizes as Names (longest: hint 46, value 31, title 13); record them in the commit body.
- [ ] **Step 3: GREEN:** `make -C sim test` (the v1 list in Global Constraints unchanged), `make -C sim regress`.
- [ ] **Step 4: Commit** `refactor: attune wording and card hits as functions`.

### Task 2: Limits and the palette repaint

**Files:** Modify `ui/v2/limits.h:15-16` (96, 1024; comment), `sim/test_v2_loader.cpp:392-395` (128 KB), `ui/v2/runner.h`
(`lastTheme_` in `presentBody`), `device/engine_adapter.h/.cpp` (`V2Hooks::invalidate`; `themeChanged()` :311-319 calls it when
`v2_`), `device/v2dev.cpp` (`hookInvalidate` -> `runner.invalidateAll()`; `kHooks`). Test: `sim/test_v2_runner.cpp`, `sim/test_v2_loader.cpp`.

- [ ] **Step 1: RED** in `test_v2_runner.cpp`: `palette_change_repaints`: built-in Menu engine screen presented and drained
  at palette 0; `pal::setTheme(1)` and a chrome with `theme = 1`; the next present marks every row 0..319 and its compose
  equals a full compose in palette 1. A second screen (Domain) likewise. Fails (only `theme.title` repaints today).
- [ ] **Step 2:** `test_v2_loader`: `blocks_96_per_screen` (96 blocks load, 97 refused `too many blocks`); `theme_size`
  prints the size and expects <= 131072.
- [ ] **Step 3:** Implement. Raise the limits; runner repaint (Decision 1); the hook (device, under `UMBRAVOX_V2`).
- [ ] **Step 4: GREEN:** `make -C sim test`, regress, `npm test` (the designer's wasm Theme grows),
  `pio run -e ws-c5-35-v2 -e ws-c5-35-engine`.
- [ ] **Step 5: Commit** `feat(v2): 1024 blocks, 96 per screen; a palette change repaints the screen`.

### Task 3: Format: engine attune, its sources, modes, actions; taps per view

**Files:** Modify `ui/v2/data.h` (`Src` :38-50, `srcName`, `engineOf(Src)` :166-177, `Mode` :87-94, `modeName`, `engineOf(Mode)`
:111-119, `viewOf`), `ui/v2/nav.h` (`ACT_SETTINGS`, `kSettingsActs`, `actionName` :37-43, `actionEngine` :44-51, `parseAction`
:55-87), `ui/v2/loader.cpp` (`kEngines` :775-779 and its message; `tapRules` :805-843 per view), `ui/v2/limits.h:29-30` (comment).
Test: `sim/test_v2_loader.cpp` (update :441 and :681 to refuse `"engine": "themes"`).

**Interfaces:** Consumes Names. Produces the loader accepting every Attune name; `viewOf`.

- [ ] **Step 1: RED** in `test_v2_loader.cpp`:
  - `engine_attune`: accepted; the bad-engine message lists `...,menu,detail,attune`.
  - `attune_names`: `attune.card3.hint` on a value block loads on Attune, refused on Codex (`needs the attune screen`);
    `attune.raw.x` refused as unknown; `"when": "attune.card2.live"` on Detail refused; `settings:card=3` on Scan refused;
    `settings:tab=5` refused as unknown.
  - `taps_per_view`: an attune screen with the bars (10) + 5 tabs and 4 cards under `attune.cards`-implied modes + 4 editor
    taps under `attune.editor` (23 tap blocks, 19/14 by view) loads; the same 13 with no `when` refused `too many taps`;
    9 taps under `!attune.editor` + 4 under `attune.editor` + 10 counts as 19/14 and loads; a non-engine screen counts as today.
  - `view_of`: every attune mode's view is `attune.cards` or `attune.editor`; other modes M_NONE.

  It fails.
- [ ] **Step 2:** Implement (Decision 4; walk the block then its groups as `shownUnder`, `draw.cpp:530-537`).
- [ ] **Step 3: GREEN:** `test_v2_loader` (ASan/UBSan), `make -C sim test`, regress.
- [ ] **Step 4: Commit** `feat(v2): format for the attune engine screen; taps counted per view`.

### Task 4: Attune sources, modes, text once per present

**Files:** Create `sim/v2_settings_fixture.h` (namespace `v2sf`; Attune states: tabs 0-4; discovery active, paused; bridge
off, on, named, PIN; phones unknown/0/1/99; forget armed; each valid editor; Review Focus 5's strings; `tab = 7`). Modify
`ui/v2/data.h` (`Scenes`, `Ctx::stext`), `ui/v2/draw.cpp` (`read()` :253, `modeOn` :236, an `attuneValue`/`attuneMode` pair as
`detailValue`/`detailMode` :126-200, with the `noinline` fallback), `ui/v2/runner.h` (`settingsText_`). Test: `sim/test_v2_draw.cpp`.

- [ ] **Step 1: RED:**
  - `attune_sources_per_state`: for each fixture state every `attune.*` source equals `settingsctl::text`, tones as Names.
  - `attune_modes_per_state`: exactly one of `attune.cards` / `attune.editor` (editor iff `validEditor`); `.on` iff the slot
    has a card, `.live` iff `live(id)`, both off in the editor view; `viewOf` holds for every state.
  - `attune_longest_strings` (Review Focus 5, Attune half). `attune_text_once`: N presents format `Text` N times, not per block.

  It fails.
- [ ] **Step 2:** Implement. The editor note reads the fixed v1 string (`settings_controls.h:98`). **Step 3: GREEN**, `make -C sim test`,
  regress, `make -C sim v2-nofloat-check`. **Commit** `feat(v2): attune sources, modes, text once per present`.

### Task 5: Attune actions and the tab look

**Files:** Modify `ui/v2/runner.h` (`act` :451, beside `ACT_DETAIL` :521-528), `ui/v2/compose.h` (`stateOf` :68-72: a
`settings:tab=i` button is selected when the scene's clamped tab is i). Test: `sim/test_v2_runner.cpp`.

**Interfaces:** Consumes Tasks 1, 3, 4. `ACT_SETTINGS`: tab i -> `hit(kTabSlot[i], r, SettingsControl, i)`; card k ->
`settingsctl::cardHit(tab, k, r, out)`; minus/plus/default/done -> 30-33 with v1's slot names, only while `validEditor(editor)`;
nothing with no Attune scene.

- [ ] **Step 1: RED:**
  - `attune_actions`: every action in every fixture state emits what v1 `settingsctl::hits` lists for that rect (or nothing);
    NODES (tab 4, slot 2) is `Nav` Mesh; PAIRED PHONES (tab 3, slot 3) is payload 40 on both taps (the arm is the adapter's).
  - `attune_tab_selected`: exactly the scene's tab button is selected.
  - Review Focus 3 and 4 (`attune_tab_clamped`, `stale_card_tap_after_flip`).

  It fails.
- [ ] **Step 2:** Implement. **Step 3: GREEN**, `make -C sim test`, regress. **Commit** `feat(v2): attune actions`.

### Task 6: Built-in Attune from blocks (Part A ends green)

**Files:** Modify `ui/v2/builtin/screens/attune.json`, `ui/v2/builtin_theme.inc` (regenerate, `tools/embed_v2_builtin.py`).
Test: `sim/test_v2_pixels.cpp` (`builtin_matches_v14` skips Attune, Decision 2), `sim/test_v2_runner.cpp`.

- [ ] **Step 1: RED:** `attune_matches_v1`: every Attune fixture state x 10 palettes, whole panel, blocks vs v1
  `atnr::composeStrip` with `controls` set (as `mesh_matches_v1`). `attune_taps_match_v1`: for every tab x editor state, the
  runner's hit list resolved through `tapHit` equals `settingsctl::hits`' body entries (slot, action, payload, rect) one to one;
  no tap on LINK STATUS, NETWORK or empty slots. Both fail on the classic file.
- [ ] **Step 2:** Write the blocks from survey §1.1 at 480x320 (`settingsctl::tabRect`, `displayctl::layout`): 5 tab buttons
  (bg `panel`, ink `dim`, selected ink `bright`, label `text_y` 17, underline y 40 x 8 w 80 `witchHi` when selected); per slot k:
  panel group (`attune.cards`), frame text `" "` edge `edge`, title (x+8, y+7, dim), value (rect x+4 w-8, `text_x` 4, y+28,
  `fit` 2, ink bright, tones warn amber / good green / off dim), hint (y+h-21, dim) under `attune.card<k>.on`; 1 px `witchHi`
  group at y+h-3 and a tap group at the card rect under `attune.card<k>.live`; editor under `attune.editor`: title y 56 dim,
  value y 85 fit 3, hint y 119, note y 148, steppers as `subr::stepBtn` (`ui/sub_render.h:20-25`: a 44-high tap group holding a
  text at y+1, h-2, bg `mix:panel,void,1/3`, edge `edgeLit`, scale 2, `witchHi`), DEFAULT and DONE buttons (edge `edgeLit`,
  label y+17, bright). Centring per Decision 7. Then `{"include": "bars"}`. Print the screen's and the theme's block counts.
- [ ] **Step 3: GREEN:** `test_engine_pixels` unchanged; `make -C sim test`; `make -C sim regress`; `make -C sim v2-nofloat-check`.
- [ ] **Step 4: Commit** `feat(v2): built-in Attune from blocks`.

---

## HANDOFF POINT

Part A is done when Task 6 is committed with `make -C sim test` and `make -C sim regress` green. Run `/handoff` here and start
Part B in a fresh session from the state record (CLAUDE.md token rules). Nothing in Part A needs the device beyond Task 2's build.

---

## Part B: Aspect and the shared end tasks

### Task 7: Extract Aspect wording, card rules and the pad (no pixel change)

**Files:** Modify `ui/display_controls.h` (`hits` :36-49, `sample` :28-34), `ui/aspect_render.h` (`drawControls` :47-76),
`device/engine_adapter.cpp:443` and `sim/display_controls_preview.cpp:8` (pass `displayctl::layout(w, h).pad`). Test:
`sim/test_display_controls.cpp`, `sim/test_aspect_render.cpp`.

**Interfaces:** Produces the `displayctl` and `aspr` Names.

- [ ] **Step 1: RED:** `control_text_matches_draw` (every tab, editors 0-11, sensitivity FACTORY and 12, `error`, alertLive
  both, pad empty/pressed/32 dots/released: `controlText` strings and `enabled` equal what `drawControls` paints);
  `card_rules`: `cardEnabled` and `cardTaps` reproduce :71 and :46 for all 12 ids, including their known difference (tab 0
  slot 3, tab 1 slots 1 and 3); `card_hit_equals_hits`; `sample_rect`: a dot inside a moved pad is kept, one outside and any
  dot with a zero rect are not, `down`/`x`/`y` follow either way. Fails to compile.
- [ ] **Step 2:** Extract; `drawControls` calls `drawPad(s, l.pad, v, EDGE, WITCH_HI, GREEN)`. **Step 3: GREEN** (v1 list
  unchanged), regress, `pio run -e ws-c5-35-v2 -e ws-c5-35-engine`. **Commit** `refactor: aspect wording, card rules and pad as functions`.

### Task 8: Format: engine aspect, sources, modes, actions, touchpad block

**Files:** `ui/v2/data.h`, `ui/v2/nav.h` (`ACT_DISPLAY`), `ui/v2/theme.h` (`B_TOUCHPAD` :31-36, `Block::pad` in the union :73-91),
`ui/v2/loader.cpp` (`kTypes` :122-123, `kAllowed` :124-133: `K_TYPE | K_RECT | K_WHEN | K_INKS`; inks as the chart :722-729;
`engineRules` :183-224: aspect only, one per screen, inside the body, >= 64x64; `kEngines`), `ui/v2/limits.h`. Test: `sim/test_v2_loader.cpp`.

- [ ] **Step 1: RED:** `engine_aspect`; `aspect_names` (as Task 3's: `aspect.pad.status` on Attune refused, `aspect.raw.x`
  unknown, `display:card=1` on Attune refused, `"when": "aspect.pad"` on Detail refused); `touchpad_keys` (63 wide refused,
  64x64 loads, outside the body refused, two refused, on Attune refused, an unknown ink refused, `"cross": "red"` stored);
  `aspect_taps_per_view` (bars + 3 tabs + 4 cards in cards view, minus/plus under `aspect.editor`, DEFAULT/DONE under
  `!aspect.cards`: 17/14/12, loads); `view_of` covers aspect. It fails.
- [ ] **Step 2:** Implement. **Step 3: GREEN** (ASan/UBSan), `make -C sim test`, regress. **Commit** `feat(v2): format for the aspect engine screen and the touchpad block`.

### Task 9: Aspect sources, modes, text once per present

**Files:** Extend `sim/v2_settings_fixture.h` (Aspect: tabs 0-2; sensitivity FACTORY; alertLive off/on; editors 0, 1, 2, 6, 8,
9, 10; editor 6 with `error`; pad empty, pressed, 32-dot trail, released; Review Focus 5's theme name). Modify `ui/v2/data.h`,
`ui/v2/draw.cpp`, `ui/v2/runner.h` (`aspectText_`). Test: `sim/test_v2_draw.cpp`.

- [ ] **Step 1: RED:** `aspect_sources_per_state` (equal `controlText`; tones per Names); `aspect_modes_per_state` (exactly
  one of cards/editor/pad: pad iff editor 4, editor iff editor >= 0 and != 4; `.enabled` = `cardEnabled`, `.tap` = `cardTaps`,
  both off outside the cards view); `aspect_longest_strings`; `aspect_text_once`. It fails.
- [ ] **Step 2:** Implement. **Step 3: GREEN**, `make -C sim test`, regress, nofloat. **Commit** `feat(v2): aspect sources, modes, text once per present`.

### Task 10: Aspect actions

**Files:** `ui/v2/runner.h` (`act`), `ui/v2/compose.h` (`display:tab=i` selected when the scene's tab is i). Test: `sim/test_v2_runner.cpp`.

**Interfaces:** `ACT_DISPLAY`: tab i -> `DisplayControl` i; card k -> `displayctl::cardHit(control, alertLive, k, r, out)`;
minus/plus -> 30/31 only while `editor >= 0 && editor != 4`; default/done -> 32/33 while `editor >= 0`; v1's slot names.

- [ ] **Step 1: RED:** `aspect_actions` (every fixture state emits what `displayctl::hits` lists for that rect, or nothing;
  LABELS is payload 21, no editor; disabled cards tap nothing; DONE on editor 6 is payload 33, so the adapter's pending
  sensitivity path keeps the editor on a write failure); `aspect_tab_selected`. It fails.
- [ ] **Step 2:** Implement. **Step 3: GREEN**, `make -C sim test`, regress. **Commit** `feat(v2): aspect actions`.

### Task 11: Touchpad block and the rect hand-off

**Files:** `ui/v2/draw.cpp` (`B_TOUCHPAD` beside `B_CHART` :609-614: `aspr::drawPad` with the block's inks, clipped to the
strip and rect), `ui/v2/runner.h` (`padSig`: trail count and dots, as `detailSig`; `touchpadRect()`), `device/engine_adapter.h/.cpp`
(`V2Hooks::padRect`; the Aspect projection :441-444 picks the rect per Decision 8), `device/v2dev.cpp` (`hookPadRect`, as
`hookMapRadius` :92-100). Test: `sim/test_v2_draw.cpp`, `sim/test_v2_runner.cpp`.

- [ ] **Step 1: RED:**
  - `touchpad_equals_v1`: at `l.pad` (8, 80, 464, 140) the block equals v1's pad pixels for 0, 1 and 32 dots.
  - `touchpad_moved`: at a legal 64x64 and a 200x100 rect the drawing stays inside the rect; a dot sampled through
    `displayctl::sample(state, touchpadRect(), ...)` inside the moved rect is drawn, one outside is not added.
  - `touchpad_marks_pad_only`: a new dot marks only the pad's rows and the status line's, not the body.
  - `touchpad_rect_cases` (the hook's rule as a pure function `v2run::padRectFor` (Names)):
    v2 owns Aspect -> the block rect; an engine Aspect with no touchpad -> zero rect; fallback or no runner -> false, `out` keeps `l.pad`.
  - Review Focus 2 (`pad_rect_fallback`).

  It fails.
- [ ] **Step 2:** Implement; the adapter and `hookPadRect` call `padRectFor`. **Step 3: GREEN**, `make -C sim test`, regress,
  `pio run -e ws-c5-35-v2 -e ws-c5-35-engine`. **Commit** `feat(v2): touchpad block; the pad samples at its rect`.

### Task 12: Built-in Aspect from blocks

**Files:** `ui/v2/builtin/screens/aspect.json`, `ui/v2/builtin_theme.inc`. Test: `sim/test_v2_pixels.cpp` (`builtin_matches_v14`
skips Aspect too: 8 x 10), `sim/test_v2_runner.cpp`.

- [ ] **Step 1: RED:** `aspect_matches_v1` (every Aspect fixture state x 10 palettes vs `aspr::composeStrip` with `controls`);
  `aspect_taps_match_v1` (as Task 6, vs `displayctl::hits`, every tab x editor x sensitivity x alertLive state); Review Focus 1
  (`aspect_alert_live_flip`); `navigation`: Menu tiles reach Attune and Aspect, `open:fleet` and `open:bridge` give the
  `node-tune` / `bridge-hold` hits, MENU from both returns to Menu. They fail on the classic file.
- [ ] **Step 2:** Write the blocks from survey §1.2: 3 tab buttons (underline x 10 w 140); per slot k: card text `" "` (bg
  `panel`, edge `edge`, `aspect.cards`), title (dim), value (y+30, fit 2, bright, off dim), 1 px `witchHi` group under
  `aspect.card<k>.enabled`, tap group under `aspect.card<k>.tap`; editor title y 53 bright under `!aspect.cards`; value y 86
  fit 3 and note y 118 (dim, warn amber) and the steppers under `aspect.editor`; touchpad at `l.pad` and status y 67 (text)
  under `aspect.pad`; DEFAULT/CLEAR (Decision 10, label text) and DONE (bright) under `!aspect.cards`. Then the bars.
- [ ] **Step 3: GREEN:** `test_engine_pixels` unchanged, `make -C sim test`, regress. **Commit** `feat(v2): built-in Aspect from blocks`.

### Task 13: Host speed gate

Create `sim/bench_v2_settings.cpp` (as `bench_v2_menu_detail.cpp`; add it to `sim/Makefile`'s `bench` target): Attune cards
(tab 0, discovery active), Attune editor 7; Aspect cards (tab 2), editor 0 stepping, pad with a moving press and 32 dots;
each a tab switch and a card -> editor flip. Each must be 1.08x of v1 or better. **Commit** `test(v2): speed gate for attune and aspect`.

### Task 14: Format doc and example theme

`docs/v2/format.md`: engines `attune`/`aspect`, the sources, modes and their views, actions, the `touchpad` block, taps per view
(Actions and Limits :330-343: 96/1024 blocks, 47 named modes), the reserved prefixes. `docs/v2/examples/blocks-demo/screens/attune.json`
and `aspect.json` move to blocks (restyled tabs; a moved, smaller pad) and pass `test_v2_example`. **Commit** `docs(v2): attune and aspect in the format`.

### Task 15: Device: engine Attune/Aspect, builds, hardware gate

**Files:** `device/engine_adapter.cpp` (`scenes.attune = &eAttune_.scene()`, `scenes.aspect = &eAspect_.scene()` beside :474-483).
All under `UMBRAVOX_V2`.

- [ ] **Step 0 (before any device change in this task):** on the merge base, flash `ws-c5-35-v2`, record Scan `draw_avg` and
  `[eng]`, Attune and Aspect timings, heap_min, `.dram0.bss` and the boot log's built-in load time, each with its commit hash.
- [ ] **Step 1:** Build all five envs (`nm-cyd-c5`, `nm-c5-node`, `nm-c5-coordinator`, `ws-c5-35-engine`, `ws-c5-35-v2`).
  Report `.dram0.bss` (must not grow).
- [ ] **Step 2:** Hardware: flash `ws-c5-35-v2` (esptool `--no-stub`, lesson #15), `tools/bootprobe.py --port /dev/ttyACM0` (12/12),
  heap_min, load time; confirm no `v2: <folder>: loaded` line (built-in theme); time Attune and Aspect alone vs `ws-c5-35-engine`
  on theme 1, and Scan vs Step 0.
- [ ] **Step 3:** Owner hand checks: every Attune tab and a few editors (a value changes and survives a reboot); FORGET needs
  two taps within 5 s; ALERT SOUND plays on step; NODES card opens Mesh; every Aspect tab; brightness; THEME step recolours
  live (and the console `THEME n`); LABELS toggle; the touch-test pad draws where the finger is; DONE on SENSITIVITY; blocks-demo
  Attune and Aspect (moved pad).
- [ ] **Step 4: Commit** `feat(v2): device runs Attune and Aspect from blocks`.

## Self-review notes

- **Spec coverage:** Goals 1-3 (Tasks 3-6, 8-12); limits (2, 3, 8); palette (2, Decision 1); inks/fonts (Task 6 and 12 use
  built-in inks, Decision 3); stepper, 1 px underline, per-screen inks, `!aspect.cards` (Tasks 6, 12); touchpad and its rect
  (8, 11, Decision 8); built-in and example (6, 12, 14); Testing list: loader (3, 8), render (6, 12), limits (2, 3), palette (2),
  taps (5, 6, 10, 12), touchpad (11), navigation (12), speed and hardware (13, 15), hand checks (15).
- **Builder-check answers:** Q1 limits (Task 2), Q2 taps per view (Task 3, Decision 4), Q3 palette (Task 2), Q4 three pad
  cases (Task 11), Q5 no look-pack hooks (Decision 3), Q6 fixed tab labels (Names).
- **Left to the implementer, with the rule:** exact y values and inks from the cited v1 lines, proved by the pixel tests;
  `Text` / `ControlText` sizes from the longest strings (Tasks 1, 7).
