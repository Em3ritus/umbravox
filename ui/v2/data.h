// data.h -- the named data sources a value block reads (docs/v2/format.md, "Sources").
//
// A fixed list the firmware publishes; a theme names one, it never computes one. Stage 2 has
// only what today's header and footer show, read from the same scanr::ChromeState drawChrome
// receives. This header stays light (no renderer include) so the loader can use the names;
// the readers that need the renderer's types are declared here and defined in draw.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace scanr { struct ChromeState; struct ScanScene; }
namespace v2pick { class Picker; }
namespace v2theme { enum Tone : uint8_t; }

namespace v2data {

// Stage 3: Scan's counts and channel (read from the Scan scene; the scan engine screen only) and the theme
// picker's state (ui/v2/picker.h; any screen).
enum Src : uint8_t { S_GPS_FIX, S_MESH_NODES, S_BRIDGE, S_BATTERY, S_SD, S_REC, S_POI, S_TITLE,
                     S_WIFI, S_WIFI5, S_BLE, S_CHANNEL, S_PICK, S_ACTIVE, S_PSTATUS, S_N };

inline const char* srcName(Src s) {
    static const char* const k[S_N] = {"gps.fix", "mesh.nodes", "bridge.state", "power.battery",
                                       "sd.state", "rec.state", "poi.state", "theme.title",
                                       "wifi.count", "wifi5.count", "ble.count", "scan.channel",
                                       "themes.pick", "themes.active", "themes.status"};
    return s < S_N ? k[s] : "";
}
inline bool srcFrom(const char* name, Src& out) {
    for (int i = 0; i < S_N; ++i) if (!strcmp(name, srcName((Src)i))) { out = (Src)i; return true; }
    return false;
}

// Read from the Scan scene: refused at load on any screen but the scan engine screen.
inline bool scanOnly(Src s) { return s >= S_WIFI && s <= S_CHANNEL; }

// What the sources read: the current screen's chrome state, the Scan scene (null off Scan) and the theme
// picker (null when none). A source whose input is null reads empty and neutral.
struct Ctx { const scanr::ChromeState* chrome; const scanr::ScanScene* scan; const v2pick::Picker* pick; };

// The source's text (NUL-terminated, at most cap-1 chars) and its tone.
void read(Src s, const Ctx& d, char* text, size_t cap, v2theme::Tone& tone);

}  // namespace v2data
