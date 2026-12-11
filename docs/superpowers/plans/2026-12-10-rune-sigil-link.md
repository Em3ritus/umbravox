# UMBRAVOX speaks Sigil (Rune support) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Rune finds an UMBRAVOX hub (the Waveshare 3.5" handheld, or a new screenless core) over Bluetooth or USB as a Sigil-protocol core, gets its and its nodes' sightings, node list and status, and controls it; plus the matching Rune pull request.

**Architecture:** A pure, host-tested Sigil wire layer (`device/sigil_wire.h`) and a pure session layer (`device/rune_session.h`) that pulls from an abstract `Source`. On the device, `device/rune_source.cpp` implements `Source` over the existing tables (capture, blescan, meshcore, gnss, enrollment). The BLE bridge gains a third mode, RUNE, that carries the session over a Sigil-UUID GATT service; the USB console carries a second session. A new screenless core entry point (`device/core_main.cpp`) reuses the same pieces.

**Tech Stack:** C++17 (Arduino-ESP32 on ESP32-C5, PlatformIO), host tests in `sim/` (g++, `make -C sim`), TypeScript/React Native for the Rune PR (`npx tsc --noEmit`).

**Spec:** `docs/superpowers/specs/2026-12-10-rune-sigil-link-design.md` (approved 2026-12-10). Executors read both.

## Global Constraints

