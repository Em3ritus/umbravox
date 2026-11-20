// Host test for ui/v2/lists.h (the Codex and Echoes list sources and their row fields), the stage-4 value sources
// (draw.cpp v2data::read), ui/v2/context.h and ui/v2/project.h (the projection with the theme's row count).
// Built with ASan/UBSan.
#include "../ui/v2/lists.h"
#include "../ui/v2/context.h"
#include "../ui/v2/project.h"
#include "../ui/v2/draw.h"
#include "codex_fixture.h"
#include "echoes_fixture.h"
#include <cstdio>
#include <cstring>
#include <string>
using namespace v2data;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

static std::string fieldOf(Src s, const Ctx& d, int row, uint8_t f, int* num = nullptr) {
    char out[96]; int n = -12345;
    v2list::field(s, d, row, f, out, sizeof out, n);
    if (num) *num = n;
    return out;
}
static std::string value(Src s, const Ctx& d, v2theme::Tone* tone = nullptr) {
    char out[32]; v2theme::Tone t = v2theme::T_NEUTRAL;
    read(s, d, out, sizeof out, t);
    if (tone) *tone = t;
    return out;
}

static void codex_fields() {
    const codr::CodexScene sc = codfix::demo(pal::TH_UMBRAVOX);
    Ctx d{}; d.sc.codex = &sc;
    int n = 0;
    expect(v2list::rows(S_CODEX_ROWS, d) == 3, "codex_fields: 3 rows");
    expect(fieldOf(S_CODEX_ROWS, d, 0, CF_NAME) == "NEST-CAM" && fieldOf(S_CODEX_ROWS, d, 0, CF_HIDDEN) == "", "codex_fields: name, not hidden");
    expect(fieldOf(S_CODEX_ROWS, d, 2, CF_NAME) == "" && fieldOf(S_CODEX_ROWS, d, 2, CF_HIDDEN) == "<HIDDEN>", "codex_fields: an empty SSID is <HIDDEN>");
    expect(fieldOf(S_CODEX_ROWS, d, 0, CF_CHAN) == "CH6" && fieldOf(S_CODEX_ROWS, d, 1, CF_CHAN) == "CH44" && fieldOf(S_CODEX_ROWS, d, 2, CF_CHAN) == "BLE", "codex_fields: chan CH6, CH44, BLE");
    fieldOf(S_CODEX_ROWS, d, 1, CF_RSSI, &n);
    expect(n == -63, "codex_fields: rssi as a number");
    fieldOf(S_CODEX_ROWS, d, 2, CF_BAND, &n);
    expect(n == 2, "codex_fields: band as a number");
    int t0 = 0, t1 = 1;
    const std::string th = fieldOf(S_CODEX_ROWS, d, 0, CF_THREAT, &t0);
    const std::string nt = fieldOf(S_CODEX_ROWS, d, 1, CF_THREAT, &t1);
    expect(t0 == 1 && t1 == 0 && !th.empty() && nt.empty(), "codex_fields: threat flag (true reads non-empty, false empty)");
    expect(!strcmp(v2list::key(S_CODEX_ROWS, d, 0), "w:aabbccddeeff") && !strcmp(v2list::key(S_CODEX_ROWS, d, 2), "b:112233445566"), "codex_fields: key per row");
    expect(v2list::key(S_CODEX_ROWS, d, 3) == nullptr && v2list::key(S_CODEX_ROWS, d, -1) == nullptr && fieldOf(S_CODEX_ROWS, d, 5, CF_NAME) == "",
           "codex_fields: out of range reads nothing");
}

