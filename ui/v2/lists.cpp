// lists.cpp -- see lists.h. Formats copied from codr::composeStrip and echr::composeStrip.
#include "lists.h"
#include "../codex_render.h"
#include "../echoes_render.h"
#include "../model.h"
#include <stdio.h>

namespace v2list {

using namespace v2data;

static_assert(ui::MAX_SIGHTS == 8 && ui::MAX_ECHO_ROWS == 6, "v2data::listWindow");

int rows(Src s, const Ctx& d) {
    if (s == S_CODEX_ROWS) return d.sc.codex && d.sc.codex->listTotal != 0 ? d.sc.codex->nRows : 0;
    if (s == S_ECHO_ROWS) return d.sc.echoes ? d.sc.echoes->nRows : 0;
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
    }
}

const char* key(Src s, const Ctx& d, int row) {
    if (s != S_CODEX_ROWS || !d.sc.codex || !d.sc.codex->rows || row < 0 || row >= d.sc.codex->nRows) return nullptr;
    return d.sc.codex->rows[row].key;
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
    }
}

const char* emptyText(Src s, const Ctx& d) {
    if (s == S_CODEX_ROWS) return d.sc.codex && d.sc.codex->listTotal == 0 ? "NOTHING YET" : "";
    if (s == S_ECHO_ROWS && d.sc.echoes) {
        if (!d.sc.echoes->available) return "PROBE CAPTURE UNAVAILABLE";
        if (!d.sc.echoes->total) return "NO PROBES HEARD";
    }
    return "";
}

}  // namespace v2list
