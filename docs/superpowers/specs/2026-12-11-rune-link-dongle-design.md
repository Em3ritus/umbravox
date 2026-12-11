# UMBRAVOX through a Rune Link dongle: short design

Date: 2026-12-11. Status: draft for the owner's approval. Size: a test session, with fixes only where it fails.

## Intent

The owner wants UMBRAVOX to work inside Rune's own system: Rune reaches boards through its Rune Link USB dongle
(friend's firmware, `rune/firmware/rune-link`, 0.5.0), not only through the computer's Bluetooth. The handheld (the
display) and a screenless core connect through the dongle, and UMBRAVOX nodes reach Rune through their core.

## What reading the code says

- The dongle links any board that advertises the Sigil service UUID (`rune/desktop/runelink.js:105-113`, `:135-140`).
  The handheld and the XIAO core do that in RUNE mode (branch `rune-interop`), so the dongle should treat them as
  Sigil boards with no change on either side.
- Nodes have no Bluetooth. They reach Rune as cluster records (`cnodes`, `node_join`) from their core: the handheld or
  XIAO core in our mesh, or a Sigil core in Sigil mode (branch `sigil-node`).
- The dongle passes passkey and numeric-comparison prompts up to Rune (`link_ble.c:7`, `:63-66`); the handheld uses
  the passkey flow. The XIAO core's Just Works bond through a dongle is untested.

## Approach (one sensible way)

Test end to end through a real dongle, then fix only what fails, where it fails: our firmware on `rune-interop`, or
a Rune change the owner opens as a PR. Changing code first would be guessing; making our boards their own link would
go around Rune's system, against the intent.

## The test

1. A second XIAO ESP32-C5 (the owner plugs it in; the GPS module is unplugged) becomes the dongle: build
   `rune-link` with `./build.sh xiao-esp32c5` using `~/esp/esp-idf-v5.5` (the README asks for v5.5.6: note the exact
   version used), flash with its `flash.sh`, which backs up the flash first. Address it by its MAC.
2. The first XIAO (F504) goes back to `mesh umbravox` so it joins the handheld as a node. The handheld runs the
   `rune-interop` build, is in its RUNE bridge mode, and is powered from another source (not this PC), so Rune can only
   reach it through the dongle. The Sigil board (Sigil-9484) stays on as a control.
3. Rune (local clone `../rune`, branch `umbravox-sigil`) runs with the dongle. Check, in order: the dongle is found;
   `UMBRAVOX-XXXX` appears in its scan; pairing completes (passkey on the handheld); the `info` line names it
   UMBRAVOX on the Umbravox tab; node F504 is listed under it; captures reach Rune's map/log; the Sigil board still
   works through the dongle.
4. Record what passed and what did not. Anything that fails becomes its own small fix, with a test first.

## Non-goals and constraints

- No change to the dongle's firmware unless a failure points there (then it is a PR the owner opens).
- Never flash or write to the Sigil board. Passive-only holds. Nothing pushed without the owner's word.
- Not in this round: the XIAO core through the dongle (the only spare XIAO becomes the dongle); a later round can
  swap boards to cover it.

## Left to the builder

Exact flash offsets and the backup location come from `flash.sh`; the handheld's RUNE mode is set by the owner on
the device.
