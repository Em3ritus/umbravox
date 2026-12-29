// Host test for ui/v2/data.h readers and ui/v2/draw.* -- the named sources, block drawing
// (text, value, button, picture, group), the clip to a block's rect and the escape ring.
// Built with ASan/UBSan.
#include "../ui/v2/draw.h"
#include "../ui/v2/compose.h"
#include "artfix.h"
#include "fontfix.h"
#include "v2_omens_files_fixture.h"
#include "../ui/omens_render.h"
#include "domain_fixture.h"
#include "mesh_fixture.h"
#include "v2_menu_detail_fixture.h"
#include "v2_settings_fixture.h"
#include "../ui/v2/project.h"
#include "../ui/v2/seal_block.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace v2theme;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

static Theme T;
static uint16_t addStr(const char* s) {
    const uint16_t at = T.nStrings;
    memcpy(T.strings + at, s, strlen(s) + 1);
    T.nStrings = (uint16_t)(at + strlen(s) + 1);
    return at;
}
// A block with the loader's defaults.
static int mk(BlockType type, Rect16 r, const char* s = nullptr) {
    Block& b = T.blocks[T.nBlocks];
    memset(&b, 0, sizeof b);
    b.type = type; b.r = r; b.group = -1; b.str = s ? addStr(s) : 0xFFFF; b.font = 0xFF; b.scale = 1;
    b.align = AL_CENTER; b.valign = VA_MIDDLE; b.art = 0xFF; b.frame.art = 0xFF; b.ink = Color{1, themepack::R_TEXT};
    b.textY = 0xFF; b.textX = 0xFF;
    return T.nBlocks++;
}
static void reset() { memset(&T, 0, sizeof T); }

static const int W = 480;
struct Frame {
    std::vector<uint16_t> px;
    int y0, h;
    Frame(int y, int hh, uint16_t fill = 0x1234) : px((size_t)W * hh, fill), y0(y), h(hh) {}
    scanr::S s() { return scanr::S(px.data(), W, y0, h); }
    uint16_t at(int x, int y) const { return px[(size_t)(y - y0) * W + x]; }
};
static bool inRect(int x, int y, const Rect16& r) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

static v2draw::BlockState st0() { v2draw::BlockState s; memset(&s, 0, sizeof s); return s; }
static v2draw::Assets noAssets() { v2draw::Assets a; memset(&a, 0, sizeof a); return a; }

static void sources_text_and_tone() {
    using namespace v2data;
    struct Row { const char* name; scanr::ChromeState c; Src s; const char* text; Tone tone; };
    auto c0 = [] { scanr::ChromeState c; return c; };
    std::vector<Row> rows;
    { auto c = c0(); c.gps.valid = true; c.gps.mode = 3; c.gps.ageMs = 100; rows.push_back({"gps 3D fresh", c, S_GPS_FIX, "3D", T_GOOD}); }
    { auto c = c0(); c.gps.valid = true; c.gps.mode = 2; rows.push_back({"gps 2D", c, S_GPS_FIX, "2D", T_GOOD}); }
    { auto c = c0(); c.gps.valid = true; c.gps.mode = 0; rows.push_back({"gps FIX", c, S_GPS_FIX, "FIX", T_GOOD}); }
    { auto c = c0(); c.gps.valid = true; c.gps.mode = 3; c.gps.ageMs = 60000; rows.push_back({"gps stale", c, S_GPS_FIX, "STALE", T_WARN}); }
    { auto c = c0(); rows.push_back({"gps none", c, S_GPS_FIX, "ACQ", T_OFF}); }
    { auto c = c0(); c.nodes = 12; rows.push_back({"nodes", c, S_MESH_NODES, "12", T_NEUTRAL}); }
    { auto c = c0(); c.pmuOk = true; c.hasCell = true; c.batt = 15; rows.push_back({"batt 15", c, S_BATTERY, "15%", T_WARN}); }
    { auto c = c0(); c.pmuOk = true; c.hasCell = true; c.batt = 50; c.charging = true; rows.push_back({"batt charging", c, S_BATTERY, "50%", T_GOOD}); }
    { auto c = c0(); c.pmuOk = true; c.hasCell = true; c.batt = 80; rows.push_back({"batt 80", c, S_BATTERY, "80%", T_NEUTRAL}); }
    { auto c = c0(); c.pmuOk = true; c.hasCell = false; rows.push_back({"batt no cell", c, S_BATTERY, "?", T_OFF}); }
    { auto c = c0(); c.pmuOk = false; rows.push_back({"batt no pmu", c, S_BATTERY, "?", T_OFF}); }
    { auto c = c0(); c.rec = scanr::Rec::On; rows.push_back({"rec on", c, S_REC, "STOP", T_ALERT}); }
    { auto c = c0(); c.rec = scanr::Rec::Saving; rows.push_back({"rec saving", c, S_REC, "SAVING", T_WARN}); }
    { auto c = c0(); c.rec = scanr::Rec::NoCard; rows.push_back({"rec no card", c, S_REC, "NO SD", T_WARN}); }
    { auto c = c0(); c.rec = scanr::Rec::Incomplete; rows.push_back({"rec unsaved", c, S_REC, "RECORD", T_WARN}); }
    { auto c = c0(); c.rec = scanr::Rec::Off; rows.push_back({"rec off", c, S_REC, "REC", T_OFF}); }
    { auto c = c0(); c.poi = ui::PoiStatus::Ready; rows.push_back({"poi ready", c, S_POI, "", T_NEUTRAL}); }
    { auto c = c0(); c.poi = ui::PoiStatus::Saved; rows.push_back({"poi saved", c, S_POI, ui::poiLabel(ui::PoiStatus::Saved), T_GOOD}); }
    { auto c = c0(); c.poi = ui::PoiStatus::NoFix; rows.push_back({"poi no fix", c, S_POI, ui::poiLabel(ui::PoiStatus::NoFix), T_WARN}); }
    { auto c = c0(); c.bridgeOn = true; rows.push_back({"bridge on", c, S_BRIDGE, "ON", T_ON}); }
    { auto c = c0(); c.bridgeOn = false; rows.push_back({"bridge off", c, S_BRIDGE, "OFF", T_OFF}); }
    { auto c = c0(); c.sd = ui::StorageState::Ready; rows.push_back({"sd ready", c, S_SD, "READY", T_GOOD}); }
    { auto c = c0(); c.sd = ui::StorageState::Error; rows.push_back({"sd error", c, S_SD, "ERROR", T_WARN}); }
    { auto c = c0(); c.sd = ui::StorageState::Missing; rows.push_back({"sd none", c, S_SD, "NONE", T_OFF}); }
    { auto c = c0(); c.theme = pal::TH_UMBRAVOX; rows.push_back({"title", c, S_TITLE, pal::header(pal::TH_UMBRAVOX), T_NEUTRAL}); }
    for (const Row& r : rows) {
        char text[32]; Tone tone = T_N;
        read(r.s, Ctx{&r.c, {}, nullptr}, text, sizeof text, tone);
        expect(!strcmp(text, r.text) && tone == r.tone, std::string("sources_text_and_tone: ") + r.name + " -> \"" + text + "\" tone " + std::to_string(tone));
    }
    char small[3]; Tone tone;
    scanr::ChromeState c; c.nodes = 99999;
    read(S_MESH_NODES, Ctx{&c, {}, nullptr}, small, sizeof small, tone);
    expect(!strcmp(small, "99"), "sources_text_and_tone: truncated to cap");
}

// Ink columns/rows of a colour inside a frame.
static void inkBox(const Frame& f, uint16_t ink, int& x0, int& x1, int& y0, int& y1) {
    x0 = y0 = 1 << 20; x1 = y1 = -1;
    for (int y = f.y0; y < f.y0 + f.h; ++y)
        for (int x = 0; x < W; ++x)
            if (f.at(x, y) == ink) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
}

static void text_align() {
    const scanr::ChromeState c;
    const v2draw::Assets a = noAssets();
    const int tw = scanr::textW("AB", 1);
    for (int al = AL_LEFT; al <= AL_RIGHT; ++al) {
        reset();
        const int b = mk(B_TEXT, Rect16{10, 0, 60, 16}, "AB");
        T.blocks[b].align = (Align)al;
        T.blocks[b].ink = Color{2, 0xFFFF};
        Frame f(0, 16, 0);
        scanr::S s = f.s();
        v2draw::drawBlock(s, T, b, st0(), v2data::Ctx{&c, {}, nullptr}, a);
        int x0, x1, y0, y1;
        inkBox(f, 0xFFFF, x0, x1, y0, y1);
        if (al == AL_LEFT) expect(x0 == 10, "text_align: left starts at x 10 (" + std::to_string(x0) + ")");
        if (al == AL_CENTER) expect(x0 == 10 + (60 - tw) / 2, "text_align: center at 10 + (60 - textW)/2 (" + std::to_string(x0) + ")");
        if (al == AL_RIGHT) expect(x1 == 69, "text_align: right ends at 69 (" + std::to_string(x1) + ")");
        if (al == AL_CENTER) expect(y0 == (16 - 7) / 2, "text_align: middle top row (16 - lineH)/2 (" + std::to_string(y0) + ")");
    }
    reset();
    int b = mk(B_TEXT, Rect16{10, 0, 60, 16}, "AB");
    T.blocks[b].valign = VA_BOTTOM; T.blocks[b].ink = Color{2, 0xFFFF};
    { Frame f(0, 16, 0); scanr::S s = f.s(); v2draw::drawBlock(s, T, b, st0(), v2data::Ctx{&c, {}, nullptr}, a); int x0, x1, y0, y1; inkBox(f, 0xFFFF, x0, x1, y0, y1);
      expect(y1 <= 15 && y0 >= 16 - 7, "text_align: bottom"); }
    T.blocks[b].valign = VA_TOP; T.blocks[b].textY = 5;
    { Frame f(0, 16, 0); scanr::S s = f.s(); v2draw::drawBlock(s, T, b, st0(), v2data::Ctx{&c, {}, nullptr}, a); int x0, x1, y0, y1; inkBox(f, 0xFFFF, x0, x1, y0, y1);
      expect(y0 == 5, "text_align: text_y 5 puts the top row at 5"); }
    T.blocks[b].textY = 0xFF; T.blocks[b].fit = 4; T.blocks[b].r = Rect16{10, 0, 60, 40};
    { Frame f(0, 40, 0); scanr::S s = f.s(); v2draw::drawBlock(s, T, b, st0(), v2data::Ctx{&c, {}, nullptr}, a); int x0, x1, y0, y1; inkBox(f, 0xFFFF, x0, x1, y0, y1);
      expect(x1 - x0 + 1 == scanr::textW("AB", 4) || x1 - x0 + 1 <= 52, "text_align: fit picks the largest scale that fits w-8 (" + std::to_string(x1 - x0 + 1) + ")"); }
}

static void text_clipped_to_rect() {
    const scanr::ChromeState c;
    std::vector<uint8_t> fnt = fontfix::make();
    fontpack::Font font{};
    const char* why = nullptr;
    const bool fontOk = fontpack::parse(fnt.data(), fnt.size(), font, &why);
    expect(fontOk, "text_clipped_to_rect: fixture font parses");
    bool all = true;
    for (int useFont = 0; useFont < 2; ++useFont) {
        reset();
        const int b = mk(B_TEXT, Rect16{100, 8, 30, 8}, "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");   // 31 chars
        T.blocks[b].scale = 2; T.blocks[b].align = AL_LEFT; T.blocks[b].bg = Color{0, 0};
        T.blocks[b].ulWhen = UW_ALWAYS; T.blocks[b].ulY = 7;
        v2draw::Assets a = noAssets();
        if (useFont) { T.blocks[b].font = 0; a.font[0] = &font; }
        const int windows[][4] = {{0, 32, 0, 480}, {10, 3, 0, 480}, {0, 32, 110, 120}, {12, 8, 90, 105}, {0, 9, 125, 200}};
        for (auto& w : windows) {
            const int y0 = w[0], h = w[1], lo = w[2], hi = w[3];
            std::vector<uint16_t> buf((size_t)(hi - lo) * h, 0x1234);
            scanr::S s(buf.data(), W, y0, h, lo, hi);
            v2draw::drawBlock(s, T, b, st0(), v2data::Ctx{&c, {}, nullptr}, a);
            for (int y = y0; y < y0 + h; ++y)
                for (int x = lo; x < hi; ++x)
                    if (!inRect(x, y, T.blocks[b].r) && buf[(size_t)(y - y0) * (hi - lo) + (x - lo)] != 0x1234) {
                        if (all) printf("    font %d window y%d h%d [%d,%d): pixel (%d,%d) outside\n", useFont, y0, h, lo, hi, x, y);
                        all = false;
                    }
        }
    }
    expect(all, "text_clipped_to_rect: nothing outside [100,8,30,8], 5x7 and pack font, every window");
    {   const Rect16 r{100, 8, 30, 8};
        std::vector<uint16_t> buf((size_t)W * 16, 0);
        scanr::S s(buf.data(), W, 0, 16);
        scanr::S k = v2draw::clipTo(s, r);
        scanr::box(k, 0, 0, 480, 320, 0xFFFF);
        int n = 0; for (int y = 0; y < 16; ++y) for (int x = 0; x < W; ++x) n += buf[(size_t)y * W + x] == 0xFFFF;
        expect(n == 30 * 8, "text_clipped_to_rect: clipTo narrows rows and columns (" + std::to_string(n) + ")");
        scanr::S e = v2draw::clipTo(s, Rect16{0, 100, 10, 10});
        expect(e.h == 0 || e.hi <= e.lo, "text_clipped_to_rect: disjoint -> empty");
    }
}

