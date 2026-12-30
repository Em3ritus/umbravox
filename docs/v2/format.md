# UMBRAVOX 2.0 theme format (format 2)

Status: **stage 8** (every screen from blocks or an engine screen, the editor, the speed meter, sharing through the
community gallery). This page grew with each stage of the 2.0 plan
(`docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md`). Only the `ws-c5-35-v2` Waveshare build reads
format 2. v1 firmware refuses a format-2 `theme.json` ("pack format is newer than this firmware") and keeps going.
A worked example: `docs/v2/examples/blocks-demo/` (preview a screen with `make -C sim v2_png && sim/v2_png <dir> <screen> out.png`).
The gallery themes, offered by the designer's Gallery picker as starting points, are `docs/v2/examples/slick/`, `cvlt/`,
`cosmic-muffin/`, `grimoire/` (GRIMOIRE: its own pictures and fonts, the seal in place of the radar; made for palette 10) and
`em3ritus/` (EM3RITUS: a living picture on Scan, a halo menu in place of a button bar; made for palette 10).

## A theme is a folder

```
/themes/<folder>/
  theme.json          the manifest
  screens/<id>.json   one file per screen listed in the manifest
  sets/<id>.json      shared blocks (header, footer...) placed into screens with "include"
  art/<name>.art      pictures (v1 .art files)        fonts/<name>.fnt   fonts (v1 .fnt files, or version 2: two bits a pixel, smooth edges)
  video/<name>.vid    alert videos (UVRV files, see The alert block)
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
- `menu` (optional): the screen the `menu` action opens; default: the `menu` engine screen.
- `sets` (optional): up to 4 set ids (same rule as screen ids). `art` / `fonts` (optional): up to 16 / 4 file names
  matching `[a-z0-9_-]{1,19}.art` / `.fnt`. Every file a block names must be listed here.
- `videos` (optional): up to 4 file names matching `[a-z0-9_-]{1,19}.vid`, for alert blocks. Refused: `bad video file "x"`,
  `video "x" listed twice`, `too many videos`.
- Any other key is refused.

## Screens and sets

```json
{ "bg": "void", "blocks": [ {"type": "text", "rect": [0, 0, 480, 44], "text": "SCAN"}, {"include": "bars"} ] }
```

`bg` (optional, default `void`) fills whatever no block covers. `engine` (optional: `"scan"`, `"codex"`,
`"echoes"`, `"omens"`, `"files"`, `"mesh"`, `"domain"`, `"menu"`, `"detail"`, `"attune"` or `"aspect"`; any other value is refused and the message lists these names): an engine screen
stands for that screen of today (see Scan blocks, Lists, Engine screens and modes). Blocks draw in file order (later blocks on top) and
may overlap. A set file is `{"blocks": [...]}`; `{"include": "<id>"}` copies its blocks into the screen at that
position (they count against the screen's limits). A set cannot hold an include.

## Blocks

Every block has `type` and `rect` (`[x, y, w, h]`, inside the 480x320 panel). Common optional keys: `bg` (colour),
`frame` (`{"art": file, "slice": [l, t, r, b]}`: the art's frame 0 stretched over the rect by repeating its edges and
middle, nine-slice), `on_tap`, `on_hold` (actions), `when` (a screen mode, see Engine screens and modes). Unknown keys are refused.

| type | keys | notes |
|---|---|---|
| `text` | `text`, `edge` + text keys | fixed words; `edge` (colour) is a 1 px frame, and a blank text block with an edge is a frame (the built-in Detail frames its client cards so) |
| `value` | `source`, `template`, `tones`, `show` + text keys | a live value (see Sources) |
| `picture` | `art` | rect = the art's exact size; more than one frame animates |
| `button` | `label`, `icon`, `pressed`, `selected` + text keys | `on_tap` required |
| `group` | `blocks` | children's rects are relative to the group and inside it; no group in a group |
| `count` `badge` `channel` `radar` `spectrum` | see Scan blocks | the scan engine screen only |
| `alert` | `rite`, `font`, `clip`, `when`; see The alert block | the scan engine screen only |
| `list` | `source`, `row_h`, `rows`, `empty_y`, `empty_y2`, `ink`, `ink2`, `font`, `scrollbar` | see Lists; an engine screen with a list source |
| `para` | `source`, `line_h`, `lines`, `align`, `text_x`, `scale`, `fit`, `ink`, `font` | firmware multi-line text (see Para blocks); takes no tap or hold and no `valign`, `text_y` or `underline`; the omens, files or mesh engine screen |
| `map` | `inks` | see The map block; the domain engine screen only |
| `chart` | `inks`, `when` | see The chart block; the detail engine screen only |
| `seal` | `inks`, `when` | see The seal block; the scan engine screen only |
| `em3` | `part`, `when` | see The em3 block |

Text keys: `ink` (colour, default `text`), `font` (`"5x7"` default, or a listed font), `scale` (1-4, default 1) or
`fit` (1-4: the largest scale up to `fit` that fits `w - 8`), `align` (`left center right`, default `center`:
x = `x + (w - width) / 2`), `text_x` (0-127, under `w`: the text's left from the block's left; overrides `align`), `valign` (`top middle bottom`, default `middle`), `text_y` (0-127: the text's top, from
the block's top; overrides `valign`), `underline` (`{"y": dy, "ink": colour, "when": "always|on|selected", "x": dx,
"w": width}`, 2 px; without `w` it is as wide as the text, under it). Strings: printable ASCII, at most 31 characters.
Text never draws outside its block. `text_y` plus the 5x7 line (7 x scale, or x fit) must fit the block's height,
and an underline's `x + w` its width; either is refused otherwise.

- `value`: `template` (default `"{}"`; `{}` is the source's text; a template without `{}` is a fixed label coloured
  by the source). `tones` maps `good warn off on alert` to colours (defaults `green amber dim bright red`; a neutral
  value uses `ink`). `clip` (4-95): a value longer than `clip` characters shows its first `clip - 3` and then `...`, before the
  template and before `fit` (the built-in Detail clips its facts and client lines at 68); without `clip` a value keeps up to 95
  characters. `show`: `text` (default) or a firmware indicator `title battery sd poi rec` that draws exactly
  as v1.4 draws that piece, at the same offsets from the block's rect. `underline` `when: "on"` follows a source that
  reads on (`bridge.state`).
- `button`: `icon` `none` (default) or `menu` (three bars). `edge` (colour): a 1 px frame on its rect. `pressed` /
  `selected` / `disabled`: `{"bg", "ink", "edge"}`, used while a finger is down on it / while its `on_tap` opens the
  current screen (a `filter:k` button: while the Codex filter is k) / while its action can do nothing (`page:prev` at
  the top of the list, `page:next` at its end; the tap still reaches today's pager). Disabled wins, then pressed.

Colours: a v1 role name (`void panel grid edge edgeLit dim text bright witch witchHi bone sweep sweepHi live liveHi
magenta ice green amber red`, from the active palette, so palette packs still recolour), `#rrggbb`, or
`mix:<role>,<role>,<n>/<d>` (two roles blended n/d of the way, 1 <= n < d <= 8: the panel tints today's screens use).
In a list's cells only, `band`: the row's band colour (magenta 2.4 GHz, ice 5 GHz, green BLE). Stage 6a: `band` is also an `ink` on
any block of the `detail` engine screen: the Detail scene's band colour (the same colours, for the open device); anywhere else it is
refused. A band `edge`, or an `edge` on a value, is still refused.

### Engine screens, one each (stage 6c)

Every theme has exactly one engine screen for each of the 11 engine ids (`scan domain codex menu mesh omens echoes attune aspect detail files`);
a theme without one is refused (`engine screen "x" missing`), and so is a second (`engine screen "x" twice`). Every screen holds at
least one block (otherwise `no blocks`). The old `classic` block, which drew one of today's screens inside a rect, is retired: it is
refused, in any key order and inside a group or a set, with `screen "x": block N: the classic block is retired; use "engine"` (a set says
`set "x"`). Detail is reached only through a list's `open` rows; `go:detail` is refused. While a Scan alert is shown on a Scan screen with no alert block, or a v1 layout pack is
active, today's header and footer show instead of the blocks (an alert is never covered).

### Scan blocks (stage 3)

A screen with `"engine": "scan"` is today's Scan made of blocks: it is Scan's one engine screen. The device keeps
today's Scan running underneath (scene, contacts, fx history, touch gate) and draws the screen from its blocks, each
repainting only its own rect (the radar only the sweep's wedge when nothing else moved). While a Scan alert shows on a
Scan screen with no alert block, or a v1 layout pack is active, today's whole Scan shows instead (see The alert block).

| type | keys | size | draws |
|---|---|---|---|
| `count` | `source` (`wifi.count` `wifi5.count` `ble.count`, required), `label` (default `WIFI` `5 GHZ` `BLE`), `accent` (default `magenta` `ice` `green`) | at least 48x44 | today's tile: panel, 3 px accent bar, edge, label, the count (scale 3 when h >= 60), with fx its sparkline |
| `badge` | | at least 24x24 | the palette's heading emblem, where today's Scan shows one |
| `channel` | | at least 100x24 | the channel, scale 2, right-aligned |
| `radar` | | square, 53 to 209 px; one per screen | the radar: art, rings, sweep style, runes, contacts, clip |
| `spectrum` | | at least 42x22 | the 21 bars, the band divider and labels, with fx the peaks |

All take the common keys. Everything they draw stays inside their rect. Scan blocks and the scan sources are refused
on any other screen (`... needs the scan screen`).

### The alert block

`{"type": "alert", "rect": [96, 44, 288, 228], "rite": "ward", "when": "scan.alert"}`: today's alert takeover (the
fill, the rite, then the firmware's words: the eye rune, the threat name, the why, the device name, the confidence),
drawn in its rect while its `when` is on. It is for the `scan` engine screen only (`alert needs the scan screen`).
It takes `rite`, `font`, `clip`, `when`, `video`, `in`, `in_ms`, `out`, `out_ms` and `words` only. It takes no colour keys: the words
and their edge colour are the firmware's, so they stay readable. `when` is required and must be one of `scan.alert` (any level), `scan.alert.low`,
`scan.alert.med` or `scan.alert.high`, with no `!` (`alert: when must be an alert mode`).

- `rite` (optional): `supernova`, `vortex`, `comet`, `lockon`, `ward`, `summon`, `seance` or `sigil`. Left out, the rite is today's choice
  (by the Aspect theme and its alert style), so the ALERT setting keeps working.
- `seance` is the `seal` block's alert: the seal takes the alert's colour and opens on a ring of letters, a pointer spells the
  threat, then candles light over the threat, the why and the device. The level is counted: 4, 8 or 12 burning runes and one,
  two or three candles. It places its own words (no eye rune, no confidence word).
- `sigil` is the `em3` blocks' alert. At HIGH (`scan.alert.high`) its rect is the whole screen: the halo comes forward, the sigil draws itself
  in green, flashes and burns gold, then the threat's name, why and level. At other levels it is a card, 200 x 70 px or larger. It places its own words.
- `font` (optional, only with `seance`; `alert: font needs the seance rite`): a listed font for its words, at most 16 px high
  (`alert: big.fnt is too tall for the seance (max 16)`). Left out, the 5x7.
- `clip` (optional, not with `rite`; `alert: rite and clip are exclusive`): a picture listed in `art`, played in place of
  the rite under the words, never scaled, centred. It must fit inside the rect (`alert: clip does not fit the rect`). An
  animated clip counts against the screen's 25600 px of animation (see Pictures and fonts), so it cannot fill a block
  that can show at HIGH; a still picture can.
- `video` (optional, not with `rite` or `clip`; `alert: video and rite are exclusive`, `alert: video and clip are exclusive`):
  a file listed in `videos`, played in place of the rite under the words, looping, at 2x. The file is a UVRV video (version 1 or 2,
  16 colours) with 1..30 fps and 1..150 frames. Its frames are exactly the block's rect halved, so the rect needs even sides
  (`alert: video needs an even rect`) and a file of another size is refused (`video/x.vid: video is WxH, the block needs WxH`).
  An unlisted name is refused (`video "x" not listed`). At most 8 alert blocks in a theme may have a video or words
  (`alert: more than 8 alert blocks with video or words`). At most 4 files, and all of them together at most 393216 bytes
  (`video: over 393216 bytes in all`), the PSRAM the Waveshare has left once a pack's radar clip and alert sound are loaded.
  Videos do not count against the 25600 px of animation; the speed meter charges them.
- `in` / `out` (optional, only with a video; `alert: in and out need a video`): the transition that brings the video in, and
  the one that takes it out. One of `cut`, `bleed`, `runerain`, `hexdecode`, `cascade`, `sigil`, `tube`, `possession`,
  `burn`, `invocation`, `gibson`. Left out, `cut`. Any other name is refused (`bad in` / `bad out`).
- `in_ms` / `out_ms` (optional, only with a video): the transition's length, 100..3000 ms, default 1200 and 800. A `cut`
  ignores its length. Out of range is refused (`bad in_ms` / `bad out_ms`).
- `words` (optional, only with a video; `alert: words need a video`): where the firmware's words go, instead of the built-in
  layout. An object with all five lines, each `{"rect": [x, y, w, h], "font": "name", "plate": true}`: `eye`, `name`, `why`,
  `device`, `conf`. `rect` is required. `font` is `5x7` or a listed font (default `5x7`). `plate` (default false) puts a
  solid dark strip behind the line. A line's rect is in the same space as the block's own rect: the screen for a block on the
  screen, the group for a block inside a group. Each line must lie inside the block (`alert: words eye is outside the block`),
  be big enough for its longest text (`alert: words name too small (min WxH)`; in a theme font, `screen "scan": block 3: alert:
  words name too small for big.fnt (min WxH)`), and not overlap another line (`alert: words name and why overlap`). A missing
  line is refused (`alert: words needs name, why, device, conf and eye`), because a missing line would hide a safety word.
  Anything else wrong is `alert: bad words`. The words' text and colours are the firmware's and every line has a dark outline.
- Timing: the video starts with the `in` transition. The words appear when the in ends, with their own rune-resolve. A tap
  during the in dismisses at once, and the out starts as far through as the in had got: out progress 1024 minus the in's
  progress (of 1024), so it hides only what was shown.
- Size: a block that can show at HIGH (its `when` is `scan.alert` or `scan.alert.high`) is at least 153x216; a block
  for LOW or MED only is at least 153x100. Smaller is refused (`alert: rect too small for the alert words (min WxH)`).
- A tap on a shown alert block dismisses the alert, ahead of every other block's tap. At HIGH a tap anywhere dismisses.
  Other blocks stay tappable at LOW and MED.

A Scan screen with an alert block must show one at every level: for each of LOW, MED and HIGH, at least one alert
block whose `when` (and its group's `when`) is on (`scan: no alert block shows at HIGH`). No block after an alert block
in file order may overlap it while both are shown at the same level (`block 7: covers the alert block`). A Scan screen
with no alert block keeps today's built-in alert look, so older themes still load; the designer shows the note "alerts
use the built-in look" on such a screen. The built-in theme puts one alert block at the hero rect (the v1 alert card's
area) for LOW and MED, inside a group that hides the radar, and one full-screen block for HIGH.

```json
{"type": "alert", "rect": [8, 52, 464, 216], "rite": "ward", "when": "scan.alert"}
```

The speed meter charges the alert at its worst level and the designer shows it as "Alert (worst)" (see The speed meter).

### Lists (stages 4 and 4b)

A `list` block draws a firmware list through a row template. `source`: `codex.filtered` (on `"engine": "codex"`, at
most 8 rows), `echoes.rows` (on `"engine": "echoes"`, at most 6), `omens.rows` (on `"engine": "omens"`, at most 6)
or `files.rows` (on `"engine": "files"`, at most 4). `row_h` (12-160; 44 or more with `on_tap`): rows
shown = `h / row_h`, and the device projects exactly that many. `rows`: up to 12 cells (256 per theme), each
`{"kind": "text|box|frame|meter|tally|sigil", "rect": [x, y, w, h]}` relative to the row and inside it, drawn in order and never
outside its row. `field` names a row field (text, meter; required), `when` a field that must be non-empty / true (`"!selected"`:
empty / false), `skip_first` (true: not on the first row, for dividers), `ink`, `off` (a meter's unlit bars, default
`edge`). Text cells: `scale` or `fit` (fits the cell's `w`), `wrap` (1 or 2 lines, split at a space as v1's names),
`align`, and `before` + `gap`: `"before": "size"` puts this cell's text so that it ends `gap` px (0-32, default 8) left
of where the field `size` starts when that field is right-aligned in the same rect. Give both cells the same rect and
the same right edge. `before` needs a text cell and a text field (not the cell's own field, not a flag). A meter
is v1's four stepped bars (5 px wide, 4-16 px tall, on the cell's bottom). A `tally` is the same reading as a row of bars and dots.
A `sigil` (Omens) is EM3RITUS's sigil, burning by the row's level. A text cell takes `font` (a listed font) and `fade` (Echoes: `true`
dims the text as the row ages: full for 10 minutes, two thirds to an hour, then one third). With no rows the source's words (`NOTHING
YET`, `NO PROBES HEARD`, `PROBE CAPTURE UNAVAILABLE`) are centred in `ink` at `empty_y` (default: the middle). Omens
has a second line (`NO MATCHES RECORDED` or, at level OFF, `ALERTS DISABLED`, over a hint): `empty_y2` is its top (default: 10 px below the first) and `ink2` its
colour (default: `ink`). One list per screen; no block with a tap may overlap it; a list has no `on_hold`. Its `on_tap`
is `open` (Omens, Codex: the row's detail) or `select` (Files: marks the row for DELETE; the row is the one under the finger at touch-down; it is applied on lift, and nothing is selected if the list paged or shrank meanwhile). A list with an
`on_tap` needs `row_h` of 44 or more, so a tappable list has tall rows; a list with no `on_tap` can have rows as
low as 12 and cannot be opened. A bad pairing is refused (`files.rows rows cannot be opened`).

`scrollbar`: `{"x": dx, "w": 1-4, "track": colour, "thumb": colour}` draws a bar when the source holds more rows than
the list shows. `x` is an offset from the list's right edge to the bar's left, so it is negative to sit inside the list
(`-6` with `w` 4 leaves 2 px of margin); the bar is clipped to the list's rect, so a bar outside it is not drawn.
`track` defaults to `edge`, `thumb` to `witchHi`. The thumb is at least 6 px tall.

Cell colours: besides a role, `#rrggbb` or `mix:`, a cell's `ink` can be `band` (Codex) or `conf` (Omens: the row's
confidence colour: red HIGH, amber MEDIUM, witch LOW, ice for the test alert, as v1 draws it). Each is refused on the other source.

| source | fields |
|---|---|
| `codex.filtered` | `name` (SSID, empty when hidden), `hidden` (`<HIDDEN>` or empty), `chan` (`CH6`, `BLE`), `rssi` (meter), `band` (`WIFI` `5 GHZ` `BLE`), `threat` (true on a signature match) |
| `omens.rows` | `omen` (the alert's name), `source`, `conf` (`HIGH` `MEDIUM` `LOW`, `SIMULATED` on the test alert; the row's `conf` colour), `ago` (`42S`, `5M`, `2H`), `test` (flag: the test alert), `located` (flag) |
| `files.rows` | `title` (the file's title, cut to fit), `size` (`1.2M`), `active` (`IN USE` while this file is being written), `kind` (`CAPTURES` `SESSION FOLDER` `LEGACY ROOT`), `selected` (flag) |
| `domain.rows` | `label`, `band` (the row's colour; use `ink: band`), `rssi`, `chan`, `mac`, `key`, `stats` (the exact line v1 paints under the MAC); Domain engine screen only; at most 3 rows, whatever the `row_h` (a list whose `h / row_h` is over 3 is refused, so 44 px rows in a 216 px body are refused too; v1 shows 3 at `row_h` 56) |
| `echoes.rows` | `seeking` (`<ANY NETWORK>` for a wildcard), `who` (`<mac> / LOCAL MAC`), `stats` (`-61 dBm CH6 / 12S / 3 REQ`), `link` (or `NO OBSERVED AP LINK`) |

Para blocks and engine screens are described after this section. A `domain.rows` row's `open` also sets the selection (`selected.name`,
`selected.band`) as a Codex row does, then opens Detail. Domain rows are tappable whenever rows exist, with or without a current GPS fix (v1's behaviour). Touch: a press on a list belongs to it. Drag up or down by more than 6 px and the rows follow the finger, one row per
`row_h` of travel (never past the list's ends); a drag never opens a row and never starts the 3 s way out. Lift within
6 px of where the finger went down and the row opens (the row it went down on, even if the list moved since). Paging
(`page:prev|next`) moves by the rows shown. Repainting: a changed row repaints only its own rect.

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
| `codex.range` `codex.total` | `4-6`, `/ 14`; codex engine screen only | neutral |
| `echoes.page` `echoes.drops` `echoes.count` | `1-2 / 11`; `QDROP 0 / EVICT 0`; `4 MACS` (or the total when more than shown, or empty); echoes engine screen only | drops: warn when either is above 0 |
| `omens.level` | `LEVEL LOW` `LEVEL MEDIUM` `LEVEL HIGH` `LEVEL OFF`; omens engine screen only | warn at OFF |
| `omens.detail_page` | `1 / 2` (empty with no detail open); omens engine screen only | neutral |
| `files.status` | `REFRESH`, or `DELETED` / `FAILED` after a delete; files engine screen only | good / alert |
| `files.range` | `1-3 / 9`, or `PARTIAL` when the card list is incomplete; files engine screen only | warn for `PARTIAL` |
| `files.delete` | `DELETE`, or `IN USE` for the logging file; files engine screen only | alert when deletable, off otherwise |
| `files.confirm_size` | the confirm's size line (`820K - CANNOT UNDO`); files engine screen only | neutral |
| `codex.filter` | `WIFI` `5 GHZ` `BLE` `LOCATED` (the screen context: set by `filter:*`, and by today's screens) | neutral |
| `selected.name` `selected.band` | the last opened row's name and band (empty before one is opened) | neutral |
| `mesh.title` `mesh.hint` `mesh.line0` `mesh.enroll` | the Mesh page's title, hint line, first line (handheld page only) and the enroll button's text (network page only); Mesh engine screen only | neutral |
| `domain.header` | `N APs  /  BROWSE ALL >` (v1's contacts line); Domain engine screen only | neutral |
| `domain.range` | the map's range (`250M`); Domain engine screen only. The map block draws this label itself, so a `domain.range` value placed elsewhere shows the range twice unless the map's own label is hidden (its `inks.text` set to the colour under it) | neutral |

| `detail.name` `detail.addr` `detail.band` `detail.rssi` `detail.page` | the open device's name, address, band, signal and page; Detail engine screen only | neutral |
| `detail.auth` `detail.cipher` | the security lines; Detail engine screen only | warn when the network is open |
| `detail.where0` `detail.where1` | the two place lines (v1's where lines); Detail engine screen only | `where1` is off while the device is valid and has no location (v1's dim GPS hint) |
| `detail.seen` `detail.why` | when it was seen, and why it is flagged; Detail engine screen only | neutral |
| `detail.threat` | the threat line; Detail engine screen only | by confidence: alert, warn, good |
| `detail.fact0` ... `detail.fact6` | the facts page's seven lines; Detail engine screen only | neutral |
| `detail.clients.head` `detail.clients.range` `detail.clients.drops` | the Wi-Fi clients page's head, range and drops line; Detail engine screen only | drops: warn when anything was dropped |
| `detail.client0.l0` ... `detail.client0.l2`, `detail.client1.l0` ... `detail.client1.l2` | the three lines of the first and second client card; Detail engine screen only | neutral |

The prefixes `mesh.node.*`, `mesh.local.*`, `mesh.net.*` and `detail.raw.*` are reserved for later per-number sources; no source
uses them yet and the loader refuses them as unknown.

## Para blocks and screen modes (stage 4b)

A `para` block draws firmware text that has several lines. `source`: `omens.detail` (the open alert's text, on the omens
screen), `files.confirm_name` (the file named in the delete confirm, on the files screen), or on the mesh screen `mesh.lines` (the page's body lines) and `mesh.help` (the network page's help line); no other block reads them.
Keys: `line_h` (8-64: px from one line's top to the next), `lines` (1-16: lines per page), `align` (`left` default,
`center`, `right`: the same spelling as a text block, but a para is left unless it says), `text_x` (0-127: the margin
inside the rect on both sides), `scale`, `fit`, `ink`, `bg`. A para's `fit` is `true` or `false` (default `false`; every other block's `fit` is a number 1-4): with `true`, each line is drawn at the largest scale up to `scale` that fits the width (as v1's Mesh does), so a long line is smaller instead of broken. The column count is `(w - 2 x text_x) / (6 x scale)`; one column
must fit. Text wraps by v1's rules (long words are broken, every character is kept). `omens.detail` pages: with more
lines than `lines`, `page:prev` and `page:next` turn the pages and `omens.detail_page` shows `1 / 2`.
Lines never draw outside the rect. A para takes no `on_tap` or `on_hold` (the loader refuses them), and `valign`, `text_y` and `underline` do not apply to it (the lines run from the top of the rect); to make something tappable, put a button next to it.

```json
{"type": "para", "rect": [8, 74, 464, 150], "source": "omens.detail", "text_x": 8, "line_h": 12, "lines": 12, "when": "omens.detail"}
```

A **mode** is a state of an engine screen that the firmware owns: `omens.detail` (an alert is open on Omens),
`files.confirm` (the delete question is up on Files), and Mesh's and Domain's (see Engine screens and modes). A block with `"when": "omens.detail"` is shown only while the
mode is on; `"when": "!omens.detail"` only while it is off. The mode must belong to the screen's `engine` (otherwise:
`... needs the omens screen`); a block with no `when` always shows. A group's `when` hides all its children.
Hidden blocks draw nothing, take no taps and no holds, and a hidden list takes no presses. The usual pattern is two
sets of blocks, one `"!mode"` and one `"mode"`, sharing the header and footer.

When the mode flips, only the blocks that turn on or off are repainted (not the whole screen), so blocks shown in both
modes are not touched. A press in progress when the mode flips is cancelled until the finger lifts.

## Engine screens and modes

| `engine` | the screen | reads | actions only here |
|---|---|---|---|
| `scan` | Scan | Scan blocks, Scan sources | |
| `codex` | Codex | `codex.filtered`, `codex.range`, `codex.total` | |
| `echoes` | Echoes | `echoes.rows`, `echoes.page`, `echoes.drops`, `echoes.count` | |
| `omens` | Omens | `omens.rows`, `omens.level`, `omens.detail`, `omens.detail_page`; mode `omens.detail` | `alert.test`, `alert.close` |
| `files` | Files | `files.rows`, `files.status`, `files.range`, `files.delete`, `files.confirm_name`, `files.confirm_size`; mode `files.confirm` | `files.refresh`, `files.delete`, `files.yes`, `files.no` |
| `mesh` | Mesh | `mesh.title`, `mesh.hint`, `mesh.line0`, `mesh.lines`, `mesh.enroll`, `mesh.help`; modes `mesh.handheld` `mesh.node` `mesh.node_ok` `mesh.node_stale` `mesh.network` `mesh.scanning` `mesh.connection` `mesh.pairing` | `mesh:prev` `mesh:next` `mesh:scanning` `mesh:connection` `mesh:network` `mesh:enroll` `mesh:reset` |
| `domain` | Domain | `domain.rows`, `domain.header`, `domain.range`; mode `domain.empty`; the `map` block | `range:-`, `range:+` |
| `menu` | Menu | modes `labels.brand` `labels.plain`; no sources (the tiles are buttons with `go:` actions) | |
| `detail` | Detail | the `detail.*` sources; modes `detail.gone` `detail.page0` `detail.page1` `detail.page2` `detail.ble` `detail.located` `detail.clients.unavailable` `detail.clients.none` `detail.clients.drops` `detail.clients.prev` `detail.clients.next` `detail.client0` `detail.client1`; the `chart` block | `detail:more`, `client:prev`, `client:next` |
| `attune` | Attune | the `attune.card<k>.title\|value\|hint` and `attune.editor.title\|value\|hint\|note` sources; modes `attune.cards` `attune.editor` `attune.card<k>.on` `attune.card<k>.live` | `settings:tab=0..4` `settings:card=0..3` `settings:minus` `settings:plus` `settings:default` `settings:done` |
| `aspect` | Aspect | the `aspect.card<k>.title\|value`, `aspect.editor.title\|value\|note\|default` and `aspect.pad.status` sources; modes `aspect.cards` `aspect.editor` `aspect.pad` `aspect.card<k>.enabled` `aspect.card<k>.tap`; the `touchpad` block | `display:tab=0..2` `display:card=0..3` `display:minus` `display:plus` `display:default` `display:done` |

Mesh modes: the page kind is `mesh.handheld`, `mesh.node` or `mesh.network`. On a node page `mesh.scanning` or
`mesh.connection` says which tab is up, and `mesh.node_ok` or `mesh.node_stale` says whether the node's data is fresh
(stale, v1's amber rule: unknown or 10 s old or more; a block has one `when`, so a theme draws the lines twice, once per
mode). `mesh.pairing` is on whenever the enroll window is open, on any page. Domain's `domain.empty` is v1's NO LOCATED APs
panel (no rows to list). The Mesh actions reach only what v1 lists on the page shown: `mesh:scanning` and `mesh:connection`
on a node page, `mesh:enroll` and `mesh:reset` on the network page. `range:-` and `range:+` step the map's range as v1's
IN and OUT. Menu modes: `labels.brand` is on while the Aspect label set is the brand names (ECHOES, OMENS), `labels.plain` while it is the plain ones
(PROBES, ALERTS); a theme draws each tile's name twice, once per mode. Detail modes: `detail.gone` is on when the open device has
left the list (v1's GONE) and then no other Detail mode is on. While the device is present, exactly one of `detail.page0` (the first page), `detail.page1`
(the facts) and `detail.page2` (the Wi-Fi clients) is on. While it is gone, all three are off. `detail.ble` is on for a BLE device and `detail.located` when it has a
position. On the clients page: `detail.clients.unavailable` (client capture is off), `detail.clients.none` (capture on, none seen),
`detail.clients.drops` (something was dropped or evicted), `detail.clients.prev` and `detail.clients.next` (the paging arrows are
on while the page shows), and `detail.client0` and `detail.client1` (a client card exists: frame a card only then). FLEET SETTINGS is `open:fleet` (Attune on its NODES tab), allowed on any screen. A screen can use any of the 47 named modes (the mask is 64 bits), but a mode works only on its own engine screen.

### The chart block (stage 6a)

`{"type": "chart", "rect": [8, 224, 464, 44], "when": "!detail.page2"}`: Detail's signal history (v1's chart for the open device),
on the `detail` engine screen only, one per screen. It takes `rect`, `when` and `inks` only. The rect must be at least 16 px tall and
inside the body (`[8, 52, 464, 216]`). `inks` (each optional, given once): `panel` (default: `void` mixed with `panel`), `edge`
(`edge`), `text` (`dim`); other inks are refused. The built-in Detail hides it on the clients page with `"when": "!detail.page2"`.

```json
{"type": "chart", "rect": [364, 52, 108, 32], "when": "!detail.page2", "inks": {"edge": "witch", "text": "witchHi"}}
```

### The seal block

`{"type": "seal", "rect": [160, 40, 160, 160]}`: the Grimoire seal, drawn in a square on the scan engine screen (refused
elsewhere: `... seal needs the scan screen`). One per screen. It takes `rect`, `when` and `inks` only: no `bg`, `frame`
or taps. The rect must be square, 120 to 300 px a side (`seal must be square`, `seal must be 120 to 300 px`). The seal
scales to the square, leaving a 2 px margin all round, and draws nothing outside it.

`inks` (each optional, given once): `ground` (default `void`), `bone` (`bone`), `ember` (`liveHi`), `blood` (`sweep`),
`ash` (`dim`), `violet` (`witch`). A name outside these six, or one given twice, is refused (`bad inks`); a map's inks
(`panel`, `edge`, ...) cannot be mixed in. The ground is flat, with a blood glow of three discs.

What it shows: the seal for the nodes the Scan screen can see. With no node in the list it is the seeking seal: still, and
never repainted. With nodes, each takes a sigil of its own and flares when it reports; a node that leaves the list loses
its sigil, and embers rise with the number of contacts heard in the last 10 s. A live seal repaints its whole square at most
once every 66 ms (about 15 Hz). A seal hidden by `when` is not fed, so its rotation jumps when it shows again. Changing the
palette, entering the screen or loading a theme starts it afresh.

```json
{"type": "seal", "rect": [170, 50, 140, 140], "inks": {"ember": "liveHi", "violet": "witch"}}
```

The speed meter counts a seal at its own weight per pixel, and charges the worst case (a live seal repainting every
tick). The weight is not yet fitted on the board, so for now treat the seal's figure as a guess that errs high.

### The em3 block

`{"type": "em3", "part": "frame", "rect": [0, 0, 480, 320]}`: a living part of the EM3RITUS theme. Its picture, colours and
touch areas are the firmware's. It takes `rect`, `when` and `part` only. Each part has one place and one screen, and a screen has at most
one of each:

| part | rect | screen | shows |
|---|---|---|---|
| `scan` | `[0, 0, 480, 320]` | scan | the daemon: twelve windows and chips for the nodes, the halo, the counts, the newest find |
| `frame` | `[0, 0, 480, 320]` | any (not with `scan`) | the seal frame, the screen's symbol, the sigil button |
| `web` | `[20, 56, 440, 234]` | mesh | the twelve nodes wired to the sigil; touch one to read it |
| `gauge` | `[221, 71, 250, 125]` | detail | the signal on half the halo |
| `compass` | `[22, 52, 236, 236]` | domain | the halo round the map |

With a `scan` or `frame` part, touching the sigil opens the halo menu: eight symbols, one for each screen. It counts as the way to the menu and to
those screens, so the theme needs no button bar. With no node in range the daemon is dark and nearly still. The first time a node is seen it is
given one of twelve places, and keeps it over a restart. When the ANIM idle mode is on, the idle picture is the halo.

```json
{"type": "em3", "part": "compass", "rect": [22, 52, 236, 236]}
```

### Menu and Detail (stage 6a)

The built-in Menu and Detail are now blocks (`ui/v2/builtin/screens/menu.json`, `detail.json`), and a theme can restyle them. Menu
is six tile buttons (`go:echoes`, `go:mesh`, `go:omens`, `go:files`, `go:attune`, `go:aspect`) and a THEMES button (`go:themes`; the
theme lists a `themes` screen for it to open). Detail has BACK (`back`), MORE (`detail:more`: the next page of the device;
it does nothing while the device is gone), and on the clients page the arrows `client:prev` and `client:next`. These three
actions are refused on any other screen. Detail is reached from a list row (`open`); `go:detail` is refused. Menu draws no
icons from the v1 theme pack in format 2. A blank `text` block with an `edge` makes a card frame (see the built-in Detail).

### Attune and Aspect (stage 6b)

The built-in Attune and Aspect are blocks (`ui/v2/builtin/screens/attune.json`, `aspect.json`); a theme sets `"engine": "attune"` or
`"aspect"` and can restyle them. `k` is a card slot, 0 to 3. Both screens have a tab row, four cards and an editor.

**Views.** Each screen shows one view at a time. Attune: `attune.cards` or `attune.editor`. Aspect: `aspect.cards`, `aspect.editor` or
`aspect.pad` (the touch test, on the TOUCH tab). Draw the tabs and cards under `attune.cards` / `aspect.cards` and the editor under
`attune.editor` / `aspect.editor`. While an editor is open, tab and card taps do nothing.

**Tabs.** Attune: SCANNING, RECORDING, ALERTS, BRIDGE, NODES (`settings:tab=0` to `4`). Aspect: DISPLAY, TOUCH, APPEARANCE
(`display:tab=0` to `2`). A tab is a `button` with a `selected` look; the selected tab is the one the screen is on.

**Card modes.** The card modes are on only in the cards view. Attune: `attune.card<k>.on` (the slot has a card: draw its frame and
text under it; every slot has a panel under `attune.cards`) and `attune.card<k>.live` (the card can be tapped; v1's underline). Aspect:
`aspect.card<k>.enabled` (the card is drawn lit) and `aspect.card<k>.tap` (the card takes a tap). A card's tap is a block with
`on_tap` `settings:card=<k>` or `display:card=<k>`, placed under the card's `live` / `tap` mode.

**Sources.** Text only, formatted as v1 does. The Attune card sources are `attune.card<k>.title`, `.value`, `.hint`; the editor's are
`attune.editor.title`, `.value`, `.hint`, `.note`. The Aspect card sources are `aspect.card<k>.title`, `.value`; the editor's are
`aspect.editor.title`, `.value`, `.note`, `.default` (the DEFAULT / CLEAR label), and the pad's status line is `aspect.pad.status`.
`tones`: an Attune value can be `warn` (amber), `good` (green) or `off` (dim); an Aspect value is `off` when its card is not
enabled, and the editor note is `warn` on an error. The prefixes `attune.raw.` and `aspect.raw.` are reserved: they are refused
as source names.

**Editor.** The actions are `settings:minus`, `settings:plus`, `settings:default`, `settings:done` and the `display:` four. They apply to the editor that is open. On Attune DEFAULT and DONE
are buttons. On Aspect, DEFAULT / CLEAR is a `text` block with an `edge` and `on_tap` `display:default`, with a centred
`aspect.editor.default` value over it (a button's label is fixed); DONE is a button.

**The touchpad block.** `{"type": "touchpad", "rect": [8, 80, 464, 140], "when": "aspect.pad"}` is the touch-test pad, on the
`aspect` screen only, one per screen. It takes `rect`, `when` and `inks` only. The rect must be at least 64 x 64 px and inside the
body (`[8, 52, 464, 216]`). `inks` (each optional, given once): `edge` (default `edge`), `cross` (`witchHi`), `dot` (`green`).

```json
{"type": "touchpad", "rect": [88, 84, 304, 128], "when": "aspect.pad", "inks": {"cross": "amber"}}
```

While v2 owns the Aspect screen, the pad samples touches at the touchpad block's rect. An engine Aspect screen with no touchpad
block samples nothing. On a fall back to v1 chrome the pad samples at the default pad. The rect counts only while the current screen is an
Aspect screen. One pixel differs from v1: the block clips the trail dots to its rect, where v1 drew 1 px past the pad's far edge
(x=472, y=220 at the default pad). The clip is needed because the engine repaints only the block's rect.

**Taps.** Tap limits (22) are counted per view (cards, editor, pad), so a screen can hold 22 taps in each view. A tap block counts
in a view only when every `when` on its block and on its group allows that view (`attune.cards` and the card modes: the cards view;
`!aspect.editor`: every other view); with no such `when` it counts in every view. The count errs toward refusing a theme that would fit.

### The map block (stage 5)

`{"type": "map", "rect": [328, 52, 144, 168]}`: Domain's map (dots, track, range, counts, fix state), on the `domain`
engine screen only, one per screen. It takes `rect` and `inks` only, no `when` (it is always shown). Size: 104 to 464 px
wide, 80 to 216 px tall, and the whole rect inside the body (`[8, 52, 464, 216]`: the bars are never covered; a map in a
group is checked at its place on the screen). The device places dots and the track by the map's own radius
(`min(w, h - 28) / 2 - 5`: 65 for v1's 144 x 168). `inks` is an object, each key optional and given once: `panel` (`panel`), `edge` (`edge`), `grid`
(`grid`), `ring` (`edgeLit`), `text` (`text`), `dim` (`dim`); the role in brackets is the default (v1's colours). Each
value is a role, `#rrggbb` or `mix:`.

```json
{"type": "map", "rect": [248, 52, 224, 168], "inks": {"ring": "witchHi", "grid": "#202830"}}
```

Omens and Files are drawn whole from their blocks; the device keeps v1's Omens and Files logic running
(alerts, the card, the delete) and the theme only places the pieces. A theme must supply both modes: with a list and
tap buttons in one mode, the other mode needs its own way back (`alert.close`, `files.no`). The demo
(`docs/v2/examples/blocks-demo/`) shows both, and a restyled Mesh and Domain with a moved map: its Omens has compact 44 px rows with the age placed by `before`, its
Files a 4 px scrollbar and a confirm built as a group with a `when`.

## Actions

`mesh:*`, `range:-|+` and `open:fleet` are described under Engine screens and modes; `mesh:*` and `range:*` are refused on other screens.
`go:<screen>`, `back` (the last screen; 8 deep; with none, the start screen),
`menu`, `detail:more`, `client:prev`, `client:next` (Detail only), `mark_poi`, `record.start`, `record.stop`, `record.toggle`, `set:bridge=on|off|toggle`, `open:gps`,
`open:power`, `open:bridge` (today's header taps and the bridge chip's hold), `filter:wifi|wifi5|ble|located` (Codex
filtered to that band, or to located devices, as today's tiles and filter cells), `open` (a list's row: its detail;
`codex.filtered`, `omens.rows` and `domain.rows`), `page:prev|next` (the screen's list, by the rows shown; a screen with a list only), `open:threat` (the matched device's detail, as today's threat band; nothing
when there is none), `theme.prev`, `theme.next`, `theme.use` (the theme picker). Omens: `alert.test` (the simulated test alert, which moves to Scan
as v1 does) and `alert.close` (leave the alert detail). Files: `files.refresh` (read the card again), `files.delete` (ask: v1 takes it only while a deletable file is selected;
it opens the confirm), `files.yes` and `files.no` (answer the confirm).
`select` (a Files list's row, see Lists). Each of these is refused on any other screen; `select` is refused on a block that is not a `files.rows` list. `open` on an Omens list
opens that alert's detail on Omens itself (the `omens.detail` mode); on Codex it opens Detail. `back` skips Detail in its history. `record.*` and `set:bridge` do nothing
when the state already matches, `record.*` nothing while saving. `go:detail` is refused (Detail needs a tapped row).

Taps: a block with `on_tap` or `on_hold` is at least 44x44 (refused otherwise: `taps need 44x44`) and its tap area is its rect. At most one `on_hold` per
screen; at most 22 taps on every screen (per view on Attune and Aspect). A group
with `on_tap` cannot hold blocks that have taps. Every screen must be reachable from `start` through `go`/`menu`/`filter`/`open`
actions.

## Pictures and fonts

Read once at boot: each file is measured first and refused over its cap (art 196608 bytes, fonts 12800 bytes), all
art together at most 393216 bytes, all videos together at most 393216 bytes. A screen's animated pictures cover at most 25600 px; frame delays below 50 ms
count as 50 ms.

## Limits (provisional)

| | |
|---|---|
| `theme.json` | 8192 bytes |
| a screen file / a set file | 16384 bytes |
| screens / sets | 32 / 4 |
| taps | 22 per screen, or per view on Attune and Aspect |
| modes | 47 named modes besides none (a 64-bit mask) |
| blocks | 96 per screen (after includes), 1024 per theme (set definitions count while loading) |
| strings (texts, templates, labels) | 8192 bytes per theme |
| pictures / fonts / videos | 16 / 4 / 4 |
| videos together | 393216 bytes (measured on the board) |
| alert blocks with a video or words | 8 per theme |
| a transition's length | 100..3000 ms |
| list cells | 12 per list, 256 per theme; one list per screen |
| para lines | 16 per page |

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

The designer's viewer (`web/designer/v2/`) also loads a theme in a draft mode (`v2theme::loadDraft`): it checks the
same rules in the same order but lists every problem (up to 64) instead of stopping at the first, leaves out a block
that breaks a block or engine rule (a tap or navigation problem is listed and the block kept), and still draws the screens. The first problem it lists is the device's reason word for word. The
device never uses draft mode (it is not compiled into the firmware): a theme is accepted, and can be installed, only when the strict loader takes it.

The designer (`web/designer/v2/`) edits a theme's blocks on the drawn screen: click a block, drag it or its handles to
move or resize (4 px snap, guides to the other blocks' edges and centres), arrow keys nudge 1 px (Shift: 4 px), Page
Up and Page Down change the draw order, Delete removes, and Undo and Redo walk back through the edits. The page
changes only the block's `rect` (a group child's rect stays relative to its group), its place in the `blocks` list, or
the list itself, and asks the loader after every change: a change that makes the theme worse is undone and the loader's
own reason is shown. A block that comes from an `include` is shown dashed and is edited in place: the change is written to the set file and so
changes every screen that includes it (a line says how many). The Blocks tab can make a set from ticked blocks, include a
set on the screen, and detach a set block into ordinary blocks; a set whose file has problems stays locked. "Download zip"
is offered only when the device's loader accepts the theme and the meter calls no screen too slow; the zip unpacks to a
folder `tools/sdput.py put` takes.

Beside the screen, the property panel lists every key the selected block's type takes (one table per type,
`web/designer/v2/js/props.js`, checked by the tests against this page and the loader). A blank field means the key is
absent (the device default); Enter or leaving the field applies it, and a value the loader refuses shows the loader's
reason under that field. Compound keys (`underline`, `pressed`, `on_tap`, `rows` ...) are typed as JSON. The JSON view
edits `theme.json`, a screen or a set as raw text, stored as typed; a refused text is not applied and stays in the box.
Pictures and fonts are imported with the v1 encoders (a PNG or GIF at the picture block's size; a BDF, or a TTF/OTF at a
chosen pixel size), named by the rule above and listed in `theme.json` in the same step; removing one that a block still
names is refused. Every change is one Undo step. The theme is saved in the browser (IndexedDB) a second after the last
change and when the tab is hidden or closed, and offered back on the next visit; "Start over" forgets it.

## Sharing a theme

The community gallery (<https://em3ritus.github.io/umbravox-community-themes/>) takes 2.0 themes beside v1 packs. A
2.0 theme there is checked by the same loader and speed meter as the editor, so a gallery theme always downloads and
loads.

**Share** sits beside "Download zip" and opens under the same rule (the loader accepts the theme and no screen is too
slow). It saves the same zip and opens the gallery's submission form in a new tab with the name, author, "based on" and
palette filled in. The page cannot attach the zip: drag it into the form, tick the two boxes and submit. A theme opened
from the gallery must be renamed before it is shared; Share says so and does nothing else.

A theme has no palette key. The palette chosen in the editor is sent beside it, and the gallery checks the speed and
draws its pictures under that palette (UMBRAVOX when the field is empty).

The checks reply on the submission within a few minutes. They refuse, with one line, a zip with anything but the
theme's files (see "A theme is a folder" and Limits), a theme the device's loader would refuse, a screen the meter
calls too slow, and a name that is already taken. The names of the built-in and example themes are taken
(UMBRAVOX, BAPH0MAU5, CVLT OF BAPH0MAU5, COSMIC MUFFIN, CVLT, SLICK). The gallery's folder comes from the theme's name,
not from the zip. A theme that passes gets a pull request with a picture of every screen; it is in the gallery once a
maintainer merges it.

**Open in editor** on a gallery card opens `designer/v2/?theme=<folder>`. The editor fetches the files the gallery
lists for that folder, loads them as it loads a zip, sets the palette the theme was shared with and remembers the
folder as "based on". If a draft was restored from the last visit, it asks first; the draft stays under Previous save.
If the folder is not a 2.0 gallery theme, or a file cannot be fetched or is refused, a line says why and the editor
keeps what it had. Nothing else is read from the address.

To check a folder by hand as the gallery does (build the preview first with `tools/build-designer-wasm.sh`):

```sh
node tools/v2-preview.mjs <theme-folder> --palette N --out <dir>
```

Palettes, by id: 0 UMBRAVOX, 1 BAPH0MAU5, 2 COSMIC MUFFIN, 3 SLICK, 4 EMBER, 5 SKULD, 6 GLACIER, 7 OBSIDIAN, 8 CYBER, 9 ULTRAVIOLET,
10 GRIMOIRE (`--palette 10`). Exit 0 writes `<dir>/<screen id>.png` for every screen
and `<dir>/check.json` (the meter status of every screen under palettes 0 to 3, and under the chosen palette when it is past 3); exit 1 prints the refusal line and
writes nothing; exit 2 is a usage error; exit 3 means it could not run (the preview is not built, or an internal error).

## The speed meter

The loader refuses nothing for speed, but the designer's meter (`ui/v2/meter.h`) tells you before you copy a theme to the
card. It runs each screen through the same runner the board uses and adds up a cost per block: the block's area times a
weight for its type (a text, value or button block is charged for the extent of its label's ink, not its box). A theme is red when a screen's entry frame (the first, full repaint) or its average frame (the mean
of the frames that composed something, with the sweep animated) is over the built-in theme's plus 15%. Amber starts at
90% of that. The slowest frame is shown as information and is not judged.

The meter never converts to milliseconds. It compares costs: predicted % = the theme's average frame / the built-in's, on
the same screen.

A Scan screen with an alert block also gets an "Alert (worst)" figure: the alert block's pixels at its worst level, each
charged as 0.84 scan pixels at LOW and MED and 0.25 at HIGH (the ratios measured on the Waveshare against the built-in
theme's alert frames, refit 2026-12-10), judged like the average frame. Like the rest it errs high.

A video block is charged for its video instead of its rite, and its rect is not also charged as scan pixels: a fixed
114500 units per shown video block plus 232 units per 1000 px of its rect (`kVideoBlock`, `kVideoPixel1000`, fitted on the
Waveshare against the alert-video example). While a transition plays, its frame adds a percentage of that video cost per
transition (`kFxCost` in `ui/v2/meter.h`, the dearer of the block's `in` and `out`). A transition frame under 10 fps raises
the warning `alert transition below 10 fps`. It is a warning, never a refusal. Bleed's figure is from the board; the other
transitions' figures come from host timings and err high.

The weights are in `ui/v2/meter_weights.inc`. They were measured on the Waveshare 3.5" on 2026-12-02 with
`tools/meterfit_v2.py` (see the file header). `kWeightFrame` is the fixed cost of a frame that composed anything. Full-screen
calibration frames cannot tell it from the background weight, so every theme is also timed at one band of rows
(`V2REDRAW 1 y0 y1`); the two sizes give it. It is 0 when the CSV has no band rows.

To measure again (firmware env `ws-c5-35-v2`, which defines `UMBRAVOX_V2`; not `ws-c5-35-engine`):

```
python3 tools/v2calib.py <dir>
~/.platformio/penv/bin/python tools/meterprobe_v2.py --port /dev/ttyACM0 --themes <dir> --runs 3 --seconds 15 --out <csv> [--only cal-...]
python3 tools/meterfit_v2.py <cal csv> --areas <dir> --e2e --relative --floor-zeros --live <session csv> [--live ...] --features <v2_features dir> --out ui/v2/meter_weights.inc
make -C sim v2-goldens
make -C sim -j test
~/.platformio/penv/bin/python tools/meterprobe_v2.py --port /dev/ttyACM0 --themes <dir> --validate --out <csv>
```

Calibration runs with `V2REDRAW 1` (steady full-screen frames) and again with `V2REDRAW 1 <y0> <y1>` (one band of rows,
full width; the probe refuses a board that does not echo the band, and band frames that come back full-size). Validation runs with it off, on the live Scan screen,
touching the screen. Close serial monitors first: opening the port resets the board.

### Accuracy

The meter is an estimate. Validated against the board it is within about 10 points of the board's figure, and it errs
high (calls a theme slower than it is) rather than low. The board itself drifts about 9% between sessions, so a tighter
bar cannot be measured. The designer therefore rounds its percentages to the nearest 5 (`~65%`) and the green / amber /
red verdict is what to act on.

Current weights: `tools/meterfit_v2.py --e2e --relative`, one `--live` CSV per board session, each live theme fitted as
its ratio to the built-in timed in the same session (drift between sessions cancels). `w1_spectrum` and `w2_value`
fitted to 0 there and `--floor-zeros` sets them back to their earlier values (618, 1627), so a theme heavy in spectrums or large values
does not read low.

| theme | board % | meter avg % | diff (points) |
|---|---|---|---|
| example (`docs/v2/examples/blocks-demo`) | 63.9 | 65.8 | +1.9 |
| standin (`tools/v2calib.py` output) | 110.4 | 119.1 | +8.7 |

Board figures: live Scan, 3 runs per theme, mean compose time per frame as % of the built-in in the same session
(2026-12-02). The first validation (absolute fit) missed by 11 and 23 points; the history is in Engram (`umbravox`,
meter decisions of 2026-12-01 and 2026-12-02).

## The way out

Hold a still finger anywhere on the screen for 3 seconds: the device switches to the built-in theme's menu for the
rest of this boot. From 1 second a ring fills under the finger; moving more than 16 px or lifting cancels it. No
theme can remove this.
