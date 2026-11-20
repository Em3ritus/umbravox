// lists.cpp -- see lists.h. Formats copied from codr::, echr::, omnr:: and flsr::composeStrip.
#include "lists.h"
#include "../codex_render.h"
#include "../echoes_render.h"
#include "../omens_render.h"
#include "../files_render.h"
#include "../domain_render.h"
#include "../model.h"
#include <stdio.h>

namespace v2list {

using namespace v2data;

static_assert(ui::MAX_SIGHTS == 8 && ui::MAX_ECHO_ROWS == 6 && ui::MAX_OMEN_ROWS == 6, "v2list::spec windows");
static_assert(ui::FILE_NAME_MAX == 64, "files.rows title buffer");

namespace {
// The columns v1 Files clips a row title to: (list.w - 12) / 6 at 480 wide (list.w 464).
constexpr int FILE_TITLE_COLS = (464 - 12) / 6;
// v1 clips a title to FILE_TITLE_COLS (75) into a 64-byte buffer, so its real clip is 63 characters; no title reaches
// either bound, so the 72-byte buffer below draws exactly v1's text.
static_assert(FILE_TITLE_MAX <= 63 && FILE_TITLE_MAX <= FILE_TITLE_COLS, "a files.rows title fits v1's 63-character clip");
}

int rows(Src s, const Ctx& d) {
    if (s == S_CODEX_ROWS) return d.sc.codex && d.sc.codex->listTotal != 0 ? d.sc.codex->nRows : 0;
    if (s == S_ECHO_ROWS) return d.sc.echoes ? d.sc.echoes->nRows : 0;
    if (s == S_OMEN_ROWS) return d.sc.omens && d.sc.omens->total != 0 && d.sc.omens->rows ? d.sc.omens->nRows : 0;
    if (s == S_FILE_ROWS) return d.sc.files && d.sc.files->card && d.sc.files->rows && d.sc.files->nRows > 0 ? d.sc.files->nRows : 0;
    if (s == S_DOMAIN_ROWS) return d.sc.domain && d.sc.domain->rows && d.sc.domain->nRows > 0 ? d.sc.domain->nRows : 0;
    return 0;
}

void field(Src s, const Ctx& d, int row, uint8_t f, char* out, size_t cap, int& num) {
    num = 0;
    if (!out || !cap) return;
    out[0] = 0;
    if (s == S_CODEX_ROWS) {
        if (!d.sc.codex || row < 0 || row >= d.sc.codex->nRows || !d.sc.codex->rows) return;
        const codr::CodexRow& g = d.sc.codex->rows[row];
        const char* label = g.label ? g.label : "";
        switch (f) {
        case CF_NAME: snprintf(out, cap, "%s", label); break;
        case CF_HIDDEN: if (!label[0]) snprintf(out, cap, "<HIDDEN>"); break;
        case CF_CHAN: if (g.band == 2) snprintf(out, cap, "BLE"); else snprintf(out, cap, "CH%d", g.chan); break;
        case CF_RSSI: num = g.rssi; snprintf(out, cap, "%d", g.rssi); break;
        case CF_BAND: num = g.band; snprintf(out, cap, "%s", g.band == 0 ? "WIFI" : g.band == 1 ? "5 GHZ" : "BLE"); break;
        case CF_THREAT: num = g.threat ? 1 : 0; if (g.threat) snprintf(out, cap, "THREAT"); break;
        default: break;
        }
        return;
    }
    if (s == S_ECHO_ROWS) {
        if (!d.sc.echoes || row < 0 || row >= d.sc.echoes->nRows || !d.sc.echoes->rows) return;
        const echr::EchoRow& e = d.sc.echoes->rows[row];
        switch (f) {
        case EF_SEEKING: snprintf(out, cap, "%s", e.wildcard ? "<ANY NETWORK>" : e.seeking ? e.seeking : ""); break;
        case EF_WHO: snprintf(out, cap, "%s / %s", e.who ? e.who : "", e.randomised ? "LOCAL MAC" : "UNIVERSAL MAC"); break;
        case EF_STATS: snprintf(out, cap, "%d dBm CH%u / %luS / %lu REQ", e.rssi, e.channel, (unsigned long)e.agoS, (unsigned long)e.count); break;
        case EF_LINK: snprintf(out, cap, "%s", e.link && e.link[0] ? e.link : "NO OBSERVED AP LINK"); break;
        default: break;
        }
        return;
    }
    if (s == S_OMEN_ROWS) {
        if (row < 0 || row >= rows(s, d)) return;
        const omnr::OmenRow& o = d.sc.omens->rows[row];
        switch (f) {
        case OF_OMEN: snprintf(out, cap, "%s", o.omen ? o.omen : ""); break;
        case OF_SOURCE: snprintf(out, cap, "%s", o.source ? o.source : ""); break;
        case OF_CONF:    // num: the row's colour (0 LOW, 1 MEDIUM, 2 HIGH, 3 a test row)
            num = o.test ? 3 : o.conf >= 2 ? 2 : o.conf == 1 ? 1 : 0;
            snprintf(out, cap, "%s", o.test ? "SIMULATED" : o.conf >= 2 ? "HIGH" : o.conf == 1 ? "MEDIUM" : "LOW");
            break;
        case OF_AGO: omnr::agoStr(out, (int)cap, o.agoS); break;
        case OF_TEST: num = o.test ? 1 : 0; if (o.test) snprintf(out, cap, "TEST"); break;
        case OF_LOCATED: num = o.located ? 1 : 0; if (o.located) snprintf(out, cap, "LOCATED"); break;
        default: break;
        }
        return;
    }
    if (s == S_DOMAIN_ROWS) {   // band, rssi and chan are the pieces of v1's stats line; stats is the line itself (domr::rowStats)
        if (row < 0 || row >= rows(s, d)) return;
        const domr::DomRow& g = d.sc.domain->rows[row];
        switch (f) {
        case DOF_LABEL: snprintf(out, cap, "%s", g.label ? g.label : "<HIDDEN>"); break;
        case DOF_BAND: num = g.band; snprintf(out, cap, "%s", g.band == 1 ? "5G" : "2.4G"); break;
        case DOF_RSSI: num = g.rssi; snprintf(out, cap, "%d dBm", g.rssi); break;
        case DOF_CHAN: num = g.chan; snprintf(out, cap, "CH%d", g.chan); break;
        case DOF_MAC: snprintf(out, cap, "%s", g.mac ? g.mac : ""); break;
        case DOF_KEY: snprintf(out, cap, "%s", g.key ? g.key : ""); break;
        case DOF_STATS: { char buf[40]; domr::rowStats(g, buf, sizeof buf); snprintf(out, cap, "%s", buf); break; }   // v1's own, buffer and all
        default: break;
        }
        return;
    }
    if (s == S_FILE_ROWS) {
        if (row < 0 || row >= rows(s, d)) return;
        const flsr::FileRowV& g = d.sc.files->rows[row];
        switch (f) {
        case FF_TITLE: {
            char label[ui::FILE_NAME_MAX + 8], clipped[sizeof label];   // 71 chars: FILE_TITLE_MAX (50) fits
            flsr::fileTitle(g.name ? g.name : "", label, sizeof label);
            snprintf(clipped, sizeof clipped, "%.*s", FILE_TITLE_COLS, label);
            snprintf(out, cap, "%s", clipped);
            break;
        }
        case FF_KIND: {
            const bool organized = g.name && strstr(g.name, "umbravox/");
            snprintf(out, cap, "%s", organized ? (strstr(g.name, "/captures/") ? "CAPTURES" : "SESSION FOLDER") : "LEGACY ROOT");
            break;
        }
        case FF_SIZE: snprintf(out, cap, "%s", g.size ? g.size : ""); break;
        case FF_ACTIVE: num = g.active ? 1 : 0; if (g.active) snprintf(out, cap, "IN USE"); break;
        case FF_SELECTED: num = row == d.sc.files->sel ? 1 : 0; if (num) snprintf(out, cap, "SELECTED"); break;
        default: break;
        }
    }
}

const char* key(Src s, const Ctx& d, int row) {
    if (s == S_OMEN_ROWS) return d.sc.omens && d.sc.omens->rows && row >= 0 && row < d.sc.omens->nRows ? d.sc.omens->rows[row].key : nullptr;
    if (s == S_DOMAIN_ROWS) return d.sc.domain && d.sc.domain->rows && row >= 0 && row < d.sc.domain->nRows ? d.sc.domain->rows[row].key : nullptr;
    if (s != S_CODEX_ROWS || !d.sc.codex || !d.sc.codex->rows || row < 0 || row >= d.sc.codex->nRows) return nullptr;
    return d.sc.codex->rows[row].key;
}

bool keyText(Src s, const Ctx& d, int row, char* out, size_t cap) {
    if (!out || !cap) return false;
    out[0] = 0;
    if (s == S_FILE_ROWS) {
        if (row < 0 || row >= rows(s, d)) return false;
        snprintf(out, cap, "%d", d.sc.files->firstIndex + row);
        return true;
    }
    if ((s == S_OMEN_ROWS || s == S_CODEX_ROWS || s == S_DOMAIN_ROWS) && row >= 0 && row < rows(s, d)) {
        const char* k = key(s, d, row);
        if (!k) return false;
        snprintf(out, cap, "%s", k);
        return true;
    }
    return false;
}

void page(Src s, const Ctx& d, int& offset, int& shown, int& total) {
    offset = shown = total = 0;
    if (s == S_CODEX_ROWS && d.sc.codex) {
        offset = d.sc.codex->pageLo > 0 ? d.sc.codex->pageLo - 1 : 0;
        shown = rows(s, d);
        total = d.sc.codex->listTotal;
    } else if (s == S_ECHO_ROWS && d.sc.echoes) {
        offset = d.sc.echoes->offset;
        shown = d.sc.echoes->nRows;
        total = d.sc.echoes->total;
    } else if (s == S_OMEN_ROWS && d.sc.omens) {
        offset = d.omenOffset > 0 ? d.omenOffset : 0;
        shown = rows(s, d);
        total = d.sc.omens->total;
    } else if (s == S_DOMAIN_ROWS && d.sc.domain) {   // v1's Domain list has no paging: it shows the first rows of the located list
        offset = 0;
        shown = rows(s, d);
        total = d.sc.domain->listTotal;
    } else if (s == S_FILE_ROWS && d.sc.files) {
        offset = d.sc.files->firstIndex;
        shown = rows(s, d);
        total = d.sc.files->total;
    }
}

const char* emptyText(Src s, const Ctx& d) {
    if (s == S_CODEX_ROWS) return d.sc.codex && d.sc.codex->listTotal == 0 ? "NOTHING YET" : "";
    if (s == S_ECHO_ROWS && d.sc.echoes) {
        if (!d.sc.echoes->available) return "PROBE CAPTURE UNAVAILABLE";
        if (!d.sc.echoes->total) return "NO PROBES HEARD";
    }
    if (s == S_OMEN_ROWS && d.sc.omens && d.sc.omens->total == 0) return d.sc.omens->level == 3 ? "ALERTS DISABLED" : "NO MATCHES RECORDED";
    if (s == S_FILE_ROWS && d.sc.files) return !d.sc.files->card ? "NO CARD" : d.sc.files->nRows == 0 ? "NO LOGS" : "";
    return "";
}

const char* emptyText2(Src s, const Ctx& d) {
    if (s == S_OMEN_ROWS && d.sc.omens && d.sc.omens->total == 0) return d.sc.omens->level == 3 ? "CHANGE LEVEL IN SETTINGS" : "THIS BOOT / FILTERED HISTORY";
    return "";
}

v2theme::Tone emptyTone(Src s, const Ctx& d) {
    return s == S_FILE_ROWS && d.sc.files && !d.sc.files->card ? v2theme::T_ALERT : v2theme::T_NEUTRAL;
}

}  // namespace v2list
