// Host test for ui/v2/data.h readers and ui/v2/draw.* -- the named sources, block drawing
// (text, value, button, picture, group), the clip to a block's rect and the escape ring.
// Built with ASan/UBSan.
#include "../ui/v2/draw.h"
#include "artfix.h"
#include "fontfix.h"
#include "v2_omens_files_fixture.h"
#include "../ui/omens_render.h"
#include "domain_fixture.h"
#include "mesh_fixture.h"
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
    b.type = type; b.classic = C_N; b.r = r; b.group = -1; b.str = s ? addStr(s) : 0xFFFF; b.font = 0xFF; b.scale = 1;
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

int main() {
    pal::setTheme(pal::TH_UMBRAVOX);
    sources_text_and_tone(); text_align(); text_clipped_to_rect(); underline_when(); button_looks(); picture_frames(); ring_steps();
    hidden_block_draws_nothing(); para_page(); para_align();
    map_block_equals_v1(); map_block_inks(); map_block_moved(); para_fit(); mode16(); mode64();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
