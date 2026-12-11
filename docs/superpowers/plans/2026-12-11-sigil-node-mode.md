# Sigil node mode Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An UMBRAVOX node, switched with `mesh sigil`, joins a sigil-sense core as a cluster member and delivers its Wi-Fi captures to it.

**Architecture:** A header-only wire codec (`device/sigil_wire.h`) and a pure, time-driven node state machine (`device/sigil_node.h`), both host-tested in `sim/`. A small console parser (`device/node_console.h`) picks the mode, saved in NVS. A new runtime file (`device/sigil_run.cpp`) drives the radio from the state machine; `node_main.cpp` hands over to it at boot when the mode is Sigil.

**Tech Stack:** C++ (Arduino-ESP32 on ESP32-C5, PlatformIO), host tests built with the `sim/Makefile` (g++).

**Spec:** `docs/superpowers/specs/2026-12-11-sigil-node-mode-design.md` (read it first: the wire format and timing are there).

## Global Constraints

- Passive only: in Sigil mode the node transmits nothing but the Sigil ESP-NOW frames; active discovery (probe requests) stays off.
- UMBRAVOX mode is unchanged: `mesh::VERSION` stays 4, `mesh.h` is not edited, default mode is UMBRAVOX.
- Do not copy sigil-sense code. Write from the spec's wire description; cite `cluster.c` / `cluster_proto.c` lines in comments where useful.
- Never flash, write to or reconfigure the Sigil board (advertises Sigil-9484). The owner sets its role to CORE.
- Commit trailer, exactly one line: `Co-Authored-By: Claude <noreply@anthropic.com>`. No model name, no session line.
- Run a test as `make -C sim test_X && ./sim/test_X` (never grep stale build output). Show RED before GREEN.
- Wire timing values: home channel default 6; discovery sweep 6, 1, 11; SEEK every 700 ms; scan window 2000 ms; home check-in listen 180 ms; core timeout 12000 ms; fallback dwell 300 ms.
- SEEK caps `0x03` (2.4 + 5 GHz, no GPS); SEEK fw `0x0200`.

## Review Focus

1. A second Sigil core in range while paired: its BEACON/ASSIGN/STOP must not steal or stop the node (Task 2 test `foreign_core_ignored`).
2. A malformed or hostile ASSIGN (home channel 0 or > 14, channel 0 or 200, nch 0): never park on an invalid channel (Task 2 test `assign_sanitised`).
3. `millis()` wrap: timeouts and windows still work across 0xFFFFFFFF (Task 2 test `wraps_millis`).
4. A busy sweep fills the queue: drops are counted, nothing blocks, and a hidden-SSID repeat does not erase a name already queued (Task 2 test `queue_full_and_hidden_name`).
5. Console noise: unknown words, an overlong line, `\r\n` endings, or the current mode re-entered must not reboot (Task 3 tests).

---

### Task 1: Sigil wire codec

**Files:**
- Create: `device/sigil_wire.h`
- Test: `sim/test_sigil_wire.cpp`
- Modify: `sim/Makefile` (rule `test_sigil_wire: test_sigil_wire.cpp ../device/sigil_wire.h ../ui/wifi_auth.h`, add to `TESTS`)

