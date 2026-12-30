// draw.cpp -- see draw.h. The indicator offsets are copied from scanr::drawChrome
// (ui/scan_render.h) at 480x320, measured from each piece's own rect there.
#include "draw.h"
#include "scan_blocks.h"
#include "seal_block.h"
#include "seance.h"
#include "list_blocks.h"
#include "picker.h"
#include "context.h"
#include "../codex_render.h"
#include "../echoes_render.h"
#include "../omens_render.h"
#include "../files_render.h"
#include "../mesh_render.h"
#include "../domain_render.h"
#include "../menu_render.h"
#include "../detail_render.h"
#include "../attune_render.h"
#include "../aspect_render.h"
#include <algorithm>
#include <stdio.h>
#include <string.h>

namespace v2data {

using v2theme::Tone;

namespace {

// omnr::detailLines' splitter, copied loop for loop (ui/omens_render.h): every character kept, a break at the last space when
// the line is full, a newline or one space dropped at each break. omnr::detailLines only draws (it cannot hand the text
// back), so the text of line `want` comes from this copy; the line COUNT is always omnr::detailLines'. Returns the count.
int omenSplit(const char* text, int cols, int want, char* out, size_t cap) {
    int line = 0;
    const char* p = text ? text : "";
    if (out && cap) out[0] = 0;
    while (*p) {
        char buf[80];
        int n = 0, lastSpace = -1;
        while (p[n] && p[n] != '\n' && n < cols && n < 79) { if (p[n] == ' ') lastSpace = n; ++n; }
        if (p[n] && p[n] != '\n' && lastSpace > 0) n = lastSpace;
        for (int i = 0; i < n; i++) buf[i] = p[i];
        p += n;
        if (*p == '\n' || *p == ' ') ++p;
        buf[n] = 0;
        if (line == want && out && cap) snprintf(out, cap, "%s", buf);
        ++line;
    }
    return line;
}

// Omens' detail pages: v1's count (detailLines at the block's columns, paged by the block's lines), the page clamped as v1.
int omenPages(const Ctx& d, int lines) {
    const int per = d.paraLines;
    int pages = per > 0 ? (lines + per - 1) / per : 1;
    return pages < 1 ? 1 : pages;
}
int omenPage(const Ctx& d, int pages) {
    int page = d.sc.omens ? d.sc.omens->detailPage : 0;
    if (page >= pages) page = pages - 1;
    return page < 0 ? 0 : page;
}

// Mesh's page text (stage 5): the runner's, formatted once per present (d.mpage), else formatted here from the scene (the
// result is equal; it only costs the formatting per read). f gets null with no Mesh scene. Only the fallback (host tests
// without a runner) holds a PageText (~680 B) on the stack: it lives in meshLocal, which is never inlined, so the device's
// path (d.mpage always set) does not pay that stack per call (final review minor 2).
template <class F>
__attribute__((noinline)) auto meshLocal(const Ctx& d, F f) -> decltype(f(nullptr)) {
    mshr::PageText local;
    mshr::pageText(*d.sc.mesh, local);
    return f(&local);
}
template <class F>
auto withMeshText(const Ctx& d, F f) -> decltype(f(nullptr)) {
    if (!d.sc.mesh) return f(nullptr);
    if (d.mpage) return f(d.mpage);
    return meshLocal(d, f);
}

// mesh.title / hint / line0 / enroll (values). title, hint and enroll hold at most 31 characters in pageText; line0 is the
// handheld's BRIGHT line only (node pages never draw line 0). enroll is read on the network page only.
void meshValue(Src s, const Ctx& d, char* text, size_t cap) {
    withMeshText(d, [&](const mshr::PageText* t) {
        if (!t) return;
        switch (s) {
        case S_MESH_TITLE: snprintf(text, cap, "%s", t->title); break;
        case S_MESH_HINT: snprintf(text, cap, "%s", t->hint); break;
        case S_MESH_LINE0: if (t->kind == 0) snprintf(text, cap, "%s", t->line[0]); break;
        case S_MESH_ENROLL: if (t->kind == 3) snprintf(text, cap, "%s", t->enroll); break;
        default: break;
        }
    });
}

// mesh.lines (lines 1-4 of the page: node pages and the handheld) and mesh.help (the network page's one line).
int meshPara(Src s, const Ctx& d, int line, char* out, size_t cap) {
    return withMeshText(d, [&](const mshr::PageText* t) -> int {
        if (!t) return 0;
        if (s == S_MESH_HELP) {
            if (t->kind != 3) return 0;
            if (line == 0 && out && cap) snprintf(out, cap, "%s", t->help);
            return 1;
        }
        if (t->kind == 3) return 0;
        if (line >= 0 && line < 4 && out && cap) snprintf(out, cap, "%s", t->line[line + 1]);
        return 4;
    });
}

bool meshMode(Mode m, const Ctx& d) {
    return withMeshText(d, [&](const mshr::PageText* t) -> bool {
        if (!t) return false;
        const bool node = t->kind == 1 || t->kind == 2;
        switch (m) {
        case M_MESH_HANDHELD: return t->kind == 0;
        case M_MESH_NODE: return node;
        case M_MESH_NODE_OK: return node && !t->stale;
        case M_MESH_NODE_STALE: return node && t->stale;
        case M_MESH_NETWORK: return t->kind == 3;
        case M_MESH_SCANNING: return t->kind == 1;
        case M_MESH_CONNECTION: return t->kind == 2;
        case M_MESH_PAIRING: return t->pairing;
        default: return false;
        }
    });
}


// Detail's text (stage 6a, plan decision 2): the runner's, formatted once per present (d.dtext), else formatted here from the
// scene (equal; it only costs the formatting per read). As meshLocal, the fallback's DetailText (~2 KB) lives in a function
// that is never inlined, so the device's path (d.dtext set) does not pay that stack per call. f gets null with no Detail scene.
template <class F>
__attribute__((noinline)) auto detailLocal(const Ctx& d, F f) -> decltype(f(nullptr)) {
    detr::DetailText local;
    detr::detailText(*d.sc.detail, local);
    return f(&local);
}
template <class F>
auto withDetailText(const Ctx& d, F f) -> decltype(f(nullptr)) {
    if (!d.sc.detail) return f(nullptr);
    if (d.dtext) return f(d.dtext);
    return detailLocal(d, f);
}

// detail.* (values): each reads its one DetailText field. Tones are the text's (v1's inks: auth and cipher warn when open, the
// threat by confidence, the queue-drop line warn or off, the where1 line off while the device has no location); every other line is neutral (its block's ink).
void detailValue(Src s, const Ctx& d, char* text, size_t cap, Tone& tone) {
    withDetailText(d, [&](const detr::DetailText* t) {
        if (!t) return;
        const char* v = "";
        uint8_t tn = v2theme::T_NEUTRAL;
        switch (s) {
        case S_DETAIL_NAME: v = t->name; break;
        case S_DETAIL_ADDR: v = t->addr; break;
        case S_DETAIL_BAND: v = t->band; break;
        case S_DETAIL_RSSI: v = t->rssi; break;
        case S_DETAIL_PAGE: v = t->page; break;
        case S_DETAIL_AUTH: v = t->auth; tn = t->authTone; break;
        case S_DETAIL_CIPHER: v = t->cipher; tn = t->cipherTone; break;
        case S_DETAIL_WHERE0: v = t->where0; break;
        case S_DETAIL_WHERE1: v = t->where1; if (d.sc.detail->valid && !d.sc.detail->located) tn = v2theme::T_OFF; break;   // v1: the GPS hint is DIM, coordinates TEXT
        case S_DETAIL_SEEN: v = t->seen; break;
        case S_DETAIL_THREAT: v = t->threat; tn = t->threatTone; break;
        case S_DETAIL_WHY: v = t->why; break;
        case S_DETAIL_CHEAD: v = t->cHead; break;
        case S_DETAIL_CRANGE: v = t->cRange; break;
        case S_DETAIL_CDROPS: v = t->cDrops; tn = t->dropsTone; break;
        default:
            if (s >= S_DETAIL_FACT0 && s <= S_DETAIL_FACT6) v = t->fact[s - S_DETAIL_FACT0];
            else if (s >= S_DETAIL_C0L0 && s <= S_DETAIL_C1L2) v = t->client[(s - S_DETAIL_C0L0) / 3][(s - S_DETAIL_C0L0) % 3];
            break;
        }
        snprintf(text, cap, "%s", v);
        tone = tn < v2theme::T_N ? (Tone)tn : v2theme::T_NEUTRAL;
    });
}

// Attune's text (stage 6b): the runner's, formatted once per present (d.stext), else formatted here from the scene (equal, slower).
// As detailLocal, the fallback's Text lives in a function that is never inlined. f gets null with no Attune scene.
template <class F>
__attribute__((noinline)) auto attuneLocal(const Ctx& d, F f) -> decltype(f(nullptr)) {
    settingsctl::Text local;
    settingsctl::text(d.sc.attune->control, local);
    return f(&local);
}
template <class F>
auto withAttuneText(const Ctx& d, F f) -> decltype(f(nullptr)) {
    if (!d.sc.attune) return f(nullptr);
    if (d.stext) return f(d.stext);
    return attuneLocal(d, f);
}

// attune.* (values): each reads its one settingsctl::Text field. Only a card's value has a tone (v1's inks: amber warn, green
// good, dim off; an empty slot is neutral); the editor's strings and every title and hint are neutral (their block's ink).
// The editor note is v1's fixed string, while an editor is open.
void attuneValue(Src s, const Ctx& d, char* text, size_t cap, Tone& tone) {
    withAttuneText(d, [&](const settingsctl::Text* t) {
        if (!t) return;
        const char* v = "";
        uint8_t tn = v2theme::T_NEUTRAL;
        if (s == S_ATTUNE_ED_TITLE) v = t->edTitle;
        else if (s == S_ATTUNE_ED_VALUE) v = t->edValue;
        else if (s == S_ATTUNE_ED_HINT) v = t->edHint;
        else if (s == S_ATTUNE_ED_NOTE) v = settingsctl::validEditor(d.sc.attune->control.view.editor) ? settingsctl::EDITOR_NOTE : "";
        else {
            const int k = (s - S_ATTUNE_C0_TITLE) / 3, f = (s - S_ATTUNE_C0_TITLE) % 3;
            if (k >= 0 && k < 4) {
                v = f == 0 ? t->title[k] : f == 1 ? t->value[k] : t->hint[k];
                if (f == 1 && t->id[k] >= 0)
                    tn = t->ink[k] == settingsctl::INK_AMBER ? v2theme::T_WARN : t->ink[k] == settingsctl::INK_GREEN ? v2theme::T_GOOD
                       : t->ink[k] == settingsctl::INK_DIM ? v2theme::T_OFF : v2theme::T_NEUTRAL;
            }
        }
        snprintf(text, cap, "%s", v);
        tone = tn < v2theme::T_N ? (Tone)tn : v2theme::T_NEUTRAL;
    });
}

// Attune's modes (stage 6b, plan decisions 4-6): exactly one of cards / editor (editor iff v1's validEditor), and in the cards
// view each slot of the clamped tab is on when it has a card and live when v1 underlines and taps it; in the editor view no
// card mode is on (the loader counts taps per view by this). Read from the scene alone, no Text.
bool attuneMode(Mode m, const Ctx& d) {
    if (!d.sc.attune) return false;
    const settingsctl::Data& x = d.sc.attune->control;
    const bool ed = settingsctl::validEditor(x.view.editor);
    if (m == M_ATTUNE_EDITOR) return ed;
    if (m == M_ATTUNE_CARDS) return !ed;
    if (ed) return false;
    const bool live = m >= M_ATTUNE_C0_LIVE;
    const int k = live ? m - M_ATTUNE_C0_LIVE : m - M_ATTUNE_C0_ON;
    const int id = settingsctl::cardId(std::max(0, std::min(settingsctl::TABS - 1, x.view.tab)), k);
    return id >= 0 && (!live || settingsctl::live(id));
}

// Aspect's text (stage 6b): the runner's, formatted once per present (d.atext), else formatted here from the scene (equal,
// slower). As attuneLocal, the fallback's ControlText lives in a function that is never inlined. f gets null with no scene.
template <class F>
__attribute__((noinline)) auto aspectLocal(const Ctx& d, F f) -> decltype(f(nullptr)) {
    aspr::ControlText local;
    aspr::controlText(*d.sc.aspect, local);
    return f(&local);
}
template <class F>
auto withAspectText(const Ctx& d, F f) -> decltype(f(nullptr)) {
    if (!d.sc.aspect) return f(nullptr);
    if (d.atext) return f(d.atext);
    return aspectLocal(d, f);
}

// aspect.* (values): each reads its one ControlText field. A card's value is off when the card is not enabled (v1 draws it
// dim); the editor note is warn on a write error; every other string is neutral (their block's ink).
void aspectValue(Src s, const Ctx& d, char* text, size_t cap, Tone& tone) {
    withAspectText(d, [&](const aspr::ControlText* t) {
        if (!t) return;
        const char* v = "";
        uint8_t tn = v2theme::T_NEUTRAL;
        if (s == S_ASPECT_ED_TITLE) v = t->edTitle;
        else if (s == S_ASPECT_ED_VALUE) v = t->edValue;
        else if (s == S_ASPECT_ED_NOTE) { v = t->edNote; if (t->edNote[0] && t->error) tn = v2theme::T_WARN; }
        else if (s == S_ASPECT_ED_DEFAULT) v = t->dflt;
        else if (s == S_ASPECT_PAD_STATUS) v = t->status;
        else {
            const int k = (s - S_ASPECT_C0_TITLE) / 2, f = (s - S_ASPECT_C0_TITLE) % 2;
            if (k >= 0 && k < 4) {
                v = f == 0 ? t->title[k] : t->value[k];
                if (f == 1 && !t->enabled[k]) tn = v2theme::T_OFF;
            }
        }
        snprintf(text, cap, "%s", v);
        tone = tn < v2theme::T_N ? (Tone)tn : v2theme::T_NEUTRAL;
    });
}

// Aspect's modes (stage 6b, plan decisions 4 and Names): exactly one of cards / editor / pad (pad iff editor 4, editor iff an
// editor id >= 0 other than 4); in the cards view each card of the clamped tab is enabled by v1's draw rule and tap by its hit
// rule (displayctl::cardEnabled / cardTaps); in the other views no card mode is on. Read from the scene alone, no text.
bool aspectMode(Mode m, const Ctx& d) {
    if (!d.sc.aspect) return false;
    const aspr::AspectScene& a = *d.sc.aspect;
    const displayctl::State& x = a.control;
    const bool pad = x.editor == 4, ed = x.editor >= 0 && !pad;   // v1 draws the editor for any editor >= 0 (an id past 11 has no text)
    if (m == M_ASPECT_PAD) return pad;
    if (m == M_ASPECT_EDITOR) return ed;
    if (m == M_ASPECT_CARDS) return !pad && !ed;
    if (pad || ed) return false;
    const bool tap = m >= M_ASPECT_C0_TAP;
    const int k = tap ? m - M_ASPECT_C0_TAP : m - M_ASPECT_C0_ENABLED, tab = std::max(0, std::min(2, x.tab));
    return tap ? displayctl::cardTaps(tab, k, x.sensitivity, a.alertLive) : displayctl::cardEnabled(tab * 4 + k, x.sensitivity, a.alertLive);
}

// Detail's modes (stage 6a, plan Names). gone: the device is gone (v1's GONE), and then no other Detail mode is on. The page
// modes follow v1's composeStrip: page2 is the clients page (page 2 of a Wi-Fi device), page1 every other non-zero page (the
// facts), page0 the first; exactly one is on. The client modes are on page 2 only: unavailable (v1's CLIENT CAPTURE
// UNAVAILABLE), none (available, none observed), drops (anything dropped or evicted: the counts line's AMBER); prev and next
// whenever the clients page shows, as v1 draws both arrows and adds both taps there (uieng::detailHits, composeStrip; a tap
// that cannot page is clamped by the device, ruling 15); client0 / client1 while that client card exists (v1 frames card i
// only for i < count; ruling 16).
bool detailMode(Mode m, const Ctx& d) {
    if (!d.sc.detail) return false;
    const detr::DetailScene& x = *d.sc.detail;
    if (m == M_DETAIL_GONE) return !x.valid;
    if (!x.valid) return false;
    const bool ble = x.band == ui::BAND_BLE, clients = x.page == 2 && !ble;
    const ui::ClientList& c = x.clients;
    switch (m) {
    case M_DETAIL_PAGE0: return x.page == 0;
    case M_DETAIL_PAGE1: return x.page != 0 && !clients;
    case M_DETAIL_PAGE2: return clients;
    case M_DETAIL_BLE: return ble;
    case M_DETAIL_LOCATED: return x.located;
    case M_DETAIL_C_UNAVAIL: return clients && !c.available;
    case M_DETAIL_C_NONE: return clients && c.available && c.total == 0;
    case M_DETAIL_C_DROPS: return clients && (c.drops || c.evictions);
    case M_DETAIL_C_PREV: case M_DETAIL_C_NEXT: return clients;
    case M_DETAIL_CLIENT0: return clients && c.count > 0;
    case M_DETAIL_CLIENT1: return clients && c.count > 1;
    default: return false;
    }
}

}  // namespace

int paraLine(Src s, const Ctx& d, int cols, int line, char* out, size_t cap) {
    if (out && cap) out[0] = 0;
    if (cols <= 0) return 0;
    if (s == S_OMEN_DETAIL) {
        if (!d.sc.omens || !d.sc.omens->detail) return 0;
        const char* text = d.sc.omens->detail;
        const int lines = omnr::detailLines(text, cols);
        const int per = d.paraLines;
        if (line < 0 || (per > 0 && line >= per)) return lines;
        const int abs = per > 0 ? omenPage(d, omenPages(d, lines)) * per + line : line;
        if (abs < lines) omenSplit(text, cols, abs, out, cap);
        return lines;
    }
    if (s == S_MESH_LINES || s == S_MESH_HELP) return meshPara(s, d, line, out, cap);
    if (s == S_FILE_CNAME) {
        if (!d.sc.files) return 0;
        const char* name = d.sc.files->confirmName ? d.sc.files->confirmName : "";
        if (!*name) return 0;
        // v1 Files' modal: two 64-byte buffers, the second holds what follows the first `cols` characters
        char first[64], second[64];
        snprintf(first, sizeof first, "%.*s", cols, name);
        snprintf(second, sizeof second, "%s", strlen(name) > size_t(cols) ? name + cols : "");
        if (out && cap && line == 0) snprintf(out, cap, "%s", first);
        if (out && cap && line == 1) snprintf(out, cap, "%s", second);
        return second[0] ? 2 : 1;
    }
    return 0;
}

bool modeOn(Mode m, const Ctx& d) {
    switch (m) {
    case M_NONE: return true;
    case M_OMENS_DETAIL: return d.sc.omens && d.sc.omens->detail != nullptr;
    case M_FILES_CONFIRM: return d.sc.files && d.sc.files->confirm;
    case M_MESH_HANDHELD: case M_MESH_NODE: case M_MESH_NODE_OK: case M_MESH_NODE_STALE: case M_MESH_NETWORK:
    case M_MESH_SCANNING: case M_MESH_CONNECTION: case M_MESH_PAIRING: return meshMode(m, d);
    case M_DOMAIN_EMPTY: return d.sc.domain && d.sc.domain->nRows == 0;   // v1's "NO LOCATED APs" panel
    case M_MENU_BRAND: return d.sc.menu && !d.sc.menu->plain;            // v1's set.labels (menr::kMenuEntries brand / plain)
    case M_MENU_PLAIN: return d.sc.menu && d.sc.menu->plain;
    case M_DETAIL_GONE: case M_DETAIL_PAGE0: case M_DETAIL_PAGE1: case M_DETAIL_PAGE2: case M_DETAIL_BLE: case M_DETAIL_LOCATED:
    case M_DETAIL_C_UNAVAIL: case M_DETAIL_C_NONE: case M_DETAIL_C_DROPS: case M_DETAIL_C_PREV: case M_DETAIL_C_NEXT:
    case M_DETAIL_CLIENT0: case M_DETAIL_CLIENT1: return detailMode(m, d);
    case M_ATTUNE_CARDS: case M_ATTUNE_EDITOR: case M_ATTUNE_C0_ON: case M_ATTUNE_C1_ON: case M_ATTUNE_C2_ON: case M_ATTUNE_C3_ON:
    case M_ATTUNE_C0_LIVE: case M_ATTUNE_C1_LIVE: case M_ATTUNE_C2_LIVE: case M_ATTUNE_C3_LIVE: return attuneMode(m, d);
    case M_ASPECT_CARDS: case M_ASPECT_EDITOR: case M_ASPECT_PAD: case M_ASPECT_C0_ENABLED: case M_ASPECT_C1_ENABLED: case M_ASPECT_C2_ENABLED:
    case M_ASPECT_C3_ENABLED: case M_ASPECT_C0_TAP: case M_ASPECT_C1_TAP: case M_ASPECT_C2_TAP: case M_ASPECT_C3_TAP: return aspectMode(m, d);
    // The alert gate (a dismissed alert) is already folded into the scene by uiproj::scan(..., showAlert): no gate here.
    case M_SCAN_ALERT: return d.sc.scan && d.sc.scan->alert.active;
    case M_SCAN_ALERT_LOW: return d.sc.scan && d.sc.scan->alert.active && d.sc.scan->alert.conf == ui::CONF_LOW;
    case M_SCAN_ALERT_MED: return d.sc.scan && d.sc.scan->alert.active && d.sc.scan->alert.conf == ui::CONF_MED;
    case M_SCAN_ALERT_HIGH: return d.sc.scan && d.sc.scan->alert.active && d.sc.scan->alert.conf == ui::CONF_HIGH;
    default: return false;
    }
}

void read(Src s, const Ctx& d, char* text, size_t cap, Tone& tone) {
    if (!text || !cap) return;
    text[0] = 0;
    tone = v2theme::T_NEUTRAL;
    if (s >= S_WIFI && s <= S_CHANNEL) {               // the Scan scene
        if (!d.sc.scan) return;
        if (s == S_CHANNEL) { snprintf(text, cap, "%.15s", d.sc.scan->ch ? d.sc.scan->ch : ""); return; }
        const long v = s == S_WIFI ? d.sc.scan->wifi : s == S_WIFI5 ? d.sc.scan->g5 : d.sc.scan->ble;
        char num[16];
        scanr::fmtCount(v, num, sizeof num);
        snprintf(text, cap, "%.15s", num);
        return;
    }
    if (s >= S_PICK && s <= S_PSTATUS) {               // the theme picker (ui/v2/picker.h)
        if (!d.pick) return;
        const v2pick::Picker& p = *d.pick;
        if (s == S_PICK) { snprintf(text, cap, "%.31s", p.shown()); if (p.shownIsConfigured()) tone = v2theme::T_ON; return; }
        if (s == S_ACTIVE) {
            char up[v2pick::NAME];
            size_t i = 0;
            for (const char* c = p.configured(); *c && i + 1 < sizeof up; ++c) up[i++] = (*c >= 'a' && *c <= 'z') ? (char)(*c - 32) : *c;
            up[i] = 0;
            snprintf(text, cap, "%.31s", up[0] ? up : "BUILT-IN");
            return;
        }
        static const char* const kStatus[] = {"", "NO CARD", "IN USE", "WRITE FAILED", "RESTARTING"};
        const v2pick::Status st = p.status();
        snprintf(text, cap, "%s", st <= v2pick::ST_RESTARTING ? kStatus[st] : "");
        if (st == v2pick::ST_NO_CARD || st == v2pick::ST_WRITE_FAILED) tone = v2theme::T_WARN;
        return;
    }
    if (s >= S_CODEX_RANGE && s <= S_SEL_BAND) {        // stage 4: page values and the screen context (lists.h formats)
        static const char* const kFilter[4] = {"WIFI", "5 GHZ", "BLE", "LOCATED"};
        switch (s) {
        case S_CODEX_RANGE: if (d.sc.codex) snprintf(text, cap, "%d-%d", d.sc.codex->pageLo, d.sc.codex->pageHi); return;
        case S_CODEX_TOTAL: if (d.sc.codex) snprintf(text, cap, "/ %d", d.sc.codex->listTotal); return;
        case S_CODEX_FILTER: if (d.ctx && d.ctx->filter < 4) snprintf(text, cap, "%s", kFilter[d.ctx->filter]); return;
        case S_ECHO_PAGE: {
            if (!d.sc.echoes) return;
            const echr::EchoScene& e = *d.sc.echoes;
            const int shown = d.listRows > 0 && d.listRows < e.nRows ? d.listRows : e.nRows;   // v1: min(nRows, its rows)
            snprintf(text, cap, "%d-%d / %d", e.total ? e.offset + 1 : 0, e.offset + shown, e.total);
            return;
        }
        case S_ECHO_DROPS:
            if (!d.sc.echoes) return;
            snprintf(text, cap, "QDROP %lu / EVICT %lu", (unsigned long)d.sc.echoes->drops, (unsigned long)d.sc.echoes->evicted);
            if (d.sc.echoes->drops || d.sc.echoes->evicted) tone = v2theme::T_WARN;
            return;
        case S_ECHO_COUNT:
            if (!d.sc.echoes) return;
            if (d.sc.echoes->clients) snprintf(text, cap, "%d MACS", d.sc.echoes->clients);
            else if (d.sc.echoes->total > d.sc.echoes->nRows) snprintf(text, cap, "%d", d.sc.echoes->total);
            return;
        case S_SEL_NAME: if (d.ctx && d.ctx->hasSel) snprintf(text, cap, "%.32s", d.ctx->selName); return;
        case S_SEL_BAND: if (d.ctx && d.ctx->hasSel && d.ctx->selBand < 3) snprintf(text, cap, "%s", kFilter[d.ctx->selBand]); return;
        default: return;
        }
    }
    if (s >= S_OMEN_LEVEL && s <= S_FILE_CSIZE) {       // stage 4b: Omens and Files values (formats copied from their composeStrip)
        switch (s) {
        case S_OMEN_LEVEL: {
            if (!d.sc.omens) return;
            static const char* const kLevels[4] = {"LOW", "MEDIUM", "HIGH", "OFF"};
            const uint8_t l = d.sc.omens->level;
            snprintf(text, cap, "LEVEL %s", kLevels[l < 4 ? l : 3]);
            if (l == 3) tone = v2theme::T_WARN;
            return;
        }
        case S_OMEN_DPAGE: {
            if (!d.sc.omens || !d.sc.omens->detail) return;
            const int pages = omenPages(d, omnr::detailLines(d.sc.omens->detail, d.paraCols > 0 ? d.paraCols : 38));
            snprintf(text, cap, "%d / %d", omenPage(d, pages) + 1, pages);
            return;
        }
        case S_FILE_STATUS: {
            if (!d.sc.files) return;
            const char* st = d.sc.files->status ? d.sc.files->status : "";
            const bool deleted = !strcmp(st, "DELETED"), failed = !strcmp(st, "FAILED");
            snprintf(text, cap, "%s", deleted || failed ? st : "REFRESH");
            tone = deleted ? v2theme::T_GOOD : failed ? v2theme::T_ALERT : v2theme::T_NEUTRAL;
            return;
        }
        case S_FILE_RANGE: {
            if (!d.sc.files) return;
            const flsr::FilesScene& f = *d.sc.files;
            if (f.status && !strcmp(f.status, "LIST INCOMPLETE")) { snprintf(text, cap, "PARTIAL"); tone = v2theme::T_WARN; return; }
            snprintf(text, cap, "%d-%d / %d", f.total ? f.firstIndex + 1 : 0, std::min(f.firstIndex + f.nRows, f.total), f.total);
            return;
        }
        case S_FILE_DELETE: {
            if (!d.sc.files) return;
            snprintf(text, cap, "%s", d.sc.files->deletable || d.sc.files->sel < 0 ? "DELETE" : "IN USE");
            tone = d.sc.files->deletable ? v2theme::T_ALERT : v2theme::T_OFF;
            return;
        }
        case S_FILE_CSIZE: {
            if (!d.sc.files) return;
            char line[32];   // v1's buffer: a long size text is cut where v1 cuts it
            snprintf(line, sizeof line, "%s - CANNOT UNDO", d.sc.files->confirmSize ? d.sc.files->confirmSize : "");
            snprintf(text, cap, "%s", line);
            return;
        }
        default: return;                                  // para sources (omens.detail, files.confirm_name) are not values
        }
    }
    if (s == S_MESH_TITLE || s == S_MESH_HINT || s == S_MESH_LINE0 || s == S_MESH_ENROLL) { meshValue(s, d, text, cap); return; }   // stage 5
    if (s == S_DOMAIN_HEADER) { if (d.sc.domain) snprintf(text, cap, "%d APs  /  BROWSE ALL >", d.sc.domain->listTotal); return; }   // v1's contacts header count
    if (s >= S_DETAIL_NAME && s <= S_DETAIL_C1L2) { detailValue(s, d, text, cap, tone); return; }   // stage 6a
    if (s >= S_ATTUNE_C0_TITLE && s <= S_ATTUNE_ED_NOTE) { attuneValue(s, d, text, cap, tone); return; }   // stage 6b
    if (s >= S_ASPECT_C0_TITLE && s <= S_ASPECT_PAD_STATUS) { aspectValue(s, d, text, cap, tone); return; }
    if (s == S_DOMAIN_RANGE) { if (d.sc.domain) snprintf(text, cap, "%dM", d.sc.domain->rangeM); return; }   // v1's range label
    if (!d.chrome) return;
    const scanr::ChromeState& c = *d.chrome;
    switch (s) {
    case S_GPS_FIX: {
        const scanr::GpsState g = scanr::gpsState(c.gps);   // the header's GPS cell
        if (g == scanr::GpsState::Fresh) { snprintf(text, cap, "%s", c.gps.mode == 3 ? "3D" : c.gps.mode == 2 ? "2D" : "FIX"); tone = v2theme::T_GOOD; }
        else if (g == scanr::GpsState::Stale) { snprintf(text, cap, "STALE"); tone = v2theme::T_WARN; }
        else { snprintf(text, cap, "ACQ"); tone = v2theme::T_OFF; }
        return;
    }
    case S_MESH_NODES: snprintf(text, cap, "%d", c.nodes); return;
    case S_BRIDGE: snprintf(text, cap, "%s", c.bridgeOn ? "ON" : "OFF"); tone = c.bridgeOn ? v2theme::T_ON : v2theme::T_OFF; return;
    case S_BATTERY: {
        const bool cell = c.pmuOk && c.hasCell, level = cell && c.batt >= 0 && c.batt <= 100;
        if (level) snprintf(text, cap, "%d%%", c.batt); else snprintf(text, cap, "?");
        tone = !cell ? v2theme::T_OFF : c.charging ? v2theme::T_GOOD : level && c.batt <= 20 ? v2theme::T_WARN : v2theme::T_NEUTRAL;
        return;
    }
    case S_SD:
        if (c.sd == ui::StorageState::Ready) { snprintf(text, cap, "READY"); tone = v2theme::T_GOOD; }
        else if (c.sd == ui::StorageState::Error) { snprintf(text, cap, "ERROR"); tone = v2theme::T_WARN; }
        else { snprintf(text, cap, "NONE"); tone = v2theme::T_OFF; }
        return;
    case S_REC: {
        scanr::ScanScene tmp;
        tmp.rec = c.rec;
        char label[16];
        scanr::recLabel(tmp, label, sizeof label);
        if (c.rec == scanr::Rec::Off) snprintf(label, sizeof label, "REC");
        snprintf(text, cap, "%.15s", label);
        const bool warning = c.rec == scanr::Rec::NoCard || c.rec == scanr::Rec::Saving || c.rec == scanr::Rec::Incomplete;
        tone = c.rec == scanr::Rec::On ? v2theme::T_ALERT : warning ? v2theme::T_WARN : v2theme::T_OFF;
        return;
    }
    case S_POI:
        if (c.poi == ui::PoiStatus::Ready) return;
        snprintf(text, cap, "%.15s", ui::poiLabel(c.poi));
        tone = c.poi == ui::PoiStatus::Saved ? v2theme::T_GOOD : v2theme::T_WARN;
        return;
    case S_TITLE: snprintf(text, cap, "%.31s", pal::header(c.theme)); return;
    default: return;
    }
}

}  // namespace v2data

