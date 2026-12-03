# 2.0 alerts: alert modes and the alert block (stage 6 of the engine plan, layer 1)

Status: draft (2026-12-02). The owner said "dive in": every call below is the author's (Claude's), flagged for the owner
to correct. Parent: `2026-11-19-v2-theme-engine-design.md` (stage 6 "Alert screens", its Alerts constraint);
`2026-11-25-designer2-design.md` (deferred alerts until the designer was live); Engram `umbravox/decision/designer2-before-alerts`
(alert screens + a rite block first, data-driven rites second).

## Intent

Today a format-2 theme gives the screen up when an alert fires: on Scan, `v1ChromeFor(alertShown, ...)` swaps the
theme's blocks for v1's header, footer and alert card, and one of the six rites hard-coded in C plays. A user cannot
design what an alert looks like, which breaks 2.0's promise that nothing on the device is beyond the designer. This
feature lets a theme own its alerts: where the alert sits per level, which rite plays (or the theme's own animated
picture), and what the rest of Scan does while it shows. The firmware keeps the parts that keep a user safe: when an
alert shows, its words and their colours, and tap-to-dismiss.

## Goals

- A Scan screen can lay itself out differently while an alert shows, per level, with the blocks and `when` it already uses.
- An `alert` block places the alert (rite + words) anywhere at any size the words fit in, picks one of the six rites or
  plays one of the theme's pictures in its place.
- The built-in theme is converted: its alerts come from these blocks and are pixel-identical to today.
- The designer edits it like every other block and fires a test alert (LOW, MED, HIGH) in the preview and try-it.
- The loader refuses a Scan screen that could hide or cover an alert; the meter charges the alert block.

## Non-goals (layer 2, its own spec later)

- User-invented rites as data (strokes, washes, traces, timing). Layer 1's invention is the picture in place of the rite.
- Effects on other blocks during an alert (v1's flash / pulse / shake). They fit as a later block key.
- Alerts on screens other than Scan (today an alert shows on Scan only; the test alert moves to Scan; unchanged).
- Sound (stays firmware, per Aspect setting). v1 packs and the CYD: unchanged.

## Anti-goals

- A theme that hides an alert, covers its words or makes them unreadable.
- A second rule set in the designer (every verdict is the loader's, in wasm).
- The built-in theme drawing an alert one pixel differently from today, or more slowly.

## Approaches considered

1. **Alert modes on Scan + an `alert` block (chosen).** Four new modes on the scan engine: `scan.alert` (any alert
   shown), `scan.alert.low`, `scan.alert.med`, `scan.alert.high`. A theme shows and hides blocks with `when` as it
   does for `omens.detail`; the rest of Scan stays live (LOW/MED cards over the radar, as today). Reuses the runner's
   mode mask, the mode-flip repaint, the designer's `when` editing. Cost: four mode bits (48 of 64 used today).
2. Separate alert screens per level, named in the manifest. Cleaner on paper, but LOW/MED alerts leave Scan live
   around the card, so each alert screen would duplicate Scan's blocks (sets help only partly), and a second
   runner path (which screen is "current" while an alert shows, history, back) is new device logic.
3. Overlay keys on the manifest (`alert_low: {rect, rite}`), v1's `alert.card.*` shape. Smallest, but the theme cannot
   change anything else on Scan while an alert shows, so a user cannot design the alert state, only the card.

## Design

### Modes
`scan.alert`, `scan.alert.low`, `scan.alert.med`, `scan.alert.high` belong to the `scan` engine. On while the alert
takeover would show today (`alertShown(s)`: active, a threat, not dismissed by the gate) and its confidence matches.
Off for v1-chrome fallback (below). Mode flips repaint only the blocks that turn on or off (existing behaviour).

### The `alert` block
```json
{"type": "alert", "rect": [96, 44, 288, 228], "rite": "ward", "when": "scan.alert"}
{"type": "alert", "rect": [0, 0, 480, 320], "clip": "omen.art", "when": "scan.alert.high"}
```
- Draws `ui::drawAlertIn(rect)` as today: fill, rite, then the firmware's words (eye rune, the threat name resolving,
  why, name, confidence). Words and the edge colour are the firmware's (`safeEdge` keeps 3:1); the block takes no
  colour keys, so the v2 contrast check the parent spec asked for has nothing theme-controlled to check. **Call:** no
  colour keys in layer 1 (keeps the readability rule in one place).
- `rite` (optional): `ward`, `summon`, `supernova`, `vortex`, `comet`, `lockon`. Omitted: today's choice (by the Aspect
  theme and its alert style), which is what the built-in theme uses, so the ALERT setting keeps working.