**Interfaces:**
- Produces (namespace `sigilwire`, all `inline`, no Arduino/ESP-IDF includes):
  - `constexpr int HDR = 4, MAX_PAYLOAD = 250, MAX_CHANS = 24, MAX_NAME = 32;`
  - `enum Type : uint8_t { SEEK = 1, BEACON = 2, ASSIGN = 3, HEARTBEAT = 4, DATA = 5, DATA_ACK = 6, STOP = 7 };`
  - `constexpr uint8_t CAP_2G4 = 0x01, CAP_5G = 0x02;`
  - `struct Assign { uint8_t band; uint16_t dwellMs; uint8_t homeCh; uint8_t nch; uint8_t chans[MAX_CHANS]; };`
  - `struct Rec { uint8_t mac[6]; int8_t rssi; uint8_t channel; uint8_t sec; uint8_t nameLen; char name[MAX_NAME]; };` (Wi-Fi only, never a position)
  - `int frameType(const uint8_t* buf, int len);` → type, or -1 if shorter than 4 or not `'S','G',1`
  - `int encSeek(uint8_t* out, int cap, uint8_t caps, uint16_t fw);` → length or -1
  - `int encHeartbeat(uint8_t* out, int cap, uint16_t wifiUniq, uint16_t bleUniq);` (from_core byte 0)
  - `bool decBeacon(const uint8_t* buf, int len, uint32_t& clusterId, uint8_t& homeCh, uint8_t& nodeCount);`
  - `bool decAssign(const uint8_t* buf, int len, Assign& a);`
  - `bool decDataAck(const uint8_t* buf, int len, uint16_t& seq);`
  - `bool isStop(const uint8_t* buf, int len);`
  - `struct Batch { uint8_t buf[MAX_PAYLOAD]; int len; uint8_t nrec; };`
  - `void batchBegin(Batch& b, uint16_t seq); bool batchAdd(Batch& b, const Rec& r); int batchFinish(Batch& b);` (finish → length, -1 if empty)
  - `uint8_t secCode(uint16_t authBits);` (`ui::AuthBits` → Sigil code)

- [ ] **Step 1: Write the failing tests** in `sim/test_sigil_wire.cpp`, same `check()` style as `sim/test_mesh.cpp`. Byte vectors (hex):
  - `seek_bytes`: `encSeek(out,250,0x03,0x0200)` == `53 47 01 01 03 00 02`, returns 7; `encSeek(out,6,...)` == -1.
  - `heartbeat_bytes`: `encHeartbeat(out,250,10,0)` == `53 47 01 04 00 0A 00 00 00`, returns 9.
  - `beacon_decode`: `53 47 01 02 78 56 34 12 06 02` → id 0x12345678, home 6, count 2; the same with one extra byte → false.
  - `assign_decode`: `53 47 01 03 02 FA 00 06 03 01 0B 24` → band 2, dwell 250, home 6, nch 3, chans {1,11,36}; one trailing byte → false; nch byte 25 → false; length 8 → false.
  - `ack_and_stop`: `53 47 01 06 34 12` → seq 0x1234; `53 47 01 07` → `isStop` true; `53 47 01 07 00` → false.
  - `frame_type`: version byte 2 → -1; 3 bytes → -1; `'S','X'` → -1.
  - `data_bytes`: `batchBegin(b,0x0102)`, add mac `AA BB CC DD EE FF`, rssi -60, ch 6, sec 4, name "hi" → finish == 20 and bytes `53 47 01 05 02 01 01 00 C4 AA BB CC DD EE FF 06 04 02 68 69`.
  - `data_full`: five records with 32-byte names fit (each 43 bytes), the sixth `batchAdd` returns false, finish == 222; a `nameLen` of 40 is sent as 32; an empty batch finishes as -1.
  - `sec_codes`: 0 → 0; `AUTH_ESS` → 1; `AUTH_ESS|AUTH_PRIVACY|AUTH_WEP` → 2; `AUTH_WPA` → 3; `AUTH_WPA2|AUTH_PSK` → 4; `AUTH_WPA3|AUTH_SAE` → 5; `AUTH_WPA2|AUTH_WPA3` → 6; `AUTH_WPA2|AUTH_OWE` → 7 (OWE wins).

- [ ] **Step 2: Run to see it fail.** `make -C sim test_sigil_wire && ./sim/test_sigil_wire` → compile error (header missing).
- [ ] **Step 3: Implement `device/sigil_wire.h`.** Little-endian by hand; every decoder demands the exact length. `secCode` order: OWE → 7; WPA2 and WPA3 → 6; WPA3 → 5; WPA2 → 4; WPA → 3; WEP → 2; ESS or IBSS without PRIVACY → 1; else 0.
- [ ] **Step 4: Run to see it pass.** Same command → every line `ok`, exit 0.
- [ ] **Step 5: Commit.** `feat(sigil-node): Sigil cluster wire codec with host tests`

### Task 2: Node state machine and capture queue

