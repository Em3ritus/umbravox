# Connecting UMBRAVOX to Rune

Rune is the app that controls Sigil-style scanners. UMBRAVOX speaks the same `@SIGIL` JSON protocol, so Rune can
start and stop a scan, read the live counts, and list the access points and BLE devices UMBRAVOX has seen.
UMBRAVOX stays passive: it listens and never transmits to targets. Design: `docs/superpowers/specs/2026-12-10-rune-sigil-link-design.md`.

Rune finds the device by its BLE name, `UMBRAVOX-XXXX` (the last two bytes of the board's address).

## Handheld (Waveshare 3.5")

1. Open ATTUNE > BRIDGE. The app choice cycles WARDRIVEGO, BISCUIT, RUNE. Pick RUNE and switch the bridge on.
2. In Rune, connect to `UMBRAVOX-XXXX`.
3. Pairing is the same passkey as the other bridge apps. The code is shown on the screen (ATTUNE > BRIDGE > LINK STATUS).
   Type it into the phone when it asks.

Over USB, Rune can talk to the handheld with no pairing (`info` on its USB gets an `@SIGIL info` reply). Plug it in: Rune's desktop app opens Espressif USB ports
(the Waveshare and the XIAO) by itself and asks them for `info`; there is nothing to open by hand. It does not open
USB-serial bridges such as the CYD's CH340 port by itself, because opening one resets the board. The existing
uppercase console commands still work and are unchanged. On the Waveshare 3.5" build (`ws-c5-35-v2`) the console commands, boot and frame timing were checked on hardware and did not regress.

## Screenless core (XIAO ESP32-C5, or the C5 dev kit)

Checked on a XIAO ESP32-C5 (`xiao-c5-core`):
- It boots with 8 MB PSRAM and advertises `UMBRAVOX-XXXX`.
- Over USB, with no pairing, it answers `info`, `cluster` and `lora` (board `umbravox-core-xiao`, `screen:false`, `sd:false`).
- The `PAIR` console command opens the 2 minute window, and a pairing inside it bonds.
- A bonded host reconnects later, with the window closed, and gets the stream.
- A new host outside the window is refused.
- A bonded host that lost its keys is refused outside the window, and the core keeps the old bond. The host must forget
  the core on its side, then pair again inside a window.

Not yet verified: the physical BOOT button (GPIO28), the LED polarity, node enrollment on the core, the dev-kit build
(`c5-devkit-core`), and the Rune app end to end.

Firmware envs: `xiao-c5-core` and `c5-devkit-core`. There is no screen. Rune is the only interface.

- **BOOT, short press:** opens the BLE pairing window (2 minutes) and node enrollment together.
- **BOOT, hold 5 seconds:** forgets every bonded host.
- A host that is not already bonded gets no service outside the pairing window. A bonded host can reconnect at any time.
- It keeps up to 3 hosts (the code allows 4; the BLE stack's default bond table holds 3). A fourth is refused until you
  forget the others.
- Pairing is Just Works: there is no code to type. A Linux host needs a pairing agent, for example
  `bluetoothctl --agent NoInputNoOutput`. Phones have one built in.
- LED: slow blink when idle, fast blink while a window is open, solid while a host is connected.
- Console commands over USB serial: `STATUS`, `PAIR` (same as a BOOT press), `ENROLL`, `FORGET`, `REBOOT`.
  If BOOT does nothing, use `PAIR`.


## What Rune shows

Run state, the 5 second `stat` line (counts, GPS), the cluster of nodes, and the list of seen APs and BLE devices.
If Rune shows a stale run state after a command was refused, the next `stat` line (within 5 seconds) corrects it.

## What Rune cannot do

- No OTA. UMBRAVOX reports `ota:false`, so Rune offers no update. Flash with the usual tools.
- Channel lists from Rune are refused. UMBRAVOX plans its own channels.
- `band` only filters what is exported to Rune. It does not change what UMBRAVOX scans.
- No LoRa: `lora` answers `{"t":"lora","present":false}`.
- Other Sigil commands (`upload`, `set`, `logs`, and so on) get an "unsupported" reply.
