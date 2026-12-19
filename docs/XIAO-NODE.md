# UMBRAVOX XIAO ESP32-C5 node

For the Seeed Studio XIAO ESP32-C5 with 8 MB flash only. This is a headless
scanning node, not handheld or Piglet firmware. No display or GPS is required.
Use it with the UMBRAVOX native handheld firmware from the same release. Mesh protocol: version 4 (builds that speak
version 4 interoperate; a coordinator now also reports how many nodes it carries in one optional trailing byte, which
older handhelds ignore); default network ID: 0 (open). Previously stored enrollment survives these writes.

Download [umbravox-xiao-c5-node.zip](https://em3ritus.github.io/umbravox/umbravox-xiao-c5-node.zip).

## Install in your browser

Open the [browser installer](https://em3ritus.github.io/umbravox/) in desktop
Chrome or Edge. Select **Seeed Studio XIAO ESP32-C5 — scanning node (8 MB)**,
confirm the board selection, connect its USB serial port, then install.
Wait for **Verified: all four images hashed OK**, then press RESET without
holding BOOT. The installer checks ESP32-C5 and at least 8 MB flash for this
target; handheld targets still require at least 16 MB. Select the exact board:
chip and capacity checks cannot identify every board model.

## Command-line installation

Back up any existing firmware/data you need before installing. This replaces
the bootloader, partition table and application. No full-chip erase is used.

1. Install Python and esptool 5.6.0: `python -m pip install esptool==5.6.0`.
2. Extract this ZIP and open a terminal in its folder.
3. Connect a USB data cable. If the board will not connect, hold BOOT, press
   and release RESET, then release BOOT.
4. Replace PORT below with your board's serial port (for example COM5 on
   Windows, /dev/ttyACM0 on Linux, or /dev/cu.usbmodemXXXX on macOS).
5. Run this command:

```sh
python -m esptool --chip esp32c5 --port PORT --baud 460800 --no-stub write-flash --flash-mode dio --flash-freq 80m --flash-size 8MB 0x2000 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 firmware.bin
```

Wait for successful verification, then press RESET without holding BOOT.
The browser and command-line methods install the same four node images.

## Connect to the handheld

Power the handheld and node. Open Nodes on the handheld and use ENROLL when
joining its network. An already enrolled node ignores invitations from another
network; reset its enrollment using the original handheld first. Check the
node is present and its reports/diagnostics refresh. Set scanning mode and dwell
from the handheld's Nodes settings. GPS is unnecessary for this connection test;
location-tagged local recordings require a GPS fix at the handheld.

## Status light

The small amber LED next to the USB-C port shows how the node is doing:

| Light | Meaning |
|---|---|
| Slow pulse (fades up and down, about 3 s) | Scanning, and the handheld or coordinator is confirming its reports |
| 3 quick flickers, then a pause | Scanning, but nothing is confirmed getting through |
| Slow blink (1 s on, 1 s off) | Not connected: looking for a handheld or coordinator, not scanning yet |
| Dark | No power, or the light is turned off |
| Stuck on or stuck off | The node has stopped responding: reset it |

The red LED is not part of this; the node firmware does not drive it.

To keep the node dark in the field, send `led off` on its serial console (115200 baud); `led on` turns
the light back on and `led` shows the setting. The choice is kept across resets. In Sigil mode the
light stays off.

## Joining a Sigil core instead

The node can also be a member of a Sigil cluster: a board running sigil-sense set up as its
cluster's core. Open the node's USB serial port at 115200 and type:

- `mesh` shows which mesh the node joins (`umbravox` unless you changed it);
- `mesh sigil` makes it look for a Sigil core;
- `mesh umbravox` puts it back on the UMBRAVOX mesh.

Changing the mode saves it and reboots the node; it keeps the choice from then on. Anything else
typed prints `usage: mesh [sigil|umbravox]` and changes nothing.

Before it can join, set the Sigil board's role to CORE on that board (its menu or its `role`
command); a Sigil board's role is OFF until you do. The node then finds the core on channel 6, 1
or 11, takes the channels the core gives it, and every two seconds visits the core's channel to
hand over what it heard. Its console prints `sigil: paired with core XXXX` and a status line every
five seconds. The Sigil core lists the node by the last four hex digits of its MAC.

What to expect in this mode:

- Wi-Fi only: the node captures beacons and probe responses. Positions come from the core's GPS.
- It pairs with the first Sigil core that answers and then ignores other cores. A Sigil cluster is
  open: any Sigil core in range can take the node, and nothing on the link is encrypted.
- It stays passive. The only frames it sends are the cluster's own ESP-NOW messages; it sends no
  probe requests in this mode.
- If the core goes quiet for twelve seconds, the node goes back to looking for one.

## Source and integrity

Built with PlatformIO environment xiao-c5-node at the commit recorded in manifest.json, using the platform
pinned in platformio.ini. The included source archive is the exact tracked source
revision. SHA256SUMS.txt covers every package file except itself. manifest.json
records image offsets, sizes and hashes. This package does not update the
handheld firmware or browser installer.

Current bench results: [XIAO node validation](XIAO-NODE-VALIDATION.md).