static void echo_fields() {
    echr::EchoRow rows[3] = {};
    rows[0] = echr::EchoRow{"HOTEL-WIFI", "A0:A1:A2:A3:A4:A5", false, 12, -61, 6, 3, false, "SEEN WITH AP 00:11:22:33:44:55"};
    rows[1] = echr::EchoRow{"", "02:00:00:00:00:01", true, 240, -77, 11, 1, true, ""};
    rows[2] = echr::EchoRow{"X", "02:00:00:00:00:02", true, 4000000000u, -100, 165, 4000000000u, false, nullptr};
    echr::EchoScene sc = echfix::demo(pal::TH_UMBRAVOX);
    sc.rows = rows; sc.nRows = 3;
    Ctx d{}; d.sc.echoes = &sc;
    expect(v2list::rows(S_ECHO_ROWS, d) == 3 && v2list::key(S_ECHO_ROWS, d, 0) == nullptr, "echo_fields: 3 rows, no keys");
    expect(fieldOf(S_ECHO_ROWS, d, 0, EF_SEEKING) == "HOTEL-WIFI" && fieldOf(S_ECHO_ROWS, d, 1, EF_SEEKING) == "<ANY NETWORK>", "echo_fields: seeking, wildcard");
    expect(fieldOf(S_ECHO_ROWS, d, 0, EF_WHO) == "A0:A1:A2:A3:A4:A5 / UNIVERSAL MAC" && fieldOf(S_ECHO_ROWS, d, 1, EF_WHO) == "02:00:00:00:00:01 / LOCAL MAC",
           "echo_fields: who with UNIVERSAL / LOCAL");
    char want[96];
    snprintf(want, sizeof want, "%d dBm CH%u / %luS / %lu REQ", rows[2].rssi, rows[2].channel, (unsigned long)rows[2].agoS, (unsigned long)rows[2].count);
    expect(fieldOf(S_ECHO_ROWS, d, 0, EF_STATS) == "-61 dBm CH6 / 12S / 3 REQ" && fieldOf(S_ECHO_ROWS, d, 2, EF_STATS) == want, "echo_fields: stats as composeStrip formats it");
    expect(fieldOf(S_ECHO_ROWS, d, 0, EF_LINK) == "SEEN WITH AP 00:11:22:33:44:55" && fieldOf(S_ECHO_ROWS, d, 1, EF_LINK) == "NO OBSERVED AP LINK" &&
           fieldOf(S_ECHO_ROWS, d, 2, EF_LINK) == "NO OBSERVED AP LINK", "echo_fields: link, or the fallback");
}

static void page_values() {
    codr::CodexScene c = codfix::demo(pal::TH_UMBRAVOX);
    c.pageLo = 4; c.pageHi = 6; c.listTotal = 12;
    Ctx d{}; d.sc.codex = &c;
    expect(value(S_CODEX_RANGE, d) == "4-6" && value(S_CODEX_TOTAL, d) == "/ 12", "page_values: codex.range 4-6, codex.total / 12");
    int off = -1, shown = -1, total = -1;
    v2list::page(S_CODEX_ROWS, d, off, shown, total);
    expect(off == 3 && shown == 3 && total == 12, "page_values: codex page offset 3, shown 3, total 12");
    echr::EchoScene e = echfix::demo(pal::TH_UMBRAVOX);
    e.nRows = 2; e.offset = 2; e.total = 11; e.clients = 4;
    Ctx g{}; g.sc.echoes = &e;
    v2theme::Tone t = v2theme::T_ALERT;
    expect(value(S_ECHO_PAGE, g) == "3-4 / 11", "page_values: echoes.page 3-4 / 11");
    expect(value(S_ECHO_DROPS, g, &t) == "QDROP 0 / EVICT 0" && t == v2theme::T_NEUTRAL, "page_values: echoes.drops neutral at 0 / 0");
    e.drops = 2; expect(value(S_ECHO_DROPS, g, &t) == "QDROP 2 / EVICT 0" && t == v2theme::T_WARN, "page_values: drops > 0 warns");
    e.drops = 0; e.evicted = 5; expect(value(S_ECHO_DROPS, g, &t) == "QDROP 0 / EVICT 5" && t == v2theme::T_WARN, "page_values: evicted > 0 warns");
    expect(value(S_ECHO_COUNT, g) == "4 MACS", "page_values: echoes.count with clients");
    e.clients = 0; expect(value(S_ECHO_COUNT, g) == "11", "page_values: echoes.count the total when more than shown");
    e.total = 2; expect(value(S_ECHO_COUNT, g) == "", "page_values: echoes.count empty when all are shown");
    e.total = 0; e.nRows = 0; e.offset = 0;
    expect(value(S_ECHO_PAGE, g) == "0-0 / 0", "page_values: echoes.page empty");
    v2list::page(S_ECHO_ROWS, g, off, shown, total);
    expect(off == 0 && shown == 0 && total == 0, "page_values: echoes page empty");
}

static void empty_text() {
    codr::CodexScene c = codfix::demo(pal::TH_UMBRAVOX);
    Ctx d{}; d.sc.codex = &c;
    expect(!strcmp(v2list::emptyText(S_CODEX_ROWS, d), ""), "empty_text: codex with rows");
    c.listTotal = 0;
    expect(!strcmp(v2list::emptyText(S_CODEX_ROWS, d), "NOTHING YET") && v2list::rows(S_CODEX_ROWS, d) == 0, "empty_text: codex NOTHING YET, no rows");
    echr::EchoScene e = echfix::demo(pal::TH_UMBRAVOX, true);
    Ctx g{}; g.sc.echoes = &e;
    expect(!strcmp(v2list::emptyText(S_ECHO_ROWS, g), "NO PROBES HEARD"), "empty_text: echoes NO PROBES HEARD");
    e.available = false;
    expect(!strcmp(v2list::emptyText(S_ECHO_ROWS, g), "PROBE CAPTURE UNAVAILABLE"), "empty_text: echoes PROBE CAPTURE UNAVAILABLE");
}

