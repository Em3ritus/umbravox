# UMBRAVOX 2.0: themes that rebuild the whole interface (Waveshare) — Design

Status: draft for the owner's review. Follows `2026-11-17-ui-overhaul-design.md` (v1 layouts, shipped in v1.4.0).
Research behind it: the owner's private notes on the WiFi Pineapple Pager's theme system.

## Intent and why

The owner wants a theme author to be able to **make the interface their own**: change every piece of every screen
(where it sits, its size, its shape, its look), the header and footer, the buttons, **add new screens, choose what
each screen shows and change how you move between them**. The model is the Hak5 WiFi Pineapple Pager, where a
theme is a folder of screen files and pictures and can overhaul the whole UI.

v1 layouts (v1.4.0) stop short of that: header and footer pieces must stay in their bars because every other screen
draws at one fixed size (the v1 spec asked for screens that fit the free area; the build shipped a fixed-size check
instead), the insides of screens other than Scan cannot be edited, and the set of screens and the navigation are
fixed. The owner hit this moving the GPS piece and wants the next big version to remove the ceiling rather than
raise it a little.

## Scope decisions (owner)

- **A new major version, 2.0**, built alongside v1.x. v1.x keeps shipping fixes; 2.0 ships when complete.
- **Waveshare 3.5" (480x320) only.** The CYD stays on v1.x and the v1 designer (fixes only) and is phased out.
- **Themes may add screens, choose what information each shows, and change navigation.**
- **The theme builder does all of it at launch**: build screens, place and shape blocks, wire navigation, visually.
  No "hand-edit the files for now" stage is released.
- Data, not scripting (carried over from v1): a theme is files the device reads, never code it runs.

## Goals

- A theme is a folder: a manifest, one file per screen, pictures, fonts, sounds. The built-in UMBRAVOX interface is
  itself shipped as a theme in this format and looks as it does today.
- A screen is a list of **blocks** placed in pixels. Blocks are drawn by firmware code (fast, fixed-point) and
  configured by the theme: position, size, picture frame (any shape via transparency), fonts, colours, what data
  it shows, what a tap on it does.
- Navigation is the theme's: which screen starts, what each button opens, tabs, back, the menu's contents.
- Header and footer are just blocks; each screen has its own or none, or includes a shared set.
- The designer: a live preview drawn by the device's own code (wasm, as today), a screen list, a block palette,
  drag/resize/shape, a property panel, a navigation map, the speed meter, a "try it" mode that taps through screens.

## Non-goals

- The CYD (any build) in 2.0. Portrait. Other boards (the format names its board so one can be added later).
- Scripting, expressions, user code of any kind.
- Timeline/keyframe animation. Animation is the per-block effects that exist today (flash, pulse, shake), sweeps,
  and clips.
- New radio behaviour. A screen shows only what the device already collects; nothing a theme does can transmit.
- Changing what the firmware records, logs or uploads.

## Anti-goals (a failure even if it works)

- A theme that can strand the user (no way back to settings/theme switching) or that boot-loops, hangs or crashes.
- A theme that hides an alert or makes it unreadable.
- A theme that makes drawing slow enough to starve the radio (the meter and boot probe must catch it).
- The built-in interface visibly changing in the move to 2.0 (renders compared to v1.4 baselines; deliberate
  differences listed and approved).

## Constraints (from the code and the hardware)

- ESP32-C5, single core, **no FPU**. Two speed numbers, both kept: the hardware gate (boot probe: median scan draw
  ~12 ms, a rise past ~14 ms is a regression) and the designer meter's per-theme limit (built-in theme's slow
  frame +15%). Drawing is in horizontal strips (`scan_render.h`); only changed regions are pushed (dirty rects).
- `ws-c5-35-engine` `.dram0.bss` is at its cap and boot heap must stay above 55 KB: every new table lives in PSRAM
  (8 MB). Theme data is parsed once at boot into compact PSRAM structures; nothing parses JSON per frame.
- Touch targets at least 44 px (resistive panel). Hit regions come from the same rects as drawing (v1 rule).
- Today's screens are code: per screen a `*_present.h` (change detection), `*_render.h` (drawing) and a layout
  function in `ui/layout_engine.h`; the engine router (`ui/router.h`) owns navigation. Many layouts already divide
  `body` proportionally (menu grid, Codex filter bar and list, sub-screen title band); others assume fixed sizes.
- The designer runs the device's own drawing code through wasm (`web/designer/wasm/bridge.cpp`) and checks layouts
  with the device's own loader.

## Approaches considered

