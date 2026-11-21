// Host test for ui/v2/lists.h (the Codex and Echoes list sources and their row fields), the stage-4 value sources
// (draw.cpp v2data::read), ui/v2/context.h and ui/v2/project.h (the projection with the theme's row count).
// Built with ASan/UBSan.
#include "../ui/v2/lists.h"
#include "../ui/v2/context.h"
#include "../ui/v2/project.h"
#include "../ui/v2/draw.h"
#include "codex_fixture.h"
#include "echoes_fixture.h"
#include "v2_omens_files_fixture.h"
#include "v2_mesh_domain_fixture.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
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

// ---- stage 4b: Omens and Files ----------------------------------------------------------------------------------------
static void omen_fields() {
    const omnr::OmenScene sc = v2omf::omens(v2omf::O_TEST_FIRST);
    Ctx d{}; d.sc.omens = &sc;
    int n = -1;
    expect(v2list::rows(S_OMEN_ROWS, d) == 3, "omen_fields: 3 rows");
    expect(fieldOf(S_OMEN_ROWS, d, 0, OF_OMEN) == "TEST ALERT" && fieldOf(S_OMEN_ROWS, d, 1, OF_OMEN) == "FLOCK-CAM", "omen_fields: omen word, FLOCK-CAM");
    expect(fieldOf(S_OMEN_ROWS, d, 1, OF_SOURCE) == "camera-7" && fieldOf(S_OMEN_ROWS, d, 2, OF_SOURCE) == "", "omen_fields: source");
    expect(fieldOf(S_OMEN_ROWS, d, 0, OF_CONF, &n) == "SIMULATED" && n == 3, "omen_fields: SIMULATED on the test row, colour 3 (ICE)");
    expect(fieldOf(S_OMEN_ROWS, d, 1, OF_CONF, &n) == "HIGH" && n == 2, "omen_fields: HIGH, colour 2");
    expect(fieldOf(S_OMEN_ROWS, d, 2, OF_CONF, &n) == "MEDIUM" && n == 1, "omen_fields: MEDIUM, colour 1");
    expect(fieldOf(S_OMEN_ROWS, d, 0, OF_AGO) == "3S" && fieldOf(S_OMEN_ROWS, d, 1, OF_AGO) == "42S" && fieldOf(S_OMEN_ROWS, d, 2, OF_AGO) == "5M", "omen_fields: ages 3S 42S 5M");
    omnr::OmenRow r[3] = {{"A", "B", 0, 7200, true}, {"A", "B", 0, 59, false}, {"A", "B", 0, 3599, false}};
    omnr::OmenScene s2 = sc; s2.rows = r;
    Ctx d2{}; d2.sc.omens = &s2;
    expect(fieldOf(S_OMEN_ROWS, d2, 0, OF_AGO) == "2H" && fieldOf(S_OMEN_ROWS, d2, 1, OF_AGO) == "59S" && fieldOf(S_OMEN_ROWS, d2, 2, OF_AGO) == "59M" &&
               fieldOf(S_OMEN_ROWS, d2, 0, OF_CONF, &n) == "LOW" && n == 0, "omen_fields: 2H, 59S, 59M, LOW");
    fieldOf(S_OMEN_ROWS, d, 0, OF_TEST, &n); const bool t0 = n == 1;
    fieldOf(S_OMEN_ROWS, d, 1, OF_TEST, &n); const bool t1 = n == 0;
    fieldOf(S_OMEN_ROWS, d, 1, OF_LOCATED, &n); const bool l1 = n == 1;
    fieldOf(S_OMEN_ROWS, d, 2, OF_LOCATED, &n); const bool l2 = n == 0;
    expect(t0 && t1 && l1 && l2, "omen_fields: test and located flags");
    // the v1 composeStrip draws exactly these strings: FLOCK-CAM row of the v1 fixture
    const omnr::OmenScene v1 = v2omf::omens(v2omf::O_LIST3);
    Ctx e{}; e.sc.omens = &v1;
    char ab[12]; omnr::agoStr(ab, sizeof ab, omnfix::ROWS[2].agoS);
    expect(fieldOf(S_OMEN_ROWS, e, 0, OF_OMEN) == "FLOCK-CAM" && fieldOf(S_OMEN_ROWS, e, 2, OF_AGO) == ab && std::string(ab) == "2H", "omen_fields: the v1 fixture rows");
    expect(fieldOf(S_OMEN_ROWS, e, 3, OF_OMEN) == "" && fieldOf(S_OMEN_ROWS, e, -1, OF_OMEN) == "", "omen_fields: out of range reads nothing");
}

static void file_fields() {
    const flsr::FilesScene sc = v2omf::files(v2omf::F_LIST3);
    Ctx d{}; d.sc.files = &sc;
    int n = -1;
    expect(v2list::rows(S_FILE_ROWS, d) == 3, "file_fields: 3 rows");
    char label[ui::FILE_NAME_MAX + 8];
    flsr::fileTitle(sc.rows[1].name, label, sizeof label);
    expect(fieldOf(S_FILE_ROWS, d, 1, FF_TITLE) == label, "file_fields: title is v1's fileTitle: " + std::string(label));
    expect(fieldOf(S_FILE_ROWS, d, 0, FF_KIND) == "SESSION FOLDER" && fieldOf(S_FILE_ROWS, d, 1, FF_KIND) == "CAPTURES" && fieldOf(S_FILE_ROWS, d, 2, FF_KIND) == "LEGACY ROOT",
           "file_fields: kind by name substring");
    expect(fieldOf(S_FILE_ROWS, d, 0, FF_SIZE) == "1.2M" && fieldOf(S_FILE_ROWS, d, 1, FF_SIZE) == "820K", "file_fields: size is the scene's text");
    fieldOf(S_FILE_ROWS, d, 0, FF_ACTIVE, &n); const bool a0 = n == 1;
    fieldOf(S_FILE_ROWS, d, 1, FF_ACTIVE, &n); const bool a1 = n == 0;
    expect(a0 && a1 && fieldOf(S_FILE_ROWS, d, 0, FF_ACTIVE) == "IN USE" && fieldOf(S_FILE_ROWS, d, 1, FF_ACTIVE) == "", "file_fields: active flag, text IN USE");
    fieldOf(S_FILE_ROWS, d, 1, FF_SELECTED, &n); const bool s1 = n == 1;
    fieldOf(S_FILE_ROWS, d, 0, FF_SELECTED, &n); const bool s0 = n == 0;
    expect(s1 && s0, "file_fields: selected flag is the visible index of sel");
    // a long title clips to v1's 63-character buffer
    flsr::FileRowV lr[1] = {{v2omf::longName(), "1K", false}};
    flsr::FilesScene ls = sc; ls.rows = lr; ls.nRows = 1;
    Ctx l{}; l.sc.files = &ls;
    char full[ui::FILE_NAME_MAX + 8], clip[64];
    flsr::fileTitle(lr[0].name, full, sizeof full);
    snprintf(clip, sizeof clip, "%.*s", (480 - 16 - 12) / 6, full);
    expect(fieldOf(S_FILE_ROWS, l, 0, FF_TITLE) == clip, "file_fields: the title is clipped as v1 clips it");
    expect(fieldOf(S_FILE_ROWS, d, 3, FF_TITLE) == "" && fieldOf(S_FILE_ROWS, d, -1, FF_KIND) == "", "file_fields: out of range reads nothing");
}