**Files:**
- Create: `device/sigil_node.h`
- Test: `sim/test_sigil_node.cpp`
- Modify: `sim/Makefile` (rule with deps `../device/sigil_node.h ../device/sigil_wire.h`, add to `TESTS`)

**Interfaces:**
- Consumes: Task 1 `sigilwire::*`.
- Produces (namespace `sigilnode`):
  - Constants from Global Constraints: `HOME_DEFAULT=6`, `DISCOVER[3]={6,1,11}`, `SEEK_MS=700`, `WINDOW_MS=2000`, `HOME_MS=180`, `TIMEOUT_MS=12000`, `DWELL_DEFAULT=300`.
  - `enum class Phase : uint8_t { Seeking, Scanning, Home };`
  - `struct Node { Phase phase; bool paired; uint8_t coreMac[6]; uint8_t homeCh; sigilwire::Assign assign; uint32_t phaseAt, coreSeenAt, seekAt, hopAt; uint8_t discIdx, hopIdx; };`
  - `struct Step { uint8_t park; bool sendSeek; bool checkIn; bool listening; };` (`park` 0 = stay; `checkIn` = send DATA batches then a HEARTBEAT to the core now)
  - `void begin(Node& n, uint32_t now);`
  - `void onFrame(Node& n, const uint8_t src[6], const uint8_t* buf, int len, uint32_t now);`
  - `Step tick(Node& n, uint32_t now);`
  - `bool validChan(uint8_t ch);` (1–14, or 36–177)
  - `void shortId(const uint8_t mac[6], char out[5]);` (last two bytes, upper-case hex: `10:BD:A3:CB:F5:04` → `"F504"`)
  - `template<int N> bool queuePut(sigilwire::Rec (&rows)[N], int& count, const sigilwire::Rec& r);` (one row per BSSID; refresh rssi/channel/sec; keep an earlier name when the repeat is hidden; false when full)

Behaviour (spec "Design", node state machine): Seeking parks on the next of 6/1/11 and sends SEEK every 700 ms. An ASSIGN pairs (core MAC = sender, assignment stored after sanitising: drop invalid channels; if none left, scan the home channel; dwell 0 → 300; home channel outside 1–14 → keep the current one) and starts Scanning. Scanning hops the assigned channels at the dwell, `listening` true; after 2000 ms → Home: park home, `checkIn` true once, `listening` false. After 180 ms of Home: if `now - coreSeenAt > 12000` → Seeking (unpaired), else Scanning. BEACON from the paired core (or any core while unpaired) updates the home channel; DATA_ACK and BEACON from the paired core refresh `coreSeenAt`; STOP from the paired core → Seeking. While paired, frames from any other MAC are ignored. All time comparisons are unsigned differences, safe across the wrap.

- [ ] **Step 1: Write the failing tests** in `sim/test_sigil_node.cpp`:
  - `seeks_on_social_channels`: from `begin(n,0)`, ticks at 0, 700, 1400, 2100 park 6, 1, 11, 6 and set `sendSeek`; a tick at 300 sets neither.
  - `assign_pairs_and_scans`: feed the Task 1 ASSIGN vector from core MAC C; next tick parks 1, `listening` true; at +250 parks 11; at +2000 parks 6 with `checkIn` true and `listening` false; at +2180 back to scanning.
  - `times_out_to_seeking`: paired, no frames for 12001 ms → after the next Home phase, phase is Seeking and `paired` false.
  - `ack_keeps_alive`: a DATA_ACK from C at 11000 → still paired at 13000.
  - `stop_unpairs`: a STOP from C → Seeking.
  - `foreign_core_ignored` (Review Focus 1): paired to C, an ASSIGN/BEACON/STOP from D changes nothing (channels, home, phase, coreMac).
  - `assign_sanitised` (Review Focus 2): ASSIGN with home 0, chans {0, 200, 6}, dwell 0 → home stays 6, chans {6}, dwell 300; ASSIGN with chans {0} → scans home only.
  - `wraps_millis` (Review Focus 3): `begin(n, 0xFFFFF000)`, pair, and the 2000 ms window and the 12000 ms timeout both fire at the right times across the wrap.
  - `queue_full_and_hidden_name` (Review Focus 4): `Rec rows[4]`; four BSSIDs fill it, a fifth returns false; re-putting BSSID 1 with nameLen 0 keeps its name and updates rssi.
  - `short_id`: `10:BD:A3:CB:F5:04` → `"F504"`.