static void null_scene_reads_empty() {
    Ctx d{};
    int off = 9, shown = 9, total = 9;
    v2list::page(S_CODEX_ROWS, d, off, shown, total);
    bool ok = v2list::rows(S_CODEX_ROWS, d) == 0 && v2list::rows(S_ECHO_ROWS, d) == 0 && fieldOf(S_CODEX_ROWS, d, 0, CF_NAME) == "" &&
              fieldOf(S_ECHO_ROWS, d, 0, EF_WHO) == "" && v2list::key(S_CODEX_ROWS, d, 0) == nullptr && !strcmp(v2list::emptyText(S_CODEX_ROWS, d), "") &&
              off == 0 && shown == 0 && total == 0;
    for (Src s : {S_CODEX_RANGE, S_CODEX_TOTAL, S_CODEX_FILTER, S_ECHO_PAGE, S_ECHO_DROPS, S_ECHO_COUNT, S_SEL_NAME, S_SEL_BAND}) ok &= value(s, d) == "";
    expect(ok, "null_scene_reads_empty: no scene, no context: every list and value reads empty");
}

static ui::State listState(int nSights, int nEchoes) {
    ui::State s;
    s.nSights = (uint8_t)nSights; s.totalSights = 14; s.scroll = 3; s.filter = 1;
    for (int i = 0; i < nSights; i++) {
        snprintf(s.sights[i].ssid, ui::SSID_MAX, i == 2 ? "" : "NET-%d", i);
        for (int k = 0; k < 6; k++) s.sights[i].mac[k] = (uint8_t)(i * 16 + k);
        s.sights[i].rssi = (int8_t)(-40 - i * 7); s.sights[i].band = (uint8_t)(i % 3); s.sights[i].chan = (uint8_t)(1 + i);
    }
    s.nEchoes = (uint8_t)nEchoes; s.echoTotal = 11; s.echoClients = 4; s.echoDrops = 1; s.echoEvicted = 2;
    for (int i = 0; i < nEchoes; i++) {
        snprintf(s.echoes[i].ssid, ui::SSID_MAX, "E-%d", i); s.echoes[i].randomised = i & 1; s.echoes[i].agoS = 10u * i;
        for (int k = 0; k < 6; k++) s.echoes[i].mac[k] = (uint8_t)(0xA0 + i + k);
        s.echoes[i].linked = i == 1; s.echoes[i].rssi = (int8_t)(-50 - i); s.echoes[i].chan = (uint8_t)(6 + i); s.echoes[i].observations = 3u + i;
    }
    s.set.theme = pal::TH_BAPH0MAU5;
    return s;
}
static bool sameCodex(const codr::CodexScene& a, const codr::CodexScene& b) {
    bool ok = a.filter == b.filter && a.nRows == b.nRows && a.pageLo == b.pageLo && a.pageHi == b.pageHi && a.listTotal == b.listTotal &&
              a.theme == b.theme && a.now == b.now && a.nodes == b.nodes && a.battPct == b.battPct && a.rec == b.rec && a.sd == b.sd;
    for (int i = 0; ok && i < a.nRows; ++i)
        ok = !strcmp(a.rows[i].key, b.rows[i].key) && !strcmp(a.rows[i].label, b.rows[i].label) && a.rows[i].band == b.rows[i].band &&
             a.rows[i].rssi == b.rows[i].rssi && a.rows[i].chan == b.rows[i].chan && a.rows[i].threat == b.rows[i].threat;
    return ok;
}
static bool sameEcho(const echr::EchoScene& a, const echr::EchoScene& b) {
    bool ok = a.nRows == b.nRows && a.total == b.total && a.clients == b.clients && a.offset == b.offset && a.drops == b.drops &&
              a.evicted == b.evicted && a.available == b.available && a.theme == b.theme && a.now == b.now;
    for (int i = 0; ok && i < a.nRows; ++i)
        ok = !strcmp(a.rows[i].seeking, b.rows[i].seeking) && !strcmp(a.rows[i].who, b.rows[i].who) && a.rows[i].randomised == b.rows[i].randomised &&
             a.rows[i].agoS == b.rows[i].agoS && a.rows[i].rssi == b.rows[i].rssi && a.rows[i].channel == b.rows[i].channel &&
             a.rows[i].count == b.rows[i].count && a.rows[i].wildcard == b.rows[i].wildcard && !strcmp(a.rows[i].link, b.rows[i].link);
    return ok;
}
static void projection_matches_v1() {
    uiproj::Chrome ch; ch.now = 7000; ch.batt = 64; ch.hasCell = true;
    const ui::State s = listState(8, 2);
    static codpres::CodexStore a, b;
    uiproj::codex(a, s, ch);
    v2proj::codex(b, s, ch, uieng::codex(480, 320).nRows);
    expect(sameCodex(a.scene(), b.scene()) && b.scene().nRows == 3, "projection_matches_v1: codex with v1's row count equals uiproj::codex");
    v2proj::codex(b, s, ch, 5);
    expect(b.scene().nRows == 5 && b.scene().pageLo == 4 && b.scene().pageHi == 8, "projection_matches_v1: codex with 5 rows: 5 rows, page 4-8");
    static echpres::EchoStore e1, e2;
    uiproj::echoes(e1, s, ch);
    v2proj::echoes(e2, s, ch, uieng::echoes(480, 320).nRows);
    expect(sameEcho(e1.scene(), e2.scene()) && e2.scene().nRows == 2, "projection_matches_v1: echoes with v1's row count equals uiproj::echoes");
    const ui::State m = listState(8, 6);
    v2proj::echoes(e2, m, ch, 5);
    expect(e2.scene().nRows == 5, "projection_matches_v1: echoes with 5 rows: 5 rows");
}

