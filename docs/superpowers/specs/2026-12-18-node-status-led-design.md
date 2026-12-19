# Node status LED (XIAO C5 nodes): design

Date: 2026-12-18. Size: a small change. Status: approved by the owner 2026-12-18.

## Intent
The owner runs a fleet of 12 XIAO ESP32-C5 nodes. Looking at a node, they want to tell at a glance whether it is
scanning and its data is reaching the cluster, scanning but not reaching anyone, or not connected at all.

## Goals
- Three states on the XIAO's user LED (GPIO27, lights when driven LOW):
  1. **Connected and scanning**: a slow pulse, the LED fading smoothly up and down (~3 s per breath, fading fully
     dark at the bottom). It runs while ACKed deliveries to the node's
     Core/coordinator keep arriving (one per `mesh::REPORT_MS` = 2.5 s); a smooth pulse means data is getting through.
  2. **Scanning, not getting through**: a fast flicker, 3 quick blinks then a 1 s pause. Covers: assigned but no Core
     known yet (broadcasting), unicast sends to the Core failing (`failStreak > 0`), or no ACKed delivery for
     more than 2 report periods.
  3. **Not connected**: slow 1 s on / 1 s off. The node is unassigned and sending Hellos (it does not scan in this
     state; see `loop()` in `device/node_main.cpp`).
- LED dark (no power) and LED frozen (stuck on or off: the loop has hung) are both visibly different from all three.

## Non-goals
- The red charge LED: wired to the charger, not to a GPIO; nothing to drive.
- Colours (single-colour LED).
- Sigil mode (`mesh sigil`): it has its own loop; the LED stays off there (our call).
- Other node boards (CYD-based `nm-c5-node`, dev kit `c5-usb-node`): no LED code is compiled in for them.
- OTA updates: a separate project later (needs a new partition layout with an OTA slot).

## Anti-goals
- An LED that keeps blinking while the node is hung (why a separate timer task was rejected).
- Anything that slows the scan loop or touches the radio path.

## Constraints
- Passive only; no new radio traffic.
- Internal RAM is scarce on the C5: no extra task, no new buffers.
- `onSent` runs in the Wi-Fi task: it may only record a timestamp/flag, never drive the LED.

## Approaches
- **A. Status-to-pattern function ticked from the main loop (chosen by the owner).** A pure function
  `(state, lastDeliveredAt, now) -> brightness` in a header under `device/`, host-tested in `sim/` like
  `node_console.h`. `loop()` calls it every pass and sets the LED brightness only on change. Same shape as the core's
  `ledTick` in `device/core_main.cpp`. A frozen loop shows as a frozen LED.
- B. FreeRTOS timer task blinking the LED: smooth even when busy, but costs internal RAM and blinks on while the
  node is hung. Rejected.
- C. Blink straight from events (scan done, batch sent): least code, but "not connected" can only be "quiet",
  which looks like dead. Rejected.

## Decided
- Approach A; XIAO only (all 12 nodes are XIAO C5s); patterns as above (owner chose the slow pulse for state 1).
- The pulse needs brightness control, so the LED is driven by LEDC (PWM) on GPIO27, not digitalWrite. The pattern
  function returns a brightness 0..255 (the blinks are just 0 or 255); `loop()` writes the LEDC duty only on change.
  The loop runs every few ms, enough for a smooth fade; a short stall in the loop shows as a small hitch.
- Build flag on `env:xiao-c5-node` only, e.g. `-DNODE_LED_PIN=27 -DNODE_LED_ON=LOW`; without it the code compiles out.

## Our calls (owner may override)
- Console `led on` / `led off` (added to `node_console.h`), saved in NVS, default on, so a node can go dark in the
  field. Agreed by the owner.
- Exact timings (~3 s breath, flicker speed, 1 s/1 s slow blink) may be tuned on the bench.

## Left to the builder
- Where `lastDeliveredAt` is recorded (an ACK to `coreMac` in `onSent`, stored as a volatile millis value).
- Tests first in `sim/` for every state and the transitions between them (including the millis wrap).
- Hardware check on at least one XIAO: all three states seen (pull the coordinator to force 2, then 3).