- [ ] **Step 2: Run to see it fail.** `make -C sim test_sigil_node && ./sim/test_sigil_node` → compile error.
- [ ] **Step 3: Implement `device/sigil_node.h`.**
- [ ] **Step 4: Run to see it pass**, then `make -C sim test` → exit 0.
- [ ] **Step 5: Commit.** `feat(sigil-node): node state machine and capture queue for Sigil mode`

### Task 3: Console and saved mode

**Files:**
- Create: `device/node_console.h`
- Test: `sim/test_node_console.cpp`
- Modify: `sim/Makefile` (rule, add to `TESTS`); `device/node_main.cpp` (`setup()` reads the mode; `loop()` polls the console first)

**Interfaces:**
- Produces (namespace `nodecon`):
  - `enum class Cmd : uint8_t { None, Show, SetSigil, SetUmbravox, Usage };`
  - `struct Line { char buf[32]; int n; bool overflow; };`
  - `Cmd feed(Line& l, char c);` → `None` until `\n` or `\r` ends a line; a blank line → `None`; surrounding spaces trimmed; exact words `mesh`, `mesh sigil`, `mesh umbravox`; anything else or a line over 31 chars → `Usage`.
  - `enum class Mode : uint8_t { Umbravox = 0, Sigil = 1 };` NVS: namespace `"umbravox"` (already opened as `nv`), key `"mode"`, `UChar`; unknown values read as Umbravox.

- [ ] **Step 1: Write the failing tests** in `sim/test_node_console.cpp`: each word returns its command; `"mesh sigil\r\n"` gives one `SetSigil` and then `None` for the `\n`; `"  mesh  "` → `Show`; `"mesh foo"` → `Usage`; 40 chars then `\n` → `Usage` and the next line parses normally (Review Focus 5).
- [ ] **Step 2: Run to see it fail.** `make -C sim test_node_console && ./sim/test_node_console`.
- [ ] **Step 3: Implement `device/node_console.h`.**
- [ ] **Step 4: Run to see it pass.**
- [ ] **Step 5: Wire it into `device/node_main.cpp`.** `setup()` reads `mode` right after `nv.begin`, prints `mesh: mode umbravox|sigil`. In `loop()`, before anything else, drain `Serial.available()` through `feed`: `Show` prints the mode; `Usage` prints `usage: mesh [sigil|umbravox]`; a set to the current mode prints `mesh: already <mode>` and does nothing else (Review Focus 5); a set to the other mode saves it, prints `mesh: switching to <mode> -- rebooting`, `Serial.flush()`, `ESP.restart()`. The Sigil hand-over itself comes in Task 4: for now Sigil mode behaves like UMBRAVOX mode.
- [ ] **Step 6: Build.** `~/.platformio/penv/bin/pio run -e nm-c5-node -e xiao-c5-node` → SUCCESS for both.
- [ ] **Step 7: Commit.** `feat(sigil-node): node console picks the mesh mode, saved in NVS`

### Task 4: Sigil runtime on the node