- `clip` (optional, not with `rite`): a picture listed in `art`, played in place of the rite under the words, never
  scaled, centred; it must fit inside the rect (else refused). Shares the picture budget like any picture block.
- Minimum size: what the words need, computed from the firmware's own strings (the longest threat name at scale 2,
  the longest `why`, the confidence line, the words' bottom at y+66): one constant derived in code, not a number in
  two places. Refused smaller: `alert: rect too small for the alert words (min WxH)`.
- Must have a `when` that is one of the four alert modes (an alert block with no alert has nothing to draw).
- Animated: repainted every frame while its mode is on (the rite has an age), like the radar.
- Taps: a tap on a shown alert block dismisses (`dismiss_alert`); at HIGH a tap anywhere dismisses (firmware rule,
  unchanged). Other blocks stay tappable at LOW/MED, as today.

### Loader rules (all in `ui/v2/loader.cpp`, so the designer gets them through wasm)
1. A scan screen with any alert block must show one for every level: for each of LOW, MED, HIGH, at least one alert
   block whose `when` (and its groups' `when`s) is on at that level. Else: `scan: no alert block shows at HIGH`.
2. Nothing covers it: no block after an alert block in draw order whose rect overlaps it may be visible at the same
   time (same-level check over the four modes). Else: `<block>: covers the alert block`.
3. A scan screen with **no** alert block keeps today's behaviour (v1 takeover) so existing hand-written themes still
   load. **Call:** fallback rather than refuse; the designer shows a note "alerts use the built-in look" on such a screen.
4. An alert block outside a scan-engine screen is refused (`alert needs the scan screen`).

### Device
`engine_adapter.cpp`: `v1` is true on an alert only when the current Scan screen has no alert block. Otherwise the
runner gets the four mode bits from `alertShown(s)` and `s.alertConf`; the hit map makes shown alert blocks
`AlertDismiss` targets, and at HIGH keeps the whole-screen target. Test alert (`alert.test`) unchanged.

### Built-in theme
Scan gets: its radar/centre blocks `when: "!scan.alert"` inside a group `when: "!scan.alert.high"`; an alert block at the
hero rect (`when: "scan.alert"`; the v1 alert card's whole area, so the pixels match v1: ruling R5; not the radar rect) inside that group; a full-screen alert block
`when: "scan.alert.high"`. The v1 HIGH takeover is checked against this in `sim/test_v2_pixels.cpp` (existing alert test
at line ~798 flips from "v1 chrome" to "blocks", same pixels). Any difference is listed for the owner, not absorbed.

### Meter
The alert block is charged per pixel at the alert-frame weight (an alert pixel costs 2 to 2.5x a scan pixel,
`docs/design-notes.md` "meter"), per frame while shown; the designer's meter column gains an "alert" figure per Scan
screen (the worst level). **Call:** an estimate from the existing v1 ratio, labelled `~`, not refitted; a board
measurement is a follow-up if the gate shows a miss.

### Designer
- Block palette and property panel: `alert` with rect, rite (select), clip (picture select), when (the four modes).
- Preview and try-it: a "fire alert" control (LOW / MED / HIGH / off) sets the sample state so the modes switch;
  the rite animates in try-it.
- The note from rule 3 on a Scan screen with no alert block.

## Verification
- Host: loader tests for rules 1-4 and the size floor (RED first); pixel test: built-in alert identical at LOW, MED,
  HIGH, several ages; runner test: mode bits from alert state; hit-map test: dismiss targets.
- Designer: `npm test` (block edits round-trip, fire-alert control).
- Board: hwcheck/bootprobe on `ws-c5-35-v2` and `ws-c5-35-engine`; the test alert from Omens shows on the built-in
  theme and on `docs/v2/examples/blocks-demo` with an alert block added; median scan draw not up.

## Left to the builder
Exact minimum-size constant (from the code), block key ordering in the panel, the error wording beyond the samples
above, the example theme's alert layout.
