# UMBRAVOX speaks Sigil: Rune support for the handheld, a screenless core and their nodes

Date: 2026-12-10. Status: draft for the owner's approval.

## Intent

Rune (the friend's wardriving app, repo `Cvlt-of-Baph0Mau5/rune`) is meant to work with every wardriving
ecosystem. The friend asked the owner to make sure UMBRAVOX works with it seamlessly. The owner wants Rune to
find UMBRAVOX and all of its nodes and work with them with zero problems, in two setups:

1. **With the display:** the Waveshare 3.5" handheld is the hub; its XIAO nodes report to it.
2. **Without the display:** a screenless UMBRAVOX board is the hub; Rune (desktop, uConsole, Steam Deck,
   possibly through a Rune Link dongle) is the screen.

## What exists today (read 2026-12-10, Rune main `f23df4d`, sigil-sense main `439d4b8`)

- Our BLE bridge (`device/ble_bridge*.{h,cpp}`, `docs/BLE-BRIDGE.md`) has two modes, WarDriveGo (GhostLink)
  and Biscuit. It exports Wi-Fi APs only, seen in the last 60 s, with no position, no BLE, no nodes. It is
  compiled only for `WS_C5_35 && UMBRAVOX_SCAN_ENGINE`. It requires bonded, passkey-authenticated links.
- Rune's Umbravox tab (`app/src/umbravox/views.tsx`) reads both modes through `desktop/ghostlink.js`.
- Our coordinator (`device/coord_main.cpp`) is a middle tier that forwards to the handheld; it cannot be a hub.
- Rune's richest path is sigil-sense's own protocol: `@SIGIL <json>` lines over BLE (`ble_ctl.c`
  `SIGIL_UUID`: service `53494749-4c53-454e-5345-000000000000`, CMD `...01`, EVT `...02`, OTA `...03`, to be
  confirmed byte-for-byte by the builder)
  or USB serial. Rune parses `info`, `stat`, `drive`, `wifi`, `ble`, `gps`, `gpsstat`, `chans`, `cluster` and
  more (`app/src/boards/link.web.ts` around line 355). A Sigil **core** answers `cluster` with its node list and
  Rune shows those nodes under it, polling every 15 s and on `node_join` / `node_lost` events.
- Rune sends a Sigil board `stream on` on every connect; Bluetooth boards only stream per-sighting lines after it.
- Rune's OTA page only offers an update when `info.ota` is true and it has an image for `info.board`.
- Sigil screen boards pair with a displayed passkey; screenless boards use Just Works (`BLE_SM_IO_CAP_NO_IO`).
- Rune 1.2.0 (the latest release, 2026-12-06) is installed on the owner's PC, but Rune's UMBRAVOX support
  (Umbravox tab, `ghostlink.js`) is on `main`, 26 commits after 1.2.0 and in no release yet. Tests run Rune from a
  checkout of `main` at a pinned commit (`npm start`), not the installed package.

## Goals

- Rune finds an UMBRAVOX hub over Bluetooth (direct or through a Rune Link) and over USB, with no setup beyond
  turning the link on, and names it as UMBRAVOX.
- Rune gets everything the hub knows: Wi-Fi and BLE sightings (the hub's and its nodes'), stamped with the hub's
  GPS position when it has a fix; GPS status; run state and counts; the node list with per-node activity.
- Rune controls the hub the way it controls a Sigil core: start/stop, band, channel plan, node list refresh,
  and (new) letting nodes join.
- A screenless UMBRAVOX core build exists for a XIAO ESP32-C5 (and the C5 dev kit), managing our nodes over our
  existing mesh, with Rune as its screen.
- Existing modes (WarDriveGo, Biscuit) keep working unchanged.

## Non-goals

- Our nodes joining a sigil-sense core, or Sigil nodes joining ours (approach C below; a later project).
- Firmware updates of UMBRAVOX boards from Rune (our flasher stays the way to update).
- SD logging on the screenless core (Rune logs; a dev kit with SD may log later).

## Anti-goals (failure even if it "works")

- Any transmit-side capability. This is still receive-only: the link is our own board's GATT server and our own
  fleet's ESP-NOW, nothing else.
- Rune offering a sigil-sense firmware update to an UMBRAVOX board, or any path that could flash one onto it.
- An UMBRAVOX board that a stranger nearby can connect to and read or control.
- Rune mistaking an UMBRAVOX for a Sigil board in a way that confuses the user (wrong name, wrong controls).
- A regression in the handheld's scan frame time (gate: median ~12 ms, ~14 ms is a regression) or boot stability.
- Delaying the 2.0 release: this work lives on branch `rune-interop` and merges only when the owner says so.

## Approaches considered

- **A. Speak Sigil, plus a screenless core (chosen by the owner).** Add a third bridge mode, RUNE, that speaks
  sigil-sense's protocol, and a screenless core build that speaks it too. Rune shows Sigil cores and their nodes
  already, so most of it works with no Rune change; all the new code is in our repo; our mesh is untouched.
  Cost: we track Sigil's format as it changes; a few UMBRAVOX-specific controls need small Rune changes.
- **B. Extend GhostLink like MochiBridge** (`nodes`, `ch`, `WD:BT`). Helps WarDriveGo too, but GhostLink carries
  no positions and Rune would need a new node view. Rejected as the main path.
- **C. Our nodes also speak Sigil's mesh.** Deepest interop, but two mesh stacks per node and the loss of our
  channel planning under a Sigil core. Deferred; it can sit on top of A later.

## Design

### 1. The RUNE link (shared by the handheld and the screenless core)

A third bridge mode next to WarDriveGo and Biscuit, selected the same ways (ATTUNE > BRIDGE on the handheld;
always on for the screenless core). It is a protocol layer over the existing bridge machinery (outbox, MTU
packetization, rate limits, PSRAM bounds, session epochs), kept pure and host-tested like
`ble_bridge_protocol.h`.

- **BLE:** a GATT service with sigil-sense's service, CMD (write) and EVT (notify) UUIDs, so Rune and the Rune
  Link classify it as a Sigil board. **No OTA characteristic.** Advertised name `UMBRAVOX-XXXX`.
- **USB serial:** the same `@SIGIL <json>` lines on the console, interleaved with our existing log lines (Rune's
  USB reader keys on the `@SIGIL ` prefix: builder to confirm), and Sigil's lowercase commands accepted next to
  our uppercase console commands (builder to check for collisions).
- **Identity:** `info` = `{"t":"info","board":"umbravox-<model>","id":"<4 hex>","fw":"umbravox/<version>",
  "chip":"esp32c5","ota":false,...}`. `board` never matches a sigil-sense board name, `ota` is always false.
- **Records out:** `wifi` (mac, ssid, ch, rssi, enc in Sigil's vocabulary, and lat/lon/alt/gps when the hub has a
  fix; omitted otherwise so Rune uses its own fix), `ble` (mac, name, rssi, atype), `gps`, `gpsstat`, `stat`
  (wifi/ble counts, up, ch, run), `drive`, `chans`, `cluster`. Field sets follow what Rune `main` at `f23df4d`
  parses; anything we cannot fill is omitted, never faked.
- **Sightings:** every new or updated sighting as it happens after `stream on` (Rune de-duplicates), from the
  same deduplicated tables the bridge reads today, including what nodes report. The 60 s freshness rule stays:
  never replay old sightings at the current position.
- **Commands in:** `stream on|off`, `info`, `stat`, `gps`, `cluster`, `scan` (start), `stop`, `band`, `chans`.
  `scan`/`stop` control what is sent to Rune, as phone start/stop does today; they do not change SD recording
  or the handheld's own capture. Any other Sigil command (`ota`, `upload`, `set`, `logs`, `lora`, ...) gets a
  well-formed "unsupported" reply in Sigil's error shape so Rune shows it cleanly (`lora` answers
  `{"present":false}` as boards without LoRa do).
