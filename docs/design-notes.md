# UMBRAVOX — design notes

> This is the engineering journal: the measurements, trade-offs and traps
> behind the build, kept in the order they were learned. For a plain
> description of what the project is, start with the [README](../README.md).
> Some status notes below ("Not done yet", capture "is not written anywhere
> yet") are historical and have since been overtaken — treat this as a record
> of *why* things are the way they are, not a current feature list.

A dark-technomancer UI for a dual-band wardriver on the **RockBase NM-CYD-C5**
(ESP32-C5, 2.8" 320x240 ST7789, XPT2046 touch).

Two targets, one copy of the UI:

```
cd sim && make && ./umbravox out.png     # PC: renders a frame to PNG
pio run -e nm-cyd-c5 -t upload            # device: the same screen on glass
```

The simulator came first on purpose. The look is the risky part, and iterating
on it over USB reflashes is how this kind of project dies.

**GPS, WiFi and BLE capture are all live.** Nothing on the screen is invented
any more. What is missing is the other end: none of it is written anywhere
yet, so there is no WiGLE CSV and nothing to upload.

Measured on the board (ESP32-C5 rev 1.0, 1 core, 16MB flash):

```
draw   6 ms    the whole canvas, every frame
blit   7 ms    2 rects, 6689 of 19200 px      (35 ms before dirty rects)
heap   flat over 6060 frames, WiFi + BLE + GPS all running
RAM    34.5% -- 113,108 of 327,680 bytes  (111,052 before the second theme)
Flash  49.1% -- 1,544,642 bytes           (1,535,510 before the second theme)
PSRAM  8 MB, holding the dedup tables
```

The draw and blit figures above predate the BAPH0MAU5 theme and have not been
re-measured. The RAM figure was 28.3% (92,676 bytes) when first recorded; the
tree had already grown to 111,052 bytes before the theme work, which itself
cost 2,056 bytes of RAM and 9,132 of flash.

### PSRAM

The board carries 8 MB that the `esp32-c5-devkitc-1` board definition does
not assume, so it needs `-DBOARD_HAS_PSRAM`. The dedup tables are the natural
tenant: touched once per packet, never in the draw path, so the extra latency
of external RAM costs nothing that matters. **32768 WiFi slots and 4096 BLE
slots** (8192 WiFi at the time of the measurements below), against 512 each
when they lived in internal RAM. The session rolls over to a new log file and
clears the table at 20,000 APs (2,600 BLE), so the WiFi table stays under
about 65% full.

Turning it on paid twice over. Moving the tables out freed internal RAM
(35.8% -> 28.3%, with free heap going 45 KB -> 87 KB), and **the blit dropped
from 12 ms to 7 ms** -- more internal DMA-capable memory left for
Arduino_GFX's transfer buffer. That second one was not planned.

![UMBRAVOX](umbravox.png)

## Why it is built this way

**160x120, blitted 1:2 to the panel.** The framebuffer is 38,400 bytes, which
fits in the C5's internal SRAM instead of PSRAM. This matters more than it
looks: the C5 is **single core**, so packet capture and drawing share one CPU
and every redraw costs captures. A small buffer and a dumb blit is what makes
a frame affordable. The chunky pixel look is a side effect of that decision
rather than a style applied on top of it.

**The seam is a plain struct.** `ui/model.h` is everything a screen may know.
A screen gets a `State` and draws it -- no WiFi handles, no SD handles, no
globals. On the device a collector fills that struct once per frame; here
`sim/main_sim.cpp` fills it with invented numbers. Same code either side, so
the art cannot drift from what the device draws.

**No libraries anywhere.** `g++` and `make`. PNGs are written directly using
deflate's "stored" block type, so the files are larger than a real encoder
would make them and nothing has to be installed. The font is a hand-authored
5x7 all-caps face in `ui/font5x7.cpp` -- all-caps because a technomancer
console has no lowercase and it halves the glyph table. The 16 ring marks in
`ui/runes.cpp` are invented geometry, not transcribed from Enochian, Theban or
any other alphabet with a claimed meaning; they answer to reading as
deliberate at 5 pixels and tiling evenly, and to nothing else.

**Chrome is violet, ceremony is bone, and cyan is data only.** The palette's
organising rule: the cold instrument cyan survives as `ICE`, and `ICE` is only
ever a 5 GHz reading. Nothing structural is cyan. That single move is most of
what separates a summoning circle from a dashboard. `AMBER` and `RED` are
reserved for status and never used for data, so an alert always means
something.

## Screens

**UMBRAVOX** is the live view; **CODEX** is the register of what has been
found. Navigation is by **tapping a tile**, not swiping -- each tile opens the
codex filtered to what that tile counts, which is the obvious meaning of
tapping a number. The mark at the top-left of the header becomes a back arrow
on the codex, in the same place, so the eye does not have to hunt for it.

Swipe navigation was built first and replaced: it is invisible until you
already know it is there, and on a 2.8" panel a diagonal swipe fights the
scroll.

![codex](codex.png)

Codex rows: band stripe, SSID (`<HIDDEN>` is a finding, not a blank), a
four-block signal meter, and channel -- or `BLE` for advertisers, which have
no channel. BLE rows are named by the **last three octets** of the address,
because BLE addresses are frequently randomised and the OUI is often
meaningless.

Two details that cost a round trip each:

- **Scroll was inverted and far too fast.** The speed was a unit bug:
  pixels of finger travel were subtracted straight from a *row* index, so one
  pixel moved the list a whole row. It now accumulates finger pixels and
  advances one row per row-height.
- `ui/layout.h` exists because the code that *draws* a tile and the code that
  decides whether a finger *landed* on it must agree. Two private copies drift
  the first time a row moves.

### Alerts

![alert](alert.png)

The card **materialises** rather than appearing:

![sequence](alert-sequence.png)

1. **The strike** -- the heptagram slams down oversized and contracts onto the
   card, through a wash of the confidence colour (~90 ms).
2. **The ward closes** -- the border traces itself from top-centre, both
   directions at once, and a seal flares where the two ends meet (~300 ms).
3. **The name surfaces out of runes**, left to right, ~55 ms a character. The
   first version scrambled through `#$%&*+/` and read as a terminal with a bad
   connection; runes read as a thing being *named*.
4. **It holds by candlelight** -- the inner border wanders rather than
   breathing on a sine wave, and eight runes walk the perimeter as
   inscription.

The same `{7/3}` heptagram the dial is inscribed with stays faint behind the
card, so the ward is part of the same working rather than separate chrome.
Supporting detail (vendor, MAC, confidence) arrives only after the name
settles, so the eye reads the threat first.

Cost is 26 ms on the worst animating frame against 18 ms steady -- all of it
blit, since the whole card goes out each frame while it moves. The clock
restarts only when the alert is a genuinely *different* device, so parking
next to one camera holds a steady card instead of strobing.

Signature matching lives in `ui/signatures.h` -- pure logic, no hardware, so
`sim/test_signatures.cpp` exercises it on the host. WiFi evidence is the OUI
and the SSID; BLE evidence is the 16-bit service UUID and the SIG company
identifier, read straight out of the advertisement.

**The hard part is not matching, it is not over-matching.** A MAC prefix
identifies whoever registered the block with the IEEE, which for most of this
hardware is the chip vendor rather than the product vendor -- a camera built
on an ESP32 shares its OUI with every hobby board on earth. So every signature
carries its own confidence, and ALERT is a floor on it. The card's colour is
the *confidence*, not the threat: a LOW-confidence hit on something alarming
is still a guess and should not look like a certainty.

Half the test suite is cases that must **not** fire -- an ordinary SSID, a
hidden network, a bare Apple company ID. A matcher that alerts on every
passing phone is worse than none, because it teaches you to dismiss it.

**125 signatures**, ported from SquachWatch-CYD (GPL-3.0, see NOTICE): 97 OUI
prefixes, 14 BLE service UUIDs, 7 SSID prefixes and 7 company identifiers,
covering Flock, Axon, ALPR, cameras and Ring, Meta and Snap glasses, AirTag /
Tile / SmartTag / Find My, skimmers, Remote ID drones, gunshot detectors and
pentest hardware.

The confidence column is why this was worth porting rather than rebuilding.
**Of the 97 OUI rows, 60 are LOW** -- and they are not mistakes. Flock really
does build on ESP32, so an Espressif prefix really is evidence; it is just
evidence shared with every dev board on earth. That research is the part that
takes the time, and it is what the ALERT floor exists to act on.

A test in `sim/test_signatures.cpp` demonstrates this by accident and is kept
on purpose. Its first version used `24:0A:C4` as an "arbitrary" MAC for the
must-not-fire cases -- which is an Espressif block, and therefore sits in the
Flock list. The test reproduced the exact false positive the grading exists
for, so it now asserts the behaviour instead: that prefix reports FLOCK, at
LOW, and a MED floor hides it.

Two notes for anyone extending it:

- **BLE advertisements are parsed by hand**, walking the length-prefixed AD
  structures in the raw payload. The library's `getManufacturerData()` and
  `getServiceUUID()` accessors allocate, and with `shouldParse` on they leaked
  ~17 bytes per advert -- the device ran out of heap and rebooted roughly
  every 45 seconds. The raw payload costs nothing. Watch the heap in the
  status line after touching this.
- The alert **fades rather than latches**, so a card on the glass means the
  thing is still in range.

### ASPECT

What the instrument looks like, as opposed to how it captures. It is a
separate screen, reached from the grimoire, because ATTUNE is full: `ui/layout.h`
documents seven rows as its ceiling and all seven are used.

Three pickers, each a label with a `-` and `+`:

| | choices | effect |
|---|---|---|
| THEME | UMBRAVOX / BAPH0MAU5 / COSMIC MUFFIN | the palette, the dial geometry and the centrepiece |
| SWEEP | RADAR / GAZE / PULSE / STAR / CANDLE / GALAXY / ORBIT / STARFALL / PULSAR / COMET / AURORA | how the dial searches the field |
| ALERT | WARD · SUMMONED · SUPERNOVA / VORTEX / COMET / LOCK-ON | the alert rite (see below) |

Above them is a **live preview**: it calls the real dial code with the radii
scaled down to a 24px bound, rather than drawing a picture of a dial. A
picture would drift from the dial it describes. FACE is a fixed bitmap and does
not scale, so on BAPH0MAU5 the preview crops the seal to its middle -- horns and
eyes -- which is a window onto the dial rather than a defect.

The sweeps a theme offers are part of the theme: GAZE (two beams from the
seal's eyes) exists only on BAPH0MAU5. Changing theme to one that does not
offer the current sweep resets it to RADAR rather than keeping a preference
that would draw nothing meaningful. The six **cosmic sweeps** (GALAXY, ORBIT,
STARFALL, PULSAR, COMET, AURORA) are drawn entirely from `pal::` colours, so
every theme offers them in its own palette. PULSAR finds by distance on the
pulse's ring; GALAXY, ORBIT and COMET find by bearing like the radar; STARFALL
and AURORA are washes that light nothing.

**Alerts are per theme.** UMBRAVOX traces a ward and BAPH0MAU5 summons; those
are fixed, and the ALERT row names them with its buttons dimmed. Only COSMIC
MUFFIN has a choice -- Supernova, Vortex, Comet Strike or Lock-On -- stored as
`Settings.alertStyle`. Confidence still owns the card's border colour in every
rite.

**Theme alert cards and effects (plan 5a).** A layout theme may move and size each level's card, give it a font and
play a picture in place of the rite; the CYD engine build shows the takeover too. Effects (flash, pulse, shake) are a
post-process on a piece's rect: the scene is composed, the effect rewrites that rect's pixels, then the card is drawn
on top, so no piece's drawing code knows about effects and an effect can never cover the card. The cost is bounded by
the loader (at most 4 pieces on the Waveshare, 2 on the CYD) and by the presenter, which repaints only the effect
rects each alert frame; a shake reads its whole row span, so any dirty region touching a shaking piece is widened to
its columns. The edge colour and its contrast rule are the card's, so an effect cannot make the alert less readable.

**COSMIC MUFFIN** is the third theme: a neon deep-space palette, and a
centrepiece that is a full-colour bitmap rather than a drawn figure or a
4-level ramp. `tools/gen_muffin.py` crops the committed pixel art in
`ui/art/cosmic-muffin-src.png`, BOX-downsamples it to 72×72, quantises to 16
colours and writes `ui/muffin.h`; `drawMuffin()` scales it to the dial and
masks it to the circle, applying the same lift the seal uses so the candle and
pulse can light it. The muffin has no eyes, so it does not offer the gaze. The
ASPECT row abbreviates it to COSMIC; the scan masthead carries the full name.

**The candle is deliberately subtle.** It has no beam: the circle is lit from
the middle by a guttering flame, and the rings and the seal's brightness
flicker together, a few percent at a time. Contacts are simply there to be seen
rather than found. If it looks almost still next to the others, that is the
design, not a stalled animation.

### Theme packs

Reference for users: [theme-packs.md](theme-packs.md). The design reasons:

**Data only.** A pack is `theme.json` plus an optional `emblem.bin`. The parser
(`ui/themepack.cpp`) is allocation-free and bounded: it reads no string escapes (so
name, header and author cannot hold a quote or backslash), rejects duplicate keys,
ignores unknown ones, and has a host test with a mutation fuzz loop under ASan.
`format` and the ignored unknown keys are the only forward-compatibility provision;
there are no scripting hooks.

**Pack rows.** Packs fill a small RAM table appended after the `constexpr` built-in
rows; the theme count is dynamic in stepping and clamping. The selection is saved by
name, not by index, so adding or removing other packs cannot change what is selected.
A pack's four shading-ramp colours are fixed (`void, edge, dim, bright`); only the
seal reads the ramp.

**Motif and emblem drawing.** The muffin is just an emblem: one routine draws the
indexed-colour picture for the built-in muffin and for packs. Every alert rite draws
the active theme's motif where it needs a picture of the theme: the emblem blit (with
the rite's brightness lift) for an `emblem` theme, a heptagram stroke in the rite's
colour for a `heptagram` theme. That makes every centrepiece/alert pair defined. The
Baphomet seal and the Gaze and Summon rites are withheld from packs.

**Contrast rule.** Contrast is enforced where a colour is used as an alert edge, not
by rewriting palette roles. When `drawAlert` picks the confidence edge, it checks the
colour against `void` and `panel`; below 3:1 (`MIN_EDGE_CONTRAST_X10` = 30) a fixed
safe colour (constants, not derived from the pack) is drawn instead. The status roles
`amber` and `red` are replaced outright when they fail, with a log line. The pack still
loads. Built-in themes pass, so their renders are byte-identical. Themes choose how an
alert looks, never whether it shows.

**Boot-loop guard.** Before a pack is parsed the loader records `folder:size` in NVS
("loading") and clears it afterwards. At boot a surviving record is folded into a
persistent bad-pack list, and any listed folder at that size is skipped and logged. One
in-flight record is not enough: with two crashing packs the board would alternate
between them forever, so every crashed pack goes into the list. Entries are pruned when
the folder is gone or its size changed, so an edited pack gets another try. The list is
capped at the 32 examined folders.

**All admitted emblems stay resident.** The first design loaded an emblem only for the
selected pack. The shipped one keeps every admitted emblem (at most 8 x 9.5 KB = 76 KB)
in PSRAM from boot, because PSRAM has about 7 MB free, and it avoids a load callback
inside the shared UI code. `pal::addPack` stores the emblem pointer once, so those
buffers must stay alive.

**Skipped packs on ASPECT.** The count is drawn as `N SKIPPED` left of the dial preview
and `DIAG LOG` right of it. No full-width strip exists without shrinking the preview
radius to about 16.

**The preview is the real code.** The designer's preview is the device's own `ui/`
drawing code compiled to WebAssembly (`web/designer/wasm/bridge.cpp` plus the
simulator's source list, built by `tools/build-designer-wasm.sh` with the emscripten
version pinned in `tools/emsdk-version.txt`). A separate re-implementation would drift,
so a test compares its output with the simulator's for the same theme and frame. The
page and its tests are in `web/designer/`; Pages builds and publishes it.

### ATTUNE

![attune](attune.png)

| | range | effect |
| --- | --- | --- |
| ALERT | LOW / MED / HIGH / OFF | minimum confidence that may interrupt |
| BRIGHT | 1-100% | backlight PWM |
| DWELL | 100-600 ms | time parked per channel |
| BLE | 0-100% | share of the radio BLE may take; 0 gives it all to WiFi |
| BANDS | both / 2.4 / 5 GHz | narrows the hop cycle |
| IDLE | NEVER / 15S..5M with DIM, OFF or ANIM | what the panel does after no touch |
| RESET: PAGE 1/2 | | flips between the two settings pages (the same last row on both) |
| RESET: CLEAR | | wipes both dedup tables and every counter |
| *page 2:* AUTO LOG | OFF / ON | starts a session by itself once the GPS fix has held 5 s (`device/autolog.h`); a manual STOP holds it off until the next boot, or until it is turned OFF and ON; each start writes `log: auto-started on GPS fix` to `/diag.log` |
| *page 2:* FILES | OPEN | opens the FILES screen (below) |

Page 1 is the original six knobs; page 2 holds AUTO LOG and FILES and has four rows
free. The pager sits in the RESET row so it never moves under the finger, 18 px
clear of CLEAR.

Three of these are the trade-offs that were *measured* rather than guessed,
which is why they are knobs at all.

**DWELL shows its cycle time**, not just its own value: `600MS (13S)`. The
dwell is the mechanism, but the full sweep is what you feel -- at 600 ms
across 21 channels a given channel is revisited every 13 seconds, and the
spectrum goes stale. Showing only the dwell hides the consequence, and the
number moves with BANDS too, since 5 GHz-only visits 8 channels rather than
21.

**Brightness steps from a table** (`1, 3, 5, 10, 20 ... 100`) rather than a
fixed step, because 10% turned out to be comfortably readable -- the useful
range keeps going below where a 10-point step can reach.

Settings **are persisted**: `device/prefs.cpp` keeps each one under its own NVS key
and saves a few seconds after the last change, so a reboot comes back as it was left.
An absent key (a fresh board, or one flashed over older firmware) reads as the default.

`docs/attune.png` shows page 1 and is rendered by the simulator (no separate script):
`sim/umbravox docs/attune.png --screen attune --scale 4`. Re-render it whenever the
settings screen changes. Page 2 (AUTO LOG, SCROLLS, ORIENT) is not pictured here.

### FILES

Reached from ATTUNE page 2 (the grimoire's 3x3 grid is full). On-brand the screen is
called SCROLLS; plain labels call it FILES. It lists the owner's session logs on the
card, `/WD-*.csv` in any case, and nothing else: `diag.log`, `perf.csv` and `/themes`
are neither shown nor deletable here. "Is it a log" and "may it be deleted" are the
serial `SDDEL`'s own policy functions (`sdcmd::sessionFile` / `sdcmd::delPolicy`,
wrapped by `device/filescan.h`), so the screen and the console cannot disagree.

- **Rows**, newest first, five at a time, drag to scroll: date and time from the name
  (`2026-01-27 15:30`), or the dateless name (`WD-0012`), and the size. Dated names
  sort by their stamp and come before dateless ones (which have no clock), those by
  number. The newest 64 are kept; the count line says `64/80 LOGS` when there are
  more. The count line's right end is the total size of the logs found (`3.1G`, or
  `3.1G+` when the walk was bounded), and the header shows the card's capacity
  (`28G CARD`, from its CSD register as read at mount). There is no free-space figure
  (see Cost). An empty card reads `NO LOGS`, a missing or pulled one `NO CARD`.
- **REC** marks the file the logging session is writing. Selecting it shows `LOGGING`
  and a disabled `IN USE` button: it cannot be deleted, and no confirmation opens.
- **Delete**: tap a row, then DELETE. A card asks `DELETE THIS LOG?` with the date,
  size and `CANNOT UNDO`. NO is the default: the large button, where the DELETE tap
  already was, and any tap but YES cancels. YES is small and far left. Every tap in
  the first 400 ms is ignored, so a bounce can neither confirm nor cancel. The card
  cancels itself after 10 s, on back, on any rescan, and if the file becomes the
  session. The device deletes by name after re-checking the policy against the live
  session, rescans, shows `DELETED` or `FAILED` for 2 s, and writes
  `files: deleted /WD-....csv (N bytes) from the screen` to `/diag.log`.
- **Cost**: the list is rebuilt only on opening, after a delete, and when the
  session's file changes while the screen is up: one root walk on the loop task,
  bounded at 512 entries or 1 s; a bounded walk reads `LIST INCOMPLETE`. Nothing in
  the firmware asks for free space: FatFs's free count (`f_getfree`, behind
  `SD.usedBytes()`/`totalBytes()`) scanned the whole FAT for 8.4 s on the 28.9 GB test
  card, blocking the loop and the SD volume. Capture
  runs in the radio callbacks meanwhile and the GPS UART buffers 2 s.
- The confirm shows the time to the second; row labels are cut to 16 characters so
  they never reach REC; the footer's START/STOP control is drawn DIM and is inert on
  this screen. Deleting follows SDDEL's sequence (policy, exists, not a directory,
  remove).

