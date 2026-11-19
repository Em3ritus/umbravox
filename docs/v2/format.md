# UMBRAVOX 2.0 theme format (format 2)

Status: **stage 1**. This page grows with each stage of the 2.0 plan
(`docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md`). Only the `ws-c5-35-v2` Waveshare build reads
format 2. v1 firmware refuses a format-2 `theme.json` ("pack format is newer than this firmware") and keeps going.

## A theme is a folder

```
/themes/<folder>/
  theme.json          the manifest
  screens/<id>.json   one file per screen listed in the manifest
```

The folder name follows the v1 rule: 1-31 letters, digits, `-` or `_`.

## theme.json

```json
{
  "format": 2,
  "board": "waveshare35",
  "name": "UMBRAVOX",
  "author": "Em3ritus",
  "start": "scan",
  "screens": ["scan", "domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "detail", "files"]
}
```

- `format` must be `2`; `board` must be `"waveshare35"`.
- `name`: 1-20 characters from `A-Z 0-9 space - .` (as v1). `author` (optional): 1-24 printable ASCII characters.
- `screens`: the screen ids, in any order. An id is 1-15 characters from `a-z 0-9 _`, and is also the file name.
- `start`: the screen shown at boot. It must be one of `screens`.
- Any other key is refused (each later stage adds its keys).

## screens/<id>.json

```json
{ "blocks": [ { "type": "classic", "rect": [0, 0, 480, 320], "screen": "scan" } ] }
```

A block has a `type` and a `rect` (`[x, y, w, h]` in pixels, inside the 480x320 panel, at least 1x1). Blocks are
drawn in file order.

Stage 1 has one block type, **classic**: it draws one of today's screens, named by `screen` (`scan domain codex menu
mesh omens echoes attune aspect detail files`). Today's screens draw at a fixed size and link to each other, so for now:

- a classic block must be `[0, 0, 480, 320]` and the only block on its screen;
- each classic screen may appear once, and a theme must include all eleven.

Tapping works as it does today; the theme decides which screen is shown first. Text, value, picture, button and group
blocks, and navigation actions, arrive in stage 2.

## Limits (provisional)

| | |
|---|---|
| `theme.json` | 8192 bytes |
| a screen file | 16384 bytes |
| screens | 32 |
| blocks | 48 per screen, 512 per theme |

## Choosing a theme (stage 1)

Put the folder name on one line in `/themes/v2.txt`. With no `v2.txt` (or an empty one), or with no SD card, the
device uses the built-in theme, which is this format compiled into the firmware (`ui/v2/builtin/`).

If the named theme is refused, the device uses the built-in theme, writes `v2: <folder>: <reason>` to the log and
counts it in ASPECT's "packs skipped". If the device resets while loading it, the next boot skips it once.

## The way out

Hold a still finger anywhere on the screen for 3 seconds: the device switches to the built-in theme's menu for the
rest of this boot. Moving the finger more than 16 px cancels it. No theme can remove this.