- **Nodes:** `cluster` answers `role:"core"` with our node list (`id` = node short id, `rx` = records received,
  `age` = seconds since heard); `node_join` / `node_lost` events are sent when a node appears or expires.

### 2. Letting nodes join without a screen

Today nodes are enrolled on the handheld (`device/enrollwin.h`). The screenless core needs another way in:
a `cluster accept` command opens the same enrollment window for a bounded time (Rune-side button), and the
core's BOOT button opens it too. A core with no enrolled nodes opens it at power-up. No node is ever accepted
outside a window.

### 3. The screenless core build

A new env (e.g. `xiao-c5-core`) for the XIAO ESP32-C5, and the C5 dev kit: meshcore as the core, its own Wi-Fi
and BLE capture as the handheld does, optional UART GPS (no unit has one yet: the owner's GPS plan for the units is still open), the RUNE link on BLE and USB, the status LED for
state. No SD. The owner has both a XIAO ESP32-C5 and the C5 dev kit (not on hand on 2026-12-10); both are targets,
and hardware tests wait until they are back. Host tests and the handheld work do not. It reuses the handheld's core logic (`meshcore`, `capture`, `gpstrack`) rather than the
coordinator's middle-tier role.

### 4. Pairing

- **Handheld:** unchanged: bonded passkey shown on ATTUNE > BRIDGE > LINK STATUS; Rune already has a passkey
  agent (`desktop/ble.js` `RequestPasskey`).
- **Screenless core (owner's decision, 2026-12-10):** new pairings only while a pairing window is open, and the
  window opens only on a BOOT-button press (not at power-up). Inside it, Just Works pairing; the host is bonded
  afterwards. Outside it, only bonded hosts connect. The LED shows when the window is open. The builder picks the
  window length, the bond limit and how bonds are cleared (e.g. a long press), and says so. USB needs no pairing.

### 5. Rune-side changes (we write them; submitted as a pull request to their repo)

The owner decided (2026-12-10) that we write the Rune side too and submit it as a pull request to
`Cvlt-of-Baph0Mau5/rune`, following that repo's rules (branch off `main`, `npx tsc --noEmit` in `app/`, no linter,
no keys/logs/MACs in commits). The PR is opened only when the owner says so in that turn. Rune works without these
changes except for naming and node joining:
- Name a Sigil-protocol board whose `info.fw` starts with `umbravox/` as `UMBRAVOX-<id>` and list it on the
  Umbravox tab (today every Sigil board is named `Sigil-<id>`).
- A "Let nodes join" button that sends `cluster accept`.
- Fix the Umbravox tab's instructions (it names console commands `BRIDGE BISCUIT|WARDRIVEGO` that do not exist)
  and update `docs/protocols/mochinet-and-umbravox.md`.
- Optional: map WarDriveGo `auth=WPA2` from Umbravox carefully (our GhostLink mode does not mark enterprise).

### 6. Verification

- Host tests first (RED shown) for the RUNE protocol layer: record encoding, JSON escaping of SSIDs and names,
  command parsing and unsupported replies, cluster list and events, freshness, identity (`ota:false`, board name).
- A contract test: a small script feeds our encoded lines through Rune's own parsing rules (copied from the
  pinned Rune commit) and checks the resulting board state, so a Rune format change shows up as a failing test.