All of the screen's state (selection, scroll, the confirm and its timers, the bounce
guard, the protected row) is pure `ui/files.cpp`, tested by `sim/test_files.cpp`;
`sim/umbravox --screen files --files N --scroll S --selected K --active K --confirm
--nocard --result 1|2 --partial` renders any of it.

## What the scan screen shows

| | |
|---|---|
| **Tiles** | WiFi total, 5 GHz subset, BLE. The stripe colour on each tile is the same colour that band's contacts use on the dial, so the tiles double as the dial's key. |
| **Circle** | Three bounds: the inner field where contacts live, the band the runes walk, and the outer bound. (The radii and the figure belong to the active theme; this table describes UMBRAVOX, and BAPH0MAU5 is covered under ASPECT.) Inscribed inside is a {7/3} heptagram -- seven points, each joined to the one three along. It is drawn deliberately faint: the figure should read as *inscribed*, not lit, because the contacts are the only thing on the dial that is data. |
| **Runes** | On UMBRAVOX, sixteen marks walking the band, slowly and against the sweep. Those near the beam catch the light and those away from it fall back, so the ring reads as consecrated rather than as a flat border. |
| **Field** | Radius is RSSI -- the `-90` labels the outer ring. **Angle is not a bearing.** There is no magnetometer, and RSSI alone cannot give direction. The intent is a stable hash of the BSSID, so a given AP sits in the same spot for the whole drive and you can watch the field move as you drive. (The hash is keyed per boot, so the spot changes from one boot to the next.) |
| **Sweep** | Cosmetic, but it earns its place: with the radar, a contact's fade is driven by how long since the beam crossed it, which on the device is just `millis()` since last seen. (The candle draws no beam, so nothing is ever just crossed; contacts there are simply present.) Stale contacts decay so the dial does not silt up. |
| **Spectrum** | 13 bars for 2.4 GHz, 8 for the 5 GHz subset we hop, split by a gap. The parked channel is drawn bright with a tick above it. It carries no node count (the old one-digit marker read `9N` for 12 nodes); the footer does. |
| **Footer** | `FIXED` or `NO GPS` on the left; then the mesh node count (a three-node glyph and up to `99`; `N12` with plain labels), DIM at none and green once a node is live, home screen only; on the right the logging control: `START` (not logging; tap to start), `STOP` (logging; tap to stop) or `NO CARD`, beside a dot that is filled red while logging. No satellite count, uptime or timer. |

