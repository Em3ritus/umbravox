# Designer 2.0 stage (c): build a theme from nothing

Status: design approved in conversation (2026-12-01); builder check done (private/agent/notes/c/builder-check.md). Parent: `2026-11-25-designer2-design.md`
("Shape of the work" (c), Constraints "What from nothing means", "The editor model"). Format: `docs/v2/format.md`.

## Intent

Stage (c) is the stage that meets the owner's 2.0 goal: an author starts from a blank theme and builds a whole
theme in the browser without touching JSON. Stages (a)-(b2b) gave a viewer and an editor for themes that already
exist; (c) adds what you need when nothing exists yet: screens to make, blocks to add, taps to wire, sets, lists,
modes, and a map of where everything leads.

## Goals

- "New blank theme" opens a **plain** starting theme (owner, 2026-12-01), not the bare test minimum.
- Screens panel: add, duplicate, delete, rename plain screens; on any screen set start, menu and background.
  Engine screens cannot be added, duplicated, deleted or renamed (parent spec, Constraints).
- Block palette: add a block of any type to the current screen.
- Taps and holds: an action picker that only offers what exists and what the loader accepts there.
- Sets: make a set, include it, edit a set's blocks in place (every screen that includes it changes), detach.
- Lists: edit a list's row template (the row's own blocks).
- Modes: edit a block's `when`, and preview a screen in each of its modes.
- Navigation map: screens as boxes, taps as arrows, unreachable screens flagged.

## Non-goals

- Try-it mode, checks panel, starting-point picker beyond built-in/blank/open, USB install: stage (d).
- Alerts and rites (after the designer is live).
- Any new format key or loader rule. The one firmware-side text change is the format doc's para section (below).

## Anti-goals

- The designer deciding anything the device decides (parent spec). The palette, the action picker and the map ask
  the loader; they do not carry their own copy of the rules.
- A blank theme the device refuses.
- An edit that leaves the author stuck (for example a delete that makes the theme unloadable with no way back but
  undo is fine; a silent break is not).

## Constraints

- 480x320 panel, 44 px taps, limits in `ui/v2/limits.h` (32 screens, so 21 plain; 4 sets; 96 blocks per screen).
- Every screen reachable from `start` (`go`/`menu`/`filter`/`open`); Detail only through a list's `open` rows.
- Plain ES modules, node tests (`npm test`), no framework, no bundler (parent spec).
- Owner's usage is tight: Sonnet implementers, one final review per sub-stage.

## Approaches (owner picked all three, 2026-12-01)

1. **Split into (c1) and (c2), built on the existing editor (picked).** (c1) blank theme, screens panel, block
   palette, para doc fix, tap/hold picker: the smallest "build from nothing". (c2) sets and detach, row templates,
   modes, navigation map. Each merges after the owner's browser check. One big stage was rejected: twice the wait to
   try anything, and one review over that much code misses things.
2. **Blank theme as real files (picked)**, in `docs/v2/examples/blank/` next to `blocks-demo`. The designer opens it
   like any theme; the simulator tests load the same files with the device loader (as `sim/test_v2_example.cpp` does
   for blocks-demo), so the tests prove the device accepts it. Rejected: generating it in JS (nothing proves the
   device takes it). Cost: one more folder to keep current when the format changes.
3. **Map arrows from the loader (picked).** The loader already computes where each screen leads (`v2nav`) for its
   reachability check; a designer-only bridge export (`web/designer/wasm/bridge_v2.cpp`) hands the designer that
   edge list and the unreachable set. No firmware change. Rejected: reading taps in JS (a second copy of the rules).

## The design

### The blank theme (c1)

Owner approved this shape (2026-12-01). Plain boxes and text in role colours, no art, no fonts.

