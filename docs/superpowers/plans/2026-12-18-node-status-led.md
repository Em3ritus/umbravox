# Node Status LED Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The XIAO C5 node's user LED shows, at a glance, whether the node is scanning and delivering (slow pulse), scanning but not getting through (fast flicker), or not connected (slow blink).

**Architecture:** A pure header `device/node_led.h` decides the state from the node's existing connection facts and turns (state, time) into a brightness 0..255; it is host-tested in `sim/`. `device/node_main.cpp` records the time of each ACKed delivery to its Core, ticks the LED from `loop()` through LEDC (PWM) on GPIO27, and adds `led` / `led on` / `led off` console words (kept in NVS). Compiled in only when `NODE_LED_PIN` is defined, which only `env:xiao-c5-node` does.

**Tech Stack:** C++17, Arduino-ESP32 core 3.x (`ledcAttach` / `ledcWrite`, `Preferences`), host tests via `sim/Makefile`.

**Spec:** `docs/superpowers/specs/2026-12-18-node-status-led-design.md`

## Global Constraints

- Work in a worktree: `git worktree add .worktrees/node-led -b node-led`. Commits as `Em3ritus <152051018+Em3ritus@users.noreply.github.com>` with exactly one trailer: `Co-Authored-By: Claude <noreply@anthropic.com>`. Never push.
- Passive only: no new radio traffic, nothing on the radio path.
- No extra task, no new buffers (internal RAM is scarce).
- `onSent` runs in the Wi-Fi task: it may only store a timestamp/flag, never touch the LED.
- XIAO user LED: GPIO27, lights when the pin is LOW. Build flags on `env:xiao-c5-node` only: `-DNODE_LED_PIN=27 -DNODE_LED_ON=LOW`. Without `NODE_LED_PIN` no LED code is compiled.
- Patterns (exact values): pulse period 3000 ms, triangle with squared (gamma) shaping, 0 at phase 0, 255 at 1500 ms; flicker period 1600 ms = on 0-99, off 100-199, on 200-299, off 300-399, on 400-499, off 500-1599; slow blink on for `(now/1000)%2==0`.
- Stale delivery: more than 5000 ms (= 2 × `mesh::REPORT_MS`) since the last ACKed delivery means "not getting through".
- Sigil mode: LED held off. `led off`: LED held off in every state. Default on (NVS key `"led"`, absent = on).
- Tests as `make -C sim test_X && ./sim/test_X` (never grep build output for a stale binary). Show RED before GREEN.

## Review Focus

1. **millis() wrap**: a delivery just before the 32-bit wrap and `now` just after must still count as fresh (unsigned subtraction); pinned in Task 1.
2. **Never delivered yet** (fresh boot, assigned, Core known, `lastAckAt` = 0 by default): must flicker, not pulse; pinned in Task 1.
3. **Core known but sends failing** (`failStreak > 0`) with a delivery 1 s ago: must flicker, not pulse; pinned in Task 1.
4. **Active-low pin at boot**: the LED must not flash full-on between reset and the first tick, and Sigil mode must leave it off; checked on hardware in Task 3.
5. **`led` words vs existing parsing**: `LED ON` (case), `led foo`, `led  on` with surrounding spaces, and an overlong line starting `led off` behave like the existing `mesh` rules; pinned in Task 2.

---

### Task 1: LED state and pattern logic (`device/node_led.h`)

**Files:**
- Create: `device/node_led.h`
- Create: `sim/test_node_led.cpp`
- Modify: `sim/Makefile` (a `test_node_led` rule next to `test_node_console`, same flags; add `test_node_led` to `TESTS`)

**Interfaces:**
- Produces (namespace `nodeled`):
  - `enum class State : uint8_t { Lost, Struggling, Ok };`
  - `constexpr uint32_t STALE_MS = 5000;`
  - `State classify(bool assigned, bool haveCore, uint8_t failStreak, bool everAcked, uint32_t lastAckAt, uint32_t now);`
    Lost if `!assigned`; Ok if `haveCore && failStreak == 0 && everAcked && (uint32_t)(now - lastAckAt) <= STALE_MS`; otherwise Struggling.
  - `uint8_t level(State s, uint32_t now);` brightness 0..255 per Global Constraints patterns. Pulse: `tri = phase < 1500 ? phase*255/1500 : (3000-phase)*255/1500; return tri*tri/255;` with `phase = now % 3000`.

- [ ] **Step 1: Write the failing test** `sim/test_node_led.cpp`, same `check()` style as `sim/test_node_console.cpp`:
  - classify: unassigned → Lost (even with a fresh ack); assigned, no Core → Struggling; Core, failStreak 0, everAcked, ack 1000 ms ago → Ok; same at exactly 5000 ms → Ok; at 5001 ms → Struggling; failStreak 1 with ack 1000 ms ago → Struggling; everAcked false, lastAckAt 0, now 1000 → Struggling; wrap: lastAckAt 0xFFFFF000, now 0x00000100 → Ok.
  - level Ok: now 0 → 0; 1500 → 255; 3000 → 0; 750 → 63; 2250 → 63 (rises then falls); 4500 → 255.
  - level Struggling: 0 → 255, 99 → 255, 100 → 0, 250 → 255, 450 → 255, 500 → 0, 1599 → 0, 1600 → 255.
  - level Lost: 0 → 255, 999 → 255, 1000 → 0, 2000 → 255.
