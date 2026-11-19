# UMBRAVOX 2.0 theme format (format 2)

Status: **stage 3** (Scan blocks, on-device theme choice). This page grows with each stage of the 2.0 plan
(`docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md`). Only the `ws-c5-35-v2` Waveshare build reads
format 2. v1 firmware refuses a format-2 `theme.json` ("pack format is newer than this firmware") and keeps going.
A worked example: `docs/v2/examples/blocks-demo/` (preview a screen with `make -C sim v2_png && sim/v2_png <dir> <screen> out.png`).

## A theme is a folder

```
/themes/<folder>/
  theme.json          the manifest
  screens/<id>.json   one file per screen listed in the manifest
  sets/<id>.json      shared blocks (header, footer...) placed into screens with "include"
  art/<name>.art      pictures (v1 .art files)        fonts/<name>.fnt   fonts (v1 .fnt files)
```

The folder name follows the v1 rule: 1-31 letters, digits, `-` or `_`.

## theme.json

```json
{ "format": 2, "board": "waveshare35", "name": "UMBRAVOX", "author": "Em3ritus", "start": "scan",
  "menu": "menu", "sets": ["bars"], "art": ["frame.art"], "fonts": ["big.fnt"],
  "screens": ["scan", "domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "detail", "files", "about"] }
```

- `format` must be `2`; `board` must be `"waveshare35"`. `name`: 1-20 characters from `A-Z 0-9 space - .`;
  `author` (optional): 1-24 printable ASCII characters.
- `screens`: screen ids (1-15 characters from `a-z 0-9 _`, also the file name). `start`: the screen shown at boot.
- `menu` (optional): the screen the `menu` action opens; default: the screen that wraps classic `menu`.
- `sets` (optional): up to 4 set ids (same rule as screen ids). `art` / `fonts` (optional): up to 16 / 4 file names
  matching `[a-z0-9_-]{1,19}.art` / `.fnt`. Every file a block names must be listed here.
- Any other key is refused.

## Screens and sets

```json
{ "bg": "void", "blocks": [ {"type": "classic", "rect": [0, 44, 480, 230], "screen": "scan"}, {"include": "bars"} ] }
```

`bg` (optional, default `void`) fills whatever no block covers. `engine` (optional, only `"scan"`): an engine screen
stands for today's Scan without a classic block (see Scan blocks). Blocks draw in file order (later blocks on top) and
may overlap. A set file is `{"blocks": [...]}`; `{"include": "<id>"}` copies its blocks into the screen at that
position (they count against the screen's limits). A set cannot hold a classic block or an include.

## Blocks

Every block has `type` and `rect` (`[x, y, w, h]`, inside the 480x320 panel). Common optional keys: `bg` (colour),
`frame` (`{"art": file, "slice": [l, t, r, b]}`: the art's frame 0 stretched over the rect by repeating its edges and
middle, nine-slice), `on_tap`, `on_hold` (actions). Unknown keys are refused.

| type | keys | notes |
|---|---|---|
| `classic` | `screen` | one of today's screens: `scan domain codex menu mesh omens echoes attune aspect detail files` |
| `text` | `text` + text keys | fixed words |
| `value` | `source`, `template`, `tones`, `show` + text keys | a live value (see Sources) |
| `picture` | `art` | rect = the art's exact size; more than one frame animates |
| `button` | `label`, `icon`, `pressed`, `selected` + text keys | `on_tap` required |
| `group` | `blocks` | children's rects are relative to the group and inside it; no group in a group |
| `count` `badge` `channel` `radar` `spectrum` | see Scan blocks | the scan engine screen only |

Text keys: `ink` (colour, default `text`), `font` (`"5x7"` default, or a listed font), `scale` (1-4, default 1) or
`fit` (1-4: the largest scale up to `fit` that fits `w - 8`), `align` (`left center right`, default `center`:
x = `x + (w - width) / 2`), `valign` (`top middle bottom`, default `middle`), `text_y` (0-127: the text's top, from
the block's top; overrides `valign`), `underline` (`{"y": dy, "ink": colour, "when": "always|on|selected", "x": dx,
"w": width}`, 2 px; without `w` it is as wide as the text, under it). Strings: printable ASCII, at most 31 characters.
Text never draws outside its block. `text_y` plus the 5x7 line (7 x scale, or x fit) must fit the block's height,
and an underline's `x + w` its width; either is refused otherwise.

- `value`: `template` (default `"{}"`; `{}` is the source's text; a template without `{}` is a fixed label coloured
  by the source). `tones` maps `good warn off on alert` to colours (defaults `green amber dim bright red`; a neutral
  value uses `ink`). `show`: `text` (default) or a firmware indicator `title battery sd poi rec` that draws exactly
  as v1.4 draws that piece, at the same offsets from the block's rect. `underline` `when: "on"` follows a source that
  reads on (`bridge.state`).
- `button`: `icon` `none` (default) or `menu` (three bars). `pressed` / `selected`: `{"bg", "ink"}`, used while a
  finger is down on it / while its `on_tap` opens the current screen.

Colours: a v1 role name (`void panel grid edge edgeLit dim text bright witch witchHi bone sweep sweepHi live liveHi
magenta ice green amber red`, from the active palette, so palette packs still recolour) or `#rrggbb`.

### The classic block

A classic block draws one of today's screens. Its rect is the whole panel `[0, 0, 480, 320]` (today's header and
footer included, nothing else on that screen) or the body band `[0, 44, 480, 230]` (rows 44-273). It must be the
first block of its screen and no other block may overlap it. Every theme wraps each of the 11 classic screens exactly
once: their bodies still link to each other as today. Outside a body classic the screen's `bg` and blocks are drawn
over today's chrome, so it never shows. While a Scan alert is shown, or a v1 layout pack is active, today's header
and footer show instead of the blocks (an alert is never covered).