static void underline_when() {
    const scanr::ChromeState c;
    const v2draw::Assets a = noAssets();
    for (int when : {UW_SELECTED, UW_ON}) {
        reset();
        const int b = mk(B_TEXT, Rect16{0, 0, 60, 20}, "AB");
        T.blocks[b].ulWhen = (UnderWhen)when; T.blocks[b].ulY = 15; T.blocks[b].ulInk = Color{2, 0xF800};
        for (int on = 0; on < 2; ++on) {
            v2draw::BlockState st = st0();
            if (when == UW_SELECTED) st.selected = on; else st.on = on;
            Frame f(0, 20, 0);
            scanr::S s = f.s();
            v2draw::drawBlock(s, T, b, st, v2data::Ctx{&c, {}, nullptr}, a);
            int x0, x1, y0, y1;
            inkBox(f, 0xF800, x0, x1, y0, y1);
            const int tw = scanr::textW("AB", 1), tx = (60 - tw) / 2;
            const bool drawn = x1 >= 0;
            const bool right = drawn && x0 == tx && x1 == tx + tw - 1 && y0 == 15 && y1 == 16;
            expect(on ? right : !drawn, std::string("underline_when: ") + (when == UW_SELECTED ? "selected" : "on") + (on ? " draws label-wide 2 px" : " off draws nothing"));
        }
    }
    reset();
    const int b = mk(B_TEXT, Rect16{0, 0, 60, 20}, "AB");
    T.blocks[b].ulWhen = UW_ALWAYS; T.blocks[b].ulY = 15; T.blocks[b].ulX = 3; T.blocks[b].ulW = 24; T.blocks[b].ulInk = Color{2, 0xF800};
    Frame f(0, 20, 0); scanr::S s = f.s(); v2draw::drawBlock(s, T, b, st0(), v2data::Ctx{&c, {}, nullptr}, a);
    int x0, x1, y0, y1; inkBox(f, 0xF800, x0, x1, y0, y1);
    expect(x0 == 3 && x1 == 26, "underline_when: x/w place it from the block's rect");
}

static void button_looks() {
    const scanr::ChromeState c;
    const v2draw::Assets a = noAssets();
    reset();
    const int b = mk(B_BUTTON, Rect16{0, 0, 60, 44}, "GO");
    Block& k = T.blocks[b];
    k.bg = Color{2, 0x0001}; k.ink = Color{2, 0x0002};
    k.pressed = Look{Color{2, 0x0003}, Color{2, 0x0004}};
    k.selected = Look{Color{2, 0x0005}, Color{0, 0}};
    k.icon = IC_MENU;
    struct { bool pressed, selected; uint16_t bg, ink; const char* name; } cases[] = {
        {false, false, 0x0001, 0x0002, "normal"}, {true, false, 0x0003, 0x0004, "pressed"}, {false, true, 0x0005, 0x0002, "selected (ink kind 0 keeps the normal ink)"}};
    for (auto& cs : cases) {
        v2draw::BlockState st = st0(); st.pressed = cs.pressed; st.selected = cs.selected;
        Frame f(0, 44, 0); scanr::S s = f.s();
        v2draw::drawBlock(s, T, b, st, v2data::Ctx{&c, {}, nullptr}, a);
        bool bars = true;
        for (int y : {8, 13, 18}) for (int dy = 0; dy < 2; ++dy) for (int x = 14; x < 30; ++x) bars &= f.at(x, y + dy) == cs.ink;
        expect(f.at(1, 1) == cs.bg && f.at(59, 43) == cs.bg && bars, std::string("button_looks: ") + cs.name + " fill and the three menu bars");
        int x0, x1, y0, y1; inkBox(f, cs.ink, x0, x1, y0, y1);
        expect(y1 > 20, std::string("button_looks: ") + cs.name + " label drawn in the ink");
    }
}

static void picture_frames() {
    const scanr::ChromeState c;
    std::vector<uint8_t> bytes = artfix::make(16, 12, 2, false);
    artpack::Art art{};
    const char* why = nullptr;
    expect(artpack::parse(bytes.data(), bytes.size(), art, &why), "picture_frames: fixture parses");
    reset();
    const int b = mk(B_PICTURE, Rect16{20, 4, 16, 12});
    T.blocks[b].art = 0;
    v2draw::Assets a = noAssets(); a.art[0] = &art;
    for (int fr = 0; fr < 2; ++fr) {
        v2draw::BlockState st = st0(); st.frame = (uint8_t)fr;
        Frame f(0, 20, 0x1234); scanr::S s = f.s();
        v2draw::drawBlock(s, T, b, st, v2data::Ctx{&c, {}, nullptr}, a);
        bool same = true;
        for (int y = 0; y < 12; ++y) for (int x = 0; x < 16; ++x) same &= f.at(20 + x, 4 + y) == artfix::PAL[artfix::indexAt(x, y, fr)];
        expect(same && f.at(19, 4) == 0x1234 && f.at(36, 4) == 0x1234, "picture_frames: frame " + std::to_string(fr) + " at the rect");
    }
}

static void ring_steps() {
    expect(v2draw::turn(0, -10) == 0 && v2draw::turn(10, 0) == 256 && v2draw::turn(0, 10) == 512 && v2draw::turn(-10, 0) == 768,
           "ring_steps: turn() at the four compass points");
    bool mono = true; int prev = -1;
    for (int i = 0; i < 64; ++i) {   // a walk clockwise around a square
        int dx, dy;
        if (i < 16) { dx = i; dy = -16; } else if (i < 32) { dx = 16; dy = -16 + (i - 16) * 2; } else if (i < 48) { dx = 16 - (i - 32) * 2; dy = 16; } else { dx = -16; dy = 16 - (i - 48) * 2; }
        const int t = v2draw::turn(dx, dy);
        mono &= t >= prev && t < 1024; prev = t;
    }
    expect(mono, "ring_steps: turn() is monotonic clockwise");
    const v2theme::Rect16 a = v2draw::ringRect(2, 2), b = v2draw::ringRect(478, 318), m = v2draw::ringRect(240, 160);
    expect(a.x == 0 && a.y == 0 && a.w == 45 && a.h == 45 && b.x + b.w == 480 && b.y + b.h == 320 && m.x == 218 && m.y == 138,
           "ring_steps: ringRect clamped inside the panel");
    int prevArc = -1; bool rises = true, inside = true;
    int track0 = 0;
    for (int step = 0; step <= 16; ++step) {
        Frame f(0, 320, 0x1234); scanr::S s = f.s();
        v2draw::drawRing(s, v2draw::Ring{true, 240, 160, (uint8_t)step});
        int arc = 0, track = 0;
        for (int y = 0; y < 320; ++y) for (int x = 0; x < W; ++x) {
            const uint16_t p = f.at(x, y);
            if (p == 0x1234) continue;
            if (!inRect(x, y, m)) inside = false;
            if (p == pal::WITCH_HI) ++arc; else if (p == pal::DIM) ++track;
        }
        if (step == 0) { track0 = track; expect(arc == 0 && track > 0, "ring_steps: step 0 draws only the track"); }
        if (step == 16) expect(track == 0 && arc == track0, "ring_steps: step 16 inks the full circle");
        rises &= arc > prevArc; prevArc = arc;
    }
    expect(rises, "ring_steps: arc pixel count rises strictly with the step");
    expect(inside, "ring_steps: nothing outside ringRect");
    {   Frame f(0, 320, 0x1234); scanr::S s = f.s();
        v2draw::drawRing(s, v2draw::Ring{false, 240, 160, 8});
        bool none = true; for (uint16_t p : f.px) none &= p == 0x1234;
        expect(none, "ring_steps: an off ring draws nothing"); }
    {   Frame f(0, 320, 0x1234); scanr::S s = f.s();
        v2draw::drawRing(s, v2draw::Ring{true, 1, 1, 16});
        int n = 0; for (int y = 0; y < 45; ++y) for (int x = 0; x < 45; ++x) n += f.at(x, y) != 0x1234;
        expect(n == track0, "ring_steps: a corner ring is drawn whole, moved inside"); }
}

// ---- stage 4b: modes and para blocks ----
static bool untouched(const Frame& f) { for (uint16_t p : f.px) if (p != 0x1234) return false; return true; }
static Frame drawOne(int bi, const v2data::Ctx& d) {
    Frame f(0, 320);
    scanr::S s = f.s();
    v2draw::drawBlock(s, T, bi, st0(), d, noAssets());
    return f;
}
static void hidden_block_draws_nothing() {
    reset();
    const int on = mk(B_TEXT, {20, 20, 100, 20}, "SURE?");
    T.blocks[on].bg = Color{1, themepack::R_PANEL};
    T.blocks[on].mode = v2data::M_FILES_CONFIRM;
    const int off = mk(B_TEXT, {20, 60, 100, 20}, "LIST");
    T.blocks[off].bg = Color{1, themepack::R_PANEL};
    T.blocks[off].mode = v2data::M_FILES_CONFIRM; T.blocks[off].modeNot = true;
    const int grp = mk(B_GROUP, {200, 20, 200, 100});
    T.blocks[grp].mode = v2data::M_FILES_CONFIRM;
    const int child = mk(B_TEXT, {210, 30, 100, 20}, "CHILD");   // no mode of its own
    T.blocks[child].bg = Color{1, themepack::R_PANEL}; T.blocks[child].group = (int16_t)grp;
    const int lst = mk(B_LIST, {20, 140, 200, 88});
    T.blocks[lst].bg = Color{1, themepack::R_PANEL}; T.blocks[lst].source = v2data::S_FILE_ROWS; T.blocks[lst].rowH = 44;
    T.blocks[lst].mode = v2data::M_FILES_CONFIRM;
    flsr::FilesScene sc = v2omf::files(v2omf::F_LIST3);
    v2data::Ctx d{}; d.sc.files = &sc;
    const bool hidden = untouched(drawOne(on, d)) && !untouched(drawOne(off, d)) && untouched(drawOne(child, d)) && untouched(drawOne(lst, d));
    sc.confirm = true;
    const bool shown = !untouched(drawOne(on, d)) && untouched(drawOne(off, d)) && !untouched(drawOne(child, d)) && !untouched(drawOne(lst, d));
    v2data::Ctx none{};
    expect(hidden && shown && untouched(drawOne(on, none)) && !untouched(drawOne(off, none)),
           "hidden_block_draws_nothing: a when block off its mode (or under a hidden group) leaves its rect untouched; !mode the reverse; no scene: off");
}
// A para's align (Task 7): each line on its own, between text_x margins; centre as x + (inner - tw) / 2.
static void para_align() {
    reset();
    const int bi = mk(B_PARA, {9, 74, 463, 24});
    Block& b = T.blocks[bi];
    b.source = v2data::S_FILE_CNAME; b.para.lineH = 12; b.para.lines = 2; b.para.textX = 6;
    flsr::FilesScene sc = v2omf::files(v2omf::F_CONFIRM64);
    sc.confirmName = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAXYZ";   // 75 + 3: two lines
    v2data::Ctx d{}; d.sc.files = &sc;
    bool ok = true;
    for (int a = 0; a < 3; ++a) {
        b.align = (Align)a;
        const Frame got = drawOne(bi, d);
        Frame want(0, 320);
        scanr::S s = want.s();
        const char* lines[2] = {"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", "XYZ"};   // v1's first buffer keeps 63
        for (int k = 0; k < 2; ++k) {
            const int tw = scanr::textW(lines[k], 1), inner = 463 - 12;
            const int x = 15 + (a == AL_RIGHT ? inner - tw : a == AL_CENTER ? (inner - tw) / 2 : 0);
            scanr::txt(s, x, 74 + 12 * k, lines[k], 1, pal::TEXT);
        }
        if (got.px != want.px) { ok = false; int n = 0, fx = -1, fy = -1; for (int i = 0; i < (int)got.px.size(); ++i) if (got.px[i] != want.px[i]) { if (!n) { fx = i % W; fy = i / W; } ++n; } printf("    align %d: %d px differ, first (%d,%d)\n", a, n, fx, fy); }
    }
    expect(ok, "para_align: left, centre and right place each line on its own between the text_x margins");
}
static void para_page() {
    reset();
    const int bi = mk(B_PARA, {8, 76, 464, 232});
    Block& b = T.blocks[bi];
    b.source = v2data::S_OMEN_DETAIL; b.scale = 2; b.para.lineH = 18; b.para.lines = 8; b.para.textX = 4;
    b.align = AL_LEFT;   // the loader's default for a para (mk gives a text block's centre)
    std::string text;
    for (int i = 1; i <= 20; ++i) { char l[16]; snprintf(l, sizeof l, "LINE %02d\n", i); text += l; }
    bool ok = true, below = true;
    for (int page = 0; page < 3; ++page) {
        omnr::OmenScene sc = v2omf::omens(v2omf::O_LIST3);
        sc.detail = text.c_str(); sc.detailPage = page;
        v2data::Ctx d{}; d.sc.omens = &sc; d.paraLines = 8;
        const Frame got = drawOne(bi, d);
        Frame want(0, 320);
        scanr::S s = want.s();
        omnr::detailLines(sc.detail, 38, page * 8, 8, &s, 12, 76, 2);   // v1's splitter and placement
        ok &= got.px == want.px;
        for (int y = 76 + 8 * 18; y < 320; ++y) for (int x = 0; x < W; ++x) below &= got.at(x, y) == 0x1234;
    }
    // The fixture's long detail (14 lines at 38 columns, breaks at spaces): page 2 is lines 9-14.
    omnr::OmenScene p2 = v2omf::omens(v2omf::O_DETAIL_P2);
    v2data::Ctx d{}; d.sc.omens = &p2; d.paraLines = 8;
    Frame want(0, 320);
    scanr::S s = want.s();
    omnr::detailLines(p2.detail, 38, 8, 8, &s, 12, 76, 2);
    ok &= drawOne(bi, d).px == want.px;
    expect(ok && below, "para_page: page 2 draws lines 9-16 (v1 omnr::detailLines' lines and places), nothing below `lines`");
}

