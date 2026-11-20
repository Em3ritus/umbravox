# UMBRAVOX 2.0 stage 5: Mesh pager and Domain as engine screens (design)

Date: 2026-11-20. Parent spec: `docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md`.
Previous stage: 4b (`docs/superpowers/plans/2026-11-20-v2-stage4b-omens-files.md`, rulings in
`private/archive/sdd/2026-11-20-v2-stage4b-omens-files/progress.md`).

## Intent

Stage 5 converts Mesh and Domain, the last two list-style screens still drawn by a `classic` block on the Waveshare, into
engine screens built from blocks, the same way 4b converted Omens and Files. After this stage a theme can move, resize and
restyle every part of both screens. The built-in theme must look **pixel-identical to v1.4** and behave the same.

The owner trimmed stage 5 to Mesh and Domain (2026-11-19). The rest of the parent spec's stage 5 (settings controls,
Attune, Aspect, Detail, the menu, retiring the classic block) moves to a later stage, numbered when it is planned.

## Goals

1. Mesh is an engine screen (`"engine": "mesh"`). Its pager (THIS HANDHELD, two pages per node, NETWORK) is built from
   the blocks 4b already made: value, para, button, text, and screen modes.
2. Domain is an engine screen (`"engine": "domain"`): a `domain.rows` list on 4a's list block, plus a new `map` block and
   range −/+ buttons.
3. The built-in `mesh.json` and `domain.json` are rewritten from blocks and render identically to v1.4 in `make -C sim
   regress`, for every Mesh page kind and for Domain with and without a fix, with a threat, empty, and full.
4. The Mesh sources are shaped so a later stage can add one source per number (approach B below) **next to** them,
   without renaming or removing anything (owner, 2026-11-20).

## Non-goals

- Per-number Mesh sources and the template features they need (conditional words such as UNKNOWN, number formats). They
  belong to a later stage. Stage 5 only keeps the door open (Goal 4).
- Settings controls, Attune, Aspect, Detail, the menu, retiring the classic block, alert screens, Designer 2.0.
- Any change to what the radio does, ENROLL/RESET behaviour, range steps or Domain's order (strongest first).
- The CYD (v1 stays as it is; 2.0 is Waveshare only).

## Anti-goals (a failure even if it works)

- Any pixel change to the built-in Mesh or Domain against the v1.4 baseline.
- Scan draw time rises past ~14 ms median on the board, or Mesh/Domain draw times get worse than v1's (measure both, on
  the board, theme 1, each screen on its own: 4b never timed its screens separately).
- A second copy of the Mesh line wording or the Domain map drawing. The engine calls today's code (`mshr::`, `domr::`);
  it does not rewrite it.
- Static RAM growth that breaks the boot gate. Report `.dram0.bss` against 94768 (4b's number).

## Constraints

- Everything 4a/4b set: limits in `ui/v2/limits.h` (MAX_TAPS 22 per screen), 44 px taps, the loader refuses bad files
  with a one-line reason, the way out stays firmware-owned.
- Host tests first and RED for logic changes; regress needs `private/baseline`.
- Hardware gate: bootprobe 12/12 on the Waveshare (`--port /dev/ttyACM0`), then the owner's hand checks.

## How the screens work today (for the builder)

- **Mesh** (`ui/mesh_render.h`, `ui/mesh_present.h`, layout `uieng::mesh` and `meshHits` in `ui/layout_engine.h`).
  The page index lives in `nav.meshPage`: 0 = THIS HANDHELD, odd = node N SCANNING, even = node N CONNECTION,
  255 (`MESH_NETWORK_PAGE`) = NETWORK. `uieng::meshNavigate` maps the commands −1/+1 (previous/next device),
  2 (Scanning), 3 (Connection) and 4 (Network toggle). Layout: `<` and `>` at the top corners, title + hint between them,
  a 5-line body, a bottom row of SCANNING / CONNECTION / FLEET SETTINGS (Nav to Attune) / NETWORK. On the network page
  the ENROLL (shows `PAIR nS` while the window is open) and RESET NETWORK buttons sit at the top of the body, with a
  dim help line under them. On THIS HANDHELD the two tabs merge into one selected OVERVIEW cell.
- **Domain** (`ui/domain_render.h`, `ui/domain_present.h`, `ui/domain_range.h`, layout `uieng::domain` and
  `domainHits`). The left part is the contacts list: a 44 px header band (taps open Codex located) and rows of 56 px
  (wide) or 44 px. A threat replaces the first row (taps open the threat). Other rows open device detail by stable key.
  The right part is the map (rings, located dots, the track, shown/beyond counts, the range label), with −/+ under it
  (`Action::RangeStep`, `domr::rangeIndexStep`, clamped at the ends).

## Approaches considered

**Mesh**
- **A. The firmware words each page; the theme chooses the look. (Picked.)** Sources carry the current page's title,
  hint and five lines as today's code words them. Screen modes say which kind of page is showing. Small, low risk, close
  to 4b's Omens detail. A theme cannot reword a line or show one number by itself.
- **B. One source per number; the theme's templates write the lines.** Most freedom (big numbers, gauges, other
  languages), but about three times the work and it needs template features that do not exist yet. Pixel-identity
  is harder to prove because the wording rules would move into the theme file.
