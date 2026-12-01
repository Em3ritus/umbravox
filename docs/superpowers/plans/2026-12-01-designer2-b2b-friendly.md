# Designer 2.0 (b2b+): a friendlier property panel

Owner, 2026-12-01, after trying (b2b) ("it all seems to work"): make the new settings more user friendly. Owner
accepted my proposed list and said to go ahead ("we can further tweak it afterwards"). Same branch designer2-b2b;
merges with (b2b) on the owner's word.

## Goal
Someone new can set any common property without knowing key names, colour role names, source/action/mode names or
JSON shapes. The device's loader stays the only judge: everything below shapes input or offers suggestions; any value
can still be typed, and the loader's reason still shows on the field.

## What changes (my calls; owner may tweak after)
1. **Plain-English names.** Each props.js entry gets `label` ("Text colour" for `ink`, "Tap action" for `on_tap`).
   The field shows the label, with the raw key small beside it (authors who read format.md still find it).
2. **Everyday first.** Each entry gets `group: 'main' | 'more'`. Main is the handful per type you reach for (text:
   text, ink, bg, scale, align, on_tap; value: source, template, ink, scale; button: label, on_tap, ink, bg, edge; ...).
   The rest sit under a collapsed "More settings" (a `<details>`), except keys already set on the block, which always
   show in main so nothing set is hidden.
3. **Colour fields** (kind colour): a row of swatches of the palette roles drawn in the currently selected preview
   palette, plus a native colour input for `#rrggbb`, plus the text box (for `mix:` and anything else). Clicking a
   swatch applies the role name. Needs role RGB from wasm: add `uv2_role_rgb(palette, role)` (RGB565 or 888) to
   `web/designer/wasm/bridge_v2.cpp` (designer-only bridge, not firmware) using `ui/palette.h`, and `roleColours(p)`
   in bridge.js; role order from `web/designer/js/palette.js` ROLES; node-test it matches palette.h for the default
   palette. `band` offered only where the doc allows it (list cells, detail screen) as a plain suggestion.
4. **Small forms instead of JSON** for: `underline` {y, ink, when, x, w}; `pressed` / `selected` / `disabled`
   {bg, ink, edge}; `tones` {good, warn, off, on, alert}; `frame` {art (select), slice l t r b}; `scrollbar`
   {x, w, track, thumb}; `inks` (per-type role list from props). Each subfield uses the same widgets (colour, int,
   select). A small "edit as JSON" toggle keeps the raw text box. `rows` and group `blocks` stay JSON (stage (c)).
5. **Suggestions** (an `<input list>` datalist, free typing still allowed): sources for `source` (from format.md's
   Sources section), actions for `on_tap`/`on_hold` (the Actions section, with `open:<screen>` expanded for every
   screen in the theme), modes for `when` (Engine screens and modes section). Lists live in props.js; node tests
   check each suggested source/action/mode is accepted by the wasm loader on at least one fitting screen, so the
   lists never offer something the device refuses.
6. **Numbers**: int fields become `<input type=number>` with min/max/step 1 (the loader still judges).

## Not doing
No new format keys, no firmware change, no rule written twice (suggestions are tested against the loader), no
removal of raw typing anywhere.

## Testing
TDD for pure parts: props labels/groups present for every entry (test), suggestion lists vs loader (test),
sub-form value build/parse (panel.js pure helpers, test), roleColours vs palette.h (test). DOM stays thin; owner
checks in the browser.