namespace v2draw {

using namespace v2theme;
using scanr::S;

namespace {

uieng::Rect urect(const Rect16& r) { return uieng::Rect{r.x, r.y, r.w, r.h}; }

// --- the firmware indicators: drawChrome's pieces, at offsets from the block's rect ---

void title(S& s, const Rect16& wm, const scanr::ChromeState& st) {   // drawChrome: "Fixed title box"
    const char* name = pal::header(st.theme);
    const char* second = nullptr;
    const char* first = name;
    if (!strcmp(name, "CVLT OF BAPH0MAU5")) { first = "CVLT OF"; second = "BAPH0MAU5"; }
    if (!strcmp(name, "COSMIC MUFFIN") || !strcmp(name, "COSMIC MVFFIN")) { first = "COSMIC"; second = "MUFFIN"; }
    if (second) {
        scanr::centered(s, wm.x + wm.w / 2, wm.y + 11, first, 1, pal::BRIGHT);
        scanr::centered(s, wm.x + wm.w / 2, wm.y + 25, second, 1, pal::BRIGHT);
        return;
    }
    const int badge = pal::diamondBadge(st.theme) ? 22 : 0;
    char clipped[64];
    snprintf(clipped, sizeof clipped, "%.63s", name);
    const int scale = scanr::fitScale(name, wm.w - 8 - badge, 2);
    const int limit = (wm.w - 8 - badge) / (6 * scale);
    if (limit >= 3 && int(strlen(clipped)) > limit) { clipped[limit] = 0; clipped[limit - 1] = clipped[limit - 2] = clipped[limit - 3] = '.'; }
    const int x = wm.x + (wm.w - scanr::textW(clipped, scale) - badge) / 2;
    if (badge) scanr::diamondInto(s, x + 7, wm.y + 21, 7, pal::WITCH);
    scanr::txt(s, x + badge, wm.y + (wm.h - scanr::lineH(scale)) / 2, clipped, scale, pal::BRIGHT);
}

// drawChrome, W >= 400: iconGap = (W - bc.sd.x - 14 - 24) / 3 = 22 at 480 wide.
constexpr int kSdX = 22, kSdY = 13;                  // sx = sdr.x + iconGap, sy = sdr.y + 13
constexpr int kBattX = 10;                           // bx = pw.x + (bc.sd.x + iconGap + 14 + iconGap - bc.statusCells[2].x)
constexpr int kBattLabelY = 27;                      // centered(bx + 12, pw.y + 27, "NN%")

void sdIcon(S& s, const Rect16& r, const scanr::ChromeState& st) {
    const uint16_t ink = st.sd == ui::StorageState::Ready ? pal::GREEN : st.sd == ui::StorageState::Error ? pal::AMBER : pal::DIM;
    const int sx = r.x + kSdX, sy = r.y + kSdY;
    scanr::box(s, sx, sy, 10, 1, ink); scanr::box(s, sx, sy, 1, 17, ink); scanr::box(s, sx, sy + 16, 14, 1, ink);
    scanr::box(s, sx + 13, sy + 4, 1, 13, ink);
    for (int i = 0; i < 4; i++) scanr::box(s, sx + 10 + i, sy + i, 1, 1, ink);
    if (st.sd == ui::StorageState::Error) { scanr::box(s, sx + 6, sy + 4, 2, 6, ink); scanr::box(s, sx + 6, sy + 12, 2, 2, ink); return; }
    for (int i = 0; i < 3; i++) scanr::box(s, sx + 3 + i * 3, sy + 3, 1, 4, ink);
    if (st.sd == ui::StorageState::Missing) for (int i = 0; i < 14; i++) scanr::box(s, sx + i, sy + 14 - i, 1, 2, ink);
}

void battery(S& s, const Rect16& pw, const scanr::ChromeState& st) {
    const bool cell = st.pmuOk && st.hasCell, level = cell && st.batt >= 0 && st.batt <= 100;
    const int bx = pw.x + kBattX, by = pw.y + (cell ? 8 : 16);
    const uint16_t bi = cell ? (st.charging ? pal::GREEN : level && st.batt <= 20 ? pal::AMBER : pal::TEXT) : pal::DIM;
    scanr::frame(s, bx, by, 22, 11, bi); scanr::box(s, bx + 22, by + 3, 2, 5, bi);
    if (level && st.batt > 0) scanr::box(s, bx + 2, by + 2, std::max(1, 18 * st.batt / 100), 7, bi);
    if (!st.pmuOk) scanr::centered(s, bx + 11, by + 2, "?", 1, pal::DIM);
    else if (!st.hasCell) for (int i = 0; i < 20; i++) scanr::box(s, bx + 1 + i, by + 10 - i / 2, 1, 1, pal::DIM);
    if (!cell) return;
    char hb[8];
    if (level) snprintf(hb, sizeof hb, "%d%%", st.batt); else snprintf(hb, sizeof hb, "?");
    scanr::centered(s, bx + 12, pw.y + kBattLabelY, hb, 1, bi);
    if (st.charging) { scanr::box(s, bx - 5, by + 5, 3, 1, bi); scanr::box(s, bx - 4, by + 4, 1, 3, bi); }
}

constexpr int kPoiY = 30, kPoiFeedbackY = 36, kPoiLabelY = 16;   // mb - 30 / mb - 36, label at mb - 16 (mb = bottom)
void poi(S& s, const Rect16& mark, const scanr::ChromeState& st) {
    const bool feedback = st.poi != ui::PoiStatus::Ready;
    const uint16_t ink = st.poi == ui::PoiStatus::Saved ? pal::GREEN : pal::AMBER;
    const int mb = mark.y + mark.h;
    scanr::centered(s, mark.x + mark.w / 2, mb - (feedback ? kPoiFeedbackY : kPoiY), "POI", 2, feedback ? ink : pal::TEXT);
    if (feedback) scanr::centered(s, mark.x + mark.w / 2, mb - kPoiLabelY, ui::poiLabel(st.poi), 1, ink);
}

constexpr int kRecY = 30, kRecLineY = 8, kRecUnsavedY = 12;      // rb - 30, rb - 8, rb - 12 (rb = bottom)
void rec(S& s, const Rect16& record, const scanr::ChromeState& st) {
    scanr::ScanScene tmp;
    tmp.rec = st.rec;
    char label[16];
    scanr::recLabel(tmp, label, sizeof label);
    if (st.rec == scanr::Rec::Off) snprintf(label, sizeof label, "REC");
    const bool on = st.rec == scanr::Rec::On;
    const bool warning = st.rec == scanr::Rec::NoCard || st.rec == scanr::Rec::Saving || st.rec == scanr::Rec::Incomplete;
    const uint16_t ink = on ? pal::RED : warning ? pal::AMBER : pal::DIM;
    const int scale = scanr::fitScale(label, record.w - 8, 2), width = scanr::textW(label, scale);
    const int x = record.x + (record.w - width) / 2;
    const int rb = record.y + record.h;
    scanr::txt(s, x, rb - kRecY, label, scale, ink);
    if (on || st.rec == scanr::Rec::Saving) scanr::box(s, x, rb - kRecLineY, width, 2, ink);
    if (st.rec == scanr::Rec::Incomplete) scanr::centered(s, record.x + record.w / 2, rb - kRecUnsavedY, "UNSAVED", 1, ink);
}

}  // namespace

S clipTo(const S& s, const Rect16& r) {
    S o = s;
    const int y0 = std::max(s.y0, (int)r.y), y1 = std::min(s.y0 + s.h, r.y + r.h);
    const int lo = std::max(s.lo, (int)r.x), hi = std::min(s.hi, r.x + r.w);
    if (y1 <= y0 || hi <= lo) { o.h = 0; o.hi = o.lo; return o; }
    o.px = s.px + (y0 - s.y0) * s.stride + (lo - s.lo);
    o.y0 = y0; o.h = y1 - y0; o.lo = lo; o.hi = hi;    // stride kept
    return o;
}

uint16_t colour(const Color& c, uint16_t fallback) {
    if (c.kind == 3) {   // mix: v = a | b << 5 | n << 10 | (d - 1) << 13 (loader.cpp colourFrom)
        const uint16_t v = c.v;
        return ui::Canvas::mix(scanr::roleColor(v & 0x1F), scanr::roleColor(v >> 5 & 0x1F), v >> 10 & 7, (v >> 13 & 7) + 1);
    }
    return c.kind == 2 ? c.v : c.kind == 1 ? scanr::roleColor(c.v) : fallback;
}
uint16_t colour(const Color& c, uint16_t fallback, const v2data::Ctx& d) {
    if (c.kind == 5) return d.sc.detail ? domr::bandColor(d.sc.detail->band) : fallback;
    return colour(c, fallback);
}

uint64_t modeBits(const v2data::Ctx& d) {
    uint64_t bits = 1ull << v2data::M_NONE;
    for (int m = v2data::M_NONE + 1; m < v2data::M_N; ++m) if (v2data::modeOn((v2data::Mode)m, d)) bits |= 1ull << m;
    return bits;
}

bool shownUnder(const Theme& t, int bi, uint64_t modes) {
    for (int guard = 0; bi >= 0 && bi < t.nBlocks && guard < v2lim::MAX_BLOCKS; ++guard) {   // the block, then its groups
        const Block& b = t.blocks[bi];
        if (b.mode != v2data::M_NONE && b.mode < 64 && ((modes >> b.mode & 1u) != 0) == b.modeNot) return false;
        bi = b.group;
    }
    return true;
}

int paraCols(const Block& b) {
    const int scale = b.scale ? b.scale : 1;
    return (b.r.w - 2 * b.para.textX) / (6 * scale);
}

void para(S& s0, const Block& b, const v2data::Ctx& d0) {
    S s = clipTo(s0, b.r);
    if (s.h <= 0 || s.hi <= s.lo) return;
    v2data::Ctx d = d0;
    d.paraLines = b.para.lines;           // this block's page size and columns (the runner sets the same)
    const int cols = paraCols(b), scale = b.scale ? b.scale : 1;
    d.paraCols = cols;
    const uint16_t ink = colour(b.ink, pal::TEXT, d0);
    for (int k = 0; k < b.para.lines; ++k) {
        const int y = b.r.y + k * b.para.lineH;
        if (y >= b.r.y + b.r.h) break;
        if (y >= s.y0 + s.h) break;                        // below this strip
        if (y + scanr::lineH(scale) <= s.y0) continue;      // above it (each line re-splits the text: only the strip's)
        char line[96];
        if (v2data::paraLine((v2data::Src)b.source, d, cols, k, line, sizeof line) == 0) return;
        if (!line[0]) continue;
        const int inner = b.r.w - 2 * b.para.textX;
        const int ls = b.para.fit ? scanr::fitScale(line, inner, scale) : scale;   // "fit": each line at its own largest scale
        const int tw = scanr::textW(line, ls);   // each line aligned on its own
        const int x = b.r.x + b.para.textX + (b.align == AL_RIGHT ? inner - tw : b.align == AL_CENTER ? (inner - tw) / 2 : 0);
        scanr::txt(s, x, y, line, ls, ink);
    }
}


const char* labelOf(const Theme& t, const Block& b, const BlockState& st) { return b.type == B_VALUE ? st.text : t.str(b.str); }

LabelBox labelBox(const Block& b, const char* label) {
    LabelBox o;
    o.scale = b.fit ? scanr::fitScale(label, b.r.w - 8, b.fit) : b.scale;
    o.tw = scanr::textW(label, o.scale);
    o.lh = scanr::lineH(o.scale);
    o.x = b.textX != 0xFF ? b.r.x + b.textX
        : b.align == AL_LEFT ? b.r.x : b.align == AL_RIGHT ? b.r.x + b.r.w - o.tw : b.r.x + (b.r.w - o.tw) / 2;
    o.y = b.textY != 0xFF ? b.r.y + b.textY
        : b.valign == VA_TOP ? b.r.y : b.valign == VA_BOTTOM ? b.r.y + b.r.h - o.lh : b.r.y + (b.r.h - o.lh) / 2;
    return o;
}

bool inkRect(const Theme& t, int bi, const BlockState& st, Rect16& out) {
    const Block& b = t.blocks[bi];
    out = Rect16{b.r.x, b.r.y, 0, 0};
    if (!(b.type == B_TEXT || b.type == B_BUTTON || (b.type == B_VALUE && b.show == SH_TEXT))) return false;
    const char* label = labelOf(t, b, st);
    if (!label[0]) return true;
    const LabelBox lb = labelBox(b, label);
    const int x0 = lb.x > b.r.x ? lb.x : b.r.x, y0 = lb.y > b.r.y ? lb.y : b.r.y;
    const int x1 = lb.x + lb.tw < b.r.x + b.r.w ? lb.x + lb.tw : b.r.x + b.r.w, y1 = lb.y + lb.lh < b.r.y + b.r.h ? lb.y + lb.lh : b.r.y + b.r.h;
    if (x1 > x0 && y1 > y0) out = Rect16{(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
    return true;
}

void alertVideoBlock(S& s, const scanr::AlertScene& al, const uieng::Rect& area, const AlertX& x, const scanr::RadarVideo* v, uint32_t seed, uint32_t videoMs,
                     const fontpack::Font* const* fonts) {
    const uint32_t age = al.age, L = alertInLen(x);
    const alertfx::Fx fx = (alertfx::Fx)x.fxIn;
    const int t = alertInProgress(x, age);
    if (t < 1024) { alertfx::draw(s, alertfx::Play{area, v, videoMs, fx, false, t, age, seed, L}); return; }
    if (v) scanr::videoRectInto(s, *v, videoMs, area);
    else scanr::box(s, area.x, area.y, area.w, area.h, pal::VOID);
    alertfx::holdOverlay(s, alertfx::Play{area, v, videoMs, fx, false, 1024, age - L, seed, L});
    const bool hi = scanr::alertLevel(al) == 2;
    const uint16_t edge = scanr::alertEdge(al.conf);
    scanr::Rc r{s, area.x, area.y, area.w, area.h};
    // The alarm goes under the words (final review M1): a placed line may touch the block's edge, and nothing may hide the words.
    if (hi) scanr::alertAlarm(r, edge, (int)age);
    // The words (plan decision 6: their own reveal from the in's end): placed in the theme's rects (outlined, plates), else
    // layer 1's layout with the outline.
    if (x.words) scanr::alertTextPlaced(s, al, edge, (int)(age - L), scanr::beatFor(hi), x.line, fonts);
    else scanr::alertText(r, al, edge, (int)(age - L), scanr::beatFor(hi), true);
}

void drawBlock(S& s0, const Theme& t, int bi, const BlockState& st, const v2data::Ctx& d, const Assets& a) {
    drawBlock(s0, t, bi, st, d, a, modeBits(d));
}

void drawBlock(S& s0, const Theme& t, int bi, const BlockState& st, const v2data::Ctx& d, const Assets& a, uint64_t modes) {
    const Block& b = t.blocks[bi];
    if (b.type == B_NONE) return;   // never loaded (the retired classic slot): nothing to draw
    if (!shownUnder(t, bi, modes)) return;
    if (b.type == B_ALERT) {   // 2.0 alerts: v1's takeover in the block's rect, clipped to it; its rite (kRiteTheme: the theme's) or its clip
        if (!d.sc.scan) return;
        S s = clipTo(s0, b.r);
        if (s.h <= 0 || s.hi <= s.lo) return;
        if (const AlertX* x = alertVideoX(t, b)) {   // layer 2: its video and transitions
            alertVideoBlock(s, d.sc.scan->alert, urect(b.r), *x, x->video < v2lim::MAX_VIDEO_FILES ? a.video[x->video] : nullptr, alertSeed(d.sc.scan->alert, bi),
                            st.videoClock ? st.videoMs : d.sc.scan->alert.age, a.font);
            return;
        }
        if (b.rite == scanr::RITE_SIGIL) { v2em3::drawAlert(s, urect(b.r), d.sc.scan->alert); return; }   // EM3RITUS: over the daemon
        if (b.rite == scanr::RITE_SEANCE) {   // GRIMOIRE: the seal answers, in the block's font
            scanr::FontScope fs(b.font < t.nFonts ? a.font[b.font] : nullptr, urect(b.r));
            v2seance::draw(s, urect(b.r), d.sc.scan->alert, scanr::alertEdge(d.sc.scan->alert.conf));
            return;
        }
        const artpack::Art* clip = b.art < v2lim::MAX_ART_FILES ? a.art[b.art] : nullptr;
        scanr::drawAlertTakeover(s, *d.sc.scan, urect(b.r), b.rite == kRiteTheme ? -1 : (int)b.rite, clip);
        return;
    }
    if (b.type == B_LIST) {
        v2listdraw::list(s0, t, b, d, b.frame.art < v2lim::MAX_ART_FILES ? a.art[b.frame.art] : nullptr, &a);
        return;
    }
    if (b.type == B_EM3) {   // EM3RITUS: a living part from the runner's Look (none: nothing drawn)
        int kind = v2theme::C_N;   // whose symbol the frame's medallion carries
        for (int i = 0; i < t.nScreens; ++i) if (bi >= t.screens[i].first && bi < t.screens[i].first + t.screens[i].n) kind = t.screens[i].engine;
        S s = clipTo(s0, b.r);
        if (st.em3 && s.h > 0 && s.hi > s.lo) v2em3::draw(s, (v2em3::Part)b.part, *st.em3, (uint8_t)kind);
        return;
    }
    if (b.type == B_SEAL) {   // GRIMOIRE: the seal from the runner's state (none: nothing drawn), its inks through today's palette
        if (!st.seal) return;    // (the runner always supplies its state; no static seeking State: internal RAM is scarce)
        const v2seal::Inks k = v2seal::defaultInks();
        v2seal::draw(s0, b.r, *st.seal,
                     v2seal::Inks{colour(b.seal.ground, k.ground), colour(b.seal.bone, k.bone), colour(b.seal.ember, k.ember),
                                  colour(b.seal.blood, k.blood), colour(b.seal.ash, k.ash), colour(b.seal.violet, k.violet)});
        return;
    }
    S s = clipTo(s0, b.r);
    if (s.h <= 0 || s.hi <= s.lo) return;
    Color bg = b.bg, inkC = b.ink, edge = Color{0, 0};
    if (b.type == B_TEXT) edge = b.edge;   // stage 6a: a text block may carry a frame (Detail's cards and BACK)
    if (b.type == B_BUTTON) {
        edge = b.edge;
        const Look* l = st.disabled ? &b.disabled : st.pressed ? &b.pressed : st.selected ? &b.selected : nullptr;
        if (l && l->bg.kind) bg = l->bg;
        if (l && l->ink.kind) inkC = l->ink;
        if (l && l->edge.kind) edge = l->edge;
    }
    if (b.type == B_VALUE && st.tone > T_NEUTRAL && st.tone < T_N && b.value.tone[st.tone].kind) inkC = b.value.tone[st.tone];
    const uint16_t ink = colour(inkC, pal::TEXT, d);
    if (bg.kind) scanr::box(s, b.r.x, b.r.y, b.r.w, b.r.h, colour(bg, pal::VOID));
    if (b.frame.art < v2lim::MAX_ART_FILES && a.art[b.frame.art]) scanr::nineInto(s, *a.art[b.frame.art], urect(b.r), b.frame.slice);
    if (edge.kind) scanr::frame(s, b.r.x, b.r.y, b.r.w, b.r.h, colour(edge, pal::EDGE));
    if (b.type == B_PICTURE) {
        if (b.art < v2lim::MAX_ART_FILES && a.art[b.art]) scanr::artInto(s, *a.art[b.art], b.r.x, b.r.y, st.frame);
        return;
    }
    if (b.type == B_GROUP) return;
    if (b.type == B_MAP) {   // Domain's map (v1's drawMap with the block's inks); clipped to this strip and the rect
        if (d.sc.domain) {
            const domr::MapInks def = domr::MapInks::v1();   // an unset role is v1's
            domr::drawMap(s, urect(b.r), *d.sc.domain, domr::MapInks{colour(b.map.panel, def.panel), colour(b.map.edge, def.edge), colour(b.map.grid, def.grid),
                                                                     colour(b.map.ring, def.ring), colour(b.map.text, def.text), colour(b.map.dim, def.dim)});
        }
        return;
    }
    if (b.type == B_CHART) {   // Detail's RSSI history (v1's drawChart with the block's inks); none while the device is gone (v1)
        if (d.sc.detail && d.sc.detail->valid)
            detr::drawChart(s, urect(b.r), *d.sc.detail, colour(b.chart.panel, pal::PANEL, d), colour(b.chart.edge, pal::EDGE, d),
                            colour(b.chart.text, pal::DIM, d));
        return;
    }
    if (b.type == B_TOUCHPAD) {   // Aspect's touch-test pad (v1's aspr::drawPad with the block's inks); clipped to this strip and the rect
        if (d.sc.aspect)
            aspr::drawPad(s, urect(b.r), d.sc.aspect->control, colour(b.pad.edge, pal::EDGE, d), colour(b.pad.cross, pal::WITCH_HI, d),
                          colour(b.pad.dot, pal::GREEN, d));
        return;
    }
    if (b.type >= B_COUNT && b.type <= B_SPECTRUM) {   // Scan's parts: drawn from the Scan scene (none: only bg and frame)
        if (!d.sc.scan) return;
        switch (b.type) {
        case B_COUNT: v2scan::count(s, b, *d.sc.scan, t.str(b.str)); break;
        case B_BADGE: v2scan::badge(s, b.r, *d.sc.scan); break;
        case B_CHANNEL: v2scan::channel(s, b.r, *d.sc.scan); break;
        case B_RADAR: v2scan::radar(s, b.r, *d.sc.scan); break;
        default: v2scan::spectrum(s, b.r, *d.sc.scan); break;
        }
        return;
    }
    static const scanr::ChromeState kNoChrome{};
    const scanr::ChromeState& c = d.chrome ? *d.chrome : kNoChrome;
    const fontpack::Font* font = b.font < v2lim::MAX_FONT_FILES ? a.font[b.font] : nullptr;
    scanr::FontScope fs(font, urect(b.r));
    if (b.type == B_PARA) { para(s0, b, d); return; }
    if (b.type == B_VALUE && b.show != SH_TEXT) {
        switch (b.show) {
        case SH_TITLE: title(s, b.r, c); break;
        case SH_BATTERY: battery(s, b.r, c); break;
        case SH_SD: sdIcon(s, b.r, c); break;
        case SH_POI: poi(s, b.r, c); break;
        case SH_REC: rec(s, b.r, c); break;
        default: break;
        }
        return;
    }
    if (b.type == B_BUTTON && b.icon == IC_MENU)
        for (int y : {8, 13, 18}) scanr::box(s, b.r.x + 14, b.r.y + y, 16, 2, ink);   // drawChrome's MENU bars
    const char* label = labelOf(t, b, st);
    if (!label[0]) return;
    const LabelBox lb = labelBox(b, label);
    const int x = lb.x, y = lb.y, tw = lb.tw;
    scanr::txt(s, x, y, label, lb.scale, ink);
    const bool ul = b.ulWhen == UW_ALWAYS || (b.ulWhen == UW_ON && st.on) || (b.ulWhen == UW_SELECTED && st.selected);
    if (ul) scanr::box(s, b.ulW ? b.r.x + b.ulX : x, b.r.y + b.ulY, b.ulW ? b.ulW : tw, 2, colour(b.ulInk, ink));
}

Rect16 ringRect(int x, int y) {
    const int d = 2 * RING_R + 1;
    int x0 = x - RING_R, y0 = y - RING_R;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x0 + d > v2lim::PANEL_W) x0 = v2lim::PANEL_W - d;
    if (y0 + d > v2lim::PANEL_H) y0 = v2lim::PANEL_H - d;
    return Rect16{(int16_t)x0, (int16_t)y0, (int16_t)d, (int16_t)d};
}

int turn(int dx, int dy) {
    if (!dx && !dy) return 0;
    const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    int a;   // 128 per octant: the smaller/larger ratio approximates the angle inside it
    if (dx >= 0 && dy < 0)       a = ax <= ay ? ax * 128 / ay : 256 - ay * 128 / ax;
    else if (dx > 0 && dy >= 0)  a = ay <= ax ? 256 + ay * 128 / ax : 512 - ax * 128 / ay;
    else if (dx <= 0 && dy > 0)  a = ax <= ay ? 512 + ax * 128 / ay : 768 - ay * 128 / ax;
    else                         a = ay <= ax ? 768 + ay * 128 / ax : 1024 - ax * 128 / ay;
    return a > 1023 ? 1023 : a;
}

void drawRing(S& s, const Ring& r) {
    if (!r.on) return;
    const Rect16 rr = ringRect(r.x, r.y);
    const int cx = rr.x + RING_R, cy = rr.y + RING_R;
    const int out2 = RING_R * RING_R, in2 = (RING_R - RING_THICK) * (RING_R - RING_THICK);
    const int fill = (r.step > RING_STEPS ? RING_STEPS : r.step) * (1024 / RING_STEPS);
    const int y0 = std::max(s.y0, (int)rr.y), y1 = std::min(s.y0 + s.h, rr.y + rr.h);
    for (int y = y0; y < y1; ++y) {
        const int dy = y - cy;
        for (int x = rr.x; x < rr.x + rr.w; ++x) {
            const int dx = x - cx, d2 = dx * dx + dy * dy;
            if (d2 > out2 || d2 <= in2) continue;
            scanr::pt(s, x, y, turn(dx, dy) < fill ? pal::WITCH_HI : pal::DIM);
        }
    }
}

}  // namespace v2draw
