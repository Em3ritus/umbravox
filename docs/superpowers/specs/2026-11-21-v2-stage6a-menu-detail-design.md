# UMBRAVOX 2.0 stage 6a: Menu and Detail as engine screens (design)

Date: 2026-11-21. Status: **approved by the owner 2026-11-21** ("looks good"), with the author's pick on every owner decision below.
Written from the survey
(`private/agent/notes/stage6-survey.md`, main @ 3e43598); every call marked *(author's call)* is open to correction.
Parent spec: `docs/superpowers/specs/2026-11-19-v2-theme-engine-design.md`. Previous stage: 5
(`docs/superpowers/specs/2026-11-20-v2-stage5-mesh-domain-design.md`).

## Intent

After stage 5, four built-in screens still draw through a `classic` block: Menu, Detail, Attune, Aspect. Together they
are 3000-4300 new lines (survey §7), about twice stage 5, and stage 5's sessions already ran over the token target.
So the rest of the parent spec's old "stage 5" is split *(author's call, owner to confirm)*:

- **6a (this spec): Menu and Detail**, plus the mode-mask widening both 6a and 6b need. Read-mostly screens, one new
  block (`chart`).
- **6b: settings controls, Attune and Aspect** (slot sources, `settings:*`/`display:*` actions, a `touchpad` block).
- **6c: retire the classic block** (mostly deletions, the nav/loader/pixel tests rewritten, a format note). Short;
  folded into 6b if 6b finishes small.

As in 4b and 5, the built-in theme must look **pixel-identical to v1.4** and behave the same, and after the stage a theme
can move, resize and restyle every part of both screens.

## Goals

1. Menu is a block screen. Its six tiles are buttons with existing `go:` actions; brand and plain labels both work.
2. Detail is an engine screen (`"engine": "detail"`): header, three pages (BLE two), the client pager and the RSSI chart
   are blocks; BACK, MORE and the client arrows keep v1's behaviour.
3. The runner's mode mask is 64 bits, so 6a and 6b have room for their modes (6a adds 13, 6b about 25).
4. `menu.json` and `detail.json` are rewritten from blocks and render identically to v1.4 in `make -C sim regress` for
   every case under Testing.

## Non-goals

- Attune, Aspect, settings controls (6b); retiring the classic block (6c).
- Menu tile icons from a v1 layout pack (see Owner decisions, 1).
- New Detail behaviour (no new facts, no new pages). The Domain threat row and per-number Mesh sources stay deferred.
- The CYD v1 screens (`ui/screen_*.cpp`): untouched, 2.0 is Waveshare only.

## Anti-goals (a failure even if it works)

- Any pixel change on the built-in Menu or Detail, or on any screen already converted.
- Detail opened from a different place than v1, or BACK returning somewhere else (Codex/Domain scope and scroll kept).
- Scan getting slower: the "before" is measured on this stage's merge base (`docs/lessons.md` #20).
- A per-frame allocation or `snprintf` per block per frame (format once per present, as stage 5's `mpage`).

## Constraints

- Mode mask: `static_assert(M_N <= 16)` (`ui/v2/data.h:74`), M_N is 12 today. Blocks hold one `uint8_t` mode index
  each (`ui/v2/theme.h:85`), so widening costs only the mask, not per-block RAM. The mask is passed through
  `draw.h`, `draw.cpp:432`, `compose.h:67` and `runner.h:153-156, 373, 587`; all of them widen.
- `MAX_TAPS` 22 per screen; the classic body hits for Menu/Detail go away when their classics do (survey §4.8): every tap
  must be re-made by a block, and none registered twice.
- RAM: report `.dram0.bss` against 94768 and boot heap_min against 47684 B (stage 5 numbers).
- Speed: each screen timed alone on the board, v2 no slower than v1 (stage 5 recipe); Scan median draw ~12-14 ms, the
  ~14 ms line not crossed; host `make -C sim bench` PASS.

## How the screens work today (for the builder)

- **Menu:** `ui/menu_render.h:52-77`, layout `uieng::menu` (`layout_engine.h:462-488`). Six tiles 3x2 (480 wide), gap 6,
  panel + EDGE frame, centred label (fit to w-12, scale up to 2, TEXT) and a DIM description 10 px below. Labels brand /
  plain (`menu_render.h:29-33`, `set.labels`). Taps: Nav to Echoes, Mesh, Omens, Files, Attune, Aspect. The built-in
  `menu.json` already adds a THEMES button. Survey §1.4.
- **Detail:** `ui/detail_render.h:73-192`, layout `uieng::detail` (`layout_engine.h:738-770`). BACK, MORE + page label,
  header (name, address, band/channel in band colour, dBm), page 0 (auth/cipher/location/seen/threat), page 1 (seven fact
  lines), page 2 Wi-Fi only (clients: heading, up to 2 cards, prev/next, counts), RSSI chart on pages 0-1, `GONE` when the
  device is gone. Entry from Codex/Domain rows and threat opens; the router records the origin. Survey §1.3, §6.

## Approaches considered

The same choice as stage 5, which the owner settled there (approach A, firmware words the text):

- **A. Firmware words the text, the theme places and styles it** *(recommended, as stage 5)*. Detail publishes ~25
  value/para sources already worded by today's `detr::` code, plus modes for page and state. Pixel identity is cheap
  (the same words, the same fit), and the theme still controls every place, size, font and colour.
- **B. Per-field sources** (raw numbers, the theme formats them). Needs template features 2.0 does not have yet
  (number formats, conditional words such as NOT REPORTED); the same reason stage 5 deferred B for Mesh.
- **C. Keep Detail as one big `detail` block** (like the map block). Smallest, but a theme could not move the parts,
  which is the point of 2.0.

A is the pick; names are chosen so B can sit next to them later (`detail.raw.*` reserved, unused).

## The design

### Mode mask (prerequisite)

The mode mask becomes `uint64_t` everywhere it is passed (see Constraints); `static_assert(M_N <= 64)`. 32 bits would
not be enough: 12 today + 13 in 6a + about 25 in 6b. No format change. A test pins that a mode past bit 31 shows and
hides a block (RED before the widening).

### Menu (`"engine": "menu"`)

- Six `button` blocks at the v1 tile rects, `go:echoes|mesh|omens|files|attune|aspect` (all exist; `moveTo` makes the
  v1 Nav). Each tile's label and description are `text` blocks inside a `group`, centred as v1 (no icon: a constant
  `text_y` per row from the line heights).