There is **no battery gauge**: this board has no battery sensing, and a gauge
that cannot be measured is a number invented on the device's behalf. The
device also never borrows `demoState()` -- it builds a default `State` and
fills only what it can fill from a real source, so anything unimplemented
shows an honest default rather than whatever the simulator uses for a
screenshot.

## Layout

The block below is UMBRAVOX's. The dial geometry is per-theme: the radii
live in the theme table in `ui/palette.cpp`, and BAPH0MAU5 has a larger
circle and no spectrum strip.

```
0        HEADER   sigil - UMBRAVOX - band badge - battery
13 ..100 TILES    x2  w56     CIRCLE  x61 w97 h70
                                  field r22 - runes r26 - bound r31
                                SPECTRUM  x61 w97 h16  (y85)
103      FOOTER   FIXED/NO GPS - nodes - START/STOP/NO CARD
```

Screen geometry is named constants in `ui/layout.h`; the dial's radii are the
exception, held in the theme table in `ui/palette.cpp` because they differ per
theme. Magic numbers in a 160px layout are how screens drift a pixel and
nobody notices.

## Device build

```
platform  pioarduino 55.03.36   (stock espressif32 has no ESP32-C5 at all)
board     esp32-c5-devkitc-1
display   Arduino_GFX / Arduino_ST7789
```

