# Designer 2.0 stage (b2a): canvas editor Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** In the v2 designer, select, move, resize, reorder, delete and duplicate blocks on the drawn screen, undo/redo, and download a zip the device accepts.

**Architecture:** The theme's own JSON files are the model. A DOM-free `editor.js` changes one JSON value or one array position per edit, re-runs the wasm load, and reverts the edit if it creates a new problem. `snap.js` is pure drag arithmetic. `canvas.js` lays page elements over the existing `<canvas>`. One new read-only wasm export gives block rects and origins.

**Tech Stack:** plain ES modules, node `--test`, the existing emscripten wasm build (`tools/build-designer-wasm.sh`). No framework, no bundler.

**Spec:** `docs/superpowers/specs/2026-11-30-designer2-b2a-canvas-design.md` (parent: `2026-11-25-designer2-design.md`).

## Global Constraints

- No firmware change; nothing in `ui/v2/` changes. `make -C sim -j$(nproc) test` must stay green (run backgrounded, tail the output; serial takes over an hour).
- No rule is written twice: JS never checks limits, rects, taps or reachability. It proposes a `rect`; the loader decides.
- Theme text is untrusted: everything from a theme goes into the page with `textContent`, never `innerHTML`.
- Load-then-save keeps every key and value of a hand-written theme (key order and whitespace may change).
- Work in `git worktree add .worktrees/designer2-b2a -b designer2-b2a`. Tests first: show RED before each implementation. Run tests as `make X && ./X` style (build then run; never grep a stale binary). Show `git diff --stat` before claiming a file changed.
- Never push. Commits: author Em3ritus, ending with exactly one trailer `Co-Authored-By: Claude <noreply@anthropic.com>` (no model name, no `Claude-Session:` line).
- `web/designer/wasm/uv_preview.*` is a build output: rebuild with `tools/build-designer-wasm.sh` before `npm test` (the test helper `_v2wasm.mjs` does it).
- Defaults from the spec: 4 px snap; guides to other blocks' edges and centres within 4 px; arrows nudge 1 px, Shift+arrow 4 px; duplicate offset 8 px; undo depth 100.

## Review Focus

1. A theme that is already refused (drawable) can still be edited; an edit that adds problems is reverted, one that removes or keeps them stands. Test in Task 2.
2. A loader-dropped block leaves a gap: blocks map to JSON by origin `(item, child)`, never by array position. Test in Task 2 (a screen with a bad block before a good one; edit the good one).
3. A screen file that does not parse as JSON: edits on it are refused with a message, no throw, no state change. Task 2.
4. Moving a group moves its children (their JSON rects are relative); a child dragged outside its group, or any block dragged off the 480x320 screen, reverts with the loader's reason. Task 2.
5. Resizing past the opposite edge clamps to 4 px, never negative. Cancelling a drag (Escape, pointercancel) restores the drag-start state and adds no undo step. Tasks 3 and 2.

---

### Task 1: Bridge exports block rects and origins

**Files:**
- Modify: `web/designer/wasm/bridge_v2.cpp` (after `uv2_screen_engine`; `uv2_load` success path)
- Modify: `web/designer/v2/js/bridge.js` (`createV2` return object)
- Test: `web/designer/test/v2-blocks.test.mjs` (new)

