# Scans without GPS Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The handheld keeps Wi-Fi rows that have no position or no clock in `nofix.csv` with power-on times and time anchors; Rune sends `time` on connect, pulls `nofix/` files and places the rows on its tracks at import.

**Architecture:** Firmware: the Wi-Fi table gets a second logger lane (a second `applog::Source` view over the same rows and the same done-bits) that writes to the session folder's `nofix.csv`; the hold timers decide when a row is released, and placed-or-not decides which lane takes it. Anchors live in RAM in `logging` and go into the nofix header or as appended lines. Rune: a pure `desktop/nofix.js` parses the pulled file, Rune's tracks and the session's gpx, and writes a placed WiGLE CSV and an unplaced CSV.

**Tech Stack:** C++17 header-only pure modules host-tested in `sim/` (make), PlatformIO ESP32-C5 firmware; Rune: TypeScript (app) + Node/Electron (desktop), `node --test`.

**Spec:** `docs/superpowers/specs/2026-12-20-nofix-scans-design.md`

## Global Constraints

- `wifi.csv` keeps only rows with a real position and a real date; no row with a guessed position (interpolated, or 0,0) ever reaches `sessions/` in Rune.
- A row goes to exactly one file (done-bit); a row released to `nofix.csv` never moves to `wifi.csv`.
- No row is lost: one Rune cannot place goes to `umbravox/<core>/unplaced/WD-<stamp>.csv` with a `reason` of `no anchor` or `no track`.
- Placement: time = anchor utc + (mid - anchor ms) / 1000, mid = (first_ms + last_ms) / 2; nearest point across sources within 4 s, ties to the earlier point; no interpolation. Anchors: prefer `gnss`, else the latest `rune`.
- Sigil lines stay under MAX_LINE 384. Passive only: `time` is own-fleet control.
- Hold timers unchanged: `HOLD_QUIET_MS` 20000, `HOLD_MAX_MS` 120000; `final` on STOP / RESET / rollover.
- Firmware work in `.worktrees/nofix` (branch `nofix` off umbravox main). Rune work in a new worktree `rune/.worktrees/nofix` on branch `umbravox-nofix` off `grimoire-seal-12` (NOT in `.worktrees/seal-12`, which has uncommitted edits that are not ours).
- Commits: `Em3ritus <152051018+Em3ritus@users.noreply.github.com>`, one trailer `Co-Authored-By: Claude <noreply@anthropic.com>` (both repos). No push, no PR unless the owner asks that turn.
- Tests first, RED shown. Host tests as `make -C sim test_X && ./sim/test_X`, then the whole `make -C sim test`.
- After the firmware tasks: all 4 pio envs build, then the hardware gate on the Waveshare (Task 7).

## Review Focus

1. A row that gets a position after it was released to nofix.csv: it must not also be written to wifi.csv (Task 3 test `located after nofix release stays out of wifi.csv`).
2. wifi.csv comes up shorter or clashes mid-session (new session folder): the nofix lane must restart in the new folder with its header, not keep appending to the old folder's nofix.csv (Task 3 test `restart moves nofix to the new folder`).
3. An anchor line for another boot in the same file must never be used for this boot's rows (Task 9 test `anchor of another boot is ignored`).
4. A row heard before the anchor was taken (mid < anchor ms) is placed earlier in time, not refused (Task 9 test `row before the anchor places earlier`).
5. An SSID with a comma, a quote, or empty round-trips from the firmware row bytes through Rune's parser into the placed WiGLE row (Task 2 golden row, reused as Task 9 fixture `ssid with comma and quote`).

---

## Firmware (umbravox, `.worktrees/nofix`)

### Task 1: applog: split verdict, lazy file, one-line append

**Files:**
- Modify: `device/applog.h`
- Test: `sim/test_applog.cpp`