### Scan blocks (stage 3)

A screen with `"engine": "scan"` is today's Scan made of blocks: no classic block on it; it counts as Scan's wrapper
(a theme has a classic `scan` block or one scan engine screen, not both: `scan is wrapped twice`). The device keeps
today's Scan running underneath (scene, contacts, fx history, touch gate) and draws the screen from its blocks, each
repainting only its own rect (the radar only the sweep's wedge when nothing else moved). While a Scan alert shows, or
a v1 layout pack is active, today's whole Scan shows instead (the alert is never covered).

| type | keys | size | draws |
|---|---|---|---|
| `count` | `source` (`wifi.count` `wifi5.count` `ble.count`, required), `label` (default `WIFI` `5 GHZ` `BLE`), `accent` (default `magenta` `ice` `green`) | at least 48x44 | today's tile: panel, 3 px accent bar, edge, label, the count (scale 3 when h >= 60), with fx its sparkline |
| `badge` | | at least 24x24 | the palette's heading emblem, where today's Scan shows one |
| `channel` | | at least 100x24 | the channel, scale 2, right-aligned |
| `radar` | | square, 53 to 209 px; one per screen | the radar: art, rings, sweep style, runes, contacts, clip |
| `spectrum` | | at least 42x22 | the 21 bars, the band divider and labels, with fx the peaks |

All take the common keys. Everything they draw stays inside their rect. Scan blocks and the scan sources are refused
on any other screen (`... needs the scan screen`).

## Sources (stage 2)

| source | text | tone |
|---|---|---|
| `gps.fix` | `3D` `2D` `FIX` / `STALE` / `ACQ` | good / warn / off |
| `mesh.nodes` | the node count | neutral |
| `bridge.state` | `ON` / `OFF` | on / off |
| `power.battery` | `NN%` or `?` | good charging, warn at 20% or less, off with no cell, else neutral |
| `sd.state` | `READY` / `ERROR` / `NONE` | good / warn / off |
| `rec.state` | `REC` (off), `STOP`, `NO SD`, `SAVING`, `RECORD` (unsaved) | off, alert, warn, warn, warn |
| `poi.state` | empty when ready, else `SAVED`, `NO FIX`... | good when saved, else warn |
| `theme.title` | the palette's header name | neutral |
| `wifi.count` `wifi5.count` `ble.count` | the count (`1665`, `106K`, `1.2M`); scan engine screen only | neutral |
| `scan.channel` | the channel (`CH 06`); scan engine screen only | neutral |
| `themes.pick` | the theme shown in the picker (`BUILT-IN` or the folder, upper case) | on when it is the configured one |
| `themes.active` | the configured theme | neutral |
| `themes.status` | empty, `NO CARD`, `IN USE`, `WRITE FAILED`, `RESTARTING` | warn for `NO CARD` and `WRITE FAILED` |

## Actions

`go:<screen>`, `back` (the last screen; 8 deep; with none, the start screen; on classic `detail` it is today's Back),
`menu`, `mark_poi`, `record.start`, `record.stop`, `record.toggle`, `set:bridge=on|off|toggle`, `open:gps`,
`open:power`, `open:bridge` (today's header taps and the bridge chip's hold), `filter:wifi|wifi5|ble` (Codex
filtered to that band, as today's tiles), `open:threat` (the matched device's detail, as today's threat band; nothing
when there is none), `theme.prev`, `theme.next`, `theme.use` (the theme picker). `back` skips Detail in its history. `record.*` and `set:bridge` do nothing
when the state already matches, `record.*` nothing while saving. `go:detail` is refused (Detail needs a tapped row).

Taps: a block with `on_tap` or `on_hold` is at least 44x44 and its tap area is its rect. At most one `on_hold` per
screen; beside a classic block at most 22 minus the taps today's body adds (scan 4, domain 6, codex 9, menu 6, mesh 6,
omens 6, echoes 2, attune 8, aspect 7, detail 4, files 6; today's hit list holds 22), 22 on a screen without one. A group
with `on_tap` cannot hold blocks that have taps. Every screen must be reachable from `start` through `go`/`menu`
actions and the links today's classic bodies have (a full-panel classic also has today's header and footer taps).

## Pictures and fonts

Read once at boot: each file is measured first and refused over its cap (art 196608 bytes, fonts 12800 bytes), all
art together at most 393216 bytes. A screen's animated pictures cover at most 25600 px; frame delays below 50 ms
count as 50 ms.

## Limits (provisional)

| | |
|---|---|
| `theme.json` | 8192 bytes |
| a screen file / a set file | 16384 bytes |
| screens / sets | 32 / 4 |
| blocks | 48 per screen (after includes), 512 per theme (set definitions count while loading) |
| strings (texts, templates, labels) | 8192 bytes per theme |
| pictures / fonts | 16 / 4 |

## Choosing a theme

Put the folder name on one line in `/themes/v2.txt`. With no `v2.txt` (or an empty one), or with no SD card, the
device uses the built-in theme, which is this format compiled into the firmware (`ui/v2/builtin/`); its header and
footer are blocks (`ui/v2/builtin/sets/bars.json`) and its Scan is an engine screen, all pixel-identical to v1.4.
Listed difference: MENU's header shows a THEMES button in place of the palette title (x 44-207, rows 0-43).

On the device: MENU > THEMES lists BUILT-IN and up to 15 folders under `/themes` whose `theme.json` (8192 bytes at
most) says `"format": 2`. `<` `>` pick one, USE writes its name to `/themes/v2.txt` (BUILT-IN deletes the file) and
restarts as the console `REBOOT` does; the boot guard and the way out work as before, so THEMES is always reachable
from the built-in MENU. With no card USE says `NO CARD`; on a failed write it says `WRITE FAILED` and nothing changes.

Over the USB cable (wired console only, no radio), from the repository:

```sh
~/.platformio/penv/bin/python tools/sdput.py PORT put <folder>      # art/, fonts/, screens/, sets/, then theme.json
~/.platformio/penv/bin/python tools/sdput.py PORT select <folder>   # writes /themes/v2.txt
~/.platformio/penv/bin/python tools/sdput.py PORT select -          # deletes it: back to the built-in theme
~/.platformio/penv/bin/python tools/sdput.py PORT reboot            # the choice takes effect at boot
```

`put` sends the subdirectories only when `theme.json` says `"format": 2`, and refuses (before sending anything) a file
whose name the loader would not take: screen and set ids `[a-z0-9_]{1,15}`, art and font names `[a-z0-9_-]{1,19}`,
lower case, and not a DOS device name (`con`, `nul`, `com1`...). The device applies the same rules (`device/sdcmd.h`).

If the named theme is refused, the device uses the built-in theme, writes `v2: <folder>: <reason>` to the log and
counts it in ASPECT's "packs skipped". If the device resets while loading it, the next boot skips it once.

## The way out

Hold a still finger anywhere on the screen for 3 seconds: the device switches to the built-in theme's menu for the
rest of this boot. From 1 second a ring fills under the finger; moving more than 16 px or lifting cancels it. No
theme can remove this.
