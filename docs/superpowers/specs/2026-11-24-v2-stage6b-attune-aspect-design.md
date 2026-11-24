# UMBRAVOX 2.0 stage 6b: Attune and Aspect as engine screens (design)

Date: 2026-11-24. Status: **approved by the owner 2026-11-24** ("everything sounds good"), with every author's call below. Written from the stage 6 survey
(`private/agent/notes/stage6-survey.md`, line numbers there are from main @ 3e43598: re-check them on main @ 491f4cf) and
the 6a design (`docs/superpowers/specs/2026-11-21-v2-stage6a-menu-detail-design.md`), which this stage follows. Parent
spec: `docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md`. Every call marked *(author's call)* is open to
correction.

## Intent

Attune (settings) and Aspect (display) are the last two built-in screens drawn through a `classic` block
(`ui/v2/builtin/screens/attune.json`, `aspect.json`). After this stage a theme can move, resize and restyle every part
of both screens (tabs, cards, the editor, the stepper buttons, the touch-test pad), which is the point of 2.0: full UI
customization. As in 4b, 5 and 6a, the built-in theme must look **pixel-identical to v1.4** and behave the same.

Next stages: 6c retires the classic block (and deletes the dead Attune knob-row / Aspect dial-preview halves with their
tests); after 6c a short speed stage measures all finished screens and cuts the v2 loop-pass overhead (state record:
nav ~180 us, snap ~172 us, present ~50 us per pass on Menu) *(author's call, 2026-11-24: kept out of 6b)*.

## Goals

1. Attune is an engine screen (`"engine": "attune"`): five tabs, four card slots, the editor (title, value, hint,
   minus/plus, DEFAULT, DONE) are blocks; every v1 tap does the same thing.
2. Aspect is an engine screen (`"engine": "aspect"`): three tabs, four card slots, the editor, and the TOUCH TEST pad
   (a new `touchpad` block a theme may move and resize).
3. `attune.json` and `aspect.json` are rewritten from blocks and render identically to v1.4 in `make -C sim regress`
   for every case under Testing.

## Non-goals

- Retiring the classic block, deleting the dead halves, the `classic` refusal message (6c).
- Loop-pass speed work (its own stage after 6c). 6b must only not make things slower (Anti-goals).
- New settings, new cards, new editor behaviour. ORIENTATION, CALIBRATION, WAKE TOUCH stay disabled.
- Per-setting sources (approach B); names leave room (`attune.raw.*`, `aspect.raw.*` reserved, unused).
- The CYD v1 screens (`ui/screen_attune.cpp`, `screen_aspect.cpp`): untouched.

## Anti-goals (a failure even if it works)

- Any pixel change on built-in Attune or Aspect (live half), or on any screen already converted.
- A card tap that does something different from v1, or a tap where v1 has none (LINK STATUS, NETWORK, empty slots,
  disabled Aspect cards), or a lost tap.
- A setting not saved, or saved differently (the adapter's existing settings path stays the only writer).
- The touch pad registering touches at a different place than it draws.
- Scan or any converted screen slower; Attune/Aspect slower than v1 timed alone (stage 5 recipe, `docs/lessons.md` #20).
- A per-frame allocation, or `snprintf` per block per frame (format once per present, as 5's `mpage` and 6a's `dtext`).

## Constraints

- Modes: 26 of 64 used (`ui/v2/data.h:87-94`); 6b needs about 20 (below).
- Blocks: the built-in theme already uses ~453 of the 490 screen blocks (`MAX_BLOCKS` 512 minus the 22-block bars set;
  every `{"include": "bars"}` copies those 22, `loader.cpp:644-655, 1041`). Attune needs ~41 body blocks (63 of
  `MAX_BLOCKS_PER_SCREEN` 64 with bars), Aspect ~32. See "Limits" below.
- Taps: `MAX_TAPS` 22 per screen (`ui/v2/limits.h:30`), counted statically by the loader including the bars' 10
  (`loader.cpp:834-841`). Attune: 13 + 10 = 23 (over), Aspect 11 + 10 = 21. At runtime only 19 (cards view) or 14
  (editor) show at once; `uieng::HitList` holds 22 (`ui/layout_engine.h:279`, shared with v1). See "Limits".
- Theme and runner state live in PSRAM (`device/v2dev.cpp:197, 230, 239`: built-in and SD `Theme`, `Live` with the
  runner's `BlockState st_[MAX_BLOCKS_PER_SCREEN]`), so the block limits cost PSRAM (8 MB), not internal RAM.
- `MAX_TEXT` 31: fixed text longer than that (the Attune editor's "Changes apply live and save automatically", 41
  chars) must be a source.
- Loader rule (as 4b-6a): engine-specific sources, modes and actions are allowed only on their own engine screen.
- State stays in the adapter (`device/engine_adapter.cpp`: `settings_`, `display_`, `forgetArm_`,
  `pendingSensitivity_`). The runner never owns tab/editor state; actions emit the same v1 `Hit`s
  (`SettingsControl` / `DisplayControl` payloads) that `settingsctl::apply` and the adapter's DisplayControl branch take
  today, unchanged (precedent: 6a's `detail:more` emits `DetailPage`).
- RAM: report `.dram0.bss` and boot heap_min against the 6a merge (55 KB boot heap from bootprobe on 491f4cf).
- Speed: each screen timed alone on the board (v1 engine build vs v2), built-in theme confirmed in the boot log
  (no `v2: <folder>: loaded` line); Scan median ~12-14 ms not crossed; host `make -C sim bench` PASS.

## How the screens work today (for the builder)

Survey §1.1 (Attune) and §1.2 (Aspect) are the reference: geometry, card ids per tab, value/ink rules, editor layout,
tap payloads (tabs 0-4, cards 10+id, minus 30, plus 31, default 32, done 33, FORGET 40), the Aspect draw-vs-hit
enabled-rule difference, the per-frame pad sample, and the live theme step. Code: `ui/settings_controls.h`,
`ui/display_controls.h`, `ui/attune_render.h:52-85`, `ui/aspect_render.h:47-76`, adapter `engine_adapter.cpp`
(settings/display data build ~:424-433, taps ~:742-811, pending sensitivity ~:903-904).

## Approaches considered

Settled by the owner on 2026-11-21 (decision "2.0 stage 6: owner calls"):

- **A. Slot sources, firmware words the text** *(picked)*. Four card slots per screen whose title/value/hint come from
  today's `settingsctl` / `displayctl` wording for the current tab; tones carry v1's ink rule; modes say which look
  is on. 13/11 tap blocks plus the bars' 10 (see Limits). Pixel identity is cheap (same words, same fit).
- **B. Per-setting sources and one block per card** (20 Attune + 12 Aspect cards, each with its own `when`). Over the
  22-tap cap without a new paging scheme, and the theme would have to word values itself (no number formats yet).
- **C. One big `settings` block per screen.** Smallest, but a theme could not move the parts.

## The design

### Scene and text

`Scenes` gains `attune` and `aspect` pointers (`data.h:196`), set only on their engine screens, pointing at snapshots
the adapter fills at present time from what it builds today (`settingsctl::Data`, the Aspect values + `display_` +
`touch::observed()`). The runner formats the slot texts once per present into a `ctlText` struct (as 6a's
`detr::DetailText`, `Ctx.dtext`); with no formatted text the sources format from the scene themselves (slower, equal).
The formatting functions are lifted out of `settingsctl::draw` / `displayctl`'s `drawControls` into shared functions
so v1 and v2 use one wording.

### Sources

| Source | Contents (v1 wording) | Tone |
|---|---|---|
| `attune.card<k>.title/.value/.hint` k=0..3 | current tab's card k (`cardId`); hint = BLE device name for BRIDGE when on and named | value: warn (amber rule), good (green: BRIDGE on), off (non-live), neutral |
| `attune.editor.title/.value/.hint` | the open editor's | |
| `attune.editor.note` | "Changes apply live and save automatically" (over `MAX_TEXT`, so a source) | |
| `aspect.card<k>.title/.value` | `"%u%%"`, `NEVER`/`%u SEC`, OFF/ANIMATION/DIM, theme/sweep/alert names, PLAIN/BRAND ... | off when not enabled (draw rule) |
| `aspect.editor.title/.value/.note` | note: warn `WRITE FAILED - RETRY DONE` on error, the sensitivity note, or the live-preview note | warn on error |
| `aspect.pad.status` | `X %d  Y %d  PRESSED|RELEASED` | |
| `aspect.editor.default` | `DEFAULT`, or `CLEAR` on the touch-test editor | |

Tabs are `button` blocks with fixed labels (SCANNING, RECORDING, ALERTS, BRIDGE, NODES; DISPLAY, TOUCH, APPEARANCE)
*(author's call, builder check Q6)*: only a button carries the `selected` look, and a button's text is its fixed label,
so tab sources would cost a value block per tab with no selected ink. A theme rewords a tab by changing its label. The
builder confirms the list against the v1 draw code and records the final list in the plan's first task.

### Modes (about 20; M_N becomes ~46)

- Attune: `attune.cards` / `attune.editor` (exactly one on); `attune.card<k>.on` (slot k has a card; empty slots draw
  the plain panel under the off-mode, so the builder may need `attune.card<k>.empty` instead), `attune.card<k>.live`
  (the underline), `attune.card<k>.tap` (slot k takes a tap: not LINK STATUS/NETWORK/empty), `attune.editor.tall`
  (the H>=320 fixed line; always on for 480x320, kept for other sizes) *(builder trims to what pixel identity needs)*.
- Aspect: `aspect.cards` / `aspect.editor` / `aspect.pad` (the touch-test editor; `aspect.editor` is off then),
  `aspect.card<k>.enabled` (draw rule: ink, underline), `aspect.card<k>.tap` (hit rule; differs from the draw rule,
  survey §1.2, reproduced exactly).
- Tap gating uses the existing rule that a block hidden by its mode registers no tap (runner.h:327 hits, :338 tap): each card's tap
  block carries `when: <screen>.card<k>.tap`, the drawn card face carries the draw modes. Splitting tap and face into
  two blocks per card is allowed (the tap block is a transparent button over the face) *(author's call)*.

### Actions (their engine screen only)

- `settings:tab=<0..4>`, `settings:card=<0..3>`, `settings:minus`, `settings:plus`, `settings:default`,
  `settings:done`: emit `SettingsControl` with payload tab i, `10 + cardId(tab, k)`, 30, 31, 32, 33. The card action
  resolves k through the current tab at tap time, so NODES (id 14) still becomes the v1 Nav to Mesh and PAIRED PHONES
  (id 11) still becomes FORGET (40) with the adapter's 5 s two-tap arm; the runner does not know about either, it
  emits what `settingsctl::hits` emits for that slot today (the builder lifts the slot-to-hit mapping into one shared
  function both use).
- `display:tab=<0..2>`, `display:card=<0..3>`, `display:minus|plus|default|done`: emit `DisplayControl` with v1's
  payloads, the same way (LABELS toggles in the adapter; for the theme step repaint see "Palette change").
- A tab's `selected` look: on when the scene's tab equals the action's arg (compose.h:68-71, as `ACT_FILTER`).
- Sounds (ALERT SOUND preview), the FORGET arm, pending sensitivity and its error: stay in the adapter, unchanged.

### Limits (builder check Q1, Q2)

- **Blocks** *(author's call)*: `MAX_BLOCKS` 512 -> 1024 and `MAX_BLOCKS_PER_SCREEN` 64 -> 96; the `theme_size` test
  cap (`sim/test_v2_loader.cpp:394`) 64 KB -> 128 KB. Cost: ~45 KB more PSRAM per Theme copy (two copies, built-in
  and SD), plus 32 more `BlockState`s in `Live` (PSRAM); no internal RAM. This also gives SD themes room (today the
  built-in theme leaves them ~37 blocks). Sharing an include set instead of copying it (fewer blocks, same RAM) was
  weighed and left out: it changes loader, runner and draw for no gain the user sees. Measure the load time on the
  board (boot log) before and after.
- **Taps** *(author's call)*: the loader counts the taps that can show together instead of every tap block. A tap
  block with no `when` always counts; tap blocks under the screen's exclusive views count only for their view; the
  most taps in any one view must be <= `MAX_TAPS`. The exclusive views are fixed per engine (Attune: `attune.cards`,
  `attune.editor`; Aspect: `aspect.cards`, `aspect.editor`, `aspect.pad`), not a format key. `MAX_TAPS` and
  `HitList` stay 22 (v1 code and stack unchanged). Any other `when` still counts as always shown (safe).

### Palette change on a v2-owned screen (builder check Q3)

Today `engineadapter::themeChanged()` on Aspect calls only the v1 store's `themeChanged()`, which is drained without
drawing when v2 owns the screen (`engine_adapter.cpp:310-316, 485`), and the runner's block signatures do not include
the palette (`runner.h:557`). So after a THEME step, unchanged v2 blocks would keep the old colours. Fix
*(author's call)*: `themeChanged()` also calls the runner's `invalidateAll` when v2 owns the screen (every screen, so
the console `THEME n` command is fixed too). A runner test pins it (RED first: a palette change repaints every block).

### Inks and fonts (builder check Q5)

v1's look-pack hooks (`scanr::highlightEdge`, role fonts via `RoleScope`, `panelFill` art) only differ from the
built-in values under a v1 layout pack (`ui/layout_engine.h:176-182`), and any layout pack forces the v1 fallback
(`engine_adapter.cpp:458`, `sim/test_v2_pixels.cpp:680-694`). So when v2 draws, they are always the built-in values:
the tab underline is `WITCH_HI` (via the existing ink names), values use the default font, panels are plain `bg`. No
`highlight` ink and no pack pixel tests in 6b *(author's call)*. (The 6a design's mention of `ROLE_TITLE` was the same
case; there is no role code in `ui/v2/`.)

- Stepper buttons (`subr::stepBtn`, drawn at `y+1, h-2` inside the 44-high tap rect, `ui/sub_render.h:22-24`): plain
  button blocks (bg `mix:panel,void,1/3`, `edgeLit` frame, "-"/"+" scale 2, WITCH_HI glyph); verify the label centring.
- The card's live underline is 1 px (`settings_controls.h:108`, `aspect_render.h:73`); the button underline is always
  2 px (`draw.cpp:654`), so the card underline is its own 1 px block.
- Inks differ between the screens: Attune editor title DIM, DEFAULT BRIGHT; Aspect editor title BRIGHT, DEFAULT/CLEAR
  TEXT; tab underline inset 8/16 on Attune, 10/20 on Aspect.
- On Aspect, DEFAULT/CLEAR and DONE show in both the editor and pad views: one block each under `!aspect.cards`
  (`modeNot`), not duplicates.
- Text fitting: v1 fits values to `w-16` (cards) and `w-24` (editor); v2 `fit` uses `w-8`, so value rects are inset
  (stage 5/6a convention).

### `touchpad` block (Aspect only)

Draws the pad frame, four corner crosses and up to 32 trail dots from the Aspect scene, through a function lifted from
`aspect_render.h` (as `domr::drawMap`). Its rect is a theme choice (owner decision 2026-11-21: themes may move/resize
the pad), and `displayctl::sample` takes the rect to hit-test instead of reading `l.pad` *(author's call, builder check
Q4)*:
- v2 owns Aspect: the rect of the screen's touchpad block, read from the loaded theme (it is static, so it is right on
  the first frame; no lag from the last present). A v2 Aspect screen with no touchpad block samples nothing.
- v1 fallback (a layout pack) or a build without `UMBRAVOX_V2` (the `ws-c5-35-engine` speed baseline): `l.pad`, as today.

Settings: inks only. Size: at
least 64x64, inside the body *(author's call)*. Repaints mark only the pad rect and the status line, not the body.

### Built-in theme

`attune.json` and `aspect.json` become block files at v1's rects (`displayctl::layout()`, `settingsctl` tab rects at
480x320) plus `{"include": "bars"}`; `builtin_theme.inc` regenerated. The blocks-demo example's `attune.json` and
`aspect.json` move to blocks too, so the hand check exercises them; update `docs/v2/format.md` (new engines, sources,
modes, actions, `touchpad`, `highlight` ink).

### Order of work

Two halves with a handoff between them (token budget): **Attune first** (sources, modes, actions, slot-to-hit
function, built-in JSON, tests), then **Aspect** (adds the touchpad, the rect hand-off, the live theme step). Each half
ends green on host tests and regress; hardware timing and hand checks run once at the end.

## Testing

- Loader: new engines, sources, modes, actions, `touchpad` and `highlight` accepted on their screen and refused
  elsewhere; touchpad size limits; unknown `attune.*`/`aspect.*` refused.
- Render vs v1.4 (whole panel, all palettes, as `mesh_matches_v1`): Attune every tab (cards view) and every editor;
  value inks: discovery active (amber), paused, bridge on/off, PIN shown, FORGET armed (TAP AGAIN), non-live cards;
  Aspect every tab and editor, sensitivity FACTORY, alert style disabled/enabled, write error, touch-test pad empty /
  pressed / full trail (32) / released.
- Limits: a screen with 23 tap blocks split 19/14 over Attune's views loads; 23 always-shown taps is refused; the
  built-in theme loads with room to spare (print the block count); `theme_size` under 128 KB.
- Palette: a THEME step on Aspect (and one other v2 screen) repaints every block in the new colours.
- Taps (runner, vs v1 `settingsctl::hits` / `displayctl::hits` for every tab x editor state): the same hit list,
  payloads and rects; no tap on LINK STATUS, NETWORK, empty slots, disabled Aspect cards; NODES opens Mesh; FORGET
  needs two taps within 5 s; DONE on sensitivity with a write failure keeps the editor.
- Touchpad: a moved/resized pad samples touches inside its own rect and none outside.
- Navigation: Menu -> Attune/Aspect, `open:fleet` lands on the NODES tab, `open:bridge` on BRIDGE, BACK as v1.
- Speed and hardware: bench, bootprobe, `.dram0.bss`, heap_min, Attune and Aspect timed alone (v1 vs v2), Scan
  `draw_avg` against the merge base; built-in theme confirmed in the boot log.
- Owner hand checks: every Attune tab and a few editors (a value changes and survives a reboot), FORGET two-tap,
  ALERT SOUND plays on step, every Aspect tab, brightness, theme step recolours live, LABELS toggle, touch test pad.

## Answers from the builder check (2026-11-24)

A fresh reader raised six questions (`private/agent/notes/stage6b-builder-check.md`), all settled above as author's
calls: the block budget (raise the limits, PSRAM only), the tap cap (count taps per exclusive view), the palette
repaint on v2 screens (invalidate on theme change), the touchpad rect in fallback and v1 builds, the look-pack hooks
(moot under v2, dropped), and fixed tab labels. It also corrected line references (tap rule `runner.h:327/338`,
pending sensitivity `engine_adapter.cpp:903-904`).

## Left to the builder

- Exact rects, inks and y values from the v1 draw code, matched to v1.
- The final source and mode lists (trim modes to what pixel identity and tap gating need), recorded in the plan's
  first task.
- How the adapter gets the touchpad rect from the runner (accessor on the loaded screen).