static std::string keyText(Src s, const Ctx& d, int row) {
    char out[24] = "?";
    return v2list::keyText(s, d, row, out, sizeof out) ? std::string(out) : std::string("<none>");
}
static void omen_keys() {
    omnr::OmenScene sc = v2omf::omens(v2omf::O_LIST3);
    Ctx d{}; d.sc.omens = &sc;
    expect(!strcmp(v2list::key(S_OMEN_ROWS, d, 0), "3") && !strcmp(v2list::key(S_OMEN_ROWS, d, 2), "1") && keyText(S_OMEN_ROWS, d, 1) == "2", "omen_keys: key is the decimal alert id");
    expect(v2list::key(S_OMEN_ROWS, d, 3) == nullptr && keyText(S_OMEN_ROWS, d, 3) == "<none>", "omen_keys: out of range has no key");
    // a test alert pushed to the front: the others keep their keys, they only move down a row (through the real store)
    uiproj::Chrome ch; ui::State s; s.nOmens = 3; s.omenTotal = 3;
    for (int i = 0; i < 3; ++i) { s.omens[i].id = 30 - i; snprintf(s.omens[i].name, ui::SSID_MAX, "N%d", i); }
    static omnpres::OmenStore a, b;
    v2proj::omens(a, s, ch, 6);
    ui::State t = s; t.nOmens = 4; t.omenTotal = 4;
    for (int i = 3; i > 0; --i) t.omens[i] = s.omens[i - 1];
    t.omens[0] = ui::Omen{}; t.omens[0].id = 31; t.omens[0].test = true;
    v2proj::omens(b, t, ch, 6);
    Ctx da{}, db{}; da.sc.omens = &a.scene(); db.sc.omens = &b.scene();
    expect(keyText(S_OMEN_ROWS, da, 0) == "30" && keyText(S_OMEN_ROWS, db, 0) == "31" && keyText(S_OMEN_ROWS, db, 1) == "30" && keyText(S_OMEN_ROWS, db, 3) == "28",
           "omen_keys: stable when a test alert moves to the front");
}
static void file_keys() {
    flsr::FilesScene sc = v2omf::files(v2omf::F_NINE_AT_6);
    Ctx d{}; d.sc.files = &sc;
    expect(keyText(S_FILE_ROWS, d, 0) == "6" && keyText(S_FILE_ROWS, d, 2) == "8", "file_keys: key is the absolute index (offset 6)");
    expect(v2list::key(S_FILE_ROWS, d, 0) == nullptr && keyText(S_FILE_ROWS, d, 3) == "<none>" && keyText(S_FILE_ROWS, d, -1) == "<none>", "file_keys: key() has none; out of range has none");
    sc = v2omf::files(v2omf::F_LIST3);
    expect(keyText(S_FILE_ROWS, d, 0) == "0" && keyText(S_FILE_ROWS, d, 1) == "1", "file_keys: offset 0");
    sc = v2omf::files(v2omf::F_NO_CARD);
    expect(keyText(S_FILE_ROWS, d, 0) == "<none>", "file_keys: no card, no keys");
    flsr::FilesScene big = v2omf::files(v2omf::F_LIST3); big.firstIndex = 63;
    Ctx g{}; g.sc.files = &big;
    expect(keyText(S_FILE_ROWS, g, 1) == "64", "file_keys: index 64");
}

// What v1's detail draws for a page, against what the para lines draw: pixels.
static uint16_t g_a[480 * 320], g_b[480 * 320];
static bool paraMatchesV1(const omnr::OmenScene& sc, int page) {
    memset(g_a, 0, sizeof g_a); memset(g_b, 0, sizeof g_b);
    scanr::S a{g_a, 480, 0, 320}, b{g_b, 480, 0, 320};
    const int per = 8, cols = 38;
    omnr::detailLines(sc.detail, cols, page * per, per, &a, 8 + 4, 52 + 24, 2);
    omnr::OmenScene s = sc; s.detailPage = page;
    Ctx d{}; d.sc.omens = &s; d.paraLines = per;
    char line[96];
    for (int i = 0; i < per; ++i) {
        v2data::paraLine(S_OMEN_DETAIL, d, cols, i, line, sizeof line);
        scanr::txt(b, 8 + 4, 52 + 24 + i * 18, line, 2, pal::TEXT);
    }
    return !memcmp(g_a, g_b, sizeof g_a);
}
static void para_omens() {
    const omnr::OmenScene sc = v2omf::omens(v2omf::O_DETAIL_P1);
    Ctx d{}; d.sc.omens = &sc; d.paraLines = 8;
    char line[96];
    const int total = v2data::paraLine(S_OMEN_DETAIL, d, 38, 0, line, sizeof line);
    expect(total == omnr::detailLines(sc.detail, 38) && total > 8 && total <= 16, "para_omens: the count is v1's detailLines (two pages)");
    expect(std::string(line) == "FLOCK-CAM / HIGH", "para_omens: line 0 of page 1");
    expect(paraMatchesV1(sc, 0), "para_omens: page 1 draws what v1's detail draws");
    expect(paraMatchesV1(sc, 1), "para_omens: page 2 draws what v1's detail draws");
    const omnr::OmenScene one = v2omf::omens(v2omf::O_DETAIL_ONE);
    expect(paraMatchesV1(one, 0), "para_omens: the one-page detail draws what v1 draws");
    Ctx e{}; e.sc.omens = &one; e.paraLines = 8;
    const int n1 = v2data::paraLine(S_OMEN_DETAIL, e, 38, 99, line, sizeof line);
    expect(n1 == 4 && line[0] == 0, "para_omens: 4 lines; a line out of range writes empty");
    v2data::paraLine(S_OMEN_DETAIL, e, 38, -1, line, sizeof line);
    expect(line[0] == 0, "para_omens: line -1 writes empty");
    Ctx none{};
    expect(v2data::paraLine(S_OMEN_DETAIL, none, 38, 0, line, sizeof line) == 0 && line[0] == 0, "para_omens: no scene, no lines");
    omnr::OmenScene nodetail = v2omf::omens(v2omf::O_LIST3);
    none.sc.omens = &nodetail;
    expect(v2data::paraLine(S_OMEN_DETAIL, none, 38, 0, line, sizeof line) == 0 && line[0] == 0, "para_omens: no detail, no lines");
    expect(v2data::paraLine(S_GPS_FIX, d, 38, 0, line, sizeof line) == 0 && line[0] == 0, "para_omens: a non-para source has none");
    expect(uieng::omens(480, 320).prev.y - uieng::omens(480, 320).body.y - 24 == 8 * 18 + (uieng::omens(480, 320).prev.y - uieng::omens(480, 320).body.y - 24) % 18,
           "para_omens: v1's lines per page at 480x320 is 8");
}
static void para_files_name() {
    const flsr::FilesScene sc = v2omf::files(v2omf::F_CONFIRM64);
    Ctx d{}; d.sc.files = &sc;
    char l0[96], l1[96];
    const int n = v2data::paraLine(S_FILE_CNAME, d, 75, 0, l0, sizeof l0);
    v2data::paraLine(S_FILE_CNAME, d, 75, 1, l1, sizeof l1);
    expect(strlen(v2omf::longName()) == 64 && n == 1 && std::string(l0) == std::string(v2omf::longName()).substr(0, 63) && l1[0] == 0,
           "para_files_name: a 64-char name is one line at 75 columns, cut at v1's 64-byte buffer (63 chars)");
    const int m = v2data::paraLine(S_FILE_CNAME, d, 40, 0, l0, sizeof l0);
    v2data::paraLine(S_FILE_CNAME, d, 40, 1, l1, sizeof l1);
    expect(m == 2 && std::string(l0) == std::string(v2omf::longName()).substr(0, 40) && std::string(l1) == std::string(v2omf::longName()).substr(40),
           "para_files_name: at 40 columns, v1's split: first 40, then the rest");
    flsr::FilesScene longer = sc;
    const std::string many(150, 'q');
    longer.confirmName = many.c_str();
    Ctx e{}; e.sc.files = &longer;
    const int k = v2data::paraLine(S_FILE_CNAME, e, 75, 0, l0, sizeof l0);
    v2data::paraLine(S_FILE_CNAME, e, 75, 1, l1, sizeof l1);
    char l2[96] = "x";
    v2data::paraLine(S_FILE_CNAME, e, 75, 2, l2, sizeof l2);
    expect(k == 2 && strlen(l0) == 63 && strlen(l1) == 63 && l2[0] == 0, "para_files_name: two lines at most, each held to v1's 63 chars");
    v2data::paraLine(S_FILE_CNAME, d, 75, 5, l0, sizeof l0);
    Ctx none{};
    expect(l0[0] == 0 && v2data::paraLine(S_FILE_CNAME, none, 75, 0, l0, sizeof l0) == 0, "para_files_name: out of range and no scene read empty");
}

