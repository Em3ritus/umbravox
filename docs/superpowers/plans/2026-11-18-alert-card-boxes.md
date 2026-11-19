# Alert Card Boxes Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An alert card may carry a text box and a picture box (both optional, relative to the card) so the alert's
words and its picture can be placed apart, on the device and in the theme designer.

**Architecture:** `uieng::AlertCard` gains two relative rects parsed from `layout.json` (`text`, `pic`). The card
drawing in `ui/scan_alert.h` resolves them to absolute areas through two helpers and uses them for the picture/rite
and the text; with no boxes every path is unchanged. The designer model, refit, checks and editor learn the same two
rects; the wasm preview shows the device drawing as is.

**Tech Stack:** C++17 header UI (`ui/`), host tests in `sim/` (make), ESP32-C5 PlatformIO builds, designer ES modules
+ node:test (`npm test`, emscripten wasm).

**Spec:** `docs/superpowers/specs/2026-11-18-alert-card-boxes-design.md` (read its "Settled after the builder check").

## Global Constraints
- A card without `text`/`pic` draws pixel-identically to today: `make -C sim regress` prints "UMBRAVOX unchanged".
- `ws-c5-35-engine` `.dram0.bss` stays exactly 94720 (no new statics; boxes live in the PSRAM pack layout).
- Boxes are `[x, y, w, h]` relative to the card's top-left, w > 0, h > 0, wholly inside the card, per board.
- Text box inner margin 4 px each side. Rite in a picture box: centre of the box, R = min(w, h) / 2 - 2, every level.
- Minimum text box: `CARD_TEXT_MIN_W = 60`; `CARD_TEXT_MIN_H` = 8 + 3 * lineH(1) + 2 * 5 + 8 (name, gap 8, three
  detail lines at step lineH(1) + 5, margins) computed from `scanr::lineH(1)` and stated as a number in the error.
- Commits: author Em3ritus, one trailer only: `Co-Authored-By: Claude <noreply@anthropic.com>`.
- Work in `git worktree add .worktrees/card-boxes -b card-boxes`; new sim binaries go in `.gitignore` (`/sim/test_*`).

## Review Focus
1. A card resized (in the designer) smaller than one of its boxes: the designer clamps the box inside; a hand-written
   layout with such a box is refused by the device with "... text box is outside the card". Tests: Task 5, Task 1.
2. A 20-character alert name in a minimum-width text box: the name drops to scale 1 and anything still too wide is
   clipped at the box edge, never drawn outside it. Test: Task 3 `text_never_leaves_box`.
3. An opened pack's card picture (not refitted) larger than its picture box: the rite plays in the box (as today for
   a picture larger than the card) and the designer warns. Tests: Task 2 `pic_too_big_plays_rite`, Task 6.
4. Drafting a CYD card with boxes to the Waveshare and back: boxes scale with the card, stay inside it, and the text
   box is never below the target board's minimum. Test: Task 5 `draftOther boxes`.
5. A pack using the new keys on older firmware is refused (unknown key): documented, not code. Task 8 docs.

---

### Task 1: Device format: parse and check the two boxes

**Files:**
- Modify: `ui/layout_engine.h:156` (`struct AlertCard`), add `CARD_TEXT_MIN_W`, `cardTextMinH()` next to it
- Modify: `ui/themelayout.cpp` `cardValue()` (~line 338) and the card checks in `build()` (~line 706)
- Test: `sim/test_themelayout.cpp`

**Interfaces:**
- Produces: `struct AlertCard { Rect r; int8_t font = -1; uint8_t scale = 0; int8_t clip = -1; Rect text{}, pic{}; };`
  (`text`/`pic` relative to `r`, w == 0 means absent); `constexpr int CARD_TEXT_MIN_W = 60;`
  `int cardTextMinH();` (in `ui/scan_alert.h` or wherever `scanr::lineH` is visible to `build()`; builder picks the
  header that both see without a new include cycle).

- [ ] **Step 1: Write the failing tests** in `sim/test_themelayout.cpp`:
  - `card_boxes_parse`: `{"format":1,"waveshare":{"alert.card.med":{"rect":[100,60,300,200],"text":[10,10,140,80],"pic":[160,10,130,180]}}}` builds; `look[0].card[1].text == {10,10,140,80}`, `.pic == {160,10,130,180}`.
  - `card_box_outside`: `"text":[200,10,140,80]` on that card is refused; why contains `alert.card.med text box is outside the card`. Same for `pic` (`picture box`).
  - `card_box_bad`: `"text":[1,2,3]` refused (`expected four numbers`), `"pic":[0,0,0,10]` refused (`width and height must be positive`).
  - `card_text_too_small`: `"text":[0,0,59,80]` refused; why contains `text box is too small (at least 60x` .
  - `card_no_boxes_unchanged`: an existing card JSON without boxes yields `text.w == 0 && pic.w == 0`.