**Interfaces:**
- Produces (wasm): `int uv2_block_count(int screen)` (0 when `!screenOk`); `const int32_t* uv2_blocks(int screen)` returning `n*8` int32 per block: `type, x, y, w, h, group, item, child` (`type` is the `BlockType` enum value; `x,y,w,h` the absolute `Block::r`; `group` the group's index within this screen or -1; `item`/`child` from `Draft::origin`, -1 if none). Null when `!screenOk`.
- Produces (JS): `v2.blocks(i): {type,x,y,w,h,group,item,child}[]` in `createV2`'s return.
- Behaviour: `uv2_load()` runs `v2theme::loadDraft` after a successful strict `load()` (into a second static `Theme`, discarded; only `g_draft.origin` is kept) so origins exist for accepted themes. Strict `load()` and the verdict are unchanged.

- [ ] **Step 1: Write failing tests in `v2-blocks.test.mjs`**, using `loadModule`, `loadFiles`, `walk` from `_v2wasm.mjs` and `createV2`: (a) built-in theme (folder used by `v2-builtin-copy.test.mjs`) loaded ok: for every screen, `blocks(i).length` equals the screen's top-level plus resolved-block count from its JSON (build the expectation by counting `blocks` array entries, expanding `include` via the set file and `group` children); every block has `item >= 0`. (b) `docs/v2/examples/blocks-demo`: same. (c) a group child has `group >= 0`, its `child >= 0`, and its rect lies inside the group's rect. (d) a refused theme (take `sim/v2_cases` case with a dropped block, as `v2-bridge.test.mjs`'s `buildCase` does) still returns blocks with origins for kept blocks.
- [ ] **Step 2: Run** `node --test web/designer/test/v2-blocks.test.mjs`. Expected: FAIL (`blocks` is not a function).
- [ ] **Step 3: Implement** the two exports and the post-success draft pass in `bridge_v2.cpp`; add `blocks(i)` to `bridge.js` reading the int32 array from `M.HEAP32`.
- [ ] **Step 4: Run** the new test, then `node --test web/designer/test/v2-*.test.mjs`. Expected: PASS, no regression in parity or render hashes.
- [ ] **Step 5: Commit** (`feat(designer2): bridge lists each block's rect and origin`).

### Task 2: The editing model (`editor.js`)

**Files:**
- Create: `web/designer/v2/js/editor.js`
- Test: `web/designer/test/v2-editor.test.mjs` (new)

**Interfaces:**
- Consumes: `createV2(M)` result `v2` (`load(files)`, `blocks(i)`, `render`), `themeFiles(...).files` shape `Map<path, {bytes, size}>`, `problemLine` from `bridge.js`, `makeZip(files)` from `../../js/zip.js` (`[{path, data}] -> Uint8Array`).
- Produces: `createEditor(files: Map, v2): Editor` where `Editor` has
  - `result` (latest `v2.load` result), `blocks(screen): {…bridge fields, locked: boolean, path: string}[]` (`path` = `screens/<id>.json`; `locked` when the block's top-level item has an `include` key, or origin is unknown),
  - `setRect(screen, k, [x,y,w,h]): Edit`, `move(screen, k, dir: -1|1): Edit`, `remove(screen, k): Edit`, `duplicate(screen, k): Edit`, where `Edit = {ok: boolean, reason: string}` (`reason` = the first new problem line, or the loader's `why`),
  - `beginDrag()`, `endDrag()`, `abortDrag()`,
  - `undo(): boolean`, `redo(): boolean`, `canUndo`, `canRedo`,
  - `toZip(): Uint8Array`.
- JSON rect of a group child is relative to its group; `setRect` takes absolute rects and converts with the group's `blocks()` rect. Z-order is the array order inside `blocks`; `move` swaps an item with its neighbour in the same array (an include is one item). A group's children are reordered inside the group's own `blocks`.
- An edit: parse the target file, change one value or one array position, write `JSON.stringify(obj, null, 2) + '\n'`, `size = bytes.length`, reload, compare. Revert rule: if the theme was accepted before, any problem after reverts; if it was already refused, a larger problem count (or `more` newly set) reverts. A reverted edit pushes no undo step.
- Undo stack entry `{path, before, after}` of file text; depth 100 (oldest dropped). `beginDrag()` remembers the file text; `setRect` calls inside a drag push nothing; `endDrag()` pushes one entry if the text changed; `abortDrag()` restores the text and reloads.
- Unparseable screen JSON: `Edit {ok:false, reason:'screens/x.json is not valid JSON'}`, nothing changes.

- [ ] **Step 1: Write failing tests** (loadModule, built-in theme files): `setRect` on a text block changes only that block's `rect` in the file, the reload draws, and `undo()` restores byte-equal text; `redo()` reapplies. Group: moving a group by (+8,+8) moves its child's absolute rect by the same delta with the child's JSON untouched; `setRect` of a child to outside its group returns `ok:false` and file text is unchanged. `setRect` to `[-10, 0, 100, 20]` reverts with the loader's reason. `move(…, -1)` on the first item is a no-op `ok:true` with no undo step. `remove` then `undo` restores the file; `duplicate` inserts a copy right after with rect offset by 8. Review Focus 1: a refused theme (case with one bad block): editing another block's rect succeeds; an edit that adds a second problem reverts. Focus 2: with a dropped block before a good block, `setRect` on the good block changes the right JSON item. Focus 3: a screen file with a syntax error returns `ok:false` without throwing. Drag: `beginDrag(); setRect×5; endDrag()` leaves exactly one undo step; `abortDrag()` leaves none and restores text. Load-then-save: for the built-in and `blocks-demo`, `toZip()` read back by `readZip` then compared file by file after `JSON.parse` equals the originals (deep equal, so keys survive); non-JSON entries are byte-equal.
- [ ] **Step 2: Run** `node --test web/designer/test/v2-editor.test.mjs`. Expected: FAIL (module missing).
- [ ] **Step 3: Implement `editor.js`** to the interface above. No DOM; no rect rule beyond the group-relative conversion.
- [ ] **Step 4: Run** the new test file and the whole `v2-*` set. Expected: PASS.
- [ ] **Step 5: Commit** (`feat(designer2): editor model with edits, undo and revert on new problems`).

### Task 3: Snap and guides (`snap.js`)

**Files:**
- Create: `web/designer/v2/js/snap.js`
- Test: `web/designer/test/v2-snap.test.mjs` (new)

**Interfaces:**
- Produces: `dragRect(start: Rect, mode: 'move'|'n'|'s'|'e'|'w'|'ne'|'nw'|'se'|'sw', dx: number, dy: number, others: Rect[], opts?: {grid?: 4, near?: 4}): {rect: Rect, guides: {x: number[], y: number[]}}` where `Rect = [x, y, w, h]` in logical (480x320) pixels and `guides` are the lines snapped to; `clientToLogical(clientX, clientY, box: {left, top, width, height}): [x, y]` (rounds to integers, scales by 480/width); `nudge(rect, dx, dy): Rect`.
- Rules: snap each moving edge to the nearest other-block edge or centre within `near`, else to the grid; resizing past the opposite edge clamps the size to 4; result rects are integers.

- [ ] **Step 1: Write failing tests**: move snaps x to a neighbour's right edge within 4 px and reports it in `guides.x`; with no neighbour near, x lands on a multiple of 4; `se` resize past the origin clamps `w` and `h` to 4; `clientToLogical(480, 160, {left:0,top:0,width:960,height:640})` is `[240, 80]`; `nudge([8,8,10,10], 1, 0)` is `[9,8,10,10]`.
- [ ] **Step 2: Run** `node --test web/designer/test/v2-snap.test.mjs`. Expected: FAIL.
- [ ] **Step 3: Implement `snap.js`** (pure, no DOM).
- [ ] **Step 4: Run** the file. Expected: PASS.
- [ ] **Step 5: Commit** (`feat(designer2): drag arithmetic for the canvas editor`).

### Task 4: The page (overlay, keyboard, buttons)

**Files:**
- Create: `web/designer/v2/js/canvas.js`
- Modify: `web/designer/v2/js/viewer.js` (build an editor in `show`, redraw after each edit), `web/designer/v2/index.html` (title and lede say "editor"; toolbar: Undo, Redo, Forward, Back, Duplicate, Delete, Download zip; a status line; an overlay container `#overlay` over `#view`), `web/designer/v2/v2.css` (overlay boxes, handles, guides, locked look)
- Test: `web/designer/test/v2-canvas.test.mjs` (new, DOM-free parts only)

**Interfaces:**
- Consumes: `createEditor`, `dragRect`, `clientToLogical`, `nudge`.
- Produces: `canvas.js` exports `overlayModel(blocks, selected): {i, rect, locked, selected, label}[]` (pure: what the overlay draws, one box per block, handles only on the selected unlocked box) and `attach(host: HTMLElement, canvas: HTMLCanvasElement, ed: Editor, hooks: {screen(): number, redraw(): void, status(text: string): void}): {select(k: number | null): void, destroy(): void}` (DOM wiring: pointerdown/move/up/cancel, Escape, arrow keys, Tab focus, Delete).
- Behaviour: boxes are absolutely positioned over the canvas, positions scaled by `canvas.getBoundingClientRect()`; pointerdown on the selected box starts a move, on a handle a resize; `beginDrag/endDrag` bracket it, `abortDrag` on Escape or `pointercancel`; guides drawn as 1 px lines while dragging; a reverted edit shows its `reason` in the status line (textContent); locked boxes show "from set: edit it in the set" and cannot be dragged; the screen list, meter and problem list refresh after each edit; Download saves `toZip()` as `<theme name>.zip` via a Blob link.

- [ ] **Step 1: Write failing tests** for `overlayModel`: handles only on the selected unlocked box; a locked block has `locked: true` and no handles; boxes come out in block order (z-order).
- [ ] **Step 2: Run** `node --test web/designer/test/v2-canvas.test.mjs`. Expected: FAIL.
- [ ] **Step 3: Implement `canvas.js` and the page changes.** Keep `viewer.js`'s untrusted-text rule and its `gen` guard against stale loads; a new theme load destroys the old overlay.
- [ ] **Step 4: Run** `npm test`. Expected: all pass (497 before this stage plus the new files). Then `tools/build-designer-wasm.sh && tools/assemble-designer.sh web/dist` and serve `python3 -m http.server -b 127.0.0.1 -d web/dist 8000`; open `/designer/v2/` and do the owner's check list by hand (select, drag, resize, reorder, undo, download).
- [ ] **Step 5: Commit** (`feat(designer2): canvas editing on the viewer page`).

### Task 5: Download and docs, then finish

**Files:**
- Modify: `web/designer/test/v2-editor.test.mjs` (zip checks), `docs/v2/designer.md` or the designer page the b1 docs commit used (find it with `git show 3c67c2d --stat`), `docs/superpowers/specs/2026-11-25-designer2-design.md` (status line: b2a built)
- Test: same file

- [ ] **Step 1: Write failing tests**: every path in `toZip()` output matches `tools/sdput.py`'s name rules (read its name check and mirror it, cite the line in the test); the zip read back by `readZip`, loaded by `v2.load`, gives the same verdict and the same hash for every screen (`fnv(fb(i, 0))`) as the edited in-page theme.
- [ ] **Step 2: Run, expect FAIL where not yet true; fix.**
- [ ] **Step 3: Docs:** a short "editing blocks on the canvas" section (what is editable, what is locked, how a refused edit behaves) and the spec status line.
- [ ] **Step 4: Verify:** `make -C sim -j$(nproc) test` (background, tail), `tools/build-designer-wasm.sh && npm test`, `make -C sim regress` (copy `private/baseline` into the worktree first), `git diff --stat main`. No hardware gate (no firmware change); say so.
- [ ] **Step 5: Commit** (`docs(designer2): canvas editing in the designer docs`), then one fresh review of the whole branch (Sonnet; risks: untrusted text in the DOM, revert rule, include/group mapping, undo bookkeeping). Merge only on the owner's word.

## Self-review

- Spec coverage: select/move/resize/guides/nudge (T3, T4); reorder, delete, duplicate (T2, T4); undo/redo (T2, T4); zip download (T2, T5); revert with the loader's reason (T2, T4); bridge exports and draft pass for accepted themes (T1); includes locked (T2 `locked`, T4); load-then-save keeps keys (T2); no hardware gate (T5).
- Plan calls beyond the spec (flag them): a refused theme is edited by the "problem count must not grow" rule (the spec's "problem the edit did not already have" shifts with block indexes after a drop, so counts are used instead); locking is decided from the item's `include` key in the JSON, because origins give `(item,-1)` for both group parents and include copies; the second static `Theme` in wasm for the origin pass (64 KB, wasm only).