- **C. A general pager block.** Dropped: it repeats what modes + para blocks already do.

**Owner call (2026-11-20): A now, built so B can be added later** ("a with a mix of b for when template features are worked on").

**Domain**: one sensible way, a `map` block over today's map code (owner agreed 2026-11-20 that the map becomes a real
block in this stage, not a fixed firmware piece).

## The design

### Mesh (`"engine": "mesh"`)

Sources (para or value, published by the firmware, worded by today's `mshr::` code):

| Source | Kind | Contents |
|---|---|---|
| `mesh.title` | value | `THIS HANDHELD` / `NODE AA:BB:CC` / `NETWORK` |
| `mesh.hint` | value | the hint line (`DEVICE 2/4 - SCANNING`, `NET OPEN`, the handheld subtitle) |
| `mesh.lines` | para | the body lines of the current page (up to 5) |
| `mesh.enroll` | value | `ENROLL NODES` or `PAIR nS` |
| `mesh.help` | value | the network page help line |

Modes (`when:`): `mesh.handheld`, `mesh.node`, `mesh.network` (exactly one is on), `mesh.scanning`, `mesh.connection`
(on node pages, one of them is on), `mesh.pairing` (the enroll window is open: the selected look of ENROLL).

Actions: `mesh:prev`, `mesh:next`, `mesh:scanning`, `mesh:connection`, `mesh:network` (the meshNavigate commands
−1/+1/2/3/4), `mesh:enroll`, `mesh:reset` (set today's `enrollRequested` / `resetNetRequested`). FLEET SETTINGS is
`go:attune`, an existing action. The Mesh actions are allowed only on the Mesh engine screen, as 4b did for Files actions.

The B door: the source list is a table in `ui/v2/data.h`. Later per-number sources go in under `mesh.node.*`,
`mesh.local.*`, `mesh.net.*`. No stage 5 name uses those prefixes, so nothing has to be renamed later. Stage 5
fills the line sources from one projection struct of the page's numbers (the same values `mshr::` formats today), so
B only exposes fields that already exist.

### Domain (`"engine": "domain"`)

- `domain.rows`: a list source on 4a's list block, in today's order (strongest first, held still during a touch by
  `FrozenOrder`), with fields for the row template (label, key, band, rssi, chan, mac, threat). A row tap with `open`
  opens device detail by key; the threat row opens the threat. The list's header band is a button with
  `filter:located`. Row heights stay 56/44 as today, set in the theme file.
- `map` block (new block type): draws the map inside its rect with today's `domr::` map code (radar geometry from the
  rect, rings, dots by band colour, threat marks, track, the shown/beyond counts). Theme settings are the colours
  (ink roles as other blocks) and nothing else in stage 5. Size limits: the loader refuses a map rect smaller than the
  narrow v1 map (104 px wide) or larger than the body. The builder confirms those numbers against the drawing code.
- `domain.range`: a value source (`250M`). Actions `range:-` and `range:+` (RangeStep −1/+1, clamped), allowed only on
  the Domain engine screen.
- Domain values for the header (`domain.count`, the `lo-hi / total` label if the screen shows one): the builder lists
  them from `domain_render.h`. Each one is a value source.

### Built-in theme

`ui/v2/builtin/screens/mesh.json` and `domain.json` become block files at today's rects (from `uieng::mesh` and
`uieng::domain` at 480x320), plus `{"include": "bars"}`. `builtin_theme.inc` is regenerated as in 4b.

### Testing

