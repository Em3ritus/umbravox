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
#include "nav.h"

namespace scanr { struct ChromeState; struct ScanScene; }
namespace codr { struct CodexScene; }
namespace echr { struct EchoScene; }
namespace omnr { struct OmenScene; }
namespace flsr { struct FilesScene; }
namespace mshr { struct MeshScene; struct PageText; }
namespace domr { struct DomainScene; }
namespace menr { struct MenuScene; }
namespace detr { struct DetailScene; struct DetailText; }
namespace atnr { struct AttuneScene; }
namespace aspr { struct AspectScene; struct ControlText; }
namespace settingsctl { struct Text; }
namespace v2pick { class Picker; }
namespace v2ctx { struct Context; }

namespace v2data {

// Stage 3: Scan's counts and channel (read from the Scan scene; the scan engine screen only) and the theme
// picker's state (ui/v2/picker.h; any screen). Stage 4: the Codex and Echoes lists (list blocks only), their page
// values (their engine screen only) and the screen context (ui/v2/context.h; any screen). Stage 4b (plan decisions 9,
// 10): the Omens and Files lists, their values and their para sources (S_OMEN_DETAIL, S_FILE_CNAME), each on its own
// engine screen only. Stage 5 (plan decisions 4, 8): Mesh's page text (values; mesh.lines and mesh.help are para sources)
// and Domain's list and range, each on its own engine screen only. The prefixes "mesh.node.", "mesh.local." and "mesh.net."
// are reserved for later per-number sources (the B door): no name here uses them, so the loader refuses them as unknown.
// Stage 6a (plan Names): Detail's text (detr::DetailText; values only, on the detail engine screen). The prefix "detail.raw."
// is reserved likewise. Stage 6b (plan Names): Attune's card and editor text (settingsctl::Text; values only, on the attune
// engine screen). The prefix "attune.raw." is reserved likewise. Stage 6b (plan Names): Aspect's card, editor and pad text
// (aspr::ControlText; values only, on the aspect engine screen). The prefix "aspect.raw." is reserved likewise.
enum Src : uint8_t { S_GPS_FIX, S_MESH_NODES, S_BRIDGE, S_BATTERY, S_SD, S_REC, S_POI, S_TITLE,
                     S_WIFI, S_WIFI5, S_BLE, S_CHANNEL, S_PICK, S_ACTIVE, S_PSTATUS,
                     S_CODEX_ROWS, S_ECHO_ROWS, S_CODEX_RANGE, S_CODEX_TOTAL, S_CODEX_FILTER,
                     S_ECHO_PAGE, S_ECHO_DROPS, S_ECHO_COUNT, S_SEL_NAME, S_SEL_BAND,
                     S_OMEN_ROWS, S_FILE_ROWS, S_OMEN_LEVEL, S_OMEN_DETAIL, S_OMEN_DPAGE,
                     S_FILE_STATUS, S_FILE_RANGE, S_FILE_DELETE, S_FILE_CNAME, S_FILE_CSIZE,
                     S_MESH_TITLE, S_MESH_HINT, S_MESH_LINE0, S_MESH_LINES, S_MESH_ENROLL, S_MESH_HELP,
                     S_DOMAIN_ROWS, S_DOMAIN_RANGE, S_DOMAIN_HEADER,
                     S_DETAIL_NAME, S_DETAIL_ADDR, S_DETAIL_BAND, S_DETAIL_RSSI, S_DETAIL_PAGE, S_DETAIL_AUTH, S_DETAIL_CIPHER,
                     S_DETAIL_WHERE0, S_DETAIL_WHERE1, S_DETAIL_SEEN, S_DETAIL_THREAT, S_DETAIL_WHY,
                     S_DETAIL_FACT0, S_DETAIL_FACT1, S_DETAIL_FACT2, S_DETAIL_FACT3, S_DETAIL_FACT4, S_DETAIL_FACT5, S_DETAIL_FACT6,
                     S_DETAIL_CHEAD, S_DETAIL_CRANGE, S_DETAIL_CDROPS,
                     S_DETAIL_C0L0, S_DETAIL_C0L1, S_DETAIL_C0L2, S_DETAIL_C1L0, S_DETAIL_C1L1, S_DETAIL_C1L2,
                     S_ATTUNE_C0_TITLE, S_ATTUNE_C0_VALUE, S_ATTUNE_C0_HINT, S_ATTUNE_C1_TITLE, S_ATTUNE_C1_VALUE, S_ATTUNE_C1_HINT,
                     S_ATTUNE_C2_TITLE, S_ATTUNE_C2_VALUE, S_ATTUNE_C2_HINT, S_ATTUNE_C3_TITLE, S_ATTUNE_C3_VALUE, S_ATTUNE_C3_HINT,
                     S_ATTUNE_ED_TITLE, S_ATTUNE_ED_VALUE, S_ATTUNE_ED_HINT, S_ATTUNE_ED_NOTE,
                     S_ASPECT_C0_TITLE, S_ASPECT_C0_VALUE, S_ASPECT_C1_TITLE, S_ASPECT_C1_VALUE,
                     S_ASPECT_C2_TITLE, S_ASPECT_C2_VALUE, S_ASPECT_C3_TITLE, S_ASPECT_C3_VALUE,
                     S_ASPECT_ED_TITLE, S_ASPECT_ED_VALUE, S_ASPECT_ED_NOTE, S_ASPECT_ED_DEFAULT, S_ASPECT_PAD_STATUS, S_N };

inline const char* srcName(Src s) {
    static const char* const k[S_N] = {"gps.fix", "mesh.nodes", "bridge.state", "power.battery",
                                       "sd.state", "rec.state", "poi.state", "theme.title",
                                       "wifi.count", "wifi5.count", "ble.count", "scan.channel",
                                       "themes.pick", "themes.active", "themes.status",
                                       "codex.filtered", "echoes.rows", "codex.range", "codex.total", "codex.filter",
                                       "echoes.page", "echoes.drops", "echoes.count", "selected.name", "selected.band",
                                       "omens.rows", "files.rows", "omens.level", "omens.detail", "omens.detail_page",
                                       "files.status", "files.range", "files.delete", "files.confirm_name", "files.confirm_size",
                                       "mesh.title", "mesh.hint", "mesh.line0", "mesh.lines", "mesh.enroll", "mesh.help",
                                       "domain.rows", "domain.range", "domain.header",
                                       "detail.name", "detail.addr", "detail.band", "detail.rssi", "detail.page", "detail.auth", "detail.cipher",
                                       "detail.where0", "detail.where1", "detail.seen", "detail.threat", "detail.why",
                                       "detail.fact0", "detail.fact1", "detail.fact2", "detail.fact3", "detail.fact4", "detail.fact5", "detail.fact6",
                                       "detail.clients.head", "detail.clients.range", "detail.clients.drops",
                                       "detail.client0.l0", "detail.client0.l1", "detail.client0.l2",
                                       "detail.client1.l0", "detail.client1.l1", "detail.client1.l2",
                                       "attune.card0.title", "attune.card0.value", "attune.card0.hint",
                                       "attune.card1.title", "attune.card1.value", "attune.card1.hint",
                                       "attune.card2.title", "attune.card2.value", "attune.card2.hint",
                                       "attune.card3.title", "attune.card3.value", "attune.card3.hint",
                                       "attune.editor.title", "attune.editor.value", "attune.editor.hint", "attune.editor.note",
                                       "aspect.card0.title", "aspect.card0.value", "aspect.card1.title", "aspect.card1.value",
                                       "aspect.card2.title", "aspect.card2.value", "aspect.card3.title", "aspect.card3.value",
                                       "aspect.editor.title", "aspect.editor.value", "aspect.editor.note", "aspect.editor.default",
                                       "aspect.pad.status"};
    return s < S_N ? k[s] : "";
}
inline bool srcFrom(const char* name, Src& out) {
    for (int i = 0; i < S_N; ++i) if (!strcmp(name, srcName((Src)i))) { out = (Src)i; return true; }
    return false;
}

// Row fields (plan decision 11), firmware-formatted, by list source; v2list::field takes the index.
enum CodexField : uint8_t { CF_NAME, CF_HIDDEN, CF_CHAN, CF_RSSI, CF_BAND, CF_THREAT, CF_N };
enum EchoField : uint8_t { EF_SEEKING, EF_WHO, EF_STATS, EF_LINK, EF_N };
enum OmenField : uint8_t { OF_OMEN, OF_SOURCE, OF_CONF, OF_AGO, OF_TEST, OF_LOCATED, OF_N };     // stage 4b, plan decision 9
enum FileField : uint8_t { FF_TITLE, FF_KIND, FF_SIZE, FF_ACTIVE, FF_SELECTED, FF_N };
enum DomainField : uint8_t { DOF_LABEL, DOF_BAND, DOF_RSSI, DOF_CHAN, DOF_MAC, DOF_KEY, DOF_STATS, DOF_N };   // stage 5, plan decision 8: no threat field; stats is v1's whole stats line (domr::rowStats)

// A screen mode (stage 4b, plan decision 1): a block's "when" shows it only while the mode is on (or off, negated).
// M_NONE (0, so a zeroed Block has no mode): always shown. M_N: the count. Stage 5 (plan decision 3): Mesh's page kinds;
// node_ok / node_stale split node by v1's amber rule (!known || ageS >= 10), since a block has one "when". Stage 6a (plan
// Names): Menu's label set (engine menu) and Detail's states (engine detail). Stage 6b (plan Names, decisions 4-6): Attune's
// two exclusive views (attune.cards, attune.editor) and each card slot's on / live state (on only in the cards view);
// Aspect's three (aspect.cards, aspect.editor, aspect.pad: the touch test) and each card's enabled / tap state (cards view only).
enum Mode : uint8_t { M_NONE, M_OMENS_DETAIL, M_FILES_CONFIRM,
                      M_MESH_HANDHELD, M_MESH_NODE, M_MESH_NODE_OK, M_MESH_NODE_STALE, M_MESH_NETWORK,
                      M_MESH_SCANNING, M_MESH_CONNECTION, M_MESH_PAIRING, M_DOMAIN_EMPTY,
                      M_MENU_BRAND, M_MENU_PLAIN,
                      M_DETAIL_GONE, M_DETAIL_PAGE0, M_DETAIL_PAGE1, M_DETAIL_PAGE2, M_DETAIL_BLE, M_DETAIL_LOCATED,
                      M_DETAIL_C_UNAVAIL, M_DETAIL_C_NONE, M_DETAIL_C_DROPS, M_DETAIL_C_PREV, M_DETAIL_C_NEXT,
                      M_DETAIL_CLIENT0, M_DETAIL_CLIENT1,
                      M_ATTUNE_CARDS, M_ATTUNE_EDITOR, M_ATTUNE_C0_ON, M_ATTUNE_C1_ON, M_ATTUNE_C2_ON, M_ATTUNE_C3_ON,
                      M_ATTUNE_C0_LIVE, M_ATTUNE_C1_LIVE, M_ATTUNE_C2_LIVE, M_ATTUNE_C3_LIVE,
                      M_ASPECT_CARDS, M_ASPECT_EDITOR, M_ASPECT_PAD,
                      M_ASPECT_C0_ENABLED, M_ASPECT_C1_ENABLED, M_ASPECT_C2_ENABLED, M_ASPECT_C3_ENABLED,
                      M_ASPECT_C0_TAP, M_ASPECT_C1_TAP, M_ASPECT_C2_TAP, M_ASPECT_C3_TAP,
                      M_SCAN_ALERT, M_SCAN_ALERT_LOW, M_SCAN_ALERT_MED, M_SCAN_ALERT_HIGH, M_N };
static_assert(M_N <= 64, "the runner's mode mask (modeBits) is 64 bits");
inline const char* modeName(Mode m) {
    static const char* const k[M_N] = {"", "omens.detail", "files.confirm",
                                       "mesh.handheld", "mesh.node", "mesh.node_ok", "mesh.node_stale", "mesh.network",
                                       "mesh.scanning", "mesh.connection", "mesh.pairing", "domain.empty",
                                       "labels.brand", "labels.plain",
                                       "detail.gone", "detail.page0", "detail.page1", "detail.page2", "detail.ble", "detail.located",
                                       "detail.clients.unavailable", "detail.clients.none", "detail.clients.drops",
                                       "detail.clients.prev", "detail.clients.next",
                                       "detail.client0", "detail.client1",
                                       "attune.cards", "attune.editor", "attune.card0.on", "attune.card1.on", "attune.card2.on", "attune.card3.on",
                                       "attune.card0.live", "attune.card1.live", "attune.card2.live", "attune.card3.live",
                                       "aspect.cards", "aspect.editor", "aspect.pad",
                                       "aspect.card0.enabled", "aspect.card1.enabled", "aspect.card2.enabled", "aspect.card3.enabled",
                                       "aspect.card0.tap", "aspect.card1.tap", "aspect.card2.tap", "aspect.card3.tap",
                                       "scan.alert", "scan.alert.low", "scan.alert.med", "scan.alert.high"};
    return m < M_N ? k[m] : "";
}
inline bool modeFrom(const char* name, Mode& out) {
    for (int i = M_OMENS_DETAIL; i < M_N; ++i) if (!strcmp(name, modeName((Mode)i))) { out = (Mode)i; return true; }
    return false;
}
// The engine screen a mode belongs to (refused at load on any other screen).
inline v2theme::ScreenKind engineOf(Mode m) {
    if (m == M_OMENS_DETAIL) return v2theme::C_OMENS;
    if (m == M_FILES_CONFIRM) return v2theme::C_FILES;
    if (m >= M_MESH_HANDHELD && m <= M_MESH_PAIRING) return v2theme::C_MESH;
    if (m == M_DOMAIN_EMPTY) return v2theme::C_DOMAIN;
    if (m == M_MENU_BRAND || m == M_MENU_PLAIN) return v2theme::C_MENU;
    if (m >= M_DETAIL_GONE && m <= M_DETAIL_CLIENT1) return v2theme::C_DETAIL;
    if (m >= M_ATTUNE_CARDS && m <= M_ATTUNE_C3_LIVE) return v2theme::C_ATTUNE;
    if (m >= M_ASPECT_CARDS && m <= M_ASPECT_C3_TAP) return v2theme::C_ASPECT;
    if (m >= M_SCAN_ALERT && m <= M_SCAN_ALERT_HIGH) return v2theme::C_SCAN;
    return v2theme::C_N;
}
// The exclusive view a mode lives in (plan decision 4): a view mode is its own view; a mode that can be on only inside a
// view (Attune's and Aspect's card modes: the cards view) has that view. M_NONE: no view (a "when" on it says nothing of the view).
// At most one view of an engine is on at a time; the loader counts a screen's taps per view by this.
inline Mode viewOf(Mode m) {
    if (m == M_ATTUNE_EDITOR) return M_ATTUNE_EDITOR;
    if (m >= M_ATTUNE_CARDS && m <= M_ATTUNE_C3_LIVE) return M_ATTUNE_CARDS;
    if (m == M_ASPECT_EDITOR || m == M_ASPECT_PAD) return m;
    if (m >= M_ASPECT_CARDS && m <= M_ASPECT_C3_TAP) return M_ASPECT_CARDS;
    return M_NONE;
}

}  // namespace v2data

