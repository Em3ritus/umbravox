# A Sigil core accepts UMBRAVOX nodes: the node's Sigil mode

Date: 2026-12-11. Status: draft for the owner's approval.

## Intent

Today an UMBRAVOX node and a Sigil board (the friend's sigil-sense firmware) only meet side by side in Rune; the two
meshes do not talk. The owner wants a Sigil board running as a cluster CORE to take an UMBRAVOX node (first the XIAO
C5 on `xiao-c5-node`) as one of its members, so the node's captures land on the Sigil core's SD card and show up in
Rune through it. Decision record: Engram `umbravox/decision/sigil-core-accepts-our-nodes`.

## What the study found (sigil-sense at 8d8bd92, read only)

- A Sigil core admits any board that sends a valid SEEK: no pairing, no secret, ESP-NOW unencrypted
  (`firmware/sigil-sense/main/cluster.c:118-123`, `:230-238`). So **no change to sigil-sense is needed**: our node
  only has to speak Sigil's node protocol.
- Wire format (`cluster_proto.h`, `cluster_proto.c`): every frame is `'S','G', 1, type` + body, little-endian,
  at most 250 bytes. Types: SEEK 1 (caps u8, fw u16), BEACON 2 (cluster id u32, home ch, node count), ASSIGN 3
  (band, dwell_ms u16, home ch, nch, chans[nch], max 24), HEARTBEAT 4 (from_core u8, wifi_uniq u16, ble_uniq u16),
  DATA 5 (seq u16, nrec u8, records), DATA_ACK 6 (seq u16), STOP 7 (empty). Decoders demand the exact length.
- DATA record: flags (0x01 BLE, 0x02 has position), rssi i8, mac[6], then for Wi-Fi channel u8 + security code u8,
  then lat/lon i32 e7 if flagged, then name length (≤ 32) + name bytes. Security codes: 0 UNKNOWN, 1 OPEN, 2 WEP,
  3 WPA, 4 WPA2, 5 WPA3, 6 WPA2/WPA3, 7 OWE.
- Timing (`cluster.c:25-31`, `:349`, `:380-416`): the core parks on its home channel (default 6) and beacons every
  3 s. An unpaired node sweeps 6, 1, 11, broadcasting SEEK every 700 ms; the core answers a SEEK with a unicast
  ASSIGN. A paired node scans its assigned channels for 2 s at the assigned dwell, then goes to the home channel,
  sends its DATA batches and a HEARTBEAT to the core, and listens 180 ms for DATA_ACK / ASSIGN / STOP. The core drops
  a node unheard for 12 s; a node that has not heard the core for 12 s goes back to seeking. A STOP also sends it
  back to seeking. Records with no position are stamped with the core's fix on arrival.
- The core shows each node by the last two bytes of its sending MAC (the XIAO would be "F504").
- A Sigil board's role defaults to OFF; it must be set to CORE on the board itself (menu or its `role` command).

## Goals

- A node build can run in **Sigil mode**: it finds a Sigil core, takes its assignment, scans, and delivers Wi-Fi
  captures that the core stores as its own node records.
- The mode is a **setting on the node**, saved across reboots: a serial command `mesh sigil` / `mesh umbravox`
  (`mesh` alone prints the current mode). Changing it reboots onto the new mode, the same way enrolment does today.
- Default stays UMBRAVOX mode: a node that never sees the command behaves exactly as today.
- Works on every node env (`nm-c5-node`, `c5-usb-node`, `xiao-c5-node`); the XIAO is the one tested on hardware.

## Non-goals

- Any change to sigil-sense (no PR needed for this).
- Our core or handheld accepting Sigil nodes (the other direction; not chosen).
- BLE records: our node captures Wi-Fi beacons and probe responses only, so it never sends BLE records.
- Coordinators in Sigil mode; auto-detecting which mesh is around; joining both meshes at once.
- Pinning a node to one particular Sigil core: like a Sigil node, it pairs with the first core that answers.

## Anti-goals (a failure even if it works)

- Any change in UMBRAVOX-mode behaviour or its wire protocol (VERSION stays 4).
- Any transmission in Sigil mode other than the ESP-NOW frames above: the active-discovery path (probe requests)
  stays off in Sigil mode. Passive-only holds.
- Writing to, flashing or reconfiguring the friend's Sigil board from here. The owner sets its role by hand.
- Copying sigil-sense code: our codec is written fresh from the wire description above, cited by file and line.

## Approaches considered

1. **A saved setting on the node (chosen by the owner).** One firmware, a serial command picks the mesh. Simple
   and predictable; switching means a command and a reboot.
2. Auto-detect: listen for either core and join whichever answers first. Convenient, but surprising when both
   meshes are in range, and the two channel plans (our report channel 1, Sigil's home 6) fight during discovery.
3. A separate build (`xiao-c5-sigilnode`). Cleanest code, but switching means reflashing.

## Design

- **Codec** `device/sigil_wire.h` (header-only, no Arduino/ESP-IDF): encoders and bounds-checked decoders for the
  seven frames and the DATA batch builder, plus `secCode(uint16_t authBits)` mapping our `ui::AuthBits` to Sigil's
  security codes (WPA2+WPA3 transition → 6, SAE alone → 5, RSN → 4, WPA IE → 3, WEP → 2, OWE → 7, no privacy → 1,
  else 0). Host tests in `sim/test_sigil_wire.cpp`: round trips, exact-length rejection, truncated and oversized
  frames, a full 250-byte batch, and byte-exact vectors written out by hand from the format above.
- **Node state machine** `device/sigil_node.h` (pure, time passed in, host-tested in `sim/test_sigil_node.cpp`):
  SEEKING (sweep 6/1/11, SEEK every 700 ms) → on ASSIGN: PAIRED (store core MAC, home channel, channels, dwell;
  a BEACON only updates the home channel and core MAC) → scan window 2 s → home check-in (flush, heartbeat, listen
  180 ms) → back to scanning; 12 s without hearing the core, or a STOP, returns to SEEKING. It tells the firmware
  which channel to park on and what to send; it does no radio work itself.
- **Node firmware** `device/node_main.cpp`: read the mode from Preferences at boot. In Sigil mode, set up ESP-NOW
  the same way, register a Sigil receive path, skip HELLO/REPORT and active discovery, and drive the radio from
  the state machine. Captures reuse the existing promiscuous callback; in Sigil mode a record keeps up to 32 SSID
  bytes (UMBRAVOX mode keeps its 20) and carries channel + security code, no position. Reports to the core are
  unicast (add the core as a peer once it is known). The status line every few seconds says the mode, paired or
  seeking, the core's short id, the channel, and sent/dropped counts.
- **Console**: a small non-blocking serial line reader in the node: `mesh`, `mesh sigil`, `mesh umbravox`.
  Anything else prints a one-line usage message.
- **Docs**: a short section in the node docs (how to switch, how to set the Sigil board to CORE, what the core
  shows) and a CHANGELOG line.

## Left to the builder

- Exact SEEK caps (2.4 + 5 GHz; no GPS bit) and the `fw` value (our version packed as major<<8 | minor).
- HEARTBEAT counts: send a real unique-BSSID count if one is cheap to keep; otherwise the records sent, capped
  at 65535, with a comment saying so. BLE count is 0.
- Whether the Sigil queue reuses `node_queue.h` with a wider record or gets its own small queue.
- Retries: like a Sigil node, rely on the ESP-NOW unicast link-layer retry; DATA_ACK only refreshes "core seen".

## Verification

- `make -C sim test` passes, with the new tests shown failing first.
- All node envs build; the other envs still build.
- Hardware, XIAO only: flash `xiao-c5-node`, `mesh sigil`, and with the owner's Sigil board set to CORE by the owner,
  the node pairs ("paired" on its console), the Sigil core shows node F504 joining, and its rx count rises.
  Then `mesh umbravox` and confirm the XIAO joins our own core again as before.
- Nothing is claimed for the Sigil board side unless the owner reads it off that board or Rune.