**Interfaces:**
- Produces:
  - `bool applog::holdReleased(uint32_t firstMs, uint32_t lastMs, uint32_t nowMs, bool final)`: the timer part of `holdVerdict` (final, quiet, max; signed differences as today). `holdVerdict` is rewritten on top of it, behaviour unchanged (BLE keeps using it).
  - `Verdict applog::splitVerdict(bool nofixLane, bool located, uint32_t firstEpoch, uint32_t firstMs, uint32_t lastMs, uint32_t nowMs, bool final)`: `placed = located && firstEpoch`; if `placed == nofixLane` return WAIT; else `holdReleased ? WRITE : WAIT`. Never NEVER.
  - `appendBatch(..., bool final, bool createEmpty = true)`: with `createEmpty == false`, a batch with no rows on a file not started returns `ok` with no I/O (the file is never created empty).
  - `Result applog::appendLine(const char* name, FileState& f, Sink& sink, const char* header, const char* line)`: same open / goodLen / clash / shrunk / truncate / commit rules as `appendBatch`, writes the header first if `!f.started`, then `line`.

- [ ] **Step 1: Write the failing tests** in `sim/test_applog.cpp`:
  - `holdReleased` mirrors every existing `holdVerdict` timer case (copy the located cases, compare `holdReleased(...)` to `holdVerdict(...) == WRITE`).
  - `splitVerdict`: placed row, wifi lane, quiet 20 s -> WRITE; nofix lane -> WAIT. Unlocated row with epoch, wifi lane, quiet -> WAIT; nofix lane quiet -> WRITE; nofix lane still heard -> WAIT; nofix lane final -> WRITE. No epoch, located, nofix lane at HOLD_MAX_MS -> WRITE. No input gives NEVER.
  - Two sources sharing one doneBits array, two cursors, two FakeSinks: a row the nofix batch wrote is skipped by the wifi batch afterwards even once it reports placed.
  - `createEmpty=false`, no rows, not started: `ok`, the fake card has no file, `f.started` false. Next call with one row: header + row.
  - `appendLine`: on a new file writes header then line; on a started file only the line; a file longer than goodLen is cut back first; a file that exists before the first write gives `clash`.

- [ ] **Step 2: Run, expect RED** (`make -C sim test_applog && ./sim/test_applog`): compile errors for the new names.
- [ ] **Step 3: Implement** in `device/applog.h`. Update the "never located pins low" scan-cost comment: unplaced rows now leave after the hold via the nofix lane.
- [ ] **Step 4: Run, expect PASS**, then `make -C sim test` exit 0.
- [ ] **Step 5: Commit** `feat(applog): a second lane for rows without a fix; lazy files; one-line append`

### Task 2: nofix row bytes and the session path

**Files:**
- Create: `device/nofixrow.h`
- Modify: `device/storage_paths.h` (`companion` accepts kind `"nofix.csv"`; legacy flat suffix `-nofix.csv`)
- Test: create `sim/test_nofixrow.cpp` (add rule + `TESTS` entry in `sim/Makefile`, `.gitignore` the binary like `test_vfiles`); extend `sim/test_storage_paths.cpp`

**Interfaces:**
- Produces (all return the length with newline, or 0 and never a truncated line, like `wiglerow`):
  - `int nofixrow::row(char* buf, int cap, const uint8_t* mac6, const char* ssidRaw, const char* authStr, int chan, int rssi, uint32_t firstMs, uint32_t lastMs, uint32_t boot)`
    -> `MAC,SSID,AuthMode,Channel,Frequency,RSSI,first_ms,last_ms,boot\n` using `csv::mac`, `csv::quote`, `csv::freqMhz`.
  - `int nofixrow::header(char* buf, int cap, uint32_t boot)` -> exactly
    `#umbravox-nofix,v1,boot=<boot>\nMAC,SSID,AuthMode,Channel,Frequency,RSSI,first_ms,last_ms,boot\n`
  - `enum nofixrow::From : uint8_t { GNSS, RUNE };`
  - `int nofixrow::anchor(char* buf, int cap, uint32_t boot, uint32_t ms, uint32_t utc, From from)` -> `#anchor,<boot>,<ms>,<utc>,gnss|rune\n`
  - `storagepaths::companion(out, cap, "/umbravox/sessions/WD-X/wifi.csv", "nofix.csv")` -> `/umbravox/sessions/WD-X/nofix.csv`.

