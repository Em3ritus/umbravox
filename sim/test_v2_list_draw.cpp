// Host test for ui/v2/list_blocks.* (a list block's rows drawn from its row template) and the stage-4 colours and
// button looks in ui/v2/draw.cpp. The built-in templates must draw exactly v1's Codex and Echoes rows. ASan/UBSan.
#include "../ui/v2/list_blocks.h"
#include "../ui/v2/draw.h"
#include "../ui/codex_render.h"
#include "../ui/echoes_render.h"
#include "codex_fixture.h"
#include "echoes_fixture.h"
#include "v2_list_fixture.h"
#include "v2_omens_files_fixture.h"
#include "../ui/v2/runner.h"
#include "../ui/v2/loop.h"
#include "../ui/omens_render.h"
#include "../ui/files_render.h"
#include <cstdio>
#include <memory>
#include <cstring>
#include <string>
#include <vector>

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }
constexpr int W = 480, H = 320;
static v2theme::Theme T, F;   // the built-in templates; five 26 px rows

static const v2theme::Block& listOf(const v2theme::Theme& t, v2theme::ScreenKind c) {
    const v2theme::Screen& sc = t.screens[t.screenFor(c)];
    for (int i = 0; i < sc.n; ++i) if (t.blocks[sc.first + i].type == v2theme::B_LIST) return t.blocks[sc.first + i];
    return t.blocks[sc.first];
}
// The list block drawn alone over a frame filled with `under`.
static std::vector<uint16_t> drawList(const v2theme::Theme& t, const v2theme::Block& b, const v2data::Ctx& d, uint16_t under = 0x1234) {
    std::vector<uint16_t> fb((size_t)W * H, under), buf((size_t)W * 16);
    for (int y = 0; y < H; y += 16) {
        scanr::S s(buf.data(), W, y, 16);
        for (auto& p : buf) p = under;
        v2listdraw::list(s, t, b, d);
        memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
    }
    return fb;
}
template <class Scene, class Compose>
static std::vector<uint16_t> v1Frame(const Scene& sc, Compose compose) {
    std::vector<uint16_t> fb((size_t)W * H), buf((size_t)W * 16);
    for (int y = 0; y < H; y += 16) { scanr::S s(buf.data(), W, y, 16); compose(s, sc); memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
    return fb;
}
// Pixels inside r equal; the first difference printed.
static bool sameIn(const std::vector<uint16_t>& a, const std::vector<uint16_t>& b, const v2theme::Rect16& r, const char* what) {
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x)
            if (a[(size_t)y * W + x] != b[(size_t)y * W + x]) { printf("    %s: first diff at %d,%d (%04x vs %04x)\n", what, x, y, a[(size_t)y * W + x], b[(size_t)y * W + x]); return false; }
    return true;
}
static bool sameOutside(const std::vector<uint16_t>& a, uint16_t v, const v2theme::Rect16& r) {
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x)
        if ((x < r.x || x >= r.x + r.w || y < r.y || y >= r.y + r.h) && a[(size_t)y * W + x] != v) return false;
    return true;
}