static void values() {
    v2theme::Tone t;
    const char* lv[4] = {"LEVEL LOW", "LEVEL MEDIUM", "LEVEL HIGH", "LEVEL OFF"};
    bool ok = true;
    omnr::OmenScene o = v2omf::omens(v2omf::O_LIST3);
    Ctx d{}; d.sc.omens = &o;
    for (int l = 0; l < 4; ++l) { o.level = (uint8_t)l; ok &= value(S_OMEN_LEVEL, d, &t) == lv[l] && t == (l == 3 ? v2theme::T_WARN : v2theme::T_NEUTRAL); }
    expect(ok, "values: omens.level at each level, warn only at OFF");
    o.level = 9;
    expect(value(S_OMEN_LEVEL, d, &t) == "LEVEL OFF" && t == v2theme::T_NEUTRAL, "values: omens.level out of range reads OFF as v1 but warns only at 3 (v1 inks amber at == 3)");
    o = v2omf::omens(v2omf::O_LIST3);
    expect(value(S_OMEN_DPAGE, d) == "", "values: omens.detail_page off the detail reads empty");
    expect(value(S_OMEN_DETAIL, d) == "", "values: a para source is not a value");
    // detail_page: 2 pages of 8
    omnr::OmenScene p1 = v2omf::omens(v2omf::O_DETAIL_P1), p2 = v2omf::omens(v2omf::O_DETAIL_P2), one = v2omf::omens(v2omf::O_DETAIL_ONE);
    Ctx a{}, b{}, c{}; a.sc.omens = &p1; b.sc.omens = &p2; c.sc.omens = &one; a.paraLines = b.paraLines = c.paraLines = 8;
    expect(value(S_OMEN_DPAGE, a) == "1 / 2" && value(S_OMEN_DPAGE, b) == "2 / 2" && value(S_OMEN_DPAGE, c) == "1 / 1", "values: omens.detail_page 1 / 2, 2 / 2, 1 / 1");
    p2.detailPage = 9; expect(value(S_OMEN_DPAGE, b) == "2 / 2", "values: the page clamps as v1's");
    p2.detailPage = -3; expect(value(S_OMEN_DPAGE, b) == "1 / 2", "values: a negative page clamps to the first");
    a.paraLines = 0; expect(value(S_OMEN_DPAGE, a) == "1 / 1", "values: no para block, one page");
    // files
    const struct { v2omf::FilesState st; const char* status; v2theme::Tone ts; const char* range; v2theme::Tone tr; const char* del; v2theme::Tone td; } k[] = {
        {v2omf::F_LIST3, "REFRESH", v2theme::T_NEUTRAL, "1-3 / 3", v2theme::T_NEUTRAL, "DELETE", v2theme::T_ALERT},
        {v2omf::F_NO_SEL, "REFRESH", v2theme::T_NEUTRAL, "1-3 / 3", v2theme::T_NEUTRAL, "DELETE", v2theme::T_OFF},
        {v2omf::F_ACTIVE_SEL, "REFRESH", v2theme::T_NEUTRAL, "1-3 / 3", v2theme::T_NEUTRAL, "IN USE", v2theme::T_OFF},
        {v2omf::F_NINE_AT_6, "REFRESH", v2theme::T_NEUTRAL, "7-9 / 9", v2theme::T_NEUTRAL, "DELETE", v2theme::T_OFF},
        {v2omf::F_DELETED, "DELETED", v2theme::T_GOOD, "1-3 / 3", v2theme::T_NEUTRAL, "DELETE", v2theme::T_OFF},
        {v2omf::F_FAILED, "FAILED", v2theme::T_ALERT, "1-3 / 3", v2theme::T_NEUTRAL, "DELETE", v2theme::T_OFF},
        {v2omf::F_PARTIAL, "REFRESH", v2theme::T_NEUTRAL, "PARTIAL", v2theme::T_WARN, "DELETE", v2theme::T_ALERT},
        {v2omf::F_NO_CARD, "REFRESH", v2theme::T_NEUTRAL, "0-0 / 0", v2theme::T_NEUTRAL, "DELETE", v2theme::T_OFF},
    };
    for (const auto& r : k) {
        const flsr::FilesScene f = v2omf::files(r.st);
        Ctx fd{}; fd.sc.files = &f;
        v2theme::Tone t1, t2, t3;
        const std::string s1 = value(S_FILE_STATUS, fd, &t1), s2 = value(S_FILE_RANGE, fd, &t2), s3 = value(S_FILE_DELETE, fd, &t3);
        expect(s1 == r.status && t1 == r.ts && s2 == r.range && t2 == r.tr && s3 == r.del && t3 == r.td, std::string("values: files status/range/delete for ") + v2omf::filesName(r.st) + " (" + s1 + ", " + s2 + ", " + s3 + ")");
    }
    const flsr::FilesScene cf = v2omf::files(v2omf::F_CONFIRM64);
    Ctx cd{}; cd.sc.files = &cf;
    expect(value(S_FILE_CSIZE, cd, &t) == "820K - CANNOT UNDO" && t == v2theme::T_NEUTRAL, "values: files.confirm_size");
    flsr::FilesScene big = cf; big.confirmSize = "1234567890123456789012345678901234567890";
    Ctx bd{}; bd.sc.files = &big;
    char v1[32]; snprintf(v1, sizeof v1, "%s - CANNOT UNDO", big.confirmSize);
    expect(value(S_FILE_CSIZE, bd) == v1, "values: files.confirm_size is cut where v1's 32-byte buffer cuts it");
    Ctx none{};
    bool z = true;
    for (Src s : {S_OMEN_LEVEL, S_OMEN_DPAGE, S_FILE_STATUS, S_FILE_RANGE, S_FILE_DELETE, S_FILE_CSIZE}) z &= value(s, none, &t) == "" && t == v2theme::T_NEUTRAL;
    expect(z, "values: no scene reads empty and neutral");
    Ctx wrong{}; wrong.sc.files = &cf;
    expect(value(S_OMEN_LEVEL, wrong) == "" && value(S_FILE_STATUS, d) == "", "values: a value reads only its own screen's scene");
}

static void list_words() {
    omnr::OmenScene e = v2omf::omens(v2omf::O_EMPTY);
    Ctx d{}; d.sc.omens = &e;
    expect(v2list::rows(S_OMEN_ROWS, d) == 0 && !strcmp(v2list::emptyText(S_OMEN_ROWS, d), "NO MATCHES RECORDED") && !strcmp(v2list::emptyText2(S_OMEN_ROWS, d), "THIS BOOT / FILTERED HISTORY"),
           "list_words: omens empty, both lines");
    e = v2omf::omens(v2omf::O_EMPTY_OFF);
    expect(!strcmp(v2list::emptyText(S_OMEN_ROWS, d), "ALERTS DISABLED") && !strcmp(v2list::emptyText2(S_OMEN_ROWS, d), "CHANGE LEVEL IN SETTINGS"), "list_words: omens empty at OFF");
    e = v2omf::omens(v2omf::O_TOTAL9);
    int off = 9, shown = 9, total = 9;
    d.omenOffset = v2omf::omensOffset(v2omf::O_TOTAL9);
    v2list::page(S_OMEN_ROWS, d, off, shown, total);
    expect(!strcmp(v2list::emptyText(S_OMEN_ROWS, d), "") && !strcmp(v2list::emptyText2(S_OMEN_ROWS, d), "") && off == 3 && shown == 3 && total == 9 && v2list::rows(S_OMEN_ROWS, d) == 3,
           "list_words: omens with rows: no words; offset 3, 3 of 9");
    expect(!strcmp(v2list::emptyText2(S_CODEX_ROWS, d), "") && !strcmp(v2list::emptyText2(S_ECHO_ROWS, d), ""), "list_words: sources without a second line return empty");
    flsr::FilesScene f = v2omf::files(v2omf::F_NO_CARD);
    Ctx fd{}; fd.sc.files = &f;
    expect(!strcmp(v2list::emptyText(S_FILE_ROWS, fd), "NO CARD") && !strcmp(v2list::emptyText2(S_FILE_ROWS, fd), "") && v2list::emptyTone(S_FILE_ROWS, fd) == v2theme::T_ALERT && v2list::rows(S_FILE_ROWS, fd) == 0,
           "list_words: files NO CARD, alert tone");
    f = v2omf::files(v2omf::F_NO_LOGS);
    expect(!strcmp(v2list::emptyText(S_FILE_ROWS, fd), "NO LOGS") && v2list::emptyTone(S_FILE_ROWS, fd) == v2theme::T_NEUTRAL, "list_words: files NO LOGS, neutral");
    f = v2omf::files(v2omf::F_NINE_AT_6);
    v2list::page(S_FILE_ROWS, fd, off, shown, total);
    expect(!strcmp(v2list::emptyText(S_FILE_ROWS, fd), "") && off == 6 && shown == 3 && total == 9, "list_words: files page offset 6, 3 shown of 9");
    Ctx none{};
    off = shown = total = 9;
    v2list::page(S_FILE_ROWS, none, off, shown, total);
    expect(off == 0 && shown == 0 && total == 0 && !strcmp(v2list::emptyText(S_FILE_ROWS, none), "") && !strcmp(v2list::emptyText(S_OMEN_ROWS, none), "") &&
               v2list::rows(S_OMEN_ROWS, none) == 0 && v2list::rows(S_FILE_ROWS, none) == 0 && v2list::emptyTone(S_FILE_ROWS, none) == v2theme::T_NEUTRAL,
           "list_words: no scene reads nothing");
}