- [ ] **Step 1: Failing tests**: golden rows (pin the bytes): plain SSID; SSID `a,"b"` (quoted, quote doubled, as `wiglerow` golden rows do); empty SSID; channel 36 -> frequency 5180; `firstMs` 4294967295 prints unsigned. Header and anchor bytes exactly as above. A cap one byte short returns 0. Storage path case for `nofix.csv`, and the legacy flat case.
- [ ] **Step 2: RED** (`make -C sim test_nofixrow && ./sim/test_nofixrow`).
- [ ] **Step 3: Implement.**
- [ ] **Step 4: PASS**, `make -C sim test` exit 0.
- [ ] **Step 5: Commit** `feat(nofixrow): the bytes of nofix.csv rows, header and anchor lines`

### Task 3: logging: the nofix lane and anchors

**Files:**
- Modify: `device/logging.h`, `device/logging.cpp`
- Test: `sim/test_logging.cpp`

**Interfaces:**
- Consumes: Task 1 (`splitVerdict`, `appendBatch(..., createEmpty)`, `appendLine`), Task 2 (`nofixrow::header/anchor`, `companion(..., "nofix.csv")`).
- Produces:
  - `Hooks::nofix` (`applog::Source*`, shares the wifi source's doneBits) and `Hooks::bootId` (`uint32_t`).
  - `void logging::noteAnchor(uint32_t ms, uint32_t utc, nofixrow::From from)`: keeps the latest anchor per `from` in RAM for the rest of the power-on; marks it owed to the current nofix file.
  - `uint32_t logging::bootId()`.
- Behaviour to build:
  - Nofix file = `companion(name, "nofix.csv")`, own `FileState`, own `Cursor`; reset in `newFile` (so a clash/shrink restart, a rollover and a new session all move it with the session folder).
  - `flushOnce`: wifi batch as today; if it is ok and `hk.nofix` is set, a nofix batch (`createEmpty=false`, same `limit`, same `final || rollWaiting`), then, if the nofix file is started and an anchor is owed, `appendLine` per owed anchor. Combined result: `ok` both ok, `more` either, rows summed. A nofix clash or shrink is handled like wifi's (new session folder).
  - Nofix header when the file starts: `nofixrow::header(boot)` followed by an anchor line for each anchor known then (gnss from `knownEpoch/knownEpochMs`, latest rune); those are then not owed.
  - GNSS anchor: when `noteEpoch` sees the first real date of this power-on (`knownEpoch` was 0), note a `GNSS` anchor at `(knownEpochMs, knownEpoch)`.
  - `pendingRows` counts (stop loss, forced roll) include the nofix lane.

- [ ] **Step 1: Failing tests** in `sim/test_logging.cpp` (fake wifi + fake nofix source over one row array and one doneBits, as Task 1):
  - an unlocated row with no epoch reaches `nofix.csv` after `HOLD_QUIET_MS` and never `wifi.csv`; a placed row reaches `wifi.csv` only.
  - `located after nofix release stays out of wifi.csv`.
  - a session with only placed rows has no `nofix.csv` on the fake card.
  - STOP (final) releases a held unlocated row into `nofix.csv`.
  - `noteAnchor(5000, 1766000000, RUNE)` before any nofix row: the file's header carries `#anchor,<boot>,5000,1766000000,rune`; after the file started: the line is appended at the next flush, once.
  - an anchor noted in session 1 is in session 2's nofix header (same power-on).
  - first real epoch through `tick` gives a `gnss` anchor line.
  - `restart moves nofix to the new folder`: force the wifi file shorter than committed; the next nofix rows land in the new folder's `nofix.csv` with a header.
  - `lastStopLoss` counts an unwritten nofix row when the drain is cut short.
- [ ] **Step 2: RED** (`make -C sim test_logging && ./sim/test_logging`).
- [ ] **Step 3: Implement.** Header buffer static (the loop task stack is 8 KB).
- [ ] **Step 4: PASS**, `make -C sim test` exit 0.
- [ ] **Step 5: Commit** `feat(logging): log rows without a fix to nofix.csv with time anchors`

### Task 4: device wiring: capture's nofix source and the boot id

**Files:**
- Modify: `device/capture.cpp`, `device/capture.h`, `device/prefs.h`, `device/prefs.cpp`, `device/main.cpp` (`hooks()` near line 324, `setup` before `logging::begin` near line 842)

**Interfaces:**
- Consumes: Task 1 `splitVerdict`, Task 2 `nofixrow::row`, Task 3 `Hooks::nofix/bootId`.
- Produces:
  - `applog::Source& cap::nofixSource(uint32_t boot)`: same table, lock, `count`, `capacity` and `logBits_` as `logSrc`; `verdict` = `splitVerdict(true, ...)`; `format` copies the Node under the lock, returns 0 if it is now placed (`located && firstEpoch`), else `nofixrow::row(..., nd.chan, nd.bestRssi, nd.firstMs, nd.lastMs, boot)` with `ui::authString` as `formatRow`.
  - `LogSrc::verdict` uses `splitVerdict(false, ...)` (was `holdVerdict`). `exportable` and the console dump unchanged.
  - `uint32_t prefs::nextBootId()`: reads NVS key `boot` (0 if none), stores and returns +1, written at once like `setLogging`; returns 0 if NVS is not usable.

- [ ] **Step 1:** Implement; `main.cpp` calls `nextBootId()` once in setup and sets `h.nofix = &cap::nofixSource(boot)`, `h.bootId = boot`.
- [ ] **Step 2: Build all envs**: `~/.platformio/penv/bin/pio run -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator -e ws-c5-35-engine`. Expected: 4 SUCCESS.
- [ ] **Step 3:** `make -C sim test` exit 0.
- [ ] **Step 4: Commit** `feat(capture): feed rows without a fix to the nofix lane; boot id in NVS`

### Task 5: Sigil `time`

**Files:**
- Modify: `device/sigil_wire.h`, `device/rune_session.h`, `device/rune_source.cpp`
- Test: `sim/test_sigil_wire.cpp`, `sim/test_rune_session.cpp`

**Interfaces:**
- Produces:
  - `Cmd::TIME`; `Parsed::utc` (`uint32_t`). `time <n>` with 1 to 10 digits and `1577836800 <= n <= 4102444800` parses as TIME; anything else (`time`, `time abc`, `time 12`, `time 99999999999`) is UNSUPPORTED with word `time`.
  - `size_t sigilwire::fmtTime(char* out, size_t cap, uint32_t boot, uint32_t ms)` -> `PREFIX{"t":"time","boot":<boot>,"ms":<ms>}`.
  - `virtual bool runesession::Source::timeAnchor(uint32_t utc, uint32_t nowMs, uint32_t& boot) { return false; }`. Session `case TIME`: true -> `fmtTime(boot, now)`; false -> `fmtUnsupported("time")`.
  - Device (`rune_source.cpp`, not `UMBRAVOX_CORE`): `logging::noteAnchor(nowMs, utc, nofixrow::RUNE); boot = logging::bootId(); return true;` (works with no card: the anchor waits in RAM).

- [ ] **Step 1: Failing tests**: parse cases above; `fmtTime` exact bytes; session: `time 1766000000` with a fake Source returns the reply with the fake's boot and the `now` passed in, and the fake saw utc 1766000000; default Source replies `{"t":"err","cmd":"time","why":"unsupported"}`; an inactive session treats `time 1766000000` as a known command (activates), and bad `time x` as not ours (console keeps it).
- [ ] **Step 2: RED** (`make -C sim test_sigil_wire && ./sim/test_sigil_wire`, same for `test_rune_session`).
- [ ] **Step 3: Implement.**
- [ ] **Step 4: PASS**, `make -C sim test` exit 0, 4 pio envs build.
- [ ] **Step 5: Commit** `feat(sigil): time <utc> anchors this power-on's clock for Rune`

### Task 6: wire folder `nofix/`

**Files:**
- Modify: `device/vfiles.h` (and its top comment)
- Test: `sim/test_vfiles.cpp`

**Interfaces:**
- Produces: `okName` accepts `nofix/<leaf>`; `cardPaths("nofix/WD-X.csv")` -> one path `/umbravox/sessions/WD-X/nofix.csv` (no flat fallback; a leaf not ending `.csv` -> 0); `filesIn(SESSIONS, dir)` = 3; `wireName(SESSIONS, dir, 2)` = `nofix/<leaf>.csv`. `rune_source.cpp::fileAt` already skips a name with no file (a session with no nofix.csv), no change there.

- [ ] **Step 1: Failing tests** for each case above, plus `nofix/../x.csv` and `nofix/a/b.csv` refused, and the k=0/1 names unchanged.
- [ ] **Step 2: RED**; **Step 3: Implement**; **Step 4: PASS** + `make -C sim test`; also `make -C sim test_rune_session && ./sim/test_rune_session` (listing counts).
- [ ] **Step 5: Commit** `feat(vfiles): offer each session's nofix.csv as nofix/WD-<stamp>.csv`

### Task 7: hardware gate (Waveshare, `/dev/ttyACM0`)

- [ ] Flash `ws-c5-35-engine` with `esptool --no-stub` (lessons #15); grep `Hash of data verified` x4.
- [ ] `~/.platformio/penv/bin/python tools/bootprobe.py --port /dev/ttyACM0`: 12/12 clean; scan draw median within ~14 ms; A/B against main at the merge base.
- [ ] Log for ~3 min with no GPS near APs, STOP. `tools/sdput.py /dev/ttyACM0 ls /umbravox/sessions/<WD>`: `nofix.csv` with rows, `wifi.csv` header-only.
- [ ] Console: `time <now>` -> `{"t":"time","boot":N,"ms":M}`; `files` lists `nofix/<WD>.csv`; `file get nofix/<WD>.csv` bytes match the card (sdput get). Boot id goes up by one across a reset.
- [ ] Record results in the state record; nothing claimed that was not run.

## Rune (`rune/.worktrees/nofix`, branch `umbravox-nofix` off `grimoire-seal-12`)

### Task 8: `nofix/` folder and `time` on connect

**Files:**
- Modify: `app/src/umbravox/pullcore.ts` (`okName` adds `nofix`), `desktop/vfiles.js` (`FOLDERS` adds `nofix`), `app/src/umbravox/pull.ts`, `app/src/boards/link.web.ts`
- Test: `app/src/umbravox/pullcore.test.mjs`, `desktop/vfiles.test.mjs`

**Interfaces:**
- Produces (pull.ts): `noteTimeSent(address: string, utc: number)`, `onTimeReply(address: string, j: any)`, `timeHint(address: string): { boot: number; ms: number; utc: number } | undefined` (utc = the value Rune sent; cleared by `dropCoreFiles`). Pure helper in pullcore.ts: `parseTimeReply(j, sentUtc): {boot, ms, utc} | null` (numbers only, both >= 0).
- link.web.ts: on an `info` reply whose `fw` starts `umbravox/`, send `time ${Math.floor(Date.now()/1000)}` and `noteTimeSent`; route `{"t":"time"}` to `onTimeReply`; an `err` with `cmd` `time` is dropped quietly (older firmware).

- [ ] **Step 1: Failing tests**: `addFile` accepts `nofix/WD-1.csv`, refuses `nofix/../x`; `parseTimeReply` good / missing boot / string ms; `target(base,'180E','nofix/WD-1.csv')` under `<base>/180E/nofix/`; `pulled` reports `nofix/` keys.
- [ ] **Step 2: RED** (`node --test app/src/umbravox/pullcore.test.mjs desktop/vfiles.test.mjs`); **Step 3: Implement**; **Step 4: PASS**.
- [ ] **Step 5: Commit** `feat(umbravox): pull nofix/ logs and send time on connect`

### Task 9: placement (pure)

**Files:**
- Create: `desktop/nofix.js`, `desktop/nofix.test.mjs`

**Interfaces:**
- Produces:
  - `parseNofix(text) -> { boot: number|null, anchors: {boot, ms, utc, from}[], rows: {raw, mac, ssid, auth, chan, freq, rssi, first, last, boot}[] }` (`#` lines: `#anchor,` parsed, others skipped; first non-`#` line is the column header; RFC 4180 quotes).
  - `pickAnchor(anchors, boot, hint?) -> {ms, utc} | null`: this boot's `gnss` (latest), else latest `rune`, else `hint` if `hint.boot === boot`.
  - `parseTrackCsv(text) -> {at, lat, lon}[]` (`time_utc` `YYYY-MM-DD HH:MM:SS` is UTC, `at` in ms); `parseGpx(text) -> {at, lat, lon}[]` (`<trkpt lat lon>` with `<time>`).
  - `place(rows, anchor, points) -> { placed: {row, at, lat, lon}[], unplaced: {row, reason}[] }`: `at = (anchor.utc*1000) + ((first+last)/2 - anchor.ms)`; nearest point with `|p.at - at| <= 4000`, ties to the earlier; no anchor -> all `no anchor`; none near -> `no track`. `points` sorted once, binary search.
  - `wigleRow(r, at, lat, lon) -> string`: `MAC,SSID,AuthMode,FirstSeen,Channel,Frequency,RSSI,lat,lon,0,30,,,WIFI\n`, FirstSeen `YYYY-MM-DD HH:MM:SS` UTC of `at`, lat/lon 6 decimals, SSID re-quoted as the firmware does.
  - `WIGLE_HEADER`: the two lines of `device/wigle.h` `header()` (copy them exactly).

- [ ] **Step 1: Failing tests** (fixtures as strings, rows copied from Task 2 golden bytes): anchor picks (gnss over rune; latest rune; hint only on matching boot; `anchor of another boot is ignored`); `row before the anchor places earlier`; 4000 ms in, 4001 ms out; tie to earlier; gpx point wins when nearer than track; `ssid with comma and quote` round-trips into `wigleRow`; empty file / header-only -> no rows; a malformed row is kept as unplaced (`no anchor`) rather than dropped.
- [ ] **Step 2: RED** (`node --test desktop/nofix.test.mjs`); **Step 3: Implement**; **Step 4: PASS**.
- [ ] **Step 5: Commit** `feat(umbravox): place handheld scans without GPS on Rune's tracks`

### Task 10: placing at import, counts in FILES

**Files:**
- Modify: `desktop/nofix.js` (IO part), `desktop/main.js`, `desktop/preload.js`, `app/src/umbravox/pull.ts`, `app/src/umbravox/views.tsx`
- Test: `desktop/nofix.test.mjs` (temp dir)

**Interfaces:**
- Consumes: Task 8 `timeHint`, Task 9 functions.
- Produces: `async placeAll(base, core, tracksDir, hint?) -> Record<stamp, {placed, unplaced}>`: for each `<base>/<core>/nofix/WD-*.csv` rebuild `sessions/WD-<stamp>-placed.csv` (`WIGLE_HEADER` + rows; removed when 0 placed) and `unplaced/WD-<stamp>.csv` (the nofix column header + `,reason`, raw row + `,no anchor|no track`; removed when 0), atomic (`.tmp` + rename). Points: every `tracksDir/*.csv` plus `sessions/WD-<stamp>.gpx` if pulled. IPC `umbravox-place(core, hint)` -> `placeAll(umbravoxDir(), core, trackDir(), hint)`; preload `umbravoxPlace(core, hint)`.
- pull.ts: after `markPulled`, and after a save of a `nofix/` or `sessions/*.gpx` name, call `umbravoxPlace(core, timeHint(address))` and keep the counts in `CoreFiles.placed?: Record<string, {placed, unplaced}>`. views.tsx: a `nofix/` row's value gets `· N placed · M unplaced`.

- [ ] **Step 1: Failing tests** (tmp dir): placed and unplaced files written with the right headers and rows; a rerun after a new track file appears moves rows from unplaced to placed and removes the empty unplaced file; nothing is written under `sessions/` for unplaced rows; a nofix file with no rows writes neither file.
- [ ] **Step 2: RED**; **Step 3: Implement**; **Step 4: PASS**, then `node --test app/src/umbravox/pullcore.test.mjs desktop/*.test.mjs` all pass and the app type-checks (`npx tsc --noEmit -p app` or the repo's own check).
- [ ] **Step 5: Commit** `feat(umbravox): place nofix rows at import; counts in the FILES panel`
- [ ] **Step 6: Owner check (not claimed by us):** with Rune recording a track, import from the handheld; the FILES panel shows counts; the placed CSV is on Uploads; the unplaced file is not.