static void codex_rows_match_v1() {
    const v2theme::Block& b = listOf(T, v2theme::C_CODEX);
    const uieng::Rect L = uieng::codex(W, H).list;
    expect(b.r.x == L.x && b.r.y == L.y && b.r.w == L.w && b.r.h == L.h, "codex_rows_match_v1: the list block is uieng::codex's list");
    codr::CodexRow rows[3] = {
        {"w:1", "MY VERY LONG NETWORK NAME HERE", 0, -50, 1, false},   // two lines (a space break)
        {"w:2", "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123", 1, -70, 149, true},  // two lines (no space), threat
        {"b:3", "", 2, -95, 0, false},                                 // hidden, BLE, no bars
    };
    struct State { const char* name; const codr::CodexRow* rows; int n, total; };
    const State states[] = {{"empty", codfix::ROWS, 0, 0}, {"one row", codfix::ROWS, 1, 1}, {"full page", codfix::ROWS, 3, 14},
                            {"long names, threat, hidden BLE", rows, 3, 9}};
    int same = 0, all = 0;
    for (uint8_t th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme(th);
        for (const State& st : states) {
            codr::CodexScene sc = codfix::demo(th);
            sc.rows = st.rows; sc.nRows = st.n; sc.listTotal = st.total; sc.pageLo = st.n ? 1 : 0; sc.pageHi = st.n;
            v2data::Ctx d{}; d.sc.codex = &sc;
            const auto v1 = v1Frame(sc, [](scanr::S& s, const codr::CodexScene& c) { codr::composeStrip(s, W, H, c); });
            ++all;
            same += sameIn(drawList(T, b, d), v1, b.r, (std::string(pal::header(th)) + " " + st.name).c_str());
        }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    expect(same == all, "codex_rows_match_v1: " + std::to_string(same) + "/" + std::to_string(all) + " (palette x state) list rects equal v1 composeStrip");
}

static void echo_rows_match_v1() {
    const v2theme::Block& b = listOf(T, v2theme::C_ECHOES);
    const uieng::LogLayout L = uieng::echoes(W, H);
    expect(b.r.x == L.list.x && b.r.y == L.list.y && b.r.w == L.list.w && b.r.h == L.list.h && b.rowH == L.rowH, "echo_rows_match_v1: the list block is uieng::echoes's list");
    echr::EchoRow rows[2] = {};
    rows[0] = echr::EchoRow{"", "02:00:00:00:00:01", true, 4000000000u, -100, 165, 4000000000u, true, "SEEN WITH AP 00:11:22:33:44:55"};   // wildcard, long stats
    rows[1] = echr::EchoRow{"A-VERY-LONG-REQUESTED-NETWORK-NAME", "A0:A1:A2:A3:A4:A5", false, 12, -61, 6, 3, false, ""};
    int same = 0, all = 0;
    for (uint8_t th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme(th);
        for (int k = 0; k < 4; ++k) {
            echr::EchoScene sc = echfix::demo(th, k == 0);
            if (k == 1) { sc.available = false; sc.rows = nullptr; sc.nRows = 0; sc.total = 0; }
            if (k == 2) sc.nRows = 2;
            if (k == 3) { sc.rows = rows; sc.nRows = 2; sc.total = 5; }
            v2data::Ctx d{}; d.sc.echoes = &sc;
            const auto v1 = v1Frame(sc, [](scanr::S& s, const echr::EchoScene& c) { echr::composeStrip(s, W, H, c); });
            ++all;
            const char* names[4] = {"none heard", "unavailable", "two rows", "wildcard, long stats"};
            same += sameIn(drawList(T, b, d), v1, b.r, (std::string(pal::header(th)) + " " + names[k]).c_str());
        }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    expect(same == all, "echo_rows_match_v1: " + std::to_string(same) + "/" + std::to_string(all) + " list rects equal v1 composeStrip");
}

static void more_rows_than_v1() {
    const v2theme::Block& b = listOf(F, v2theme::C_CODEX);
    codr::CodexRow rows[5];
    char keys[5][8], names[5][8];
    for (int i = 0; i < 5; ++i) { snprintf(keys[i], 8, "w:%d", i); snprintf(names[i], 8, "NET %d", i); rows[i] = codr::CodexRow{keys[i], names[i], (uint8_t)(i % 3), -50 - i * 9, (uint8_t)(i + 1), i == 4}; }
    codr::CodexScene sc = codfix::demo(pal::TH_UMBRAVOX);
    sc.rows = rows; sc.nRows = 5; sc.listTotal = 5;
    v2data::Ctx d{}; d.sc.codex = &sc;
    const auto fb = drawList(F, b, d);
    int drawn = 0;
    for (int i = 0; i < 5; ++i) {   // each row's swatch (band colour at x+0, row y+2)
        const uint16_t sw = fb[(size_t)(b.r.y + i * 26 + 2) * W + b.r.x];
        drawn += sw == domr::bandColor(rows[i].band);
    }
    expect(b.rowH == 26 && drawn == 5, "more_rows_than_v1: 5 rows of 26 px drawn (" + std::to_string(drawn) + ")");
    expect(sameOutside(fb, 0x1234, b.r), "more_rows_than_v1: nothing outside the block");
    sc.nRows = 3;
    const auto fb3 = drawList(F, b, d);
    const uint16_t bg = ui::Canvas::mix(pal::VOID, pal::PANEL, 1, 3);
    expect(fb3[(size_t)(b.r.y + 3 * 26 + 2) * W + b.r.x] == bg, "more_rows_than_v1: 3 rows projected -> rows 4 and 5 are bg");
}

static void cells_clipped() {
    v2theme::Theme t;
    // A wrap-2 name in a 40 px cell, a box past the row's right edge is refused at load, so: a box at the row's edge,
    // and a long name whose second line would run past the row's bottom (cell inside a 20 px row).
    const std::string cells = "[{\"kind\":\"text\",\"rect\":[0,0,40,20],\"field\":\"name\",\"scale\":2,\"wrap\":2},"
                              "{\"kind\":\"box\",\"rect\":[100,0,100,20],\"ink\":\"red\"}]";
    char why[96];
    const bool ok = v2lfix::load(t, "{\"type\":\"list\",\"rect\":[40,100,200,60],\"source\":\"codex.filtered\",\"row_h\":20,\"rows\":" + cells + "}",
                                 v2lfix::echoList(), why);
    expect(ok, std::string("cells_clipped: loads ") + why);
    if (!ok) return;
    const v2theme::Block& b = listOf(t, v2theme::C_CODEX);
    codr::CodexRow rows[3] = {{"w:1", "ABCDEFGH IJKLMNOP", 0, -50, 1, false}, {"w:2", "QRSTUVWXYZ", 1, -50, 1, false}, {"w:3", "X", 2, -50, 1, false}};
    codr::CodexScene sc = codfix::demo(pal::TH_UMBRAVOX);
    sc.rows = rows; sc.nRows = 3; sc.listTotal = 3;
    v2data::Ctx d{}; d.sc.codex = &sc;
    const auto fb = drawList(t, b, d);
    bool inRows = sameOutside(fb, 0x1234, b.r);
    // row 0's second line (y 0 + 14 + 2 = 16 .. 30) would land in row 1 (y 20..39): rows 20..23 of row 1's name column
    // must hold only row 1's own pixels: compare with row 1 drawn alone.
    codr::CodexScene one = sc; one.rows = rows + 1; one.nRows = 1;
    v2data::Ctx d1{}; d1.sc.codex = &one;
    const auto alone = drawList(t, b, d1);
    bool row1 = true;
    for (int y = b.r.y + 20; y < b.r.y + 40; ++y) for (int x = b.r.x; x < b.r.x + 100; ++x) row1 &= fb[(size_t)y * W + x] == alone[(size_t)(y - 20) * W + x];
    expect(inRows && row1, "cells_clipped: nothing outside the block, a row's second line never lands in the next row");
}

static void mix_and_band_colours() {
    bool ok = true;
    for (uint8_t th : {(uint8_t)pal::TH_UMBRAVOX, (uint8_t)pal::TH_BAPH0MAU5, (uint8_t)pal::TH_COSMICMUFFIN}) {
        pal::setTheme(th);
        v2theme::Color c{};
        v2theme::colourFrom("mix:void,panel,1/3", c);
        ok &= v2draw::colour(c, 0) == ui::Canvas::mix(pal::VOID, pal::PANEL, 1, 3) && v2listdraw::colour(c, 0, 1) == ui::Canvas::mix(pal::VOID, pal::PANEL, 1, 3);
        v2theme::colourFrom("mix:witchHi,red,7/8", c);
        ok &= v2draw::colour(c, 0) == ui::Canvas::mix(pal::WITCH_HI, pal::RED, 7, 8);
        const v2theme::Color band{4, 0};
        for (uint8_t k = 0; k < 3; ++k) ok &= v2listdraw::colour(band, 0, k) == domr::bandColor(k);
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    expect(ok, "mix_and_band_colours: mix = Canvas::mix, band = domr::bandColor, on 3 palettes");
}

static void button_edge_disabled() {
    v2theme::Theme t;
    const std::string btn = "{\"type\":\"button\",\"rect\":[396,96,76,44],\"label\":\"PREV\",\"bg\":\"panel\",\"edge\":\"edge\",\"ink\":\"text\",\"text_y\":6,\"text_x\":27,"
                            "\"disabled\":{\"ink\":\"dim\"},\"on_tap\":\"page:prev\"}";
    char why[96];
    if (!v2lfix::load(t, v2lfix::codexList() + "," + btn, v2lfix::echoList(), why)) { expect(false, std::string("button_edge_disabled: loads ") + why); return; }
    const v2theme::Screen& sc = t.screens[t.screenFor(v2theme::C_CODEX)];
    const int bi = sc.first + 1;
    v2data::Ctx d{};
    v2draw::Assets a{};
    auto draw = [&](bool disabled) {
        std::vector<uint16_t> fb((size_t)W * H, 0), buf((size_t)W * 16);
        v2draw::BlockState st{};
        st.disabled = disabled;
        for (int y = 0; y < H; y += 16) { scanr::S s(buf.data(), W, y, 16); std::fill(buf.begin(), buf.end(), 0); v2draw::drawBlock(s, t, bi, st, d, a); memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
        return fb;
    };
    // v1: box panel, frame edge, "PREV" centred at x+38, y+6 in text (dim when disabled).
    auto v1 = [&](bool disabled) {
        std::vector<uint16_t> fb((size_t)W * H, 0), buf((size_t)W * 16);
        for (int y = 0; y < H; y += 16) {
            scanr::S s(buf.data(), W, y, 16); std::fill(buf.begin(), buf.end(), 0);
            scanr::box(s, 396, 96, 76, 44, pal::PANEL); scanr::frame(s, 396, 96, 76, 44, pal::EDGE);
            scanr::centered(s, 396 + 38, 96 + 6, "PREV", 1, disabled ? pal::DIM : pal::TEXT);
            memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2);
        }
        return fb;
    };
    const v2theme::Rect16 r{0, 0, W, H};
    expect(sameIn(draw(false), v1(false), r, "enabled") && sameIn(draw(true), v1(true), r, "disabled"),
           "button_edge_disabled: edge frame in edge, label at text_x, disabled ink dim (= v1's PREV)");
}

// ---- stage 4b: Omens and Files lists (plan decisions 4-7, review focus 5) ----
static std::string jsonNum(int v) { return std::to_string(v); }
// v1 Omens' row (omnr::composeStrip): rows drawn 2 px below the row's top, colours by confidence.
static std::string omensCells() {
    return "[{\"kind\":\"box\",\"rect\":[2,3,2,40],\"ink\":\"conf\"},"
           "{\"kind\":\"text\",\"rect\":[7,3,300,7],\"field\":\"omen\",\"ink\":\"conf\"},"
           "{\"kind\":\"text\",\"rect\":[7,18,300,7],\"field\":\"source\",\"ink\":\"text\"},"
           "{\"kind\":\"text\",\"rect\":[0,3,462,7],\"field\":\"ago\",\"ink\":\"dim\",\"align\":\"right\"},"
           "{\"kind\":\"text\",\"rect\":[7,31,300,7],\"field\":\"conf\",\"ink\":\"conf\"},"
           "{\"kind\":\"box\",\"rect\":[4,2,456,1],\"ink\":\"mix:panel,edge,1/2\",\"skip_first\":true}]";
}
static std::string omensList(const std::string& rect, int rowH, const std::string& cells, const std::string& extra = "") {
    return "{\"type\":\"list\",\"rect\":" + rect + ",\"source\":\"omens.rows\",\"row_h\":" + jsonNum(rowH) +
           ",\"bg\":\"mix:void,panel,1/3\",\"ink\":\"dim\",\"rows\":" + cells + extra + "}";
}
static std::string filesList(const std::string& cells, const std::string& extra = "") {
    return "{\"type\":\"list\",\"rect\":[8,52,464,172],\"source\":\"files.rows\",\"row_h\":44,\"bg\":\"mix:void,panel,1/3\",\"ink\":\"dim\",\"rows\":" +
           cells + extra + "}";
}
static const v2theme::Block* loadOne(v2theme::Theme& t, const char* engine, const std::string& blocks, v2theme::ScreenKind c, const char* what) {
    char why[96];
    if (!v2lfix::loadEngines(t, {{engine, blocks}}, why)) { expect(false, std::string(what) + ": loads (" + why + ")"); return nullptr; }
    return &listOf(t, c);
}
static std::vector<uint16_t> v1Omens(const omnr::OmenScene& sc) { return v1Frame(sc, [](scanr::S& s, const omnr::OmenScene& c) { omnr::composeStrip(s, W, H, c); }); }
static std::vector<uint16_t> v1Files(const flsr::FilesScene& sc) { return v1Frame(sc, [](scanr::S& s, const flsr::FilesScene& c) { flsr::composeStrip(s, W, H, c); }); }

static void scrollbar_matches_v1() {
    static v2theme::Theme t;
    const v2theme::Block* b = loadOne(t, "files", filesList("[{\"kind\":\"text\",\"rect\":[6,7,400,7],\"field\":\"title\"},"
                                      "{\"kind\":\"box\",\"rect\":[2,0,460,1],\"ink\":\"mix:panel,edge,1/2\",\"skip_first\":true}]", ",\"scrollbar\":{\"x\":-3,\"w\":2}"),
                                      v2theme::C_FILES, "scrollbar_matches_v1");
    if (!b) return;
    const uieng::Rect L = uieng::files(W, H).list;
    const v2theme::Rect16 bar{(int16_t)(L.x + L.w - 3), (int16_t)L.y, 2, (int16_t)L.h};
    int same = 0, all = 0;
    for (uint8_t th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme(th);
        for (int off : {0, 3, 6, -1}) {   // -1: the list of 3 (no bar)
            flsr::FilesScene sc = v2omf::files(off < 0 ? v2omf::F_LIST3 : v2omf::F_NINE_AT_6, th);
            if (off >= 0) sc.firstIndex = off;
            else { sc.sel = -1; sc.deletable = false; }   // no highlight over the bar's column (the template has none)
            v2data::Ctx d{}; d.sc.files = &sc;
            ++all;
            same += sameIn(drawList(t, *b, d), v1Files(sc), bar, (std::string(pal::header(th)) + " offset " + std::to_string(off)).c_str());
        }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    expect(same == all, "scrollbar_matches_v1: " + std::to_string(same) + "/" + std::to_string(all) + " bars (9 files at 0, 3, 6; none for 3) equal v1's");
}

static void empty_two_lines() {
    static v2theme::Theme t, u, f;
    const v2theme::Block* b = loadOne(t, "omens", omensList("[8,84,464,140]", 44, omensCells(), ",\"ink2\":\"edgeLit\",\"empty_y\":64,\"empty_y2\":74"),
                                      v2theme::C_OMENS, "empty_two_lines");
    const v2theme::Block* bd = loadOne(u, "omens", omensList("[8,84,464,140]", 44, omensCells(), ",\"ink2\":\"edgeLit\""), v2theme::C_OMENS,
                                       "empty_two_lines (default places)");
    const v2theme::Block* bf = loadOne(f, "files", filesList("[{\"kind\":\"text\",\"rect\":[6,7,400,7],\"field\":\"title\"}]"), v2theme::C_FILES,
                                       "empty_two_lines (files)");
    if (!b || !bd || !bf) return;
    int same = 0, all = 0;
    for (uint8_t th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme(th);
        for (v2omf::OmensState st : {v2omf::O_EMPTY, v2omf::O_EMPTY_OFF}) {
            omnr::OmenScene sc = v2omf::omens(st, th);
            v2data::Ctx d{}; d.sc.omens = &sc;
            const auto v1 = v1Omens(sc);
            all += 2;
            same += sameIn(drawList(t, *b, d), v1, b->r, (std::string(pal::header(th)) + " " + v2omf::omensName(st)).c_str());
            same += sameIn(drawList(u, *bd, d), v1, bd->r, (std::string(pal::header(th)) + " default " + v2omf::omensName(st)).c_str());
        }
        for (v2omf::FilesState st : {v2omf::F_NO_CARD, v2omf::F_NO_LOGS}) {
            flsr::FilesScene sc = v2omf::files(st, th);
            v2data::Ctx d{}; d.sc.files = &sc;
            ++all;
            same += sameIn(drawList(f, *bf, d), v1Files(sc), bf->r, (std::string(pal::header(th)) + " " + v2omf::filesName(st)).c_str());
        }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    expect(same == all, "empty_two_lines: " + std::to_string(same) + "/" + std::to_string(all) +
           " (Omens at level 2 and OFF, set and default places; Files NO CARD red, NO LOGS) list rects equal v1");
}

static void before_cell() {
    static v2theme::Theme t;
    const v2theme::Block* b = loadOne(t, "files", filesList(
        "[{\"kind\":\"text\",\"rect\":[6,25,300,7],\"field\":\"kind\",\"ink\":\"dim\"},"
        "{\"kind\":\"text\",\"rect\":[0,25,458,7],\"field\":\"size\",\"ink\":\"dim\",\"align\":\"right\"},"
        "{\"kind\":\"text\",\"rect\":[0,25,458,7],\"field\":\"active\",\"when\":\"active\",\"before\":\"size\",\"ink\":\"red\",\"align\":\"right\"}]"),
        v2theme::C_FILES, "before_cell");
    if (!b) return;
    const char* sizes[] = {"8", "8K", "82K", "820K", "12.3M"};
    int same = 0;
    for (const char* sz : sizes) {
        flsr::FileRowV rows[1] = {{"umbravox/sessions/WD-20260127-153012.csv", sz, true}};
        flsr::FilesScene sc = v2omf::files(v2omf::F_NO_SEL);
        sc.rows = rows; sc.nRows = 1; sc.total = 1;
        v2data::Ctx d{}; d.sc.files = &sc;
        same += sameIn(drawList(t, *b, d), v1Files(sc), v2theme::Rect16{8, 52 + 25, 464, 7}, sz);
    }
    expect(same == 5, "before_cell: IN USE ends 8 px left of the size text for sizes of 1-5 characters (= v1 Files' row, " + std::to_string(same) + "/5)");
}

static void conf_colour() {
    static v2theme::Theme t;
    const v2theme::Block* b = loadOne(t, "omens", omensList("[8,84,464,140]", 44, omensCells()), v2theme::C_OMENS, "conf_colour");
    if (!b) return;
    int same = 0, all = 0;
    for (uint8_t th = 0; th < pal::TH_COUNT; ++th) {
        pal::setTheme(th);
        for (v2omf::OmensState st : {v2omf::O_LIST3, v2omf::O_TOTAL9, v2omf::O_TEST_FIRST}) {
            omnr::OmenScene sc = v2omf::omens(st, th);
            v2data::Ctx d{}; d.sc.omens = &sc; d.omenOffset = v2omf::omensOffset(st);
            ++all;
            same += sameIn(drawList(t, *b, d), v1Omens(sc), b->r, (std::string(pal::header(th)) + " " + v2omf::omensName(st)).c_str());
        }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    expect(same == all, "conf_colour: " + std::to_string(same) + "/" + std::to_string(all) + " (HIGH, MEDIUM, LOW, the test row) Omens rows equal v1");
}

static void omens_rows_window() {
    static v2theme::Theme t;
    const std::string cells = "[{\"kind\":\"box\",\"rect\":[2,1,2,20],\"ink\":\"conf\"}]";
    const v2theme::Block* b = loadOne(t, "omens", omensList("[8,84,464,132]", 22, cells), v2theme::C_OMENS, "omens_rows_window");
    if (!b) return;
    omnr::OmenRow rows[6];
    char keys[6][4];
    for (int i = 0; i < 6; ++i) { snprintf(keys[i], 4, "%d", 9 - i); rows[i] = omnr::OmenRow{"OMEN", "src", (uint8_t)(i % 3), 10, false, i == 5, keys[i]}; }
    omnr::OmenScene sc = v2omf::omens(v2omf::O_LIST3);
    sc.rows = rows; sc.nRows = 6; sc.total = 9;
    v2data::Ctx d{}; d.sc.omens = &sc;
    auto stripes = [&](const std::vector<uint16_t>& fb) {
        int n = 0;
        for (int i = 0; i < 6; ++i) {
            const uint16_t want = rows[i].test ? pal::ICE : omnr::confColor(rows[i].conf);
            n += fb[(size_t)(b->r.y + i * 22 + 5) * W + b->r.x + 2] == want;
        }
        return n;
    };
    const auto fb6 = drawList(t, *b, d);
    expect(stripes(fb6) == 6 && sameOutside(fb6, 0x1234, b->r), "omens_rows_window: 6 rows of 22 px: 6 drawn, nothing outside the rect");
    sc.nRows = 1;
    const auto fb1 = drawList(t, *b, d);
    const uint16_t bg = ui::Canvas::mix(pal::VOID, pal::PANEL, 1, 3);
    bool rest = true;
    for (int i = 1; i < 6; ++i) rest &= fb1[(size_t)(b->r.y + i * 22 + 5) * W + b->r.x + 2] == bg;
    expect(stripes(fb1) == 1 && rest, "omens_rows_window: 1 row projected: 1 drawn, the rest bg");
    // An offset past the end (alerts expired under the list): the device projects nothing there; rows drawn = 0, no empty
    // words (the log is not empty), and the runner's next scroll brings the offset back to the last page.
    sc.rows = nullptr; sc.nRows = 0; sc.total = 9;
    d.omenOffset = 20;
    const auto fb0 = drawList(t, *b, d);
    bool blank = true;
    for (int y = b->r.y; y < b->r.y + b->r.h; ++y) for (int x = b->r.x; x < b->r.x + b->r.w; ++x) blank &= fb0[(size_t)y * W + x] == bg;
    expect(blank, "omens_rows_window: offset past the end: no rows, no empty words");
    v2run::Runner r;
    r.begin(&t, &t);
    r.go(t.screenFor(v2theme::C_OMENS));
    v2esc::Detector esc;
    r.present(d, 1000, false, -1, -1, false, esc);
    const int delta = r.takeScroll();
    d.omenOffset += delta;
    r.present(d, 1020, false, -1, -1, false, esc);
    expect(delta == -17 && r.takeScroll() == 0, "omens_rows_window: offset 20 of 9 (6 shown) clamps to 3 (delta " + std::to_string(delta) + "), once");
}

// The runner: a mode flip marks the blocks it turns on or off once (Task 8: not the whole panel); paraLines() and listRows() follow the visible blocks.
static void drainAll(v2run::Runner& r, int& y0, int& y1) {
    y0 = H; y1 = 0;
    while (r.pending()) { const auto sl = r.nextSlice(1000); y0 = std::min(y0, sl.y0); y1 = std::max(y1, sl.y1); if (sl.done) break; }
}
static void mode_flip_repaints() {
    static v2theme::Theme t;
    const std::string blocks = filesList("[{\"kind\":\"text\",\"rect\":[6,7,400,7],\"field\":\"title\"}]") +
                               ",{\"type\":\"text\",\"rect\":[8,240,100,20],\"text\":\"SURE?\",\"when\":\"files.confirm\"}";
    char why[96];
    if (!v2lfix::loadEngines(t, {{"files", blocks}}, why)) { expect(false, std::string("mode_flip_repaints: loads ") + why); return; }
    v2run::Runner r;
    r.begin(&t, &t);
    r.go(t.screenFor(v2theme::C_FILES));
    v2esc::Detector esc;
    flsr::FilesScene sc = v2omf::files(v2omf::F_LIST3);
    v2data::Ctx d{}; d.sc.files = &sc;
    int y0, y1;
    r.present(d, 1000, false, -1, -1, false, esc); drainAll(r, y0, y1);
    r.present(d, 1020, false, -1, -1, false, esc);
    const bool still = !r.pending();
    sc.confirm = true; sc.confirmName = "x.csv"; sc.confirmSize = "1K";
    r.present(d, 1040, false, -1, -1, false, esc);
    uieng::Rect rg[12];
    const int nr = r.regions(rg, 12);
    drainAll(r, y0, y1);
    r.present(d, 1060, false, -1, -1, false, esc);
    expect(still && nr >= 0 && y0 == 240 && y1 == 272 && !r.pending(), "mode_flip_repaints: confirm on: the next present marks the SURE? block's rows only (rows " +
           std::to_string(y0) + "-" + std::to_string(y1) + "), once");
}
// Task 8 fix round 0: a block that turns OFF on a flip leaves its pixels behind unless the runner marks its rect. The
// SURE? block sits over plain background nothing else covers; confirm on, then off, through the board's loop: after each
// frame the panel mirror equals the whole-panel draw of that state.
struct OffFeed {
    const v2theme::Theme* t;
    std::vector<flsr::FilesScene> seq;
    v2loop::Mirror* m;
    scanr::ChromeState chrome;
    v2esc::Detector esc;
    int i = 0, last = 0, bad = 0, checked = 0;
    std::vector<uint16_t> whole(const flsr::FilesScene& sc) {
        std::vector<uint16_t> fb((size_t)W * H), buf((size_t)W * 16);
        v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
        const scanr::ChromeState c = v2draw::chromeOf(sc);
        v2data::Ctx d{&c, {nullptr}, nullptr}; d.sc.files = &sc;
        const int screen = t->screenFor(v2theme::C_FILES);
        for (int k = 0; k < t->screens[screen].n; ++k) {
            const v2theme::Block& b = t->blocks[t->screens[screen].first + k];
            if (b.type == v2theme::B_LIST) d.listRows = b.r.h / b.rowH;
        }
        for (int k = 0; k < t->screens[screen].n; ++k)
            if (v2draw::shownUnder(*t, t->screens[screen].first + k, v2draw::modeBits(d))) v2draw::stateOf(*t, screen, t->screens[screen].first + k, d, st[k]);
        static const v2draw::Assets none = {};
        static const v2draw::Ring ring{false, 0, 0, 0};
        for (int y = 0; y < H; y += 16) { scanr::S s(buf.data(), W, y, 16); v2draw::compose(s, *t, screen, st, d, none, ring); memcpy(fb.data() + (size_t)y * W, buf.data(), buf.size() * 2); }
        return fb;
    }
    bool present(v2run::Runner& r) {
        if (i > 0 && i != last && m->valid) { last = i; ++checked; if (whole(seq[i - 1]) != m->px) ++bad; }
        if ((size_t)i >= seq.size()) return false;
        chrome = v2draw::chromeOf(seq[i]); ++i;
        r.present(ctx(), 5000, false, -1, -1, false, esc, 0);
        return true;
    }
    v2data::Ctx ctx() { v2data::Ctx d{&chrome, {}, nullptr}; d.sc.files = &seq[(size_t)(i ? i - 1 : 0)]; return d; }
};
static void mode_flip_turn_off_pixels() {
    static v2theme::Theme t;
    const std::string blocks = filesList("[{\"kind\":\"text\",\"rect\":[6,7,400,7],\"field\":\"title\"}]") +
                               ",{\"type\":\"text\",\"rect\":[8,240,100,20],\"text\":\"SURE?\",\"when\":\"files.confirm\"}";
    char why[96];
    if (!v2lfix::loadEngines(t, {{"files", blocks}}, why)) { expect(false, std::string("mode_flip_turn_off_pixels: loads ") + why); return; }
    v2loop::Mirror m;
    OffFeed f{&t, {}, &m, {}, {}};
    flsr::FilesScene a = v2omf::files(v2omf::F_LIST3), b = a;
    b.confirm = true; b.confirmName = "x.csv"; b.confirmSize = "1K";
    f.seq = {a, b, a};
    std::unique_ptr<v2run::Runner> r(new v2run::Runner());
    r->begin(&t, &t); r->go(t.screenFor(v2theme::C_FILES));
    v2loop::run(*r, f, 200, 4, &m);
    expect(f.checked == 3 && f.bad == 0, "mode_flip_turn_off_pixels: confirm on then off, " + std::to_string(f.checked) + " frames, " + std::to_string(f.bad) + " differ from the whole-panel draw");
}
static void para_lines_follow_mode() {
    static v2theme::Theme t;
    const std::string blocks = omensList("[8,84,464,132]", 44, omensCells(), ",\"when\":\"!omens.detail\"") +
        ",{\"type\":\"para\",\"rect\":[8,76,464,148],\"source\":\"omens.detail\",\"scale\":2,\"text_x\":4,\"line_h\":18,\"lines\":8,\"when\":\"omens.detail\"}";
    char why[96];
    if (!v2lfix::loadEngines(t, {{"omens", blocks}}, why)) { expect(false, std::string("para_lines_follow_mode: loads ") + why); return; }
    v2run::Runner r;
    r.begin(&t, &t);
    r.go(t.screenFor(v2theme::C_OMENS));
    v2esc::Detector esc;
    omnr::OmenScene list = v2omf::omens(v2omf::O_LIST3), detail = v2omf::omens(v2omf::O_DETAIL_P1);
    v2data::Ctx d{}; d.sc.omens = &list;
    r.present(d, 1000, false, -1, -1, false, esc);
    const bool inList = r.paraLines() == 0 && r.listRows() == 3;
    d.sc.omens = &detail;
    r.present(d, 1020, false, -1, -1, false, esc);
    expect(inList && r.paraLines() == 8 && r.listRows() == 0, "para_lines_follow_mode: paraLines 0 / listRows 3 on the list, 8 / 0 in the detail");
}

// A cell in a theme font draws that font's pixels inside its rect; a tally lights more marks for a stronger signal.
static void cell_fonts_drawn() {
    static v2theme::Theme X = T; const int si = X.screenFor(v2theme::C_CODEX); v2theme::Block* b = nullptr;
    for (int i = 0; i < X.screens[si].n; ++i) if (X.blocks[X.screens[si].first + i].type == v2theme::B_LIST) b = &X.blocks[X.screens[si].first + i];
    std::vector<uint8_t> raw; { FILE* f = fopen("../docs/v2/examples/em3ritus/fonts/body.fnt", "rb"); expect(f != nullptr, "cell_fonts_drawn: the font file"); if (!f) return; int c; while ((c = fgetc(f)) != EOF) raw.push_back((uint8_t)c); fclose(f); }
    fontpack::Font fnt; const char* why = nullptr; expect(fontpack::parse(raw.data(), raw.size(), fnt, &why), "cell_fonts_drawn: it parses");
    v2draw::Assets as = {}; as.font[0] = &fnt; X.nFonts = 1;
    codr::CodexRow rows[2] = {{"w:1", "CAFE", 0, -50, 1, false}, {"w:2", "CAFE", 0, -95, 1, false}};
    codr::CodexScene sc = codfix::demo(0); sc.rows = rows; sc.nRows = 2; sc.listTotal = 2; v2data::Ctx d{}; d.sc.codex = &sc;
    b->nCells = 1; v2theme::Cell& c = X.cells[b->firstCell]; c = v2theme::Cell{}; c.kind = v2theme::CK_TEXT; c.field = v2data::CF_NAME; c.when = c.before = 0xFF; c.scale = c.wrap = 1; c.r = {4, 2, 120, 20}; c.ink = v2theme::Color{2, 0xFFFF};
    auto shot = [&](uint8_t font) { c.font = font; std::vector<uint16_t> fb((size_t)W * H, 0); scanr::S s(fb.data(), W, 0, H); v2listdraw::list(s, X, *b, d, nullptr, &as); return fb; };
    auto lit = [&](const std::vector<uint16_t>& fb, int row) { long n = 0; for (int y = 0; y < b->rowH; ++y) for (int x = 0; x < b->r.w - 12; ++x) n += fb[(size_t)(b->r.y + row * b->rowH + y) * W + b->r.x + x] == 0xFFFF; return n; };
    expect(shot(0) != shot(0xFF), "cell_fonts_drawn: another font, other pixels");
    c.kind = v2theme::CK_TALLY; c.field = v2data::CF_RSSI; c.r = {4, 2, 40, 12}; const auto t = shot(0xFF);
    expect(lit(t, 0) > lit(t, 1), "cell_fonts_drawn: -50 lights more of the tally than -95");
}

int main() {
    char why[96];
    if (!v2lfix::load(T, v2lfix::codexList(), v2lfix::echoList(), why)) { printf("  FAIL theme: %s\n", why); return 1; }
    if (!v2lfix::load(F, v2lfix::codexList("[8,96,380,130]", 26, "[{\"kind\":\"box\",\"rect\":[0,2,3,22],\"ink\":\"band\"},"
                                           "{\"kind\":\"text\",\"rect\":[10,6,200,7],\"field\":\"name\"}]", false), v2lfix::echoList(), why)) {
        printf("  FAIL five-row theme: %s\n", why); return 1;
    }
    codex_rows_match_v1(); cell_fonts_drawn(); echo_rows_match_v1(); more_rows_than_v1(); cells_clipped(); mix_and_band_colours(); button_edge_disabled();
    scrollbar_matches_v1(); empty_two_lines(); before_cell(); conf_colour(); omens_rows_window(); mode_flip_repaints(); mode_flip_turn_off_pixels(); para_lines_follow_mode();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