- [ ] **Step 2:** `make -C sim test_themelayout && ./sim/test_themelayout` — the new cases FAIL.
- [ ] **Step 3: Implement.** Add keys `"text"`, `"pic"` to `cardValue()`'s `K[]` (parse with the existing
  `rectValue`/four-int path; store relative). In `build()`'s card loop, for each present box: inside
  `[0, 0, r.w, r.h]` else `say("%s text box is outside the card")` / `"%s picture box is outside the card"`; text box
  `w >= CARD_TEXT_MIN_W && h >= cardTextMinH()` else `"%s text box is too small (at least 60x%d)"`.
- [ ] **Step 4:** `make -C sim test_themelayout && ./sim/test_themelayout` — all PASS.
- [ ] **Step 5: Commit** `feat(layout): alert cards take an optional text box and picture box`.

### Task 2: Device drawing: the picture and the rite use the picture box

**Files:**
- Modify: `ui/scan_alert.h` (`alertGeom`, `alertClip`, `alertClipRect`, `drawAlertTakeover`)
- Create: `sim/test_alert_boxes.cpp`; Modify: `sim/Makefile` (target like `test_alert_takeover`, add to `TESTS`),
  `.gitignore` (`/sim/test_alert_boxes`)

**Interfaces:**
- Consumes: `AlertCard::pic` (Task 1).
- Produces (all in `scanr`):
  `inline uieng::Rect alertPicArea(int W, uint8_t conf, const uieng::Rect& card);` — the absolute picture box, or
  `card` when the card has none.
  `inline AlertGeom alertGeom(const uieng::Rect& area, bool hi, bool boxed = false);` — `boxed`: centre of `area`,
  R = min(w, h) / 2 - 2 (spec); not boxed: today's numbers.
  `alertClip(W, conf, area)` and `alertClipRect(art, area, hi, boxed)` take the picture area (box or card).

- [ ] **Step 1: Write failing tests** in `sim/test_alert_boxes.cpp` (copy the fixture pattern of
  `sim/test_alert_takeover.cpp`: `clearLook()`, `gLook[0].card[...]`, `useLook(true)`, `full()`, `onlyInside()`):
  - `pic_centred_in_box`: card `{40,40,400,240}`, pic box `{220,20,160,160}`, a 100x100 card picture: its drawn
    rect is `{40+220+30, 40+20+30, 100, 100}` (check via `alertClipRect(..., boxed=true)` and pixels: no picture
    pixel outside the box).
  - `rite_in_box`: same card, no picture: every rite pixel (diff against a VOID card) lies inside the pic box,
    for LOW and HIGH, ward and one other rite from `kRites`.
  - `pic_too_big_plays_rite`: a 200x200 picture in a 160x160 box: `alertClip()` returns null (rite plays).
  - `no_box_unchanged`: a card without boxes renders byte-identical frames before/after (compare to
    `alertGeom(area, hi)` numbers and a stored checksum taken on main before the change).
- [ ] **Step 2:** `make -C sim test_alert_boxes && ./sim/test_alert_boxes` — FAIL.
- [ ] **Step 3: Implement** `alertPicArea`, the `boxed` geometry, and pass the picture area through
  `drawAlertTakeover` (rite centre/radius and picture placement); the flash, strobe, border and HIGH brackets keep
  using the whole card `r`.
- [ ] **Step 4:** run it — PASS; `make -C sim test_alert_takeover && ./sim/test_alert_takeover` — PASS.
- [ ] **Step 5: Commit** `feat(alerts): a card's picture and rite play in its picture box`.

### Task 3: Device drawing: the text lays out in the text box

**Files:**
- Modify: `ui/scan_alert.h` `alertText()` (~line 118), `drawAlertTakeover`
- Test: `sim/test_alert_boxes.cpp`

**Interfaces:**
- Produces: `inline uieng::Rect alertTextArea(int W, uint8_t conf, const uieng::Rect& card);` (absolute text box,
  or `{0,0,0,0}` when none); `alertText(Rc& r, const AlertScene& a, uint16_t edge, int age, const Beat& b,
  const uieng::Rect& box)` — `box.w == 0` keeps today's layout exactly.

