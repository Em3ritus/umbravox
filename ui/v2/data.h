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

namespace scanr { struct ChromeState; }
namespace v2theme { enum Tone : uint8_t; }

namespace v2data {

enum Src : uint8_t { S_GPS_FIX, S_MESH_NODES, S_BRIDGE, S_BATTERY, S_SD, S_REC, S_POI, S_TITLE, S_N };

inline const char* srcName(Src s) {
    static const char* const k[S_N] = {"gps.fix", "mesh.nodes", "bridge.state", "power.battery",
                                       "sd.state", "rec.state", "poi.state", "theme.title"};
    return s < S_N ? k[s] : "";
}
inline bool srcFrom(const char* name, Src& out) {
    for (int i = 0; i < S_N; ++i) if (!strcmp(name, srcName((Src)i))) { out = (Src)i; return true; }
    return false;
}

// The source's text (NUL-terminated, at most cap-1 chars) and its tone, from the chrome state.
void read(Src s, const scanr::ChromeState& c, char* text, size_t cap, v2theme::Tone& tone);

}  // namespace v2data
