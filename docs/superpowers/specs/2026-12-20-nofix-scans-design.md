# Scans without GPS: keep them on the handheld, place them in Rune at import

## Why

The UMBRAVOX handheld (Waveshare 3.5", `ws-c5-35-engine`) has no GPS fitted. It drops every Wi-Fi sighting that has no
position or no wall clock (`device/capture.cpp`, `applog::holdVerdict` returns NEVER/WAIT), so every session's
`wifi.csv` on the card is header-only: an import into Rune (rune spec `2026-12-19-umbravox-handheld-import-design.md`)
copies nothing useful. Rune, meanwhile, records where it was on every drive (`Rune/tracks/track_<start>.csv`, one point
every 2 s from the freshest fix of any connected board or the PC). The owner wants the handheld's scans placed on Rune's
track so they can be mapped and uploaded, and kept for analysis when they cannot be placed.

Drives vary: sometimes the handheld is paired with Rune the whole time, sometimes it runs alone while Rune runs elsewhere
with a GPS, sometimes it connects only at the end to import.

## Goals

- The handheld keeps every Wi-Fi network it sees without a fix, with the time it saw it (seconds since power-on).
- Whenever the handheld learns real time during a power-on, it records the link between its clock and UTC.
- At import, Rune turns those scans into a normal WiGLE CSV using its own tracks; they reach Uploads like any session.
- Scans Rune cannot place (no time anchor for that power-on, or no track point near that time) are kept as files for
  analysis and never uploaded.
- The FILES panel says, per session, how many scans were placed and how many were not.

## Non-goals

- No change to `wifi.csv`: it keeps only rows with a real position and time (WiGLE must never get a faked row).
- No live position push from Rune to the handheld (the "send position while connected" approach was not chosen).
- No Rune screen for unplaced scans: files only (owner, 2026-12-20).
- clients.csv / probes.csv are not placed or imported.
- No hardware work here; a GPS module will be fitted later and the design must keep working with it. Tracks recorded
  on another device (a phone running Rune) are not used.

## Anti-goals

- A row with a guessed position (interpolated across a gap, or 0,0) reaching any upload service.
- Losing scans: a row that cannot be placed must end up in `unplaced/`, not disappear.

## Approaches considered

1. **Rune sends its position and time to the handheld while connected.** Simple, rows stay normal WiGLE rows, but only
   covers time spent connected. Not chosen.
2. **The handheld logs no-fix scans with power-on time; Rune places them at import from its tracks (chosen by the owner).**
   Covers drives where the handheld was connected only part of the time, or only at import, as long as that power-on
   got one time anchor and Rune recorded a track.
3. **Write no-fix rows into wifi.csv at 0,0.** Rejected: they would be uploaded as junk.

## What the handheld does

- **`nofix.csv` in the session folder** (`/umbravox/sessions/WD-<stamp>/nofix.csv`): one row per network that has
  no position or no wall clock when the hold releases it. Columns: MAC, SSID, AuthMode, Channel, Frequency, RSSI
  (best), `first_ms`, `last_ms`, `boot` (this power-on's id). Same quoting rules as the WiGLE row writer.
- **When a row is written (call, 2026-12-20):** the same hold-release timers as wifi.csv (quiet `HOLD_QUIET_MS` or
  `HOLD_MAX_MS`, and `final` on STOP/RESET/rollover), so a power cut loses at most the rows still held, as wifi.csv
  does today. Today a row with no epoch is `NEVER` and a row with no position waits for `final`; both now release to
  nofix.csv on the timers. At release a row goes to exactly one file: located with epoch -> wifi.csv, otherwise ->
  nofix.csv; it is marked done either way (the existing done-bits), so it is never in both. A row released to
  nofix.csv does not move to wifi.csv if a position arrives later.
- **With a GPS module fitted (planned; the owner will add one):** nothing changes for a row that gets a fix within its
  hold, so a working GPS logs to wifi.csv exactly as today. Only rows whose whole hold passes without a fix (before
  the first fix, a tunnel, a lost antenna) go to nofix.csv, and the GNSS clock writes `gnss` anchors on its own, so
  Rune can always place them in time. A row released to nofix.csv does not move to wifi.csv if a position arrives
  later: Rune places it at import instead (next section).
- **Anchor lines** in the same file: `#anchor,<boot>,<ms>,<utc epoch>,<source>` whenever the handheld learns UTC:
  from its own GNSS (if one is ever fitted) or from Rune (`source` = `gnss` | `rune`). One is enough; more are fine.
- **Boot id**: a counter kept in NVS, incremented at every boot, written in the file header and on every row's `boot`
  column (a session folder belongs to one power-on today; the column makes that checkable).
- **New Sigil command `time <utc epoch>`** from Rune (one new command, no separate `clock`; call): the handheld
  writes an anchor line to the open session's nofix.csv (and keeps it in RAM for later sessions of the same power-on),
  and replies `{"t":"time","boot":<id>,"ms":<millis>}`. It does not set a system clock or change wifi.csv's rules.
  Rune sends it on every connect, and a connect is needed to import, so importing before switching the handheld off
  anchors that power-on automatically.
- **New wire folder `nofix/`** (call): the import listing offers `nofix/WD-<stamp>.csv` for each session folder that
  has a nofix.csv. It is a third folder in `vfiles.h` (okName, cardPaths -> `/umbravox/sessions/WD-<stamp>/nofix.csv`),
  so Rune stores it in `umbravox/<core>/nofix/`, outside `sessions/`: Uploads (`desktop/uploads.js`, every csv in
  `sessions/`) never sees raw no-position rows. KEEP_SESSIONS limits apply as today.

## What Rune does at import

- Sends `time <now>` on every connect to an UMBRAVOX core (older firmware answers an unknown word "unsupported": test it).
- After pulling `nofix/WD-<stamp>.csv`: find an anchor for its `boot` (an anchor line in the file; else the `time`
  reply of the current connection if its boot matches). Several anchors: prefer `gnss`, else the latest `rune`
  (call). Time of a row = anchor utc + (mid - anchor ms) / 1000, where mid = (first_ms + last_ms) / 2: the middle of
  the time it was heard, a fair stand-in for the closest pass at a steady speed, with no extra RAM per table row
  (call; a "loudest sighting" time would cost 4 B per row of scarce RAM).
- Position sources (call): Rune's own `Rune/tracks/*.csv`, plus the handheld's own track for that session
  (`sessions/WD-<stamp>.gpx`, already pulled), so a handheld with a GPS fills its own short gaps even when Rune was
  not running.
- Position (call): the point nearest that time across those sources, whatever its `from`, if within
  4 s (twice the 2 s sample rate, which also absorbs Bluetooth latency of the anchor and millis drift over a drive).
  No interpolation. Ties: the earlier point.
- Writes placed rows as a WiGLE CSV `umbravox/<core>/sessions/WD-<stamp>-placed.csv` (header as the handheld's
  wifi.csv), so Uploads picks it up. Writes the rest to `umbravox/<core>/unplaced/WD-<stamp>.csv` with a `reason`
  column (`no anchor` | `no track`). `unplaced/` is outside `sessions/`, so Uploads never lists it.
- Re-running an import rebuilds both files from the pulled `.nofix.csv` (tracks may have arrived since).
- FILES panel: per session, "N placed · M unplaced", counted from the two files Rune wrote (no protocol field).

## Constraints

- Passive only: `time` and `clock` are own-fleet control, no transmit.
- Card writes stay in the logging path's budget; the hardware gate (bootprobe, frame timing) applies.
- Rune is the owner's friend's app: Rune changes go up as a PR to upstream, like PR #5.
- MAX_LINE 384 for Sigil lines.

## Left to the builder

- How the nofix writer shares the logger's cursor/done-bits and card budget (`applog`, `logging.cpp`).
- Boot id storage, column order, header line.