- [ ] **Step 1: Write failing tests:**
  - `text_in_box`: card `{40,40,400,240}`, text box `{10,10,180,90}`, settled LOW and HIGH alerts: every pixel that
    differs from the same frame with an empty label/why/name lies inside the absolute text box.
  - `text_never_leaves_box`: label `"ABCDEFGHIJKLMNOPQRST"` (20 chars) in a 60 x `cardTextMinH()` box: no text pixel
    outside the box.
  - `eye_dropped_when_no_room`: a box exactly `cardTextMinH()` tall draws no eye rune above the name (no pixel above
    the name's top inside the box other than background), a box 30 px taller draws it.
  - `details_stack_on_high`: HIGH with a text box: the `why` line's y is below the name (not at the card bottom).
- [ ] **Step 2:** run — FAIL.
- [ ] **Step 3: Implement:** with a box, the layout origin is the box inset by 4 px; name at the top (eye above it
  only if `box` has `eye height + 2` px of room), `fitScale` to the inset width with today's caps and the card
  `scale` cap; details stacked under the name at today's step on every level; draw nothing whose line would cross the
  box bottom; clip glyphs to the box (draw through a strip clipped to the box, the same way the card clips to `r`).
- [ ] **Step 4:** run `test_alert_boxes` and `test_alert_takeover` — PASS.
- [ ] **Step 5: Commit** `feat(alerts): a card's name and details lay out in its text box`.

### Task 4: Device redraw regions, full sim, firmware builds

**Files:**
- Modify: `ui/scan_alert.h` `alertRegions()`; callers `ui/scan_present.h:469,533` (signature unchanged if the
  function reads the card itself via `alertCard(W, a.conf)`; keep `W` required for boxes)
- Test: `sim/test_alert_boxes.cpp`, `sim/test_scan_present.cpp` (existing)

- [ ] **Step 1: Failing test** `regions_follow_pic_box`: with a pic box, `alertRegions(card, a, theme, rg, 8, W)`
  returns the picture box (or the picture's rect inside it) as region 0, and the four border bands unchanged; with a
  text box overlapping the pic box, one more region equal to the text box.
- [ ] **Step 2:** run — FAIL. **Step 3:** implement (region 0 from `alertPicArea`; add the text box when the two
  overlap). **Step 4:** run — PASS.
- [ ] **Step 5:** `make -C sim test` (background, >10 min in a worktree) exit 0;
  `make -C sim regress MANIFEST=<main>/private/baseline/MANIFEST.md5` → "UMBRAVOX unchanged (landscape and portrait)".
- [ ] **Step 6:** `~/.platformio/penv/bin/pio run -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator -e ws-c5-35-engine`
  all SUCCESS; `riscv32-esp-elf-size -A` on the ws-c5-35-engine ELF: `.dram0.bss` 94720.
- [ ] **Step 7: Commit** `feat(alerts): repaint regions follow the card's boxes`.

### Task 5: Designer model: boxes in the layout, JSON, drafting, refit

**Files:**
- Modify: `web/designer/js/layout.js` (`setCard`, `toJson`, `fromJson`, `draftOther`), `web/designer/js/layoutmedia.js`
  (`cardFor` refit)
- Test: `web/designer/test/layout.test.mjs`, `web/designer/test/layoutmedia.test.mjs`

**Interfaces:**
- Produces: card object `{ rect, font?, scale?, pic?, text?: {x,y,w,h}, picBox?: {x,y,w,h} }` (relative rects;
  `pic` stays the picture key, so the box is `picBox`); `setCard` patch accepts `text` / `picBox` (null removes);
  `export function clampBoxes(card) -> card` (boxes clamped inside `card.rect` size, text box kept at least the
  board minimum); `export const CARD_TEXT_MIN = { waveshare: {w:60,h:N}, cyd: {w:60,h:N} }` with N from Task 1.

- [ ] **Step 1: Failing tests:**
  - round trip: `toJson` writes `"text":[..]`, `"pic":[..]`; `fromJson` reads them back equal.
  - `fromJson` malformed box: `"text":[1,2]` → dropped message `waveshare: "alert.card.med" text box needs [x, y, w, h]`, card kept without it.
  - `setCard` with a smaller rect clamps existing boxes inside (Review Focus 1).
  - `draftOther boxes`: Waveshare card `{100,60,300,200}` with text `{10,10,140,80}` and picBox `{160,10,130,180}`
    drafts to the CYD with both boxes inside the drafted card, scaled by the same factors (±1 px), text box ≥ the
    CYD minimum; and back again (Review Focus 4).
  - refit: with a `picBox`, `R.pic(..., { cardFor })` is called with the box size (layoutmedia test: an 800x600
    picture for a 160x120 box comes out ≤ 160x120 and under `ANIM_AREA_MAX`).
- [ ] **Step 2:** `node --test web/designer/test/layout.test.mjs web/designer/test/layoutmedia.test.mjs` — FAIL.
- [ ] **Step 3:** implement (in `toJson` pass `{ cardFor: c.picBox || c.rect }`).
- [ ] **Step 4:** run — PASS. **Step 5: Commit** `feat(designer): alert cards carry a text box and a picture box`.

### Task 6: Designer checks: overlap and font fit

**Files:** Modify `web/designer/js/checks.js` (`cardChecks`); Test `web/designer/test/checks.test.mjs`

- [ ] **Step 1: Failing tests:** boxes overlapping → warn `med alert card on the Waveshare board: the text is drawn over the picture`;
  a card font whose 20-char name at scale 1 is wider than the text box inset width → warn `... the alert name may not fit its text box`;
  an opened (`file:`) picture larger than its `picBox` → warn `... card picture does not fit its picture box; the device plays the rite instead` (Review Focus 3).
- [ ] **Step 2–4:** run `node --test web/designer/test/checks.test.mjs` FAIL, implement, PASS.
- [ ] **Step 5: Commit** `feat(designer): warn when a card's boxes overlap or its text cannot fit`.

### Task 7: Designer editor and card panel

**Files:**
- Modify: `web/designer/js/layout-edit.js` (`pickPiece`), `web/designer/js/app.js` (selection, drag/resize, overlay
  drawing, `syncCard`, `cardSel`), `web/designer/index.html` (`#layout-card`: buttons `lc-add-text`, `lc-add-pic`,
  `lc-auto`)
- Test: `web/designer/test/layout-edit.test.mjs`, `web/designer/test/layout-wiring.test.mjs`, `web/designer/test/wasm-parity.test.mjs`

**Interfaces:**
- Selection names: `alert.card.<lv>.text`, `alert.card.<lv>.pic` (rects passed to `pickPiece` absolute).

- [ ] **Step 1: Failing tests:**
  - `pickPiece` with `alert.card.med`, `alert.card.med.text`, `alert.card.med.pic` overlapping: a point in the text
    box returns `.text`, in the pic box (outside text) `.pic`, elsewhere in the card the card.
  - wiring: `index.html` has `lc-add-text`, `lc-add-pic`, `lc-auto`; `app.js` handles `.text`/`.pic` selection names.
  - wasm parity: a layout with both boxes passes the device's `checkLayout`; one with a box outside the card is refused with the Task 1 message.
- [ ] **Step 2:** run those three files — FAIL.
- [ ] **Step 3: Implement:** boxes draw as outlined sub-pieces labelled "text"/"picture" when their card is
  selected or a box is; drag/resize clamp inside the card; x/y/w/h fields show the selected box relative to the card;
  "Add text box" default `{6, 6, w-12, round((h-12)/3)}` grown to the minimum, "Add picture box" default
  `{6, 6 + textH + 6, w-12, h - textH - 18}` (or the bottom two thirds when no text box), "Automatic placement"
  removes both; on a built-in card the add buttons first make it a theme card at the built-in rect. When the
  refit had to shrink the picture below its box (`ANIM_AREA_MAX`), the card panel note says so (not an error).
- [ ] **Step 4:** `npm test` — all PASS (expect 458 + the new tests).
- [ ] **Step 5: Commit** `feat(designer): place an alert card's text and picture boxes on the canvas`.

### Task 8: Docs, hardware gate, owner check

**Files:** Modify `docs/theme-packs.md` (card keys `text`, `pic`: relative `[x, y, w, h]`, inside the card, text
minimum 60xN, older firmware refuses packs that use them), `docs/design-notes.md` (one paragraph).

- [ ] **Step 1:** docs as above; `git grep -nE "/home/[a-z]+"` empty.
- [ ] **Step 2:** flash the CYD (`pio run -e nm-cyd-c5 -t upload --upload-port /dev/ttyUSB0`) and run
  `~/.platformio/penv/bin/python tools/bootprobe.py`: 12/12 clean, heap ≥ 55 KB, scan draw median ≤ 14 ms.
- [ ] **Step 3:** flash the Waveshare with esptool `--no-stub` (offsets in `docs/lessons.md` #15, port
  `/dev/ttyACM0`), `tools/bootprobe.py --port /dev/ttyACM0`: 12/12 clean, heap ≥ 55 KB.
- [ ] **Step 4:** one Opus final review of the branch (risks: Review Focus 1–5, unchanged no-box rendering, bss).
- [ ] **Step 5:** owner checks in a browser (`tools/build-designer-wasm.sh && tools/assemble-designer.sh web/dist`,
  `python3 -m http.server -d web/dist`, `/designer/`): add a picture, add both boxes, play LOW/MED/HIGH. Merge only
  when the owner says so.