- Two new modes, `labels.brand` and `labels.plain` (exactly one is on, from `set.labels`). Each tile has two label
  texts, one under each mode. Two modes rather than a new `when_not` key *(author's call)*: no format change, one more
  bit. Descriptions are the same in both modes, so they carry no `when`.
- An engine screen because the loader allows a mode only on its engine screen (`loader.cpp:196-198`, `data.h:84`). The
  label mode is new data: the device adds `labels` (plain or brand, from `set.labels`) to the runner's context
  (`v2ctx::Context` or `Ctx`), filled where `project.h` `menu()` reads it today. The loader's reachability rule keeps
  working (the six `go:` edges replace the classic edges).

### Detail (`"engine": "detail"`)

Sources (worded by today's `detr::` code, formatted once per present):

| Source | Kind | Contents |
|---|---|---|
| `detail.name` | value | SSID, `<HIDDEN>`, or BLE name (title role, as v1's `ROLE_TITLE`) |
| `detail.addr` | value | `BSSID aa:bb:..` / `ADDR aa:bb:..` |
| `detail.band` | value | `2.4GHZ CH6` / `BLE`, ink = band colour (reuse Codex's band ink) |
| `detail.rssi` | value | `-61 dBm` |
| `detail.page` | value | `1/3` (BLE `1/2`) |
| `detail.auth`, `detail.cipher` | value | as v1, tone warn when open |
| `detail.where0`, `detail.where1` | value | `HEARD HERE / BEST -n dBm` (DIM) and coordinates (TEXT), or the no-location pair |
| `detail.seen` | value | `FIRST x AGO / LAST y AGO` |
| `detail.threat`, `detail.why` | value | name + level (tone by confidence, as Omens' conf ink), why line (DIM); or `NO SIGNATURE MATCH` |
| `detail.fact0` .. `detail.fact6` | value | the seven fact lines, each clipped and fitted as v1 (row 0 BRIGHT by its block's ink) |
| `detail.clients.head`, `.range`, `.drops` | value | heading, `a-b / N OBSERVED`, `QDROP x / EVICT y` (warn if nonzero) |
| `detail.clients` | list | up to 2 rows (3 lines each) on 4a's list block, no `open` |

One value block per line wherever v1 changes ink or fit per line: `para` has one ink and one fit per block, so it
cannot reproduce those lines. The builder confirms the list against `detail_render.h`.

Scene: `Scenes` gains `detail` (a `detr::DetailScene` snapshot, as `mesh`/`domain`), set only on the Detail screen.
The page and the client offset stay where v1 keeps them (`nav.detailPage`, `clientOffset`); the actions emit v1's
`DetailPage` / `ClientPage` hits and the runner never owns that state.

Band colour: a new ink name `band` on the Detail screen resolves to the device's band colour (`domr::bandColor`), used
by `detail.band`'s block and the chart.

Modes: `detail.gone`, `detail.page0`, `detail.page1`, `detail.page2` (exactly one is on when not gone), `detail.ble`,
`detail.located`; for page 2, `detail.clients.unavailable`, `detail.clients.none`, `detail.clients.drops` (the counts
line warn), `detail.clients.prev`, `detail.clients.next` (on when that arrow can page; the arrow buttons use them as v1
draws and gates them, which the builder reads from `detail_render.h` and `layout_engine.h:762-770`). Eleven bits; with
Menu's two, M_N becomes 25.

Actions: `detail:more` (DetailPage), `client:prev`, `client:next` (ClientPage -1/+1), allowed only on the Detail
engine screen. `back` keeps emitting v1 `Back` on Detail, re-keyed from "classic detail" to "engine detail"
(`runner.h:442`, `:421`, `loader.cpp:806` keep their meaning).

`chart` block (new type): draws the RSSI history in its rect with the code lifted from `detail_render.h:171-190` into a
shared function (as `domr::drawMap`): reference lines at -50/-75, bars, last-sample marker, `NO HISTORY`, the step quirk
kept. Settings: inks only. Allowed on the Detail engine screen only in 6a *(author's call: a Codex or Scan chart later
needs a per-screen history source)*. Size limit: at least 16 px high (v1's narrow chart) and inside the body; the built-in chart is 44 px
(`layout_engine.h:745`, 480 wide).

Clipping: v1 clips fact and client lines to (w-6)/6 chars with `...`; if `para`'s `fit` cannot reproduce it, add a
`clip` key to para *(author's call)*.

### Built-in theme

`menu.json` and `detail.json` become block files at v1's rects (`uieng::menu`, `uieng::detail` at 480x320) plus
`{"include": "bars"}`; the THEMES button stays on the menu. `builtin_theme.inc` regenerated. The blocks-demo example's
`menu.json` and `detail.json` move to blocks too, so the hand check exercises them.

### Testing

- Mask: a block under a mode past bit 15 (RED before the widening).
- Loader: new sources, modes, actions and `chart` accepted; detail actions off Detail refused; chart rect out of
  limits refused; unknown `detail.*` refused.
- Render vs v1.4 (whole panel, all palettes, as `mesh_matches_v1`): Menu brand and plain; Detail Wi-Fi pages 0/1/2,
  BLE pages 0/1, GONE, open auth, located and not, threat HIGH/MED/LOW and none, no history and full history (28),
  clients none/unavailable/1/2/paged, drops nonzero. New regress images are added on purpose and listed.
- Navigation: Codex row -> Detail -> BACK returns with scope and scroll; Domain row and threat open the same way;
  MORE cycles 3 (BLE 2); client arrows page and stop at the ends; every Menu tile lands on its screen.
- Speed and hardware: bench, bootprobe, `.dram0.bss`, heap_min, Menu and Detail timed alone (v1 vs v2), Scan
  `draw_avg` and `[eng]` against the merge base.
- Owner hand checks: Menu both label modes (ASPECT LABELS), open Detail from Codex and Domain, MORE, client pages on a
  busy AP, BACK.

## Answers from the builder check (2026-11-21)

A fresh reader raised six questions (`private/agent/notes/stage6a-builder-check.md`), all settled above as author's
calls: the label mode's source (device context), Menu as an engine screen (the mode rule), one value block per line
(para's single ink), the Detail scene and who owns page state, the chart's limits and the `band` ink, and the client
page modes. It also found the mask is passed in more places than the runner, and with 6b's modes 32 bits is too few:
the mask is 64 bits.

## Owner decisions (approved 2026-11-21: the author's pick in each)

1. **Split 6a / 6b / 6c** as above, or one stage 6? Pick: split (size, token budget).
2. **Menu icons from a v1 layout pack:** v1 shows a tile icon only when a pack supplies one. Pick: not in v2 (a v2 theme
   that wants icons uses `picture` blocks); a v1 pack's icons keep showing only on v1 chrome. Alternative: a
   `menu.icon<i>` picture source.
3. For 6b/6c, recorded now so they are not lost: (a) delete the dead halves of Attune (knob rows) and Aspect (dial
   preview) that the device never draws (survey §0)? Pick: delete in 6c with their tests. (b) A format-2 SD theme that
   still has a `classic` block after 6c: refuse with a one-line reason (falls back to built-in), or accept as a no-op?
   Pick: refuse, with a clear message; the owner's own packs are checked first. (c) May a theme move/resize Aspect's
   touch-test pad? Pick: yes, the block reports its rect to the adapter. (d) Attune/Aspect use slot sources (approach A).

## Left to the builder

- Exact rects, inks and y values from `menu_render.h` / `detail_render.h`, matched to v1.
- The final Detail source list (merge or split rows for pixel identity), recorded in the plan's first task.
- How the label flag reaches the runner (`v2ctx::Context` or `Ctx`).