static void context_sources() {
    v2ctx::Context c{};
    Ctx d{}; d.ctx = &c;
    const char* names[4] = {"WIFI", "5 GHZ", "BLE", "LOCATED"};
    bool ok = true;
    for (int f = 0; f < 4; ++f) { c.filter = (uint8_t)f; ok &= value(S_CODEX_FILTER, d) == names[f]; }
    expect(ok, "context_sources: codex.filter WIFI / 5 GHZ / BLE / LOCATED");
    expect(value(S_SEL_NAME, d) == "" && value(S_SEL_BAND, d) == "", "context_sources: no selection reads empty");
    c.hasSel = true; snprintf(c.selName, sizeof c.selName, "NEST-CAM"); c.selBand = 1;
    expect(value(S_SEL_NAME, d) == "NEST-CAM" && value(S_SEL_BAND, d) == "5 GHZ", "context_sources: selected.name and selected.band");
}

static void spec_table() {
    const v2list::Spec* c = v2list::spec(S_CODEX_ROWS);
    const v2list::Spec* e = v2list::spec(S_ECHO_ROWS);
    expect(c && c->src == S_CODEX_ROWS && c->window == 8 && c->keyed && c->engine == v2theme::C_CODEX && c->nFields == CF_N &&
               c->rowAction == v2nav::ACT_OPEN_ROW,
           "spec_table: codex.filtered window 8, keyed, codex screen, opens rows");
    expect(e && e->src == S_ECHO_ROWS && e->window == 6 && !e->keyed && e->engine == v2theme::C_ECHOES && e->nFields == EF_N &&
               e->rowAction == v2nav::ACT_NONE,
           "spec_table: echoes.rows window 6, not keyed, echoes screen, no row action");
    expect(v2list::spec(S_GPS_FIX) == nullptr && v2list::spec(S_CODEX_RANGE) == nullptr && v2list::spec(S_N) == nullptr,
           "spec_table: a non-list source has no spec");
    bool ok = true;
    for (Src s : {S_CODEX_ROWS, S_ECHO_ROWS}) {
        const v2list::Spec* p = v2list::spec(s);
        for (uint8_t f = 0; p && f < p->nFields; ++f) {
            uint8_t back = 0xFF;
            ok &= fieldFrom(s, p->fieldNames[f], back) && back == f && !strcmp(fieldName(s, f), p->fieldNames[f]);
        }
        uint8_t none = 0;
        ok &= !fieldFrom(s, "nope", none);
    }
    expect(ok, "spec_table: every field name round-trips through fieldFrom");
    expect(listSrc(S_CODEX_ROWS) && listSrc(S_ECHO_ROWS) && !listSrc(S_GPS_FIX) && listWindow(S_GPS_FIX) == 0 && !listKeyed(S_ECHO_ROWS) &&
               fieldIsFlag(S_CODEX_ROWS, CF_RSSI) && fieldIsFlag(S_CODEX_ROWS, CF_BAND) && fieldIsFlag(S_CODEX_ROWS, CF_THREAT) &&
               !fieldIsFlag(S_CODEX_ROWS, CF_NAME) && !fieldIsFlag(S_ECHO_ROWS, EF_WHO) && !fieldIsFlag(S_GPS_FIX, 0),
           "spec_table: listSrc / listWindow / listKeyed / fieldIsFlag read the table");
}

int main() {
    pal::setTheme(pal::TH_UMBRAVOX);
    codex_fields(); echo_fields(); page_values(); empty_text(); null_scene_reads_empty(); projection_matches_v1(); context_sources(); spec_table();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