1. **Pager-style, staged on v1** (each existing screen gets its parts exposed; header/footer free; then per-screen
   chrome; then free layers). Builds on v1, lowest risk, but screens stay the firmware's fixed set.
2. **Screens as data on a block engine** (chosen by the owner): every screen, including the built-in ones, becomes
   a data file of blocks; the firmware provides the blocks and the screen runner; themes add screens and own
   navigation. Most freedom; a large rewrite; speed and memory must be designed in.
3. **Fully generic primitives** (rectangles, text, images only; lists and radar built from primitives in data).
   Rejected: per-frame cost of interpreting a list or radar from primitives on a no-FPU core, and it amounts to a
   scripting language.

The owner chose 2. The blocks keep the expensive drawing in compiled code, which is what makes 2 feasible.

## What a 2.0 theme is

```
mytheme/
  theme.json        manifest: format 2, board "waveshare35", name, author, palette, fonts, start screen,
                    shared chrome sets, the list of screens, alert screens, sounds
  screens/*.json    one per screen: background, blocks, navigation hooks, effects
  art/  fonts/  sound/
```

- **format 2** packs are read only by 2.0 firmware; 2.0 also reads v1 (format 1) packs as today (colours,
  centrepiece, sweep, alert, v1 layout) by translating them onto the built-in theme. v1 firmware skips format 2.
- Limits (file sizes, block counts per screen, number of screens, pictures) are fixed numbers in the loader and the
  submission pipeline, chosen from PSRAM and speed measurements (builder sets them, see below).

### Blocks

