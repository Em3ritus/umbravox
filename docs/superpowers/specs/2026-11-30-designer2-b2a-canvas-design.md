# Designer 2.0 stage (b2a): the canvas editor

Status: approved (2026-11-30). Parent: `2026-11-25-designer2-design.md` (stage (b), split by the owner's
"you choose" into (b2a) canvas and (b2b) panel and storage). Builds on b1's `Problem.file/item/child/key`.

## Intent

Open a theme in the v2 designer and change it by hand on the picture: pick a block, drag it, resize it, reorder,
delete, duplicate, undo, and download a zip the device accepts. The device's own loader judges every edit and its own
code draws every frame, so the designer decides nothing. For theme authors who know the device, not the JSON.

## Goals

- Select a block on the drawn screen (click; Tab and arrow keys also work). Move and resize with 4 px snap plus guides to
  the edges and centres of other blocks on the screen. Arrow keys nudge 1 px (Shift: 4 px).
- Bring forward / send back, delete, duplicate (offset 8 px, snapped).
- Undo and redo (about 100 steps). Download a zip (`theme.json`, `screens/`, `sets/`, `art/`, `fonts/`) that
  `tools/sdput.py put` and the device accept.
- A refused edit never breaks the page: the last good state stays, and the loader's own reason is shown.

## Non-goals (these are b2b or later)

- The property panel for every key, the raw JSON tab, picture and font import, autosave. (b2a is rect, order, delete,
  duplicate only.)
- Editing a block that came from a set: it can be selected and is shown locked ("from set X: edit it in the set").
  Detach is stage (c).
- Adding a block of a new type, screens, sets, taps, modes, navigation map (stage (c)). Try-it and install (stage (d)).
- Any new format key, any firmware change.

## Anti-goals

- The page deciding anything the device decides: no rect rule, limit, or tap rule in JS. The only geometry the page
  computes is the drag arithmetic (snap, guides, delta) to propose a new `rect`; the loader accepts or refuses it.
- A load-then-save that drops keys of a hand-written theme. Edits parse the file, change one value or one array
  position, and write it back; every other key and value stays (key order and whitespace may change).
- Losing the author's work to a refused edit or a wasm error.

## Approaches considered

1. **Page elements laid over the drawn canvas (picked).** The device code paints the screen into the existing
   `<canvas>`; one absolutely positioned element per block (with resize handles) sits on top. The page gives
   hit-testing, focus and keyboard for free; no drawing code of ours.
2. Handles drawn into a second canvas with our own hit-testing. Rejected: more code, no keyboard or focus for free.
3. A panel only (type x, y, w, h). Rejected for b2a: it misses the point of a canvas editor; the panel is b2b.

## The design

**What the page needs from the bridge (new, host and wasm only; the firmware is untouched).** Today the bridge exposes
no block geometry. Add to `web/designer/wasm/bridge_v2.cpp`, all read-only over the loaded `Theme` and `Draft`:
`uv2_block_count(screen)`, and per block: its absolute `r`, its `type`, and its origin `(item, child)` (+ whether it
came from an include). The loader fills `Draft::origin` only in draft mode, and today `uv2_load()` runs draft mode only
for a refused theme. So `uv2_load()` also runs `loadDraft` after a successful strict load, for the origins only (the
draft/strict parity invariant says both agree; a mismatch is a bug, covered by a node test). Strict `load()` and the
firmware are not touched.

**Edit model.** The model is the theme's files as parsed JSON (as the parent spec says). An edit is one of:
set `rect` on `blocks[item]` (or `blocks[item].blocks[child]` for a group child); move an item in the `blocks` array;
delete an item; insert a copy of an item. A group child's `rect` in JSON is relative to its group, while the drawn `r`
is absolute: the page converts with the group's own `r` (read from the same bridge call), no other rule.
Each edit: snapshot the touched file's text (undo stack), write the changed JSON, re-run `v2.load`, redraw.
If `load` reports a problem the edit did not already have (compare against the problem list before the edit), the edit
is reverted, the snapshot popped, and the loader's reason line is shown on the page. A theme that was already refused
before the edit may still be edited; only new problems revert the edit.

**Includes.** A block whose origin is an include copy carries `(item, -1)` of the include item, not a position in the
set's file; it is locked in b2a. Z-order moves treat an include as one item and never split it.

**Drag.** While dragging, the page applies the edit to the model on every pointer move for the moved block's screen
(the spike measured 1.3 ms load and 1.3 ms compose); the undo snapshot is taken once at drag start. Guides come from
the other blocks' absolute rects on the same screen, taken from the bridge.

**Files.** New `web/designer/v2/js/editor.js` (model, edits, undo; no DOM, node-testable) and `canvas.js` (overlay,
pointer and keyboard); `viewer.js` and `index.html` gain the edit chrome; the viewer stays usable read-only. The zip
writer is the v1 `zip.js` (the builder confirms its API; reuse, do not copy). The page title and lede change from
"viewer" to "editor".

## Testing

- Node (with the built wasm): bridge block list equals the JSON's blocks for the built-in theme and the example theme;
  origins correct for plain blocks, group children and include copies; draft/strict origin parity on a good theme.
- Node: move/resize/reorder/delete/duplicate each produce the expected JSON; a drag that makes a rect leave its group,
  or leaves the screen, reverts with the loader's reason; undo restores byte-equal text; load-then-save of the built-in
  and example themes keeps every key (compare after normalising key order and whitespace).
- Zip: the downloaded zip passes `tools/sdput.py`'s name checks and loads through `v2.load` unchanged.
- Host: `make -C sim -j$(nproc) test` stays green (the bridge change is wasm-side; nothing in `ui/v2` changes).
- Owner's check in the browser: select, drag, resize, reorder, undo, download. No hardware gate (no firmware change).

## Left to the builder

Handle size and look, guide colours, keyboard shortcuts beyond arrows, exact bridge function names, where the undo
stack lives, how the status line phrases a revert.

## Author's calls (flag any that are wrong)

- (b2a) edits are rect, order, delete, duplicate only; the panel, raw JSON, art/fonts and autosave are (b2b).
- Include copies are read-only on the canvas in b2a.
- A new problem reverts the edit; a theme already refused may still be edited.
- 100-step undo, 4 px snap, 8 px duplicate offset, Shift+arrow 4 px.
- `uv2_load()` also runs `loadDraft` after a good strict load, for origins (wasm only).