### Mesh: Core and Nodes

More radios is the only real fix for the fundamental limit. One radio
sweeping 21 channels at 220 ms looks at any given channel once every 4.6
seconds, and a beacon on a channel you are not parked on is gone.

Transport is **ESP-NOW** -- no AP, no association. The catch that shapes
everything is that it sends and receives on whatever channel the radio is
currently parked on, so a sweeping Core and a sweeping Node would only hear
each other by coincidence. That is not a theory:

```
node sends 1 hello/sec; a SWEEPING core heard 0.04/sec  = 4%
```

One in twenty-one dwells, as predicted. So **the Core parks on the report
channel** whenever a node is present, and resumes sweeping 120 s after the
last one drops (a node is dropped after 75 s of silence: an idle node sends
nothing, and sweeping at once used to strand the nodes it had just lost). Channel 1 is one of the three that actually carry traffic, so the Core
is not idling there -- it becomes its full-time camper while also being
reachable.

With a coordinator the Core parks there only while the coordinator carries nodes.
If they all go (their power bank dies), the coordinator drops them after 75 s of
silence and the Core sweeps again: 10 s of sweep, carrying on where it left off,
then 4 s listening on channel 1, which hears at least one 2.5 s batch and keeps
the coordinator inside its 20 s timeout. It parks for good as soon as a batch
reports nodes. The header reads SWEEP throughout.

Nodes get everything else, split evenly. The 2.4 GHz run is listed first, so
with exactly two nodes the split lands on the band boundary, which is the
division that makes physical sense. A node handed a single channel is told to
**camp** rather than "sweep" a list of one.

Node findings are folded into the Core's own dedup table through the same
path as local sniffing (`cap::ingest`), so counts, the codex, the spectrum
and signature matching all see one merged picture. The spectrum in particular
becomes mesh-wide rather than a view of one radio.

Measured with one node, roughly 80 seconds:

```
core alone on ch1     1 AP known,     3 mgmt frames
core + 1 node        12 APs known, 1033 mgmt frames
node                 374 seen, 374 sent, 0 dropped
```

**Reports carry a sequence number and the Core counts the gaps.** That is
what turned an inferred loss rate into a measured one, and the measurement
disagreed with the inference: the link runs at **0% report loss**, with the
receive path rejecting nothing.

An earlier estimate of 13% came from differencing counters that had not been
reset together -- a node's totals against a Core's, sampled at different
moments and across a reboot. The broadcast-to-unicast change really did help
(59% -> 87%, measured consistently), but the residual gap was an artifact.
`MESHSTAT` on the console prints the receive-path accounting that settled it:

```
meshstat: callbacks=95  rejected: magic=0 ver=0 len=0 noslot=0  accepted=91
```

**The protocol carries a version and the Core complains about mismatches.**
Adding a field to a wire struct and reflashing only one side makes every
frame fail the length check, and both boards look healthy in isolation. That
cost a debugging session before the Core learned to say:

```
mesh: node A7:B4:54 speaks protocol v1, we speak v2 -- reflash it
```

Boot order: **start coordinators before nodes** -- a node already bound to
the CYD as its Core migrates to a coordinator only when it loses that Core.

