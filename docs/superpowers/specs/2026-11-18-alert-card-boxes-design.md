# Alert card boxes: place the text and the picture inside an alert card (design)

Owner request, 2026-11-18. Full design (a project: format, device, designer). Not started; queued after the current
theme-builder work, before or alongside GPS (owner's order).

## Why
A theme can give an alert card (LOW, MED, HIGH, per board) a picture. The designer fits that picture to the whole
card and the device centres it there, while the alert's name and detail lines are drawn at fixed spots
(`ui/scan_alert.h` `alertText()`: name at 13% (HIGH) / 17% (LOW/MED) of the card height, details under it, or along
the bottom on HIGH). So the words land on top of the picture and both become hard to read. The owner wants to
arrange them: put the text where it reads and the picture where it shows.

## Goals
- Each alert card may have two optional boxes, both inside the card:
  - a **text box**: the alert's name and detail lines are laid out inside it;
  - a **picture box**: the card's picture is fitted into it and centred in it; with no picture, the built-in rite
    plays in it.
- Both boxes can be placed anywhere in the card and resized (owner: "can I move it and adjust its size?" yes).
- A card without boxes draws exactly as today: every existing theme is unchanged.
- The designer edits the boxes like pieces: on the Alert LOW/MED/HIGH tabs, click a box, drag it, pull a corner.
- The boxes move with the card (stored relative to the card's top-left).

## Non-goals
- No backing strip/panel behind the text (could come later on top of this).
- No per-line placement (name and details stay one block), no text alignment options (centred, as today).
- No change to the full-screen HIGH border/brackets, the strobe, the tone, or which alerts show.
- No picture scaling on the device: pictures stay unscaled art, sized by the designer at pack time.

## Anti-goals (a failure even if it works)
- An existing pack or the built-in theme renders differently (pixel-identical required: `make -C sim regress`).
- A frame-time regression on the boards (C5 has no FPU; scan draw ~12 ms median; the alert row budget 400 ms).
- Internal RAM growth: the boxes live in the pack layout, which is in PSRAM (`device/themeload.cpp:373`,
  `heap_caps_calloc(..., MALLOC_CAP_SPIRAM)`); `ws-c5-35-engine .dram0.bss` is at its 94720 cap and must not grow.

## Constraints and facts
- `struct AlertCard { Rect r; int8_t font; uint8_t scale; int8_t clip; }` (`ui/layout_engine.h:156`), held in
  `BoardLook::card[3]` inside the PSRAM pack layout.
- Parser: `ui/themelayout.cpp` `cardValue()` (keys `rect`, `font`, `scale`, `clip`, via `objectKeys`); unknown keys
  are refused today, so an old firmware refuses a pack that uses the new keys (acceptable: packs and firmware ship
  together; note it in `docs/theme-packs.md`).
- Validation: `ui/themelayout.cpp` ~line 706 (card on screen, at least 240x120 Waveshare / 160x96 CYD).
- Drawing: `drawAlertTakeover()`, `alertText()`, `alertGeom()` (rite centre/radius), `alertClip()`/`alertClipRect()`
  (picture rect), `alertRegions()` (what repaints once settled: rite/picture square + border bands) in
  `ui/scan_alert.h`.
- The designer preview runs the device's own drawing in wasm, so device changes show in the designer as is.
- Designer: model `web/designer/js/layout.js` (`setCard`, `cardOf`, `toJson`/`fromJson` `alert.card.<lv>`,
  `draftOther`), picture refit `web/designer/js/layoutmedia.js` (`cardFor`), picking `web/designer/js/layout-edit.js`
  (`pickPiece`: cards hit first), checks `web/designer/js/checks.js` (`cardChecks`), card panel in `app.js`
  (`syncCard`, ids `lc-*`) and `index.html` (`#layout-card`).
- The animation area cap per board (`ANIM_AREA_MAX`): a picture past it does not move on the device (today: the
  designer shrinks a card picture to fit under it).

## Approaches considered
1. **Text box and picture box (chosen by the owner).** Two optional rects inside the card. Most control; the only
   option where the owner never fights the picture. Costs a second box in the format, parser, drawing and editor.
2. Text box only, picture fills the rest of the card automatically. One thing to drag, but the picture's place is
   computed and may not be where the owner wants it.
3. Text box only, picture unchanged. Cheapest, but the designer fits the picture to the whole card, so the text box
   would still sit on the picture unless the owner uploads a smaller image. Rejected: does not fix the problem.

## Design
### Format (layout.json)
```json
"alert.card.med": { "rect": [x, y, w, h], "font": "f0", "scale": 2, "clip": "a3",
                    "text": [x, y, w, h], "pic": [x, y, w, h] }
```
- `text` and `pic` are optional, each `[x, y, w, h]` relative to the card's top-left, positive size, wholly inside
  the card. Either may be given alone.
- The device refuses the layout (as for any bad piece) when a box is not four integers, has a non-positive size, or
  leaves the card. Minimum text box: wide and tall enough for the name at scale 1 plus the three detail lines
  (builder: derive from `scanr::lineH(1)` and the step used in `alertText()`; roughly 60x40 px). Refused with
  `alert.card.med text box is too small (at least WxH)`.
- Overlap of the two boxes is allowed (device draws picture first, then text), the designer warns.

### Device
- `AlertCard` gains `Rect text, pic` (w == 0 means absent), relative to the card. Parse in `cardValue()` (keys
  `text`, `pic`), validate next to the existing card checks.
- Drawing (`drawAlertTakeover`):
  - picture: with a `pic` box, the picture's rect is centred in that box (clamped inside the card) instead of on
    `alertGeom()`; `alertClip()` accepts a picture no larger than the box (else the rite plays, as today for one
    larger than the card).
  - rite (no picture): with a `pic` box, `alertGeom()` takes its centre and radius from the box (centre of the box,
    R = min(w, h) / 2 - 2 on every level; see "Settled" below).
  - text: with a `text` box, `alertText()` lays out inside the box: the name at the top of the box, sized by
    `fitScale` to the box width (capped as today; a card `scale` still caps it), the detail lines stacked under it
    at the same step (on HIGH too: no top/bottom split inside a box). The eye rune above the name is drawn only if
    the box has room above the name for it; otherwise it is dropped. Lines that would fall below the box are not
    drawn (never drawn outside the box).
  - The border bands, strobe, HIGH frame and brackets are unchanged (they belong to the card).
- `alertRegions()`: the rite/picture region comes from the `pic` box when set. The text region needs no new
  region (it is static once settled; it is drawn through the strip like today) unless the builder finds the
  settled-text assumption broken for a text box overlapping the picture box: then add the text box as a region
  when the two overlap.

### Designer
- Model: a card gains optional `text` and `pic` rects (relative to the card). `setCard` patch accepts them;
  `toJson`/`fromJson` read and write `text`/`pic`; a malformed box is reported like a malformed card.
- Picture refit (`layoutmedia.js` `cardFor`): with a `pic` box, the picture is fitted to the box size instead of
  the card, then shrunk under `ANIM_AREA_MAX` as today. When it had to be shrunk below the box, the card panel
  says so (a note, not an error).
- Editing: on an Alert tab with that card selected, its boxes draw as outlined sub-pieces, labelled "text" and
  "picture". Picking order inside the card: text box, then picture box, then the card. Drag moves a box (kept
  inside the card), corners resize it; arrow keys nudge like pieces. Moving or resizing the card moves the boxes
  with it; a card resized smaller than a box clamps the box inside it.
- Card panel (`#layout-card`): buttons "Add text box" / "Add picture box" (a default box: text in the top third,
  picture in the bottom two thirds, inside a 6 px margin), and "Automatic placement" (removes both). The selected
  box's x, y, w, h show in the existing x/y/w/h fields (relative to the card).
- Checks (`cardChecks`): warn when the two boxes overlap ("the text is drawn over the picture"); the device's
  refusals (outside the card, text box too small) surface through the device check as today.
- Drafting (`draftOther`): boxes scale with the card by the same factors, rounded, kept inside the drafted card,
  the text box grown to the target board's minimum; a whole-screen card keeps boxes proportional.

### Docs
- `docs/theme-packs.md`: the two keys, their coordinates, the minimum text box, "older firmware refuses them".
- `docs/design-notes.md`: one paragraph on the boxes.

## Testing
- Sim (`sim/test_alert_takeover.cpp` or a new `sim/test_alert_boxes.cpp`, added to `.gitignore`): parse accept/
  refuse cases; with a text box no text pixel outside it; with a pic box the picture rect is centred in it; the rite
  centre follows the pic box; a card without boxes is pixel-identical to today (and `make -C sim regress` unchanged).
- Designer node tests: toJson/fromJson round trip, malformed box message, refit to the box, overlap warning,
  draftOther scaling, picking order, wasm parity (a layout with boxes passes the device's `checkLayout`).
- Hardware: 4 pio envs build; `tools/bootprobe.py` on both boards (CYD `/dev/ttyUSB0`; Waveshare via
  `esptool --no-stub`, then `--port /dev/ttyACM0`); `.dram0.bss` unchanged on ws-c5-35-engine.
- Owner check in a browser: add a picture, place the two boxes, play the alert.

## Settled after the builder check (Claude's calls; the owner can overrule)
- **Boxes need a theme card.** `cardValue()` already refuses a card without `rect`, so `text`/`pic` always sit in
  a known rect and `build()` can check "inside the card". The built-in card (no JSON entry) has no boxes. In the
  designer, "Add text box"/"Add picture box" on a built-in card first makes it a theme card at the built-in rect.
- **Fonts and the text box.** The box is the limit, with a 4 px inner margin on each side (replacing the 16/24/40 px
  margins `alertText()` uses on the whole card). The device's minimum text box is computed for the built-in 5x7
  font. A card font is only known at draw time: lines that do not fit are not drawn (never outside the box), and
  the designer, which has the font's metrics, warns when the name or a detail line does not fit the box with the
  chosen font and scale.
- **The rite in a picture box** is centred in the box with R = min(w, h) / 2 - 2 on every level: the box is the
  rite's square. HIGH's 53% offset and 24% radius exist to leave room for text across the whole card, which a box
  does not need. The flash, strobe, border bands and HIGH brackets stay on the card.
- **Per board, in that board's pixels.** Each board's card is checked on its own. Drafting can always fit the text
  box minimum (about 60x40) inside the smallest card (160x96 CYD); a box is clamped inside the drafted card after
  growing.
- **Signatures.** `alertClip`, `alertClipRect`, `alertGeom` and `alertRegions` take the card (or its boxes) so the
  `pic` box flows through; every caller passes it (the builder lists the callers in the plan).

## Left to the builder
- Exact minimum text box numbers per board (derived from the font metrics, stated in the error text).
- Default box positions when added (proposal above).
- Whether HIGH keeps its eye rune size in a small box (drop rule above is the floor).
- Exact error wording.
- Whether the text needs a repaint region when it overlaps the picture box (see Device).