static void modes() {
    omnr::OmenScene o = v2omf::omens(v2omf::O_LIST3);
    flsr::FilesScene f = v2omf::files(v2omf::F_LIST3);
    Ctx d{}; d.sc.omens = &o;
    Ctx g{}; g.sc.files = &f;
    expect(modeOn(M_OMENS_DETAIL, d) == false && modeOn(M_FILES_CONFIRM, g) == false, "modes: both off in the list");
    o = v2omf::omens(v2omf::O_DETAIL_P1); f = v2omf::files(v2omf::F_CONFIRM64);
    expect(modeOn(M_OMENS_DETAIL, d) && modeOn(M_FILES_CONFIRM, g), "modes: on with a detail / the confirm");
    expect(!modeOn(M_FILES_CONFIRM, d) && !modeOn(M_OMENS_DETAIL, g), "modes: a mode reads only its own scene");
    Ctx none{};
    expect(!modeOn(M_OMENS_DETAIL, none) && !modeOn(M_FILES_CONFIRM, none) && modeOn(M_NONE, none) && modeOn(M_NONE, d) && !modeOn(M_N, d), "modes: null scenes read off; M_NONE is always on; M_N never");
}

static void fmt_size_matches_v1() {
    char a[16], b[16];
    bool ok = true;
    std::string bad;
    auto check = [&](uint32_t v) {
        uiproj::fmtBytes(a, 12, v);
        v2proj::fmtSize(v, b, sizeof b);
        if (strcmp(a, b)) { ok = false; if (bad.empty()) bad = std::to_string(v) + ": v1 " + a + ", v2 " + b; }
    };
    for (uint32_t v : {0u, 1u, 999u, 1000u, 1023u, 1024u, 1025u, 1536u, 1048575u, 1048576u, 1048577u, 4294967295u}) check(v);
    // every exact tie of a tenth of a MiB (b = m * 262144) and its neighbours, round-half-even as printf does
    for (uint64_t m = 0; m * 262144u <= 0xFFFFFFFFull; ++m) for (int dv = -2; dv <= 2; ++dv) { const int64_t v = (int64_t)(m * 262144u) + dv; if (v >= 0 && v <= 0xFFFFFFFFll) check((uint32_t)v); }
    for (uint32_t v = 0; v < 3u * 1048576u; v += 97) check(v);          // dense through the first MiBs
    for (uint64_t v = 0; v <= 0xFFFFFFFFull; v += 4093) check((uint32_t)v);
    expect(ok, "fmt_size_matches_v1: " + (bad.empty() ? std::string("0, 999, 1000, 1 MiB - 1, 4 GiB - 1, every tie and a sweep of uint32") : bad));
    v2proj::fmtSize(1048575u, b, sizeof b); const std::string x = b;
    v2proj::fmtSize(4294967295u, b, sizeof b); const std::string y = b;
    v2proj::fmtSize(1310720u, b, sizeof b);
    expect(x == "1023K" && y == "4096.0M" && std::string(b) == "1.2M", "fmt_size_matches_v1: 1 MiB - 1 is 1023K, 4 GiB - 1 is 4096.0M, 1.25M ties to even");
    char small[4] = "xxx";
    v2proj::fmtSize(4294967295u, small, sizeof small);
    expect(!strcmp(small, "409") && v2proj::fmtSize(5u, small, 0) == 0, "fmt_size_matches_v1: output is cut to the capacity and always terminated; capacity 0 writes nothing");
}

static bool sameOmens(const omnr::OmenScene& a, const omnr::OmenScene& b) {
    bool ok = a.nRows == b.nRows && a.total == b.total && a.level == b.level && a.theme == b.theme && a.now == b.now && a.nodes == b.nodes && a.battPct == b.battPct &&
              a.rec == b.rec && a.sd == b.sd && a.bridgeOn == b.bridgeOn && a.detail == b.detail && a.detailPage == b.detailPage;
    for (int i = 0; ok && i < a.nRows; ++i)
        ok = !strcmp(a.rows[i].omen, b.rows[i].omen) && !strcmp(a.rows[i].source, b.rows[i].source) && a.rows[i].conf == b.rows[i].conf && a.rows[i].agoS == b.rows[i].agoS &&
             a.rows[i].located == b.rows[i].located && a.rows[i].test == b.rows[i].test && !strcmp(a.rows[i].key, b.rows[i].key);
    return ok;
}
static bool sameFiles(const flsr::FilesScene& a, const flsr::FilesScene& b) {
    bool ok = a.nRows == b.nRows && a.total == b.total && a.firstIndex == b.firstIndex && a.sel == b.sel && a.deletable == b.deletable && a.card == b.card &&
              a.statusInk == b.statusInk && a.confirm == b.confirm && !strcmp(a.status, b.status) && !strcmp(a.confirmName, b.confirmName) && !strcmp(a.confirmSize, b.confirmSize) &&
              a.theme == b.theme && a.now == b.now;
    for (int i = 0; ok && i < a.nRows; ++i) ok = !strcmp(a.rows[i].name, b.rows[i].name) && !strcmp(a.rows[i].size, b.rows[i].size) && a.rows[i].active == b.rows[i].active;
    return ok;
}
static void projection_rows() {
    uiproj::Chrome ch; ch.now = 7000; ch.batt = 64; ch.hasCell = true;
    ui::State s; s.set.theme = pal::TH_BAPH0MAU5; s.set.alertMin = 2;
    s.omenTotal = 20;
    for (int i = 0; i < 6; ++i) {
        s.omens[i].threat = (uint8_t)(i % 3 + 1); s.omens[i].conf = (uint8_t)(i % 3); s.omens[i].agoS = 40u + 400u * i; s.omens[i].id = 100 + i;
        s.omens[i].located = i & 1; s.omens[i].test = i == 0; snprintf(s.omens[i].name, ui::SSID_MAX, "SRC-%d", i);
    }
    static omnpres::OmenStore a, b;
    s.nOmens = 3;
    uiproj::omens(a, s, ch);
    v2proj::omens(b, s, ch, uieng::omens(480, 320).nRows);
    expect(uieng::omens(480, 320).nRows == 3 && sameOmens(a.scene(), b.scene()) && b.scene().nRows == 3, "projection_rows: omens with v1's row count (3) equals uiproj::omens");
    s.nOmens = 6;
    v2proj::omens(b, s, ch, 6);
    expect(b.scene().nRows == 6 && !strcmp(b.scene().rows[5].key, "105") && b.scene().total == 20, "projection_rows: omens with 6 rows projects 6");
    v2proj::omens(b, s, ch, 4);
    expect(b.scene().nRows == 4, "projection_rows: omens with 4 rows projects 4");
    ui::State f; f.set.theme = pal::TH_BAPH0MAU5;
    f.fileCard = true; f.fileTotal = 9; f.fileScroll = 6; f.fileSel = 7; f.fileActive = 8; f.nFileRows = 3; f.fileSelSize = 1310720; snprintf(f.fileSelName, sizeof f.fileSelName, "umbravox/x.csv");
    const uint32_t sizes[5] = {1310720, 820 * 1024, 999, 1048575, 4294967295u};
    for (int i = 0; i < 5; ++i) { snprintf(f.fileRows[i].name, ui::FILE_NAME_MAX, i == 1 ? "umbravox/captures/c%d.pcap" : "umbravox/sessions/s%d.csv", i); f.fileRows[i].size = sizes[i]; f.fileRows[i].active = i == 2; }
    static flspres::FilesStore c, e;
    uiproj::files(c, f, ch);
    v2proj::files(e, f, ch, uieng::files(480, 320).nRows);
    expect(sameFiles(c.scene(), e.scene()) && e.scene().nRows == 3, "projection_rows: files with 3 rows equals uiproj::files byte for byte");
    f.fileConfirm = true;
    uiproj::files(c, f, ch);
    v2proj::files(e, f, ch, 3);
    expect(sameFiles(c.scene(), e.scene()) && e.scene().confirm && !strcmp(e.scene().confirmSize, "1.2M"), "projection_rows: files confirm, size text equal");
    f.nFileRows = 5;
    v2proj::files(e, f, ch, 4);
    expect(e.scene().nRows == 4, "projection_rows: files with 4 rows projects 4");
    v2proj::files(e, f, ch, 2);
    expect(e.scene().nRows == 2, "projection_rows: files with 2 rows projects 2");
    f.fileResult = 1; f.fileSel = 3; f.filePartial = true;
    v2proj::files(e, f, ch, 4);
    uiproj::files(c, f, ch);
    expect(!strcmp(e.scene().status, "LIST INCOMPLETE") && !strcmp(c.scene().status, "LIST INCOMPLETE"), "projection_rows: the bar status is v1's");
    f.filePartial = false; f.fileSel = 3; f.fileActive = 3;
    v2proj::files(e, f, ch, 4); uiproj::files(c, f, ch);
    expect(sameFiles(c.scene(), e.scene()), "projection_rows: files bar with the active row selected equals v1");
}