- [ ] **Step 2: Run it and see it fail**: `make -C sim test_node_led && ./sim/test_node_led` → compile error, `node_led.h` not found.
- [ ] **Step 3: Implement `device/node_led.h`** (header-only, `#pragma once`, `<stdint.h>` only, comment block at top like `node_console.h` describing the three patterns).
- [ ] **Step 4: Run it and see it pass**: same command → every line `ok`, exit 0. Then `make -C sim test` → all pass.
- [ ] **Step 5: Commit**: `feat(node): status LED state and pattern logic, host-tested`

### Task 2: Console words `led`, `led on`, `led off` (`device/node_console.h`)

**Files:**
- Modify: `device/node_console.h` (enum `Cmd`, `parse()`, header comment)
- Modify: `sim/test_node_console.cpp`

**Interfaces:**
- Produces: `nodecon::Cmd` gains `LedShow`, `LedOn`, `LedOff` (append after `SetUmbravox`, before `Usage`). `parse("led")` → `LedShow`, `"led on"` → `LedOn`, `"led off"` → `LedOff`.

- [ ] **Step 1: Add failing checks** to `sim/test_node_console.cpp`: `led\n` → LedShow; `led on\n` → LedOn; `led off\r\n` → LedOff with exactly one command; `  led off  \n` → LedOff; `LED ON\n` → Usage; `led foo\n` → Usage; `led off` + 30 `x` then `\n` → Usage, and the next line `led on\n` → LedOn.
- [ ] **Step 2: Run, see RED**: `make -C sim test_node_console && ./sim/test_node_console` → compile error (no `Cmd::LedShow`).
- [ ] **Step 3: Implement** the three words in `parse()`; update the header comment to describe `led`.
- [ ] **Step 4: Run, see GREEN**: same command, all `ok`; `make -C sim test` all pass.
- [ ] **Step 5: Commit**: `feat(node): led on/off console words`

### Task 3: Drive the LED on the XIAO node (`device/node_main.cpp`, `platformio.ini`)

**Files:**
- Modify: `device/node_main.cpp` (`onSent`, `pollConsole`, `setup`, `loop`)
- Modify: `platformio.ini` `[env:xiao-c5-node]`: `build_flags = ${env:c5-usb-node.build_flags} -DNODE_LED_PIN=27 -DNODE_LED_ON=LOW`

**Interfaces:**
- Consumes: `nodeled::classify`, `nodeled::level`, `nodeled::STALE_MS` (Task 1); `nodecon::Cmd::LedShow/LedOn/LedOff` (Task 2).

- [ ] **Step 1: Record deliveries.** In `onSent`, inside the existing to-Core branch, on `ESP_NOW_SEND_SUCCESS` also set `volatile uint32_t lastAckAt = millis(); volatile bool everAcked = true;` (both file-scope, always compiled; two word stores, no lock needed). Reset `everAcked = false` where the code forgets the Core (the `failStreak >= LOSS_STREAK` block). Add `static_assert(nodeled::STALE_MS == 2 * mesh::REPORT_MS, "...")`.
- [ ] **Step 2: LED output, under `#ifdef NODE_LED_PIN`.** `bool ledEnabled` loaded in `setup()` from `nv.getUChar("led", 1) != 0` right after `nv.begin`. First thing in `setup()` (before the mode branch): `ledcAttach(NODE_LED_PIN, 5000, 8)` and write "off". Helper `void ledWrite(uint8_t lv)` keeps the last value and only calls `ledcWrite` on change; with `NODE_LED_ON == LOW` the duty is `255 - lv`. Without `NODE_LED_PIN`, `ledTick` is an empty inline.
- [ ] **Step 3: Tick.** At the top of `loop()`, after `pollConsole()`: in Sigil mode or when `!ledEnabled` write 0; otherwise `ledWrite(nodeled::level(nodeled::classify(assigned, haveCore, failStreak, everAcked, lastAckAt, now), now))`. It must run before the early `return`s (the unassigned Hello path and `discovery::service`).
- [ ] **Step 4: Console.** In `pollConsole()`: `LedShow` prints `led: on` / `led: off`; `LedOn`/`LedOff` set `ledEnabled`, `nv.putUChar("led", …)`, print `led: on`/`led: off`, no reboot. Usage line becomes `usage: mesh [sigil|umbravox] | led [on|off]`. In builds without the LED, the `led` words print `led: none on this board`.
- [ ] **Step 5: Build every firmware.** `~/.platformio/penv/bin/pio run -e nm-cyd-c5 -e nm-c5-node -e nm-c5-coordinator -e ws-c5-35-engine -e xiao-c5-node -e c5-usb-node` → all SUCCESS. `make -C sim test` → all pass.
- [ ] **Step 6: Commit**: `feat(node): XIAO status LED -- pulse when delivering, flicker when not, blink when unassigned`
- [ ] **Step 7: Hardware check (owner present).** Flash one XIAO node with the `xiao-c5-node` build. With the coordinator up: slow pulse within ~5 s of joining. Unplug the coordinator: flicker, then after re-registering the slow blink. `led off` on the console → dark, survives a reset; `led on` → back. Reset the board: no full-on flash at boot. Record what was seen; do not claim unchecked items. The firmware change touches only the node, so `tools/bootprobe.py` (a CYD gate) does not apply; say so in the report.

## Done

All three tasks committed on `node-led`, `make -C sim test` green, all envs build, hardware check reported. Then superpowers:finishing-a-development-branch; merge and push only on the owner's word.
