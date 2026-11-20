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

int main() {
    pal::setTheme(pal::TH_UMBRAVOX);
    codex_fields(); echo_fields(); page_values(); empty_text(); null_scene_reads_empty(); projection_matches_v1(); context_sources(); spec_table();
    omen_fields(); file_fields(); omen_keys(); file_keys(); para_omens(); para_files_name(); values(); list_words(); modes(); fmt_size_matches_v1(); projection_rows(); file_title_bound();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
