// data.h -- the named data sources a value block reads, and the list sources a list block draws (docs/v2/format.md,
// "Sources" and "Lists").
//
// A fixed list the firmware publishes; a theme names one, it never computes one. Stage 2 has
// only what today's header and footer show, read from the same scanr::ChromeState drawChrome
// receives. This header stays light (no renderer include) so the loader can use the names;
// the readers that need the renderer's types are declared here and defined in draw.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "theme.h"

namespace scanr { struct ChromeState; struct ScanScene; }
namespace codr { struct CodexScene; }
namespace echr { struct EchoScene; }
namespace v2pick { class Picker; }
namespace v2ctx { struct Context; }

namespace v2data {

// Stage 3: Scan's counts and channel (read from the Scan scene; the scan engine screen only) and the theme
// picker's state (ui/v2/picker.h; any screen). Stage 4: the Codex and Echoes lists (list blocks only), their page
// values (their engine screen only) and the screen context (ui/v2/context.h; any screen).
enum Src : uint8_t { S_GPS_FIX, S_MESH_NODES, S_BRIDGE, S_BATTERY, S_SD, S_REC, S_POI, S_TITLE,
                     S_WIFI, S_WIFI5, S_BLE, S_CHANNEL, S_PICK, S_ACTIVE, S_PSTATUS,
                     S_CODEX_ROWS, S_ECHO_ROWS, S_CODEX_RANGE, S_CODEX_TOTAL, S_CODEX_FILTER,
                     S_ECHO_PAGE, S_ECHO_DROPS, S_ECHO_COUNT, S_SEL_NAME, S_SEL_BAND, S_N };

inline const char* srcName(Src s) {
    static const char* const k[S_N] = {"gps.fix", "mesh.nodes", "bridge.state", "power.battery",
                                       "sd.state", "rec.state", "poi.state", "theme.title",
                                       "wifi.count", "wifi5.count", "ble.count", "scan.channel",
                                       "themes.pick", "themes.active", "themes.status",
                                       "codex.filtered", "echoes.rows", "codex.range", "codex.total", "codex.filter",
                                       "echoes.page", "echoes.drops", "echoes.count", "selected.name", "selected.band"};
    return s < S_N ? k[s] : "";
}
inline bool srcFrom(const char* name, Src& out) {
    for (int i = 0; i < S_N; ++i) if (!strcmp(name, srcName((Src)i))) { out = (Src)i; return true; }
    return false;
}

// A list source: only a list block reads it (rows through a row template), never a value block.
inline bool listSrc(Src s) { return s == S_CODEX_ROWS || s == S_ECHO_ROWS; }
// The engine screen a source is read from (refused at load on any other screen), or C_N: any screen.
inline v2theme::Classic engineOf(Src s) {
    if (s >= S_WIFI && s <= S_CHANNEL) return v2theme::C_SCAN;
    if (s == S_CODEX_ROWS || s == S_CODEX_RANGE || s == S_CODEX_TOTAL) return v2theme::C_CODEX;
    if (s == S_ECHO_ROWS || (s >= S_ECHO_PAGE && s <= S_ECHO_COUNT)) return v2theme::C_ECHOES;
    return v2theme::C_N;
}
// The most rows a list source holds at once (the device's window: ui::MAX_SIGHTS, ui::MAX_ECHO_ROWS; ui/v2/lists.cpp
// checks the match), 0 for any other source.
inline int listWindow(Src s) { return s == S_CODEX_ROWS ? 8 : s == S_ECHO_ROWS ? 6 : 0; }
// Its rows have stable keys (a row can be opened).
inline bool listKeyed(Src s) { return s == S_CODEX_ROWS; }

// Row fields (plan decision 11), firmware-formatted, by list source; v2list::field takes the index.
enum CodexField : uint8_t { CF_NAME, CF_HIDDEN, CF_CHAN, CF_RSSI, CF_BAND, CF_THREAT, CF_N };
enum EchoField : uint8_t { EF_SEEKING, EF_WHO, EF_STATS, EF_LINK, EF_N };
inline const char* fieldName(Src list, uint8_t f) {
    static const char* const kCodex[CF_N] = {"name", "hidden", "chan", "rssi", "band", "threat"};
    static const char* const kEcho[EF_N] = {"seeking", "who", "stats", "link"};
    if (list == S_CODEX_ROWS) return f < CF_N ? kCodex[f] : "";
    if (list == S_ECHO_ROWS) return f < EF_N ? kEcho[f] : "";
    return "";
}
inline bool fieldFrom(Src list, const char* name, uint8_t& out) {
    const int n = list == S_CODEX_ROWS ? CF_N : list == S_ECHO_ROWS ? EF_N : 0;
    for (int i = 0; i < n; ++i) if (!strcmp(name, fieldName(list, (uint8_t)i))) { out = (uint8_t)i; return true; }
    return false;
}
// A field read as a number (a meter's level, a band colour, a when flag), not drawn as text.
inline bool fieldIsFlag(Src list, uint8_t f) { return list == S_CODEX_ROWS && (f == CF_RSSI || f == CF_BAND || f == CF_THREAT); }

// What the sources read: the current screen's chrome state, the Scan scene (null off Scan), the theme picker (null
// when none), the Codex and Echoes scenes (null off that engine screen) and the runner's screen context. A source
// whose input is null reads empty and neutral.
struct Ctx {
    const scanr::ChromeState* chrome; const scanr::ScanScene* scan; const v2pick::Picker* pick;
    const codr::CodexScene* codex = nullptr; const echr::EchoScene* echoes = nullptr; const v2ctx::Context* ctx = nullptr;
    int listRows = 0;   // the screen's list's visible rows (0: none known); Echoes' page text counts at most these (as v1)
};

// The source's text (NUL-terminated, at most cap-1 chars) and its tone.
void read(Src s, const Ctx& d, char* text, size_t cap, v2theme::Tone& tone);

}  // namespace v2data