namespace v2list {

// One row per list source (stage 4b, plan decision 11): everything the loader and the runner need to know about it.
// window: the most rows it holds at once (the device's window: ui::MAX_SIGHTS, ui::MAX_ECHO_ROWS; ui/v2/lists.cpp
// checks the match). keyed: its rows have stable keys. fieldNames[nFields]: its row fields by index. flagMask: bit f set
// when field f is read as a number (a meter's level, a band colour, a when flag), not drawn as text. rowAction: the
// v2nav::ActionKind a row tap may take (ACT_NONE: its rows cannot be tapped). Stage 4b: indexKey: a row tap is keyed by
// the row's absolute index (Files, plan decision 3), not by a row id (keyed); rowColour: the word a cell names the
// row's colour by (Color kind 4: "band" on Codex, "conf" on Omens; null: none).
struct Spec {
    v2data::Src src; v2theme::ScreenKind engine; uint8_t window; bool keyed; uint8_t nFields;
    const char* const* fieldNames; uint32_t flagMask; uint8_t rowAction;
    bool indexKey; const char* rowColour;
};

// The list source's row, or null for a non-list source.
inline const Spec* spec(v2data::Src s) {
    using namespace v2data;
    static const char* const kCodex[CF_N] = {"name", "hidden", "chan", "rssi", "band", "threat"};
    static const char* const kEcho[EF_N] = {"seeking", "who", "stats", "link"};
    static const char* const kOmen[OF_N] = {"omen", "source", "conf", "ago", "test", "located"};
    static const char* const kFile[FF_N] = {"title", "kind", "size", "active", "selected"};
    static const char* const kDomain[DOF_N] = {"label", "band", "rssi", "chan", "mac", "key", "stats"};
    static const Spec kSpecs[] = {
        {S_CODEX_ROWS, v2theme::C_CODEX, 8, true, CF_N, kCodex, (1u << CF_RSSI) | (1u << CF_BAND) | (1u << CF_THREAT), v2nav::ACT_OPEN_ROW, false, "band"},
        {S_ECHO_ROWS, v2theme::C_ECHOES, 6, false, EF_N, kEcho, 0, v2nav::ACT_NONE, false, nullptr},
        // window: ui::MAX_OMEN_ROWS; keyed by the alert id (AlertOpen's key)
        {S_OMEN_ROWS, v2theme::C_OMENS, 6, true, OF_N, kOmen, (1u << OF_TEST) | (1u << OF_LOCATED), v2nav::ACT_OPEN_ROW, false, "conf"},
        // window: FilesStore MAXROWS; keyed by the absolute row index at touch-down (FileSelect, plan decision 3)
        {S_FILE_ROWS, v2theme::C_FILES, 4, false, FF_N, kFile, (1u << FF_ACTIVE) | (1u << FF_SELECTED), v2nav::ACT_SELECT, true, nullptr},
        // window: v1's row bands at 56 px, 1 + (216 - 44) / 56 - 1 = 3 (sim/test_v2_lists domain_rows_spec checks it); keyed by the contact key.
        // band is the row's colour (a number); rssi, chan, mac, key and stats are text.
        {S_DOMAIN_ROWS, v2theme::C_DOMAIN, 3, true, DOF_N, kDomain, 1u << DOF_BAND, v2nav::ACT_OPEN_ROW, false, "band"},
    };
    for (const Spec& p : kSpecs) if (p.src == s) return &p;
    return nullptr;
}

}  // namespace v2list