- Manifest: name "BLANK", `start: "scan"`, `menu: "menu"`, the 11 engine screens, one set `bar`.
- Set `bar`: the title bar's box and a BACK button (`back`) at the top right. Included by every screen except Scan.
- Each screen: its name as a title text in the bar (per screen, since a set's text is the same everywhere).
- Scan: its own bar with a MENU button (`menu`) instead of BACK; the rest empty.
- Menu: eight labelled buttons, two rows of four (CODEX, DOMAIN, MESH, OMENS, ECHOES, ATTUNE, ASPECT, FILES).
- Codex and Domain: a list (`codex.filtered`, `domain.rows`) whose rows `open` Detail, one text row.
- Detail: the bar (BACK). Every other screen: the bar only.
- Reachability: Scan -> Menu (MENU) -> the eight Menu buttons; Codex/Domain rows -> Detail. All 11 reached.
- Left out on purpose: live data on Scan, the built-in tiles (THEMES and so on). Those come from the built-in theme.
- Tests: native (`make -C sim test`) loads it strict and it passes; designer test loads it and gets no problems;
  render goldens added for it.

### Para doc fix (c1, owner's call 2026-12-01)

`docs/v2/format.md` "Para blocks": a para takes no `on_tap`/`on_hold`, and `valign`, `text_y`, `underline` do not
apply; to make something tappable, put a button next to it. The loader is unchanged. The panel's para table drops
those keys (the props-vs-doc test follows the doc).

### Screens panel (c1)

- Lists every screen (engine screens marked and fixed), with start and menu marked.
- Plain screens: add (blank, with the `bar` include if the theme has that set, else empty with one title text),
  duplicate, rename, delete. Ids follow the manifest rule (1-15 of `a-z 0-9 _`); at 21 plain screens "add" is off.
- A new or duplicated screen starts unreachable (owner, 2026-12-01: allow it with a warning). The editor keeps it:
  a "cannot be reached" line for a screen the author just added does not count as a new problem for the
  revert-on-new-problem rule, and the screen shows "nothing leads here yet". The picker offers it at once. The
  theme cannot be downloaded until it is reached (download already follows the verdict; stage (d) collects it).
- Rename rewrites the file name, the manifest's `screens`, `start`/`menu` if they named it, and every `go:<old>`
  action in screens and sets, as one undoable edit.
- Delete: one undoable edit that removes the file and the manifest entry and turns every tap that pointed at it into
  `back` (a button needs a tap, so removing the key would make the loader refuse the delete). Deleting the start or
  menu screen is refused until another screen takes that role. The panel lists what was changed. If the theme then fails (an unreachable screen), the loader's reason shows as
  usual; the author can undo. (Builder's call how the cleared taps are shown.)
- Any screen: set as start, set as menu, background colour (`bg`).

### Block palette (c1)

- One entry per block type in `docs/v2/format.md`'s table. A new block lands at a free spot on the 4 px grid with
  the fewest keys that make it valid (from the props tables), then goes through the normal load.
- Types the loader refuses on this screen (for example a para outside Omens/Files, a chart outside Detail) are shown
  greyed with the loader's reason, found by trying the add in a draft load, not by a JS list of which type goes where.

### Action picker (c1)

- For `on_tap` / `on_hold` on any block (button, list, ...): a list grouped as "go to" (every screen that exists,
  except Detail), "move" (`back`, `menu`), and the screen's own actions (the action list in format.md).
- Each candidate is tried in a draft load; only the ones the loader accepts on this block and screen are offered.
  A refusal counts against a candidate only when the trial adds a problem line that the current theme does not have
  (the editor's existing "new problem line" rule), so a theme that already has problems still gets a picker, and the
  same rule applies to the palette. (Author's call.)
  At ~1.3 ms per load and a few dozen candidates that is fast enough to do when the picker opens.
- Raw text entry stays available (as today's panel field) for authors who want it.

### Sets (c2)

- Make a set from the selected blocks (they move into `sets/<id>.json`, an `include` takes their place); include an
  existing set on any screen; up to 4 sets.
- Blocks from an include are editable (today they are locked): an edit changes the set file, and the panel says how
  many screens include it. Detach copies the set's blocks into the screen in place of the include.

### Row templates (c2)

- Selecting a list opens its row template: the row's blocks drawn at row size, editable with the same canvas tools
  (move, resize, palette of row kinds, panel). Rects stay relative to the row.

### Modes (c2)

- A mode switcher on screens that have modes (the format's per-screen mode table): the preview draws that mode.
- A block's `when` is a field in the panel offering that screen's modes.

### Navigation map (c2)

- A view with every screen as a box and each tap as an arrow (label: the block's label), from the bridge's edge
  export. Unreachable screens are flagged red from the loader's verdict. Clicking a box opens that screen.
- Layout: start screen first, then by distance from start (builder's call on the exact layout).

## Testing

- `npm test` grows with each part (blank load, screens panel edits and undo, palette per type, picker offers, set
  edit/detach, row edits, mode switch, map edges vs the loader).
- `make -C sim test` for the blank theme (strict load, goldens) and the bridge export's host side if any.
- No firmware behaviour changes, so no hardware gate, unless the builder finds a loader change is needed (then it
  stops and asks).
- Owner checks each sub-stage in the browser before it merges.

## Left to the builder

- Exact UI layout of the screens panel, palette, picker, map; the free-spot rule for new blocks.
- Bridge function names; how the draft-load "try" is batched. (c1 may add a designer-only bridge export if the
  existing problem output is not enough; no firmware change.)
- The blank theme's exact rects and colours, within the shape above.

## Author's calls (flag any that are wrong)

- Scan does not include `bar` (it has MENU, not BACK); every other screen does.
- Rename rewrites references; delete turns taps to the deleted screen into `back` (undoable) rather than refusing.
- Palette and picker grey out or hide what the loader refuses, found by trial loads.
- Blocks from a set become editable in (c2); until then they stay locked as today.