- Passive only: no transmit-side tools. The only radio output added is our own GATT server and our own fleet's ESP-NOW.
- Work in worktree `.worktrees/rune-interop`, branch `rune-interop`. Never push, merge, open a PR or comment on GitHub unless the owner says so in that turn.
- Every commit ends with exactly one trailer: `Co-Authored-By: Claude <noreply@anthropic.com>` (no model name, no session line).
- No owner home path, username or email in tracked files: `git grep -nE "/home/[a-z]+"` must stay empty.
- Tests first; show RED before GREEN. Run host tests as `make -C sim <test> && ./sim/<test>` (never grep stale output).
- Protocol pins: Rune `main` at `f23df4d`, sigil-sense at `439d4b8`. Sigil line prefix `@SIGIL ` (with the space). Sigil BLE UUIDs: service `53494749-4c53-454e-5345-000000000000`, CMD `53494749-4c53-454e-5345-000000000001`, EVT `53494749-4c53-454e-5345-000000000002` (verify against `ble_ctl.c` `SIGIL_UUID`, which is little-endian bytes). No OTA characteristic, ever.
- Identity: `info.fw` = `"umbravox/<version>"`, `info.board` starts `umbravox-`, `info.ota` = `false`. Advertised name `UMBRAVOX-XXXX` (upper case: Rune's GhostLink matcher `/^Umbravox-/` must not match it).
- Freshness: never send a sighting older than 60 s (`bridgewire::AP_FRESH_MS`).
- Hardware gate after any firmware change on the handheld: `~/.platformio/penv/bin/python tools/bootprobe.py`; median scan draw ~12 ms, above ~14 ms is a regression. The Waveshare flashes with `esptool --no-stub`, never `pio -t upload`.
- Screenless core pairing: Just Works only while a pairing window opened by a BOOT-button press is open; bonded hosts always; USB needs none.

## Review Focus

1. **Odd SSIDs and BLE names** (quotes, backslashes, control bytes, invalid UTF-8, 32-byte SSIDs, empty/hidden): every line must still be one valid JSON object, or Rune's `JSON.parse` drops it silently. Pinned in Task 1 (`json_escapes_hostile_names`).
2. **A plain console user, and Rune probing USB:** Rune auto-opens Espressif USB ports and sends `info`. Our uppercase console commands must behave exactly as before, and no `@SIGIL` lines appear until a Sigil command arrives. Pinned in Task 3 (`usb_session_silent_until_sigil_command`) and Task 6 (console regression check).
3. **Reconnects:** Rune drops and reconnects, then sends `stream on` again. No backlog from the old link, no stale sightings, `info` answered again. Pinned in Task 3 (`reset_drops_backlog_and_stream`).
4. **Many nodes / node churn:** more nodes than fit in one line, and nodes appearing and expiring quickly. The `cluster` line stays valid JSON within `MAX_LINE`, `nodes` carries the true count, and each join/loss produces one event. Pinned in Task 3 (`cluster_list_truncates_but_counts_all`, `node_events_once_per_change`).
5. **A stranger near the screenless core:** an unbonded host outside the pairing window gets no service. Pinned in Task 4 (`unbonded_outside_window_refused`).

---

### Task 1: Sigil wire format (records out)

**Files:**
- Create: `device/sigil_wire.h` (pure; no Arduino)
- Test: `sim/test_sigil_wire.cpp`; Modify: `sim/Makefile` (rule + add to `TESTS`)

**Interfaces:**
- Produces (namespace `sigilwire`):
  - `constexpr const char* PREFIX="@SIGIL "; constexpr size_t MAX_LINE=bridgewire::MAX_LINE;` and the three UUID strings `SVC`, `CMD`, `EVT`.
  - `struct Pos { bool valid=false; int32_t lat7=0, lon7=0; float alt=0; uint8_t fix=0; uint8_t sats=0; float speed=0; };`
  - `struct BleSight { uint8_t mac[6]{}; char name[32]{}; int8_t rssi=0; bool randomAddr=false; uint32_t at=0; };`
  - `struct NodeInfo { char id[5]{}; uint32_t rx=0; uint32_t ageS=0; };`
  - `struct Info { const char* board; char id[5]; const char* fw; bool gps; bool pairOpen; uint8_t band; /*0 2g4,1 5g,2 dual*/ };`
  - `size_t jsonQuote(char* out,size_t cap,const char* s,size_t maxIn);` returns length incl. quotes, 0 if it does not fit.
  - `const char* encName(uint16_t auth);` Sigil vocabulary from `cl_enc_name`: `UNKNOWN OPEN WEP WPA WPA2 WPA3 WPA2/WPA3 OWE` (EAP → `WPA2`, as Sigil).
  - Each formatter writes one full line `@SIGIL {...}\n` and returns its length, 0 on overflow:
    `fmtInfo(char*,size_t,const Info&)`, `fmtWifi(char*,size_t,const bridgewire::Ap&,const Pos&)`, `fmtBle(char*,size_t,const BleSight&,const Pos&)`, `fmtGps(char*,size_t,const Pos&)`, `fmtStat(char*,size_t,unsigned wifi,unsigned ble,unsigned upS,int ch,bool run)`, `fmtDrive(char*,size_t,bool run)`, `fmtChans(char*,size_t,const uint8_t* chans,int n)` (always `"mode":"auto"`), `fmtChansRefused(char*,size_t)`, `fmtCluster(char*,size_t,const char* selfId,unsigned nodesTotal,const NodeInfo* list,int n,uint32_t rx)`, `fmtClusterEvent(char*,size_t,const char* ev,const char* nodeId)`, `fmtLoraAbsent(char*,size_t)`, `fmtUnsupported(char*,size_t,const char* cmd)`.

Field sets, copied from sigil-sense `439d4b8` (`sigil_proto.c`, `sigil_sense.c` `emit_info`, `cmd_cluster`):
- info: `t board id fw chip screen sd gps 5g band role pair_open app ota` with `chip:"esp32c5"`, `role:"core"`, `app:"umbravox"`, `ota:false`.
- wifi: `t mac ssid ch rssi enc` then, only when `Pos.valid`, `lat lon alt gps` (lat/lon `%.6f`, `gps` = fix).
- ble: `t mac name rssi atype` (`"random"`/`"public"`), same optional position.
- gps: `t fix sats lat lon alt spd`. stat: `t wifi ble up ch run`. drive: `t run`.
- cluster: `t id role:"core" linked:true nodes home rx tx drop list:[{id,rx,age}]` (`home`,`tx`,`drop` = 0); add list entries only while the line stays under `MAX_LINE`; `nodes` is always the true total.
- cluster event: `{"t":"cluster","ev":"node_join"|"node_lost","node":"<id>"}`. lora: `{"t":"lora","present":false}`. unsupported: `{"t":"err","cmd":<quoted>,"why":"unsupported"}`. chans refused: `{"t":"chans","ok":false}`.

Contract note (deviation from the spec's wording): Rune's repo is private, so its parser is not copied into this
public repo. Instead the expected lines are golden strings in `sim/test_sigil_wire.cpp`, each with a comment naming
the Rune `f23df4d` / sigil-sense `439d4b8` source line it matches; moving a pin means re-reading those lines and
updating the goldens. The end-to-end run against Rune in Task 10 is the real contract check.

- [ ] **Step 1: Write the failing tests** in `sim/test_sigil_wire.cpp` (plain `assert`, like `test_ble_bridge.cpp`):
  - `info_identity`: line starts `@SIGIL {"t":"info","board":"umbravox-`, contains `"fw":"umbravox/2.0.0"`, `"ota":false`, `"role":"core"`, ends `}\n`.
  - `wifi_with_and_without_fix`: with `Pos{true,371000000,-1222000000,9.0f,3}` contains `"lat":37.100000,"lon":-122.200000` and `"gps":3`; with `Pos{}` contains no `"lat"`.
  - `json_escapes_hostile_names` (Review Focus 1): SSIDs `a"b`, `a\b`, bytes `0x01 0x1f 0x7f`, `0xff 0xfe` (invalid UTF-8), a 32-byte SSID, and empty; each output parsed by a minimal JSON validator in the test (balanced quotes/escapes, no raw byte < 0x20) and `"ssid":""` for empty. Invalid UTF-8 bytes become `\u00XX`.
  - `enc_vocabulary`: `encName` of OPEN, WEP, WPA, WPA2, WPA3, WPA2|WPA3+PSK, OWE, EAP gives `OPEN WEP WPA WPA2 WPA3 WPA2/WPA3 OWE WPA2` (use `ui::AUTH_*` from `ui/wifi_auth.h`).
  - `cluster_list_truncates_but_counts_all` (Review Focus 4): 40 nodes → length `< MAX_LINE`, valid JSON, `"nodes":40`, list has fewer than 40 entries and ends `]}\n`.
  - `overflow_returns_zero`: every formatter with `cap=8` returns 0 and leaves `out[0]==0`.
- [ ] **Step 2: Run** `make -C sim test_sigil_wire && ./sim/test_sigil_wire`. Expected: compile failure (`sigil_wire.h` missing).
- [ ] **Step 3: Implement** `device/sigil_wire.h` with the interfaces above.
- [ ] **Step 4: Run** the same command. Expected: all asserts pass, exit 0.
- [ ] **Step 5: Commit** `feat(rune): Sigil wire records (info, wifi, ble, gps, stat, cluster)`.

### Task 2: Sigil commands in

**Files:** Modify `device/sigil_wire.h`; Test `sim/test_sigil_wire.cpp`.

**Interfaces:**
- Produces: `enum Cmd:uint8_t { NONE, STREAM_ON, STREAM_OFF, INFO, STAT, GPS, CLUSTER, CLUSTER_ACCEPT, SCAN, STOP, BAND, CHANS_QUERY, CHANS_SET, LORA, UNSUPPORTED };`
  `struct Parsed { Cmd cmd=NONE; uint8_t band=2; bool wifi=true, ble=true; char word[16]{}; };`
  `Parsed parseCmd(const char* line);` trims `\r\n` and spaces; accepts bare words and `{"cmd":"..."}` objects like `sigil_parse_cmd`.
- Mapping: `stream on|off`, `info`/`id` → INFO, `stat`, `gps`, `cluster` (also `role`, `role core`) → CLUSTER, `cluster accept` → CLUSTER_ACCEPT, `scan` / `{"cmd":"scan","wifi":..,"ble":..}` → SCAN with flags, `stop`, `band`/`{"cmd":"band","v":"2g4|5g|dual"}` → BAND, `chans` → CHANS_QUERY, `chans auto` / `chans 1,6,11` → CHANS_SET, `lora` → LORA. Any other lowercase word (`ota`, `upload`, `set`, `logs`, `log`, `bonds`, `unpair`, `mode`, `hop`, `role node`, ...) → UNSUPPORTED with `word` filled. A line starting with an upper-case letter, or empty, → NONE (it belongs to our console).
- [ ] **Step 1: Write failing tests:** `parse_each_command` (every mapping above, incl. JSON forms and `"wifi":false`), `ota_is_only_unsupported` (`ota`, `{"cmd":"ota"}` → UNSUPPORTED), `uppercase_is_ours` (`SDCAT`, `BRIDGE`, `GPS` → NONE), `junk_is_safe` (200-byte line, embedded NUL, `{"cmd":` unterminated → UNSUPPORTED or NONE, never crash).
- [ ] **Step 2: Run** `make -C sim test_sigil_wire && ./sim/test_sigil_wire`. Expected: FAIL (`parseCmd` undefined).
- [ ] **Step 3: Implement** `parseCmd`.
- [ ] **Step 4: Run** again. Expected: PASS.
- [ ] **Step 5: Commit** `feat(rune): parse Sigil commands; unknown ones answered as unsupported`.

### Task 3: Rune session (pure)

**Files:** Create `device/rune_session.h`; Test `sim/test_rune_session.cpp`; Modify `sim/Makefile`.

**Interfaces:**
- Consumes: Task 1 and 2 (`sigilwire::*`), `bridgewire::Ap`, `bridgewire::stale`.
- Produces (namespace `runesession`):
  ```cpp
  struct Source {                       // implemented on the device by rune_source.cpp (Task 6), by a fake in tests
    virtual int  nextAp(uint32_t& cursor, uint32_t& gen, bridgewire::Ap& out, uint32_t now) = 0;   // 1 got, 0 skip, -1 end of pass
    virtual int  nextBle(uint32_t& cursor, uint32_t& gen, sigilwire::BleSight& out, uint32_t now) = 0;
    virtual sigilwire::Pos fix() = 0;
    virtual int  nodes(sigilwire::NodeInfo* out, int max) = 0;   // live nodes; returns the total even if > max
    virtual void counts(unsigned& wifi, unsigned& ble, int& ch) = 0;
    virtual void plan(uint8_t* chans, int& n) = 0;
    virtual sigilwire::Info info() = 0;
    virtual bool openEnroll() = 0;        // false if it cannot open now
    virtual ~Source() = default;
  };
  using Put = bool(*)(void* ctx, const char* line);   // false = no room, try again later
  struct Session { bool active=false, stream=false, run=true; uint8_t band=2; uint32_t apCur=0, apGen=0, bleCur=0, bleGen=0, statAt=0, gpsAt=0; char known[24][5]{}; int nKnown=0; char pending[sigilwire::MAX_LINE]{}; };
  void reset(Session&);                                             // link dropped: back to defaults, nothing pending
  void command(Session&, Source&, const char* line, uint32_t now, Put, void* ctx);
  void pump(Session&, Source&, uint32_t now, unsigned budget, Put, void* ctx);   // at most `budget` lines per call
  ```
- Behaviour: `command` marks the session `active` on the first non-NONE command; INFO → info line; STAT/GPS/CLUSTER → that record; CLUSTER_ACCEPT → `openEnroll()` then a cluster line; SCAN → `run=true` + `drive`; STOP → `run=false` + `drive`; BAND → set export band filter + `info`; CHANS_QUERY → `fmtChans(plan)`; CHANS_SET → `fmtChansRefused` (our planner owns channels); LORA → absent; UNSUPPORTED → `fmtUnsupported`; STREAM_ON/OFF → flag only. `pump` does nothing unless `active`; then, in order: a line that previously did not fit (`pending`), node join/lost events (diff of `nodes()` ids against `known`), `stat` every 5 s, `gps` every 5 s while `fix().valid`, then, only if `stream && run`, alternating Wi-Fi and BLE sightings that pass the band filter and are fresh, stamped with `fix()`.
- [ ] **Step 1: Write failing tests** with a `FakeSource` (vectors of APs/BLE/nodes, settable fix, counter of `openEnroll` calls) and a recording `Put` (vector of strings, optional capacity):
  - `usb_session_silent_until_sigil_command` (Review Focus 2): pump 100× with data available → 0 lines; `command("SDCAT 3")` → still 0; `command("info")` → 1 info line, then pump emits stat.
  - `stream_gates_sightings`: active, `stream=false` → no wifi/ble lines; `stream on` → wifi and ble lines; `stop` → `drive` `run:false` and no more sightings; `scan` → resumes.
  - `stale_never_sent`: an AP with `at = now - 61000` never appears.
  - `positions_follow_fix`: fix valid → sighting lines contain `"lat"`; fix invalid → none do.
  - `band_filters_export_only`: `{"cmd":"band","v":"5g"}` → only channels ≥ 36 sent.
  - `node_events_once_per_change` (Review Focus 4): nodes A,B → two `node_join`; same again → none; B gone → one `node_lost`; 30 nodes churned → every change reported once, `known` never overflows (cap 24: beyond it, events are skipped but `cluster` still counts all).
  - `cluster_accept_opens_enrollment`: one `openEnroll` call and a cluster line.
  - `reset_drops_backlog_and_stream` (Review Focus 3): with a `Put` that refuses, a pending line exists; `reset()` → nothing pending, `stream=false`, `active=false`; next `info` is answered.
  - `budget_respected`: `pump(...,budget=3)` emits ≤ 3 lines.
  - `unsupported_answers_cleanly`: `ota` → one `{"t":"err","cmd":"ota","why":"unsupported"}` line, no other effect.
- [ ] **Step 2: Run** `make -C sim test_rune_session && ./sim/test_rune_session`. Expected: FAIL (missing header).
- [ ] **Step 3: Implement** `device/rune_session.h`.
- [ ] **Step 4: Run** again. Expected: PASS.
- [ ] **Step 5: Commit** `feat(rune): transport-free Rune session (records, events, streaming)`.

### Task 4: Pairing window for the screenless core (pure)

**Files:** Modify `device/ble_bridge_auth.h`; Test `sim/test_ble_bridge.cpp` (extend).

**Interfaces:**
- Produces (namespace `bridgeauth`): `struct PairWindow { uint32_t until=0; bool open=false; void openFor(uint32_t now,uint32_t ms); bool isOpen(uint32_t now) const; void close(); };` with `constexpr uint32_t PAIR_WINDOW_MS=120000;` and `bool mayPairNew(bool headless,const PairWindow&,uint32_t now);` (true on the handheld, where the passkey is the gate; on the headless core only while the window is open). `constexpr unsigned MAX_BONDS=4;` and `constexpr uint32_t FORGET_HOLD_MS=5000;`.
- [ ] **Step 1: Write failing tests:** `window_opens_and_expires` (open at t, open at t+119999, closed at t+120000, wrap-safe around `0xFFFFFFFF`), `unbonded_outside_window_refused` (Review Focus 5: `mayPairNew(true,closed,now)==false`, `mayPairNew(true,open,now)==true`, `mayPairNew(false,closed,now)==true`).
- [ ] **Step 2: Run** `make -C sim test_ble_bridge && ./sim/test_ble_bridge`. Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run.** Expected: PASS (existing bridge tests too).
- [ ] **Step 5: Commit** `feat(bridge): pairing window for a screenless core`.

### Task 5: RUNE as a third bridge app in settings

**Files:** Modify `ui/model.h:117` (comment: `3 Rune`), `ui/nav.cpp:397-398` (cycle 1→2→3→1), `ui/settings_controls.h:71,86` (label `RUNE`; knob step cycles three), `ui/mesh_render.h:110` (`RUNE`), `device/prefs.cpp:84` (clamp stored value to 1..3, else 1), `device/ble_bridge_protocol.h` (`enum Mode { OFF, WARDRIVEGO, BISCUIT, RUNE }`); Tests `sim/test_settings_controls.cpp`, `sim/test_settings.cpp`, `sim/test_ble_bridge.cpp`.

**Interfaces:** Produces `bridgewire::RUNE == 3`; `ui::Settings::bridgeApp` may be 3.
- [ ] **Step 1: Write failing tests:** knob/nav cycle `1→2→3→1` with `bleBridge` following `bridgeApp` while on; label for 3 is `RUNE`; settings comparator sees a change 2→3; `identity(RUNE)` exposes neither WarDriveGo nor Biscuit (`wdVisible=false, biscuitVisible=false`) and model `UMBRAVOX`; `selectServices(RUNE, ...)` hides both old services.
- [ ] **Step 2: Run** `make -C sim test_settings_controls test_settings test_ble_bridge && ./sim/test_settings_controls && ./sim/test_settings && ./sim/test_ble_bridge`. Expected: FAIL.
- [ ] **Step 3: Implement.** If the 2.0 built-in theme or `sim` baseline renders the ATTUNE bridge label, run `make -C sim regress` and list which images changed (expected: none, the label only changes when RUNE is chosen).
- [ ] **Step 4: Run** the tests. Expected: PASS.
- [ ] **Step 5: Commit** `feat(bridge): RUNE as a third bridge app in ATTUNE > BRIDGE`.

### Task 6: Device glue: Source, RUNE GATT service, USB session (handheld)

**Files:**
- Create: `device/rune_source.h`, `device/rune_source.cpp` (implements `runesession::Source`), `device/fw_version.h` (`constexpr const char* UMBRAVOX_VERSION="2.0.0";`, plus a line in `docs/RELEASE-MAINTENANCE.md` to bump it with releases)
- Modify: `device/blescan.h/.cpp` (add `int bridgeNext(uint32_t& cursor,uint32_t& gen,sigilwire::BleSight& out,uint32_t now);`, bounded like `cap::bridgeNext`: ≤32 entries per call, copied under the table's lock), `device/ble_bridge.cpp` (RUNE mode), `device/main.cpp` (console + USB session), `platformio.ini` (add `+<rune_source.cpp>` to the handheld env's `build_src_filter` if needed)

**Interfaces:**
- Consumes: Tasks 1–5. `cap::bridgeNext`, `cap::bridgePlan`, `meshcore::count()/node(i)` (`NodeRec.mac`, `lastMs`, `recs`), `ui::gnss::fix()`, `enroll::open(now)` (main.cpp today; Task 7 moves it).
- Produces: `runesession::Source& runesource::source();`; node id = last two MAC bytes as 4 upper-hex chars; `Info.board="umbravox-ws-c5-35"`, `Info.id` = last two BT MAC bytes.
- RUNE mode in `ble_bridge.cpp`: create a third service with `sigilwire::SVC`, `EVT` (notify) and `CMD` (write, `WRITE_SEC`); include it in the visibility selection (`selectServices` gains the RUNE service); advertise `sigilwire::SVC` in the advertisement and the name `UMBRAVOX-XXXX` in the scan response; DIS model `UMBRAVOX`, firmware revision `UMBRAVOX_VERSION` in RUNE mode only (other modes keep `99.99.99`). Unframed notifications (no GhostLink header), split by MTU like Biscuit. On subscribe: `runesession::reset`, then answer as if `info` arrived. RX lines go to `runesession::command`; each tick calls `runesession::pump(..., budget=2, put-into-outbox)`. Passkey pairing unchanged on the handheld.
- USB in `main.cpp`: before the existing uppercase dispatch, `sigilwire::parseCmd(line)`; if not NONE, hand it to a second `runesession::Session usb` with a `Put` that writes to `Serial`; the main loop calls `pump(usb,...,budget=2)` each pass. Existing commands unchanged.
- [ ] **Step 1: Write the failing test for `blescan` iteration** only if blescan's table logic is reachable from `sim` (check `sim/Makefile` for blescan); otherwise state in the commit message that it is covered by the end-to-end check in Task 10.
- [ ] **Step 2: Implement** the files above.
- [ ] **Step 3: Build** `~/.platformio/penv/bin/pio run -e ws-c5-35-v2 -e ws-c5-35-engine -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator -e xiao-c5-node`. Expected: all SUCCESS; report ws-c5-35-v2 flash size vs `4218556 of 6291456`.
- [ ] **Step 4: Host suite** `make -C sim test`. Expected: all pass (about 25 min; run in background).
- [ ] **Step 5: Console regression check on the board (owner present):** flash ws-c5-35-v2 with `esptool --no-stub`; on the console `BRIDGE`, `GPS`, `SDLS` behave as before and print no `@SIGIL` lines; `info` prints one `@SIGIL {"t":"info",...}` line.
- [ ] **Step 6: Hardware gate** `~/.platformio/penv/bin/python tools/bootprobe.py` with the bridge OFF and again with RUNE selected and Rune connected (Task 10 setup). Expected: 12/12 boots, median scan draw ≤ ~14 ms in both. Paste the summary lines.
- [ ] **Step 7: Commit** `feat(rune): RUNE bridge mode and USB Sigil session on the handheld`.

### Task 7: Move enrollment out of main.cpp

**Files:** Create `device/enroll.h`, `device/enroll.cpp` (the `enroll` namespace from `device/main.cpp:920` onwards, unchanged in behaviour); Modify `device/main.cpp`, `platformio.ini` (`+<enroll.cpp>` where main.cpp builds).

**Interfaces:** Produces `namespace enroll { void open(uint32_t now); void reset(uint32_t now); void setNet(uint8_t); void tick(uint32_t now); bool active(uint32_t now); uint32_t secsLeft(uint32_t now); }` plus whatever main.cpp calls today (keep names). Dependencies main.cpp provided implicitly become parameters or small hooks; no new globals in headers.
- [ ] **Step 1: Build all envs** (command in Task 6 Step 3). Expected: SUCCESS, identical behaviour.
- [ ] **Step 2: Host suite** `make -C sim test_enrollwin test_mesh && ./sim/test_enrollwin && ./sim/test_mesh`. Expected: PASS.
- [ ] **Step 3: Hardware check (owner present):** enroll one XIAO node on the handheld (MENU path as today); it joins; bootprobe passes.
- [ ] **Step 4: Commit** `refactor(enroll): move enrollment out of main.cpp for reuse`.

### Task 8: Screenless core

**Files:**
- Create: `device/core_main.cpp` (modelled on `device/coord_main.cpp`'s structure, but the core role: own Wi-Fi capture via `cap`, `blescan`, `meshcore` over the full band like the handheld when it runs the mesh alone, `enroll`, `ble_bridge` fixed to RUNE, USB session, optional `gpstrack` when a GPS UART is configured)
- Modify: `platformio.ini` (new `[env:xiao-c5-core]` extending `env:xiao-c5-node`, and `[env:c5-devkit-core]` extending `env:c5-usb-node`, both `-DUMBRAVOX_CORE` and the core's `build_src_filter`), `device/ble_bridge.cpp` gate `#if (defined(WS_C5_35) && defined(UMBRAVOX_SCAN_ENGINE)) || defined(UMBRAVOX_CORE)`, `device/ble_bridge.cpp` headless pairing (`ESP_IO_CAP_NONE`, bonding on; refuse a new pairing unless `bridgeauth::mayPairNew(true, window, now)`; at most `MAX_BONDS`), `device/rune_source.cpp` (`Info.board` = `umbravox-core-xiao` / `umbravox-core-devkit`, `screen:false`, `sd:false`), `.github/workflows/ci.yml` (build both envs)
- Persistence: the mesh net id and enrolled state in NVS via `device/prefs.cpp` (reuse what the handheld stores; add keys only if missing). A core whose net was never formed opens enrollment at power-up.
- BOOT button: short press opens both the pairing window (`PAIR_WINDOW_MS`) and node enrollment; a hold of `FORGET_HOLD_MS` forgets all bonds. LED: slow blink = idle, fast blink = a window is open, solid = a host is connected (if the board has no user LED, say so and skip).
- PSRAM: the bridge's `State` is allocated in PSRAM; if the board has none, fall back to internal RAM and log the size, or refuse with a clear log line. Measure free heap at idle with a host connected.

- [ ] **Step 1: Write failing host tests** for any pure logic added here (button press/hold classification as `inline` functions in a new `device/core_button.h` with `sim/test_core_button.cpp`: press < 1 s = OPEN, ≥ 5 s = FORGET, bounce < 30 ms ignored).
- [ ] **Step 2: Run** `make -C sim test_core_button && ./sim/test_core_button`. Expected: FAIL.
- [ ] **Step 3: Implement** the files above.
- [ ] **Step 4: Run** the host test (PASS) and build `pio run -e xiao-c5-core -e c5-devkit-core` plus all envs from Task 6. Expected: SUCCESS; report flash and static RAM.
- [ ] **Step 5: Commit** `feat(core): screenless UMBRAVOX core with a Rune link`.
- [ ] **Step 6 (when the owner has the boards):** flash each core over USB; check: Rune finds it over USB with no pairing; over BLE it refuses to pair until BOOT is pressed, then pairs and reconnects after a power cycle without a press; `cluster accept` from Rune lets a XIAO node join; the node appears in Rune's list; power-cycle keeps the node. Record results in `docs/RUNE.md`.

### Task 9: Docs

**Files:** Create `docs/RUNE.md` (user guide: what Rune is, turning on the RUNE bridge on the handheld, pairing code, the screenless core's BOOT button and LED, USB, what Rune shows, what it cannot do: no OTA, channels are planned by UMBRAVOX); Modify `docs/BLE-BRIDGE.md` (RUNE mode section, protocol pins), `README.md` (one line + link), `CHANGELOG.md` (new `## Unreleased` above `v2.0.0 (unreleased)` with the RUNE bridge and screenless core).
- [ ] **Step 1: Write** the docs, short and plain.
- [ ] **Step 2: Check** `git grep -nE "/home/[a-z]+"` is empty and every command quoted in `docs/RUNE.md` exists in the code (`git grep` each).
- [ ] **Step 3: Commit** `docs(rune): connecting UMBRAVOX to Rune`.

### Task 10: Rune pull request branch and end-to-end check

**Files (in a full clone of `Cvlt-of-Baph0Mau5/rune` at `../rune` next to this repo, branch `umbravox-sigil` off `main` `f23df4d`):**
- Modify `app/src/boards/link.web.ts` (`case 'info'`: name `UMBRAVOX-${j.id}` when `String(j.fw).startsWith('umbravox/')`), `app/src/umbravox/views.tsx` (list Sigil-protocol UMBRAVOX boards too, mode `Rune link`; show `cnodes` with rx and age; a "Let nodes join" `HudButton` that sends `cluster accept`; replace the wrong `BRIDGE BISCUIT or BRIDGE WARDRIVEGO` text with: turn BRIDGE on in the header and pick RUNE under ATTUNE > BRIDGE, or plug a screenless core into USB), wherever Rune lists plain Sigil boards (`otherMaker` in `app/src/biscuit/views.tsx` or the Sigil list) so an UMBRAVOX is not shown twice, `docs/protocols/mochinet-and-umbravox.md` (this repo's Umbravox, the RUNE mode, pairing, the screenless core).
- Rules from that repo: `npx tsc --noEmit` in `app/`; no linter; never `npx expo lint`; no keys, logs, tracks or MACs in commits. Commits authored as the owner's GitHub identity with our one trailer.
- [ ] **Step 1: Clone** `gh repo clone Cvlt-of-Baph0Mau5/rune ../rune && git -C ../rune checkout -b umbravox-sigil f23df4d`.
- [ ] **Step 2: Implement** the changes above.
- [ ] **Step 3: Typecheck** `cd ../rune/app && npm ci && npx tsc --noEmit`. Expected: no errors.
- [ ] **Step 4: Run Rune from the checkout** `cd ../rune/desktop && npm ci && npm start` (the installed Rune 1.2.0 stays untouched).
- [ ] **Step 5: End to end with the handheld (owner present):** RUNE selected; Rune finds `UMBRAVOX-XXXX`, asks for the code, pairs; the Umbravox tab shows it with its nodes; Drive start/stop works; APs and BLE devices reach the map; `cluster accept` opens enrollment on the handheld; unplug-replug and Bluetooth off/on recover; USB: Rune finds the handheld on its USB port and the console still works; WarDriveGo and Biscuit modes still work with Rune. Re-run bootprobe with Rune connected (Task 6 Step 6).
- [ ] **Step 6: Commit** in `../rune` `feat(umbravox): UMBRAVOX cores over the Sigil protocol`. Do not push. Report the branch and diff stat; the owner decides when to push and open the PR.
- [ ] **Step 7:** In this repo, commit any fixes found end to end (each with its failing test first).