// lists.cpp's static_assert on the files.rows title length rests on the labels' length: check every label, and that the
// longest title (a 39-character identity) stays within FILE_TITLE_MAX.
static void file_title_bound() {
    bool labels = true;
    for (int k = capturepaths::None; k <= capturepaths::Pcap; ++k) labels &= strlen(capturepaths::label((capturepaths::Kind)k)) <= (size_t)v2list::FILE_LABEL_MAX;
    char title[ui::FILE_NAME_MAX + 8];
    flsr::fileTitle("umbravox/sessions/WD-20260127-144500-clients-probes-part-1/x.csv", title, sizeof title);
    expect(labels && (int)strlen(title) <= v2list::FILE_TITLE_MAX, "file_title_bound: every label <= FILE_LABEL_MAX; a long path's title (" + std::to_string(strlen(title)) + ") <= FILE_TITLE_MAX");
}

// ---- stage 5: Mesh and Domain -----------------------------------------------------------------------------------------
// A para source's line `line` (cap 96, as the para block's buffer) and the count.
static std::string paraOf(Src s, const Ctx& d, int line, int* count = nullptr) {
    char out[96];
    const int n = paraLine(s, d, 38, line, out, sizeof out);
    if (count) *count = n;
    return out;
}
static bool modesAre(const Ctx& d, std::initializer_list<Mode> on) {
    for (int m = M_MESH_HANDHELD; m <= M_MESH_PAIRING; ++m) {
        bool want = false;
        for (Mode o : on) want |= o == (Mode)m;
        if (modeOn((Mode)m, d) != want) return false;
    }
    return true;
}

static void mesh_sources_per_page() {
    using namespace v2md;
    bool ok = true;
    for (int st = 0; st < MS_N; ++st) {
        const mshr::MeshScene sc = mesh((MeshState)st);
        mshr::PageText pt;
        mshr::pageText(sc, pt);
        Ctx fromScene{}; fromScene.sc.mesh = &sc;           // no PageText handed in: the sources compute it
        Ctx fromPage{}; fromPage.sc.mesh = &sc; fromPage.mpage = &pt;
        for (const Ctx* d : {&fromScene, &fromPage}) {
            const bool hand = pt.kind == 0;
            ok &= value(S_MESH_TITLE, *d) == pt.title && value(S_MESH_HINT, *d) == pt.hint && value(S_MESH_ENROLL, *d) == (pt.kind == 3 ? pt.enroll : "");
            ok &= value(S_MESH_LINE0, *d) == (hand ? pt.line[0] : "");
            int n = -1;
            paraOf(S_MESH_LINES, *d, 0, &n);
            ok &= n == (pt.kind == 3 ? 0 : 4);
            for (int i = 0; i < 4; ++i) ok &= paraOf(S_MESH_LINES, *d, i) == (pt.kind == 3 ? "" : pt.line[i + 1]);
            ok &= paraOf(S_MESH_LINES, *d, 4) == "";
            paraOf(S_MESH_HELP, *d, 0, &n);
            ok &= n == (pt.kind == 3 ? 1 : 0) && paraOf(S_MESH_HELP, *d, 0) == (pt.kind == 3 ? pt.help : "") && paraOf(S_MESH_HELP, *d, 1) == "";
        }
        if (!ok) printf("  state %s\n", meshName((MeshState)st));
        // the modes: one page kind, one of scanning / connection and one of ok / stale on a node page, pairing as the window
        const bool stale = st == MS_SCAN_STALE || st == MS_SCAN_UNKNOWN || st == MS_CONN_STALE || st == MS_CONN_UNKNOWN || st == MS_SCAN_LONGEST || st == MS_CONN_LONGEST ||
                           st == MS_CONN_STALE_PAIRING;
        const bool pairing = st == MS_NET_OPEN || st == MS_NET_OPEN_255 || st == MS_NET_PAIRING_ID0 || st >= MS_HANDHELD_PAIRING;
        const bool scan = st == MS_SCAN_FRESH || st == MS_SCAN_STALE || st == MS_SCAN_UNKNOWN || st == MS_SCAN_LONGEST || st == MS_NODE16_SCAN || st == MS_SCAN_PAIRING;
        const bool node = (st >= MS_SCAN_FRESH && st <= MS_NODE16_CONN) || st == MS_SCAN_PAIRING || st == MS_CONN_STALE_PAIRING;
        const bool net = st >= MS_NET_CLOSED && st <= MS_NET_PAIRING_ID0;
        Mode want[4]; int nw = 0;
        want[nw++] = node ? M_MESH_NODE : net ? M_MESH_NETWORK : M_MESH_HANDHELD;
        if (node) { want[nw++] = scan ? M_MESH_SCANNING : M_MESH_CONNECTION; want[nw++] = stale ? M_MESH_NODE_STALE : M_MESH_NODE_OK; }
        if (pairing) want[nw++] = M_MESH_PAIRING;
        bool modesOk = true;
        for (const Ctx* d : {&fromScene, &fromPage})
            for (int m = M_MESH_HANDHELD; m <= M_MESH_PAIRING; ++m) {
                bool w = false;
                for (int i = 0; i < nw; ++i) w |= want[i] == (Mode)m;
                modesOk &= modeOn((Mode)m, *d) == w;
            }
        if (!modesOk) printf("  modes wrong for %s\n", meshName((MeshState)st));
        ok &= modesOk;
    }
    expect(ok, "mesh_sources_per_page: every fixture page: sources equal pageText, exactly the right modes on");

    // literal spot checks, not derived from pageText
    {
        const mshr::MeshScene h = mesh(MS_HANDHELD);
        Ctx d{}; d.sc.mesh = &h;
        expect(value(S_MESH_TITLE, d) == "THIS HANDHELD" && value(S_MESH_HINT, d) == "DEVICE 1/3 - LOCAL STATUS" && value(S_MESH_LINE0, d) == "LOCAL ACTIVE 220MS" &&
                   paraOf(S_MESH_LINES, d, 0) == "SCANS 120 DONE 118" && paraOf(S_MESH_LINES, d, 1) == "SCANFAIL 1 OMIT 2" &&
                   paraOf(S_MESH_LINES, d, 2) == "BRIDGE WDGO LINK Q3" && paraOf(S_MESH_LINES, d, 3) == "RXDROP 4 TXRETRY 5" && value(S_MESH_ENROLL, d) == "",
               "mesh_sources_per_page: handheld literals (line 0 apart from lines 1-4)");
        expect(modesAre(d, {M_MESH_HANDHELD}), "mesh_sources_per_page: handheld: only mesh.handheld");
        const mshr::MeshScene n = mesh(MS_SCAN_FRESH);
        Ctx e{}; e.sc.mesh = &n;
        expect(value(S_MESH_TITLE, e) == "NODE 10:AA:01" && value(S_MESH_HINT, e) == "DEVICE 2/3 - SCANNING" && value(S_MESH_LINE0, e) == "" &&
                   paraOf(S_MESH_LINES, e, 0) == "ASSIGNED 1 6 11" && paraOf(S_MESH_LINES, e, 1) == "APPLIED ACTIVE 220MS CAMP" &&
                   paraOf(S_MESH_LINES, e, 2) == "TARGET ACTIVE 220MS TRACK" && paraOf(S_MESH_LINES, e, 3) == "MATCH / TRACK / STATUS 3S",
               "mesh_sources_per_page: node scanning literals; line 0 is empty (v1 never draws it)");
        expect(modesAre(e, {M_MESH_NODE, M_MESH_SCANNING, M_MESH_NODE_OK}), "mesh_sources_per_page: node scanning fresh: node, scanning, node_ok");
        const mshr::MeshScene c = mesh(MS_CONN_FRESH);
        Ctx f{}; f.sc.mesh = &c;
        expect(value(S_MESH_HINT, f) == "DEVICE 2/3 - CONNECTION" && paraOf(S_MESH_LINES, f, 0) == "REPORT 2S / HEARD 3S" &&
                   paraOf(S_MESH_LINES, f, 1) == "Q 3/16 PEAK 9 DROP 4" && paraOf(S_MESH_LINES, f, 2) == "DELIVERY FAIL 2 API REJECT 1" &&
                   paraOf(S_MESH_LINES, f, 3) == "SCANFAIL 5 LOSS 0% ",
               "mesh_sources_per_page: node connection literals");
        const mshr::MeshScene w = mesh(MS_NET_OPEN);
        Ctx g{}; g.sc.mesh = &w;
        expect(value(S_MESH_TITLE, g) == "NETWORK" && value(S_MESH_HINT, g) == "NET 2" && value(S_MESH_ENROLL, g) == "PAIR 120S" &&
                   paraOf(S_MESH_HELP, g, 0) == "ENROLL ADOPTS NODES / RESET OPENS THE NETWORK" && modesAre(g, {M_MESH_NETWORK, M_MESH_PAIRING}),
               "mesh_sources_per_page: network open literals and modes");
        const mshr::MeshScene w2 = mesh(MS_NET_CLOSED);
        Ctx g2{}; g2.sc.mesh = &w2;
        expect(value(S_MESH_ENROLL, g2) == "ENROLL NODES" && modesAre(g2, {M_MESH_NETWORK}), "mesh_sources_per_page: network closed: ENROLL NODES, no pairing");
    }
    // a mesh source reads only the Mesh scene; a stale PageText is not used without a scene
    const codr::CodexScene cx = codfix::demo(pal::TH_UMBRAVOX);
    Ctx other{}; other.sc.codex = &cx;
    bool none = true;
    for (Src s : {S_MESH_TITLE, S_MESH_HINT, S_MESH_LINE0, S_MESH_ENROLL}) none &= value(s, other) == "";
    none &= paraOf(S_MESH_LINES, other, 0) == "" && paraOf(S_MESH_HELP, other, 0) == "";
    int n = -1; paraOf(S_MESH_LINES, other, 0, &n); none &= n == 0;
    for (int m = M_MESH_HANDHELD; m <= M_MESH_PAIRING; ++m) none &= !modeOn((Mode)m, other);
    Ctx nothing{};
    for (int m = M_MESH_HANDHELD; m <= M_MESH_PAIRING; ++m) none &= !modeOn((Mode)m, nothing);
    expect(none, "mesh_sources_per_page: no Mesh scene: every mesh source reads empty, every mesh mode is off");
}