Known limitation: the ESP-NOW mesh is unauthenticated (magic + version only),
so any radio in range can speak to it. Encryption is out of scope for now.

Two things worth knowing if you extend this:

- A node queues nothing before it is assigned. The first version buffered
  from boot, filled its 64-slot queue before any assignment arrived, and
  discarded 49% of everything it heard.
- The Core folds reports in **outside** its own lock. `cap::ingest` takes a
  different module's spinlock, and nesting two across modules is how a
  deadlock gets written.

### Performance log

`/perf.csv` on the CYD's card is one CSV row per 10 s, so a slowdown can be read
back from a file instead of watched over USB. Columns: `t_s` (uptime, restarts
at a boot), `dark` (screen off), `fps`, `draw_avg/max`, `blit_avg/max` (ms),
`gap_max` (the longest time between two loop iterations -- the UI stall),
`sd_max` (the longest SD write), `heap_free/min/blk` (free, low-water mark,
largest block -- a shrinking block against steady free heap is fragmentation),
`psram_free`, `stack_free`, `wifi_fps`, `ble_aps`, `wifi_n`, `ble_n`, `tbl_pct`
(dedup table fill), `nodes`, `rep_s`, `loss_pct`, `camp`, `fix`, `theme`, `sweep`,
`rec`, `coords`, `coord_nodes`. `nodes` and `rep_s` are only the nodes that report to
the handheld itself; while a coordinator carries the cluster they read 0 and the
cluster is in `coords` (live coordinators) and `coord_nodes` (the nodes they carry).