namespace v2data {

// The engine screen a source is read from (refused at load on any other screen), or C_N: any screen.
inline v2theme::ScreenKind engineOf(Src s) {
    if (const v2list::Spec* p = v2list::spec(s)) return p->engine;
    if (s >= S_WIFI && s <= S_CHANNEL) return v2theme::C_SCAN;
    if (s == S_CODEX_RANGE || s == S_CODEX_TOTAL) return v2theme::C_CODEX;
    if (s >= S_ECHO_PAGE && s <= S_ECHO_COUNT) return v2theme::C_ECHOES;
    if (s >= S_OMEN_LEVEL && s <= S_OMEN_DPAGE) return v2theme::C_OMENS;
    if (s >= S_FILE_STATUS && s <= S_FILE_CSIZE) return v2theme::C_FILES;
    if (s >= S_MESH_TITLE && s <= S_MESH_HELP) return v2theme::C_MESH;
    if (s == S_DOMAIN_ROWS || s == S_DOMAIN_RANGE || s == S_DOMAIN_HEADER) return v2theme::C_DOMAIN;
    if (s >= S_DETAIL_NAME && s <= S_DETAIL_C1L2) return v2theme::C_DETAIL;
    if (s >= S_ATTUNE_C0_TITLE && s <= S_ATTUNE_ED_NOTE) return v2theme::C_ATTUNE;
    if (s >= S_ASPECT_C0_TITLE && s <= S_ASPECT_PAD_STATUS) return v2theme::C_ASPECT;
    return v2theme::C_N;
}
// A para source: only a para block reads it (firmware multi-line text, plan decision 2), never a value block.
inline bool paraSrc(Src s) { return s == S_OMEN_DETAIL || s == S_FILE_CNAME || s == S_MESH_LINES || s == S_MESH_HELP; }
// A list source: only a list block reads it (rows through a row template), never a value block.
inline bool listSrc(Src s) { return v2list::spec(s) != nullptr; }
// The most rows a list source holds at once, 0 for any other source.
inline int listWindow(Src s) { const v2list::Spec* p = v2list::spec(s); return p ? p->window : 0; }
// Its rows have stable keys (a row can be opened).
inline bool listKeyed(Src s) { const v2list::Spec* p = v2list::spec(s); return p && p->keyed; }
inline const char* fieldName(Src list, uint8_t f) { const v2list::Spec* p = v2list::spec(list); return p && f < p->nFields ? p->fieldNames[f] : ""; }
inline bool fieldFrom(Src list, const char* name, uint8_t& out) {
    const v2list::Spec* p = v2list::spec(list);
    for (int i = 0; p && i < p->nFields; ++i) if (!strcmp(name, p->fieldNames[i])) { out = (uint8_t)i; return true; }
    return false;
}
// A field read as a number (a meter's level, a band colour, a when flag), not drawn as text.
inline bool fieldIsFlag(Src list, uint8_t f) { const v2list::Spec* p = v2list::spec(list); return p && f < p->nFields && (p->flagMask >> f & 1u); }

// The engine scenes a screen reads, each null off its own engine screen.
struct Scenes {
    const scanr::ScanScene* scan = nullptr; const codr::CodexScene* codex = nullptr; const echr::EchoScene* echoes = nullptr;
    const omnr::OmenScene* omens = nullptr; const flsr::FilesScene* files = nullptr;
    const mshr::MeshScene* mesh = nullptr; const domr::DomainScene* domain = nullptr;   // stage 5
    const menr::MenuScene* menu = nullptr; const detr::DetailScene* detail = nullptr;   // stage 6a
    const atnr::AttuneScene* attune = nullptr;   // stage 6b: its `control` (settingsctl::Data) is what Attune reads
    const aspr::AspectScene* aspect = nullptr;   // stage 6b: its `control` (displayctl::State) and names are what Aspect reads
};

// What the sources read: the current screen's chrome state, its engine scenes (sc; each null off that engine screen),
// the theme picker (null when none) and the runner's screen context. A source whose input is null reads empty and neutral.
struct Ctx {
    const scanr::ChromeState* chrome = nullptr; Scenes sc; const v2pick::Picker* pick = nullptr; const v2ctx::Context* ctx = nullptr;
    int listRows = 0;    // the screen's list's visible rows (0: none known); Echoes' page text counts at most these (as v1)
    int paraLines = 0;   // the screen's para block's lines per page (0: none; stage 4b)
    int omenOffset = 0;  // Omens' list offset (State::omenScroll; the device sets it): omens.rows' page offset
    const mshr::PageText* mpage = nullptr;   // the Mesh page's text, formatted once per present by the runner (null: the sources
                                             // format it from sc.mesh themselves, slower but equal)
    const detr::DetailText* dtext = nullptr;  // stage 6a (plan decision 2): the Detail text, formatted once per present by the
                                              // runner (null: the sources format it from sc.detail themselves, slower but equal)
    const settingsctl::Text* stext = nullptr; // stage 6b: Attune's text likewise (null: the sources format it from sc.attune)
    const aspr::ControlText* atext = nullptr; // stage 6b: Aspect's text likewise (null: the sources format it from sc.aspect)
    int paraCols = 38;   // its columns, for omens.detail_page's page count (v1 Omens: 38; the runner sets it from the block)
};

// The source's text (NUL-terminated, at most cap-1 chars) and its tone.
void read(Src s, const Ctx& d, char* text, size_t cap, v2theme::Tone& tone);

// A para source's text, wrapped to `cols` columns by the v1 splitter (Omens: omnr::detailLines, every character kept;
// Files: v1's two-line name split, at most 2 lines). Returns the line count of the whole text (0: no scene, no text, not
// a para source). `line` counts from the top of the page now shown (Omens: page = the scene's detail page clamped as v1
// clamps it, lines per page = d.paraLines; Files: one page); a line out of range writes "".
int paraLine(Src s, const Ctx& d, int cols, int line, char* out, size_t cap);

// Whether a screen mode is on: M_NONE always; M_OMENS_DETAIL while the Omens scene has a detail; M_FILES_CONFIRM while the
// Files scene's confirm is up; Mesh's (stage 5): from the page kind of mshr::pageText (handheld / node / network; on a node page
// scanning or connection, and node_ok or node_stale by v1's amber rule), pairing while the enroll window is open. Stage 6a: labels.brand /
// labels.plain from the Menu scene's label set (exactly one on); Detail's from the Detail scene (draw.cpp detailMode: gone alone
// when the device is gone, else exactly one page mode, and the client modes, arrows and cards on page 2 only). False with no scene (or for M_N).
bool modeOn(Mode m, const Ctx& d);

}  // namespace v2data