static void mesh_longest_strings() {
    using namespace v2md;
    // The node lines: measured over every fixture page, then the two longest pinned as literals.
    size_t longestLine = 0; std::string which;
    bool whole = true;
    for (int st = 0; st < MS_N; ++st) {
        const mshr::MeshScene sc = mesh((MeshState)st);
        mshr::PageText pt; mshr::pageText(sc, pt);
        Ctx d{}; d.sc.mesh = &sc;
        for (int i = 0; i < 4 && pt.kind != 3; ++i) {
            const std::string got = paraOf(S_MESH_LINES, d, i);
            whole &= got == pt.line[i + 1];
            if (got.size() > longestLine) { longestLine = got.size(); which = got; }
        }
    }
    printf("  measured: longest node line %zu chars: \"%s\"\n", longestLine, which.c_str());
    const mshr::MeshScene conn = mesh(MS_CONN_LONGEST), scan = mesh(MS_SCAN_LONGEST);
    Ctx c{}; c.sc.mesh = &conn;
    Ctx a{}; a.sc.mesh = &scan;
    const std::string delivery = "DELIVERY FAIL 4294967295 API REJECT 4294967295";
    expect(paraOf(S_MESH_LINES, c, 2) == delivery && delivery.size() == 46, "mesh_longest_strings: the delivery line, 46 chars, whole");
    expect(paraOf(S_MESH_LINES, c, 0) == "REPORT 4294967295S / HEARD 4294967295S" && paraOf(S_MESH_LINES, c, 1) == "Q 65535/65535 PEAK 65535 DROP 4294967295" &&
               paraOf(S_MESH_LINES, c, 3) == "SCANFAIL 4294967295 LOSS 255% STALE",
           "mesh_longest_strings: the other connection lines at their extremes, whole");
    const std::string assigned = "ASSIGNED 149 150 151 152 153 154 155 156 157 158";
    expect(paraOf(S_MESH_LINES, a, 0) == assigned && assigned.size() == 48 && longestLine == 48,
           "mesh_longest_strings: ten 3-digit channels, 48 chars, whole; it is the longest node line");
    expect(whole, "mesh_longest_strings: every page's lines equal pageText's, never cut");
    // the help line (45 chars) is a para line, not a value
    const mshr::MeshScene net = mesh(MS_NET_CLOSED);
    Ctx n{}; n.sc.mesh = &net;
    const std::string help = "ENROLL ADOPTS NODES / RESET OPENS THE NETWORK";
    expect(help.size() == 45 && paraOf(S_MESH_HELP, n, 0) == help, "mesh_longest_strings: the 45-char help line is whole");
    // PAIR 120S and the largest pairing window, a value read into the 32-byte value buffer
    const mshr::MeshScene p120 = mesh(MS_NET_OPEN), p255 = mesh(MS_NET_OPEN_255);
    Ctx p{}; p.sc.mesh = &p120;
    Ctx q{}; q.sc.mesh = &p255;
    expect(value(S_MESH_ENROLL, p) == "PAIR 120S" && value(S_MESH_ENROLL, q) == "PAIR 255S" && value(S_MESH_HINT, q) == "NET 255", "mesh_longest_strings: PAIR 120S, PAIR 255S, NET 255");
    // the hints: the handheld's with a 4-digit node count, and the longest any real device can make
    mshr::MeshScene h4 = mesh(MS_COORD_NODES);
    h4.meshCoords = 2; h4.coordNodes = 1234;
    Ctx h{}; h.sc.mesh = &h4;
    expect(value(S_MESH_HINT, h) == "2 COORD - 1234 NODES VIA COORD", "mesh_longest_strings: a 4-digit node count in the hint, whole");
    // The device keeps at most 2 coordinators (device/main.cpp coords_[2]) whose carried counts are <= 65535 between them and
    // at most MAX_NODE_ROWS (16) nodes: measure every hint that can be made, at v1's own length (no cut).
    size_t longestHint = 0; std::string hintWhich;
    for (int coords = 0; coords <= 2; ++coords)
        for (int cn = 0; cn <= 65535; ++cn) {
            mshr::MeshScene s = mesh(MS_COORD_NODES);
            s.meshCoords = coords; s.coordNodes = cn;
            char full[64];
            mshr::handheldHint(s, full, sizeof full);
            if (strlen(full) > longestHint) { longestHint = strlen(full); hintWhich = full; }
            if (cn % 4099 == 0 || cn == 65535) {   // a sample through the value source
                Ctx x{}; x.sc.mesh = &s;
                if (value(S_MESH_HINT, x) != full) { expect(false, "mesh_longest_strings: coordinator hint differs from v1 at " + std::to_string(cn)); }
            }
        }
    for (int n = 0; n <= ui::MAX_NODE_ROWS; ++n) {
        mshr::MeshScene s = mesh(MS_HANDHELD); s.nRows = n;
        char full[64]; mshr::handheldHint(s, full, sizeof full);
        if (strlen(full) > longestHint) { longestHint = strlen(full); hintWhich = full; }
    }
    for (int page = 1; page <= 2 * ui::MAX_NODE_ROWS; ++page) {
        mshr::MeshScene s = mesh(MS_SCAN_FRESH); s.nRows = ui::MAX_NODE_ROWS; s.page = page;
        mshr::PageText pt; mshr::pageText(s, pt);
        if (strlen(pt.hint) > longestHint) { longestHint = strlen(pt.hint); hintWhich = pt.hint; }
    }
    printf("  measured: longest real hint %zu chars: \"%s\"\n", longestHint, hintWhich.c_str());
    expect(longestHint == 31,
           "mesh_longest_strings: no real hint passes 31 chars, so %.31s never cuts one");
    mshr::MeshScene hmax = mesh(MS_COORD_NODES);
    hmax.meshCoords = 2; hmax.coordNodes = 65535;
    Ctx hm{}; hm.sc.mesh = &hmax;
    char full[64]; mshr::handheldHint(hmax, full, sizeof full);
    expect(value(S_MESH_HINT, hm) == full && strlen(full) == 31, "mesh_longest_strings: the longest coordinator hint (31 chars) equals what v1 paints");
}