The board is single-core, so a write stalls the loop: rows are held in RAM and
appended three at a time (one ~20 ms stall per 30 s, and `sd_max` shows it, so
the logger's own cost is in the log). The price is that a crash can lose up to
the last 30 s of rows; the diag log still records the reset reason. The file
rotates at 1 MiB (~19 h of rows). `tools/perf_report.py` summarises one or more
files and lists what looks worth tuning; `PERF` over the console prints the
current file.

**What it found first.** Draw time doubled (7 -> 15 ms, 46 -> 34 fps) about 53 s
after every boot. The cause was not load: the C5 has no FPU, so `sinf`/`cosf` are
software, and newlib's fast path only covers arguments up to ~201 rad. Animation
phases taken from the frame counter grow without bound, so the sweeps (dozens of
trig calls a frame) fell onto the slow reduction path after a minute -- and the
older themes' rune ring and star sweep would have after a few minutes more.
`ui/trigwrap.h` reduces a phase to one turn first, and `sim/test_trig.cpp` runs
every sweep, theme and alert at up to a week of frame counts through an auditing
shim and fails if any trig call is handed more than 200 rad.

### Mesh: network enrolment

Every frame carries a network id, and a board only talks to boards on the same
one, so neighbouring setups never cross-talk. The id is set over the air from
the CYD's MESH screen (or the console):

- **ENROLL** mints a random private id if the CYD is still open, then invites
  for 60 s. Only an *open* board adopts an invite -- a board already on a net
  ignores it, so a neighbour cannot take your nodes.
- **RESET** (`NETRESET`) tells boards on the CYD's net to go open.

Two things about delivery matter, and both were learned the hard way:

- **Boards listen for tens of milliseconds per cycle**, and unassigned boards
  wait on the report channel (1). So during any window the CYD parks on channel
  1 and transmits every 25 ms; a once-a-second broadcast from a sweeping Core
  only landed by luck, and never reached a board behind a coordinator.
- **A reset must not abandon a net while boards are still on it.** The CYD
  stays on the old net until no board has answered for 8 s (minimum 15 s, hard
  cap 120 s), because a board that missed the command -- one behind a
  coordinator falls back to the CYD after ~16 s -- needs to hear it then. Once
  the CYD leaves, an invite cannot reach that board: it only moves *open*
  boards. If the cap is hit with boards still answering, the diag log says so
  (`WARN reset gave up ... NETSET <old>`).

**Recovery:** `NETSET <id>` puts the CYD on a known net (0 = open). The net a
reset left is in `/diag.log` (`enroll reset begins, network N`), so
`NETSET N` followed by `NETRESET` goes back for a stranded board.

### Capture

Promiscuous sniffing of management frames (beacons and probe responses) across
both bands, deduplicated by BSSID. Confirmed on hardware: **13/13 channels on
2.4 GHz and 8/8 on 5 GHz accepted**, no regulatory refusals.

Dual-band on the C5 needs the band selected *before* the channel, and that is
only legal under `WIFI_BAND_MODE_AUTO` -- in a single-band mode the band
cannot be switched at runtime.

```c
esp_wifi_set_band_mode(WIFI_BAND_MODE_AUTO);   // once, at startup
esp_wifi_set_band(is5 ? WIFI_BAND_5G : WIFI_BAND_2G);
esp_wifi_set_channel(chan, WIFI_SECOND_CHAN_NONE);
```

**The channel is tracked locally, not read from the packet.** `rx_ctrl` has a
`channel : 4` bitfield, which cannot represent anything above channel 15 and
is therefore useless for 5 GHz. We know which channel we parked on, so we use
that. (`rssi` and `sig_len` are safe -- they carry the same names in both the
HE and non-HE variants of the struct.)

Channel plan is named rather than computed, because 5 GHz numbering is not a
stride: UNII-1 is 36-48, UNII-3 is 149-161, and the 52-64 block between them
is DFS -- radar-detection channels we deliberately stay off.

Dwell is 220 ms: long enough for two beacon intervals (~102 ms) per visit,
which puts a full 21-channel cycle just under 5 seconds. Shorter and beacons
get missed; longer and the cycle crawls. That trade is the main thing to tune
if capture rate ever looks low.

The callback runs on the WiFi task, so it does no printing, no allocation and
no blocking -- just hash, insert, publish, under a short spinlock.

### BLE, and the coexistence trade

Passive scanning, deduplicated by address. Passive on purpose: an active scan
transmits scan requests to pull more out of advertisers, and a wardriver
should listen rather than announce itself.

**There is one radio.** WiFi sniffing and BLE scanning time-share it, and the
split is set by the BLE scan duty cycle. This is not a small effect -- it was
measured, after the first attempt (`window 99 / interval 100`, a 99% duty)
quietly strangled the sniffer:

| at ~22s in | BLE 99% duty | BLE 30% duty |
| --- | --- | --- |
| WiFi APs found | 2 | **6** |
| WiFi frames | 3 | **16** |
| BLE devices | 9 | 8 |
| BLE adverts | 256 | 89 |

BLE gave up two thirds of its advert count and lost **one device**. The reason
is that advertisers repeat every few hundred milliseconds, so finding them is
not duty-cycle bound -- while a beacon on a channel you are not parked on is
simply gone. 30% is the current setting; it is one constant in `blescan.cpp`
if the balance ever needs shifting.

Watch the frame counters after changing anything here. A WiFi capture rate
that quietly collapses looks identical to a quiet neighbourhood.

### GPS

On header **P5**, GPIO 4 (we receive), 9600 baud.

The pin is the trap: **GPIO 4 is broken out on P1 as well**, so a module in P1
looks plugged in and is electrically silent, because only P5 carries the
receiver's TX. If nothing arrives, check the header before anything else.

`pio run -e gps-probe -t upload` flashes a diagnostic that measures the lines
rather than guessing at them. A UART idles high and its shortest pulse is one
bit time, so 1/width gives the baud -- that answers "is anything connected",
"is anything powered" and "what rate" in one pass, with a pull-up as the
control. A pin reading sparse bytes with the pull-up *off* and nothing with it
*on* was never a signal; it was a floating input. That is what P1 looked like.

The parser in `ui/gnss.h` has no hardware in it, so `sim/test_gnss.cpp` can
feed it canned sentences on the host:

```
g++ -std=c++17 -o /tmp/t sim/test_gnss.cpp ui/gnss.cpp && /tmp/t
```

Two things it pins down, both of which are easy to get wrong in ways that
still look plausible:

- **NMEA angles are `ddmm.mmmm` -- degrees and *minutes*.** Parsing one with a
  plain `atof` gives a position that is wrong everywhere but looks like a real
  coordinate.
- **GSV is per-constellation.** Each talker (`GP`, `GL`, `GA`, ...) reports
  only its own total, so reading "the last GSV" undercounts and can claim
  fewer satellites in view than GGA reports in use.

### Touch

XPT2046 on CS 1, **polled** -- there is no IRQ line wired on this board
(RockBase sets `CYD28_TouchR_IRQ = -1`).

It shares SCK/MOSI/MISO with the panel but cannot be clocked near 40 MHz, so
it runs its own 2 MHz transactions on the same bus. That works because
Arduino_GFX is constructed with `is_shared_interface = true`: it takes the HAL
lock and re-applies its own divider on every `beginWrite()`, so an
`SPI.beginTransaction()` at a different speed in between is safe. No display
corruption, confirmed on hardware.

**The touch layer does not share the display's rotation.** Measured by tapping
the four corners:

| corner | raw X | raw Y |
| --- | --- | --- |
| top-left | 3545 | 3474 |
| top-right | 3340 | 409 |
| bottom-right | 496 | 320 |
| bottom-left | 500 | 3524 |
| centre | 2096 | 1910 |

Raw X is high at the top and low at the bottom, so it carries **screen Y**.
Raw Y is high on the left and low on the right, so it carries **screen X**.
Both are inverted. The board's published calibration constants were about
right on *range* but say nothing about assignment, and assignment is the part
that was wrong -- mapping raw X to screen X looks plausible and is useless.

If a panel ever reads wrong, tap the corners and look at the raw pairs before
touching the constants. Which raw axis moves tells you the assignment; which
end is larger tells you the inversion.

### The blit is the budget

Drawing the whole 160x120 canvas costs **6 ms**. Pushing it over SPI cost
**35 ms**. On a single-core chip that second number is CPU the radio does not
get, so it is the only number worth optimising.

It cannot be optimised by going faster. Measured: 35 ms at both 40 MHz *and*
80 MHz, and 112 ms at 10 MHz -- so the speed parameter does work, and 80 is
being clamped. SPI above 40 MHz needs the dedicated IOMUX pins, and this
board's `SCK 6` / `MOSI 7` route through the GPIO matrix. 40 MHz is a hardware
ceiling here, not a setting.

So it is optimised by sending less. `drawScan()` reports which regions
actually changed (`ui::Dirty`), and the device blits only those. The circle is
always moving so it is always dirty, but it goes out as its *bounding box*
rather than its panel -- the chrome around it does not move. Steady state is
2 rects and 35% of the pixels, for **12 ms**. Frame total: 41 ms -> 18 ms.

**The first frame must push the whole canvas**, and does. Most of this screen
is static chrome -- panel fills, borders, corner marks, the `-90` ring label --
that no per-frame region covers precisely *because* it never changes. Marking
only the moving parts leaves that chrome drawn in the canvas but never sent,
and the glass keeps whatever `fillScreen()` left behind. That was a real bug:
the circle and the channel readout rendered, and everything else in the dial
panel stayed black.

The same trap applies to anything added later: if a new element animates, it
needs its own region or a region that contains it. If it is static, the first
frame has it covered.

Next lever, if it is ever needed: the circle's bounding box is still mostly
corners. A per-row span would cut another third.

### Three things that cost time if you get them wrong:

- **Backlight is GPIO 25.** GPIO 27 is the WS2812. Other C5 projects wire the
  backlight to 27, so copying their config pulses the LED and leaves the panel
  dark.
- **`ARDUINO_USB_CDC_ON_BOOT=0`.** The board has a native USB-C *and* a CH340
  UART port. We flash over the CH340 (`/dev/ttyUSB0`), so Serial has to stay
  on UART0 or the console looks dead.
- **Arduino core 3.x LEDC.** `ledcSetup()` / `ledcAttachPin()` are gone and
  `ledcWrite()` takes a pin, not a channel. This is the single API break that
  makes porting core-2 firmware (SquachWatch among them) to the C5 expensive.

And one Arduino_GFX detail: `writeAddrWindow()` / `writePixels()` are declared
on `Arduino_TFT`, not on the `Arduino_GFX` base, so the pointer has to be the
subclass to reach the fast path. The colour constant is `RGB565_BLACK`.

Pins are confirmed against RockBase's own schematic, not inferred:
`SCK 6 / MOSI 7 / MISO 2 / CS 23 / DC 24 / RST -1 / BL 25`, touch `CS 1`,
SD `CS 10`, LED 27, GPS on LP-UART `RX 4 / TX 5`.

The system `esptool` here is 4.7.0, which **cannot identify a C5** -- it
reports `Unexpected chip ID value 23`. Use 5.x for any manual flashing;
PlatformIO ships its own and is fine.

## Files

```
ui/      compiles for BOTH the PC and the device
  palette.h      the whole colour ramp
  font5x7.h/cpp  5x7 all-caps face, ASCII 32..95
  runes.h/cpp    16 invented 5x5 marks for the ring
  canvas.h/cpp   framebuffer + primitives + vignette and scanline passes
  model.h        State: everything a screen may know
  demo.h/cpp     bring-up scaffolding: an invented State. Delete when the
                 real collector lands -- nothing else in ui/ depends on it.
  screens.h      screen entry points
  screen_scan.cpp UMBRAVOX
  screen_aspect.cpp ASPECT: theme and sweep pickers and the live dial preview
  files.h/cpp    FILES: the screen's pure interaction state (select, confirm, timers)
  screen_files.cpp FILES, drawn
  palette.h/cpp  the theme table: colours, dial radii, offered sweeps
  seal.h/cpp     the BAPH0MAU5 centrepiece: face bitmap, drawn figure, mark band
  sweep.h/cpp    the five searches, and the detection that matches each
  sigil.h        generated face bitmap; do not edit by hand
sim/     PC only
  png_writer.h   zlib-free PNG
  main_sim.cpp   writes frames
  Makefile
device/  board only
  main.cpp       owns the panel, the backlight and the 1:2 blit. That is all.
  filescan.h     FILES: which files are listed and deletable (sdcmd's policy), the bounded walk
tools/
  gen_sigil.py   generates ui/sigil.h from the source art
platformio.ini
```

## Usage

```
./umbravox out.png                 one frame, 4x (640x480)
./umbravox out.png --scale 2       320x240 -- exactly what the panel shows
./umbravox out.png --frame 40      pick a point in the sweep
./umbravox out.png --sheet 6       out-000.png .. out-005.png
./umbravox out.png --theme 1       0 UMBRAVOX, 1 BAPH0MAU5
./umbravox out.png --sweep 3       0 radar, 1 gaze, 2 pulse, 3 star, 4 candle
./umbravox out.png --screen aspect the appearance screen
make sheet                          six frames, for checking motion
```

`--theme` and `--sweep` are the only way to see the second theme in the
simulator. Settings are clamped as the device clamps them, so `--theme 0
--sweep 1` renders the radar: the gaze is not offered on UMBRAVOX.

Always check `--scale 2` before believing a layout. Everything is legible at
4x; the panel is not 4x.

## Alerts in 2.0

In 2.0 a theme owns the Scan alert: four scan modes (`scan.alert`, `.low`, `.med`, `.high`) say when it shows, and the
`alert` block draws the takeover in its own rect (`docs/v2/format.md`, "The alert block"). A Scan screen with no alert
block keeps the v1 takeover. The built-in theme's alert block sits at the hero rect, so it matches v1; the one known
difference is in the UMBRAVOX palette, where the first ~5 ms of a LOW/MED alert differ from v1 by a few pixels just
outside the hero, because v1 lets the opening frames spill past its card and the block clips to its rect.

### Video alerts and transitions (alerts-l2)

An alert block may play a video (`video/<name>.vid`) instead of a rite, with a transition in and a transition out and
the firmware's words placed by the theme (`docs/v2/format.md`, "The alert block"). The transition core is `ui/alert_fx.h`:
integer only, masks in 2x2 cells, any fade on the 16-entry palette. Every rule is in `ui/v2/loader.cpp` and `assets.cpp`, so
the designer gets it through wasm. The built-in rites, layer 1's `rite` and `clip`, and the built-in theme draw as before.
The meter charges a video block's video instead of its rite and warns when a transition frame is under 10 fps. The video
cap (`v2lim::MAX_VIDEO_TOTAL`, 393216) was measured on the board (below); the meter's transition figures (`kFxCost`) are
host-derived.

Measured 2026-12-09 (Waveshare, the alert-video example loaded with 274104 bytes of video, logs in the owner's notes):
free PSRAM 2576276 with no pack media, 1218916 with a pack's radar clip and alert sound loaded (the drop, 1356848, is
`MAX_CLIP + MAX_SOUND`). Room for video: 1218916 + 274104 = 1493020; less 1 MiB is 444444; rounded down to 64 KiB, 393216.
The dedup table (32768 slots of 124 bytes, 4 MB) is most of what PSRAM holds, so shrinking it is how to raise this cap.

The same session timed alerts with `TEST` and `FRAMELOG 1`. Every alert frame composes and pushes the whole alert rect: a
480x320 video alert costs ~183 ms a frame (~88 ms compose, ~93 ms push at 40 MHz), so ~5 fps; a 288x228 card ~140 ms; the
built-in theme's alerts ~206 ms (4.5-4.9 fps). The worst transition frame was ~1.1x a plain video frame for Bleed and ~1.2x
for Gibson, well under `kFxCost` (3.1x, 1.7x): the meter over-warned. Refit below (2026-12-10).

Refit 2026-12-10, after the DMA push and the heptagram and radar tables made the alert path faster (Waveshare, `TEST` with
`FRAMELOG 1`, logs `alertcal-builtin-2026-12-10.txt` and `alertcal-video-2026-12-10.txt` in the owner's notes). Compose
medians: built-in 31.1/31.4/32.2 ms LOW/MED/HIGH (was 134.6/132.6/154.8); alert-video 31.9/34.5/37.2 ms (card, card,
full screen), full-screen Bleed in peaking at 62 ms. Compose barely grows with the alert's area: ~26 ms is spent whenever an
alert is up, whatever its size (not yet profiled; the next place to look for alert speed). The meter now charges an alert
pixel 0.84 (LOW/MED) and 0.25 (HIGH) scan pixels, a video block a fixed `kVideoBlock` plus `kVideoPixel1000` per 1000 px
(its rect no longer also charged as scan pixels), and Bleed 1.8x the plain video. Every figure is 1 to 9% over the board.

How to measure the video cap on the board. The radar clip (`MAX_CLIP`, 780312 bytes) and the alert sound (`MAX_SOUND`, 576020
bytes) are allocated when a pack that uses them is selected (`device/themeload.cpp`), not at boot: together 1356332 bytes, 1.29 MiB,
more than the 1 MiB margin. So a boot-time free-PSRAM reading overstates what is free. Either (a) run a session with a pack whose
`radar.vid` and `alert.snd` are both selected and a full alert-video theme loaded, play both, and read the lowest free PSRAM seen
(`heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM)`), or (b) take the boot free PSRAM and subtract `MAX_CLIP + MAX_SOUND`. Then
subtract the 1 MiB margin and round down to a multiple of 64 KiB: that is `v2lim::MAX_VIDEO_TOTAL`. Change it in `ui/v2/limits.h`
and in `web/designer/js/limits.json` and `tools/sdput.py` (the designer's limits test and a `static_assert` in `device/sdcmd.h`
fail until they agree), then update the message in `putPolicy`.

## Speed meter (plan 5c)

The engine builds draw SCAN in bounded 16-row slices and only what changed: the engine's dirty regions on wide
panels, else the radar's column window (a sweep-only frame), else whole strips (`ui/scan_frame.h`, shared by
`device/engine_adapter.cpp` and the host). `framepresent::Frame::present` then sends only the changed rectangles and
returns how many pixels it sent. The two counts, **drawn** (composed) and **pushed** (sent), are what a frame costs:

- On the board, the console command `FRAMELOG 1` (engine builds only) prints one line per finished SCAN frame,
  `[frm] d <drawn> p <pushed> us <compose+compare+transfer> gap <ms since the last frame> a <alert conf or -1>`, and
  keeps the screen lit. `FRAMELOG 0` turns it off. Its few counters live in PSRAM past the back frame, so it costs no
  internal RAM (the `ws-c5-35-engine` `.dram0.bss` is at its cap).
- On `ws-c5-35-v2` (`UMBRAVOX_V2`) `FRAMELOG 1` also prints one line per finished v2-owned frame on any screen,
  `[fv2] s <uinav::Screen> d <drawn pixels> c <compose us>` (compose only, no compare or transfer). `V2REDRAW 1` makes
  every v2 frame a full repaint, so a static screen streams `[fv2]` lines; `V2REDRAW 1 <y0> <y1>` repaints only rows y0..y1
  inclusive (full width; the reply echoes `v2redraw: on <y0> <y1>`, a one-number band is refused); `V2REDRAW 0` turns it off. Both are bench
  only, off at boot, never saved. `OMENSDEMO [n]` and `MESHDEMO [n]` fill the list screens with fake rows. The v2 meter is
  calibrated with these (`docs/v2/format.md`, "The speed meter").
- In the designer, `ui/meter.h` replays the theme the same way (demo state from `prevws::demo`, the preview's own
  input) and the wasm export `uv_meter` returns the counts. Two differences from the plain demo, both to match the
  board: an alert is raised after 2 scan frames (it rises over a drawn scan screen, so its frame 0 is not the entry
  repaint), and the blips keep frame 0's last-heard time and fade with the clock (the demo moves every blip every
  frame, which redrew the whole dial: 46,816 px a frame where the Waveshare draws one wedge, 19,888 px).
