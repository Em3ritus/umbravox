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

Over USB, Rune can talk to the handheld with no pairing. Plug it in and open the serial port from Rune. The existing
uppercase console commands still work and are unchanged.

## Screenless core (XIAO ESP32-C5, or the C5 dev kit)

**Not yet tested on hardware.** The firmware builds and the pure logic has host tests. Nothing below has been run on a board.

Firmware envs: `xiao-c5-core` and `c5-devkit-core`. There is no screen. Rune is the only interface.

- **BOOT, short press:** opens the BLE pairing window (2 minutes) and node enrollment together.
- **BOOT, hold 5 seconds:** forgets every bonded host.
- A host that is not already bonded gets no service outside the pairing window. A bonded host can reconnect at any time.
- It keeps up to 3 bonded hosts. A fourth is refused until you forget the others. (The code allows 4, the BLE
  framework allows 3, so the limit is 3.)
- LED: slow blink when idle, fast blink while a window is open, solid while a host is connected.
- Console commands over USB serial: `STATUS`, `PAIR` (same as a BOOT press), `ENROLL`, `FORGET`, `REBOOT`.
  If BOOT does nothing, use `PAIR`.

The BOOT pin (GPIO28) and the LED polarity on the XIAO are not yet confirmed on hardware.

## What Rune shows

Run state, the 5 second `stat` line (counts, GPS), the cluster of nodes, and the list of seen APs and BLE devices.
If Rune shows a stale run state after a command was refused, the next `stat` line (within 5 seconds) corrects it.

## What Rune cannot do

- No OTA. UMBRAVOX reports `ota:false`, so Rune offers no update. Flash with the usual tools.
- Channel lists from Rune are refused. UMBRAVOX plans its own channels.
- `band` only filters what is exported to Rune. It does not change what UMBRAVOX scans.
- Other Sigil commands (`upload`, `set`, `logs`, `lora`, and so on) get an "unsupported" reply.