A block has: `type`, `rect`, `frame` (nine-slice picture: this is how shapes are made, e.g. round or angled
buttons via transparent corners), `bg`, fonts per text role, colours, `effect`, `on_tap` (an action), and
type-specific settings. Proposed block types (builder finalises the list from today's screens):

| Block | Shows | Notes |
|---|---|---|
| text | fixed words | font, size, align |
| value | one live value through a template (GPS fix, battery, counts, channel, time, record state...) | the "variable" of the Pager |
| picture / clip | art or an animated clip | clip as today's radar video |
| button | a frame + label/icon, normal / pressed / selected looks | `on_tap` required |
| radar | the radar (sweep styles, sightings) | today's radar code, resizable within today's limits |
| spectrum, channel, badge | as on Scan today | |
| count tile | a count with its sparkline | |
| list | a scrolling list of a data source with a row template (stripe, name, meter, channel...) | Codex, Domain, POI, Omens, Echoes, Files, mesh nodes |
| map / plot | located sightings / POI | Domain's map |
| settings control | toggles, sliders, choices bound to a setting | Attune, Aspect |
| group | a panel with a frame holding other blocks | optional; keeps rects relative |

**Data sources** are a fixed, named list the firmware publishes (e.g. `wifi.count`, `ble.recent`, `gps.fix`,
`codex.all`, `codex.filter(band)`, `poi.list`, `mesh.nodes`, `alerts.history`, `files.logs`, `settings.*`). A new
screen is any combination of blocks over these sources.

### Navigation

- Actions: `go(screen)`, `back`, `menu`, `open(detail of the tapped row)`, `filter(...)`, `mark_poi`,
  `record.start/stop`, `set(setting, value)`, `dismiss_alert`. A fixed list; no conditions or expressions.
- The manifest names the start screen; screens are a graph the designer draws as a map.
- **The way out (firmware, not theme):** holding a finger anywhere for about 3 s opens the built-in menu (theme
  switcher, settings, record stop). Booting with no SD card, or after a theme failed to load, uses the built-in
  theme. A theme cannot remove either.
- Alerts: alert screens (per level) are theme screens, but the firmware decides when they show, keeps the alert's
  words readable (minimum size and contrast checked at load) and keeps tap-to-dismiss.

## Device behaviour

- Boot: load the manifest and screens into PSRAM, validate everything (rects on screen, 44 px taps, actions point
  at real screens, every screen reachable, pictures exist, limits). Any failure: built-in theme, plus a one-line
  reason on the theme screen and in the log.
- Each frame: the screen runner asks each block whether its data changed (the present step, per block), draws the
  changed blocks into strips, and pushes their rects. Blocks that animate declare their own rects.
- The existing screens become blocks + data sources step by step; until a screen is converted it stays a
  "classic" block that draws today's screen inside a rect (lets the device run during the whole migration). Retired in stage 6c; refused since.

## Speed

- The meter (`meter.h`, the designer's meter) measures each screen of a theme with the device's code; a screen
  over budget cannot be downloaded. Budget per screen: the built-in screen's own cost +15% (as v1), and for new
  screens a fixed ceiling the builder sets from measurements.
- Boot probe and frame timing on the Waveshare gate every firmware stage.

## The designer (2.0)

A new mode of the existing designer (v1 mode stays for the CYD and v1 packs):
- Screens panel (add, duplicate, delete, rename, start screen), block palette, canvas with drag, resize, snap and
  guides, property panel (data source, template, fonts, frame, colours, effect, on tap).
- Navigation map: screens as boxes, taps as arrows; unreachable screens flagged.
- Try-it mode: tap through the theme in the preview, alerts can be fired.
- Checks panel: the device loader's verdict per screen, meter per screen, contrast, 44 px.
- Starting points: the built-in theme and a few very different gallery themes.
- Download as a pack; install over USB as today.

## Testing

- Host (sim): loader accepts/refuses cases; every block type rendered at several sizes; the built-in theme
  rendered through the block engine compared with v1.4 baselines; navigation graph checks; the way out.
- Designer: node tests as today, wasm parity (designer verdict == device verdict).
- Hardware: boot probe and frame timing per stage; RAM numbers per stage.

## Stages (each ends with something that runs on the Waveshare)

1. Format 2 manifest + screen files + loader + screen runner with the "classic" block; the built-in theme expressed
   as one classic block per screen. Way out. (Proves the plumbing; looks identical.)
2. Core blocks: text, value, picture/clip, button, group; header and footer rebuilt from them; navigation actions.
3. Scan's blocks (radar, spectrum, channel, badge, count tile); Scan converted.
4. List + row templates + data sources; Codex, Domain list, POI, Omens, Echoes, Files, mesh converted.
5. Map/plot, settings controls, detail; Domain, Attune, Aspect, Detail, menu converted. Classic block retired.
6. Alert screens (folds in the planned alert-card text box).
7. Designer 2.0 (can start in parallel from stage 2, on the wasm bridge).
8. Pipeline + docs + gallery themes; release 2.0.

## Left to the builder

- Exact block list, their settings and JSON field names; the data source list (derived from today's screens).
- File format details (rect arrays vs objects, ids), limits and their numbers (from measurements).
- How v1 packs map onto 2.0, piece by piece.
- Hold-to-escape duration and its feedback (a ring filling under the finger, say).

## Settled after the builder check (author's calls)

- **Where the code lives:** on `main`, as a new Waveshare build env (e.g. `ws-c5-35-v2`) with the 2.0 engine in new
  files (`ui/v2/`); v1 code is not refactored for 2.0's sake, and v1 tests, CYD builds and render baselines stay
  green at every stage. Feature work per stage in a worktree branch, merged when the stage passes. No long-lived
  2.0 branch.
- **Gestures:** tap; drag to scroll (lists, map) and to move sliders; the existing short hold (bridge chip) stays a
  block option. The way out is a **still** finger held ~3 s: any movement cancels it, and it fires after any block's
  own hold, so it never steals a scroll or a short hold.
- **Screen context:** the firmware keeps a small context (selected row, active filter, current POI) that actions
  set (`open`, `filter`) and data sources read (`selected.*`, `codex.filtered`). Detail is an ordinary themeable
  screen reading `selected.*`.
- **The built-in theme** is format-2 data compiled into the firmware (flash), so it works with no SD card; its size
  is measured against the app partition in stage 1.
- **Overlap:** blocks may overlap; z-order is file order; a transparent frame shows what is under it. When a block
  redraws, the blocks under and over its rect are drawn into the same strip (strip drawing already composes), and
  the meter charges that cost.
- **Sizes:** each block type declares its minimum (and where needed maximum or aspect, e.g. the radar stays square
  within today's radius range); the loader and designer enforce them.
- **Speed for new screens:** the ceiling is the most expensive built-in screen's slow frame +15%.
- **Alerts:** every alert screen must contain the firmware's alert-words block; the loader checks its size and
  contrast. v1 packs map onto 2.0 as equivalents (same pieces in the same places), not pixel-identical; the
  built-in theme is pixel-identical to v1.4 except listed, approved differences.
- **Designer sample data:** the sim fixtures already used for renders (`sim/*_fixture.h`), through the wasm bridge.

## Decisions made here (author's calls; flag any that are wrong)

- The way out is firmware-owned (hold ~3 s anywhere; no SD = built-in theme).
- Screens show only data the device already collects; no new radio behaviour.
- The built-in interface becomes the first format-2 theme.
- v1 (format 1) packs keep working on 2.0.
- Blocks, not generic primitives (approach 3 rejected for speed).
- A "classic" block wraps unconverted screens so the device works throughout the migration (retired in stage 6c; refused since).
