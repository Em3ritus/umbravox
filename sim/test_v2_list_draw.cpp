// Host test for ui/v2/list_blocks.* (a list block's rows drawn from its row template) and the stage-4 colours and
// button looks in ui/v2/draw.cpp. The built-in templates must draw exactly v1's Codex and Echoes rows. ASan/UBSan.
#include "../ui/v2/list_blocks.h"
#include "../ui/v2/draw.h"
#include "../ui/codex_render.h"
#include "../ui/echoes_render.h"
#include "codex_fixture.h"
#include "echoes_fixture.h"
#include "v2_list_fixture.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }
constexpr int W = 480, H = 320;
static v2theme::Theme T, F;   // the built-in templates; five 26 px rows

static const v2theme::Block& listOf(const v2theme::Theme& t, v2theme::Classic c) {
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

int main() {
    char why[96];
    if (!v2lfix::load(T, v2lfix::codexList(), v2lfix::echoList(), why)) { printf("  FAIL theme: %s\n", why); return 1; }
    if (!v2lfix::load(F, v2lfix::codexList("[8,96,380,130]", 26, "[{\"kind\":\"box\",\"rect\":[0,2,3,22],\"ink\":\"band\"},"
                                           "{\"kind\":\"text\",\"rect\":[10,6,200,7],\"field\":\"name\"}]", false), v2lfix::echoList(), why)) {
        printf("  FAIL five-row theme: %s\n", why); return 1;
    }
    codex_rows_match_v1(); echo_rows_match_v1(); more_rows_than_v1(); cells_clipped(); mix_and_band_colours(); button_edge_disabled();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