static void domain_rows_spec() {
    const v2list::Spec* p = v2list::spec(S_DOMAIN_ROWS);
    const int bands = uieng::domainRowBands(uieng::domain(480, 320)) - 1;   // v1's row bands at 56 px
    expect(p && p->engine == v2theme::C_DOMAIN && p->keyed && !p->indexKey && p->rowAction == v2nav::ACT_OPEN_ROW && p->nFields == DOF_N && DOF_N == 7,
           "domain_rows_spec: domain screen, keyed, opens a row, 7 fields");
    expect(p && p->window == bands && bands == 3 && listWindow(S_DOMAIN_ROWS) == 3 && listSrc(S_DOMAIN_ROWS) && listKeyed(S_DOMAIN_ROWS),
           "domain_rows_spec: the window is v1's 3 row bands at 56 px");
    const char* names[7] = {"label", "band", "rssi", "chan", "mac", "key", "stats"};
    bool ok = p != nullptr;
    for (uint8_t f = 0; ok && f < 7; ++f) { uint8_t back = 0xFF; ok &= !strcmp(fieldName(S_DOMAIN_ROWS, f), names[f]) && fieldFrom(S_DOMAIN_ROWS, names[f], back) && back == f; }
    uint8_t none = 0;
    ok &= !fieldFrom(S_DOMAIN_ROWS, "threat", none);
    expect(ok, "domain_rows_spec: fields label, band, rssi, chan, mac, key, stats in that order; no threat field");
    expect(p && p->rowColour && !strcmp(p->rowColour, "band") && fieldIsFlag(S_DOMAIN_ROWS, DOF_BAND) && !fieldIsFlag(S_DOMAIN_ROWS, DOF_LABEL),
           "domain_rows_spec: rows are coloured by band; band is read as a number");
    expect(engineOf(S_DOMAIN_ROWS) == v2theme::C_DOMAIN && engineOf(S_DOMAIN_RANGE) == v2theme::C_DOMAIN && !paraSrc(S_DOMAIN_ROWS), "domain_rows_spec: the sources belong to the Domain screen");
}

static void domain_fields() {
    using namespace v2md;
    const domr::DomainScene sc = domain(DS_ROWS3);
    Ctx d{}; d.sc.domain = &sc;
    int n = -1;
    expect(v2list::rows(S_DOMAIN_ROWS, d) == 3, "domain_fields: 3 rows");
    expect(fieldOf(S_DOMAIN_ROWS, d, 0, DOF_LABEL) == "FLOCK-CAM" && fieldOf(S_DOMAIN_ROWS, d, 2, DOF_LABEL) == "TILE-TAG", "domain_fields: label");
    expect(fieldOf(S_DOMAIN_ROWS, d, 0, DOF_BAND, &n) == "2.4G" && n == 0 && fieldOf(S_DOMAIN_ROWS, d, 1, DOF_BAND, &n) == "5G" && n == 1 &&
               fieldOf(S_DOMAIN_ROWS, d, 2, DOF_BAND, &n) == "2.4G" && n == 2,
           "domain_fields: band words are v1's (BLE reads 2.4G), the number is the band");
    expect(fieldOf(S_DOMAIN_ROWS, d, 0, DOF_RSSI, &n) == "-52 dBm" && fieldOf(S_DOMAIN_ROWS, d, 1, DOF_CHAN) == "CH44" && fieldOf(S_DOMAIN_ROWS, d, 2, DOF_CHAN) == "CH0",
           "domain_fields: rssi and chan as v1's stats string writes them");
    expect(fieldOf(S_DOMAIN_ROWS, d, 1, DOF_MAC) == "11:22:33:44:55:66" && fieldOf(S_DOMAIN_ROWS, d, 1, DOF_KEY) == "w:112233445566", "domain_fields: mac and key");
    expect(fieldOf(S_DOMAIN_ROWS, d, 3, DOF_LABEL) == "" && fieldOf(S_DOMAIN_ROWS, d, -1, DOF_LABEL) == "" && fieldOf(S_DOMAIN_ROWS, d, 0, DOF_N) == "", "domain_fields: out of range reads empty");
    const char* k = v2list::key(S_DOMAIN_ROWS, d, 1);
    char kt[24];
    expect(k && !strcmp(k, "w:112233445566") && v2list::keyText(S_DOMAIN_ROWS, d, 2, kt, sizeof kt) && !strcmp(kt, "b:665544332211") &&
               v2list::key(S_DOMAIN_ROWS, d, 3) == nullptr && !v2list::keyText(S_DOMAIN_ROWS, d, 3, kt, sizeof kt),
           "domain_fields: the row's key is the contact key");
    int off = 9, shown = 9, total = 9;
    v2list::page(S_DOMAIN_ROWS, d, off, shown, total);
    expect(off == 0 && shown == 3 && total == 9, "domain_fields: page 0, 3 shown, total 9");
    expect(!strcmp(v2list::emptyText(S_DOMAIN_ROWS, d), "") && v2list::emptyTone(S_DOMAIN_ROWS, d) == v2theme::T_NEUTRAL, "domain_fields: no list empty words (the theme draws v1's three lines itself)");
    expect(value(S_DOMAIN_RANGE, d) == "250M", "domain_fields: domain.range 250M");
    const domr::DomainScene e = domain(DS_EMPTY);
    Ctx de{}; de.sc.domain = &e;
    expect(v2list::rows(S_DOMAIN_ROWS, de) == 0 && fieldOf(S_DOMAIN_ROWS, de, 0, DOF_LABEL) == "", "domain_fields: an empty scene has no rows");
    const domr::DomainScene hid = domain(DS_HIDDEN);
    Ctx dh{}; dh.sc.domain = &hid;
    expect(fieldOf(S_DOMAIN_ROWS, dh, 0, DOF_LABEL) == "<HIDDEN>", "domain_fields: the projection's <HIDDEN> label passes through");
    domr::DomRow nul = {"w:aabbccddeeff", nullptr, 0};
    domr::DomainScene ns = sc; ns.rows = &nul; ns.nRows = 1;
    Ctx dn{}; dn.sc.domain = &ns;
    expect(fieldOf(S_DOMAIN_ROWS, dn, 0, DOF_LABEL) == "<HIDDEN>" && fieldOf(S_DOMAIN_ROWS, dn, 0, DOF_MAC) == "", "domain_fields: a null label reads <HIDDEN> (v1), a null mac reads empty");
    Ctx none{}; none.sc.codex = nullptr;
    const codr::CodexScene cx = codfix::demo(pal::TH_UMBRAVOX);
    Ctx wrong{}; wrong.sc.codex = &cx;
    int o2 = 9, s2 = 9, t2 = 9; v2list::page(S_DOMAIN_ROWS, wrong, o2, s2, t2);
    expect(v2list::rows(S_DOMAIN_ROWS, none) == 0 && v2list::rows(S_DOMAIN_ROWS, wrong) == 0 && value(S_DOMAIN_RANGE, none) == "" && value(S_DOMAIN_RANGE, wrong) == "" &&
               o2 == 0 && s2 == 0 && t2 == 0 && v2list::key(S_DOMAIN_ROWS, wrong, 0) == nullptr,
           "domain_fields: no Domain scene reads nothing");
}