// Stage 5, Task 4: the map block, para fit, the 16-bit modes.
static Frame mapRef(const domr::DomainScene& sc, const Rect16& r) {   // v1: drawMap into a panel, clipped to the rect (what the block must equal)
    Frame f(0, 320);
    scanr::S s = f.s();
    scanr::S c = v2draw::clipTo(s, r);
    domr::drawMap(c, uieng::Rect{r.x, r.y, r.w, r.h}, sc);
    return f;
}
static void map_block_equals_v1() {
    const uieng::DomainLayout L = uieng::domain(480, 320);
    const Rect16 r = {(int16_t)L.map.x, (int16_t)L.map.y, (int16_t)L.map.w, (int16_t)L.map.h};
    bool ok = true, strips = true;
    for (int th = 0; th < 10; ++th) {
        pal::setTheme((uint8_t)th);
        for (int variant = 0; variant < 3; ++variant) {
            reset();
            const int bi = mk(B_MAP, r);
            T.blocks[bi].map = {Color{1, themepack::R_PANEL}, Color{1, themepack::R_EDGE}, Color{1, themepack::R_GRID},
                                Color{1, themepack::R_EDGELIT}, Color{1, themepack::R_TEXT}, Color{1, themepack::R_DIM}};   // the loader's defaults
            domr::DomainScene sc = domfix::demo((uint8_t)th, true);
            if (variant == 1) { sc.gps = {}; sc.nDots = 0; sc.nTrack = 0; sc.plotTotal = 0; sc.plotShown = 0; }   // no fix, no fixes yet
            if (variant == 2) sc.rangeM = 1000;
            v2data::Ctx d{}; d.sc.domain = &sc;
            const Frame got = drawOne(bi, d);
            Frame v1(0, 320);   // v1's whole Domain screen
            { scanr::S s = v1.s(); domr::composeStrip(s, 480, 320, sc); }
            int bad = 0;
            for (int y = r.y; y < r.y + r.h; ++y) for (int x = r.x; x < r.x + r.w; ++x) bad += got.at(x, y) != v1.at(x, y);
            if (bad) printf("    theme %d variant %d: %d px differ from v1 composeStrip\n", th, variant, bad);
            ok &= bad == 0;
            Frame sl(0, 320);   // the block through 16-line strips (some cut the rect) equals the whole frame
            for (int y = 0; y < 320; y += 16) {
                Frame band(y, 16);
                scanr::S s = band.s();
                v2draw::drawBlock(s, T, bi, st0(), d, noAssets());
                memcpy(&sl.px[(size_t)y * W], band.px.data(), band.px.size() * 2);
            }
            strips &= sl.px == got.px;
        }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    reset();
    const int bi = mk(B_MAP, r);
    expect(ok, "map_block_equals_v1: with the loader's default inks, the map area equals v1 composeStrip's Domain map on all 10 palettes and 3 fixtures");
    expect(strips, "map_block_equals_v1: drawn in 16-line strips it equals the whole-frame draw");
    expect(untouched(drawOne(bi, v2data::Ctx{})), "map_block_equals_v1: no Domain scene draws nothing");
}
// One ink role changed: only that role's pixels change.
static void map_block_inks() {
    const uieng::DomainLayout L = uieng::domain(480, 320);
    const Rect16 r = {(int16_t)L.map.x, (int16_t)L.map.y, (int16_t)L.map.w, (int16_t)L.map.h};
    pal::setTheme(pal::TH_UMBRAVOX);
    domr::DomainScene sc = domfix::demo(pal::TH_UMBRAVOX, true);
    v2data::Ctx d{}; d.sc.domain = &sc;
    const domr::MapInks v1 = domr::MapInks::v1();
    const uint16_t roleCol[6] = {v1.panel, v1.edge, v1.grid, v1.ring, v1.text, v1.dim};
    const uint16_t mine = 0xF81F;   // magenta: no palette colour
    bool ok = true;
    for (int role = 0; role < 6; ++role) {
        reset();
        const int bi = mk(B_MAP, r);
        Color* c[6] = {&T.blocks[bi].map.panel, &T.blocks[bi].map.edge, &T.blocks[bi].map.grid, &T.blocks[bi].map.ring, &T.blocks[bi].map.text, &T.blocks[bi].map.dim};
        const themepack::Role ids[6] = {themepack::R_PANEL, themepack::R_EDGE, themepack::R_GRID, themepack::R_EDGELIT, themepack::R_TEXT, themepack::R_DIM};
        for (int i = 0; i < 6; ++i) *c[i] = Color{1, (uint16_t)ids[i]};
        const Frame base = drawOne(bi, d);
        *c[role] = Color{2, mine};
        const Frame got = drawOne(bi, d);
        int changed = 0; bool only = true;
        for (size_t i = 0; i < got.px.size(); ++i) {
            if (got.px[i] != base.px[i]) { ++changed; only &= base.px[i] == roleCol[role] && got.px[i] == mine; }
        }
        if (!changed || !only) printf("    role %d: %d px changed, only-that-role %d\n", role, changed, (int)only);
        ok &= changed > 0 && only;
    }
    expect(ok, "map_block_inks: a non-default ink changes only pixels drawn in that role's colour (panel, edge, grid, ring, text, dim)");
}
static void map_block_moved() {
    domr::DomainScene sc = domfix::demo(pal::TH_UMBRAVOX, true);
    const Rect16 rs[2] = {{20, 60, 200, 150}, {300, 90, 120, 100}};
    bool inside = true, same = true;
    for (const Rect16& r : rs) {
        reset();
        const int bi = mk(B_MAP, r);
        v2data::Ctx d{}; d.sc.domain = &sc;
        const Frame got = drawOne(bi, d);
        for (int y = 0; y < 320; ++y) for (int x = 0; x < W; ++x) if (!inRect(x, y, r) && got.at(x, y) != 0x1234) inside = false;
        same &= got.px == mapRef(sc, r).px;
        const bool lattice = got.at(r.x + 8 - r.x % 8 + 8, r.y + 8 - r.y % 8 + 8) != 0x1234;   // an absolute 8-px lattice point inside the rect
        same &= lattice;
    }
    expect(inside && same, "map_block_moved: at other legal rects the drawing stays inside the rect and equals drawMap there (absolute lattice kept)");
}
static void para_fit() {
    reset();
    const int bi = mk(B_PARA, {8, 60, 300, 40});
    Block& b = T.blocks[bi];
    b.source = v2data::S_MESH_HELP; b.scale = 2; b.para.lineH = 18; b.para.lines = 1; b.para.textX = 4; b.align = AL_LEFT;
    mshr::MeshScene sc = mshfix::demo(pal::TH_UMBRAVOX, true);
    sc.page = uieng::MESH_NETWORK_PAGE;
    v2data::Ctx d{}; d.sc.mesh = &sc;
    mshr::PageText pt; mshr::pageText(sc, pt);
    const char* line = pt.help;   // 45 chars: wider than 292 px at scale 2
    const int want = scanr::fitScale(line, 300 - 2 * 4, 2);
    const Frame plain = drawOne(bi, d);
    b.para.fit = true;
    const Frame fit = drawOne(bi, d);
    const Rect16 clip = {8, 60, 300, 40};
    Frame ref(0, 320), ref2(0, 320);
    { scanr::S s = ref.s(); scanr::S c = v2draw::clipTo(s, clip); scanr::txt(c, 12, 60, line, want, pal::TEXT); }
    { scanr::S s = ref2.s(); scanr::S c = v2draw::clipTo(s, clip); scanr::txt(c, 12, 60, line, 2, pal::TEXT); }
    expect(want == 1 && fit.px == ref.px && plain.px == ref2.px && fit.px != plain.px,
           "para_fit: with fit a line is drawn at scanr::fitScale(line, w - 2*text_x, scale) (1 here); without it at scale 2 as in 4b");
}
static void mode16() {
    reset();
    const int on = mk(B_TEXT, {20, 20, 100, 20}, "PAIR");
    T.blocks[on].bg = Color{1, themepack::R_PANEL};
    T.blocks[on].mode = v2data::M_MESH_PAIRING;   // the 11th mode (bit 10)
    const int off = mk(B_TEXT, {20, 60, 100, 20}, "IDLE");
    T.blocks[off].bg = Color{1, themepack::R_PANEL};
    T.blocks[off].mode = v2data::M_MESH_PAIRING; T.blocks[off].modeNot = true;
    mshr::MeshScene sc = mshfix::demo(pal::TH_UMBRAVOX);
    v2data::Ctx d{}; d.sc.mesh = &sc;
    const bool idle = untouched(drawOne(on, d)) && !untouched(drawOne(off, d));
    const uint64_t b0 = v2draw::modeBits(d);
    sc.enrollSecs = 30;
    const bool paired = !untouched(drawOne(on, d)) && untouched(drawOne(off, d));
    const uint64_t b1 = v2draw::modeBits(d);
    expect(idle && paired && !(b0 >> v2data::M_MESH_PAIRING & 1u) && (b1 >> v2data::M_MESH_PAIRING & 1u) && v2data::M_MESH_PAIRING > 8,
           "mode16: a block on the 11th mode (mesh.pairing, bit 10) shows and hides with it");
}

// Stage 6a (plan decision 6): the mode mask is 64 bits: a block on mode index 40 shows and hides with bit 40.
static void mode64() {
    static_assert(sizeof(decltype(v2draw::modeBits(std::declval<const v2data::Ctx&>()))) == 8, "modeBits is a 64-bit mask");
    reset();
    const int on = mk(B_TEXT, {20, 20, 100, 20}, "ON");
    T.blocks[on].mode = 40;
    const int off = mk(B_TEXT, {20, 60, 100, 20}, "OFF");
    T.blocks[off].mode = 40; T.blocks[off].modeNot = true;
    const uint64_t with = 1ull | 1ull << 40, without = 1ull;
    expect(v2draw::shownUnder(T, on, with) && !v2draw::shownUnder(T, on, without) &&
           !v2draw::shownUnder(T, off, with) && v2draw::shownUnder(T, off, without) && v2data::M_N <= 64,
           "mode64: a block on mode index 40 shows and hides with bit 40");
}

// ---- stage 6a Task 3: Menu and Detail sources, modes, projections ----

// The Detail source of a DetailText field, by source (the sources' contract: each reads its one field).
static const char* detailField(v2data::Src s, const detr::DetailText& t) {
    using namespace v2data;
    switch (s) {
    case S_DETAIL_NAME: return t.name; case S_DETAIL_ADDR: return t.addr; case S_DETAIL_BAND: return t.band;
    case S_DETAIL_RSSI: return t.rssi; case S_DETAIL_PAGE: return t.page; case S_DETAIL_AUTH: return t.auth;
    case S_DETAIL_CIPHER: return t.cipher; case S_DETAIL_WHERE0: return t.where0; case S_DETAIL_WHERE1: return t.where1;
    case S_DETAIL_SEEN: return t.seen; case S_DETAIL_THREAT: return t.threat; case S_DETAIL_WHY: return t.why;
    case S_DETAIL_CHEAD: return t.cHead; case S_DETAIL_CRANGE: return t.cRange; case S_DETAIL_CDROPS: return t.cDrops;
    default:
        if (s >= S_DETAIL_FACT0 && s <= S_DETAIL_FACT6) return t.fact[s - S_DETAIL_FACT0];
        if (s >= S_DETAIL_C0L0 && s <= S_DETAIL_C1L2) return t.client[(s - S_DETAIL_C0L0) / 3][(s - S_DETAIL_C0L0) % 3];
        return "";
    }
}
// v1's ink for a Detail line, as a tone (detail_render.h composeStrip): auth and cipher AMBER when open (warn); the threat by
// confidence (confInk: RED alert, AMBER warn, WITCH good); the queue-drop line AMBER when anything dropped (warn), else DIM
// (off). Every other line has one fixed ink (its block's). GONE draws none of them: neutral.
static v2theme::Tone detailToneWant(v2data::Src s, const detr::DetailScene& sc) {
    using namespace v2data;
    if (!sc.valid) return T_NEUTRAL;
    if (s == S_DETAIL_AUTH || s == S_DETAIL_CIPHER) return sc.authOpen ? T_WARN : T_NEUTRAL;
    if (s == S_DETAIL_THREAT) return !(sc.threat && sc.threat[0]) ? T_NEUTRAL : sc.conf >= 2 ? T_ALERT : sc.conf == 1 ? T_WARN : T_GOOD;
    if (s == S_DETAIL_WHERE1) return sc.located ? T_NEUTRAL : T_OFF;   // v1: the GPS hint is DIM, coordinates TEXT
    if (s == S_DETAIL_CDROPS) return sc.clients.drops || sc.clients.evictions ? T_WARN : T_OFF;
    return T_NEUTRAL;
}
static uint64_t bit(v2data::Mode m) { return 1ull << m; }
// The Detail modes each fixture state must have on (and no other Detail or Menu mode).
static uint64_t detailModesWant(v2mdx::DetailState st) {
    using namespace v2data; using namespace v2mdx;
    const uint64_t P0 = bit(M_DETAIL_PAGE0), P1 = bit(M_DETAIL_PAGE1), LOC = bit(M_DETAIL_LOCATED);
    // The clients page: both arrows are on whenever it shows (v1 draws and gates both: layout_engine.h detailHits,
    // detail_render.h composeStrip; ruling 15). client0 / client1: that card exists (v1 frames card i only for i < count).
    const uint64_t P2 = bit(M_DETAIL_PAGE2) | bit(M_DETAIL_C_PREV) | bit(M_DETAIL_C_NEXT);
    const uint64_t ONE = bit(M_DETAIL_CLIENT0), TWO = ONE | bit(M_DETAIL_CLIENT1);
    switch (st) {
    case DT_WIFI_P0: return P0 | LOC;
    case DT_WIFI_P1: return P1 | LOC;
    case DT_WIFI_P2: return P2 | LOC | TWO;                  // 1-2 of 2
    case DT_BLE_P0: return P0 | bit(M_DETAIL_BLE);
    case DT_BLE_P1: return P1 | bit(M_DETAIL_BLE);
    case DT_GONE: case DT_GONE_P2: return bit(M_DETAIL_GONE);
    case DT_OPEN: case DT_THREAT_MED: case DT_THREAT_LOW: case DT_THREAT_NONE: case DT_HIST0: case DT_HIST28:
    case DT_LONG_SSID: case DT_HIDDEN: return P0 | LOC;
    case DT_UNLOCATED: return P0;
    case DT_C_UNAVAIL: return P2 | LOC | bit(M_DETAIL_C_UNAVAIL);
    case DT_C_NONE: return P2 | LOC | bit(M_DETAIL_C_NONE);
    case DT_C_ONE: return P2 | LOC | ONE;
    case DT_C_PAGED: return P2 | LOC | TWO;                  // 3-4 of 5
    case DT_C_LAST: return P2 | LOC | ONE;                   // 5 of 5: one card
    case DT_DROPS: return P2 | LOC | TWO | bit(M_DETAIL_C_DROPS);
    case DT_FACT_LONG: return P1 | LOC;
    case DT_C_3DIGIT: return P2 | LOC | TWO;                 // 121-122 of 123
    case DT_LONGEST: return P2 | LOC | TWO | bit(M_DETAIL_C_DROPS);   // 65533-65534 of 65535
    default: return 0;
    }
}
static uint64_t menuDetailBits(uint64_t bits) {
    uint64_t m = 0;
    for (int i = v2data::M_MENU_BRAND; i <= v2data::M_DETAIL_CLIENT1; ++i) m |= 1ull << i;
    return bits & m;
}

static void detail_sources_per_state() {
    using namespace v2data;
    for (int k = 0; k < v2mdx::DT_N; ++k) {
        const v2mdx::DetailState st = (v2mdx::DetailState)k;
        const detr::DetailScene sc = v2mdx::detail(st, pal::TH_UMBRAVOX);
        detr::DetailText want; detr::detailText(sc, want);
        Ctx withText{}; withText.sc.detail = &sc; withText.dtext = &want;   // the runner's text
        Ctx local{}; local.sc.detail = &sc;                                  // no text: the sources format it
        bool text = true, tone = true;
        std::string bad;
        for (int s = S_DETAIL_NAME; s <= S_DETAIL_C1L2; ++s) {
            for (const Ctx* d : {&withText, &local}) {
                char got[160]; Tone t = T_N;
                read((Src)s, *d, got, sizeof got, t);
                if (strcmp(got, detailField((Src)s, want))) { text = false; bad += std::string(" ") + srcName((Src)s) + "=\"" + got + "\""; }
                if (t != detailToneWant((Src)s, sc)) { tone = false; bad += std::string(" tone:") + srcName((Src)s); }
            }
        }
        const uint64_t bits = v2draw::modeBits(withText), lbits = v2draw::modeBits(local);
        const std::string n = std::string("detail_sources_per_state ") + v2mdx::detailName(st);
        expect(text, n + ": every source equals detailText" + bad);
        expect(tone, n + ": tones are v1's inks");
        expect(menuDetailBits(bits) == detailModesWant(st) && bits == lbits, n + ": exactly its modes are on");
        const uint64_t pages = bits & (bit(M_DETAIL_PAGE0) | bit(M_DETAIL_PAGE1) | bit(M_DETAIL_PAGE2));
        expect(sc.valid ? (pages && !(pages & (pages - 1))) : menuDetailBits(bits) == bit(M_DETAIL_GONE),
               n + (sc.valid ? ": exactly one page mode" : ": gone, and nothing else"));
    }
    // Spot values, so an empty detailText cannot pass the loop above.
    const detr::DetailScene p0 = v2mdx::detail(v2mdx::DT_WIFI_P0, pal::TH_UMBRAVOX);
    Ctx d{}; d.sc.detail = &p0;
    char got[160]; Tone t;
    read(S_DETAIL_NAME, d, got, sizeof got, t); const bool name = !strcmp(got, "FLOCK-CAM");
    read(S_DETAIL_THREAT, d, got, sizeof got, t); const bool threat = !strcmp(got, "FLOCK / HIGH") && t == T_ALERT;
    read(S_DETAIL_FACT1, d, got, sizeof got, t); const bool fact = !strcmp(got, "OBSERVATIONS 412");
    read(S_DETAIL_C1L2, d, got, sizeof got, t); const bool client = !strcmp(got, "CH6 LOCAL MAC / VENDOR UNKNOWN");
    read(S_DETAIL_CRANGE, d, got, sizeof got, t); const bool range = !strcmp(got, "1-2 / 2 OBSERVED");
    read(S_DETAIL_CDROPS, d, got, sizeof got, t); const bool drops = !strcmp(got, "QDROP 0 / EVICT 0") && t == T_OFF;
    expect(name && threat && fact && client && range && drops, "detail_sources_per_state: spot values (name, threat, fact, client line, range, drops)");
    // No Detail scene: every Detail source reads empty and neutral, and no Detail mode is on.
    Ctx none{};
    bool empty = true;
    for (int s = S_DETAIL_NAME; s <= S_DETAIL_C1L2; ++s) { read((Src)s, none, got, sizeof got, t); empty = empty && !got[0] && t == T_NEUTRAL; }
    expect(empty && menuDetailBits(v2draw::modeBits(none)) == 0, "detail_sources_per_state: no scene: empty, neutral, no mode");
    // A small cap cuts the text and terminates it (no overrun).
    read(S_DETAIL_FACT1, d, got, 5, t);
    expect(!strcmp(got, "OBSE"), "detail_sources_per_state: a 5-byte cap holds 4 chars");
}

static void menu_modes() {
    using namespace v2data;
    for (int k = 0; k < v2mdx::MN_N; ++k) {
        const menr::MenuScene sc = v2mdx::menu((v2mdx::MenuState)k, pal::TH_UMBRAVOX);
        Ctx d{}; d.sc.menu = &sc;
        const uint64_t want = sc.plain ? bit(M_MENU_PLAIN) : bit(M_MENU_BRAND);
        expect(menuDetailBits(v2draw::modeBits(d)) == want,
               std::string("menu_modes ") + v2mdx::menuName((v2mdx::MenuState)k) + ": exactly " + (sc.plain ? "labels.plain" : "labels.brand") + " is on");
    }
    Ctx none{};
    const detr::DetailScene p0 = v2mdx::detail(v2mdx::DT_WIFI_P0);
    Ctx det{}; det.sc.detail = &p0;
    const uint64_t labels = bit(M_MENU_BRAND) | bit(M_MENU_PLAIN);
    expect(!(v2draw::modeBits(none) & labels) && !(v2draw::modeBits(det) & labels), "menu_modes: no Menu scene: neither label mode");
}

// Review Focus 4: the longest real strings reach the sources whole (no DetailText array cuts them; the drawer clips).
static void detail_longest_strings() {
    using namespace v2data;
    auto rd = [](v2mdx::DetailState st, Src s) {
        static detr::DetailScene sc; sc = v2mdx::detail(st, pal::TH_UMBRAVOX);
        Ctx d{}; d.sc.detail = &sc;
        static char got[160]; Tone t;
        read(s, d, got, sizeof got, t);
        return std::string(got);
    };
    expect(rd(v2mdx::DT_LONG_SSID, S_DETAIL_NAME) == v2mdx::longSsid() && strlen(v2mdx::longSsid()) == 32, "detail_longest_strings: a 32-char SSID whole");
    expect(rd(v2mdx::DT_HIDDEN, S_DETAIL_NAME) == "<HIDDEN>", "detail_longest_strings: a hidden SSID reads <HIDDEN>");
    expect(rd(v2mdx::DT_FACT_LONG, S_DETAIL_FACT3) == v2mdx::longFact() && strlen(v2mdx::longFact()) == 95,
           "detail_longest_strings: a 95-char fact line (longer than v1's clip) whole: the clip is the drawer's");
    expect(rd(v2mdx::DT_C_3DIGIT, S_DETAIL_CRANGE) == "121-122 / 123 OBSERVED", "detail_longest_strings: a 3-digit client count");
    const v2mdx::DetailState L = v2mdx::DT_LONGEST;
    expect(rd(L, S_DETAIL_NAME) == v2mdx::longSsid(), "detail_longest_strings: longest: name");
    expect(rd(L, S_DETAIL_AUTH) == std::string("AUTH ") + v2mdx::longAuth() && strlen(v2mdx::longAuth()) == 111, "detail_longest_strings: longest: auth (111 chars)");
    expect(rd(L, S_DETAIL_CIPHER) == "CIPHER CCMP TKIP GCMP-256 WEP4", "detail_longest_strings: longest: cipher (23 chars)");
    expect(rd(L, S_DETAIL_THREAT) == "ABCDEFGHIJKLMNOPQRSTUVWXYZ-THREA / HIGH", "detail_longest_strings: longest: threat (32 + level)");
    expect(rd(L, S_DETAIL_WHY) == "OUI+SSID+PROBE+NAME+SEQ+TIMING+X", "detail_longest_strings: longest: why (32)");
    expect(rd(L, S_DETAIL_SEEN) == "FIRST 1234567 AGO / LAST 7654321 AGO", "detail_longest_strings: longest: seen (7-char ages)");
    expect(rd(L, S_DETAIL_WHERE0) == "HEARD HERE / BEST -100 dBm" && rd(L, S_DETAIL_WHERE1) == "-180.0000000, -180.0000000",
           "detail_longest_strings: longest: where0/where1");
    expect(rd(L, S_DETAIL_RSSI) == "-100 dBm" && rd(L, S_DETAIL_BAND) == "5GHZ CH165" && rd(L, S_DETAIL_ADDR) == "BSSID AA:BB:CC:DD:EE:FF",
           "detail_longest_strings: longest: rssi, band, addr");
    expect(rd(L, S_DETAIL_FACT3) == v2mdx::longFact(), "detail_longest_strings: longest: fact");
    expect(rd(L, S_DETAIL_C0L2) == v2mdx::longClient() && rd(L, S_DETAIL_C1L2) == v2mdx::longClient() && strlen(v2mdx::longClient()) == 79,
           "detail_longest_strings: longest: client lines (79 chars)");
    expect(rd(L, S_DETAIL_CRANGE) == "65533-65534 / 65535 OBSERVED", "detail_longest_strings: longest: range");
    expect(rd(L, S_DETAIL_CDROPS) == "QDROP 4294967295 / EVICT 4294967295", "detail_longest_strings: longest: drops (2^32-1)");
}

// ---- stage 6b Task 4: Attune's sources and modes ----
static Tone attuneInkTone(settingsctl::Ink k) {
    return k == settingsctl::INK_AMBER ? T_WARN : k == settingsctl::INK_GREEN ? T_GOOD : k == settingsctl::INK_DIM ? T_OFF : T_NEUTRAL;
}
static std::string readS(v2data::Src s, const v2data::Ctx& d, Tone& t) {
    char got[160]; t = T_N;
    v2data::read(s, d, got, sizeof got, t);
    return got;
}
static const uint64_t ATTUNE_MODES = [] { uint64_t m = 0; for (int i = v2data::M_ATTUNE_CARDS; i <= v2data::M_ATTUNE_C3_LIVE; ++i) m |= 1ull << i; return m; }();

static void attune_sources_per_state() {
    using namespace v2data;
    for (const v2sf::Named& st : v2sf::states()) {
        const atnr::AttuneScene sc = v2sf::scene(st.d);
        settingsctl::Text want; settingsctl::text(st.d, want);
        Ctx withText{}; withText.sc.attune = &sc; withText.stext = &want;   // the runner's text
        Ctx local{}; local.sc.attune = &sc;                                  // no text: the sources format it
        bool text = true, tone = true;
        std::string bad;
        for (const Ctx* d : {&withText, &local}) {
            for (int k = 0; k < 4; ++k) {
                Tone t0, t1, t2;
                const std::string a = readS((Src)(S_ATTUNE_C0_TITLE + 3 * k), *d, t0), b = readS((Src)(S_ATTUNE_C0_VALUE + 3 * k), *d, t1),
                                  c = readS((Src)(S_ATTUNE_C0_HINT + 3 * k), *d, t2);
                if (a != want.title[k] || b != want.value[k] || c != want.hint[k]) { text = false; bad += " card" + std::to_string(k); }
                const Tone wantV = want.id[k] < 0 ? T_NEUTRAL : attuneInkTone(want.ink[k]);
                if (t0 != T_NEUTRAL || t2 != T_NEUTRAL || t1 != wantV) { tone = false; bad += " tone:card" + std::to_string(k); }
            }
            Tone t0, t1, t2, t3;
            const std::string a = readS(S_ATTUNE_ED_TITLE, *d, t0), b = readS(S_ATTUNE_ED_VALUE, *d, t1), c = readS(S_ATTUNE_ED_HINT, *d, t2),
                              n = readS(S_ATTUNE_ED_NOTE, *d, t3);
            const bool ed = settingsctl::validEditor(st.d.view.editor);
            if (a != want.edTitle || b != want.edValue || c != want.edHint || n != (ed ? settingsctl::EDITOR_NOTE : "")) { text = false; bad += " editor"; }
            if (t0 != T_NEUTRAL || t1 != T_NEUTRAL || t2 != T_NEUTRAL || t3 != T_NEUTRAL) { tone = false; bad += " tone:editor"; }
        }
        const std::string n = "attune_sources_per_state " + st.name;
        expect(text, n + ": every source equals settingsctl::text" + bad);
        expect(tone, n + ": tones are v1's inks");
    }
    // Spot values, so an empty Text cannot pass the loop above.
    auto rd = [](const char* name, Src s) {
        for (const v2sf::Named& st : v2sf::states()) if (st.name == name) {
            static atnr::AttuneScene sc; sc = v2sf::scene(st.d);
            Ctx d{}; d.sc.attune = &sc; Tone t; return readS(s, d, t);
        }
        return std::string("<no such state>");
    };
    expect(rd("tab0", S_ATTUNE_C0_TITLE) == "DISCOVERY" && rd("tab0", S_ATTUNE_C0_VALUE) == "PASSIVE", "attune_sources_per_state: spot: DISCOVERY / PASSIVE");
    expect(rd("tab1", S_ATTUNE_C2_TITLE).empty() && rd("tab1", S_ATTUNE_C2_VALUE).empty(), "attune_sources_per_state: spot: RECORDING's third slot is empty");
    expect(!rd("editor1", S_ATTUNE_ED_VALUE).empty() && rd("editor1", S_ATTUNE_ED_NOTE) == settingsctl::EDITOR_NOTE,
           "attune_sources_per_state: spot: an editor has a value and the v1 note");
    Ctx none{}; bool empty = true; Tone t;
    for (int s = S_ATTUNE_C0_TITLE; s <= S_ATTUNE_ED_NOTE; ++s) empty = empty && readS((Src)s, none, t).empty() && t == T_NEUTRAL;
    expect(empty && (v2draw::modeBits(none) & ATTUNE_MODES) == 0, "attune_sources_per_state: no scene: empty, neutral, no mode");
    char got[160]; Tone t5;
    const atnr::AttuneScene sc0 = v2sf::scene(v2sf::states()[0].d);
    Ctx d0{}; d0.sc.attune = &sc0;
    v2data::read(S_ATTUNE_C0_TITLE, d0, got, 5, t5);
    expect(!strcmp(got, "DISC"), "attune_sources_per_state: a 5-byte cap holds 4 chars");
}

static void attune_modes_per_state() {
    using namespace v2data;
    for (const v2sf::Named& st : v2sf::states()) {
        const atnr::AttuneScene sc = v2sf::scene(st.d);
        settingsctl::Text want; settingsctl::text(st.d, want);
        Ctx withText{}; withText.sc.attune = &sc; withText.stext = &want;
        Ctx local{}; local.sc.attune = &sc;
        const uint64_t bits = v2draw::modeBits(withText) & ATTUNE_MODES, lbits = v2draw::modeBits(local) & ATTUNE_MODES;
        const bool ed = settingsctl::validEditor(st.d.view.editor);
        const int tab = std::max(0, std::min(settingsctl::TABS - 1, st.d.view.tab));
        const std::string n = "attune_modes_per_state " + st.name;
        const bool cards = bits & (1ull << M_ATTUNE_CARDS), editor = bits & (1ull << M_ATTUNE_EDITOR);
        expect(cards != editor && editor == ed && bits == lbits, n + ": exactly one of attune.cards / attune.editor (editor iff a valid editor)");
        bool slots = true;
        for (int k = 0; k < 4; ++k) {
            const int id = settingsctl::cardId(tab, k);
            const bool on = bits & (1ull << (M_ATTUNE_C0_ON + k)), live = bits & (1ull << (M_ATTUNE_C0_LIVE + k));
            if (ed) { if (on || live) slots = false; }                              // the editor view: every card mode is off
            else if (on != (id >= 0) || live != (id >= 0 && settingsctl::live(id))) slots = false;
            if (id != want.id[k]) slots = false;                                     // the text's slots are the modes' slots
        }
        expect(slots, n + ": .on iff the slot has a card, .live iff live(id), all off in the editor view");
        // viewOf holds: at most one view on, and a card mode that is on has the view that is on.
        bool views = true;
        for (int m = M_ATTUNE_CARDS; m <= M_ATTUNE_C3_LIVE; ++m) {
            const Mode v = viewOf((Mode)m);
            if (!(bits & (1ull << m))) continue;
            if (v == M_NONE || !(bits & (1ull << v))) views = false;
        }
        expect(views, n + ": viewOf holds (every mode that is on lives in the view that is on)");
    }
}

// Review Focus 5 (Attune half): the longest real strings reach the sources whole.
static void attune_longest_strings() {
    using namespace v2data;
    auto rd = [](const char* name, Src s) {
        for (const v2sf::Named& st : v2sf::states()) if (st.name == name) {
            static atnr::AttuneScene sc; sc = v2sf::scene(st.d);
            Ctx d{}; d.sc.attune = &sc; Tone t; return readS(s, d, t);
        }
        return std::string("<no such state>");
    };
    expect(strlen(v2sf::longBle()) == 23 && strlen(v2sf::longPcap()) == 23, "attune_longest_strings: the fixture strings are 23 chars");
    expect(rd("longest_ble", S_ATTUNE_C0_HINT) == v2sf::longBle(), "attune_longest_strings: a 23-char BLE name is the BRIDGE hint, whole");
    expect(rd("longest_pin", S_ATTUNE_C2_VALUE) == "PIN 999999", "attune_longest_strings: PIN 999999");
    expect(rd("longest_phones", S_ATTUNE_C3_VALUE) == "99 PHONES", "attune_longest_strings: 99 PHONES (150 clamps)");
    expect(rd("longest_pcap", S_ATTUNE_ED_VALUE) == v2sf::longPcap(), "attune_longest_strings: a 23-char pcap status in the editor value");
    expect(rd("longest_pcap_card", S_ATTUNE_C1_VALUE) == v2sf::longPcap(), "attune_longest_strings: a 23-char pcap status on its card");
    expect(rd("forget_armed", S_ATTUNE_C3_VALUE) == "TAP AGAIN", "attune_longest_strings: TAP AGAIN");
    expect(rd("tab7", S_ATTUNE_C0_TITLE) == rd("tab4", S_ATTUNE_C0_TITLE) && !rd("tab7", S_ATTUNE_C0_TITLE).empty(),
           "attune_longest_strings: tab 7 reads NODES' cards (v1 clamps)");
}


// ---- stage 6b Task 9: Aspect's sources and modes ----
static const uint64_t ASPECT_MODES = [] { uint64_t m = 0; for (int i = v2data::M_ASPECT_CARDS; i <= v2data::M_ASPECT_C3_TAP; ++i) m |= 1ull << i; return m; }();

static void aspect_sources_per_state() {
    using namespace v2data;
    for (const v2sf::ANamed& st : v2sf::aspectStates()) {
        aspr::ControlText want; aspr::controlText(st.sc, want);
        Ctx withText{}; withText.sc.aspect = &st.sc; withText.atext = &want;
        Ctx local{}; local.sc.aspect = &st.sc;
        bool text = true, tone = true;
        std::string bad;
        for (const Ctx* d : {&withText, &local}) {
            for (int k = 0; k < 4; ++k) {
                Tone t0, t1;
                const std::string a = readS((Src)(S_ASPECT_C0_TITLE + 2 * k), *d, t0), b = readS((Src)(S_ASPECT_C0_VALUE + 2 * k), *d, t1);
                if (a != want.title[k] || b != want.value[k]) { text = false; bad += " card" + std::to_string(k); }
                if (t0 != T_NEUTRAL || t1 != (want.enabled[k] ? T_NEUTRAL : T_OFF)) { tone = false; bad += " tone:card" + std::to_string(k); }
            }
            Tone t0, t1, t2, t3, t4;
            const std::string a = readS(S_ASPECT_ED_TITLE, *d, t0), b = readS(S_ASPECT_ED_VALUE, *d, t1), c = readS(S_ASPECT_ED_NOTE, *d, t2),
                              e = readS(S_ASPECT_ED_DEFAULT, *d, t3), f = readS(S_ASPECT_PAD_STATUS, *d, t4);
            if (a != want.edTitle || b != want.edValue || c != want.edNote || e != want.dflt || f != want.status) { text = false; bad += " editor"; }
            if (t0 != T_NEUTRAL || t1 != T_NEUTRAL || t3 != T_NEUTRAL || t4 != T_NEUTRAL || t2 != (want.edNote[0] && want.error ? T_WARN : T_NEUTRAL)) { tone = false; bad += " tone:editor"; }
        }
        const std::string n = "aspect_sources_per_state " + st.name;
        expect(text, n + ": every source equals aspr::controlText" + bad);
        expect(tone, n + ": tones per Names (value off when not enabled, note warn on error)");
    }
    auto rd = [](const char* name, Src s) {
        for (const v2sf::ANamed& st : v2sf::aspectStates()) if (st.name == name) {
            Ctx d{}; d.sc.aspect = &st.sc; Tone t; return readS(s, d, t);
        }
        return std::string("<no such state>");
    };
    expect(rd("tab0", S_ASPECT_C0_TITLE) == "BRIGHTNESS" && rd("tab0", S_ASPECT_C0_VALUE) == "80%", "aspect_sources_per_state: spot: BRIGHTNESS / 80%");
    expect(rd("tab_neg", S_ASPECT_C0_TITLE) == "BRIGHTNESS" && rd("tab5", S_ASPECT_C3_TITLE) == "LABELS", "aspect_sources_per_state: spot: the tab clamps");
    expect(rd("editor6_error", S_ASPECT_ED_NOTE) == "WRITE FAILED - RETRY DONE" && rd("editor6", S_ASPECT_ED_DEFAULT) == "DEFAULT", "aspect_sources_per_state: spot: error note, DEFAULT");
    expect(rd("pad_pressed", S_ASPECT_PAD_STATUS) == "X 120  Y 150  PRESSED" && rd("pad_pressed", S_ASPECT_ED_DEFAULT) == "CLEAR", "aspect_sources_per_state: spot: pad status, CLEAR");
    Ctx none{}; bool empty = true; Tone t;
    for (int s = S_ASPECT_C0_TITLE; s <= S_ASPECT_PAD_STATUS; ++s) empty = empty && readS((Src)s, none, t).empty() && t == T_NEUTRAL;
    expect(empty && (v2draw::modeBits(none) & ASPECT_MODES) == 0, "aspect_sources_per_state: no scene: empty, neutral, no mode");
    char got[160]; Tone t5;
    Ctx d0{}; d0.sc.aspect = &v2sf::aspectStates()[0].sc;
    v2data::read(S_ASPECT_C0_TITLE, d0, got, 5, t5);
    expect(!strcmp(got, "BRIG"), "aspect_sources_per_state: a 5-byte cap holds 4 chars");
}

static void aspect_modes_per_state() {
    using namespace v2data;
    for (const v2sf::ANamed& st : v2sf::aspectStates()) {
        aspr::ControlText want; aspr::controlText(st.sc, want);
        Ctx withText{}; withText.sc.aspect = &st.sc; withText.atext = &want;
        Ctx local{}; local.sc.aspect = &st.sc;
        const uint64_t bits = v2draw::modeBits(withText) & ASPECT_MODES, lbits = v2draw::modeBits(local) & ASPECT_MODES;
        const auto& v = st.sc.control;
        const bool pad = v.editor == 4, editor = v.editor >= 0 && v.editor != 4;
        const bool bc = bits & (1ull << M_ASPECT_CARDS), be = bits & (1ull << M_ASPECT_EDITOR), bp = bits & (1ull << M_ASPECT_PAD);
        const std::string n = "aspect_modes_per_state " + st.name;
        expect(bc + be + bp == 1 && bp == pad && be == editor && bc == (!pad && !editor) && bits == lbits,
               n + ": exactly one of cards / editor / pad (pad iff editor 4, editor iff editor >= 0 and != 4)");
        const int tab = std::max(0, std::min(2, v.tab));
        bool slots = true;
        for (int k = 0; k < 4; ++k) {
            const bool en = bits & (1ull << (M_ASPECT_C0_ENABLED + k)), tap = bits & (1ull << (M_ASPECT_C0_TAP + k));
            if (!bc) { if (en || tap) slots = false; }
            else if (en != displayctl::cardEnabled(tab * 4 + k, v.sensitivity, st.sc.alertLive) || tap != displayctl::cardTaps(tab, k, v.sensitivity, st.sc.alertLive)) slots = false;
            if (bc && en != want.enabled[k]) slots = false;
        }
        expect(slots, n + ": .enabled = cardEnabled, .tap = cardTaps, both off outside the cards view");
        bool views = true;
        for (int m = M_ASPECT_CARDS; m <= M_ASPECT_C3_TAP; ++m) {
            const Mode w = viewOf((Mode)m);
            if (!(bits & (1ull << m))) continue;
            if (w == M_NONE || !(bits & (1ull << w))) views = false;
        }
        expect(views, n + ": viewOf holds (every mode that is on lives in the view that is on)");
    }
}

// Review Focus 5 (Aspect half): the longest real strings reach the sources whole.
static void aspect_longest_strings() {
    using namespace v2data;
    auto rd = [](const char* name, Src s) {
        for (const v2sf::ANamed& st : v2sf::aspectStates()) if (st.name == name) {
            Ctx d{}; d.sc.aspect = &st.sc; Tone t; return readS(s, d, t);
        }
        return std::string("<no such state>");
    };
    expect(strlen(v2sf::longTheme()) == 20, "aspect_longest_strings: the fixture theme name is 20 chars");
    expect(rd("longest_theme", S_ASPECT_ED_VALUE) == v2sf::longTheme(), "aspect_longest_strings: a 20-char pack theme name in the THEME editor");
    expect(rd("longest_cards", S_ASPECT_C0_VALUE) == v2sf::longTheme() && rd("longest_cards", S_ASPECT_C1_VALUE) == v2sf::longTheme() &&
           rd("longest_cards", S_ASPECT_C2_VALUE) == v2sf::longTheme(), "aspect_longest_strings: 20-char THEME / SWEEP / ALERT STYLE on their cards");
    expect(rd("editor6_factory", S_ASPECT_ED_VALUE) == "FACTORY" && rd("tab1", S_ASPECT_C2_VALUE) == "12", "aspect_longest_strings: FACTORY and a number");
}

// v2proj::menu / detail equal uiproj::menu / detail (as stage 5's mesh): the same scene, field for field.
static bool sameMenu(const menr::MenuScene& a, const menr::MenuScene& b) {
    bool status = true, body = true;
    menpres::sceneDirty(a, b, status, body);
    return !status && !body && a.plain == b.plain && a.theme == b.theme && a.now == b.now && a.poi == b.poi && a.gps.ageMs == b.gps.ageMs;
}
static bool sameDetail(const detr::DetailScene& a, const detr::DetailScene& b) {
    bool status = true, body = true;
    detpres::sceneDirty(a, b, status, body);
    bool ok = !status && !body && a.theme == b.theme && a.now == b.now && a.poi == b.poi && a.gps.ageMs == b.gps.ageMs &&
              !strcmp(a.coordinates, b.coordinates) && a.histN == b.histN;
    return ok;
}
static void projection_matches_v1() {
    uiproj::Chrome ch; ch.now = 7000; ch.batt = 64; ch.hasCell = true; ch.gps = {true, 3, 9, 800};
    for (int labels = 0; labels < 2; ++labels) {
        ui::State s; s.set.theme = pal::TH_BAPH0MAU5; s.set.labels = (uint8_t)labels;
        static menpres::MenuStore a, b;
        uiproj::menu(a, s, ch);
        v2proj::menu(b, s, ch);
        expect(sameMenu(a.scene(), b.scene()) && b.scene().plain == (labels != 0) && b.scene().now == 7000,
               std::string("projection_matches_v1: menu, labels ") + (labels ? "plain" : "brand") + ", equals uiproj::menu");
    }
    ui::State s; s.set.theme = pal::TH_BAPH0MAU5;
    s.detail.valid = true; snprintf(s.detail.ssid, ui::SSID_MAX, "FLOCK-CAM"); for (int k = 0; k < 6; k++) s.detail.mac[k] = (uint8_t)(0xAA + k);
    s.detail.rssi = -58; s.detail.band = ui::BAND_24; s.detail.chan = 6; s.detail.threat = ui::TH_FLOCK; s.detail.conf = ui::CONF_HIGH;
    s.detail.auth = ui::AUTH_WPA2 | ui::AUTH_PSK | ui::AUTH_CCMP; snprintf(s.detail.why, 20, "OUI+SSID"); s.detail.firstAgoS = 10800; s.detail.lastAgoS = 2;
    s.detail.histN = 6; for (int i = 0; i < 6; i++) s.detail.hist[i] = (int8_t)(-80 + i * 4);
    s.detail.located = true; s.detail.lat7 = -1234567; s.detail.lon7 = -876321234; s.detail.bestRssi = -37;
    s.detail.info.valid = true; s.detail.info.width = 80; s.detail.info.phy = 3; s.detail.observations = 123;
    s.clients.available = true; s.clients.total = 5; s.clients.offset = 2; s.clients.count = 2; s.clients.drops = 1;
    for (int i = 0; i < 2; ++i) { for (int k = 0; k < 6; ++k) s.clients.rows[i].mac[k] = (uint8_t)(0x10 * i + k); s.clients.rows[i].hasRssi = i == 0;
        s.clients.rows[i].rssi = -60; s.clients.rows[i].evidence = (uint8_t)(i + 1); s.clients.rows[i].ageS = 12; s.clients.rows[i].frames = 40; s.clients.rows[i].channel = 6; }
    static detpres::DetailStore a, b;
    for (int page = 0; page < 3; ++page) {
        s.detailPage = (uint8_t)page;
        uiproj::detail(a, s, ch);
        v2proj::detail(b, s, ch);
        expect(sameDetail(a.scene(), b.scene()) && b.scene().valid && b.scene().page == page && b.scene().clients.count == 2 && b.scene().facts[1][0],
               "projection_matches_v1: detail Wi-Fi page " + std::to_string(page) + " equals uiproj::detail");
    }
    ui::State ble = s; ble.detail.band = ui::BAND_BLE; ble.detailPage = 1;
    uiproj::detail(a, ble, ch); v2proj::detail(b, ble, ch);
    expect(sameDetail(a.scene(), b.scene()) && !strcmp(b.scene().bandChan, "BLE"), "projection_matches_v1: detail BLE equals uiproj::detail");
    ui::State gone = s; gone.detail.valid = false;
    uiproj::detail(a, gone, ch); v2proj::detail(b, gone, ch);
    expect(sameDetail(a.scene(), b.scene()) && !b.scene().valid && b.scene().now == 7000, "projection_matches_v1: detail GONE equals uiproj::detail");
}

// ---- stage 6a, Task 4: the chart block, the band ink, the value clip ----
// The loader's chart defaults (loader.cpp: mix:void,panel,1/2; edge; dim).
static int mkChart(const Rect16& r) {
    const int bi = mk(B_CHART, r);
    T.blocks[bi].chart = {Color{3, (uint16_t)(0 | themepack::R_PANEL << 5 | 1 << 10 | (2 - 1) << 13)}, Color{1, themepack::R_EDGE}, Color{1, themepack::R_DIM}};
    return bi;
}
static detr::DetailScene chartScene(int histN) {
    detr::DetailScene sc = v2mdx::detail(v2mdx::DT_HIST28, pal::TH_UMBRAVOX);
    sc.histN = (uint8_t)histN;
    if (!histN) sc.hist = nullptr;
    return sc;
}
static void chart_block_equals_v1() {
    const uieng::DetailLayout L = uieng::detail(480, 320);
    const Rect16 r = {(int16_t)L.spark.x, (int16_t)L.spark.y, (int16_t)L.spark.w, (int16_t)L.spark.h};
    const int hs[4] = {0, 1, 2, ui::HIST_N};
    bool ok = true, strips = true, drawn = true;
    for (int th = 0; th < 10; ++th) {
        pal::setTheme((uint8_t)th);
        for (int h : hs) {
            reset();
            const int bi = mkChart(r);
            detr::DetailScene sc = chartScene(h);
            sc.theme = (uint8_t)th;
            v2data::Ctx d{}; d.sc.detail = &sc;
            const Frame got = drawOne(bi, d);
            Frame v1(0, 320);
            { scanr::S s = v1.s(); detr::composeStrip(s, 480, 320, sc); }
            int bad = 0;
            for (int y = r.y; y < r.y + r.h; ++y) for (int x = r.x; x < r.x + r.w; ++x) bad += got.at(x, y) != v1.at(x, y);
            if (bad) printf("    theme %d history %d: %d px differ from v1 composeStrip\n", th, h, bad);
            ok &= bad == 0;
            drawn &= !untouched(got);
            Frame sl(0, 320);
            for (int y = 0; y < 320; y += 16) {
                Frame band(y, 16);
                scanr::S s = band.s();
                v2draw::drawBlock(s, T, bi, st0(), d, noAssets());
                memcpy(&sl.px[(size_t)y * W], band.px.data(), band.px.size() * 2);
            }
            strips &= sl.px == got.px;
        }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    reset();
    const int bi = mkChart(r);
    expect(r.h == 44, "chart_block_equals_v1: v1's spark rect on the 480-wide panel is 44 high");
    expect(ok && drawn, "chart_block_equals_v1: with the loader's default inks, the chart area equals v1 composeStrip's, history 0, 1, 2 and 28, all 10 palettes");
    expect(strips, "chart_block_equals_v1: drawn in 16-line strips it equals the whole-frame draw");
    expect(untouched(drawOne(bi, v2data::Ctx{})), "chart_block_equals_v1: no Detail scene draws nothing");
    detr::DetailScene gone = v2mdx::detail(v2mdx::DT_GONE, pal::TH_UMBRAVOX);
    v2data::Ctx gd{}; gd.sc.detail = &gone;
    expect(untouched(drawOne(bi, gd)), "chart_block_equals_v1: a gone device draws no chart (v1 draws only GONE)");
}
// At other legal rects (16 high, 200 wide, and very narrow: the loader does not check a chart's width) it stays inside
// its rect, draws something, equals drawChart clipped to the rect, and does not crash (ASan).
static void chart_block_moved() {
    const Rect16 rs[] = {{20, 60, 200, 16}, {100, 120, 200, 80}, {300, 200, 160, 16},
                         {40, 60, 8, 16}, {60, 60, 9, 30}, {80, 60, 12, 16}, {100, 60, 20, 44}, {470, 250, 10, 16}};
    const int hs[4] = {0, 1, 2, ui::HIST_N};
    bool inside = true, same = true, drawn = true;
    for (const Rect16& r : rs) for (int h : hs) {
        reset();
        const int bi = mkChart(r);
        detr::DetailScene sc = chartScene(h);
        v2data::Ctx d{}; d.sc.detail = &sc;
        const Frame got = drawOne(bi, d);
        for (int y = 0; y < 320; ++y) for (int x = 0; x < W; ++x) if (!inRect(x, y, r) && got.at(x, y) != 0x1234) inside = false;
        Frame ref(0, 320);
        { scanr::S s = ref.s(); scanr::S c = v2draw::clipTo(s, r);
          detr::drawChart(c, uieng::Rect{r.x, r.y, r.w, r.h}, sc, ui::Canvas::mix(pal::VOID, pal::PANEL, 1, 2), pal::EDGE, pal::DIM); }
        same &= got.px == ref.px;
        drawn &= !untouched(got);
        if (!inside || !same) { printf("    rect %d,%d %dx%d history %d: inside %d same %d\n", r.x, r.y, r.w, r.h, h, (int)inside, (int)same); break; }
    }
    expect(inside && same && drawn, "chart_block_moved: at 16 px high, 200 px wide and 8-20 px wide rects the chart stays inside its rect and equals drawChart there");
}
// The band ink: a block's ink "band" is domr::bandColor of the Detail scene's band; with no scene it is the fallback (text).
static void band_ink() {
    using namespace v2data;
    const uint8_t bands[3] = {ui::BAND_24, ui::BAND_5, ui::BAND_BLE};
    bool ok = true;
    for (int th = 0; th < 10; ++th) {
        pal::setTheme((uint8_t)th);
        for (uint8_t band : bands) {
            reset();
            const int bi = mk(B_VALUE, {20, 60, 200, 20}, "{}");
            T.blocks[bi].source = S_DETAIL_BAND; T.blocks[bi].ink = Color{5, 0};
            detr::DetailScene sc = v2mdx::detail(band == ui::BAND_BLE ? v2mdx::DT_BLE_P0 : v2mdx::DT_WIFI_P0, (uint8_t)th);
            sc.band = band;
            if (band == ui::BAND_5) sc.bandChan = "5GHZ CH36";
            Ctx d{}; d.sc.detail = &sc;
            v2draw::BlockState st = st0();
            v2draw::stateOf(T, 0, bi, d, st);
            Frame f(0, 320);
            { scanr::S s = f.s(); v2draw::drawBlock(s, T, bi, st, d, noAssets()); }
            int ink = 0, other = 0;
            for (uint16_t p : f.px) { if (p == domr::bandColor(band)) ++ink; else if (p != 0x1234) ++other; }
            if (!ink || other) printf("    theme %d band %d: %d band px, %d other\n", th, band, ink, other);
            ok &= st.text[0] && ink > 0 && other == 0;
        }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    reset();
    const int bi = mk(B_TEXT, {20, 60, 200, 20}, "BAND");
    T.blocks[bi].ink = Color{5, 0};
    const Frame f = drawOne(bi, v2data::Ctx{});
    int text = 0; for (uint16_t p : f.px) text += p == pal::TEXT;
    expect(ok, "band_ink: detail.band in band ink paints each band's domr::bandColor (2.4, 5, BLE; all 10 palettes)");
    expect(text > 0, "band_ink: with no Detail scene the band ink is the text fallback");
    expect(v2draw::colour(Color{5, 0}, 0x1234) == 0x1234, "band_ink: colour() alone (no scene) reads band as the fallback");
}
// The value clip: before fit, a value longer than clip chars becomes its first clip - 3 chars and "..." (v1's fact and client
// lines); at or under clip it is untouched; then it fits as v1 (scanr::fitScale of the clipped line).
static void value_clip() {
    using namespace v2data;
    static const char kLine70[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcdefghijklmnopqrstuvwx";   // 70 chars
    static char line61[62], line62[63];
    memcpy(line61, kLine70, 61); line61[61] = 0; memcpy(line62, kLine70, 62); line62[62] = 0;
    auto stateFor = [](const char* fact, int clip, const char* tmpl, v2draw::BlockState& st) {
        static detr::DetailScene sc; sc = v2mdx::detail(v2mdx::DT_WIFI_P1, pal::TH_UMBRAVOX);
        sc.facts[3] = fact;
        reset();
        const int bi = mk(B_VALUE, {44, 100, 436, 18}, tmpl ? tmpl : "{}");
        T.blocks[bi].source = S_DETAIL_FACT3; T.blocks[bi].value.clip = (uint8_t)clip;
        T.blocks[bi].fit = 2; T.blocks[bi].textX = 4; T.blocks[bi].textY = 0;
        Ctx d{}; d.sc.detail = &sc;
        st = st0();
        v2draw::stateOf(T, 0, bi, d, st);
        return bi;
    };
    v2draw::BlockState st;
    stateFor(kLine70, 61, nullptr, st);
    const std::string want = std::string(kLine70, 58) + "...";
    expect(strlen(kLine70) == 70 && st.text == want, "value_clip: a 70-char line with clip 61 is its first 58 chars plus ...");
    stateFor(line61, 61, nullptr, st);
    expect(st.text == std::string(line61), "value_clip: a line of exactly clip chars is untouched");
    stateFor(line62, 61, nullptr, st);
    expect(st.text == std::string(kLine70, 58) + "...", "value_clip: clip + 1 chars is clipped");
    stateFor(kLine70, 0, nullptr, st);
    expect(st.text == std::string(kLine70), "value_clip: clip 0 (none) keeps a 70-char line whole");
    stateFor(v2mdx::longFact(), 95, nullptr, st);
    expect(st.text == std::string(v2mdx::longFact()), "value_clip: a 95-char fact with clip 95 (the most) is whole");
    stateFor(kLine70, 4, nullptr, st);
    expect(st.text == std::string("0..."), "value_clip: clip 4 (the least) keeps 1 char and ...");
    stateFor(kLine70, 61, "> {}", st);
    expect(st.text == "> " + want, "value_clip: the clip is the value's, before the template");
    {   // a long auth line (AUTH + 111 chars) with no clip keeps every char a 480 panel can show at scale 1 (80)
        static detr::DetailScene sc; sc = v2mdx::detail(v2mdx::DT_LONGEST, pal::TH_UMBRAVOX); sc.page = 0;
        reset();
        const int bi = mk(B_VALUE, {44, 100, 436, 18}, "{}");
        T.blocks[bi].source = S_DETAIL_AUTH;
        Ctx d{}; d.sc.detail = &sc;
        v2draw::BlockState s2 = st0();
        v2draw::stateOf(T, 0, bi, d, s2);
        expect(strlen(s2.text) >= 80 && !strncmp(s2.text, "AUTH WPA2-PSK", 13), "value_clip: an unclipped 116-char auth line keeps at least the 80 chars a panel shows");
    }
    // Then it fits as v1: the clipped line drawn at scanr::fitScale(line, w - 8, 2) from (x + 4, y).
    const int bi = stateFor(kLine70, 61, nullptr, st);
    const Frame got = [&] { Frame f(0, 320); scanr::S s = f.s(); v2data::Ctx d{}; v2draw::drawBlock(s, T, bi, st, d, noAssets()); return f; }();
    Frame ref(0, 320);
    { scanr::S s = ref.s(); scanr::S c = v2draw::clipTo(s, T.blocks[bi].r);
      scanr::txt(c, 44 + 4, 100, want.c_str(), scanr::fitScale(want.c_str(), 436 - 8, 2), pal::TEXT); }
    expect(got.px == ref.px && !untouched(got), "value_clip: then it fits as v1 (fitScale of the clipped line, drawn from x + 4)");
    // And against v1 itself: Detail page 1's fact row 3 with v1's clip ((st.w - 8) / 6) draws v1's text pixels.
    const uieng::DetailLayout L = uieng::detail(480, 320);
    const int clip = (L.stats.w - 8) / 6, y = L.stats.y + 3 + 3 * 18;
    static detr::DetailScene sc; sc = v2mdx::detail(v2mdx::DT_FACT_LONG, pal::TH_UMBRAVOX);
    reset();
    const int fb = mk(B_VALUE, {(int16_t)L.stats.x, (int16_t)y, (int16_t)L.stats.w, 18}, "{}");
    T.blocks[fb].source = S_DETAIL_FACT3; T.blocks[fb].value.clip = (uint8_t)clip;
    T.blocks[fb].fit = 2; T.blocks[fb].textX = 4; T.blocks[fb].textY = 0;
    v2data::Ctx d{}; d.sc.detail = &sc;
    v2draw::BlockState fs = st0();
    v2draw::stateOf(T, 0, fb, d, fs);
    Frame mine(0, 320);
    { scanr::S s = mine.s(); v2draw::drawBlock(s, T, fb, fs, d, noAssets()); }
    Frame v1(0, 320);
    { scanr::S s = v1.s(); detr::composeStrip(s, 480, 320, sc); }
    int bad = 0, ink = 0;
    for (int yy = y; yy < y + 18; ++yy) for (int x = L.stats.x; x < L.stats.x + L.stats.w; ++x) {
        const bool a = v1.at(x, yy) == pal::TEXT, b = mine.at(x, yy) == pal::TEXT;
        bad += a != b; ink += b;
    }
    expect(strlen(v2mdx::longFact()) > (size_t)clip && strlen(fs.text) == (size_t)clip && bad == 0 && ink > 0,
           "value_clip: Detail's long fact row with v1's clip draws v1's text pixels (" + std::to_string(clip) + " chars)");
}

// ---- stage 6b, Task 11: the touchpad block ----
// The loader's touchpad defaults (loader.cpp: edge, witch_hi, green: aspr::drawPad's v1 inks).
static int mkPad(const Rect16& r) {
    const int bi = mk(B_TOUCHPAD, r);
    T.blocks[bi].pad = {Color{1, themepack::R_EDGE}, Color{1, themepack::R_WITCHHI}, Color{1, themepack::R_GREEN}};
    return bi;
}
// At v1's pad (displayctl::layout().pad: 8, 80, 464, 140) the block over v1's body equals v1 composeStrip's pad area
// (controls set, editor 4) for 0, 1 and 32 dots on all 10 palettes, and drawn in 16-line strips it equals the whole draw.
static void touchpad_equals_v1() {
    const uieng::Rect lp = displayctl::layout(480, 320).pad;
    const Rect16 r = {(int16_t)lp.x, (int16_t)lp.y, (int16_t)lp.w, (int16_t)lp.h};
    const char* const fixtures[] = {"pad_empty", "pad_pressed", "pad_trail32"};
    bool ok = true, strips = true, drawn = true, counts = true;
    for (int th = 0; th < 10; ++th) {
        pal::setTheme((uint8_t)th);
        for (const char* fx : fixtures) {
            aspr::AspectScene sc;
            for (const auto& st : v2sf::aspectStates()) if (st.name == fx) sc = st.sc;
            sc.theme = (uint8_t)th;
            counts &= sc.control.editor == 4;
            reset();
            const int bi = mkPad(r);
            v2data::Ctx d{}; d.sc.aspect = &sc;
            Frame v1(0, 320), got(0, 320);
            { scanr::S s = v1.s(); aspr::composeStrip(s, 480, 320, sc); }
            { scanr::S s = got.s(); const uieng::AspectLayout L = uieng::aspect(480, 320);   // v1's body under the pad: its chrome
              scanr::drawChrome(s, 480, 320, L.body, {sc.gps, sc.nodes, sc.hasCell, sc.battPct, sc.rec, sc.theme, sc.bridgeOn, sc.pmuOk, sc.charging, sc.poi, sc.sd}, -1); }
            const Frame under = got;
            { scanr::S s = got.s(); v2draw::drawBlock(s, T, bi, st0(), d, noAssets()); }
            int bad = 0;
            for (int y = r.y; y < r.y + r.h; ++y) for (int x = r.x; x < r.x + r.w; ++x) bad += got.at(x, y) != v1.at(x, y);
            if (bad) printf("    theme %d %s: %d px differ from v1 composeStrip\n", th, fx, bad);
            ok &= bad == 0;
            drawn &= got.px != under.px;
            Frame sl = under;
            for (int y = 0; y < 320; y += 16) {
                Frame band(y, 16);
                memcpy(band.px.data(), &under.px[(size_t)y * W], band.px.size() * 2);
                scanr::S s = band.s();
                v2draw::drawBlock(s, T, bi, st0(), d, noAssets());
                memcpy(&sl.px[(size_t)y * W], band.px.data(), band.px.size() * 2);
            }
            strips &= sl.px == got.px;
        }
    }
    pal::setTheme(pal::TH_UMBRAVOX);
    expect(counts, "touchpad_equals_v1: the fixtures are the touch test (editor 4)");
    expect(ok && drawn, "touchpad_equals_v1: at l.pad with the loader's default inks the block equals v1's pad, 0, 1 and 32 dots, all 10 palettes");
    expect(strips, "touchpad_equals_v1: drawn in 16-line strips it equals the whole-frame draw");
    reset();
    const int bi = mkPad(r);
    expect(untouched(drawOne(bi, v2data::Ctx{})), "touchpad_equals_v1: no Aspect scene draws nothing");
}
// At a legal 64x64 rect and a 200x100 one, with dots on every edge (a 2x2 dot on the last column or row would spill one
// pixel in v1) and stale dots outside, the block draws only inside its rect; its frame and an inside dot are drawn.
static void touchpad_moved() {
    const Rect16 rs[] = {{100, 100, 64, 64}, {240, 90, 200, 100}};
    bool inside = true, framed = true, dotted = true;
    for (const Rect16& r : rs) {
        reset();
        const int bi = mkPad(r);
        aspr::AspectScene sc = v2sf::aspectBase(1, 4);
        const int16_t x0 = r.x, y0 = r.y, x1 = (int16_t)(r.x + r.w - 1), y1 = (int16_t)(r.y + r.h - 1), cx = (int16_t)(r.x + r.w / 2), cy = (int16_t)(r.y + r.h / 2);
        const displayctl::State::Dot dots[] = {{x0, y0, true}, {x1, y1, false}, {x1, y0, false}, {x0, y1, false}, {cx, cy, false},
                                               {(int16_t)(r.x - 20), cy, false}, {cx, (int16_t)(r.y + r.h + 10), false}};
        for (const auto& dt : dots) sc.control.trail[sc.control.count++] = dt;
        v2data::Ctx d{}; d.sc.aspect = &sc;
        const Frame got = drawOne(bi, d);
        for (int y = 0; y < 320; ++y) for (int x = 0; x < W; ++x) if (!inRect(x, y, r) && got.at(x, y) != 0x1234) inside = false;
        framed &= got.at(r.x + 5, r.y) == pal::EDGE && got.at(r.x + r.w - 1, r.y + 5) == pal::EDGE;   // (the corners carry dots)
        dotted &= got.at(cx, cy) == pal::GREEN && got.at(cx + 1, cy + 1) == pal::GREEN;
        if (!inside) { printf("    rect %d,%d %dx%d draws outside\n", r.x, r.y, r.w, r.h); break; }
    }
    expect(inside, "touchpad_moved: at 64x64 and 200x100 the drawing stays inside the rect (edge dots and outside dots clipped)");
    expect(framed && dotted, "touchpad_moved: its frame and an inside dot are drawn at the moved rect");
}

// GRIMOIRE: a seal block draws exactly what v2seal::draw draws for its rect, from the runner's seal state (BlockState::seal)
// and its inks resolved through today's palette (a hex ink as given), whole and in 16-line strips; nothing outside its rect.
static void v2_draw_seal_matches_block() {
    const Rect16 r = {136, 56, 208, 208};
    scanr::ScanScene sc;
    scanr::SealNode rows[12];
    for (int i = 0; i < 12; ++i) rows[i] = scanr::SealNode{{0x10, 0x20, (uint8_t)(i + 1)}, i != 3, 2};
    sc.sealNodes = rows; sc.nSealNodes = 12; sc.now = 9000;
    seal::State st;
    v2seal::Feed f;
    for (uint32_t t = 7000; t <= 9000; t += 66) v2seal::feed(f, st, sc, t);   // live: rotation, embers, a lost sigil
    bool alive = false;
    for (const auto& e : st.embers) alive |= e.life != 0;
    bool same = true, strips = true, inside = true;
    for (int custom = 0; custom < 2; ++custom) {
        reset();
        const int bi = mk(B_SEAL, r);
        Block& b = T.blocks[bi];
        b.seal.ground = Color{1, themepack::R_VOID}; b.seal.bone = Color{1, themepack::R_BONE}; b.seal.ember = Color{1, themepack::R_LIVEHI};
        b.seal.blood = Color{1, themepack::R_SWEEP}; b.seal.ash = Color{1, themepack::R_DIM}; b.seal.violet = Color{1, themepack::R_WITCH};
        v2seal::Inks k = v2seal::defaultInks();
        if (custom) { b.seal.ember = Color{2, 0xE205}; k.ember = 0xE205; }
        v2draw::BlockState bs = st0();
        bs.seal = &st;
        v2data::Ctx d{}; d.sc.scan = &sc;
        Frame want(0, 320), got(0, 320);
        { scanr::S s = want.s(); v2seal::draw(s, r, st, k); }
        { scanr::S s = got.s(); v2draw::drawBlock(s, T, bi, bs, d, noAssets()); }
        same &= got.px == want.px;
        for (int y = 0; y < 320; ++y) for (int x = 0; x < W; ++x) if (!inRect(x, y, r) && got.at(x, y) != 0x1234) inside = false;
        Frame sl(0, 320);
        for (int y = 0; y < 320; y += 16) {
            Frame band(y, 16);
            scanr::S s = band.s();
            v2draw::drawBlock(s, T, bi, bs, d, noAssets());
            memcpy(&sl.px[(size_t)y * W], band.px.data(), band.px.size() * 2);
        }
        strips &= sl.px == got.px;
    }
    expect(alive, "v2_draw_seal_matches_block: the state is live (embers alive)");
    expect(same, "v2_draw_seal_matches_block: the block draws v2seal::draw's pixels (default inks, and a hex ember)");
    expect(strips && inside, "v2_draw_seal_matches_block: in 16-line strips it equals the whole draw; nothing outside its rect");
    reset();
    const int bi = mk(B_SEAL, r);
    v2data::Ctx d{}; d.sc.scan = &sc;
    expect(untouched(drawOne(bi, d)), "v2_draw_seal_matches_block: no state (BlockState::seal null) draws nothing (no static seeking state)");
}

// Alerts v2 task 1: the Scan alert modes follow the scene's alert (the dismissed gate is already folded into the scene).
static void scan_alert_modes() {
    using namespace v2data;
    scanr::ScanScene sc;
    Ctx d{}; d.sc.scan = &sc;
    const Mode all[4] = {M_SCAN_ALERT, M_SCAN_ALERT_LOW, M_SCAN_ALERT_MED, M_SCAN_ALERT_HIGH};
    sc.alert.active = true; sc.alert.conf = ui::CONF_MED;
    expect(modeOn(M_SCAN_ALERT, d) && modeOn(M_SCAN_ALERT_MED, d) && !modeOn(M_SCAN_ALERT_LOW, d) && !modeOn(M_SCAN_ALERT_HIGH, d),
           "scan_alert_modes: active MED turns on scan.alert and scan.alert.med only");
    sc.alert.conf = ui::CONF_LOW;
    expect(modeOn(M_SCAN_ALERT_LOW, d) && !modeOn(M_SCAN_ALERT_MED, d), "scan_alert_modes: LOW");
    sc.alert.conf = ui::CONF_HIGH;
    expect(modeOn(M_SCAN_ALERT_HIGH, d) && !modeOn(M_SCAN_ALERT_LOW, d), "scan_alert_modes: HIGH");
    sc.alert.active = false;
    bool off = true; for (Mode m : all) if (modeOn(m, d)) off = false;
    expect(off, "scan_alert_modes: an inactive alert turns all four off");
    Ctx none{};
    off = true; for (Mode m : all) if (modeOn(m, none)) off = false;
    expect(off, "scan_alert_modes: no Scan scene turns all four off");
    Mode m = M_NONE;
    expect(modeFrom("scan.alert.high", m) && m == M_SCAN_ALERT_HIGH && modeFrom("scan.alert", m) && m == M_SCAN_ALERT, "scan_alert_modes: modeFrom");
    bool eng = true; for (Mode k : all) if (engineOf(k) != v2theme::C_SCAN) eng = false;
    expect(eng && !strcmp(modeName(M_SCAN_ALERT_LOW), "scan.alert.low") && !strcmp(modeName(M_SCAN_ALERT_MED), "scan.alert.med"), "scan_alert_modes: names and engine");
}

int main() {
    pal::setTheme(pal::TH_UMBRAVOX);
    sources_text_and_tone(); text_align(); text_clipped_to_rect(); underline_when(); button_looks(); picture_frames(); ring_steps();
    hidden_block_draws_nothing(); para_page(); para_align();
    map_block_equals_v1(); map_block_inks(); map_block_moved(); para_fit(); mode16(); mode64();
    detail_sources_per_state(); menu_modes(); detail_longest_strings(); attune_sources_per_state(); attune_modes_per_state(); attune_longest_strings(); aspect_sources_per_state(); aspect_modes_per_state(); aspect_longest_strings(); scan_alert_modes(); projection_matches_v1();
    chart_block_equals_v1(); chart_block_moved(); band_ink(); value_clip();
    touchpad_equals_v1(); touchpad_moved();
    v2_draw_seal_matches_block();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
