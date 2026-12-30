# UMBRAVOX

**RF discovery, wardriving & network exploration for ESP32-C5.**

Discover Wi-Fi and Bluetooth LE devices, inspect networks, map observations,
and save captures for analysis. Run standalone, connect to a phone app, or
expand coverage with coordinated scanning nodes.

[Install in your browser](https://em3ritus.github.io/umbravox/) ·
[Releases and downloads](https://github.com/Em3ritus/umbravox/releases)

![Native UMBRAVOX SCAN and CODEX, side by side](docs/native-ui-preview.png)

Stock UMBRAVOX theme, native 480×320 production-renderer previews using synthetic
demonstration data. These are not hardware photographs.

### Moving themes

<table>
<tr>
<td align="center" colspan="2"><img src="docs/theme-em3ritus.gif" alt="EM3RITUS theme: twelve nodes join one by one, lighting windows and drawing the sigil, then a HIGH alert burns the sigil gold inside the halo" width="480"><br><b>EM3RITUS</b><br>a living picture your nodes light up, and its own alert</td>
</tr>
<tr>
<td align="center"><img src="docs/theme-grimoire.gif" alt="GRIMOIRE theme: the live seal on SCAN, then its alert spelling out DRONE on a spirit board" width="320"><br><b>GRIMOIRE</b><br>live seal and its own alert</td>
<td align="center"><img src="docs/theme-cvlt.gif" alt="CVLT OF BAPH0MAU5 theme with its animated radar clip" width="320"><br><b>CVLT OF BAPH0MAU5</b><br>animated radar clip</td>
</tr>
<tr>
<td align="center"><img src="docs/theme-cosmic-muffin.gif" alt="COSMIC MUFFIN theme with its animated radar clip" width="320"><br><b>COSMIC MUFFIN</b><br>animated radar clip</td>
<td align="center"><img src="docs/theme-slick.gif" alt="SLICK theme with its live radar sweep" width="320"><br><b>SLICK</b><br>live radar sweep</td>
</tr>
</table>

Waveshare 3.5-inch SCAN screen, rendered by the same shared drawing code the firmware uses, with synthetic
demonstration data (not hardware photographs). COSMIC MUFFIN and CVLT OF BAPH0MAU5 play their clips as built in.

**EM3RITUS** turns the main screen into one living picture. Each scanning node that connects lights its own window or chip and
draws one more piece of the sigil; smoke climbs with nearby activity and new finds run through the circuits. There is no button
bar: touch the sigil and a halo of eight symbols opens. On a HIGH alert the halo comes forward and the sigil draws itself, then
burns gold. It is a 2.0 theme folder for the SD card ([`docs/v2/examples/em3ritus`](docs/v2/examples/em3ritus)) and needs the
Waveshare 3.5-inch board and firmware v2.2.0 or newer (not released yet; until then, build it from `main`).

**GRIMOIRE** replaces the radar with a seal that wakes when your scanning nodes connect: each node lights its own rune and
embers rise with nearby activity. When an alert fires, the seal turns red, a pointer spells the threat letter by letter, and
candles light over the details. Its colors are built in; the full theme is a 2.0 theme folder for the SD card
([`docs/v2/examples/grimoire`](docs/v2/examples/grimoire)) and a starting point in the 2.0 theme builder's gallery. It needs
the Waveshare 3.5-inch board and firmware v2.1.0 or newer.

Make your own in the [theme builder](https://em3ritus.github.io/umbravox/designer/), or read the
[2.0 theme format](docs/v2/format.md).

A theme pack can show its own image or radar clip clean: `theme.json` takes two optional keys, `heptagram` and `contacts`
(`"on"` by default, or `"off"`), that hide the drawn heptagram and the coloured contact dots. The theme designer has a
checkbox for each. Boards on older firmware ignore the keys until they are reflashed. See [theme packs](docs/theme-packs.md).

## Boards and validation

| Board | Native UI | Current hardware evidence |
| --- | --- | --- |
| Waveshare ESP32-C5-Touch-LCD-3.5 (reference board) | 480×320 | Browser installation, all four image hashes, and boot confirmed; the current source is also tested on this board |
| Waveshare ESP32-C5-Touch-LCD-2.8 | 320×240 | Browser installation, all four image hashes, and boot confirmed on the earlier prerelease; the current source is compile-checked only |
| NerdMinder NM-CYD-C5 | 320×240, the original UI | Current source flashed with PlatformIO, 12 of 12 clean boots, SD recording confirmed; the browser install of this image is not yet run |

Each release's firmware packages carry the commit they were built from and a source snapshot
(`manifest.json`, `SHA256SUMS.txt`); the release notes say which commit that is. The evidence in the table above is
from the earlier prerelease published by slickrick773. Hardware testing of the current source so far: the
Waveshare 3.5-inch handheld with 12 XIAO ESP32-C5 nodes reporting through a T-Display C5 coordinator (flashed with esptool;
the browser installer has not yet been run on the current build), and the NM-CYD-C5 (original UI, flashed with PlatformIO). The 2.8-inch image is compile-checked only.
See [node validation](docs/XIAO-NODE-VALIDATION.md) and
[GPS recovery](docs/FLASHING-TOOLS.md#external-gps-after-flashing) for boundaries.

The Rune app can drive the handheld (RUNE bridge mode) or a screenless core board over BLE or USB; see [Rune](docs/RUNE.md) for what was and was not checked on hardware.

## Installation

Use desktop Chrome or Edge, a USB data cable, and the [browser installer](https://em3ritus.github.io/umbravox/).
Select your exact board: Waveshare 3.5″, Waveshare 2.8″, or NM-CYD-C5 (which keeps the original UI).
After all four images verify, press RESET without holding BOOT.

First native-UI installation on a Waveshare board replaces the partition table with two 6 MiB app
slots. The NM-CYD-C5 keeps its single 3 MiB slot. Back up needed internal
flash data first; existing internal filesystem data may become inaccessible.
External SD is not written. No full-chip erase is performed. OTA is not implemented.

See [Waveshare partitions](docs/WAVESHARE-PARTITIONS.md),
[NM native engine](docs/NM-NATIVE-ENGINE.md), and
[installer details](web/native/README.md).

## Discover and inspect

- **Dual-band Wi-Fi discovery:** scan 2.4 GHz and supported 5 GHz channels, with selectable active/passive scanning and configurable dwell timing. Active mode transmits probe requests; hidden network names are not guaranteed to resolve.
- **Bluetooth LE discovery:** observe nearby advertisements alongside Wi-Fi scanning, with configurable scan allocation.
- **SCAN:** live Wi-Fi/5 GHz/BLE counts, channel activity bars and a theme-aware signal field. The SCAN field visualizes signal activity, not measured direction or distance.
- **CODEX:** browse discovered devices, sort APs by signal strength, and open full AP details including SSID, BSSID, channel, RSSI and security information.
- **Deeper AP details:** vendor/OUI lookup, signal history, first/last observation ages, advertised PHY capabilities and channel width, country, beacon interval and WPS information when available in received frames.
- **DOMAIN:** browse located APs with a geographic view, adjustable range and access to full AP details. Locations require available location evidence; unknown positions are not invented.
- **Clients and probes:** inspect observed station/AP relationships and requested network names. Hidden-name resolution uses captured evidence; a probe alone does not prove association.
- **Alerts:** review signature matches with evidence and confidence, plus a clearly labeled test alert. A vendor or signature match is an indication, not proof of a device's owner or purpose.
  The same device does not keep interrupting: a camera, plate reader or body cam alerts once, then stays quiet for
  the ALERT REPEAT time (Settings > ALERTS: 1 min, 10 min, 1 hour or until reboot; default 10 min). A tracker that
  travels with you re-alerts every 10 minutes with how long it has been with you, and a drone every 20 minutes
  while it stays; a stronger confidence always alerts. Every sighting still goes in the alert history.

## Record and export

- WiGLE-compatible Wi-Fi CSV recordings.
- GPX tracks from valid GPS fixes during recording.
- Client and probe CSV companion files. A record is written when it first appears and again only when it changes, so a long recording stays small; a file that reaches 16 MiB continues in numbered parts (`-2`, `-3`, ... up to 8) instead of stopping.
- **Scans without GPS:** while there is no fix, the handheld keeps what it hears in a separate `nofix.csv` instead of dropping it, so Rune can place those scans later from a GPS track.
- Raw 802.11 PCAP capture for inspection in Wireshark, controlled separately from normal recording.
- A dedicated **POI** action for marking points of interest.
- Organized session and capture folders on SD, with a Files browser, access to legacy recordings, and protection against deleting files that are still in use.

## Connect your phone and nodes

- **WarDriveGo and Biscuit BLE bridge:** stream Wi-Fi observations to the selected phone app. Toggle the bridge from the header; the phone supplies location for its own records. This is not a BLE-device or raw-PCAP export stream.
- **Rune:** drive the handheld over BLE or USB. The firmware also sends its GPS position and its saved SD logs to Rune; showing and importing them needs a Rune version with UMBRAVOX log import.
- **Coordinated scanning nodes:** distribute channel work and configure scanning mode/dwell from the handheld. Nodes connect directly or through a coordinator board; tested with 12 nodes on one coordinator. If every node goes silent, the handheld goes back to sweeping Wi-Fi by itself after about a minute.
- **Nodes diagnostics:** inspect applied versus requested settings, report freshness, queue occupancy/drops and delivery failures.
- Bridge streaming, local scanning and SD recording have separate controls. Stopping recording does not stop discovery.

## Native touchscreen interface

- Native landscape layouts at **480×320** and **320×240**.
- Persistent navigation, scrolling lists and full AP detail pages.
- Header GPS, Nodes, bridge, SD and battery indicators; absent batteries do not display a fabricated charge level.
- Dedicated Scanning, Recording, Bridge and Nodes settings pages.
- Separate display/touch controls for brightness, idle behavior and touch testing.
- Bundled general and crew themes, plus SD theme-pack support. The release screenshots use the stock **UMBRAVOX** theme.

## Scope

Active Wi-Fi scanning transmits probe requests. BLE bridges and node reporting
also transmit; this firmware is not receive-only. Scan mode, recording and bridge
state are separate controls.

Local GPS-dependent recordings need a valid board GPS fix. Phone GPS supplies
the phone app's records and is not assumed to feed back into the board.
Native portrait mode and direct WiGLE / WDG Wars / Wardrift API uploads are not
included. The XIAO ESP32-C5 node is a separate download from the
[installer page](https://em3ritus.github.io/umbravox/) and the [releases](https://github.com/Em3ritus/umbravox/releases).
See [XIAO node installation](docs/XIAO-NODE.md) for flashing and enrollment.

## Development

The native UI lives in `ui/`, with device integration under `device/`, host tests
under `sim/`, and the browser installer under `web/native/`.

```sh
make -C sim test
node --test web/native/test/*.test.mjs
bash tools/build-designer-wasm.sh
npm test
```

Designer tests require the Emscripten version pinned in `tools/emsdk-version.txt`.
See [flashing tools](docs/FLASHING-TOOLS.md) for the validated CLI version and
setup. See `platformio.ini` for board-specific build environments. Choose the native
engine target for your board; legacy build targets remain in the source tree.

## License & credit

GPL-3.0-or-later — see [LICENSE](LICENSE).

The device-signature tables and their confidence grading are derived from
[SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD) (GPL-3.0); see
[NOTICE](NOTICE) for details and credit.

Porting the project to the Waveshare C5 display was done by [slickrick773](https://github.com/slickrick773).