**Files:**
- Create: `device/sigil_run.h`, `device/sigil_run.cpp`
- Modify: `device/node_main.cpp` (hand over at boot and in `loop()`); `platformio.ini:89` (add `+<sigil_run.cpp>` to `nm-c5-node`'s `build_src_filter`; `c5-usb-node` and `xiao-c5-node` inherit it)

**Interfaces:**
- Consumes: Task 1 codec, Task 2 `sigilnode::*`, Task 3 mode.
- Produces (namespace `sigilrun`): `void setup(const uint8_t selfMac[6]);` and `void loop();`

- [ ] **Step 1: Implement `sigilrun::setup`.** Called from `node_main` `setup()` after the MAC and NVS are read, instead of the UMBRAVOX setup path (no `discovery::begin()`, no HELLO): park on 6, `esp_now_init`, broadcast peer, own recv and send callbacks, promiscuous MGMT filter with its own callback, `sigilnode::begin`.
- [ ] **Step 2: Implement the capture callback.** Beacons and probe responses only (subtypes 8 and 5, as `node_main.cpp:79-122`), only while the last `Step.listening` is true: BSSID from `f+16`, rssi, channel = the channel parked on, `sec = sigilwire::secCode(ui::parseAuth(...))`, SSID up to 32 bytes with non-printables replaced by `.`; `queuePut` into a 128-row queue under a spinlock; a failed put increments `dropped`.
- [ ] **Step 3: Implement the receive path.** The ESP-NOW callback copies frames with `frameType >= 0` (max 250 bytes, a 4-slot ring under the spinlock, overflow dropped); `loop()` drains the ring into `sigilnode::onFrame`.
- [ ] **Step 4: Implement `sigilrun::loop`.** `tick(now)`; on `park` set band and channel as `node_main.cpp:74-77`; on `sendSeek` broadcast `encSeek(0x03, 0x0200)`; on `checkIn`, if not yet a peer add the core (unicast, `encrypt=false`, channel 0), then send DATA batches (sequence counter, waiting up to 30 ms for each send callback like `node_main.cpp:297-299`) until the queue is empty, then `encHeartbeat(min(sent,65535), 0)` (comment: records sent, not a unique count). When pairing ends, remove the core peer. Every 5 s print `sigil: <paired core=F2A1|seeking> ch=<n> q=<n> sent=<n> drop=<n>`, and print `sigil: paired with core XXXX` / `sigil: lost core, seeking` on changes.
- [ ] **Step 5: Hand over in `node_main.cpp`.** In `setup()`, when the mode is Sigil call `sigilrun::setup(selfMac)` and return before the UMBRAVOX path; in `loop()`, after the console poll, when Sigil call `sigilrun::loop()` and return.
- [ ] **Step 6: Build every env.** `~/.platformio/penv/bin/pio run -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator -e ws-c5-35-engine -e ws-c5-35-v2 -e xiao-c5-node -e c5-usb-node` → all SUCCESS. `make -C sim test` → exit 0. `git grep -nE "/home/[a-z]+"` → empty.
- [ ] **Step 7: Commit.** `feat(sigil-node): Sigil mode runtime on the node (joins a sigil-sense core)`

### Task 5: Docs and hardware check

**Files:**
- Modify: `docs/XIAO-NODE.md` (new section "Joining a Sigil core"); `CHANGELOG.md` (a line under `## v2.0.0 (unreleased)`)

- [ ] **Step 1: Write the docs section:** what Sigil mode is; `mesh`, `mesh sigil`, `mesh umbravox` (each reboots, the choice is kept); the Sigil board must be set to CORE on the board itself; the core lists the node by the last four hex digits of its MAC; Wi-Fi only, positions come from the core; it pairs with the first Sigil core that answers; it is passive (no probe requests in this mode).
- [ ] **Step 2: Commit.** `docs(sigil-node): Sigil mode in the XIAO node guide; changelog`
- [ ] **Step 3: Hardware, XIAO only (MAC 10:BD:A3:CB:F5:04, address it by `/dev/serial/by-id/…`).** Flash `xiao-c5-node` (check `docs/lessons.md` and `docs/XIAO-NODE.md` for the right flasher first). Send `mesh sigil`: expect the reboot and `mesh: mode sigil`, then `sigil: seeking` lines. Send `mesh foo` → usage, no reboot. Without the Sigil core present, record only that.
- [ ] **Step 4: With the owner present and their Sigil board set to CORE by them:** the XIAO prints `sigil: paired with core XXXX` and `sent` rises; the owner reads node F504 joining and the rx count rising off the Sigil board or Rune. Then `mesh umbravox` and confirm the XIAO joins an UMBRAVOX core as before. Record what was and was not seen; claim nothing that was not observed.
