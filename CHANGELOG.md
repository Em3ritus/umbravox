# Changelog

Notable changes to the UMBRAVOX firmware, theme designer and tools. Earlier history is in git and the release notes.

## Unreleased

### Fixed
- **Hidden networks found by nodes are no longer saved as "........".** They are stored without a name, as the handheld's own finds
  are, and the real name is filled in when one is heard. The handheld also corrects what nodes on older firmware send; update the
  nodes too, so a name they heard is not lost on the way. Coordinators keep a name they know when the network is next heard without it.

## v2.2.0 (2026-12-30)

EM3RITUS, a theme with a living main screen, and fewer false alerts.

### Added
- **EM3RITUS, a theme like no other here** (2.0, Waveshare 3.5"; `docs/v2/examples/em3ritus` and the theme builder's gallery). The main screen is
  a living picture: each of twelve nodes lights a window or a chip and draws one piece of the sigil, smoke climbs with activity, and new
  finds run through the circuits. There is no button bar: touch the sigil and a halo of eight symbols opens. A HIGH alert draws the
  sigil, which then burns gold. The idle animation is the halo, turning.
- **For 2.0 themes:** the `em3` block, the `sigil` alert, smooth (two bits a pixel) fonts, a font for each list cell, and `tally`, `sigil` and `fade` in lists.

### Changed
- **Fewer false ROGUE alerts.** Two networks with the same name now raise the card only when they are joined differently (open, a
  password, a login), as an open copy of a locked network is. Other differences, such as WPA2 against WPA3, are marked LOW.
- **Ring and Wyze cameras no longer take over the screen.** They are MED, a card, like Blink. The Wyze block its home routers
  share is LOW, unless the network carries a camera's setup name (`wzap`).

### Fixed
- **Shared themes keep their palette (theme builder).** Share now sends any of the eleven built-in palettes to the gallery, and a
  gallery theme opens in the one it was made for. Before, any past the first four (GRIMOIRE's too) became UMBRAVOX.

## v2.1.0 (2026-12-29)

GRIMOIRE, Rune log import and GPS, and scans without GPS are kept.

### Added
- **GRIMOIRE, the flagship theme** (2.0, Waveshare 3.5"; `docs/v2/examples/grimoire` and the theme builder's gallery). Every screen
  in the seal's look, a live seal in place of the radar on Scan, and its own alert, the seance. The full theme goes on the SD card.
- **The GRIMOIRE palette, bundled on every board** (ground `#030203`, bone, ember, blood). It is the eleventh built-in, so
  SD palette packs' ids move up by one: a saved SD pack choice falls back once (to UMBRAVOX) and is picked again in Appearance.
- **The seal block (2.0 themes).** A theme can place the Grimoire seal in a square (120 to 300 px) on the scan screen:
  `{"type": "seal", "rect": [...]}` with optional `when` and six `inks` (`ground bone ember blood ash violet`). One per
  screen. Still while no node is in range; with nodes, a live seal repaints about every 66 ms. The speed meter counts it
  with a weight measured on the board. See `docs/v2/format.md`.
- **The seance rite (2.0 alerts).** `"rite": "seance"`, with an optional `font`: the seal takes the alert's colour, a pointer spells
  the threat, then candles light over the details.
- **The theme builder shows a seal awake.** A theme with a seal is drawn with 12 sample nodes, and the seal moves in Try it.
- **Logs to Rune.** The handheld sends its session logs, tracks and captures over the Rune link (`files`, `file get`, `file stop`).
- **GPS to Rune.** The handheld reports its fix, or the receiver's state and satellites in view while there is none, as a Sigil
  board does.
- **Scans without GPS.** Sightings without a fix go to the session's `nofix.csv` with time anchors, so Rune can place them later.
- **Coordinators in Rune's cluster list,** with the nodes behind each. A long list continues in further lines.
- **XIAO node status light:** slow pulse, reports confirmed; quick flickers, not getting through; slow blink, not connected.
  `led on|off` on the serial console. See `docs/XIAO-NODE.md`.
- `perf.csv` ends with two new columns, `coords` and `coord_nodes`: live coordinators and the nodes they carry.

### Changed
- The alert takeover draws the same pixels for less work, and the seance repaints only what moved.
- Timed SD saves wait up to 4 s for a new HIGH alert, so a save does not freeze its animation. Stops, rollovers and full buffers
  still write at once.

### Fixed
- **Fewer false ROGUE alerts.** Hidden networks relayed by nodes are no longer compared as if they shared a name, and an all-zero or
  group BSSID is dropped. Modelled on one drive's log: about 286 flags to about 84.
- The handheld sweeps Wi-Fi again when a live coordinator has no nodes left, instead of holding its channel.
- A coordinator or a pinned node is no longer timed out by a wrapped age.

## v2.0.1 (2026-12-11)

Web pages only; the firmware is unchanged from v2.0.0 apart from its version string.

### Added
- **Choose a builder first.** The theme designer (`designer/`) now opens on a chooser: the 2.0 editor (Waveshare 3.5"
  only) or the classic designer (CYD, Waveshare 2.8" and Waveshare 3.5"; v1 packs still load on 2.0). Gallery links
  (`designer/?theme=<folder>`) still open the classic designer directly. The header's 2.0 link is now a button.
- **A how-to page for 2.0 themes** (`designer/v2/help.html`): the five steps from opening the editor to sharing a
  theme, the 3-second escape to the built-in menu, and v1 vs 2.0. The 2.0 editor links it as Help.
- **Make it yours** on the installer page: links to the 2.0 editor, the help page, the classic designer and the
  community gallery.

## v2.0.0 (2026-12-11)

UMBRAVOX 2.0: on the Waveshare 3.5" board a theme now rebuilds the whole interface as data. The installer's
Waveshare 3.5" image is the 2.0 build (`ws-c5-35-v2`). The CYD, the Waveshare 2.8" and the XIAO node are rebuilt from
this release with no 2.0 features. The format is in `docs/v2/format.md`.

### Added
- **RUNE bridge mode (handheld).** ATTUNE > BRIDGE now cycles WARDRIVEGO, BISCUIT, RUNE. Rune can scan, read counts and
  list sightings over BLE (advertised as `UMBRAVOX-XXXX`) or over USB with no pairing. No OTA; channel lists from Rune are
  refused. See `docs/RUNE.md`.
- **Screenless core firmware** (`xiao-c5-core`, `c5-devkit-core`), controlled by Rune. BOOT short press opens BLE pairing
  and node enrollment; a 5 s hold forgets all bonded hosts. Checked on a XIAO: boot, USB `info`/`cluster`/`lora`, pairing window, bonding and refusal outside the window. The BOOT button, LED, node enrollment, dev-kit build and Rune app are not yet verified.
- **A node can join a Sigil core.** On a node's USB console, `mesh sigil` makes it a member of a sigil-sense core's
  cluster and `mesh umbravox` brings it back; the choice is saved. In Sigil mode the node speaks Sigil's cluster
  protocol, sends its Wi-Fi captures to the core and stays passive. See `docs/XIAO-NODE.md`.
- **Screens as data (format 2).** A 2.0 theme is a folder of JSON screens, sets, pictures and fonts. Screens are built
  from blocks (text, value, picture, button, group, ring, para, list, chart, map, touchpad, alert) plus Scan's count,
  badge, channel, radar and spectrum blocks. Every screen is either blocks or one of the engine screens (Scan, Codex,
  Echoes, Omens, Files, Mesh, Domain, Menu, Detail, Attune, Aspect), with modes, data sources, tap and hold actions,
  and navigation between screens. The loader is strict: it checks that every screen can be reached, that taps are big
  enough and that the screen fits within its limits (1024 blocks, 96 per screen). A theme that breaks a rule is refused
  and the device keeps going. The built-in theme is itself format 2, compiled into the firmware and pixel-identical to
  v1.4.
- **Choosing a theme on the device.** MENU > THEMES lists the built-in theme and up to 15 2.0 themes on the SD card.
  USE selects one and restarts. `tools/sdput.py PORT put|select` installs and selects one over the USB cable, and so
  does the designer's USB install. Holding a still finger anywhere for 3 seconds always switches to the built-in
  menu for the rest of that boot. No theme can remove this.
- **2.0 alerts.** A theme owns Scan's alerts: alert blocks, video alerts (up to 4 videos, 384 KiB in all) brought in and
  out by a cut or one of ten transitions (bleed, gibson, rune rain, hex decode, cascade, tube, sigil, possession, burn,
  invocation), and placed alert words.
- **The 2.0 editor** (theme designer > Waveshare 2.0 themes). It is a live canvas over the real drawing code. You can
  drag and resize blocks and use a property panel and a JSON view. It also has screens, sets and list row templates,
  a mode switcher, a navigation map, Try it mode, a checks table that lists every problem the device would refuse,
  undo, and autosave in the browser. It can start from New blank, the example, the built-in theme, or the gallery
  themes SLICK, CVLT and COSMIC MUFFIN.
- **Speed meter for 2.0.** The editor estimates each screen's average frame time, including alert videos and
  transitions, from weights fitted on the Waveshare (`tools/meterprobe_v2.py`, `tools/meterfit.py`, `FRAMELOG` /
  `V2REDRAW` / `V2SWEEP` bench commands).
- **Sharing 2.0 themes.** The editor's Share button submits a theme to the community gallery, and `?theme=<name>`
  opens a gallery theme in the editor. `tools/v2-preview.mjs` runs the gallery's checks and draws a theme's screens.
  The gallery accepts 2.0 themes from this release on.

### Changed
- Alerts draw much faster on the Waveshare: the panel is fed by DMA while the CPU composes the next block (about
  6.6 to 9.4 fps). The heptagram, the radar sweep and the radar blips use fixed-point tables instead of emulated trig
  (built-in alerts 161 to 59 ms, Scan compose 7.8 to 5.8 ms).
- The Release workflow ships the `ws-c5-35-v2` build under the unchanged Waveshare 3.5" key, ZIP name and URL. Its
  `manifest.json` names the build (`build_environment`). CI builds `ws-c5-35-v2` on every change.
- v1 theme packs still load on the 2.0 build. Firmware older than 2.0 refuses a 2.0 theme and keeps going.

## v1.4.0 (2026-11-18)

### Added
- **Theme layouts (first part of the full UI overhaul).** A pack may carry `layout.json`, which moves, resizes or
  hides the header and footer pieces and Scan's count tiles on the engine screens; every engine screen draws in the
  space they leave, and taps follow the pieces. A layout that breaks a rule (a piece off screen or under 44 px, a
  control hidden, pieces overlapping, too little room) is skipped on its own and logged; the theme still loads.
  The theme designer's new **Layout** step edits it on the live screen: drag, resize, hide, board tabs with the
  other board drafted, starting layouts, and the device's own rules as checks; a radar video is saved at the placed
  radar size. Scan's radar, spectrum, channel readout and badge
  are pieces too, and the radar can be any square size up to today's: rings for radii without a baked table are
  generated on the device with integer arithmetic (identical to the baked tables where both exist), and
  `radar.vid` may be any square from 24 to 102 pixels. Built-in themes draw exactly as before
  (`sim/test_engine_pixels` fingerprints all 220 built-in engine renders).
- **Piece styles, fonts and pictures.** A layout can give pieces their own font, text, fill and edge colours, a framed
  picture and a background; a per-board screen style sets the title, text and number fonts, the highlight colours, a
  background, a framed panel and the menu icons for Mesh, Menu, Codex, Detail, Files and the other screens; up to eight
  PNG/GIF decor pictures sit under the pieces, one per board animated. The designer turns TTF/OTF uploads into the
  device's pixel font format (`.fnt`) and pictures into its image format (`.art`) at the placed size; USB install
  carries the new files.
- **Alert cards and effects.** A theme can place its own LOW, MED and HIGH alert card on each board, with its own font,
  size and a picture that plays in place of the rite; pieces can flash, pulse or shake while an alert shows. The
  designer's Layout step has an alert mode (LOW / MED / HIGH tabs, Play) and warns when a card covers a control, its
  font is under 7 px, or its picture does not fit. The CYD engine build shows the alert takeover.
- **Speed meter.** The designer estimates each board's p95 frame time for the draft from pixel counts, fitted on the
  boards; over the scan limit, Download, Install and Share stay closed; the alert row only warns. `FRAMELOG`,
  `tools/meterprobe.py` and `tools/meterfit.py` measure and refit it (`docs/design-notes.md`).
- **Alert repeats.** Fixed things alert once per **ALERT REPEAT** (1 min / 10 min / 1 h / until reboot, default
  10 min, Settings > ALERTS); a tracker travelling with you re-alerts every 10 min with the time and distance; a drone
  every 20 min; a rise in confidence always shows. History is unchanged. Settings has five tabs:
  SCANNING | RECORDING | ALERTS | BRIDGE | NODES. ALERT REPEAT wraps round in both directions.
- The designer's Layout step folds Fonts and pictures, Other screens and Hidden pieces, each with a one-line summary.

### Changed
- Scan draws faster: no double VOID fill per strip, pictures decode a row run at a time, and a layer under an opaque
  decor that covers the strip is skipped.
- The theme load job lives in PSRAM.

### Fixed
- The must-read contrast check covers every colour those pieces' words take; two decor showing one picture no longer
  both animate; every strip starts from the built-in text state, so alert words never take a theme's font.
- Designer: drafting the other board keeps pieces' styles and effects and the target board's effect cap; a
  whole-screen alert card stays whole on the other board; card cover warnings follow the device's tap order; a
  malformed alert card in an opened file is named as such; the meter never acts on a stale measurement or shows an
  empty run as 0 ms. `tools/meterfit.py` refuses a run that would drop a board's fit (`--drop-missing` allows it).

## v1.3.0 (2026-11-17)

### Added
- **Sharing a theme.** The designer's Share button saves the pack zip and opens a pre-filled submission form on the
  [community themes](https://github.com/Em3ritus/umbravox-community-themes) repository (a GitHub account is needed);
  automatic checks run the device's theme loader and draw previews, and a maintainer approves a theme before it shows
  in the gallery. A designer address ending in `?theme=<folder>` opens a gallery theme, fetching only a listed theme's
  four pack files within their size limits. `tools/pack-preview.mjs` draws a pack to `cyd.png` and `waveshare.png`
  with the device's drawing code. Themes with a layout cannot be shared yet.

## v1.2.1 (2026-11-17)

### Fixed
- Beacon security parsing no longer reads the four checksum bytes at the end of a received frame as an information
  element. About one beacon in 65,000 from an open network could be tagged WPA2. Applies to the handheld and the node.
- The installer page's XIAO download link and the docs' and README's release links no longer go through GitHub's
  "latest" release, which skips pre-releases and pointed at a release with no files (the download was a 404). The
  download is now the ZIP the installer site hosts.
- The mesh node and coordinator wait for a send result with a wrap-safe timer.

## v1.2.0 (2026-11-16)

### Added
- **Theme art switches.** `theme.json` accepts optional `heptagram` and `contacts` keys, each `"on"` (default) or
  `"off"`. `heptagram: off` skips the drawn heptagram so a pack's own image or radar clip shows clean (on the wide
  Waveshare radar the heptagram was drawn over a clip); `contacts: off` skips the coloured contact dots. Contacts are
  still collected and logged, and the sweep and needle still draw. Emblem and video are never affected, and the alert
  takeover is unchanged. Existing packs and built-in themes render exactly as before. Older firmware ignores the keys.
  The theme designer has two checkboxes, "Show the heptagram" and "Show the contact dots", and its preview honours them.
  Checked on a Waveshare 3.5" with a test pack; the designer was checked in a desktop browser only.
- **Client and probe CSV rollover.** A file that reaches 16 MiB now continues in numbered part files (`-2` to `-8`)
  instead of stopping the export; every part has the header and rows are never split. Rolled-over parts show in the
  Files browser and can be deleted.
- **Change-only client and probe rows.** A record is written the first time a sweep sees it and again only when it
  changed, which keeps long recordings small (an 89-minute recording used to hit the 16 MiB limit).
- **Probe evidence table 1,024 records** (was 512), about 35 KB more PSRAM.
- **Radio coexistence A/B builds** (`ws-c5-35-engine-coexble`, `-coexbal`) for the BLE under-reporting field test.
  Opt-in, not the default; not yet flashed or driven.
- **Tools:** `tools/sdpull.py` (read text files from the card over USB; refuses binary files), `tools/bootprobe.py`
  now reports the engine frame timing, and `tools/perf_report.py` splits `perf.csv` by boot.
- Docs: lessons 16 to 19, a Waveshare J3 pad table, and the design and plan for the art switches.

### Changed
- Active discovery pauses while a session records (the saved setting is untouched and applies again after STOP);
  DISCOVERY TX shows PAUSED REC.
- `SDLS` sizes are 10 characters wide so every size keeps a leading space.

### Fixed
- `perf.csv` `rec` column now reads the recording state (it was always 0); write failures are logged as warnings and
  the perf file is flushed on REC start and stop.
- Boot freeze, probe noise, export failure reason and recording state in the logs (outing fixes).
- A value for `heptagram` or `contacts` that is not the string `"on"` or `"off"` skips the pack with a reason naming
  the key.

### Documentation corrections
- `docs/WAVESHARE-35-J3.md`: pads 15, 17 and 19 are not connected to the chip as shipped (selectors `R55`, `R58`,
  `R57`), the same as pads 26 and 28. A UART GPS cannot be added to this board by wiring alone; the board's GPS path is
  an LC76G over I2C.

### Not yet verified on hardware
- CSV rollover past 16 MiB (host-tested with a lowered cap only), the 1,024-record probe table filling, the two
  coexistence builds, sweep time with a lit screen, and the art switches on the CYD.