- Loader: accepts the new sources, modes, actions and `map`. It refuses mesh/range actions off their screen, a map rect out
  of limits, and an unknown `mesh.*` name.
- Render: each Mesh page kind (handheld with 0 nodes, handheld with only coordinator nodes, node scanning, node
  connection, node with unknown telemetry, network with the window open and closed) and Domain (no fix, fix with 0,
  some and full rows, threat first, each range) compared with the v1.4 baseline. New baseline images are added on
  purpose and listed.
- Navigation: the meshNavigate commands through the actions; a Domain row tap, a header tap and the range ends.
- Hardware: bootprobe, `.dram0.bss`, Scan draw_avg, Mesh and Domain timed on their own on the board (the console PERF
  dump, `[eng]` lines), v1 vs v2.
- Owner hand checks: page through Mesh with real nodes if any are up (otherwise a demo command like OMENSDEMO, if the
  builder adds one), ENROLL/RESET, Domain with a fix, row and threat taps, range −/+.

## Answers from the builder check (2026-11-20)

- **Mesh line looks.** Today the first body line is BRIGHT and the rest TEXT. On node pages the lines turn AMBER when
  telemetry is unknown or stale (`!d.known || d.ageS >= 10`), and every line shrinks to fit its width (`fitScale`).
  Node pages also put their lines at a different y and spacing from the handheld and network pages. *Call (Claude):*
  1. Mesh adds a `mesh.stale` mode.
  2. Line 0 is its own value source (`mesh.line0`). `mesh.lines` holds lines 1-4.
  3. Each page kind gets its own blocks under its mode (the different y and spacing come from that).
  4. The para block gains one optional setting, `"fit": true`, which shrinks each line to fit using the same
     `fitScale` rule. This is the only extension to an existing block. Para blocks without it render exactly as in 4b.
- **Corrections from the plan survey (2026-11-20, `private/agent/notes/5-survey.md`).** (a) Node pages never draw line 0,
  so `mesh.line0` is for THIS HANDHELD only. (b) Value and text blocks hold 31 characters. The help line (45) and node
  lines (up to 47) are therefore para lines: `mesh.help` is a one-line para source. (c) On the device, v1 never shows or
  opens a threat row on Domain (`matchKey` is never set there). Stage 5 does not add one. The threat-row call below is
  withdrawn, and it goes to the deferred list as new behaviour. (d) `make -C sim regress` covers the CYD canvas only.
  Waveshare identity is proven by `engine_pixels.inc` and by whole-panel tests against v1 `composeStrip`, as in 4b.
- **Domain rows on the list block.** 4a's list block already draws Codex rows with band colour, rssi and threat fields, so
  a row template can express Domain's rows. If a Domain row needs a cell kind the list block lacks, the builder adds it the
  way 4b added `before`/`gap`, and lists it in the plan. *Call (Claude):* the threat row is part of `domain.rows`, marked by
  a `threat` field. `open` on that row opens the threat, and on the other rows it opens device detail by key. One list,
  one action, as v1's hit list does.
- **Taps.** The list owns every press on it as a single region (loader rule from 4a), so it costs one tap, not one per
  row. Domain needs about 8 taps, well under 22.
- **Redraw and RAM.** The runner's per-block "did my data change" step already covers changing values (`PAIR nS` each
  second, the range label). The map block reports a change when its dots, track or range change, the same test
  `screen_domain.cpp` uses today. Source strings follow 4b's pattern (filled into the runner's buffers at present). The
  builder reports the `.dram0.bss` change per task.
- **Map geometry.** `domr::radarGeom` is computed from the map rect alone, and its labels sit at offsets from that rect,
  so a movable block needs no change to `domr::`.
- **Existing actions.** `filter:located` and `go:<screen>` already exist (`ui/v2/nav.h`). `go:attune` works while
  Attune is still a classic screen. Back is unchanged.
- **Node count changes while paging.** The clamp stays where it is (`uieng::meshPage` / `meshNavigate`). The Mesh
  sources are built from the clamped page, as today.

## Left to the builder

- Exact field lists for `domain.rows` and any Domain header values, read from `domain_render.h`.
- Whether a `MESHDEMO` console command is needed for bench paging (fake nodes in RAM, like OMENSDEMO).
- Task split and order, following 4b's pattern (sources and actions first, then blocks, then the built-in files, then
  regress, then hardware).