- `web/designer/js/meter.js` applies two fits per board from `js/meter-fit.json`, `ms = a*drawn + b*pushed + c`, one
  for scan frames and one for alert frames (an alert pixel costs 2-2.5x a scan pixel: the rite, cards, text), and
  judges the **p95 frame** (nearest rank; the single worst frame is ~3x the median on both boards and mostly noise).
  Scan skips the entry repaint (frames 0-1); an alert keeps its first frame.
- Limits: scan = what the meter predicts for the built-in theme (p95) + 15%, per board, so the fit's bias (it reads
  6-13% under the board on every calibration pack) cancels out. Alerts: 400 ms on both boards, but the alert model is
  rough (34% under to 40% over the board, depending on pack and level), so the alert row only warns: past its limit
  it stays amber. Only a scan row past 100% blocks Download, Install and Share.

**Redo the calibration after any change to drawing or the display path.** Both boards need an engine build. The
CYD engine build needs its own partition table: see `docs/NM-NATIVE-ENGINE.md`.

```
node tools/meter-packs.mjs PACKS
~/.platformio/penv/bin/python tools/meterprobe.py --port /dev/ttyUSB0 --board cyd-engine --packs PACKS --out cyd.csv
~/.platformio/penv/bin/python tools/meterprobe.py --port /dev/ttyACM0 --board waveshare  --packs PACKS --out ws.csv
python3 tools/meterfit.py ws.csv cyd.csv --out web/designer/js/meter-fit.json
node tools/meter-limits.mjs web/designer/js/meter-fit.json   # scan limits from the built-in theme's prediction
node tools/meter-crosscheck.mjs web/designer/js/meter-fit.json ws.csv cyd.csv PACKS
```