- Firmware builds for all envs; bootprobe on the handheld; frame-time gate unchanged.
- End to end with Rune from a `main` checkout (pinned commit) on this PC: handheld over BLE, handheld over USB, screenless core over BLE and USB,
  through a Rune Link if one is available. Nodes appear under the core, sightings reach the map, start/stop and
  node joining work, reconnects recover, WarDriveGo and Biscuit modes still work.

## GPS on the owner's setup

The units have no GPS of their own yet. The owner has an AWOK Dynamics USB GPS module that plugs into the computer
running Rune, so in practice Rune positions sightings with its own fix (`bestFix()`), and the hub omits lat/lon.
The hub-fix path is built and host-tested but cannot be hardware-tested until a unit has GPS.

## Calls made after the builder check (designer's calls; owner may correct)

- **Node sightings carry the hub's fix.** Nodes report no position (`device/mesh.h`); like sigil-sense's core, the
  hub stamps a node's sighting with its own fix when it arrives, and omits lat/lon when it has none.
- **The screenless core keeps its mesh identity and enrolled nodes in NVS** (`device/prefs.cpp`), since it has
  no SD card. A core whose network has never been formed opens enrollment at power-up.
- **"No node outside a window" means the handheld's existing rule** (the `enroll::` netId handshake): a node joins
  only while enrollment is open. No new allow-list.
- **The bridge's compile gate widens** from `WS_C5_35 && UMBRAVOX_SCAN_ENGINE` to the screenless core env. Whether
  the core is `main.cpp` with the UI compiled out or a new entry point is the builder's call, made by reading
  `main.cpp`; reuse over copy.
- **One mode per boot for the GATT table is acceptable**: a mode change may restart the link (it already
  disconnects); the builder checks whether NimBLE needs a reboot and says so.
- **The Sigil 128-bit service UUID goes in the advertisement and the name in the scan response** if both do not fit.
- **`@SIGIL` lines on USB must not raise the handheld's frame time**; if log serialization is needed it is measured
  against the frame-time gate.
- **Supported versions are pinned**: Rune `main` `f23df4d`, sigil-sense `439d4b8`; moving the pin is a deliberate
  change with the contract test updated.

## Left to the builder

Exact Sigil field names and error shapes (from the sigil-sense source at the pinned commit), the node short-id
format, how the USB console separates `@SIGIL` lines from logs, the BLE service UUID bytes, the GATT memory budget
on the XIAO, and the order of work.