// v1 paints the stats line at (16, rowY + 46) in the band colour (ui/domain_render.h composeStrip). Overdrawing the field's text
// at that spot on v1's own frame must change nothing: the glyphs land on the glyphs v1 already drew.
static void domain_stats() {
    using namespace v2md;
    const domr::DomainScene sc = domain(DS_ROWS3);
    Ctx d{}; d.sc.domain = &sc;
    expect(fieldOf(S_DOMAIN_ROWS, d, 0, DOF_STATS) == "2.4G CH6  -52 dBm" && fieldOf(S_DOMAIN_ROWS, d, 1, DOF_STATS) == "5G CH44  -67 dBm" &&
               fieldOf(S_DOMAIN_ROWS, d, 2, DOF_STATS) == "2.4G CH0  -80 dBm",
           "domain_stats: stats is v1's line (2.4G, 5G, BLE reads 2.4G; two spaces before the RSSI)");
    char want[40];
    bool same = true;
    for (int i = 0; i < 3; ++i) { domr::rowStats(sc.rows[i], want, sizeof want); same &= fieldOf(S_DOMAIN_ROWS, d, i, DOF_STATS) == want; }
    expect(same, "domain_stats: equals domr::rowStats, the call composeStrip makes");
    // the longest line: 5G, the widest channel and RSSI the types allow
    domr::DomRow big = {"w:aabbccddeeff", "X", 1, -2147483647 - 1, 2147483647, "AA:BB:CC:DD:EE:FF"};
    domr::DomainScene bs = sc; bs.rows = &big; bs.nRows = 1;
    Ctx db{}; db.sc.domain = &bs;
    domr::rowStats(big, want, sizeof want);
    const std::string got = fieldOf(S_DOMAIN_ROWS, db, 0, DOF_STATS);
    printf("  measured: longest stats %zu chars: \"%s\"\n", got.size(), got.c_str());
    expect(got == want && got.size() < sizeof want - 1, "domain_stats: the longest line the types allow is whole");
    // pixels: v1's frame with the field's text drawn over it again is unchanged, for 0, 1 and a full list
    bool px = true;
    for (DomainState st : {DS_DEMO2, DS_HIDDEN, DS_ROWS3, DS_LONG_NAMES}) {
        const domr::DomainScene v = domain(st);
        std::vector<uint16_t> a((size_t)480 * 320, 0), b;
        scanr::S s(a.data(), 480, 0, 320);
        domr::composeStrip(s, 480, 320, v);
        b = a;
        scanr::S s2(b.data(), 480, 0, 320);
        Ctx dv{}; dv.sc.domain = &v;
        const uieng::DomainLayout L = uieng::domain(480, 320);
        for (int i = 0; i < v.nRows && i < uieng::domainRowBands(L) - 1; ++i) {
            const uieng::Rect rr = uieng::domainRow(L, i);
            scanr::txt(s2, L.contacts.x + 8, rr.y + rr.h - 10, fieldOf(S_DOMAIN_ROWS, dv, i, DOF_STATS).c_str(), 1, domr::bandColor(v.rows[i].band));
        }
        px &= a == b;
    }
    expect(px, "domain_stats: the field's text over v1's frame changes no pixel (0 rows is vacuous: 1, 2, 3 rows and long names)");
}

static bool sameDomain(const domr::DomainScene& a, const domr::DomainScene& b) {
    bool ok = a.nDots == b.nDots && a.nTrack == b.nTrack && a.nRows == b.nRows && a.plotShown == b.plotShown && a.plotTotal == b.plotTotal &&
              a.plotBeyond == b.plotBeyond && a.rangeM == b.rangeM && a.pageLo == b.pageLo && a.pageHi == b.pageHi && a.listTotal == b.listTotal &&
              a.theme == b.theme && a.now == b.now && a.nodes == b.nodes && a.battPct == b.battPct && a.rec == b.rec && a.sd == b.sd &&
              a.gps.valid == b.gps.valid && a.gps.ageMs == b.gps.ageMs;
    for (int i = 0; ok && i < a.nDots; ++i) ok = a.dots[i].dx == b.dots[i].dx && a.dots[i].dy == b.dots[i].dy && a.dots[i].band == b.dots[i].band && a.dots[i].threat == b.dots[i].threat;
    for (int i = 0; ok && i < a.nTrack; ++i) ok = a.track[i].dx == b.track[i].dx && a.track[i].dy == b.track[i].dy;
    for (int i = 0; ok && i < a.nRows; ++i)
        ok = !strcmp(a.rows[i].key, b.rows[i].key) && !strcmp(a.rows[i].label, b.rows[i].label) && a.rows[i].band == b.rows[i].band &&
             a.rows[i].rssi == b.rows[i].rssi && a.rows[i].chan == b.rows[i].chan && !strcmp(a.rows[i].mac, b.rows[i].mac);
    return ok;
}

static void projection_matches_v1_mesh_domain() {
    uiproj::Chrome ch; ch.now = 7000; ch.batt = 64; ch.hasCell = true; ch.gps = {true, 3, 9, 800};
    ui::State s = listState(8, 2);
    s.plotRadius = 100; s.nPlots = 5; s.nTrack = 4; s.plotTotal = 11; s.plotBeyond = 2; s.rangeM = 500;
    for (int i = 0; i < 5; ++i) s.plots[i] = ui::Plot{(int16_t)(i * 17 - 40), (int16_t)(33 - i * 21), (uint8_t)(i % 3), (uint8_t)(i == 3 ? ui::TH_FLOCK : ui::TH_NONE)};
    for (int i = 0; i < 4; ++i) s.track[i] = ui::Plot{(int16_t)(i * 9 - 30), (int16_t)(i * 5), 0, 0};
    const int radius = domr::radarGeom(uieng::domain(480, 320).map).r;
    static dompres::DomainStore a, b;
    uiproj::domain(a, s, ch);
    v2proj::domain(b, s, ch, uieng::domainRowBands(uieng::domain(480, 320)) - 1, radius);
    expect(radius == 65 && sameDomain(a.scene(), b.scene()) && b.scene().nRows == 3 && b.scene().nDots == 5 && b.scene().nTrack == 4,
           "projection_matches_v1: domain at v1's 3 rows and radius 65 equals uiproj::domain (plots rescaled from plotRadius 100)");
    s.plotRadius = 65;
    uiproj::domain(a, s, ch);
    v2proj::domain(b, s, ch, 3, 65);
    expect(sameDomain(a.scene(), b.scene()) && b.scene().dots[1].dx == s.plots[1].dx, "projection_matches_v1: domain with plotRadius 65 is not rescaled");
    s.plotRadius = 0;
    uiproj::domain(a, s, ch);
    v2proj::domain(b, s, ch, 3, 65);
    expect(sameDomain(a.scene(), b.scene()), "projection_matches_v1: domain with plotRadius 0 (v1: no rescale) equals uiproj::domain");
    s.plotRadius = 130;
    v2proj::domain(b, s, ch, 3, 40);
    expect(b.scene().dots[1].dx == (s.plots[1].dx * 40 + (s.plots[1].dx < 0 ? -65 : 65)) / 130, "projection_matches_v1: a map radius of 40 rescales the dots by 40 / plotRadius");
    v2proj::domain(b, s, ch, 2, 65);
    expect(b.scene().nRows == 2 && b.scene().pageHi == 2 && b.scene().listTotal == s.totalSights, "projection_matches_v1: domain with 2 rows: 2 rows, page 1-2");
    v2proj::domain(b, s, ch, 20, 65);
    expect(b.scene().nRows == 8 && b.scene().pageHi == 8, "projection_matches_v1: domain with more rows than sightings: all 8");
    ch.gps = {true, 3, 9, 9000};
    uiproj::domain(a, s, ch);
    v2proj::domain(b, s, ch, 3, 65);
    expect(sameDomain(a.scene(), b.scene()) && b.scene().nDots == 0 && b.scene().nTrack == 0 && b.scene().plotShown == 0,
           "projection_matches_v1: domain with a stale fix equals v1 (no dots, no track)");
    // Mesh
    ui::State m;
    m.set.theme = pal::TH_BAPH0MAU5; m.nNodes = 3; m.meshPage = 3; m.meshCoords = 1; m.meshCoordNodes = 7; m.netId = 4; m.enrollSecs = 30;
    for (int i = 0; i < 3; ++i) { m.nodes[i].id[0] = 0x10; m.nodes[i].id[2] = (uint8_t)i; m.nodes[i].ageS = 4u * i; m.nodes[i].lossPct = (uint8_t)(i * 6); m.nodes[i].live = true; m.nodes[i].diag = v2md::knownDiag(4u * i); }
    m.localDiag.valid = true; m.localDiag.dwellMs = 220;
    static mshpres::MeshStore ma, mb;
    uiproj::mesh(ma, m, ch);
    v2proj::mesh(mb, m, ch);
    bool st = true, body = true;
    mshpres::sceneDirty(ma.scene(), mb.scene(), st, body);
    mshr::PageText pa, pb;
    mshr::pageText(ma.scene(), pa); mshr::pageText(mb.scene(), pb);
    expect(!st && !body && ma.scene().nRows == 3 && mb.scene().nRows == 3 && mb.scene().page == 3 && !memcmp(&pa, &pb, sizeof pa),
           "projection_matches_v1: mesh equals uiproj::mesh (same scene, same page text)");
}

int main() {
    pal::setTheme(pal::TH_UMBRAVOX);
    codex_fields(); echo_fields(); page_values(); empty_text(); null_scene_reads_empty(); projection_matches_v1(); context_sources(); spec_table();
    omen_fields(); file_fields(); omen_keys(); file_keys(); para_omens(); para_files_name(); values(); list_words(); modes(); fmt_size_matches_v1(); projection_rows(); file_title_bound();
    mesh_sources_per_page(); mesh_longest_strings(); domain_rows_spec(); domain_fields(); domain_stats(); projection_matches_v1_mesh_domain();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