`meterfit.py` fits scan and alert frames separately, leaves out the first frame of every mode run (on the board MED
and LOW rise over the previous card, which the replay cannot reproduce), clamps a negative slope to 0 and refits the
other term (refused if that is negative too), and refuses an empty input or a board with fewer than 3 packs or no
alert frames. It also refuses a run that would drop a board the output file already has (`--drop-missing`
allows it). The scan limit it writes is provisional (the measured built-in p95 + 15%): `meter-limits.mjs` replaces it, and `npm test` fails while
the shipped file is stale. `meter-crosscheck.mjs` compares predicted with measured p95 frame times on steady frames:
a scan row more than 15% off fails, alert rows are info. Pixel counts are not compared: the board draws live data the
demo state does not, so they differ by 20-35% while the times agree. On the 2026-11-18 data every scan row is within
13% except the Waveshare stress-p4 (-30%; over its limit either way). Keep the CSVs in `private/logs/`.

## Alert repeats

`ui/alert_repeat.h` (host-tested in `sim/test_alert_repeat.cpp`) decides which sightings raise the takeover again.
A device keeps an alert active while it is re-detected (a hit under 6 s old); dropping out for longer and coming
back is a new episode. Fixed things alert once and stay quiet for `Settings.alertRepeat` (1 min / 10 min / 1 h /
until reboot, NVS `alertrep`). `TH_FOLLOW` re-alerts at most every 10 min (blescan raises it again while the tracker
is still with you, with `AlertRec.minutes`) and `TH_DRONE` every 20 min, even if it never leaves; neither follows
the setting. A rise in confidence always shows. Keyed on threat + address (the name only without an address: a
follow alert's name changes with the distance). 16 devices, oldest-touched evicted, not kept across reboots.

`device/main.cpp` asks the table for both radios' alerts, newest first, before raising `s.alertActive`, so the card,
the tone and the screen wake stay quiet together; the OMENS history still gets the newest sighting every time. The
tone and wake key on the table's episode, so a same-device re-alert rings and wakes. A tap-dismiss starts that
device's cooldown, and a new episode clears the dismiss. On engine builds the table lives in PSRAM after FRAMELOG's
state (`engineadapter::alertRepeatTable()`; the `ws-c5-35-engine` `.dram0.bss` is at its cap); without a PSRAM frame
every alert shows as before. The non-engine CYD build keeps it in `.bss` (~0.8 KB). TEST bypasses the table.

## Not done yet

- Touch (XPT2046 on CS 1, no IRQ line) and therefore any navigation.
- Every other screen: detail list, per-contact view, settings, the export run.
- A real data source. The intended one is
  [`justcallmekoko/ESP32DualBandWardriver`](https://github.com/justcallmekoko/ESP32DualBandWardriver),
  whose capture, dedup, WiGLE and GPS layers (~6,000 lines) are worth keeping;
  this replaces its ~1,350-line UI, which is built for a 160x80 ST7735.
- Logging. The fix is parsed but goes nowhere yet: no SD card writes, no
  WiGLE CSV.

## Known issue: early-boot PSRAM panic (depends on the exact binary)

**Symptom.** On a reset (power-up, the reset pin, or a serial-port open) the NM-CYD-C5 can print
`Guru Meditation Error: Core 0 panic'ed (Illegal instruction)` before any application code runs, reboot itself
(`rst:0xc (SW_CPU)`), and then boot normally. `/diag.log` shows `reset=PANIC` for that boot. The cost is about
0.6 s at boot and a misleading log line; every case seen recovered on the next boot (no boot loop).

**Where.** The backtrace is inside ESP-IDF's `s_psram_chip_init` (`esp_psram.c`), reached from `esp_psram_init`
via `do_system_init_fn` during startup, so it is not application logic. The faulting address is the same function in
every failing build; the instruction word it reads differs between builds, which points at the flash cache or
mapping being disturbed while the PSRAM is configured.

**Evidence.** It depends on the exact binary: one build panicked on every reset, the next (14 bytes larger) was clean
on 15 of 15, the one after panicked again, and the merged release candidate was clean on 12 of 12. Changing nothing but
the layout toggled it. An upstream forum thread titled "Random boot failure depending on .flash.text size" describes the
same class of failure on other chips, and Espressif's advisory AR2025-008 covers ESP32-C5 resets with PSRAM; neither gave a
confirmed fix for this exact panic, so the root cause here is **not established**.

**What to do.** Gate every firmware build you ship on `tools/bootprobe.py` (12 resets, frame timing). If a build
panics, change the layout (any code change that moves flash text) and re-run, and do not publish that binary. A newer
Arduino/IDF platform release may fix it; trying one is a worthwhile experiment.
