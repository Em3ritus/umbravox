// Host test for ui/v2/theme.h + ui/v2/loader.cpp -- the format-2 theme loader.
// Every refusal reason is pinned, because it is what the owner reads in the log.
// Built with ASan/UBSan (untrusted SD input).
#include "../ui/v2/theme.h"
#include "../ui/themepack.h"
#include "../ui/v2/nav.h"
#include "../ui/v2/data.h"
#include "../ui/scan_render.h"   // scanr::Rite (an alert block's rite holds its value)
#include "../ui/alert_fx.h"      // alertfx::Fx (an alert block's in and out hold its values)
#include "../ui/v2/seal_block.h"  // v2seal::MIN_SIDE, MAX_SIDE (the seal block's bounds match the renderer's)
#include "../ui/v2/em3.h"
#include "v2_min_fixture.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using namespace v2theme;

static int fails = 0, checks = 0, drafts = 0;
// run() checks the draft invariant on every load; a break is reported by the next expect(), under that case's name.
static std::string draftBroke;
static void expect(bool c, const std::string& m) {
    if (!draftBroke.empty()) { ++checks; ++fails; printf("  FAIL draft invariant (%s): %s\n", m.c_str(), draftBroke.c_str()); draftBroke.clear(); }
    ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str());
}

using Files = std::map<std::string, std::string>;

static long readMem(void* ctx, const char* path, char* buf, size_t cap) {
    const Files& f = *static_cast<const Files*>(ctx);
    auto it = f.find(path);
    if (it == f.end()) return -1;
    if (it->second.size() > cap) return -2;
    memcpy(buf, it->second.data(), it->second.size());
    return (long)it->second.size();
}

static const char* const kIds[] = {"scan", "domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "detail", "files"};

static std::string manifest(const std::string& screens, const std::string& extra = "", const std::string& start = "scan") {
    return "{\"format\":2,\"board\":\"waveshare35\",\"name\":\"UMBRAVOX\",\"author\":\"Em3ritus\",\"start\":\"" + start +
           "\",\"screens\":[" + screens + "]" + extra + "}";
}
static std::string allIds() { std::string s; for (const char* id : kIds) { if (!s.empty()) s += ","; s += std::string("\"") + id + "\""; } return s; }
// The shared classic-free theme: 11 engine screens, scan's nine go: buttons, one list each in codex and domain (v2min).
static Files valid() { return v2min::files(manifest(allIds())); }
static Theme T;                           // big: static, not on the stack
static std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);

static Theme TD;                          // draft mode's Theme and problems (static: big)
static Draft D;

// Every load also runs in draft mode, and the invariant must hold: no problem iff strict accepts; when refused, the first
// problem is strict's reason (read into 160 bytes); when accepted, the same Theme byte for byte (and drawable).
static void checkDraft(const Source& src, size_t scratchCap = v2lim::MAX_SCREEN_FILE) {
    char wide[160] = "";
    const bool ok = load(src, T, scratch.data(), scratchCap, wide, sizeof wide);
    const bool drawable = loadDraft(src, TD, scratch.data(), scratchCap, D);
    ++drafts;
    if (ok != (D.n == 0)) draftBroke = std::string("strict ") + (ok ? "accepts" : std::string("refuses \"") + wide + "\"") + ", draft has " +
                                       std::to_string(D.n) + " problems" + (D.n ? std::string(", first \"") + D.p[0].reason + "\"" : "");
    else if (!ok && strcmp(D.p[0].reason, wide)) draftBroke = std::string("strict \"") + wide + "\", draft \"" + D.p[0].reason + "\"";
    else if (ok && memcmp(&T, &TD, sizeof T)) draftBroke = "accepted, but the draft Theme differs";
    else if (ok && !drawable) draftBroke = "accepted, but loadDraft returned false";
}
static bool run(Files& f, char* why, size_t whyCap = 96) {
    Source src{&readMem, &f};
    checkDraft(src);
    why[0] = 0;
    return load(src, T, scratch.data(), scratch.size(), why, whyCap);
}
static void refuses(Files f, const char* want, const std::string& name) {
    char why[96];
    const bool ok = run(f, why);
    expect(!ok && !strcmp(why, want), name + ": \"" + want + "\"" + (ok ? " (loaded!)" : strcmp(why, want) ? std::string(" got \"") + why + "\"" : ""));
}
static void refusesPrefix(Files f, const char* want, const char* name) {
    char why[96];
    const bool ok = run(f, why);
    expect(!ok && !strncmp(why, want, strlen(want)) && strstr(why, " at byte "), std::string(name) + ": got \"" + why + "\"");
}

// The bad-engine refusal (one text, v2theme::kEngineList). Its full text is longer than the 96-byte why the device and the
// other checks use (stage 6b Task 3 report), so it is read into a wider buffer here; a 96-byte why holds a clean prefix.
static void refusesBadEngine(Files f, const char* engine, const std::string& name) {
    const std::string want = std::string("screen \"scan\": bad engine \"") + engine + "\" " + kEngineList;
    char why[160];
    Source src{&readMem, &f};
    why[0] = 0;
    const bool ok = load(src, T, scratch.data(), scratch.size(), why, sizeof why);
    expect(!ok && want == why, name + ": \"" + want + "\"" + (ok ? " (loaded!)" : want != why ? std::string(" got \"") + why + "\"" : ""));
    char shortWhy[96];
    const bool ok96 = run(f, shortWhy);
    expect(!ok96 && strlen(shortWhy) == std::min(want.size(), sizeof shortWhy - 1) && !want.compare(0, strlen(shortWhy), shortWhy),
           name + ": a 96-byte why holds its prefix");
}

static int indexOf(const char* id) { for (int i = 0; i < T.nScreens; ++i) if (!strcmp(T.screens[i].id, id)) return i; return -1; }

static void valid_theme_loads() {
    Files f = valid(); char why[96];
    const bool ok = run(f, why);
    expect(ok, std::string("valid_theme_loads: loads (") + why + ")");
    expect(T.nScreens == 11, "valid_theme_loads: 11 screens");
    expect(T.start == indexOf("scan"), "valid_theme_loads: start is scan");
    expect(T.screenFor(C_MENU) == indexOf("menu") && T.screenFor(C_FILES) == indexOf("files"), "valid_theme_loads: screenFor");
    expect(!strcmp(T.name, "UMBRAVOX") && !strcmp(T.author, "Em3ritus"), "valid_theme_loads: name + author");
    bool eng = true;
    for (int i = 0; i < T.nScreens; ++i) eng &= T.screens[i].engine == i && T.wraps(i) == i;   // kIds is in C_* order
    expect(eng, "valid_theme_loads: every screen is the engine screen of its own id");
    expect(T.screens[indexOf("scan")].n == 9 && T.screens[indexOf("codex")].n == 1 && T.screens[indexOf("domain")].n == 1 && T.nBlocks == 19,
           "valid_theme_loads: scan holds 9 blocks, codex 1, domain 1, the other eight one filler each (19)");
}

// The shared fixture itself (sim/v2_min_fixture.h): it loads, every screen is reachable, and its two edges to Detail are
// each enough.
static void min_fixture_loads() {
    Files f = v2min::files(manifest(allIds())); char why[96];
    expect(run(f, why), std::string("min_fixture_loads: loads (") + why + ")");
    bool eng = T.nScreens == 11 && T.nBlocks == 19;
    for (int i = 0; i < T.nScreens && i < 11; ++i) eng &= T.screens[i].engine == i;
    expect(eng, "min_fixture_loads: 11 screens, each engine == i in kIds order; 19 blocks");
    expect(v2nav::unreachable(T) == -1, "min_fixture_loads: every screen reachable");
    {   std::string noOmens = v2min::scanGo();
        const size_t at = noOmens.find("go:omens"), from = noOmens.rfind("{\"type\"", at);
        noOmens.erase(from, noOmens.find('}', at) + 2 - from);   // the button and its comma
        Files g = v2min::files(manifest(allIds()), {{"scan", noOmens}});
        expect(run(g, why) == false && !strcmp(why, "screen \"omens\" cannot be reached from \"scan\""),
               std::string("min_fixture_loads: without scan's go:omens button omens is unreachable (") + why + ")"); }
    {   Files g = v2min::files(manifest(allIds()), {{"codex", v2min::filler()}});
        expect(run(g, why), std::string("min_fixture_loads: codex without its list still loads, Domain's edge reaches Detail (") + why + ")"); }
}

static void start_not_first() {
    // files starts the theme, so it holds the way to every screen: scan's go: buttons and one to scan
    Files f = v2min::files(manifest(allIds()), {{"files", v2min::scanGo() + ",{\"type\":\"button\",\"rect\":[8,100,44,44],\"label\":\"S\",\"on_tap\":\"go:scan\"}"}});
    std::string ids = "\"menu\"";
    for (const char* id : kIds) if (strcmp(id, "menu")) ids += std::string(",\"") + id + "\"";
    f["theme.json"] = manifest(ids, "", "files");
    char why[96];
    expect(run(f, why) && T.start == indexOf("files") && T.screens[0].id == std::string("menu"), "start_not_first: start = files, menu first");
}

static void kind_names() {
    ScreenKind c;
    bool all = true;
    for (int i = 0; i < C_N; ++i) all &= kindFrom(kIds[i], c) && c == i && !strcmp(kindName((ScreenKind)i), kIds[i]);
    expect(all && !kindFrom("grimoire", c), "kind_names: round trip, unknown refused");
}

static std::string text(int x, int y, int w, int h, const std::string& t, const std::string& extra = "") {
    return "{\"type\":\"text\",\"rect\":[" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(w) + "," + std::to_string(h) +
           "],\"text\":\"" + t + "\"" + extra + "}";
}

static void refusals() {
    { Files f = valid(); f.erase("theme.json"); refuses(f, "theme.json missing", "manifest missing"); }
    { Files f = valid(); f.erase("screens/omens.json"); refuses(f, "screens/omens.json missing", "screen missing"); }
    { Files f = valid(); f["screens/omens.json"] = std::string(v2lim::MAX_SCREEN_FILE + 1, ' '); refuses(f, "screens/omens.json over 16384 bytes", "screen over cap"); }
    { Files f = valid(); f["theme.json"] = "{\"format\":2,"; refusesPrefix(f, "theme.json: unexpected end", "manifest json error"); }
    { Files f = valid(); f["screens/mesh.json"] = "{\"blocks\":[}"; refusesPrefix(f, "screens/mesh.json: ", "screen json error"); }
    { Files f = valid(); f["theme.json"] = manifest(allIds()) + "x"; refusesPrefix(f, "theme.json: trailing data", "manifest trailing data"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.replace(m.find("\"format\":2"), 10, "\"format\":1"); f["theme.json"] = m; refuses(f, "format must be 2", "format 1"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.replace(m.find("\"format\":2,"), 11, ""); f["theme.json"] = m; refuses(f, "format must be 2", "format absent"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.replace(m.find("waveshare35"), 11, "cyd"); f["theme.json"] = m; refuses(f, "board must be waveshare35", "board"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.replace(m.find("\"board\":\"waveshare35\","), 22, ""); f["theme.json"] = m; refuses(f, "board must be waveshare35", "board absent"); }
    { Files f = valid(); f["theme.json"] = manifest(allIds(), ",\"palette\":{}"); refuses(f, "unknown key \"palette\"", "unknown manifest key"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[" + v2min::scanGo() + "],\"fx\":1}"; refuses(f, "screens/scan.json: unknown key \"fx\"", "unknown screen key"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[{\"type\":\"text\",\"rect\":[0,0,100,20],\"text\":\"A\",\"fx\":1}]}"; refuses(f, "screens/scan.json: unknown key \"fx\"", "unknown block key"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.replace(m.find("\"start\":\"scan\","), 15, ""); f["theme.json"] = m; refuses(f, "missing \"start\"", "missing start"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.replace(m.find("\"name\":\"UMBRAVOX\","), 18, ""); f["theme.json"] = m; refuses(f, "missing \"name\"", "missing name"); }
    { Files f = valid(); f["theme.json"] = "{\"format\":2,\"board\":\"waveshare35\",\"name\":\"X\",\"author\":\"a\",\"start\":\"scan\"}"; refuses(f, "missing \"screens\"", "missing screens"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.replace(m.find("UMBRAVOX"), 8, "umbravox"); f["theme.json"] = m; refuses(f, "bad name", "lowercase name"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.replace(m.find("UMBRAVOX"), 8, std::string(21, 'A')); f["theme.json"] = m; refuses(f, "bad name", "name 21 chars"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.replace(m.find("UMBRAVOX"), 8, std::string(20, 'A')); f["theme.json"] = m; char why[96]; expect(run(f, why), "name 20 chars loads"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.replace(m.find("UMBRAVOX"), 8, ""); f["theme.json"] = m; refuses(f, "bad name", "empty name"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.replace(m.find("Em3ritus"), 8, std::string(25, 'a')); f["theme.json"] = m; refuses(f, "bad author", "author 25 chars"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.replace(m.find("Em3ritus"), 8, "a\\nb"); f["theme.json"] = m; refuses(f, "bad author", "author control char"); }
    { Files f = valid(); f["theme.json"] = manifest(allIds() + ",\"Bad\""); refuses(f, "bad screen id \"Bad\"", "uppercase id"); }
    { Files f = valid(); f["theme.json"] = manifest(allIds() + ",\"a_very_long_id_x\""); refuses(f, "bad screen id \"a_very_long_id_x\"", "16-char id"); }
    { Files f = valid(); f["theme.json"] = manifest(allIds() + ",\"\""); refuses(f, "bad screen id \"\"", "empty id"); }
    { Files f = valid(); f["theme.json"] = manifest(allIds() + ",\"../x\""); refuses(f, "bad screen id \"../x\"", "path id"); }
    { Files f = valid(); f["theme.json"] = manifest(allIds() + ",\"menu\""); refuses(f, "screen \"menu\" listed twice", "duplicate id"); }
    { Files f = valid(); f["theme.json"] = manifest(allIds(), "", "nowhere"); refuses(f, "start screen \"nowhere\" not listed", "start not listed"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[]}"; refuses(f, "screen \"scan\": no blocks", "no blocks"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"table\",\"rect\":[0,0,480,320]}]}"; refuses(f, "screen \"scan\": unknown block type \"table\"", "unknown type"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[{\"type\":\"text\",\"rect\":[0,0,480],\"text\":\"A\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect 3 ints"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[{\"type\":\"text\",\"rect\":[0,0,480,320,1],\"text\":\"A\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect 5 ints"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[{\"type\":\"text\",\"rect\":[0,0,0,320],\"text\":\"A\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect zero width"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[{\"type\":\"text\",\"rect\":[1,0,480,320],\"text\":\"A\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect off the right edge"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[{\"type\":\"text\",\"rect\":[-1,0,10,10],\"text\":\"A\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect negative x"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[{\"type\":\"text\",\"rect\":[0,0,2147483647,320],\"text\":\"A\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect huge w (no overflow)"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[{\"type\":\"text\",\"rect\":[0,0,480,\"320\"],\"text\":\"A\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect string"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"rect\":[0,0,480,320],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": missing \"type\"", "block without type"); }
    { Files f = valid(); std::string ids; for (const char* id : kIds) if (strcmp(id, "echoes")) { if (!ids.empty()) ids += ","; ids += std::string("\"") + id + "\""; }
      std::string scanNoEchoes;   // scan's go: buttons but the one to echoes (the same rects as v2min::scanGo)
      static const char* const to[9] = {"domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "files"};
      for (int k = 0; k < 9; ++k)
          if (strcmp(to[k], "echoes")) scanNoEchoes += std::string(scanNoEchoes.empty() ? "" : ",") + "{\"type\":\"button\",\"rect\":[" + std::to_string(8 + 52 * k) + ",52,44,44],\"label\":\"B\",\"on_tap\":\"go:" + to[k] + "\"}";
      f["screens/scan.json"] = v2min::engineFile("scan", scanNoEchoes);
      f["theme.json"] = manifest(ids); refuses(f, "engine screen \"echoes\" missing", "engine echoes missing"); }
}

static void limits() {
    { Files f = valid(); std::string ids = allIds();
      for (int i = 0; i < 22; ++i) { const std::string id = "x" + std::to_string(i); ids += ",\"" + id + "\""; f["screens/" + id + ".json"] = "{\"blocks\":[" + text(0, 0, 100, 20, "A") + "]}"; }
      f["theme.json"] = manifest(ids); refuses(f, "too many screens", "33 screens"); }
    { Files f = valid(); std::string b = text(0, 0, 100, 20, "A"), bl = b;
      for (int i = 1; i < 97; ++i) bl += "," + b;
      f["screens/scan.json"] = v2min::engineFile("scan", bl); refuses(f, "screen \"scan\": too many blocks", "97 blocks"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.resize(v2lim::MAX_MANIFEST, ' '); f["theme.json"] = m; char why[96];
      expect(run(f, why), std::string("manifest exactly at cap loads (") + why + ")"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.resize(v2lim::MAX_MANIFEST + 1, ' '); f["theme.json"] = m; refuses(f, "theme.json over 8192 bytes", "manifest one over cap"); }
}

static void truncated_screen_file() {
    const std::string full = v2min::engineFile("scan", v2min::scanGo());
    bool all = true;
    for (size_t n = 0; n < full.size(); ++n) {
        Files f = valid();
        f["screens/scan.json"] = full.substr(0, n);
        char why[96];
        if (run(f, why) || !why[0]) { all = false; printf("    prefix %zu accepted\n", n); }
    }
    expect(all, "truncated_screen_file: every prefix refused with a reason");
}

static void why_truncates() {
    Files f = valid(); f.erase("theme.json");
    char why[16]; memset(why, 'Z', sizeof why);
    Source src{&readMem, &f};
    checkDraft(src);
    const bool ok = load(src, T, scratch.data(), scratch.size(), why, 8);
    expect(!ok && strlen(why) == 7 && why[8] == 'Z', "why_truncates: 7 chars + NUL, nothing past the cap");
}

static void small_scratch() {
    Files f = valid(); char why[96];
    Source src{&readMem, &f};
    checkDraft(src, 100);
    expect(!load(src, T, scratch.data(), 100, why, sizeof why) && !strcmp(why, "loader scratch too small"), "small_scratch: refused, not overrun");
}

static void format_of() {
    const std::string m = manifest(allIds());
    expect(formatOf(m.data(), m.size()) == 2, "format_of: 2");
    expect(formatOf("{\"name\":\"x\",\"format\":1}", 23) == 1, "format_of: 1 after another key");
    expect(formatOf("garbage", 7) == 0, "format_of: garbage 0");
    expect(formatOf("{}", 2) == 0, "format_of: no key 0");
    expect(formatOf("{\"format\":\"2\"}", 14) == 0, "format_of: string 0");
}

// ---- stage 2: blocks, groups, sets, strings, assets, menu ----
// valid() plus a block-only screen "x" (its blocks given), reached from a button on the menu.
static Files withX(const std::string& xBlocks, const std::string& extra = "", const std::string& xKeys = "") {
    Files f = v2min::files(manifest(allIds() + ",\"x\"", extra),
                           {{"menu", "{\"type\":\"button\",\"rect\":[0,276,96,44],\"label\":\"X\",\"on_tap\":\"go:x\"}"}});
    f["screens/x.json"] = "{" + xKeys + "\"blocks\":[" + xBlocks + "]}";
    return f;
}
static bool loads(Files f, const std::string& name) {
    char why[96]; const bool ok = run(f, why);
    expect(ok, name + (ok ? "" : std::string(" (") + why + ")"));
    return ok;
}
static bool rectIs(const Rect16& r, int x, int y, int w, int h) { return r.x == x && r.y == y && r.w == w && r.h == h; }

static void blocks_parse() {
    const std::string xb = text(10, 10, 100, 20, "HELLO", ",\"ink\":\"bright\"") +
        ",{\"type\":\"value\",\"rect\":[10,40,100,20],\"source\":\"gps.fix\",\"ink\":\"#ff0000\"}"
        ",{\"type\":\"picture\",\"rect\":[10,70,16,16],\"art\":\"a.art\"}"
        ",{\"type\":\"button\",\"rect\":[10,100,60,44],\"label\":\"GO\",\"on_tap\":\"back\"}"
        ",{\"type\":\"group\",\"rect\":[100,100,200,60],\"bg\":\"panel\",\"blocks\":[" + text(10, 5, 50, 20, "IN") + "]}";
    Files f = withX(xb, ",\"art\":[\"a.art\"]", "\"bg\":\"panel\",");
    if (!loads(f, "blocks_parse: one block of each type loads")) return;
    const int x = indexOf("x");
    const Screen& sc = T.screens[x];
    expect(sc.n == 6, "blocks_parse: 6 blocks (group child flattened after the group)");
    const Block* b = &T.blocks[sc.first];
    expect(b[0].type == B_TEXT && b[1].type == B_VALUE && b[2].type == B_PICTURE && b[3].type == B_BUTTON && b[4].type == B_GROUP && b[5].type == B_TEXT,
           "blocks_parse: types in file order");
    expect(rectIs(b[0].r, 10, 10, 100, 20) && rectIs(b[5].r, 110, 105, 50, 20), "blocks_parse: absolute rects");
    expect(!strcmp(T.str(b[0].str), "HELLO") && !strcmp(T.str(b[3].str), "GO") && !strcmp(T.str(b[5].str), "IN"), "blocks_parse: strings");
    expect(b[0].ink.kind == 1 && b[0].ink.v == themepack::R_BRIGHT, "blocks_parse: ink bright -> role");
    expect(b[1].ink.kind == 2 && b[1].ink.v == 0xF800, "blocks_parse: #ff0000 -> RGB565");
    expect(b[1].source == 0 /* S_GPS_FIX */ && b[2].art == 0, "blocks_parse: source and art index");
    expect(b[0].align == AL_CENTER && b[0].valign == VA_MIDDLE && b[0].font == 0xFF && b[0].scale == 1 && b[0].fit == 0,
           "blocks_parse: defaults center/middle/5x7/scale 1");
    expect(b[4].bg.kind == 1 && b[4].bg.v == themepack::R_PANEL && b[5].group == (int)sc.first + 4 && b[0].group == -1,
           "blocks_parse: group bg and child's group index");
    expect(sc.bg.kind == 1 && sc.bg.v == themepack::R_PANEL, "blocks_parse: screen bg");
}

static void group_relative() {
    refuses(withX("{\"type\":\"group\",\"rect\":[100,100,200,60],\"blocks\":[" + text(190, 5, 20, 20, "A") + "]}"),
            "screen \"x\": block 1: outside its group", "group_relative: child past the right edge");
    refuses(withX("{\"type\":\"group\",\"rect\":[100,100,200,60],\"blocks\":[{\"type\":\"group\",\"rect\":[0,0,10,10]}]}"),
            "screen \"x\": group inside a group", "group_relative: group in a group");
    loads(withX("{\"type\":\"group\",\"rect\":[0,0,1,1]}"), "group_relative: a 1x1 group with no children loads");
}

// scanBlocks come first on the (engine) scan screen, then its go: buttons.
static Files withSet(const std::string& setBlocks, const std::string& scanBlocks) {
    Files f = v2min::files(manifest(allIds(), ",\"sets\":[\"bars\"]"), {{"scan", scanBlocks + "," + v2min::scanGo()}});
    f["sets/bars.json"] = "{\"blocks\":[" + setBlocks + "]}";
    return f;
}

static void sets_include() {
    const std::string first = text(0, 100, 100, 20, "S");   // scan's own first block
    const std::string two = text(0, 0, 100, 20, "A") + "," + text(0, 280, 100, 20, "B");
    if (loads(withSet(two, first + ",{\"include\":\"bars\"}"), "sets_include: loads")) {
        const Screen& sc = T.screens[indexOf("scan")];
        expect( T.blocks[sc.first].type == B_TEXT && sc.n == 12 && !strcmp(T.str(T.blocks[sc.first + 1].str), "A") &&
               !strcmp(T.str(T.blocks[sc.first + 2].str), "B"), "sets_include: its block, the set's two, then the nine go: buttons");
    }
    refuses(withSet(two, first + ",{\"include\":\"nope\"}"), "unknown set \"nope\"", "sets_include: unknown set");
    refuses(withSet(two + ",{\"include\":\"bars\"}", first), "sets/bars.json: a set cannot hold an include", "sets_include: include in a set");
    { Files f = withSet(two, first); f.erase("sets/bars.json"); refuses(f, "sets/bars.json missing", "sets_include: set file missing"); }
    { Files f = withSet(two, first); f["theme.json"] = manifest(allIds(), ",\"sets\":[\"a\",\"b\",\"c\",\"d\",\"e\"]"); refuses(f, "too many sets", "sets_include: 5 sets"); }
    {   const std::string grp = "{\"type\":\"group\",\"rect\":[0,0,480,44],\"blocks\":[" + text(0, 0, 100, 20, "G") + "]}";
        if (loads(withSet(grp, first + ",{\"include\":\"bars\"}"), "sets_include: a set with a group loads")) {
            const Screen& sc = T.screens[indexOf("scan")];
            expect(T.blocks[sc.first + 2].group == (int)sc.first + 1, "sets_include: the copied child points at the copied group");
        }
    }
    {   const std::string full = "{\"blocks\":[" + two + "]}";
        bool all = true;
        for (size_t n = 0; n < full.size(); ++n) {
            Files f = withSet(two, first);
            f["sets/bars.json"] = full.substr(0, n);
            char why[96];
            if (run(f, why) || !why[0]) { all = false; printf("    prefix %zu accepted\n", n); }
        }
        expect(all, "sets_include: every prefix of sets/bars.json refused");
    }
    {   std::string xb;
        for (int i = 0; i < 95; ++i) xb += text(0, 0, 100, 20, "T") + ",";
        xb += "{\"include\":\"bars\"}";
        Files f = withX(xb, ",\"sets\":[\"bars\"]");
        f["sets/bars.json"] = "{\"blocks\":[" + two + "]}";
        refuses(f, "screen \"x\": too many blocks", "sets_include: 97 blocks after include");
    }
}

static void strings_limit() {
    std::map<std::string, std::string> blocks;
    int k = 0;
    for (const char* id : kIds) {
        std::string b;
        for (int i = 0; i < 28; ++i) { char t[32]; snprintf(t, sizeof t, "%031d", k++); b += (i ? "," : "") + text(0, 0, 100, 20, t); }
        blocks[id] = b;
    }
    Files f = v2min::files(manifest(allIds()), blocks);
    refuses(f, "strings over 8192 bytes", "strings_limit: 308 x 31 chars");
    refuses(withX(text(0, 0, 100, 20, std::string(32, 'A'))), "screen \"x\": block 0: text too long", "strings_limit: 32 chars");
    loads(withX(text(0, 0, 100, 20, std::string(31, 'A'))), "strings_limit: 31 chars load");
}

static void sizes() {
    refuses(withX(text(0, 0, 7, 8, "A")), "screen \"x\": block 0: too small", "sizes: 7x8 text");
    loads(withX(text(0, 0, 8, 8, "A")), "sizes: 8x8 text loads");
}

static void fields() {
    refuses(withX(text(0, 0, 100, 20, "A", ",\"ink\":\"pink\"")), "screen \"x\": block 0: bad colour \"pink\"", "fields: role name");
    refuses(withX(text(0, 0, 100, 20, "A", ",\"ink\":\"#12345\"")), "screen \"x\": block 0: bad colour \"#12345\"", "fields: short hex");
    refuses(withX(text(0, 0, 100, 20, "A", ",\"align\":\"middle\"")), "screen \"x\": block 0: bad align", "fields: align");
    refuses(withX(text(0, 0, 100, 20, "A", ",\"valign\":\"center\"")), "screen \"x\": block 0: bad valign", "fields: valign");
    refuses(withX(text(0, 0, 100, 20, "A", ",\"scale\":5")), "screen \"x\": block 0: bad scale", "fields: scale 5");
    refuses(withX(text(0, 0, 100, 20, "A", ",\"fit\":0")), "screen \"x\": block 0: bad fit", "fields: fit 0");
    refuses(withX(text(0, 0, 100, 20, "A", ",\"underline\":{\"y\":3,\"when\":\"sometimes\"}")), "screen \"x\": block 0: bad when", "fields: when");
    refuses(withX("{\"type\":\"text\",\"rect\":[0,0,100,20]}"), "screen \"x\": block 0: missing \"text\"", "fields: text missing");
    refuses(withX("{\"type\":\"value\",\"rect\":[0,0,100,20]}"), "screen \"x\": block 0: missing \"source\"", "fields: source missing");
    refuses(withX("{\"type\":\"value\",\"rect\":[0,0,100,20],\"source\":\"gps.fox\"}"), "screen \"x\": block 0: unknown source \"gps.fox\"", "fields: unknown source");
    refuses(withX("{\"type\":\"value\",\"rect\":[0,0,100,20],\"source\":\"gps.fix\",\"show\":\"clock\"}"), "screen \"x\": block 0: bad show", "fields: show");
    refuses(withX("{\"type\":\"button\",\"rect\":[0,0,100,44],\"icon\":\"gear\",\"on_tap\":\"back\"}"), "screen \"x\": block 0: bad icon", "fields: icon");
    refuses(withX(text(0, 0, 100, 20, "A", ",\"source\":\"gps.fix\"")), "screens/x.json: unknown key \"source\"", "fields: a key of another type");
    refuses(withX("{\"type\":\"picture\",\"rect\":[0,0,16,16]}"), "screen \"x\": block 0: missing \"art\"", "fields: picture art missing");
    if (loads(withX("{\"type\":\"value\",\"rect\":[0,0,100,44],\"source\":\"rec.state\",\"template\":\"R {}\",\"show\":\"rec\",\"tones\":{\"alert\":\"#00ff00\"},"
                    "\"underline\":{\"y\":30,\"ink\":\"witchHi\",\"when\":\"on\"},\"align\":\"right\",\"valign\":\"bottom\",\"fit\":2}"), "fields: a full value block loads")) {
        const Block& b = T.blocks[T.screens[indexOf("x")].first];
        expect(b.source == 5 /* S_REC */ && b.show == SH_REC && !strcmp(T.str(b.str), "R {}") && b.value.tone[T_ALERT].kind == 2 && b.value.tone[T_ALERT].v == 0x07E0 &&
               b.value.tone[T_GOOD].kind == 1 && b.value.tone[T_GOOD].v == themepack::R_GREEN && b.ulY == 30 && b.ulWhen == UW_ON && b.ulInk.v == themepack::R_WITCHHI &&
               b.align == AL_RIGHT && b.valign == VA_BOTTOM && b.fit == 2, "fields: value fields stored");
    }
    if (loads(withX("{\"type\":\"value\",\"rect\":[0,0,100,44],\"source\":\"gps.fix\"}"), "fields: value default template")) {
        const Block& b = T.blocks[T.screens[indexOf("x")].first];
        expect(!strcmp(T.str(b.str), "{}") && b.show == SH_TEXT, "fields: template defaults to {}");
    }
    if (loads(withX("{\"type\":\"button\",\"rect\":[0,0,100,44],\"label\":\"A\",\"icon\":\"menu\",\"pressed\":{\"bg\":\"edge\"},\"selected\":{\"ink\":\"bright\"},\"on_tap\":\"back\"}"),
              "fields: button looks load")) {
        const Block& b = T.blocks[T.screens[indexOf("x")].first];
        expect(b.icon == IC_MENU && b.pressed.bg.v == themepack::R_EDGE && b.pressed.ink.kind == 0 && b.selected.ink.v == themepack::R_BRIGHT,
               "fields: button looks stored");
    }
    bool roles = true; Color c;
    for (int i = 0; i < themepack::N_COLORS; ++i) roles &= colourFrom(themepack::ROLE_KEYS[i], c) && c.kind == 1 && c.v == i;
    expect(roles && colourFrom("#FFffff", c) && c.kind == 2 && c.v == 0xFFFF && !colourFrom("#gg0000", c), "fields: role names equal themepack::ROLE_KEYS");
}

static void assets_listed() {
    refuses(withX(text(0, 0, 100, 20, "A", ",\"font\":\"big.fnt\"")), "font \"big.fnt\" not listed", "assets_listed: font not listed");
    if (loads(withX(text(0, 0, 100, 20, "A", ",\"font\":\"big.fnt\""), ",\"fonts\":[\"big.fnt\"]"), "assets_listed: listed font loads"))
        expect(T.blocks[T.screens[indexOf("x")].first].font == 0 && T.nFonts == 1 && !strcmp(T.fonts[0], "big.fnt"), "assets_listed: font index 0");
    refuses(withX(text(0, 0, 100, 20, "A"), ",\"art\":[\"Big.ART\"]"), "bad art file \"Big.ART\"", "assets_listed: bad art name");
    refuses(withX(text(0, 0, 100, 20, "A"), ",\"fonts\":[\"a.art\"]"), "bad font file \"a.art\"", "assets_listed: art name as a font");
    refuses(withX("{\"type\":\"picture\",\"rect\":[0,0,16,16],\"art\":\"b.art\"}", ",\"art\":[\"a.art\"]"), "art \"b.art\" not listed", "assets_listed: art not listed");
    refuses(withX("{\"type\":\"group\",\"rect\":[0,0,16,16],\"frame\":{\"art\":\"b.art\",\"slice\":[1,1,1,1]}}"), "art \"b.art\" not listed", "assets_listed: frame art not listed");
    {   std::string a; for (int i = 0; i < 17; ++i) a += std::string(i ? "," : "") + "\"a" + std::to_string(i) + ".art\"";
        refuses(withX(text(0, 0, 100, 20, "A"), ",\"art\":[" + a + "]"), "too many art files", "assets_listed: 17 art files"); }
    if (loads(withX("{\"type\":\"group\",\"rect\":[0,0,16,16],\"frame\":{\"art\":\"f.art\",\"slice\":[1,2,3,4]}}", ",\"art\":[\"a.art\",\"f.art\"]"), "assets_listed: frame loads")) {
        const Block& b = T.blocks[T.screens[indexOf("x")].first];
        expect(b.frame.art == 1 && b.frame.slice[0] == 1 && b.frame.slice[3] == 4 && T.nArt == 2, "assets_listed: frame art index and slice");
    }
}

static void menu_key() {
    refuses(withX(text(0, 0, 100, 20, "A"), ",\"menu\":\"hub\""), "menu screen \"hub\" not listed", "menu_key: not listed");
    if (loads(valid(), "menu_key: absent loads")) expect(T.menu == indexOf("menu"), "menu_key: absent = the engine menu screen");
    if (loads(withX(text(0, 0, 100, 20, "A"), ",\"menu\":\"x\""), "menu_key: x loads")) expect(T.menu == indexOf("x"), "menu_key: menu = x");
}

static void blocks_96_per_screen() {
    std::string b = text(0, 0, 100, 20, "T"), bl = b;
    for (int i = 1; i < 96; ++i) bl += "," + b;
    loads(withX(bl), "blocks_96_per_screen: 96 blocks load");
    refuses(withX(bl + "," + b), "screen \"x\": too many blocks", "blocks_96_per_screen: 97 refused");
    expect(v2lim::MAX_BLOCKS == 1024 && v2lim::MAX_BLOCKS_PER_SCREEN == 96, "blocks_96_per_screen: the limits");
}

static void theme_size() {
    printf("    sizeof(Theme) = %zu, sizeof(Block) = %zu\n", sizeof(Theme), sizeof(Block));
    expect(sizeof(Theme) <= 131072, "theme_size: Theme <= 128 KB");
}

static void text_y_and_underline_box() {
    if (loads(withX(text(0, 0, 100, 40, "A", ",\"text_y\":28,\"underline\":{\"y\":39,\"x\":10,\"w\":24}")), "text_y_and_underline_box: loads")) {
        const Block& b = T.blocks[T.screens[indexOf("x")].first];
        expect(b.textY == 28 && b.ulY == 39 && b.ulX == 10 && b.ulW == 24 && b.ulWhen == UW_ALWAYS, "text_y_and_underline_box: stored");
    }
    if (loads(withX(text(0, 0, 100, 40, "A")), "text_y_and_underline_box: defaults")) {
        const Block& b = T.blocks[T.screens[indexOf("x")].first];
        expect(b.textY == 0xFF && b.ulW == 0 && b.ulWhen == UW_NEVER, "text_y_and_underline_box: no text_y, label-wide underline");
    }
    refuses(withX(text(0, 0, 100, 40, "A", ",\"text_y\":128")), "screen \"x\": block 0: bad text_y", "text_y_and_underline_box: text_y 128");
    refuses(withX(text(0, 0, 100, 40, "A", ",\"underline\":{\"y\":3,\"w\":0}")), "screen \"x\": block 0: bad underline", "text_y_and_underline_box: w 0");
}


// ---- stage 3: engine screens, Scan blocks, new sources and actions ----
static std::string blk(const char* type, int x, int y, int w, int h, const std::string& extra = "") {
    return std::string("{\"type\":\"") + type + "\",\"rect\":[" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(w) + "," +
           std::to_string(h) + "]" + extra + "}";
}
// The built-in Scan's blocks (rects from uieng::builtinScan(480,320)); the first count opens Codex, so Codex stays reachable.
static std::string scanBlocks(const std::string& radar = "[188,56,209,209]") {
    return blk("count", 16, 52, 100, 68, ",\"source\":\"wifi.count\",\"on_tap\":\"filter:wifi\"") + "," +
           blk("badge", 124, 52, 62, 62) + "," + blk("channel", 364, 52, 100, 24) + "," +
           "{\"type\":\"radar\",\"rect\":" + radar + "}," + blk("spectrum", 398, 194, 66, 74) + "," +
           "{\"type\":\"button\",\"rect\":[0,276,96,44],\"label\":\"M\",\"on_tap\":\"menu\"}";
}
static Files withEngine(const std::string& blocks, const std::string& engine = "scan") {
    Files f = valid();
    f["screens/scan.json"] = "{\"engine\":\"" + engine + "\",\"blocks\":[" + blocks + "," + v2min::scanGo() + "]}";   // its go: buttons after
    return f;
}

static void engine_screen_loads() {
    if (!loads(withEngine(scanBlocks()), "engine_screen_loads: loads")) return;
    const int s = indexOf("scan");
    expect(T.wraps(s) == C_SCAN && T.screenFor(C_SCAN) == s && T.screens[s].engine == C_SCAN,
           "engine_screen_loads: wraps scan, screenFor(C_SCAN), engine scan");
    const Block* b = &T.blocks[T.screens[s].first];
    expect(b[0].type == B_COUNT && b[1].type == B_BADGE && b[2].type == B_CHANNEL && b[3].type == B_RADAR && b[4].type == B_SPECTRUM,
           "engine_screen_loads: the five scan block types in file order");
    expect(T.wraps(indexOf("menu")) == C_MENU && T.screens[indexOf("menu")].engine == C_MENU, "engine_screen_loads: the menu screen wraps the menu engine");
}

static void engine_rules() {
    refusesBadEngine(withEngine(scanBlocks(), "themes"), "themes", "engine_rules: engine themes");
    {   Files f = withX(scanBlocks());
        f["screens/x.json"] = "{\"engine\":\"scan\",\"blocks\":[" + scanBlocks() + "]}";
        refuses(f, "engine screen \"scan\" twice", "engine_rules: a second engine scan screen"); }
    {   Files f = valid();
        f["screens/scan.json"] = "{\"blocks\":[" + blk("button", 0, 0, 96, 44, ",\"label\":\"M\",\"on_tap\":\"menu\"") + "]}";
        refuses(f, "engine screen \"scan\" missing", "engine_rules: no scan engine screen at all"); }
}

static void scan_only_on_engine() {
    refuses(withX(blk("radar", 0, 0, 101, 101)), "screen \"x\": block 0: radar needs the scan screen", "scan_only_on_engine: radar on x");
    refuses(withX(blk("value", 0, 0, 100, 20, ",\"source\":\"wifi.count\"")), "screen \"x\": block 0: wifi.count needs the scan screen",
            "scan_only_on_engine: wifi.count on x");
    loads(withX(blk("value", 0, 0, 100, 20, ",\"source\":\"themes.pick\"")), "scan_only_on_engine: themes.pick anywhere");
    loads(withEngine(scanBlocks() + "," + blk("value", 0, 0, 100, 20, ",\"source\":\"scan.channel\"")), "scan_only_on_engine: scan.channel on the scan screen");
}

static void scan_block_sizes() {
    refuses(withEngine(scanBlocks() + "," + blk("radar", 0, 60, 101, 101)), "screen \"scan\": more than one radar", "one_radar");
    for (const char* bad : {"[0,60,52,52]", "[0,60,210,210]", "[0,60,100,101]"})
        refuses(withEngine(scanBlocks(bad)), "screen \"scan\": block 3: radar must be square, 53 to 209 px", (std::string("radar_size: ") + bad).c_str());
    loads(withEngine(scanBlocks("[0,60,53,53]")), "radar_size: 53 loads");
    loads(withEngine(scanBlocks("[0,60,209,209]")), "radar_size: 209 loads");
    refuses(withEngine(scanBlocks() + "," + blk("count", 0, 200, 47, 44, ",\"source\":\"ble.count\"")), "screen \"scan\": block 6: too small", "count_size: 47x44");
    loads(withEngine(scanBlocks() + "," + blk("count", 0, 200, 48, 44, ",\"source\":\"ble.count\"")), "count_size: 48x44 loads");
    refuses(withEngine(scanBlocks() + "," + blk("channel", 0, 200, 99, 24)), "screen \"scan\": block 6: too small", "channel_size: 99x24");
    refuses(withEngine(scanBlocks() + "," + blk("badge", 0, 200, 23, 24)), "screen \"scan\": block 6: too small", "badge_size: 23x24");
    loads(withEngine(scanBlocks() + "," + blk("badge", 0, 200, 24, 24)), "badge_size: 24x24 loads");
    refuses(withEngine(scanBlocks() + "," + blk("spectrum", 0, 200, 41, 22)), "screen \"scan\": block 6: too small", "spectrum_size: 41x22");
    loads(withEngine(scanBlocks() + "," + blk("spectrum", 0, 200, 42, 22)), "spectrum_size: 42x22 loads");
}

static void count_defaults() {
    refuses(withEngine(scanBlocks() + "," + blk("count", 0, 200, 100, 68)), "screen \"scan\": block 6: missing \"source\"", "count_defaults: source missing");
    refuses(withEngine(scanBlocks() + "," + blk("count", 0, 200, 100, 68, ",\"source\":\"gps.fix\"")), "screen \"scan\": block 6: bad source", "count_defaults: gps.fix");
    if (loads(withEngine(scanBlocks() + "," + blk("count", 0, 200, 100, 68, ",\"source\":\"wifi5.count\"")), "count_defaults: wifi5.count loads")) {
        const Block& b = T.blocks[T.screens[indexOf("scan")].first + 6];
        expect(!strcmp(T.str(b.str), "5 GHZ") && b.accent.kind == 1 && b.accent.v == themepack::R_ICE, "count_defaults: label 5 GHZ, accent ice");
    }
    if (loads(withEngine(scanBlocks() + "," + blk("count", 0, 200, 100, 68, ",\"source\":\"ble.count\",\"label\":\"BT\",\"accent\":\"red\"")), "count_defaults: label and accent load")) {
        const Block& b = T.blocks[T.screens[indexOf("scan")].first + 6];
        expect(!strcmp(T.str(b.str), "BT") && b.accent.v == themepack::R_RED, "count_defaults: label and accent stored");
    }
    refuses(withEngine(scanBlocks() + "," + blk("badge", 0, 200, 62, 62, ",\"accent\":\"red\"")), "screens/scan.json: unknown key \"accent\"", "count_defaults: accent only on count");
}

static void parse_new_actions() {
    const std::string tile = blk("count", 16, 52, 100, 68, ",\"source\":\"wifi.count\",\"on_tap\":\"");
    for (int k = 0; k < 3; ++k) {
        const char* f[] = {"filter:wifi", "filter:wifi5", "filter:ble"};
        if (loads(withEngine(blk("count", 16, 52, 100, 68, std::string(",\"source\":\"wifi.count\",\"on_tap\":\"") + f[k] + "\"") + "," + scanBlocks()), std::string("parse_new_actions: ") + f[k])) {
            const Block& b = T.blocks[T.screens[indexOf("scan")].first];
            expect(b.tap.kind == v2nav::ACT_FILTER && b.tap.arg == k, std::string("parse_new_actions: ") + f[k] + " -> ACT_FILTER " + std::to_string(k));
        }
    }
    refuses(withEngine(blk("count", 16, 52, 100, 68, ",\"source\":\"wifi.count\",\"on_tap\":\"filter:x\"") + "," + scanBlocks()),
            "screen \"scan\": block 0: unknown action \"filter:x\"", "parse_new_actions: filter:x");
    const char* ids[] = {"scan"};
    const struct { const char* s; uint8_t kind; } ok[] = {{"open:threat", v2nav::ACT_OPEN_THREAT}, {"theme.prev", v2nav::ACT_THEME_PREV},
                                                         {"theme.next", v2nav::ACT_THEME_NEXT}, {"theme.use", v2nav::ACT_THEME_USE}};
    for (auto& k : ok) {
        Action a{0, 0}; char why[64] = "";
        expect(v2nav::parseAction(k.s, ids, 1, a, why, sizeof why) && a.kind == k.kind, std::string("parse_new_actions: ") + k.s);
    }
}

static void text_y_bounds() {
    refuses(withX(text(0, 0, 100, 20, "A", ",\"text_y\":14")), "screen \"x\": block 0: text_y outside the block", "text_y_bounds: 14 + 7 > 20");
    loads(withX(text(0, 0, 100, 20, "A", ",\"text_y\":13")), "text_y_bounds: 13 + 7 = 20 loads");
    refuses(withX(text(0, 0, 100, 40, "A", ",\"text_y\":20,\"scale\":3")), "screen \"x\": block 0: text_y outside the block", "text_y_bounds: scale 3");
}
static void underline_bounds() {
    refuses(withX(text(0, 0, 100, 40, "A", ",\"underline\":{\"y\":30,\"x\":80,\"w\":21}")), "screen \"x\": block 0: underline outside the block", "underline_bounds: x + w = 101");
    loads(withX(text(0, 0, 100, 40, "A", ",\"underline\":{\"y\":30,\"x\":80,\"w\":20}")), "underline_bounds: x + w = 100 loads");
}

static void names_19() {
    loads(withX(text(0, 0, 100, 20, "A"), ",\"art\":[\"abcdefghijklmnopqrs.art\"]"), "names_19: 19 chars load");
    refuses(withX(text(0, 0, 100, 20, "A"), ",\"art\":[\"abcdefghijklmnopqrst.art\"]"), "bad art file \"abcdefghijklmnopqrst.art\"", "names_19: 20 refused");
}


// ---- stage 4: list blocks, row cells, colours, button edge/disabled, codex/echoes engine screens, actions ----
// Task 6's built-in Codex row template (row 380 wide, 44 high).
static std::string codexCells(int w = 396) {
    const std::string W = std::to_string(w);
    return "[{\"kind\":\"box\",\"rect\":[4,0," + std::to_string(w - 8) + ",1],\"ink\":\"edge\",\"skip_first\":true},"
           "{\"kind\":\"box\",\"rect\":[0,2,3,40],\"ink\":\"band\"},"
           "{\"kind\":\"text\",\"rect\":[10,6," + std::to_string(w - 60) + ",30],\"field\":\"name\",\"scale\":2,\"wrap\":2,\"ink\":\"text\",\"align\":\"left\"},"
           "{\"kind\":\"text\",\"rect\":[10,6,60,7],\"field\":\"hidden\",\"ink\":\"dim\",\"align\":\"left\"},"
           "{\"kind\":\"meter\",\"rect\":[" + std::to_string(w - 44) + ",22,23,16],\"field\":\"rssi\",\"ink\":\"band\",\"off\":\"edge\"},"
           "{\"kind\":\"text\",\"rect\":[" + std::to_string(w - 80) + ",6,76,7],\"field\":\"chan\",\"ink\":\"dim\",\"align\":\"right\"},"
           "{\"kind\":\"frame\",\"rect\":[1,1," + std::to_string(w - 2) + ",42],\"ink\":\"red\",\"when\":\"threat\"}]";
}
static std::string listBlk(const std::string& rect, const std::string& extra) { return "{\"type\":\"list\",\"rect\":" + rect + extra + "}"; }
static std::string codexList(const std::string& rect = "[0,88,396,132]", const std::string& extra = "") {
    return listBlk(rect, ",\"source\":\"codex.filtered\",\"row_h\":44,\"rows\":" + codexCells() + ",\"on_tap\":\"open\"" + extra);
}
static Files withCodex(const std::string& blocks) {
    Files f = valid();
    f["screens/codex.json"] = "{\"engine\":\"codex\",\"blocks\":[" + blocks + "]}";
    return f;
}
static std::string echoList(const std::string& rect, int rowH, const std::string& extra = "") {
    return listBlk(rect, ",\"source\":\"echoes.rows\",\"row_h\":" + std::to_string(rowH) +
                   ",\"rows\":[{\"kind\":\"text\",\"rect\":[3,3,100,7],\"field\":\"seeking\"}]" + extra);
}
static Files withEchoes(const std::string& blocks) {
    Files f = valid();
    f["screens/echoes.json"] = "{\"engine\":\"echoes\",\"blocks\":[" + blocks + "]}";
    return f;
}

static void list_loads() {
    if (!loads(withCodex(codexList()), "list_loads: a codex engine screen with a list loads")) return;
    const int s = indexOf("codex");
    const Block& b = T.blocks[T.screens[s].first];
    expect(b.type == B_LIST && rectIs(b.r, 0, 88, 396, 132) && b.source == v2data::S_CODEX_ROWS && b.rowH == 44 && b.nCells == 7 &&
           b.firstCell == 1 && b.tap.kind == v2nav::ACT_OPEN_ROW && T.nCells == 8, "list_loads: the list block's fields (domain's one cell comes first)");
    const Cell* c = &T.cells[b.firstCell];
    uint8_t fName = 0, fHidden = 0, fRssi = 0, fChan = 0, fThreat = 0;
    v2data::fieldFrom(v2data::S_CODEX_ROWS, "name", fName); v2data::fieldFrom(v2data::S_CODEX_ROWS, "hidden", fHidden);
    v2data::fieldFrom(v2data::S_CODEX_ROWS, "rssi", fRssi); v2data::fieldFrom(v2data::S_CODEX_ROWS, "chan", fChan);
    v2data::fieldFrom(v2data::S_CODEX_ROWS, "threat", fThreat);
    expect(c[0].kind == CK_BOX && c[0].skipFirst && rectIs(c[0].r, 4, 0, 388, 1) && c[0].ink.kind == 1 && c[0].ink.v == themepack::R_EDGE &&
           c[1].kind == CK_BOX && c[1].ink.kind == 4 && !c[1].skipFirst &&
           c[2].kind == CK_TEXT && c[2].field == fName && c[2].scale == 2 && c[2].wrap == 2 && c[2].align == AL_LEFT &&
           c[3].field == fHidden && c[4].kind == CK_METER && c[4].field == fRssi && c[4].off.v == themepack::R_EDGE && c[4].ink.kind == 4 &&
           c[5].field == fChan && c[5].align == AL_RIGHT && c[6].kind == CK_FRAME && c[6].when == fThreat && c[6].field == 0xFF,
           "list_loads: the cells pool in file order");
    expect(c[0].when == 0xFF && c[2].wrap == 2 && c[3].wrap == 1 && c[3].scale == 1, "list_loads: cell defaults (no when, wrap 1, scale 1)");
}

static void engine_codex_echoes() {
    Files f = withCodex(codexList());
    f["screens/echoes.json"] = "{\"engine\":\"echoes\",\"blocks\":[" + echoList("[8,84,464,140]", 70) + "]}";
    if (!loads(f, "engine_codex_echoes: loads")) return;
    expect(T.wraps(indexOf("codex")) == C_CODEX && T.screenFor(C_CODEX) == indexOf("codex") && T.screens[indexOf("codex")].engine == C_CODEX,
           "engine_codex_echoes: codex wraps C_CODEX");
    expect(T.wraps(indexOf("echoes")) == C_ECHOES && T.screenFor(C_ECHOES) == indexOf("echoes"), "engine_codex_echoes: echoes wraps C_ECHOES");
}

static void list_rules() {
    refuses(withCodex(codexList() + "," + codexList("[0,230,396,44]")), "screen \"codex\": more than one list", "list_rules: two lists");
    for (const char* rh : {"11", "161"})
        refuses(withCodex(listBlk("[0,88,396,132]", std::string(",\"source\":\"codex.filtered\",\"row_h\":") + rh + ",\"rows\":" + codexCells())),
                "screen \"codex\": block 0: row_h must be 12 to 160", std::string("list_rules: row_h ") + rh);
    refuses(withCodex(listBlk("[0,88,396,132]", ",\"source\":\"codex.filtered\",\"rows\":" + codexCells())),
            "screen \"codex\": block 0: row_h must be 12 to 160", "list_rules: row_h missing");
    refuses(withCodex(listBlk("[0,88,396,129]", ",\"source\":\"codex.filtered\",\"row_h\":43,\"rows\":[],\"on_tap\":\"open\"")),
            "screen \"codex\": block 0: a list with on_tap needs row_h of 44 or more", "list_rules: on_tap row_h 43");
    loads(withCodex(listBlk("[0,88,396,128]", ",\"source\":\"codex.filtered\",\"row_h\":16,\"rows\":[]")), "list_rules: 8 codex rows of 16 px load");
    refuses(withCodex(listBlk("[0,88,396,144]", ",\"source\":\"codex.filtered\",\"row_h\":16,\"rows\":[]")),
            "screen \"codex\": block 0: codex.filtered shows at most 8 rows", "list_rules: 9 codex rows refused");
    loads(withEchoes(echoList("[0,88,396,96]", 16)), "list_rules: 6 echo rows load");
    refuses(withEchoes(echoList("[0,88,396,112]", 16)), "screen \"echoes\": block 0: echoes.rows shows at most 6 rows", "list_rules: 7 echo rows refused");
    refuses(withCodex(listBlk("[0,88,396,132]", ",\"source\":\"codex.filtered\",\"row_h\":44,\"rows\":[{\"kind\":\"text\",\"rect\":[0,0,9,7],\"field\":\"ssid\"}]")),
            "screen \"codex\": block 0: unknown field \"ssid\"", "list_rules: unknown field");
    refuses(withCodex(listBlk("[0,88,396,132]", ",\"source\":\"codex.filtered\",\"row_h\":44,\"rows\":[{\"kind\":\"text\",\"rect\":[0,0,9,7],\"field\":\"seeking\"}]")),
            "screen \"codex\": block 0: unknown field \"seeking\"", "list_rules: another source's field");
    refuses(withCodex(listBlk("[0,88,396,132]", ",\"source\":\"codex.filtered\",\"row_h\":44,\"rows\":[{\"kind\":\"box\",\"rect\":[0,0,1,1]},{\"kind\":\"box\",\"rect\":[390,0,7,1]}]")),
            "screen \"codex\": block 0: cell 1 outside the row", "list_rules: cell past the row's width");
    refuses(withCodex(listBlk("[0,88,396,132]", ",\"source\":\"codex.filtered\",\"row_h\":44,\"rows\":[{\"kind\":\"box\",\"rect\":[0,40,1,5]}]")),
            "screen \"codex\": block 0: cell 0 outside the row", "list_rules: cell past the row's height");
    std::string thirteen = "[";
    for (int i = 0; i < 13; ++i) thirteen += std::string(i ? "," : "") + "{\"kind\":\"box\",\"rect\":[0,0,1,1]}";
    refuses(withCodex(listBlk("[0,88,396,132]", ",\"source\":\"codex.filtered\",\"row_h\":44,\"rows\":" + thirteen + "]")),
            "screen \"codex\": block 0: more than 12 cells", "list_rules: 13 cells");
    refuses(withCodex(codexList("[0,88,396,132]", ",\"on_hold\":\"menu\"")), "screen \"codex\": block 0: a list cannot have on_hold", "list_rules: on_hold");
    refuses(withCodex(codexList() + ",{\"type\":\"button\",\"rect\":[300,200,96,44],\"label\":\"B\",\"on_tap\":\"menu\"}"),
            "screen \"codex\": block 0: list overlaps block 1's tap", "list_rules: a tap block over the list");
    loads(withCodex(codexList() + ",{\"type\":\"text\",\"rect\":[300,200,96,20],\"text\":\"T\"}"), "list_rules: a text block over the list loads");
    refuses(withEchoes(echoList("[8,84,464,140]", 70, ",\"on_tap\":\"open\"")), "screen \"echoes\": block 0: echoes.rows rows cannot be opened", "list_rules: open on echoes");
    refuses(withCodex(listBlk("[0,88,396,132]", ",\"source\":\"codex.filtered\",\"row_h\":44,\"rows\":[{\"kind\":\"box\",\"rect\":[0,0,1,1],\"ink\":\"mix:void,panel,1/2\"},{\"kind\":\"box\",\"rect\":[0,0,1,1],\"ink\":\"#12345\"}]")),
            "screen \"codex\": block 0: bad colour \"#12345\"", "list_rules: a cell's bad colour");
}

static void list_needs_engine() {
    refuses(withX(codexList("[0,88,396,132]")), "screen \"x\": block 0: codex.filtered needs the codex screen", "list_needs_engine: codex.filtered on x");
    refuses(withX(blk("value", 0, 0, 100, 20, ",\"source\":\"codex.range\"")), "screen \"x\": block 0: codex.range needs the codex screen", "list_needs_engine: codex.range on x");
    refuses(withCodex(codexList() + "," + blk("value", 0, 0, 100, 20, ",\"source\":\"echoes.page\"")), "screen \"codex\": block 1: echoes.page needs the echoes screen", "list_needs_engine: echoes.page on codex");
    refuses(withX(blk("value", 0, 0, 100, 20, ",\"source\":\"wifi.count\"")), "screen \"x\": block 0: wifi.count needs the scan screen", "list_needs_engine: stage-3 message unchanged");
    for (const char* any : {"codex.filter", "selected.name", "selected.band"})
        loads(withX(blk("value", 0, 0, 100, 20, std::string(",\"source\":\"") + any + "\"")), std::string("list_needs_engine: ") + any + " anywhere");
    refuses(withCodex(codexList() + "," + blk("value", 0, 0, 100, 20, ",\"source\":\"codex.filtered\"")), "screen \"codex\": block 1: bad source", "list_needs_engine: a list source on a value");
}

static void colour_forms() {
    Color c{};
    expect(colourFrom("mix:void,panel,1/3", c) && c.kind == 3 && c.v == (uint16_t)(0 | 1 << 5 | 1 << 10 | 2 << 13), "colour_forms: mix:void,panel,1/3 -> kind 3, a|b<<5|n<<10|(d-1)<<13");
    expect(colourFrom("mix:witchHi,red,7/8", c) && c.kind == 3 && c.v == (uint16_t)(9 | 19 << 5 | 7 << 10 | 7 << 13), "colour_forms: mix:witchHi,red,7/8");
    for (const char* bad : {"mix:void,panel,3/3", "mix:x,panel,1/3", "mix:void,panel,0/3", "mix:void,panel,1/9", "mix:void,panel", "mix:void,panel,1/3x", "mix:#000000,panel,1/2", "band"})
        expect(!colourFrom(bad, c), std::string("colour_forms: refused ") + bad);
    refuses(withX(text(0, 0, 100, 40, "A", ",\"ink\":\"band\"")), "screen \"x\": block 0: ink \"band\" needs the detail screen", "colour_forms: band ink off the detail screen (stage 6a)");
    if (loads(withX(text(0, 0, 100, 40, "A", ",\"bg\":\"mix:void,panel,1/2\"")), "colour_forms: a mix bg loads"))
        expect(T.blocks[T.screens[indexOf("x")].first].bg.kind == 3, "colour_forms: stored as kind 3");
}

static void button_edge_disabled() {
    const std::string b = "{\"type\":\"button\",\"rect\":[0,0,96,44],\"label\":\"P\",\"on_tap\":\"menu\",\"edge\":\"edge\","
                          "\"pressed\":{\"edge\":\"witchHi\"},\"disabled\":{\"ink\":\"dim\",\"bg\":\"void\",\"edge\":\"grid\"},\"text_x\":27}";
    if (loads(withX(b), "button_edge_disabled: loads")) {
        const Block& k = T.blocks[T.screens[indexOf("x")].first];
        expect(k.edge.kind == 1 && k.edge.v == themepack::R_EDGE && k.pressed.edge.v == themepack::R_WITCHHI && k.disabled.ink.v == themepack::R_DIM &&
               k.disabled.bg.v == themepack::R_VOID && k.disabled.edge.v == themepack::R_GRID && k.textX == 27, "button_edge_disabled: edge, looks and text_x stored");
    }
    if (loads(withX(text(0, 0, 100, 40, "A")), "button_edge_disabled: defaults")) {
        const Block& k = T.blocks[T.screens[indexOf("x")].first];
        expect(k.edge.kind == 0 && k.disabled.ink.kind == 0 && k.textX == 0xFF, "button_edge_disabled: no edge, no disabled look, no text_x");
    }
    loads(withX(text(0, 0, 100, 40, "A", ",\"edge\":\"edge\"")), "button_edge_disabled: a text block may carry an edge (stage 6a: Detail's frames)");
    refuses(withX("{\"type\":\"value\",\"rect\":[0,0,100,40],\"source\":\"gps.fix\",\"edge\":\"edge\"}"), "screens/x.json: unknown key \"edge\"", "button_edge_disabled: edge not on a value");
    refuses(withX(text(0, 0, 100, 40, "A", ",\"text_x\":100")), "screen \"x\": block 0: text_x outside the block", "button_edge_disabled: text_x past the block");
}

static void parse_list_actions() {
    const char* ids[] = {"scan"};
    const struct { const char* s; uint8_t kind, arg; } ok[] = {{"open", v2nav::ACT_OPEN_ROW, 0}, {"page:prev", v2nav::ACT_PAGE, 0},
                                                              {"page:next", v2nav::ACT_PAGE, 1}, {"filter:located", v2nav::ACT_FILTER, 3}};
    for (auto& k : ok) {
        Action a{0, 0}; char why[64] = "";
        expect(v2nav::parseAction(k.s, ids, 1, a, why, sizeof why) && a.kind == k.kind && a.arg == k.arg, std::string("parse_list_actions: ") + k.s);
    }
    Action a{0, 0}; char why[64] = "";
    expect(!v2nav::parseAction("page:up", ids, 1, a, why, sizeof why) && !strcmp(why, "unknown action \"page:up\""), "parse_list_actions: page:up refused");
    refuses(withX(text(0, 0, 100, 44, "A", ",\"on_tap\":\"open\"")), "screen \"x\": block 0: open needs a list", "parse_list_actions: open on a text block");
    refuses(withX(text(0, 0, 100, 44, "A", ",\"on_tap\":\"page:next\"")), "screen \"x\": block 0: page needs a list", "parse_list_actions: page with no list");
    refuses(withCodex(listBlk("[0,88,396,132]", ",\"source\":\"codex.filtered\",\"row_h\":44,\"rows\":[],\"on_tap\":\"menu\"")),
            "screen \"codex\": block 0: a list's on_tap must be open", "parse_list_actions: a list's on_tap other than open");
    loads(withCodex(codexList() + ",{\"type\":\"button\",\"rect\":[400,88,76,44],\"label\":\"P\",\"on_tap\":\"page:prev\"}"), "parse_list_actions: page beside a list loads");
}

static void stage3_messages() {
    refuses(withX(blk("radar", 0, 0, 101, 101)), "screen \"x\": block 0: radar needs the scan screen", "stage3_messages: radar on x");
    refusesBadEngine(withEngine(scanBlocks(), "themes"), "themes", "stage3_messages: engine themes");
    Files f = withX(scanBlocks());
    f["screens/x.json"] = "{\"engine\":\"scan\",\"blocks\":[" + scanBlocks() + "]}";
    refuses(f, "engine screen \"scan\" twice", "stage3_messages: scan twice");
}

// ---- stage 4b: omens/files engine screens, modes, para blocks, list extensions, row actions ----
static Files withOmens(const std::string& blocks) {
    Files f = valid();
    f["screens/omens.json"] = "{\"engine\":\"omens\",\"blocks\":[" + blocks + "]}";
    return f;
}
static Files withFiles(const std::string& blocks) {
    Files f = valid();
    f["screens/files.json"] = "{\"engine\":\"files\",\"blocks\":[" + blocks + "]}";
    return f;
}
static std::string para(const std::string& src, int lineH, int lines, const std::string& extra = "", const std::string& rect = "[8,52,464,172]") {
    return "{\"type\":\"para\",\"rect\":" + rect + ",\"source\":\"" + src + "\",\"line_h\":" + std::to_string(lineH) +
           ",\"lines\":" + std::to_string(lines) + extra + "}";
}
static std::string fileCell(const std::string& extra) { return "{\"kind\":\"text\",\"rect\":[6,6,200,7],\"field\":\"title\"" + extra + "}"; }
static std::string fileList(const std::string& cells, const std::string& extra = "") {
    return listBlk("[8,52,464,132]", ",\"source\":\"files.rows\",\"row_h\":44,\"rows\":[" + cells + "]" + extra);
}
static std::string omenList(const std::string& cells, const std::string& extra = "") {
    return listBlk("[8,84,464,132]", ",\"source\":\"omens.rows\",\"row_h\":44,\"rows\":[" + cells + "]" + extra);
}
static const Block& first(const char* screen) { return T.blocks[T.screens[indexOf(screen)].first]; }

static void engine_omens_files() {
    if (loads(withOmens(text(8, 52, 100, 20, "OMENS")), "engine_omens_files: an omens engine screen loads"))
        expect(T.screens[indexOf("omens")].engine == C_OMENS && T.screenFor(C_OMENS) == indexOf("omens"), "engine_omens_files: omens wraps C_OMENS");
    if (loads(withFiles(text(8, 52, 100, 20, "FILES")), "engine_omens_files: a files engine screen loads"))
        expect(T.screens[indexOf("files")].engine == C_FILES && T.screenFor(C_FILES) == indexOf("files"), "engine_omens_files: files wraps C_FILES");
    refusesBadEngine(withEngine(scanBlocks(), "themes"), "themes", "engine_omens_files: engine themes");
    expect(v2data::engineOf(v2data::S_OMEN_LEVEL) == C_OMENS && v2data::engineOf(v2data::S_OMEN_ROWS) == C_OMENS &&
           v2data::engineOf(v2data::S_FILE_CSIZE) == C_FILES && v2data::engineOf(v2data::S_FILE_ROWS) == C_FILES &&
           v2data::engineOf(v2data::M_OMENS_DETAIL) == C_OMENS && v2data::engineOf(v2data::M_FILES_CONFIRM) == C_FILES,
           "engine_omens_files: engineOf for the new sources and modes");
    const char* names[] = {"omens.rows", "files.rows", "omens.level", "omens.detail", "omens.detail_page", "files.status", "files.range",
                           "files.delete", "files.confirm_name", "files.confirm_size"};
    const v2data::Src srcs[] = {v2data::S_OMEN_ROWS, v2data::S_FILE_ROWS, v2data::S_OMEN_LEVEL, v2data::S_OMEN_DETAIL, v2data::S_OMEN_DPAGE,
                                v2data::S_FILE_STATUS, v2data::S_FILE_RANGE, v2data::S_FILE_DELETE, v2data::S_FILE_CNAME, v2data::S_FILE_CSIZE};
    for (int i = 0; i < 10; ++i) { v2data::Src s; expect(v2data::srcFrom(names[i], s) && s == srcs[i], std::string("engine_omens_files: source ") + names[i]); }
    expect(v2data::paraSrc(v2data::S_OMEN_DETAIL) && v2data::paraSrc(v2data::S_FILE_CNAME) && !v2data::paraSrc(v2data::S_OMEN_LEVEL) &&
           !v2data::paraSrc(v2data::S_FILE_ROWS), "engine_omens_files: paraSrc");
    const v2list::Spec* o = v2list::spec(v2data::S_OMEN_ROWS);
    const v2list::Spec* f = v2list::spec(v2data::S_FILE_ROWS);
    expect(o && o->window == 6 && o->keyed && !o->indexKey && o->engine == C_OMENS && o->rowAction == v2nav::ACT_OPEN_ROW && o->nFields == 6,
           "engine_omens_files: omens.rows spec (window 6, keyed by id, open)");
    expect(f && f->window == 4 && !f->keyed && f->indexKey && f->engine == C_FILES && f->rowAction == v2nav::ACT_SELECT && f->nFields == 5,
           "engine_omens_files: files.rows spec (window 4, keyed by index, select)");
    uint8_t k = 0;
    expect(v2data::fieldFrom(v2data::S_OMEN_ROWS, "test", k) && v2data::fieldIsFlag(v2data::S_OMEN_ROWS, k) &&
           v2data::fieldFrom(v2data::S_OMEN_ROWS, "located", k) && v2data::fieldIsFlag(v2data::S_OMEN_ROWS, k) &&
           v2data::fieldFrom(v2data::S_OMEN_ROWS, "conf", k) && !v2data::fieldIsFlag(v2data::S_OMEN_ROWS, k) &&
           v2data::fieldFrom(v2data::S_FILE_ROWS, "active", k) && v2data::fieldIsFlag(v2data::S_FILE_ROWS, k) &&
           v2data::fieldFrom(v2data::S_FILE_ROWS, "selected", k) && v2data::fieldIsFlag(v2data::S_FILE_ROWS, k) &&
           v2data::fieldFrom(v2data::S_FILE_ROWS, "size", k) && !v2data::fieldIsFlag(v2data::S_FILE_ROWS, k),
           "engine_omens_files: decision 9 fields and flags");
}

static void mode_keys() {
    if (loads(withFiles(text(8, 52, 100, 20, "A", ",\"when\":\"!files.confirm\"") + "," + text(8, 80, 100, 20, "B")), "mode_keys: !files.confirm loads")) {
        const Block* b = &T.blocks[T.screens[indexOf("files")].first];
        expect(b[0].mode == v2data::M_FILES_CONFIRM && b[0].modeNot, "mode_keys: mode files.confirm, negated");
        expect(b[1].mode == v2data::M_NONE && !b[1].modeNot, "mode_keys: no when -> M_NONE");
    }
    if (loads(withOmens(text(8, 52, 100, 20, "A", ",\"when\":\"omens.detail\"")), "mode_keys: omens.detail loads"))
        expect(first("omens").mode == v2data::M_OMENS_DETAIL && !first("omens").modeNot, "mode_keys: mode omens.detail");
    {   Block z; memset(&z, 0, sizeof z); const Block v{};
        expect(z.mode == v2data::M_NONE && !z.modeNot && v.mode == v2data::M_NONE && v2data::M_NONE == 0 &&
               v2data::engineOf(v2data::M_NONE) == C_N && !strcmp(v2data::modeName(v2data::M_NONE), ""),
               "mode_keys: a zeroed / value-initialised Block has no mode"); }
    {   v2data::Mode m; expect(!v2data::modeFrom("", m), "mode_keys: \"\" names no mode"); }
    refuses(withFiles(text(8, 52, 100, 20, "A", ",\"when\":\"omens.detail\"")), "screen \"files\": block 0: omens.detail needs the omens screen",
            "mode_keys: omens.detail on files");
    refuses(withX(text(8, 52, 100, 20, "A", ",\"when\":\"!files.confirm\"")), "screen \"x\": block 0: files.confirm needs the files screen",
            "mode_keys: files.confirm on a plain screen");
    for (const char* bad : {"scan.detail", "!", "!!files.confirm", "files.confirm "})
        refuses(withFiles(text(8, 52, 100, 20, "A", std::string(",\"when\":\"") + bad + "\"")), "screen \"files\": block 0: bad when",
                std::string("mode_keys: unknown mode ") + bad);
}

static void para_keys() {
    if (loads(withOmens(para("omens.detail", 20, 8, ",\"text_x\":4,\"scale\":2,\"ink\":\"bright\",\"font\":\"5x7\"")), "para_keys: a para block loads")) {
        const Block& b = first("omens");
        expect(b.type == B_PARA && b.source == v2data::S_OMEN_DETAIL && b.para.lineH == 20 && b.para.lines == 8 && b.para.textX == 4 &&
               b.scale == 2 && b.ink.v == themepack::R_BRIGHT, "para_keys: stored");
    }
    if (loads(withFiles(para("files.confirm_name", 10, 2)), "para_keys: files.confirm_name on files"))
        expect(first("files").para.textX == 0, "para_keys: text_x defaults to 0");
    for (int lh : {7, 65})
        refuses(withOmens(para("omens.detail", lh, 8)), "screen \"omens\": block 0: line_h must be 8 to 64", "para_keys: line_h " + std::to_string(lh));
    for (int n : {0, 17})
        refuses(withOmens(para("omens.detail", 20, n)), "screen \"omens\": block 0: lines must be 1 to 16", "para_keys: lines " + std::to_string(n));
    refuses(withOmens("{\"type\":\"para\",\"rect\":[8,52,464,172],\"source\":\"omens.detail\",\"lines\":8}"),
            "screen \"omens\": block 0: line_h must be 8 to 64", "para_keys: line_h missing");
    refuses(withOmens("{\"type\":\"para\",\"rect\":[8,52,464,172],\"source\":\"omens.detail\",\"line_h\":20}"),
            "screen \"omens\": block 0: lines must be 1 to 16", "para_keys: lines missing");
    refuses(withOmens("{\"type\":\"para\",\"rect\":[8,52,464,172],\"line_h\":20,\"lines\":8}"),
            "screen \"omens\": block 0: missing \"source\"", "para_keys: source missing");
    refuses(withOmens(para("omens.level", 20, 8)), "screen \"omens\": block 0: bad source", "para_keys: a non-para source");
    refuses(withOmens(blk("value", 8, 52, 100, 20, ",\"source\":\"omens.detail\"")), "screen \"omens\": block 0: bad source", "para_keys: a para source on a value");
    refuses(withOmens(para("files.confirm_name", 10, 2)), "screen \"omens\": block 0: files.confirm_name needs the files screen", "para_keys: wrong screen");
    refuses(withOmens(para("omens.detail", 20, 8, ",\"text_x\":4,\"scale\":2", "[8,52,16,172]")), "screen \"omens\": block 0: too small", "para_keys: no column fits");
    refuses(withOmens(para("omens.detail", 20, 8, ",\"on_tap\":\"menu\"")), "screens/omens.json: unknown key \"on_tap\"", "para_keys: no taps");
}

// A para's "align" (Task 7): each line on its own; left by default; refused on any other word.
static void para_align() {
    if (loads(withFiles(para("files.confirm_name", 12, 2)), "para_align: no align loads"))
        expect(first("files").align == AL_LEFT, "para_align: left by default");
    const char* const words[3] = {"left", "center", "right"};
    for (int i = 0; i < 3; ++i)
        if (loads(withFiles(para("files.confirm_name", 12, 2, std::string(",\"align\":\"") + words[i] + "\"")), std::string("para_align: ") + words[i] + " loads"))
            expect(first("files").align == (Align)i, std::string("para_align: ") + words[i] + " stored");
    refuses(withFiles(para("files.confirm_name", 12, 2, ",\"align\":\"middle\"")), "screen \"files\": block 0: bad align", "para_align: a bad word");
    refusesPrefix(withFiles(para("files.confirm_name", 12, 2, ",\"align\":3")), "screens/files.json", "para_align: not a string");
}

static void list_ext_keys() {
    const std::string scroll = ",\"empty_y\":40,\"empty_y2\":60,\"ink2\":\"dim\",\"scrollbar\":{\"x\":-3,\"w\":2,\"track\":\"edge\",\"thumb\":\"witchHi\"}";
    if (loads(withFiles(fileList(fileCell("") + ",{\"kind\":\"text\",\"rect\":[0,25,458,7],\"field\":\"kind\",\"before\":\"size\",\"gap\":10,\"when\":\"!selected\"}", scroll)),
              "list_ext_keys: empty_y2, ink2, scrollbar, before, gap, !when load")) {
        const Block& b = first("files");
        expect(b.list.empty2Y == 60 && b.list.ink2.kind == 1 && b.list.ink2.v == themepack::R_DIM && b.list.bar.on && b.list.bar.x == -3 &&
               b.list.bar.w == 2 && b.list.bar.track.v == themepack::R_EDGE && b.list.bar.thumb.v == themepack::R_WITCHHI, "list_ext_keys: list fields stored");
        const Cell* c = &T.cells[b.firstCell];
        uint8_t fSize = 0, fSel = 0;
        v2data::fieldFrom(v2data::S_FILE_ROWS, "size", fSize); v2data::fieldFrom(v2data::S_FILE_ROWS, "selected", fSel);
        expect(c[1].before == fSize && c[1].gap == 10 && c[1].when == fSel && c[1].whenNot, "list_ext_keys: before, gap, negated when stored");
        expect(c[0].before == 0xFF && c[0].gap == 8 && !c[0].whenNot, "list_ext_keys: cell defaults (no before, gap 8)");
    }
    if (loads(withFiles(fileList(fileCell(""))), "list_ext_keys: defaults")) {
        const Block& b = first("files");
        expect(b.list.empty2Y == 0xFF && b.list.ink2.kind == 0 && !b.list.bar.on, "list_ext_keys: no empty_y2, ink2 or scrollbar");
    }
    for (int w : {0, 5})
        refuses(withFiles(fileList(fileCell(""), ",\"scrollbar\":{\"x\":-3,\"w\":" + std::to_string(w) + "}")), "screen \"files\": block 0: bad scrollbar",
                "list_ext_keys: scrollbar w " + std::to_string(w));
    refuses(withFiles(fileList(fileCell(""), ",\"scrollbar\":{\"x\":-3}")), "screen \"files\": block 0: bad scrollbar", "list_ext_keys: scrollbar w missing");
    refuses(withFiles(fileList(fileCell(""), ",\"scrollbar\":{\"x\":-3,\"w\":2,\"y\":1}")), "screen \"files\": block 0: bad scrollbar", "list_ext_keys: scrollbar unknown key");
    refuses(withFiles(fileList(fileCell(""), ",\"scrollbar\":{\"x\":20,\"w\":2}")), "screen \"files\": block 0: bad scrollbar", "list_ext_keys: scrollbar off the panel");
    refuses(withFiles(fileList(fileCell(""), ",\"empty_y2\":130")), "screen \"files\": block 0: empty_y2 outside the block", "list_ext_keys: empty_y2 past the list");
    refuses(withFiles(fileList(fileCell(",\"before\":\"active\""))), "screen \"files\": block 0: cell 0: bad before", "list_ext_keys: before names a flag field");
    refuses(withFiles(fileList("{\"kind\":\"box\",\"rect\":[0,0,4,4],\"before\":\"size\"}")), "screen \"files\": block 0: cell 0: bad before", "list_ext_keys: before on a box");
    refuses(withFiles(fileList("{\"kind\":\"text\",\"rect\":[0,25,458,7],\"field\":\"size\",\"before\":\"size\"}")),
            "screen \"files\": block 0: cell 0: bad before", "list_ext_keys: before names its own field");
    refuses(withFiles(fileList(fileCell(",\"before\":\"sz\""))), "screen \"files\": block 0: unknown field \"sz\"", "list_ext_keys: before unknown field");
    refuses(withFiles(fileList(fileCell(",\"before\":\"size\",\"gap\":33"))), "screen \"files\": block 0: bad gap", "list_ext_keys: gap 33");
    refuses(withFiles(fileList(fileCell(",\"when\":\"!sz\""))), "screen \"files\": block 0: unknown field \"sz\"", "list_ext_keys: negated unknown field");
    refuses(withCodex(listBlk("[0,88,396,132]", ",\"source\":\"codex.filtered\",\"row_h\":44,\"rows\":[{\"kind\":\"box\",\"rect\":[0,0,3,40],\"ink\":\"conf\"}]")),
            "screen \"codex\": block 0: bad colour \"conf\"", "list_ext_keys: conf on codex.filtered");
    refuses(withOmens(omenList("{\"kind\":\"box\",\"rect\":[0,0,3,40],\"ink\":\"band\"}")), "screen \"omens\": block 0: bad colour \"band\"", "list_ext_keys: band on omens.rows");
    if (loads(withOmens(omenList("{\"kind\":\"box\",\"rect\":[0,0,3,40],\"ink\":\"conf\"},{\"kind\":\"text\",\"rect\":[6,6,200,7],\"field\":\"omen\",\"ink\":\"conf\"}")),
              "list_ext_keys: conf on omens.rows loads"))
        expect(T.cells[first("omens").firstCell].ink.kind == 4, "list_ext_keys: conf is colour kind 4");
    refuses(withOmens(text(8, 52, 100, 20, "A", ",\"scrollbar\":{\"x\":0,\"w\":2}")), "screens/omens.json: unknown key \"scrollbar\"", "list_ext_keys: scrollbar only on a list");
}

static void row_actions() {
    const char* ids[] = {"scan"};
    Action a{0, 0}; char why[64] = "";
    expect(v2nav::parseAction("select", ids, 1, a, why, sizeof why) && a.kind == v2nav::ACT_SELECT, "row_actions: select parses");
    if (loads(withFiles(fileList(fileCell(""), ",\"on_tap\":\"select\"")), "row_actions: select on files.rows loads"))
        expect(first("files").tap.kind == v2nav::ACT_SELECT, "row_actions: stored as ACT_SELECT");
    if (loads(withOmens(omenList("{\"kind\":\"text\",\"rect\":[6,6,200,7],\"field\":\"omen\"}", ",\"on_tap\":\"open\"")), "row_actions: open on omens.rows loads"))
        expect(first("omens").tap.kind == v2nav::ACT_OPEN_ROW, "row_actions: stored as ACT_OPEN_ROW");
    refuses(withFiles(fileList(fileCell(""), ",\"on_tap\":\"open\"")), "screen \"files\": block 0: files.rows rows cannot be opened", "row_actions: open on files.rows");
    refuses(withCodex(listBlk("[0,88,396,132]", ",\"source\":\"codex.filtered\",\"row_h\":44,\"rows\":[],\"on_tap\":\"select\"")),
            "screen \"codex\": block 0: codex.filtered rows cannot be selected", "row_actions: select on codex.filtered");
    refuses(withFiles(text(8, 52, 100, 44, "A", ",\"on_tap\":\"select\"")), "screen \"files\": block 0: select needs a list", "row_actions: select on a text block");
}

static void new_actions_need_screen() {
    const char* ids[] = {"scan"};
    const struct { const char* s; uint8_t kind; ScreenKind eng; } ok[] = {
        {"alert.test", v2nav::ACT_ALERT_TEST, C_OMENS}, {"alert.close", v2nav::ACT_ALERT_CLOSE, C_OMENS},
        {"files.refresh", v2nav::ACT_FILES_REFRESH, C_FILES}, {"files.delete", v2nav::ACT_FILES_DELETE, C_FILES},
        {"files.yes", v2nav::ACT_FILES_YES, C_FILES}, {"files.no", v2nav::ACT_FILES_NO, C_FILES}};
    for (auto& k : ok) {
        Action a{0, 0}; char why[64] = "";
        expect(v2nav::parseAction(k.s, ids, 1, a, why, sizeof why) && a.kind == k.kind && v2nav::actionEngine(a.kind) == k.eng,
               std::string("new_actions_need_screen: ") + k.s + " parses, needs its screen");
        const std::string btn = "{\"type\":\"button\",\"rect\":[8,224,96,44],\"label\":\"B\",\"on_tap\":\"" + std::string(k.s) + "\"}";
        loads(k.eng == C_OMENS ? withOmens(btn) : withFiles(btn), std::string("new_actions_need_screen: ") + k.s + " on its screen");
    }
    refuses(withCodex(codexList() + ",{\"type\":\"button\",\"rect\":[400,224,76,44],\"label\":\"T\",\"on_tap\":\"alert.test\"}"),
            "screen \"codex\": block 1: alert.test needs the omens screen", "new_actions_need_screen: alert.test on codex");
    refuses(withOmens("{\"type\":\"button\",\"rect\":[8,224,96,44],\"label\":\"B\",\"on_hold\":\"files.yes\",\"on_tap\":\"menu\"}"),
            "screen \"omens\": block 0: files.yes needs the files screen", "new_actions_need_screen: files.yes on_hold on omens");
}

// ---- stage 5: mesh/domain engine screens, their sources, modes and actions, the map block, para "fit" ----
static Files withMesh(const std::string& blocks) {
    Files f = valid();
    f["screens/mesh.json"] = "{\"engine\":\"mesh\",\"blocks\":[" + blocks + "]}";
    return f;
}
static Files withDomain(const std::string& blocks) {
    Files f = valid();
    f["screens/domain.json"] = "{\"engine\":\"domain\",\"blocks\":[" + blocks + "]}";
    return f;
}
static std::string button(const std::string& act, const std::string& rect = "[8,224,96,44]") {
    return "{\"type\":\"button\",\"rect\":" + rect + ",\"label\":\"B\",\"on_tap\":\"" + act + "\"}";
}
static const char kMapSize[] = "map must be 104 to 464 px wide, 80 to 216 tall";

static void engine_mesh_domain() {
    if (loads(withMesh(text(8, 52, 100, 20, "MESH")), "engine_mesh_domain: a mesh engine screen loads"))
        expect(T.screens[indexOf("mesh")].engine == C_MESH && T.screenFor(C_MESH) == indexOf("mesh"), "engine_mesh_domain: mesh wraps C_MESH");
    if (loads(withDomain(text(8, 52, 100, 20, "DOMAIN")), "engine_mesh_domain: a domain engine screen loads"))
        expect(T.screens[indexOf("domain")].engine == C_DOMAIN && T.screenFor(C_DOMAIN) == indexOf("domain"), "engine_mesh_domain: domain wraps C_DOMAIN");
    refusesBadEngine(withEngine(scanBlocks(), "themes"), "themes", "engine_mesh_domain: engine themes");
}

static void mesh_modes() {
    const char* names[] = {"mesh.handheld", "mesh.node", "mesh.node_ok", "mesh.node_stale", "mesh.network", "mesh.scanning", "mesh.connection", "mesh.pairing"};
    const v2data::Mode modes[] = {v2data::M_MESH_HANDHELD, v2data::M_MESH_NODE, v2data::M_MESH_NODE_OK, v2data::M_MESH_NODE_STALE,
                                  v2data::M_MESH_NETWORK, v2data::M_MESH_SCANNING, v2data::M_MESH_CONNECTION, v2data::M_MESH_PAIRING};
    for (int i = 0; i < 8; ++i) {
        v2data::Mode m;
        expect(v2data::modeFrom(names[i], m) && m == modes[i] && v2data::engineOf(m) == C_MESH && !strcmp(v2data::modeName(m), names[i]),
               std::string("mesh_modes: ") + names[i] + " names its mode, on mesh");
    }
    expect(v2data::M_N <= 64, "mesh_modes: the modes fit the 64-bit mask");
    {   // stage 5 Task 7: domain.empty (v1's "NO LOCATED APs" panel) and domain.header (the contacts count line), Domain only
        v2data::Mode m; v2data::Src s;
        expect(v2data::modeFrom("domain.empty", m) && m == v2data::M_DOMAIN_EMPTY && v2data::engineOf(m) == C_DOMAIN, "domain_modes: domain.empty names its mode, on domain");
        expect(v2data::srcFrom("domain.header", s) && s == v2data::S_DOMAIN_HEADER && v2data::engineOf(s) == C_DOMAIN && !v2data::paraSrc(s), "domain_modes: domain.header is a value on domain");
        loads(withDomain(text(8, 52, 100, 20, "A", ",\"when\":\"domain.empty\"")), "domain_modes: domain.empty loads on domain");
        refuses(withMesh(text(8, 52, 100, 20, "A", ",\"when\":\"domain.empty\"")), "screen \"mesh\": block 0: domain.empty needs the domain screen", "domain_modes: domain.empty on mesh");
    }
    if (loads(withMesh(text(8, 52, 100, 20, "A", ",\"when\":\"mesh.node_stale\"")), "mesh_modes: mesh.node_stale loads"))
        expect(first("mesh").mode == v2data::M_MESH_NODE_STALE && !first("mesh").modeNot, "mesh_modes: stored");
    loads(withMesh(text(8, 52, 100, 20, "A", ",\"when\":\"!mesh.pairing\"")), "mesh_modes: !mesh.pairing loads");
    refuses(withDomain(text(8, 52, 100, 20, "A", ",\"when\":\"mesh.node\"")), "screen \"domain\": block 0: mesh.node needs the mesh screen",
            "mesh_modes: mesh.node on domain");
    refuses(withX(text(8, 52, 100, 20, "A", ",\"when\":\"!mesh.handheld\"")), "screen \"x\": block 0: mesh.handheld needs the mesh screen",
            "mesh_modes: mesh.handheld on a plain screen");
    refuses(withMesh(text(8, 52, 100, 20, "A", ",\"when\":\"mesh.stale\"")), "screen \"mesh\": block 0: bad when", "mesh_modes: no mesh.stale mode");
}

static void mesh_sources() {
    const char* names[] = {"mesh.title", "mesh.hint", "mesh.line0", "mesh.lines", "mesh.enroll", "mesh.help", "domain.rows", "domain.range"};
    const v2data::Src srcs[] = {v2data::S_MESH_TITLE, v2data::S_MESH_HINT, v2data::S_MESH_LINE0, v2data::S_MESH_LINES, v2data::S_MESH_ENROLL,
                                v2data::S_MESH_HELP, v2data::S_DOMAIN_ROWS, v2data::S_DOMAIN_RANGE};
    for (int i = 0; i < 8; ++i) {
        v2data::Src s;
        expect(v2data::srcFrom(names[i], s) && s == srcs[i] && v2data::engineOf(s) == (i < 6 ? C_MESH : C_DOMAIN),
               std::string("mesh_sources: ") + names[i] + " on its screen");
    }
    expect(v2data::paraSrc(v2data::S_MESH_LINES) && v2data::paraSrc(v2data::S_MESH_HELP) && !v2data::paraSrc(v2data::S_MESH_TITLE) &&
           !v2data::paraSrc(v2data::S_MESH_LINE0) && !v2data::paraSrc(v2data::S_DOMAIN_RANGE), "mesh_sources: paraSrc");
    refuses(withMesh(blk("value", 8, 52, 100, 20, ",\"source\":\"mesh.lines\"")), "screen \"mesh\": block 0: bad source", "mesh_sources: mesh.lines on a value");
    refuses(withMesh(blk("value", 8, 52, 100, 20, ",\"source\":\"mesh.help\"")), "screen \"mesh\": block 0: bad source", "mesh_sources: mesh.help on a value");
    loads(withMesh(para("mesh.help", 12, 1)), "mesh_sources: mesh.help on a para");
    loads(withMesh(para("mesh.lines", 16, 4)), "mesh_sources: mesh.lines on a para");
    refuses(withMesh(para("mesh.title", 12, 1)), "screen \"mesh\": block 0: bad source", "mesh_sources: mesh.title on a para");
    for (const char* v : {"mesh.title", "mesh.hint", "mesh.line0", "mesh.enroll"})
        loads(withMesh(blk("value", 8, 52, 100, 20, std::string(",\"source\":\"") + v + "\"")), std::string("mesh_sources: ") + v + " on a value");
    loads(withDomain(blk("value", 8, 52, 100, 20, ",\"source\":\"domain.range\"")), "mesh_sources: domain.range on a value");
    refuses(withDomain(blk("value", 8, 52, 100, 20, ",\"source\":\"mesh.title\"")), "screen \"domain\": block 0: mesh.title needs the mesh screen",
            "mesh_sources: mesh.title on domain");
    refuses(withMesh(blk("value", 8, 52, 100, 20, ",\"source\":\"domain.range\"")), "screen \"mesh\": block 0: domain.range needs the domain screen",
            "mesh_sources: domain.range on mesh");
    for (const char* v : {"mesh.node.dwell", "mesh.local.ch", "mesh.net.peers", "mesh.node", "mesh.lines "})   // the B door stays shut
        refuses(withMesh(blk("value", 8, 52, 100, 20, std::string(",\"source\":\"") + v + "\"")),
                (std::string("screen \"mesh\": block 0: unknown source \"") + v + "\"").c_str(), std::string("mesh_sources: ") + v + " unknown");
}

static void screen_actions() {
    const char* ids[] = {"scan"};
    const char* mesh[] = {"mesh:prev", "mesh:next", "mesh:scanning", "mesh:connection", "mesh:network", "mesh:enroll", "mesh:reset"};
    for (int i = 0; i < 7; ++i) {
        Action a{0, 0}; char why[64] = "";
        expect(v2nav::parseAction(mesh[i], ids, 1, a, why, sizeof why) && a.kind == v2nav::ACT_MESH && a.arg == i &&
               v2nav::actionEngine(a.kind) == C_MESH && !strcmp(v2nav::actionName(a.kind, a.arg), mesh[i]),
               std::string("screen_actions: ") + mesh[i] + " parses (arg " + std::to_string(i) + "), needs mesh");
        loads(withMesh(button(mesh[i])), std::string("screen_actions: ") + mesh[i] + " on mesh");
    }
    const char* range[] = {"range:-", "range:+"};
    for (int i = 0; i < 2; ++i) {
        Action a{0, 0}; char why[64] = "";
        expect(v2nav::parseAction(range[i], ids, 1, a, why, sizeof why) && a.kind == v2nav::ACT_RANGE && a.arg == i &&
               v2nav::actionEngine(a.kind) == C_DOMAIN && !strcmp(v2nav::actionName(a.kind, a.arg), range[i]),
               std::string("screen_actions: ") + range[i] + " parses, needs domain");
        loads(withDomain(button(range[i])), std::string("screen_actions: ") + range[i] + " on domain");
    }
    {   Action a{0, 0}; char why[64] = "";
        expect(v2nav::parseAction("open:fleet", ids, 1, a, why, sizeof why) && a.kind == v2nav::ACT_OPEN_FLEET && v2nav::actionEngine(a.kind) == C_N,
               "screen_actions: open:fleet parses, any screen");
        for (const char* bad : {"mesh:", "mesh:page", "range:", "range:0", "open:fleets", "mesh:enroll "})
            expect(!v2nav::parseAction(bad, ids, 1, a, why, sizeof why), std::string("screen_actions: \"") + bad + "\" refused"); }
    refuses(withCodex(codexList() + "," + button("mesh:enroll", "[400,224,76,44]")), "screen \"codex\": block 1: mesh:enroll needs the mesh screen",
            "screen_actions: mesh:enroll on codex");
    refuses(withMesh(button("range:+")), "screen \"mesh\": block 0: range:+ needs the domain screen", "screen_actions: range:+ on mesh");
    refuses(withDomain("{\"type\":\"button\",\"rect\":[8,224,96,44],\"label\":\"B\",\"on_tap\":\"menu\",\"on_hold\":\"mesh:reset\"}"),
            "screen \"domain\": block 0: mesh:reset needs the mesh screen", "screen_actions: mesh:reset on_hold on domain");
    refuses(withMesh(button("mesh:pair")), "screen \"mesh\": block 0: unknown action \"mesh:pair\"", "screen_actions: unknown mesh action");
    loads(withX(button("open:fleet")), "screen_actions: open:fleet on a plain screen");
    loads(withMesh(button("open:fleet")), "screen_actions: open:fleet on mesh");
    loads(withCodex(codexList() + "," + button("open:fleet", "[400,224,76,44]")), "screen_actions: open:fleet on codex");
    if (loads(withMesh(button("open:fleet")), "screen_actions: open:fleet reaches attune"))
        expect(v2nav::target(T, indexOf("mesh"), first("mesh").tap) == indexOf("attune"), "screen_actions: open:fleet targets the attune screen");
}

static std::string mapBlk(int x, int y, int w, int h, const std::string& extra = "") { return blk("map", x, y, w, h, extra); }
static void map_keys() {
    if (loads(withDomain(mapBlk(328, 52, 144, 168)), "map_keys: v1's map rect loads")) {
        const Block& b = first("domain");
        expect(b.type == B_MAP && rectIs(b.r, 328, 52, 144, 168), "map_keys: a map block at its rect");
        expect(b.map.panel.kind == 1 && b.map.panel.v == themepack::R_PANEL && b.map.edge.v == themepack::R_EDGE && b.map.grid.v == themepack::R_GRID &&
               b.map.ring.v == themepack::R_EDGELIT && b.map.text.v == themepack::R_TEXT && b.map.dim.v == themepack::R_DIM &&
               b.map.edge.kind == 1 && b.map.grid.kind == 1 && b.map.ring.kind == 1 && b.map.text.kind == 1 && b.map.dim.kind == 1,
               "map_keys: inks default to v1's (panel, edge, grid, edgeLit, text, dim)");
    }
    if (loads(withDomain(mapBlk(8, 52, 104, 80, ",\"inks\":{\"ring\":\"witch\",\"panel\":\"#102030\",\"dim\":\"mix:dim,void,1/2\"}")), "map_keys: 104 x 80 with inks loads")) {
        const Block& b = first("domain");
        expect(b.map.ring.kind == 1 && b.map.ring.v == themepack::R_WITCH && b.map.panel.kind == 2 && b.map.dim.kind == 3 &&
               b.map.edge.v == themepack::R_EDGE, "map_keys: inks stored, the rest default");
    }
    loads(withDomain(mapBlk(8, 52, 464, 216)), "map_keys: the whole body loads");
    refuses(withDomain(mapBlk(328, 52, 103, 168)), (std::string("screen \"domain\": block 0: ") + kMapSize).c_str(), "map_keys: width 103");
    refuses(withDomain(mapBlk(8, 52, 465, 168)), (std::string("screen \"domain\": block 0: ") + kMapSize).c_str(), "map_keys: width beyond the body");
    refuses(withDomain(mapBlk(328, 52, 144, 79)), (std::string("screen \"domain\": block 0: ") + kMapSize).c_str(), "map_keys: height 79");
    refuses(withDomain(mapBlk(328, 52, 144, 217)), (std::string("screen \"domain\": block 0: ") + kMapSize).c_str(), "map_keys: height beyond the body");
    // Final review item 5: the map sits inside the body (uieng::builtinChrome(480, 320).body: 8, 52, 464 x 216), not only fits it.
    static const char kMapBody[] = "screen \"domain\": block 0: map must sit inside the body (8, 52, 464 x 216)";
    refuses(withDomain(mapBlk(8, 0, 464, 216)), kMapBody, "map_keys: a body-sized map at y 0 covers the bars");
    refuses(withDomain(mapBlk(0, 52, 144, 168)), kMapBody, "map_keys: a map left of the body");
    refuses(withDomain(mapBlk(336, 52, 144, 168)), kMapBody, "map_keys: a map past the body's right edge");
    refuses(withDomain(mapBlk(328, 101, 144, 168)), kMapBody, "map_keys: a map past the body's foot");
    loads(withDomain(mapBlk(328, 100, 144, 168)), "map_keys: a map at the body's bottom-right corner loads");
    refuses(withDomain("{\"type\":\"group\",\"rect\":[0,0,480,320],\"blocks\":[" + mapBlk(8, 0, 144, 168) + "]}"),
            "screen \"domain\": block 1: map must sit inside the body (8, 52, 464 x 216)", "map_keys: a grouped map is placed by its absolute rect");
    refuses(withDomain(mapBlk(8, 52, 144, 168) + "," + mapBlk(328, 52, 144, 168)), "screen \"domain\": more than one map", "map_keys: two maps");
    refuses(withX(mapBlk(8, 52, 144, 168)), "screen \"x\": block 0: map needs the domain screen", "map_keys: a map on a plain screen");
    refuses(withMesh(mapBlk(8, 52, 144, 168)), "screen \"mesh\": block 0: map needs the domain screen", "map_keys: a map on mesh");
    refuses(withDomain(mapBlk(328, 52, 144, 168, ",\"inks\":{\"track\":\"witch\"}")), "screen \"domain\": block 0: bad inks", "map_keys: unknown ink");
    refuses(withDomain(mapBlk(328, 52, 144, 168, ",\"inks\":{\"ring\":\"plaid\"}")), "screen \"domain\": block 0: bad colour \"plaid\"", "map_keys: bad ink colour");
    refuses(withDomain(mapBlk(328, 52, 144, 168, ",\"inks\":[\"edge\"]")), "screen \"domain\": block 0: bad inks", "map_keys: inks not an object");
    refuses(withDomain(mapBlk(328, 52, 144, 168, ",\"inks\":{\"ring\":\"edge\",\"ring\":\"dim\"}")), "screen \"domain\": block 0: bad inks", "map_keys: an ink twice");
    for (const char* k : {"\"bg\":\"void\"", "\"on_tap\":\"menu\"", "\"when\":\"mesh.node\"", "\"ink\":\"dim\""})
        refuses(withDomain(mapBlk(328, 52, 144, 168, std::string(",") + k)),
                (std::string("screens/domain.json: unknown key \"") + std::string(k).substr(1, std::string(k).find('"', 1) - 1) + "\"").c_str(),
                std::string("map_keys: ") + k + " refused on a map");
    refuses(withX(text(8, 52, 100, 20, "A", ",\"inks\":{}")), "screens/x.json: unknown key \"inks\"", "map_keys: inks only on a map");
}

static void para_fit() {
    if (loads(withMesh(para("mesh.lines", 16, 4, ",\"fit\":true,\"scale\":2")), "para_fit: \"fit\": true loads (with scale)")) {
        const Block& b = first("mesh");
        expect(b.para.fit && b.scale == 2 && b.fit == 0 && b.para.lineH == 16 && b.para.lines == 4, "para_fit: para.fit set, scale kept");
    }
    if (loads(withMesh(para("mesh.lines", 16, 4, ",\"fit\":false")), "para_fit: \"fit\": false loads"))
        expect(!first("mesh").para.fit, "para_fit: false stored");
    if (loads(withMesh(para("mesh.lines", 16, 4)), "para_fit: no fit loads"))
        expect(!first("mesh").para.fit, "para_fit: off by default");
    for (const char* bad : {"1", "0", "\"true\"", "null"})
        refuses(withMesh(para("mesh.lines", 16, 4, std::string(",\"fit\":") + bad)), "screen \"mesh\": block 0: bad fit", std::string("para_fit: fit ") + bad);
    refuses(withX(text(8, 52, 100, 20, "A", ",\"fit\":true")), "screen \"x\": block 0: bad fit", "para_fit: true on a text block");
    if (loads(withX(text(8, 52, 100, 20, "A", ",\"fit\":2")), "para_fit: a text block's fit 2 still loads"))
        expect(T.blocks[T.screens[indexOf("x")].first].fit == 2, "para_fit: text fit stored");
}

// ---- stage 6a: menu/detail engine screens, their sources, modes and actions, the chart block, band ink, value clip ----
// An engine menu has no classic edges: it reaches omens, echoes, attune, aspect and files by its own go: buttons (mesh is
// reached by the scan's own buttons). extra goes first, so its blocks are block 0...
static std::string menuGo() {
    std::string s;
    const char* to[] = {"omens", "echoes", "attune", "aspect", "files"};
    for (int i = 0; i < 5; ++i) s += "," + button(std::string("go:") + to[i], "[" + std::to_string(8 + i * 56) + ",224,48,44]");
    return s;
}
static Files withMenu(const std::string& blocks, bool go = true) {
    Files f = valid();
    f["screens/menu.json"] = "{\"engine\":\"menu\",\"blocks\":[" + blocks + (go ? menuGo() : "") + "]}";
    return f;
}
static Files withDetail(const std::string& blocks) {
    Files f = valid();
    f["screens/detail.json"] = "{\"engine\":\"detail\",\"blocks\":[" + blocks + "]}";
    return f;
}

static void engine_menu_detail() {
    if (loads(withMenu(text(8, 52, 100, 20, "MENU")), "engine_menu_detail: a menu engine screen loads"))
        expect(T.screens[indexOf("menu")].engine == C_MENU && T.screenFor(C_MENU) == indexOf("menu") && T.menu == indexOf("menu"),
               "engine_menu_detail: menu wraps C_MENU, is the theme's menu");
    if (loads(withDetail(text(8, 52, 100, 20, "DETAIL")), "engine_menu_detail: a detail engine screen loads"))
        expect(T.screens[indexOf("detail")].engine == C_DETAIL && T.screenFor(C_DETAIL) == indexOf("detail"), "engine_menu_detail: detail wraps C_DETAIL");
    refusesBadEngine(withEngine(scanBlocks(), "themes"), "themes", "engine_menu_detail: engine themes, the accepted names listed");
    {   Files f = withMenu(text(8, 52, 100, 20, "MENU"), false);   // scan reaches menu, mesh, domain and codex only
        f["screens/scan.json"] = v2min::engineFile("scan", button("go:menu", "[8,52,44,44]") + "," + button("go:mesh", "[60,52,44,44]") + "," +
                                                   button("go:domain", "[112,52,44,44]") + "," + button("go:codex", "[164,52,44,44]"));
        refuses(f, "screen \"omens\" cannot be reached from \"scan\"", "engine_menu_detail: an engine menu has no edges but its own buttons"); }
    {   Files f = withX(scanBlocks());   // a second menu wrapper
        f["screens/x.json"] = "{\"engine\":\"menu\",\"blocks\":[" + text(8, 52, 100, 20, "M") + "]}";
        refuses(f, "engine screen \"menu\" twice", "engine_menu_detail: an engine menu plus a second engine menu screen"); }
    {   Files f = withDetail(text(8, 52, 100, 20, "DETAIL"));   // the engine Detail still needs a row (as the classic one)
        f = withX(button("go:detail"));
        f["screens/detail.json"] = "{\"engine\":\"detail\",\"blocks\":[" + text(8, 52, 100, 20, "DETAIL") + "]}";
        refuses(f, "screen \"x\": block 0: go:detail needs a row (stage 4)", "engine_menu_detail: go:detail to an engine detail"); }
    loads(valid(), "engine_menu_detail: the minimal theme's block-less menu and detail load");
}

static void menu_detail_modes() {
    const char* names[] = {"labels.brand", "labels.plain", "detail.gone", "detail.page0", "detail.page1", "detail.page2", "detail.ble",
                           "detail.located", "detail.clients.unavailable", "detail.clients.none", "detail.clients.drops",
                           "detail.clients.prev", "detail.clients.next", "detail.client0", "detail.client1"};
    const v2data::Mode modes[] = {v2data::M_MENU_BRAND, v2data::M_MENU_PLAIN, v2data::M_DETAIL_GONE, v2data::M_DETAIL_PAGE0, v2data::M_DETAIL_PAGE1,
                                  v2data::M_DETAIL_PAGE2, v2data::M_DETAIL_BLE, v2data::M_DETAIL_LOCATED, v2data::M_DETAIL_C_UNAVAIL,
                                  v2data::M_DETAIL_C_NONE, v2data::M_DETAIL_C_DROPS, v2data::M_DETAIL_C_PREV, v2data::M_DETAIL_C_NEXT,
                                  v2data::M_DETAIL_CLIENT0, v2data::M_DETAIL_CLIENT1};
    for (int i = 0; i < 15; ++i) {
        v2data::Mode m;
        expect(v2data::modeFrom(names[i], m) && m == modes[i] && v2data::engineOf(m) == (i < 2 ? C_MENU : C_DETAIL) && !strcmp(v2data::modeName(m), names[i]),
               std::string("menu_detail_modes: ") + names[i] + " names its mode, on " + (i < 2 ? "menu" : "detail"));
    }
    expect(v2data::M_DETAIL_CLIENT1 + 1 == v2data::M_ATTUNE_CARDS, "menu_detail_modes: the detail modes end before attune's");
    if (loads(withMenu(text(8, 52, 100, 20, "A", ",\"when\":\"labels.plain\"")), "menu_detail_modes: labels.plain loads on menu"))
        expect(first("menu").mode == v2data::M_MENU_PLAIN && !first("menu").modeNot, "menu_detail_modes: stored");
    refuses(withMenu(text(8, 52, 100, 20, "A", ",\"when\":\"detail.page2\"")), "screen \"menu\": block 0: detail.page2 needs the detail screen",
            "menu_detail_modes: detail.page2 on menu");
    refuses(withDetail(text(8, 52, 100, 20, "A", ",\"when\":\"labels.brand\"")), "screen \"detail\": block 0: labels.brand needs the menu screen",
            "menu_detail_modes: labels.brand on detail");
    if (loads(withDetail(text(8, 52, 100, 20, "A", ",\"when\":\"!detail.clients.unavailable\"")), "menu_detail_modes: !detail.clients.unavailable loads on detail"))
        expect(first("detail").mode == v2data::M_DETAIL_C_UNAVAIL && first("detail").modeNot, "menu_detail_modes: negated, stored");
    refuses(withX(text(8, 52, 100, 20, "A", ",\"when\":\"detail.gone\"")), "screen \"x\": block 0: detail.gone needs the detail screen",
            "menu_detail_modes: detail.gone on a plain screen");
    refuses(withDetail(text(8, 52, 100, 20, "A", ",\"when\":\"detail.page3\"")), "screen \"detail\": block 0: bad when", "menu_detail_modes: no detail.page3");
}

static void detail_sources() {
    const char* names[] = {"detail.name", "detail.addr", "detail.band", "detail.rssi", "detail.page", "detail.auth", "detail.cipher",
                           "detail.where0", "detail.where1", "detail.seen", "detail.threat", "detail.why",
                           "detail.fact0", "detail.fact1", "detail.fact2", "detail.fact3", "detail.fact4", "detail.fact5", "detail.fact6",
                           "detail.clients.head", "detail.clients.range", "detail.clients.drops",
                           "detail.client0.l0", "detail.client0.l1", "detail.client0.l2", "detail.client1.l0", "detail.client1.l1", "detail.client1.l2"};
    static_assert(sizeof names / sizeof names[0] == 28, "28 detail sources");
    for (int i = 0; i < 28; ++i) {
        v2data::Src s;
        expect(v2data::srcFrom(names[i], s) && s == v2data::S_DETAIL_NAME + i && v2data::engineOf(s) == C_DETAIL && !v2data::paraSrc(s) &&
               !v2data::listSrc(s) && !strcmp(v2data::srcName(s), names[i]), std::string("detail_sources: ") + names[i] + " is a value on detail");
    }
    expect(v2data::S_DETAIL_C1L2 + 1 == v2data::S_ATTUNE_C0_TITLE, "detail_sources: the detail sources end before attune's");
    if (loads(withDetail(blk("value", 8, 52, 100, 20, ",\"source\":\"detail.fact6\"")), "detail_sources: detail.fact6 on a value loads"))
        expect(first("detail").source == v2data::S_DETAIL_FACT6, "detail_sources: stored");
    refuses(withDetail(para("detail.fact6", 12, 1)), "screen \"detail\": block 0: bad source", "detail_sources: detail.fact6 on a para");
    for (const char* v : {"detail.raw.ssid", "detail.raw.", "detail.fact7", "detail.client2.l0", "detail.clients", "detail.name "})
        refuses(withDetail(blk("value", 8, 52, 100, 20, std::string(",\"source\":\"") + v + "\"")),
                (std::string("screen \"detail\": block 0: unknown source \"") + v + "\"").c_str(), std::string("detail_sources: ") + v + " unknown");
    refuses(withCodex(codexList() + "," + blk("value", 400, 52, 76, 20, ",\"source\":\"detail.name\"")), "screen \"codex\": block 1: detail.name needs the detail screen",
            "detail_sources: detail.name on codex");
    refuses(withMenu(blk("value", 8, 52, 100, 20, ",\"source\":\"detail.clients.head\"")), "screen \"menu\": block 0: detail.clients.head needs the detail screen",
            "detail_sources: detail.clients.head on menu");
}

static void detail_actions() {
    const char* ids[] = {"scan"};
    const char* acts[] = {"detail:more", "client:prev", "client:next"};
    for (int i = 0; i < 3; ++i) {
        Action a{0, 0}; char why[64] = "";
        expect(v2nav::parseAction(acts[i], ids, 1, a, why, sizeof why) && a.kind == v2nav::ACT_DETAIL && a.arg == i &&
               v2nav::actionEngine(a.kind) == C_DETAIL && !strcmp(v2nav::actionName(a.kind, a.arg), acts[i]),
               std::string("detail_actions: ") + acts[i] + " parses (arg " + std::to_string(i) + "), needs detail");
        loads(withDetail(button(acts[i])), std::string("detail_actions: ") + acts[i] + " on detail");
    }
    {   Action a{0, 0}; char why[64] = "";
        for (const char* bad : {"detail:", "detail:less", "client:", "client:first", "detail:more ", "clients:next"})
            expect(!v2nav::parseAction(bad, ids, 1, a, why, sizeof why), std::string("detail_actions: \"") + bad + "\" refused"); }
    refuses(withCodex(codexList() + "," + button("detail:more", "[400,224,76,44]")), "screen \"codex\": block 1: detail:more needs the detail screen",
            "detail_actions: detail:more on codex");
    refuses(withCodex(codexList() + "," + button("client:next", "[400,224,76,44]")), "screen \"codex\": block 1: client:next needs the detail screen",
            "detail_actions: client:next on codex");
    loads(withDetail("{\"type\":\"button\",\"rect\":[8,224,96,44],\"label\":\"B\",\"on_tap\":\"back\",\"on_hold\":\"client:prev\"}"),
          "detail_actions: client:prev as on_hold on detail");
    refuses(withX("{\"type\":\"button\",\"rect\":[8,224,96,44],\"label\":\"B\",\"on_tap\":\"back\",\"on_hold\":\"client:prev\"}"),
            "screen \"x\": block 0: client:prev needs the detail screen", "detail_actions: client:prev on_hold on a plain screen");
}

static void chart_keys() {
    static const char kBody[] = "screen \"detail\": block 0: chart must sit inside the body (8, 52, 464 x 216)";
    static const char kTall[] = "screen \"detail\": block 0: chart must be at least 16 px tall";
    if (loads(withDetail(blk("chart", 8, 224, 464, 44)), "chart_keys: v1's chart rect loads")) {
        const Block& b = first("detail");
        expect(b.type == B_CHART && rectIs(b.r, 8, 224, 464, 44), "chart_keys: a chart block at its rect");
        expect(b.chart.panel.kind == 3 && b.chart.panel.v == (uint16_t)(themepack::R_VOID | themepack::R_PANEL << 5 | 1 << 10 | 1 << 13) &&
               b.chart.edge.kind == 1 && b.chart.edge.v == themepack::R_EDGE && b.chart.text.kind == 1 && b.chart.text.v == themepack::R_DIM,
               "chart_keys: inks default to v1's (mix:void,panel,1/2, edge, dim)");
    }
    if (loads(withDetail(blk("chart", 8, 224, 464, 44, ",\"inks\":{\"text\":\"bright\",\"panel\":\"#102030\"}")), "chart_keys: inks load")) {
        const Block& b = first("detail");
        expect(b.chart.text.kind == 1 && b.chart.text.v == themepack::R_BRIGHT && b.chart.panel.kind == 2 && b.chart.edge.kind == 1 &&
               b.chart.edge.v == themepack::R_EDGE, "chart_keys: inks stored, the rest default");
    }
    loads(withDetail(blk("chart", 8, 224, 464, 16)), "chart_keys: height 16 loads");
    refuses(withDetail(blk("chart", 8, 224, 464, 15)), kTall, "chart_keys: height 15");
    loads(withDetail(blk("chart", 8, 52, 464, 216)), "chart_keys: the whole body loads");
    refuses(withDetail(blk("chart", 0, 224, 464, 44)), kBody, "chart_keys: a chart left of the body");
    refuses(withDetail(blk("chart", 8, 240, 464, 44)), kBody, "chart_keys: a chart past the body's foot");
    refuses(withDetail(blk("chart", 8, 20, 464, 44)), kBody, "chart_keys: a chart over the header");
    refuses(withDetail(blk("chart", 8, 224, 464, 44) + "," + blk("chart", 8, 100, 464, 44)), "screen \"detail\": more than one chart", "chart_keys: two charts");
    refuses(withDomain(blk("chart", 8, 224, 464, 44)), "screen \"domain\": block 0: chart needs the detail screen", "chart_keys: a chart on domain");
    refuses(withX(blk("chart", 8, 224, 464, 44)), "screen \"x\": block 0: chart needs the detail screen", "chart_keys: a chart on a plain screen");
    for (const char* ink : {"grid", "ring", "dim", "bars"})
        refuses(withDetail(blk("chart", 8, 224, 464, 44, std::string(",\"inks\":{\"") + ink + "\":\"edge\"}")), "screen \"detail\": block 0: bad inks",
                std::string("chart_keys: ink ") + ink + " refused on a chart");
    refuses(withDetail(blk("chart", 8, 224, 464, 44, ",\"inks\":{\"edge\":\"edge\",\"edge\":\"dim\"}")), "screen \"detail\": block 0: bad inks", "chart_keys: an ink twice");
    for (const char* k : {"\"bg\":\"void\"", "\"on_tap\":\"back\"", "\"ink\":\"dim\""})
        refuses(withDetail(blk("chart", 8, 224, 464, 44, std::string(",") + k)),
                (std::string("screens/detail.json: unknown key \"") + std::string(k).substr(1, std::string(k).find('"', 1) - 1) + "\"").c_str(),
                std::string("chart_keys: ") + k + " refused on a chart");
    loads(withDetail(blk("chart", 8, 224, 464, 44, ",\"when\":\"!detail.page2\"")), "chart_keys: a chart takes a mode (Detail hides it on the clients page)");
    loads(withDomain(blk("map", 328, 52, 144, 168, ",\"inks\":{\"grid\":\"edge\",\"dim\":\"text\"}")), "chart_keys: a map's grid and dim inks still load");
}

static void band_ink() {
    if (loads(withDetail(text(8, 52, 100, 20, "A", ",\"ink\":\"band\"")), "band_ink: \"ink\": \"band\" on detail loads"))
        expect(first("detail").ink.kind == 5, "band_ink: stored as kind 5");
    if (loads(withDetail(blk("value", 8, 52, 100, 20, ",\"source\":\"detail.band\",\"ink\":\"band\"")), "band_ink: a value's band ink on detail loads"))
        expect(first("detail").ink.kind == 5, "band_ink: value ink kind 5");
    refuses(withEngine(scanBlocks() + "," + text(200, 276, 100, 20, "A", ",\"ink\":\"band\"")), "screen \"scan\": block 6: ink \"band\" needs the detail screen",
            "band_ink: band ink on scan");
    refuses(withMenu(text(8, 52, 100, 20, "A", ",\"ink\":\"band\"")), "screen \"menu\": block 0: ink \"band\" needs the detail screen", "band_ink: band ink on menu");
    refuses(withDetail(text(8, 52, 100, 20, "A", ",\"bg\":\"band\"")), "screen \"detail\": block 0: bad colour \"band\"", "band_ink: a bg band refused (ink only)");
    refuses(withDetail(text(8, 52, 100, 20, "A", ",\"underline\":{\"y\":19,\"ink\":\"band\"}")), "screen \"detail\": block 0: bad colour \"band\"",
            "band_ink: an underline's band refused");
    refuses(withDetail(blk("chart", 8, 224, 464, 44, ",\"inks\":{\"text\":\"band\"}")), "screen \"detail\": block 0: bad colour \"band\"", "band_ink: a chart ink band refused");
    loads(withCodex(codexList()), "band_ink: a codex cell's band still loads");
}

static void value_clip() {
    if (loads(withDetail(blk("value", 8, 52, 100, 20, ",\"source\":\"detail.fact0\",\"clip\":61")), "value_clip: clip 61 loads"))
        expect(first("detail").value.clip == 61, "value_clip: stored");
    if (loads(withDetail(blk("value", 8, 52, 100, 20, ",\"source\":\"detail.fact0\"")), "value_clip: no clip loads"))
        expect(first("detail").value.clip == 0, "value_clip: 0 (none) by default");
    loads(withDetail(blk("value", 8, 52, 100, 20, ",\"source\":\"detail.fact0\",\"clip\":4")), "value_clip: clip 4 loads");
    loads(withDetail(blk("value", 8, 52, 100, 20, ",\"source\":\"detail.fact0\",\"clip\":95")), "value_clip: clip 95 loads");
    loads(withX(blk("value", 8, 52, 100, 20, ",\"source\":\"gps.fix\",\"clip\":12")), "value_clip: clip on any value block");
    for (const char* bad : {"3", "96", "\"61\"", "0", "-1", "true"})
        refuses(withDetail(blk("value", 8, 52, 100, 20, std::string(",\"source\":\"detail.fact0\",\"clip\":") + bad)), "screen \"detail\": block 0: bad clip",
                std::string("value_clip: clip ") + bad);
    refuses(withDetail(text(8, 52, 100, 20, "A", ",\"clip\":12")), "screens/detail.json: unknown key \"clip\"", "value_clip: clip on a text block");
    if (loads(withDetail(blk("value", 8, 52, 100, 20, ",\"source\":\"detail.fact0\",\"clip\":61,\"tones\":{\"alert\":\"red\"}")), "value_clip: clip with tones"))
        expect(first("detail").value.clip == 61 && first("detail").value.tone[T_ALERT].v == themepack::R_RED, "value_clip: clip and tones both kept");
}

// Stage 6b Task 3: the attune engine screen, its sources, modes and actions; taps counted per exclusive view (plan decision 4).
static Files withAttune(const std::string& blocks) {
    Files f = valid();
    f["screens/attune.json"] = "{\"engine\":\"attune\",\"blocks\":[" + blocks + "]}";
    return f;
}

static void engine_attune() {
    if (loads(withAttune(text(8, 52, 100, 20, "ATTUNE")), "engine_attune: an attune engine screen loads"))
        expect(T.screens[indexOf("attune")].engine == C_ATTUNE && T.screenFor(C_ATTUNE) == indexOf("attune"),
               "engine_attune: attune wraps C_ATTUNE");
    expect(!strcmp(kEngineList, "(scan,codex,echoes,omens,files,mesh,domain,menu,detail,attune,aspect)"), "engine_attune: the bad-engine list holds ...,detail,attune");
    refusesBadEngine(withEngine(scanBlocks(), "themes"), "themes", "engine_attune: engine themes refused, the accepted names listed");
}

static void attune_names() {
    const char* srcs[] = {"attune.card0.title", "attune.card0.value", "attune.card0.hint", "attune.card1.title", "attune.card1.value", "attune.card1.hint",
                          "attune.card2.title", "attune.card2.value", "attune.card2.hint", "attune.card3.title", "attune.card3.value", "attune.card3.hint",
                          "attune.editor.title", "attune.editor.value", "attune.editor.hint", "attune.editor.note"};
    static_assert(sizeof srcs / sizeof srcs[0] == 16, "16 attune sources");
    for (int i = 0; i < 16; ++i) {
        v2data::Src s;
        expect(v2data::srcFrom(srcs[i], s) && s == v2data::S_ATTUNE_C0_TITLE + i && v2data::engineOf(s) == C_ATTUNE && !v2data::paraSrc(s) &&
               !v2data::listSrc(s) && !strcmp(v2data::srcName(s), srcs[i]), std::string("attune_names: ") + srcs[i] + " is a value on attune");
    }
    expect(v2data::S_ATTUNE_ED_NOTE + 1 == v2data::S_ASPECT_C0_TITLE, "attune_names: the attune sources end before aspect's");
    const char* modes[] = {"attune.cards", "attune.editor", "attune.card0.on", "attune.card1.on", "attune.card2.on", "attune.card3.on",
                           "attune.card0.live", "attune.card1.live", "attune.card2.live", "attune.card3.live"};
    for (int i = 0; i < 10; ++i) {
        v2data::Mode m;
        expect(v2data::modeFrom(modes[i], m) && m == v2data::M_ATTUNE_CARDS + i && v2data::engineOf(m) == C_ATTUNE && !strcmp(v2data::modeName(m), modes[i]),
               std::string("attune_names: ") + modes[i] + " names its mode, on attune");
    }
    expect(v2data::M_ATTUNE_C3_LIVE + 1 == v2data::M_ASPECT_CARDS, "attune_names: the attune modes end before aspect's");
    const char* ids[] = {"scan"};
    const char* acts[] = {"settings:tab=0", "settings:tab=1", "settings:tab=2", "settings:tab=3", "settings:tab=4", "settings:card=0", "settings:card=1",
                          "settings:card=2", "settings:card=3", "settings:minus", "settings:plus", "settings:default", "settings:done"};
    static_assert(sizeof acts / sizeof acts[0] == 13 && v2nav::kNSettingsActs == 13, "13 settings actions");
    for (int i = 0; i < 13; ++i) {
        Action a{0, 0}; char why[64] = "";
        expect(v2nav::parseAction(acts[i], ids, 1, a, why, sizeof why) && a.kind == v2nav::ACT_SETTINGS && a.arg == i &&
               v2nav::actionEngine(a.kind) == C_ATTUNE && !strcmp(v2nav::actionName(a.kind, a.arg), acts[i]) && !strcmp(v2nav::kSettingsActs[i], acts[i]),
               std::string("attune_names: ") + acts[i] + " parses (arg " + std::to_string(i) + "), needs attune");
    }
    {   Action a{0, 0}; char why[64] = "";
        for (const char* bad : {"settings:tab=5", "settings:card=4", "settings:", "settings:done ", "setting:done", "settings:tab=-1"})
            expect(!v2nav::parseAction(bad, ids, 1, a, why, sizeof why), std::string("attune_names: \"") + bad + "\" refused");
        expect(!strcmp(v2nav::actionName(v2nav::ACT_SETTINGS, 13), ""), "attune_names: an out-of-range arg has no name"); }
    if (loads(withAttune(blk("value", 8, 52, 100, 20, ",\"source\":\"attune.card3.hint\"")), "attune_names: attune.card3.hint on a value loads on attune"))
        expect(first("attune").source == v2data::S_ATTUNE_C3_HINT, "attune_names: stored");
    refuses(withCodex(codexList() + "," + blk("value", 400, 52, 76, 20, ",\"source\":\"attune.card3.hint\"")),
            "screen \"codex\": block 1: attune.card3.hint needs the attune screen", "attune_names: attune.card3.hint on codex");
    for (const char* v : {"attune.raw.x", "attune.raw.", "attune.card4.title", "attune.editor", "attune.card0.title "})
        refuses(withAttune(blk("value", 8, 52, 100, 20, std::string(",\"source\":\"") + v + "\"")),
                (std::string("screen \"attune\": block 0: unknown source \"") + v + "\"").c_str(), std::string("attune_names: ") + v + " unknown");
    refuses(withDetail(text(8, 52, 100, 20, "A", ",\"when\":\"attune.card2.live\"")), "screen \"detail\": block 0: attune.card2.live needs the attune screen",
            "attune_names: when attune.card2.live on detail");
    refuses(withDetail(text(8, 52, 100, 20, "A", ",\"when\":\"attune.card4.on\"")), "screen \"detail\": block 0: bad when", "attune_names: no attune.card4.on");
    if (loads(withAttune(text(8, 52, 100, 20, "A", ",\"when\":\"!attune.editor\"")), "attune_names: !attune.editor loads on attune"))
        expect(first("attune").mode == v2data::M_ATTUNE_EDITOR && first("attune").modeNot, "attune_names: negated, stored");
    refuses(withEngine(scanBlocks() + "," + button("settings:card=3", "[200,276,96,44]")), "screen \"scan\": block 6: settings:card=3 needs the attune screen",
            "attune_names: settings:card=3 on scan");
    refuses(withAttune(button("settings:tab=5")), "screen \"attune\": block 0: unknown action \"settings:tab=5\"", "attune_names: settings:tab=5 unknown");
    for (const char* a : acts) loads(withAttune(button(a)), std::string("attune_names: ") + a + " on attune");
}

// The bars' 10 taps (no when: every view), then the given blocks.
static std::string bars() {
    std::string s;
    for (int i = 0; i < 10; ++i) s += (i ? "," : "") + button("back", "[" + std::to_string(i * 48) + ",276,48,44]");
    return s;
}
static std::string whenKey(const std::string& when) { return when.empty() ? "" : ",\"when\":\"" + when + "\""; }
// Five tabs, each under tabWhen; four cards in a group under groupWhen, card k under cardWhen with k for '#'.
static std::string tabsAndCards(const std::string& tabWhen, const std::string& groupWhen, const std::string& cardWhen) {
    std::string s;
    for (int i = 0; i < 5; ++i)
        s += ",{\"type\":\"button\",\"rect\":[" + std::to_string(i * 96) + ",0,96,44],\"label\":\"T\",\"on_tap\":\"settings:tab=" + std::to_string(i) + "\"" +
             whenKey(tabWhen) + "}";
    s += ",{\"type\":\"group\",\"rect\":[0,48,480,100]" + whenKey(groupWhen) + ",\"blocks\":[";
    for (int k = 0; k < 4; ++k) {
        std::string w = cardWhen;
        const size_t at = w.find('#');
        if (at != std::string::npos) w[at] = (char)('0' + k);
        s += std::string(k ? "," : "") + "{\"type\":\"button\",\"rect\":[" + std::to_string(k * 120) + ",0,110,44],\"label\":\"C\",\"on_tap\":\"settings:card=" +
             std::to_string(k) + "\"" + whenKey(w) + "}";
    }
    return s + "]}";
}
static std::string editorTaps(const std::string& when) {
    std::string s;
    const char* acts[] = {"settings:minus", "settings:plus", "settings:default", "settings:done"};
    for (int i = 0; i < 4; ++i)
        s += ",{\"type\":\"button\",\"rect\":[" + std::to_string(i * 120) + ",160,110,44],\"label\":\"E\",\"on_tap\":\"" + acts[i] + "\"" + whenKey(when) + "}";
    return s;
}

static void taps_per_view() {
    // 23 tap blocks: cards view 10 + 5 + 4 = 19, editor view 10 + 4 = 14.
    loads(withAttune(bars() + tabsAndCards("attune.cards", "attune.cards", "attune.card#.live") + editorTaps("attune.editor")),
          "taps_per_view: 23 tap blocks, 19 in cards and 14 in editor, load");
    loads(withAttune(bars() + tabsAndCards("", "attune.cards", "attune.card#.on") + editorTaps("attune.editor")),
          "taps_per_view: tabs with no when count in every view (19 / 19), cards by their own mode");
    refuses(withAttune(bars() + tabsAndCards("", "", "") + editorTaps("")), "screen \"attune\": too many taps", "taps_per_view: the same 13 with no when");
    loads(withAttune(bars() + tabsAndCards("!attune.editor", "!attune.editor", "") + editorTaps("attune.editor")),
          "taps_per_view: 9 under !attune.editor (tabs, and cards by their group), 4 under attune.editor, the bars: 19 / 14");
    refuses(withAttune(bars() + tabsAndCards("attune.cards", "", "!attune.card#.live") + editorTaps("attune.cards") + editorTaps("attune.editor")),
            "screen \"attune\": too many taps", "taps_per_view: !attune.card<k>.live says nothing of the view: cards view 10 + 5 + 4 + 4 = 23");
    loads(withAttune(bars() + tabsAndCards("attune.cards", "attune.cards", "") + editorTaps("attune.editor") + editorTaps("attune.editor")),
          "taps_per_view: editor 10 + 8 = 18 and cards 19 load");
    refuses(withAttune(bars() + tabsAndCards("attune.cards", "attune.cards", "") + editorTaps("attune.editor") + editorTaps("attune.editor") +
                       editorTaps("attune.editor") + editorTaps("")), "screen \"attune\": too many taps", "taps_per_view: editor 10 + 12 + 4 = 26 refused");
    {   // a non-engine screen counts every tap block, as today: the bars + 13 = 23
        std::string x = bars();
        for (int i = 0; i < 13; ++i) x += "," + button("back", "[" + std::to_string((i % 5) * 96) + "," + std::to_string(48 * (i / 5)) + ",96,44]");
        refuses(withX(x), "screen \"x\": too many taps", "taps_per_view: a plain screen with 23 tap blocks");
        std::string y = bars();
        for (int i = 0; i < 12; ++i) y += "," + button("back", "[" + std::to_string((i % 5) * 96) + "," + std::to_string(48 * (i / 5)) + ",96,44]");
        loads(withX(y), "taps_per_view: a plain screen with 22 tap blocks");
    }
}

static void view_of() {
    bool ok = true;
    for (int m = v2data::M_NONE; m < v2data::M_N; ++m) {
        const v2data::Mode v = v2data::viewOf((v2data::Mode)m);
        const bool attune = m >= v2data::M_ATTUNE_CARDS && m <= v2data::M_ATTUNE_C3_LIVE;
        const bool aspect = m >= v2data::M_ASPECT_CARDS && m <= v2data::M_ASPECT_C3_TAP;
        const v2data::Mode want = attune ? (m == v2data::M_ATTUNE_EDITOR ? v2data::M_ATTUNE_EDITOR : v2data::M_ATTUNE_CARDS)
                                : aspect ? (m == v2data::M_ASPECT_EDITOR ? v2data::M_ASPECT_EDITOR : m == v2data::M_ASPECT_PAD ? v2data::M_ASPECT_PAD
                                                                                                                                 : v2data::M_ASPECT_CARDS)
                                         : v2data::M_NONE;
        if (v != want) { ok = false; printf("    mode %d (%s): view %d, want %d\n", m, v2data::modeName((v2data::Mode)m), v, want); }
    }
    expect(ok, "view_of: attune.cards / attune.editor for the attune modes (cards, card<k>.on, card<k>.live in cards), aspect.cards / "
               "aspect.editor / aspect.pad for the aspect modes (card<k>.enabled, card<k>.tap in cards), M_NONE otherwise");
    expect(v2data::viewOf(v2data::M_N) == v2data::M_NONE, "view_of: M_N has no view");
}

// Stage 6b Task 8: the aspect engine screen, its sources, modes and actions; the touchpad block; taps per view on Aspect.
static Files withAspect(const std::string& blocks) {
    Files f = valid();
    f["screens/aspect.json"] = "{\"engine\":\"aspect\",\"blocks\":[" + blocks + "]}";
    return f;
}

static void engine_aspect() {
    if (loads(withAspect(text(8, 52, 100, 20, "ASPECT")), "engine_aspect: an aspect engine screen loads"))
        expect(T.screens[indexOf("aspect")].engine == C_ASPECT && T.screenFor(C_ASPECT) == indexOf("aspect"),
               "engine_aspect: aspect wraps C_ASPECT");
    expect(!strcmp(kEngineList, "(scan,codex,echoes,omens,files,mesh,domain,menu,detail,attune,aspect)"), "engine_aspect: the bad-engine list ends ...,attune,aspect");
    refusesBadEngine(withEngine(scanBlocks(), "themes"), "themes", "engine_aspect: engine themes refused, the accepted names listed");
}

static void aspect_names() {
    const char* srcs[] = {"aspect.card0.title", "aspect.card0.value", "aspect.card1.title", "aspect.card1.value",
                          "aspect.card2.title", "aspect.card2.value", "aspect.card3.title", "aspect.card3.value",
                          "aspect.editor.title", "aspect.editor.value", "aspect.editor.note", "aspect.editor.default", "aspect.pad.status"};
    static_assert(sizeof srcs / sizeof srcs[0] == 13, "13 aspect sources");
    for (int i = 0; i < 13; ++i) {
        v2data::Src s;
        expect(v2data::srcFrom(srcs[i], s) && s == v2data::S_ASPECT_C0_TITLE + i && v2data::engineOf(s) == C_ASPECT && !v2data::paraSrc(s) &&
               !v2data::listSrc(s) && !strcmp(v2data::srcName(s), srcs[i]), std::string("aspect_names: ") + srcs[i] + " is a value on aspect");
    }
    expect(v2data::S_ASPECT_PAD_STATUS + 1 == v2data::S_N, "aspect_names: the aspect sources end the list");
    const char* modes[] = {"aspect.cards", "aspect.editor", "aspect.pad", "aspect.card0.enabled", "aspect.card1.enabled", "aspect.card2.enabled",
                           "aspect.card3.enabled", "aspect.card0.tap", "aspect.card1.tap", "aspect.card2.tap", "aspect.card3.tap"};
    static_assert(sizeof modes / sizeof modes[0] == 11, "11 aspect modes");
    for (int i = 0; i < 11; ++i) {
        v2data::Mode m;
        expect(v2data::modeFrom(modes[i], m) && m == v2data::M_ASPECT_CARDS + i && v2data::engineOf(m) == C_ASPECT && !strcmp(v2data::modeName(m), modes[i]),
               std::string("aspect_names: ") + modes[i] + " names its mode, on aspect");
    }
    expect(v2data::M_ASPECT_C3_TAP + 1 == v2data::M_SCAN_ALERT && v2data::M_SCAN_ALERT_HIGH + 1 == v2data::M_N && v2data::M_N == 52, "aspect_names: the aspect modes are followed by the four scan alert modes, M_N is 52");
    const char* ids[] = {"scan"};
    const char* acts[] = {"display:tab=0", "display:tab=1", "display:tab=2", "display:card=0", "display:card=1", "display:card=2", "display:card=3",
                          "display:minus", "display:plus", "display:default", "display:done"};
    static_assert(sizeof acts / sizeof acts[0] == 11 && v2nav::kNDisplayActs == 11, "11 display actions");
    for (int i = 0; i < 11; ++i) {
        Action a{0, 0}; char why[64] = "";
        expect(v2nav::parseAction(acts[i], ids, 1, a, why, sizeof why) && a.kind == v2nav::ACT_DISPLAY && a.arg == i &&
               v2nav::actionEngine(a.kind) == C_ASPECT && !strcmp(v2nav::actionName(a.kind, a.arg), acts[i]) && !strcmp(v2nav::kDisplayActs[i], acts[i]),
               std::string("aspect_names: ") + acts[i] + " parses (arg " + std::to_string(i) + "), needs aspect");
    }
    {   Action a{0, 0}; char why[64] = "";
        for (const char* bad : {"display:tab=3", "display:card=4", "display:", "display:done ", "displays:done", "display:tab=-1"})
            expect(!v2nav::parseAction(bad, ids, 1, a, why, sizeof why), std::string("aspect_names: \"") + bad + "\" refused");
        expect(!strcmp(v2nav::actionName(v2nav::ACT_DISPLAY, 11), ""), "aspect_names: an out-of-range arg has no name"); }
    if (loads(withAspect(blk("value", 8, 52, 100, 20, ",\"source\":\"aspect.pad.status\"")), "aspect_names: aspect.pad.status on a value loads on aspect"))
        expect(first("aspect").source == v2data::S_ASPECT_PAD_STATUS, "aspect_names: stored");
    refuses(withAttune(blk("value", 8, 52, 100, 20, ",\"source\":\"aspect.pad.status\"")),
            "screen \"attune\": block 0: aspect.pad.status needs the aspect screen", "aspect_names: aspect.pad.status on attune");
    refuses(withAspect(blk("value", 8, 52, 100, 20, ",\"source\":\"attune.card0.value\"")),
            "screen \"aspect\": block 0: attune.card0.value needs the attune screen", "aspect_names: attune.card0.value on aspect");
    for (const char* v : {"aspect.raw.x", "aspect.raw.", "aspect.card0.hint", "aspect.card4.title", "aspect.editor.hint", "aspect.pad", "aspect.pad.status "})
        refuses(withAspect(blk("value", 8, 52, 100, 20, std::string(",\"source\":\"") + v + "\"")),
                (std::string("screen \"aspect\": block 0: unknown source \"") + v + "\"").c_str(), std::string("aspect_names: ") + v + " unknown");
    refuses(withDetail(text(8, 52, 100, 20, "A", ",\"when\":\"aspect.pad\"")), "screen \"detail\": block 0: aspect.pad needs the aspect screen",
            "aspect_names: when aspect.pad on detail");
    refuses(withAttune(text(8, 52, 100, 20, "A", ",\"when\":\"aspect.card1.tap\"")), "screen \"attune\": block 0: aspect.card1.tap needs the aspect screen",
            "aspect_names: when aspect.card1.tap on attune");
    refuses(withAspect(text(8, 52, 100, 20, "A", ",\"when\":\"aspect.card4.enabled\"")), "screen \"aspect\": block 0: bad when", "aspect_names: no aspect.card4.enabled");
    if (loads(withAspect(text(8, 52, 100, 20, "A", ",\"when\":\"!aspect.cards\"")), "aspect_names: !aspect.cards loads on aspect"))
        expect(first("aspect").mode == v2data::M_ASPECT_CARDS && first("aspect").modeNot, "aspect_names: negated, stored");
    refuses(withAttune(button("display:card=1")), "screen \"attune\": block 0: display:card=1 needs the aspect screen", "aspect_names: display:card=1 on attune");
    refuses(withAspect(button("settings:card=1")), "screen \"aspect\": block 0: settings:card=1 needs the attune screen", "aspect_names: settings:card=1 on aspect");
    refuses(withAspect(button("display:tab=3")), "screen \"aspect\": block 0: unknown action \"display:tab=3\"", "aspect_names: display:tab=3 unknown");
    for (const char* a : acts) loads(withAspect(button(a)), std::string("aspect_names: ") + a + " on aspect");
}

static void touchpad_keys() {
    static const char kSize[] = "screen \"aspect\": block 0: touchpad must be at least 64 x 64 px";
    static const char kBody[] = "screen \"aspect\": block 0: touchpad must sit inside the body (8, 52, 464 x 216)";
    expect(v2lim::MIN_PAD_W == 64 && v2lim::MIN_PAD_H == 64 && B_TOUCHPAD == B_CHART + 1, "touchpad_keys: MIN_PAD 64 x 64, B_TOUCHPAD after B_CHART");
    if (loads(withAspect(blk("touchpad", 8, 80, 464, 140)), "touchpad_keys: v1's pad rect loads")) {
        const Block& b = first("aspect");
        expect(b.type == B_TOUCHPAD && rectIs(b.r, 8, 80, 464, 140), "touchpad_keys: a touchpad block at its rect");
        expect(b.pad.edge.kind == 1 && b.pad.edge.v == themepack::R_EDGE && b.pad.cross.kind == 1 && b.pad.cross.v == themepack::R_WITCHHI &&
               b.pad.dot.kind == 1 && b.pad.dot.v == themepack::R_GREEN, "touchpad_keys: inks default to v1's (edge, witchHi, green)");
    }
    if (loads(withAspect(blk("touchpad", 8, 80, 464, 140, ",\"inks\":{\"cross\":\"red\"}")), "touchpad_keys: \"cross\": \"red\" loads")) {
        const Block& b = first("aspect");
        expect(b.pad.cross.kind == 1 && b.pad.cross.v == themepack::R_RED && b.pad.edge.v == themepack::R_EDGE && b.pad.dot.v == themepack::R_GREEN,
               "touchpad_keys: cross stored, the rest default");
    }
    if (loads(withAspect(blk("touchpad", 8, 80, 464, 140, ",\"inks\":{\"dot\":\"#102030\",\"edge\":\"dim\"}")), "touchpad_keys: dot and edge load")) {
        const Block& b = first("aspect");
        expect(b.pad.dot.kind == 2 && b.pad.edge.kind == 1 && b.pad.edge.v == themepack::R_DIM && b.pad.cross.v == themepack::R_WITCHHI,
               "touchpad_keys: dot and edge stored");
    }
    loads(withAspect(blk("touchpad", 8, 52, 64, 64)), "touchpad_keys: 64 x 64 loads");
    refuses(withAspect(blk("touchpad", 8, 80, 63, 140)), kSize, "touchpad_keys: 63 wide refused");
    refuses(withAspect(blk("touchpad", 8, 80, 464, 63)), kSize, "touchpad_keys: 63 tall refused");
    loads(withAspect(blk("touchpad", 8, 52, 464, 216)), "touchpad_keys: the whole body loads");
    refuses(withAspect(blk("touchpad", 0, 80, 464, 140)), kBody, "touchpad_keys: left of the body refused");
    refuses(withAspect(blk("touchpad", 8, 140, 464, 140)), kBody, "touchpad_keys: past the body's foot refused");
    refuses(withAspect(blk("touchpad", 8, 20, 464, 140)), kBody, "touchpad_keys: over the header refused");
    refuses(withAspect(blk("touchpad", 8, 80, 464, 64) + "," + blk("touchpad", 8, 150, 464, 64)), "screen \"aspect\": more than one touchpad",
            "touchpad_keys: two refused");
    refuses(withAttune(blk("touchpad", 8, 80, 464, 140)), "screen \"attune\": block 0: touchpad needs the aspect screen", "touchpad_keys: on attune refused");
    refuses(withX(blk("touchpad", 8, 80, 464, 140)), "screen \"x\": block 0: touchpad needs the aspect screen", "touchpad_keys: on a plain screen refused");
    for (const char* ink : {"panel", "grid", "ring", "text", "dim", "glow"})
        refuses(withAspect(blk("touchpad", 8, 80, 464, 140, std::string(",\"inks\":{\"") + ink + "\":\"edge\"}")), "screen \"aspect\": block 0: bad inks",
                std::string("touchpad_keys: ink ") + ink + " refused on a touchpad");
    refuses(withAspect(blk("touchpad", 8, 80, 464, 140, ",\"inks\":{\"dot\":\"edge\",\"dot\":\"dim\"}")), "screen \"aspect\": block 0: bad inks",
            "touchpad_keys: an ink twice");
    for (const char* k : {"\"bg\":\"void\"", "\"on_tap\":\"back\"", "\"ink\":\"dim\"", "\"label\":\"P\""})
        refuses(withAspect(blk("touchpad", 8, 80, 464, 140, std::string(",") + k)),
                (std::string("screens/aspect.json: unknown key \"") + std::string(k).substr(1, std::string(k).find('"', 1) - 1) + "\"").c_str(),
                std::string("touchpad_keys: ") + k + " refused on a touchpad");
    if (loads(withAspect(blk("touchpad", 8, 80, 464, 140, ",\"when\":\"aspect.pad\"")), "touchpad_keys: a touchpad takes a mode"))
        expect(first("aspect").mode == v2data::M_ASPECT_PAD, "touchpad_keys: its mode stored");
    for (const char* ink : {"cross", "dot"}) {
        refuses(withDomain(blk("map", 328, 52, 144, 168, std::string(",\"inks\":{\"") + ink + "\":\"edge\"}")), "screen \"domain\": block 0: bad inks",
                std::string("touchpad_keys: ink ") + ink + " refused on a map");
        refuses(withDetail(blk("chart", 8, 224, 464, 44, std::string(",\"inks\":{\"") + ink + "\":\"edge\"}")), "screen \"detail\": block 0: bad inks",
                std::string("touchpad_keys: ink ") + ink + " refused on a chart");
    }
}

// Aspect's three views (plan decision 4): the bars in every view; 3 tabs and 4 cards in the cards view; minus/plus in the editor;
// DEFAULT/DONE under !aspect.cards (the editor and the pad).
static std::string aspectTaps(const std::string& tabWhen, const std::string& cardWhen, const std::string& stepWhen, const std::string& endWhen) {
    std::string s;
    for (int i = 0; i < 3; ++i)
        s += ",{\"type\":\"button\",\"rect\":[" + std::to_string(i * 160) + ",0,150,44],\"label\":\"T\",\"on_tap\":\"display:tab=" + std::to_string(i) + "\"" +
             whenKey(tabWhen) + "}";
    for (int k = 0; k < 4; ++k) {
        std::string w = cardWhen;
        const size_t at = w.find('#');
        if (at != std::string::npos) w[at] = (char)('0' + k);
        s += ",{\"type\":\"button\",\"rect\":[" + std::to_string(k * 120) + ",60,110,44],\"label\":\"C\",\"on_tap\":\"display:card=" + std::to_string(k) + "\"" +
             whenKey(w) + "}";
    }
    const char* step[] = {"display:minus", "display:plus"};
    for (int i = 0; i < 2; ++i)
        s += ",{\"type\":\"button\",\"rect\":[" + std::to_string(i * 120) + ",160,110,44],\"label\":\"E\",\"on_tap\":\"" + step[i] + "\"" + whenKey(stepWhen) + "}";
    const char* end[] = {"display:default", "display:done"};
    for (int i = 0; i < 2; ++i)
        s += ",{\"type\":\"button\",\"rect\":[" + std::to_string(240 + i * 120) + ",160,110,44],\"label\":\"E\",\"on_tap\":\"" + end[i] + "\"" + whenKey(endWhen) + "}";
    return s;
}
static std::string padTaps(int n, const std::string& when) {
    std::string s;
    for (int i = 0; i < n; ++i)
        s += ",{\"type\":\"button\",\"rect\":[" + std::to_string((i % 4) * 120) + ",210,110,44],\"label\":\"P\",\"on_tap\":\"display:done\"" + whenKey(when) + "}";
    return s;
}

static void aspect_taps_per_view() {
    // 21 tap blocks: cards 10 + 3 + 4 = 17, editor 10 + 2 + 2 = 14, pad 10 + 2 = 12.
    loads(withAspect(bars() + aspectTaps("aspect.cards", "aspect.card#.tap", "aspect.editor", "!aspect.cards")),
          "aspect_taps_per_view: 17 / 14 / 12 load");
    // the editor's two more: 23 tap blocks, the most in a view 17 (editor 16)
    loads(withAspect(bars() + aspectTaps("aspect.cards", "aspect.card#.tap", "aspect.editor", "!aspect.cards") + padTaps(2, "aspect.editor")),
          "aspect_taps_per_view: 23 tap blocks, 17 / 16 / 12, load");
    refuses(withAspect(bars() + aspectTaps("", "", "", "") + padTaps(2, "")), "screen \"aspect\": too many taps",
            "aspect_taps_per_view: the same 23 with no when");
    // !aspect.cards counts in the pad view too: pad 10 + 2 + 11 = 23
    refuses(withAspect(bars() + aspectTaps("aspect.cards", "aspect.card#.tap", "aspect.editor", "!aspect.cards") + padTaps(11, "aspect.pad")),
            "screen \"aspect\": too many taps", "aspect_taps_per_view: pad 10 + 2 + 11 = 23 refused");
    loads(withAspect(bars() + aspectTaps("aspect.cards", "aspect.card#.tap", "aspect.editor", "!aspect.cards") + padTaps(10, "aspect.pad")),
          "aspect_taps_per_view: pad 10 + 2 + 10 = 22 loads");
    // !aspect.card<k>.enabled says nothing of the view: cards 10 + 3 + 4 + 6 = 23
    refuses(withAspect(bars() + aspectTaps("aspect.cards", "!aspect.card#.enabled", "aspect.editor", "!aspect.cards") + padTaps(6, "aspect.cards")),
            "screen \"aspect\": too many taps", "aspect_taps_per_view: cards 10 + 3 + 4 + 6 = 23 refused");
}

// ---- stage 6c: the classic block is retired (one clear line); every engine screen exactly once; MAX_TAPS everywhere ----
static const std::string kClassicBlk = "{\"type\":\"classic\",\"rect\":[0,0,480,320],\"screen\":\"scan\"}";
// valid() plus a block-only screen `id` (its blocks given), reached from a button on the menu (withX for any id).
static Files withPlain(const std::string& id, const std::string& blocks) {
    Files f = v2min::files(manifest(allIds() + ",\"" + id + "\""),
                           {{"menu", "{\"type\":\"button\",\"rect\":[0,276,96,44],\"label\":\"X\",\"on_tap\":\"go:" + id + "\"}"}});
    f["screens/" + id + ".json"] = "{\"blocks\":[" + blocks + "]}";
    return f;
}
// scan's go: buttons but the one to `drop` (the same rects as v2min::scanGo).
static std::string scanGoWithout(const char* drop) {
    static const char* const to[9] = {"domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "files"};
    std::string s;
    for (int k = 0; k < 9; ++k)
        if (strcmp(to[k], drop)) s += std::string(s.empty() ? "" : ",") + "{\"type\":\"button\",\"rect\":[" + std::to_string(8 + 52 * k) + ",52,44,44],\"label\":\"B\",\"on_tap\":\"go:" + to[k] + "\"}";
    return s;
}
static std::string taps(int n) {
    std::string s;
    for (int i = 0; i < n; ++i) s += std::string(i ? "," : "") + "{\"type\":\"button\",\"rect\":[" + std::to_string(i * 4) + ",0,44,44],\"label\":\"B\",\"on_tap\":\"back\"}";
    return s;
}

// ---- alerts-v2: the alert block (spec docs/superpowers/specs/2026-12-02-v2-alerts-design.md, "The alert block", "Loader rules") ----
// The scan screen with its nine go: buttons FIRST (y 52..96), then `blocks` from index 9 (so the buttons never draw after them).
static Files withAlert(const std::string& blocks, const std::string& extra = "") {
    Files f = valid();
    if (!extra.empty()) f["theme.json"] = manifest(allIds(), extra);
    f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[" + v2min::scanGo() + "," + blocks + "]}";
    return f;
}
static std::string alertBlk(const std::string& extra, const std::string& rect = "[96,44,288,228]") {   // meets the HIGH floor (ruling R3)
    return "{\"type\":\"alert\",\"rect\":" + rect + extra + "}";
}
static const Block& scanAt(int i) { return T.blocks[T.screens[indexOf("scan")].first + i]; }
static const std::string kArtA = ",\"art\":[\"a.art\"]";

static void alert_block_loads() {
    if (loads(withAlert(alertBlk(",\"rite\":\"vortex\",\"when\":\"scan.alert\"")), "alert_block_loads: loads")) {
        const Block& b = scanAt(9);
        expect(b.type == B_ALERT && b.rite == scanr::RITE_VORTEX && b.art == 0xFF && b.mode == v2data::M_SCAN_ALERT && !b.modeNot &&
                   rectIs(b.r, 96, 44, 288, 228),
               "alert_block_loads: type alert, rite vortex, no clip, when scan.alert, its rect");
    }
    const char* const names[7] = {"supernova", "vortex", "comet", "lockon", "ward", "summon", "seance"};
    const int want[7] = {scanr::RITE_SUPERNOVA, scanr::RITE_VORTEX, scanr::RITE_COMET, scanr::RITE_LOCKON, scanr::RITE_WARD, scanr::RITE_SUMMON, scanr::RITE_SEANCE};
    for (int i = 0; i < 7; ++i)
        if (loads(withAlert(alertBlk(std::string(",\"rite\":\"") + names[i] + "\",\"when\":\"scan.alert\"")), std::string("alert_block_loads: rite ") + names[i]))
            expect(scanAt(9).rite == want[i], std::string("alert_block_loads: rite ") + names[i] + " is scanr's value");
    refuses(withAlert(alertBlk(",\"rite\":\"nova\",\"when\":\"scan.alert\"")), "screen \"scan\": block 9: bad rite", "alert_block_loads: unknown rite");
    refuses(withAlert(alertBlk(",\"rite\":\"ward\",\"when\":\"scan.alert\",\"bg\":\"void\"")), "screens/scan.json: unknown key \"bg\"", "alert_block_loads: no colour keys");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"on_tap\":\"menu\"")), "screens/scan.json: unknown key \"on_tap\"", "alert_block_loads: no on_tap (the firmware dismisses)");
    refuses(withAlert(blk("text", 0, 100, 100, 20, ",\"text\":\"A\",\"rite\":\"ward\"")), "screens/scan.json: unknown key \"rite\"", "alert_block_loads: rite on a text block");
}

// GRIMOIRE: the seance takes a theme font for its words; the other rites keep the firmware's.
static void alert_seance_font() {
    const std::string fonts = ",\"fonts\":[\"big.fnt\"]";
    if (loads(withAlert(alertBlk(",\"rite\":\"seance\",\"font\":\"big.fnt\",\"when\":\"scan.alert\""), fonts), "alert_seance_font: loads"))
        expect(scanAt(9).rite == scanr::RITE_SEANCE && scanAt(9).font == 0, "alert_seance_font: the rite and its font");
    if (loads(withAlert(alertBlk(",\"rite\":\"seance\",\"when\":\"scan.alert\"")), "alert_seance_font: no font loads"))
        expect(scanAt(9).font == 0xFF, "alert_seance_font: no font -> the 5x7");
    refuses(withAlert(alertBlk(",\"rite\":\"summon\",\"font\":\"big.fnt\",\"when\":\"scan.alert\""), fonts), "screen \"scan\": block 9: alert: font needs the seance rite", "alert_seance_font: another rite");
    refuses(withAlert(alertBlk(",\"font\":\"big.fnt\",\"when\":\"scan.alert\""), fonts), "screen \"scan\": block 9: alert: font needs the seance rite", "alert_seance_font: no rite");
}

static void alert_rite_default() {
    if (loads(withAlert(alertBlk(",\"when\":\"scan.alert\"")), "alert_rite_default: loads"))
        expect(scanAt(9).rite == kRiteTheme && kRiteTheme == 0xFF && scanAt(9).art == 0xFF, "alert_rite_default: no rite -> kRiteTheme (the theme's choice), no clip");
}

static void alert_rite_and_clip_refused() {
    refuses(withAlert(alertBlk(",\"rite\":\"ward\",\"clip\":\"a.art\",\"when\":\"scan.alert\""), kArtA), "screen \"scan\": block 9: alert: rite and clip are exclusive",
            "alert_rite_and_clip_refused: rite then clip");
    refuses(withAlert(alertBlk(",\"clip\":\"a.art\",\"rite\":\"ward\",\"when\":\"scan.alert\""), kArtA), "screen \"scan\": block 9: alert: rite and clip are exclusive",
            "alert_rite_and_clip_refused: clip then rite");
}

static void alert_clip() {
    if (loads(withAlert(alertBlk(",\"clip\":\"a.art\",\"when\":\"scan.alert\""), kArtA), "alert_clip: a listed picture loads"))
        expect(scanAt(9).art == 0 && scanAt(9).rite == kRiteTheme, "alert_clip: the picture's index, rite left to the theme");
    refuses(withAlert(alertBlk(",\"clip\":\"b.art\",\"when\":\"scan.alert\""), kArtA), "art \"b.art\" not listed", "alert_clip_unlisted");
    refuses(withAlert(alertBlk(",\"clip\":12,\"when\":\"scan.alert\""), kArtA), "screen \"scan\": block 9: bad clip", "alert_clip: a number is a value's clip");
    refuses(withDetail(blk("value", 8, 52, 100, 20, ",\"source\":\"detail.fact0\",\"clip\":\"a.art\"")), "screen \"detail\": block 0: bad clip",
            "alert_clip: a value's clip is not a picture");
    // alert_clip_too_big (art larger than the rect) needs the art's size: v2assets checks it (sim/test_v2_assets).
}

static void alert_needs_alert_mode() {
    const char* want = "screen \"scan\": block 9: alert: when must be an alert mode";
    refuses(withAlert(alertBlk("")), want, "alert_needs_alert_mode: no when");
    refuses(withAlert(alertBlk(",\"when\":\"!scan.alert\"")), want, "alert_needs_alert_mode: !scan.alert");
    refuses(withAlert(alertBlk(",\"when\":\"!scan.alert.low\"")), want, "alert_needs_alert_mode: !scan.alert.low");
    for (const char* m : {"scan.alert.low", "scan.alert.med", "scan.alert.high"})
        refuses(withAlert(alertBlk(std::string(",\"when\":\"") + m + "\"")), !strcmp(m, "scan.alert.low") ? "screen \"scan\": no alert block shows at MED"
                                                                                                           : "screen \"scan\": no alert block shows at LOW", std::string("alert_needs_alert_mode: ") + m + " alone is accepted as a mode");
    refuses(withAlert("{\"type\":\"group\",\"rect\":[96,44,288,228],\"when\":\"scan.alert\",\"blocks\":[" + alertBlk("", "[0,0,288,228]") + "]}"),
            "screen \"scan\": block 10: alert: when must be an alert mode", "alert_needs_alert_mode: its group's when is not its own (the child is block 10)");
}

// Ruling R3: a block that can show at HIGH (scan.alert, scan.alert.high) meets the HIGH layout's floor; a LOW- or MED-only
// one the LOW floor. The message gives the floor that applied.
static void alert_too_small() {
    int lw = 0, lh = 0, hw = 0, hh = 0;
    alertMinSize(lw, lh, false);
    alertMinSize(hw, hh, true);
    printf("    alertMinSize = %dx%d (LOW, MED), %dx%d (HIGH)\n", lw, lh, hw, hh);
    expect(lw > 0 && lh > 0 && hw <= 480 && hh <= 320 && hw >= lw && hh > lh, "alert_too_small: both floors fit the panel, HIGH's taller");
    auto rect = [](int rw, int rh) { return "[0,0," + std::to_string(rw) + "," + std::to_string(rh) + "]"; };
    const std::string full = "[0,0,480,320]";
    for (const char* m : {"scan.alert.low", "scan.alert.med", "scan.alert", "scan.alert.high"}) {
        const bool high = !strcmp(m, "scan.alert") || !strcmp(m, "scan.alert.high");
        const int w = high ? hw : lw, h = high ? hh : lh;
        const std::string when = std::string(",\"when\":\"") + m + "\"";
        // The other levels, full-screen and before or after it at levels it does not show at (coverage, never covering).
        const std::string before = !strcmp(m, "scan.alert.high") ? alertBlk(",\"when\":\"scan.alert.low\"", full) + "," + alertBlk(",\"when\":\"scan.alert.med\"", full) + "," : "";
        const std::string after = !strcmp(m, "scan.alert.low") ? "," + alertBlk(",\"when\":\"scan.alert.med\"", full) + "," + alertBlk(",\"when\":\"scan.alert.high\"", full)
                                : !strcmp(m, "scan.alert.med") ? "," + alertBlk(",\"when\":\"scan.alert.low\"", full) + "," + alertBlk(",\"when\":\"scan.alert.high\"", full) : "";
        const int at = before.empty() ? 9 : 11;
        char want[112];
        snprintf(want, sizeof want, "screen \"scan\": block %d: alert: rect too small for the alert words (min %dx%d)", at, w, h);
        refuses(withAlert(before + alertBlk(when, rect(w - 1, h)) + after), want, std::string("alert_too_small: ") + m + " 1 px too narrow");
        refuses(withAlert(before + alertBlk(when, rect(w, h - 1)) + after), want, std::string("alert_too_small: ") + m + " 1 px too short");
        loads(withAlert(before + alertBlk(when, rect(w, h)) + after), std::string("alert_too_small: ") + m + " exactly its floor loads");
    }
}

static void alert_scan_only() {
    refuses(withOmens(alertBlk(",\"when\":\"scan.alert\"")), "screen \"omens\": block 0: alert needs the scan screen", "alert_scan_only: on the omens screen");
    refuses(withX(alertBlk(",\"when\":\"scan.alert\"")), "screen \"x\": block 0: alert needs the scan screen", "alert_scan_only: on a plain screen");
}

static void alert_coverage() {
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert.low\"")), "screen \"scan\": no alert block shows at MED", "alert_coverage: LOW only");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert.low\"") + "," + alertBlk(",\"when\":\"scan.alert.med\"", "[96,100,288,100]")),
            "screen \"scan\": no alert block shows at HIGH", "alert_coverage: LOW and MED");
    refuses(withAlert("{\"type\":\"group\",\"rect\":[96,44,288,228],\"when\":\"!scan.alert.high\",\"blocks\":[" +
                      alertBlk(",\"when\":\"scan.alert\"", "[0,0,288,228]") + "]}"),
            "screen \"scan\": no alert block shows at HIGH", "alert_coverage: a group's !scan.alert.high hides it at HIGH");
    loads(withAlert("{\"type\":\"group\",\"rect\":[96,44,288,228],\"when\":\"scan.alert\",\"blocks\":[" + alertBlk(",\"when\":\"scan.alert\"", "[0,0,288,228]") + "]}"),
          "alert_coverage: inside a group shown at every level");
    loads(withAlert(alertBlk(",\"when\":\"scan.alert.low\"") + "," + alertBlk(",\"when\":\"scan.alert.med\"") + "," +
                    alertBlk(",\"when\":\"scan.alert.high\"", "[0,0,480,320]")),
          "alert_coverage: one block per level (each shown alone, so none covers another)");
    loads(withAlert(alertBlk(",\"when\":\"scan.alert.high\"", "[0,44,200,228]") + "," + alertBlk(",\"when\":\"scan.alert\"", "[240,44,200,228]")),
          "alert_coverage: two blocks side by side, both shown at HIGH");
}

static void alert_covered() {
    const std::string a = alertBlk(",\"when\":\"scan.alert\"");
    refuses(withAlert(a + "," + text(100, 120, 100, 20, "A")), "screen \"scan\": block 10: covers the alert block", "alert_covered: a text after it, always shown");
    loads(withAlert(a + "," + text(100, 120, 100, 20, "A", ",\"when\":\"!scan.alert\"")), "alert_covered: hidden while the alert is up");
    loads(withAlert(text(100, 120, 100, 20, "A") + "," + a), "alert_covered: a block before it is under it");
    loads(withAlert(a + "," + text(0, 100, 96, 20, "A")), "alert_covered: a block after it that does not overlap");
    const std::string perLevel = alertBlk(",\"when\":\"scan.alert.low\"") + "," + alertBlk(",\"when\":\"scan.alert.med\"") + "," +
                                 alertBlk(",\"when\":\"scan.alert.high\"");
    for (const char* m : {"scan.alert.low", "scan.alert.med", "scan.alert.high"})
        refuses(withAlert(perLevel + "," + text(100, 120, 100, 20, "A", std::string(",\"when\":\"") + m + "\"")),
                "screen \"scan\": block 12: covers the alert block", std::string("alert_covered: shown at its level (") + m + ") over that level's block");
    refuses(withAlert(a + ",{\"type\":\"group\",\"rect\":[0,100,480,40],\"when\":\"!scan.alert.low\",\"blocks\":[" + text(0, 0, 60, 20, "A") + "]}"),
            "screen \"scan\": block 10: covers the alert block", "alert_covered: a group shown at MED over it");
    refuses(withAlert(a + "," + alertBlk(",\"when\":\"scan.alert\"")), "screen \"scan\": block 10: covers the alert block", "alert_covered: a second alert block over the first");
}

static void scan_without_alert_loads() {
    loads(withAlert(text(100, 120, 100, 20, "A")), "scan_without_alert_loads: no alert block: the built-in takeover (rule 3)");
}

// ---- alerts layer 2: video files and the alert block's new keys (spec 2026-12-05-alert-video-transitions-design.md) ----
static const std::string kVid = ",\"videos\":[\"omen.vid\"]";
static void fx_names_roundtrip() {
    static const char* const names[] = {"cut", "bleed", "runerain", "hexdecode", "cascade", "sigil", "tube", "possession", "burn", "invocation", "gibson"};
    bool all = alertfx::FX_N == 11;
    for (int i = 0; i < 11; ++i) {
        alertfx::Fx f = alertfx::FX_N;
        if (!alertfx::fxFrom(names[i], f) || f != (alertfx::Fx)i || strcmp(alertfx::fxName(f), names[i])) { all = false; printf("    %s\n", names[i]); }
    }
    alertfx::Fx f = alertfx::FX_CUT;
    expect(all && alertfx::FX_BLEED == 1 && alertfx::FX_GIBSON == 10, "fx_names_roundtrip: all eleven names, in the loader's order");
    expect(!alertfx::fxFrom("fade", f) && !alertfx::fxFrom("", f) && !alertfx::fxFrom("Bleed", f) && !alertfx::fxFrom("bleedx", f),
           "fx_names_roundtrip: fade, empty, a capital and a longer name are not transitions");
    expect(!strcmp(alertfx::fxName(alertfx::FX_N), "") && !strcmp(alertfx::fxName((alertfx::Fx)200), ""), "fx_names_roundtrip: out of range names nothing");
}
static void alert_video_loads() {
    if (loads(withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\",\"in\":\"bleed\",\"in_ms\":2600,\"out\":\"gibson\""), kVid), "alert_video_loads: loads")) {
        const Block& b = scanAt(9);
        expect(T.nVideos == 1 && !strcmp(T.videos[0], "omen.vid") && T.nAlertX == 1 && b.alertX == 0, "alert_video_loads: the video listed, one alertX slot");
        const AlertX& x = T.alertX[0];
        expect(x.video == 0 && x.fxIn == alertfx::FX_BLEED && x.inMs == 2600 && x.fxOut == alertfx::FX_GIBSON && x.outMs == 800 && !x.words,
               "alert_video_loads: video 0, in bleed 2600 ms, out gibson at its default 800 ms, no words");
        expect(b.rite == kRiteTheme && b.art == 0xFF, "alert_video_loads: no rite, no clip");
    }
    if (loads(withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\",\"out_ms\":3000,\"in_ms\":100"), kVid), "alert_video_loads: video alone")) {
        const AlertX& x = T.alertX[scanAt(9).alertX];
        expect(T.nAlertX == 1 && x.fxIn == alertfx::FX_CUT && x.fxOut == alertfx::FX_CUT && x.inMs == 100 && x.outMs == 3000,
               "alert_video_loads: in and out default to cut; 100 and 3000 ms are in range");
    }
    if (loads(withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\""), kVid), "alert_video_loads: defaults"))
        expect(T.alertX[0].inMs == 1200 && T.alertX[0].outMs == 800, "alert_video_loads: in_ms 1200 and out_ms 800 by default");
    if (loads(withAlert(alertBlk(",\"when\":\"scan.alert\",\"rite\":\"ward\""), kVid), "alert_video_loads: a rite block beside a listed video"))
        expect(scanAt(9).alertX == 0xFF && T.nAlertX == 0 && T.nVideos == 1, "alert_video_loads: a rite block has no alertX slot");
    refuses(withAlert(blk("text", 0, 100, 100, 20, ",\"text\":\"A\",\"video\":\"omen.vid\""), kVid), "screens/scan.json: unknown key \"video\"", "alert_video_loads: video on a text block");
    refusesPrefix(withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":7"), kVid), "screens/scan.json: ", "alert_video_loads: a number is not a video name");
}
static void alert_video_manifest() {
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\""), ",\"videos\":[\"omen.mp4\"]"), "bad video file \"omen.mp4\"", "alert_video_manifest: .vid only");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\""), ",\"videos\":[\"Omen.vid\"]"), "bad video file \"Omen.vid\"", "alert_video_manifest: the art name rule");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\""), ",\"videos\":[\"a.vid\",\"a.vid\"]"), "video \"a.vid\" listed twice", "alert_video_manifest: twice");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\""), ",\"videos\":[\"a.vid\",\"b.vid\",\"c.vid\",\"d.vid\",\"e.vid\"]"), "too many videos", "alert_video_manifest: five");
    loads(withAlert(alertBlk(",\"when\":\"scan.alert\""), ",\"videos\":[\"a.vid\",\"b.vid\",\"c.vid\",\"d.vid\"]"), "alert_video_manifest: four");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\""), ",\"videos\":[],\"videos\":[]"), "key \"videos\" twice", "alert_video_manifest: key twice");
}
static void alert_video_exclusive() {
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\",\"rite\":\"ward\""), kVid), "screen \"scan\": block 9: alert: video and rite are exclusive",
            "alert_video_exclusive: video with rite");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"clip\":\"a.art\",\"video\":\"omen.vid\""), kVid + kArtA), "screen \"scan\": block 9: alert: video and clip are exclusive",
            "alert_video_exclusive: video with clip");
}
static void alert_fx_needs_video() {
    const char* want = "screen \"scan\": block 9: alert: in and out need a video";
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"rite\":\"ward\",\"in\":\"bleed\"")), want, "alert_fx_needs_video: in on a rite block");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"clip\":\"a.art\",\"out\":\"burn\""), kArtA), want, "alert_fx_needs_video: out on a clip block");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"in\":\"cut\"")), want, "alert_fx_needs_video: in cut with no video");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"out_ms\":900")), want, "alert_fx_needs_video: out_ms with no video");
}
static void alert_fx_unknown() {
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\",\"in\":\"fade\""), kVid), "screen \"scan\": block 9: bad in", "alert_fx_unknown: in fade");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\",\"out\":\"Bleed\""), kVid), "screen \"scan\": block 9: bad out", "alert_fx_unknown: out Bleed");
    refusesPrefix(withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\",\"in\":3"), kVid), "screens/scan.json: ", "alert_fx_unknown: a number (as readChoice: not a string)");
}
static void alert_fx_ms_range() {
    for (const char* k : {"in_ms", "out_ms"})
        for (const char* v : {"99", "3001", "0", "-5", "65636", "1200.5", "\"1200\""}) {
            const std::string want = std::string("screen \"scan\": block 9: bad ") + k;
            refuses(withAlert(alertBlk(std::string(",\"when\":\"scan.alert\",\"video\":\"omen.vid\",\"") + k + "\":" + v), kVid), want.c_str(),
                    std::string("alert_fx_ms_range: ") + k + " " + v);
        }
}
static void alert_video_unlisted() {
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"x.vid\""), kVid), "video \"x.vid\" not listed", "alert_video_unlisted: another name");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\"")), "video \"omen.vid\" not listed", "alert_video_unlisted: no videos at all");
}
static void alert_video_odd_rect() {
    const char* want = "screen \"scan\": block 9: alert: video needs an even rect";
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\"", "[96,44,287,228]"), kVid), want, "alert_video_odd_rect: 287 wide");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\"", "[96,44,288,227]"), kVid), want, "alert_video_odd_rect: 227 tall");
    loads(withAlert(alertBlk(",\"when\":\"scan.alert\",\"rite\":\"ward\"", "[96,44,287,227]"), kVid), "alert_video_odd_rect: a rite block may be odd");
}
static void alert_x_count() {
    // Nine alert blocks with video: the ninth is refused while its file is parsed (before any screen rule).
    std::string nine, eight;
    for (int i = 0; i < 9; ++i) {
        const std::string a = alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\"");
        nine += (i ? "," : "") + a;
        if (i < 8) eight += (i ? "," : "") + a;
    }
    refuses(withAlert(nine, kVid), "screen \"scan\": block 17: alert: more than 8 alert blocks with video or words", "alert_x_count: nine");
    refuses(withAlert(eight, kVid), "screen \"scan\": block 10: covers the alert block", "alert_x_count: eight get past the count (then overlap)");
}

// ---- alerts layer 2, Task 8: placed words (spec "The alert block's new keys": words; plan decision 3) ----
static const std::string kVidFont = ",\"videos\":[\"omen.vid\"],\"fonts\":[\"grim.fnt\"]";
static const char* const kWordKeys[AW_N] = {"eye", "name", "why", "device", "conf"};
// The spec's example, five lines (one key replaced or dropped through `swap`: line key -> its whole "key": {...} text, "" drops it).
static std::string wordsJson(const std::map<std::string, std::string>& swap = {}) {
    std::map<std::string, std::string> l = {{"name", "\"name\":{\"rect\":[40,200,400,36],\"font\":\"grim.fnt\"}"},
                                            {"why", "\"why\":{\"rect\":[40,240,400,16]}"},
                                            {"conf", "\"conf\":{\"rect\":[40,262,400,20],\"font\":\"grim.fnt\"}"},
                                            {"eye", "\"eye\":{\"rect\":[224,150,32,32]}"},
                                            {"device", "\"device\":{\"rect\":[40,286,400,14]}"}};
    for (const auto& s : swap) l[s.first] = s.second;
    std::string o;
    for (const char* k : {"name", "why", "conf", "eye", "device"}) if (!l[k].empty()) o += (o.empty() ? "" : ",") + l[k];
    return ",\"words\":{" + o + "}";
}
static Files wordsTheme(const std::string& words, const std::string& extra = "", const std::string& rect = "[0,0,480,320]") {
    return withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\",\"in\":\"invocation\",\"in_ms\":1600" + extra + words, rect), kVidFont);
}
static void words_loads() {
    if (loads(wordsTheme(wordsJson()), "words_loads: the spec's example")) {
        const Block& b = scanAt(9);
        expect(b.alertX == 0 && T.nAlertX == 1 && T.alertX[0].words, "words_loads: one alertX slot, words on");
        const AlertX& x = T.alertX[0];
        expect(rectIs(x.line[AW_NAME].r, 40, 200, 400, 36) && rectIs(x.line[AW_WHY].r, 40, 240, 400, 16) && rectIs(x.line[AW_CONF].r, 40, 262, 400, 20) &&
                   rectIs(x.line[AW_EYE].r, 224, 150, 32, 32) && rectIs(x.line[AW_DEVICE].r, 40, 286, 400, 14),
               "words_loads: each line's rect");
        expect(x.line[AW_NAME].font == 0 && x.line[AW_CONF].font == 0 && x.line[AW_WHY].font == 0xFF && x.line[AW_EYE].font == 0xFF && x.line[AW_DEVICE].font == 0xFF,
               "words_loads: name and conf grim.fnt (font 0), the rest the 5x7");
        bool noPlate = true;
        for (int i = 0; i < AW_N; ++i) noPlate = noPlate && !x.line[i].plate;
        expect(noPlate, "words_loads: no plate unless asked");
    }
    if (loads(wordsTheme(wordsJson({{"why", "\"why\":{\"rect\":[40,240,400,16],\"plate\":true,\"font\":\"5x7\"}"}})), "words_loads: a plate, font 5x7"))
        expect(T.alertX[0].line[AW_WHY].plate && T.alertX[0].line[AW_WHY].font == 0xFF && !T.alertX[0].line[AW_NAME].plate, "words_loads: why has a plate and the 5x7");
    // In a group: the lines are in the block's own space (relative to the group, as its rect) and move with it to the screen's.
    {
        Files f = withAlert("{\"type\":\"group\",\"rect\":[16,8,464,312],\"when\":\"scan.alert\",\"blocks\":[" +
                                alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\"" + wordsJson(), "[0,0,464,312]") + "]}", kVidFont);
        if (loads(f, "words_loads: a group at 16,8"))
            expect(rectIs(T.alertX[0].line[AW_NAME].r, 56, 208, 400, 36) && rectIs(T.alertX[0].line[AW_DEVICE].r, 56, 294, 400, 14) &&
                       rectIs(T.alertX[0].line[AW_EYE].r, 240, 158, 32, 32) && rectIs(scanAt(10).r, 16, 8, 464, 312),
                   "words_loads: the lines move with the block to the screen's space");
        f = withAlert("{\"type\":\"group\",\"rect\":[16,8,464,312],\"when\":\"scan.alert\",\"blocks\":[" +
                          alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\"" + wordsJson(), "[0,0,464,296]") + "]}", kVidFont);
        refuses(f, "screen \"scan\": block 10: alert: words device is outside the block", "words_loads: a group's child is checked in its own space");
    }
    refuses(wordsTheme(",\"words\":{\"name\":{\"rect\":[40,200,400,36]},\"nme\":{\"rect\":[0,0,9,9]}}"), "screen \"scan\": block 9: alert: bad words", "words_loads: an unknown line");
    refuses(wordsTheme(wordsJson({{"why", "\"why\":{\"rect\":[40,240,400,16],\"ink\":\"red\"}"}})), "screen \"scan\": block 9: alert: bad words", "words_loads: an unknown line key");
    refuses(wordsTheme(wordsJson({{"why", "\"why\":{\"plate\":true}"}})), "screen \"scan\": block 9: alert: bad words", "words_loads: a line with no rect");
    refuses(wordsTheme(wordsJson({{"why", "\"why\":{\"rect\":[40,240,400]}"}})), "screen \"scan\": block 9: alert: bad words", "words_loads: a bad rect");
    refuses(wordsTheme(wordsJson({{"why", "\"why\":{\"rect\":[40,240,400,16],\"plate\":1}"}})), "screen \"scan\": block 9: alert: bad words", "words_loads: plate not a boolean");
    refuses(wordsTheme(wordsJson({{"why", "\"why\":{\"rect\":[40,240,400,16]},\"why\":{\"rect\":[40,240,400,16]}"}})), "screen \"scan\": block 9: alert: bad words",
            "words_loads: a line twice");
    refuses(wordsTheme(",\"words\":true"), "screen \"scan\": block 9: alert: bad words", "words_loads: not an object");
    refuses(withAlert(blk("text", 0, 100, 100, 20, ",\"text\":\"A\"" + wordsJson()), kVidFont), "screens/scan.json: unknown key \"words\"", "words_loads: words on a text block");
}
static void words_needs_all() {
    const char* want = "screen \"scan\": block 9: alert: words needs name, why, device, conf and eye";
    for (const char* k : kWordKeys) refuses(wordsTheme(wordsJson({{k, ""}})), want, std::string("words_needs_all: no ") + k);
    refuses(wordsTheme(",\"words\":{}"), want, "words_needs_all: none");
}
static void words_outside() {
    refuses(wordsTheme(wordsJson(), "", "[0,0,480,298]"), "screen \"scan\": block 9: alert: words device is outside the block", "words_outside: device past the bottom");
    refuses(wordsTheme(wordsJson({{"eye", "\"eye\":{\"rect\":[440,150,32,32]}"}}), "", "[0,0,464,320]"), "screen \"scan\": block 9: alert: words eye is outside the block", "words_outside: eye past the right");
    refuses(wordsTheme(wordsJson(), "", "[42,0,438,320]"), "screen \"scan\": block 9: alert: words name is outside the block", "words_outside: name at x 40 left of a block at 42");
    loads(wordsTheme(wordsJson(), "", "[40,72,440,228]"), "words_outside: lines touching the block's left and bottom edges are inside");
}
static void words_overlap() {
    refuses(wordsTheme(wordsJson({{"why", "\"why\":{\"rect\":[40,235,400,16]}"}})), "screen \"scan\": block 9: alert: words name and why overlap", "words_overlap: why into name");
    refuses(wordsTheme(wordsJson({{"eye", "\"eye\":{\"rect\":[224,170,32,32]}"}})), "screen \"scan\": block 9: alert: words eye and name overlap", "words_overlap: eye into name");
    loads(wordsTheme(wordsJson({{"why", "\"why\":{\"rect\":[40,236,400,16]}"}})), "words_overlap: touching is not overlapping");
}
static void words_too_small_5x7() {
    for (int i = 0; i < AW_N; ++i) {
        int w = 0, h = 0;
        scanr::alertLineMin(i, nullptr, w, h);
        const int x = i == AW_EYE ? 224 : 40, y = i == AW_EYE ? 150 : i == AW_NAME ? 200 : i == AW_WHY ? 240 : i == AW_CONF ? 262 : 286;
        auto line = [&](int lw, int lh) {
            return std::string("\"") + kWordKeys[i] + "\":{\"rect\":[" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(lw) + "," + std::to_string(lh) + "]}";
        };
        loads(wordsTheme(wordsJson({{kWordKeys[i], line(w, h)}})), std::string("words_too_small_5x7: ") + kWordKeys[i] + " at its minimum " + std::to_string(w) + "x" + std::to_string(h));
        const std::string want = std::string("screen \"scan\": block 9: alert: words ") + kWordKeys[i] + " too small (min " + std::to_string(w) + "x" + std::to_string(h) + ")";
        refuses(wordsTheme(wordsJson({{kWordKeys[i], line(w - 1, h)}})), want.c_str(), std::string("words_too_small_5x7: ") + kWordKeys[i] + " 1 px narrow");
        refuses(wordsTheme(wordsJson({{kWordKeys[i], line(w, h - 1)}})), want.c_str(), std::string("words_too_small_5x7: ") + kWordKeys[i] + " 1 px short");
    }
    int ew = 0, eh = 0, nw = 0, nh = 0, ww = 0, wh = 0, cw = 0, ch = 0, dw = 0, dh = 0;
    scanr::alertLineMin(AW_EYE, nullptr, ew, eh); scanr::alertLineMin(AW_NAME, nullptr, nw, nh); scanr::alertLineMin(AW_WHY, nullptr, ww, wh);
    scanr::alertLineMin(AW_CONF, nullptr, cw, ch); scanr::alertLineMin(AW_DEVICE, nullptr, dw, dh);
    expect(ew == ui::RUNE_S * 2 + 2 && eh == ew && nh == Font::H * 2 + 2 && wh == Font::H + 2 && ch == Font::H * 2 + 2 && dh == Font::H + 2 &&
               ww == Font::width("WWWWWWWWWWWWWWWWWWW", 1) + 2 && dw == Font::width("WWWWWWWWWWWWWWWWWWWWWWW", 1) + 2 && cw == Font::width("HIGH", 2) + 2,
           "words_too_small_5x7: the minimums: the rune, the 5x7 lines (19 and 23 glyphs), HIGH at 2, each +2 px of outline");
    int lw = 0, lh = 0;
    scanr::alertWordsMin(lw, lh, false);
    expect(nw - 2 + scanr::alertNameMargin(false) <= lw && ww - 2 + scanr::kAlertDetailMargin <= lw, "words_too_small_5x7: alertWordsMin is at least the lines' widths (one source)");
}
static void words_font_unlisted() {
    refuses(wordsTheme(wordsJson({{"why", "\"why\":{\"rect\":[40,240,400,16],\"font\":\"x.fnt\"}"}})), "font \"x.fnt\" not listed", "words_font_unlisted: another name");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert.high\",\"video\":\"omen.vid\"" + wordsJson(), "[0,0,480,320]"), kVid), "font \"grim.fnt\" not listed",
            "words_font_unlisted: no fonts at all");
}
static void words_on_rite_block() {
    const char* want = "screen \"scan\": block 9: alert: words need a video";
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert.high\",\"rite\":\"ward\"" + wordsJson(), "[0,0,480,320]"), kVidFont), want, "words_on_rite_block: a rite");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert.high\",\"clip\":\"a.art\"" + wordsJson(), "[0,0,480,320]"), kVidFont + kArtA), want, "words_on_rite_block: a clip");
    refuses(withAlert(alertBlk(",\"when\":\"scan.alert.high\"" + wordsJson(), "[0,0,480,320]"), kVidFont), want, "words_on_rite_block: the theme's rite");
}

// B_NONE (BlockType 0, the retired classic slot) is never loaded: no type string picks it.
static void none_never_picked() {
    refuses(withX("{\"type\":\"\",\"rect\":[0,0,100,20]}"), "screen \"x\": unknown block type \"\"", "none_never_picked: an empty type");
    refuses(withX("{\"type\":\"none\",\"rect\":[0,0,100,20]}"), "screen \"x\": unknown block type \"none\"", "none_never_picked: \"none\"");
}

static void classic_refused() {
    const char* want = "screen \"x\": block 0: the classic block is retired; use \"engine\"";
    refuses(withX(kClassicBlk), want, "classic_refused: type, rect, screen");
    refuses(withX("{\"screen\":\"scan\",\"rect\":[0,0,480,320],\"type\":\"classic\"}"), want, "classic_refused: screen, rect, type");
    refuses(withX("{\"type\":\"classic\",\"screen\":\"scan\"}"), want, "classic_refused: rect missing");
    refuses(withX(text(0, 0, 100, 20, "A") + "," + text(0, 30, 100, 20, "B") + "," + kClassicBlk),
            "screen \"x\": block 2: the classic block is retired; use \"engine\"", "classic_refused: block 2 after two text blocks");
}
static void classic_refused_in_set() {
    refuses(withSet(kClassicBlk, text(0, 100, 100, 20, "S") + ",{\"include\":\"bars\"}"),
            "set \"bars\": block 0: the classic block is retired; use \"engine\"", "classic_refused_in_set");
}
static void classic_refused_in_group() {   // the shape of group_relative's bad child: the child is block 1
    refuses(withX("{\"type\":\"group\",\"rect\":[0,0,480,320],\"blocks\":[" + kClassicBlk + "]}"),
            "screen \"x\": block 1: the classic block is retired; use \"engine\"", "classic_refused_in_group");
}
// Review focus 2: a 15-character screen id and a classic as block 12: the whole line fits the device's 96-byte why.
static void classic_why_fits() {
    std::string bl;
    for (int i = 0; i < 12; ++i) bl += text(0, i * 20, 100, 20, "T") + ",";
    Files f = withPlain("abcdefghijklmno", bl + kClassicBlk);
    const char* want = "screen \"abcdefghijklmno\": block 12: the classic block is retired; use \"engine\"";
    char wide[160], why[96];
    const bool okWide = run(f, wide, sizeof wide), ok = run(f, why, sizeof why);
    expect(!okWide && !ok && !strcmp(wide, want) && !strcmp(why, wide) && strlen(why) < sizeof why,
           std::string("classic_why_fits: the whole line in 96 bytes (got \"") + why + "\", " + std::to_string(strlen(why)) + ")");
}
static void engine_twice() {
    Files f = v2min::files(manifest(allIds() + ",\"dup\""));
    f["screens/dup.json"] = v2min::engineFile("codex", v2min::filler());
    refuses(f, "engine screen \"codex\" twice", "engine_twice: two codex engine screens");
}
static void engine_missing() {
    std::string ids;
    for (const char* id : kIds) if (strcmp(id, "files")) ids += std::string(ids.empty() ? "" : ",") + "\"" + id + "\"";
    Files f = v2min::files(manifest(ids), {{"scan", scanGoWithout("files")}});
    f.erase("screens/files.json");
    refuses(f, "engine screen \"files\" missing", "engine_missing: no files screen");
}
// A pin (already so for every screen with no classic block): MAX_TAPS (22) on an engine screen and on a plain one.
static void taps_22_everywhere() {
    loads(v2min::files(manifest(allIds()), {{"menu", taps(22)}}), "taps_22_everywhere: an engine menu with 22 taps loads");
    refuses(v2min::files(manifest(allIds()), {{"menu", taps(23)}}), "screen \"menu\": too many taps", "taps_22_everywhere: engine menu 23");
    loads(withPlain("about", taps(22)), "taps_22_everywhere: a plain about screen with 22 taps loads");
    refuses(withPlain("about", taps(23)), "screen \"about\": too many taps", "taps_22_everywhere: plain about 23");
}

// A manifest with three problems: each listed in strict's order and words, and the theme still loads every screen.
static void draft_manifest_lists_all() {
    std::string m = manifest(allIds(), ",\"colour\":\"red\"", "nowhere");
    m.replace(m.find("\"name\":\"UMBRAVOX\","), 18, "");
    Files f = v2min::files(m);
    Source src{&readMem, &f, nullptr};
    const bool drawable = loadDraft(src, TD, scratch.data(), scratch.size(), D);
    const char* want[] = {"unknown key \"colour\"", "missing \"name\"", "start screen \"nowhere\" not listed"};
    bool order = D.n == 3;
    for (int i = 0; order && i < 3; ++i) order = !strcmp(D.p[i].reason, want[i]) && !strcmp(D.p[i].file, "theme.json") && D.p[i].screen == -1;
    std::string got;
    for (int i = 0; i < D.n; ++i) got += std::string(" \"") + D.p[i].reason + "\"";
    expect(drawable && order && !D.more, "draft_manifest_lists_all: 3 problems in strict's order (got" + got + ")");
    expect(!strcmp(D.p[0].key, "colour"), std::string("draft_manifest_lists_all: the unknown key is named (got \"") + D.p[0].key + "\")");
    bool all = TD.nScreens == 11 && TD.nBlocks == 19 && TD.start == 0 && TD.name[0] == 0;
    for (int i = 0; all && i < TD.nScreens; ++i) all = TD.screens[i].n > 0;
    expect(all, "draft_manifest_lists_all: start 0, no name, every screen loaded (19 blocks)");
    char why[96];
    const bool ok = run(f, why);
    expect(!ok && !strcmp(why, want[0]), std::string("draft_manifest_lists_all: strict refuses with the first (") + why + ")");
}
// File-level problems in screen files: each recorded where it is, and the files keep their blocks.
static void draft_files_list_all() {
    Files f = valid();
    f["screens/codex.json"].insert(1, "\"colour\":1,\"bg\":\"nocolour\",");
    std::string& omens = f["screens/omens.json"];
    omens.replace(omens.find("\"omens\""), 7, "\"grimoire\"");
    f.erase("screens/mesh.json");
    Source src{&readMem, &f, nullptr};
    const bool drawable = loadDraft(src, TD, scratch.data(), scratch.size(), D);
    struct { const char* reason; const char* file; int screen; const char* key; } want[] = {
        {"screens/codex.json: unknown key \"colour\"", "screens/codex.json", 2, "colour"},
        {"screen \"codex\": bad colour \"nocolour\"", "screens/codex.json", 2, "bg"},
        {"screens/mesh.json missing", "screens/mesh.json", 4, ""},
        {"", "screens/omens.json", 5, "engine"},
        {"engine screen \"mesh\" missing", "", -1, ""},
        {"engine screen \"omens\" missing", "", -1, ""},   // Task 4: every missing engine screen
    };
    const std::string badEngine = std::string("screen \"omens\": bad engine \"grimoire\" ") + kEngineList;
    want[3].reason = badEngine.c_str();
    bool all = D.n == 6;
    for (int i = 0; all && i < 6; ++i)
        all = !strcmp(D.p[i].reason, want[i].reason) && !strcmp(D.p[i].file, want[i].file) && D.p[i].screen == want[i].screen &&
              !strcmp(D.p[i].key, want[i].key) && D.p[i].item == -1 && D.p[i].child == -1;
    std::string got;
    for (int i = 0; i < D.n; ++i) got += std::string(" \"") + D.p[i].reason + "\"@" + D.p[i].file + "/" + D.p[i].key;
    expect(drawable && all, "draft_files_list_all: 6 problems, each at its file, screen and key (got" + got + ")");
    expect(TD.screens[2].n > 0 && TD.screens[4].n == 0 && TD.screens[5].n > 0 && TD.screens[5].engine == C_N,
           "draft_files_list_all: codex and omens keep their blocks (omens as a plain screen), mesh has none");
}
// A syntax error in the manifest is one problem: the keys after it were never read, so no "missing" or "bad" follows.
static void draft_manifest_syntax_once() {
    const std::string full = manifest(allIds());
    std::string longName = full;
    longName.replace(longName.find("UMBRAVOX"), 8, std::string(40, 'A'));
    const std::string cases[][2] = {{"name over 31 chars", longName}, {"format as a string", "{\"format\":\"2\"" + full.substr(full.find(","))},
                                    {"cut after \"name\"", full.substr(0, full.find("\"author\""))}};
    for (const auto& cs : cases) {
        Files f = v2min::files(cs[1]);
        Source src{&readMem, &f, nullptr};
        char why[160];
        const bool ok = load(src, T, scratch.data(), scratch.size(), why, sizeof why);
        loadDraft(src, TD, scratch.data(), scratch.size(), D);
        expect(!ok && D.n == 1 && !strcmp(D.p[0].reason, why) && !strcmp(D.p[0].file, "theme.json"),
               "draft_manifest_syntax_once: " + cs[0] + ": one problem, strict's (got " + std::to_string(D.n) + " \"" +
                   (D.n ? D.p[0].reason : "") + "\"" + (D.n > 1 ? std::string(", then \"") + D.p[1].reason + "\"" : "") + ")");
    }
}
static void draft_missing_manifest() {
    Files f = valid(); f.erase("theme.json");
    Source src{&readMem, &f, nullptr};
    char why[160];
    const bool ok = load(src, T, scratch.data(), scratch.size(), why, sizeof why);
    const bool drawable = loadDraft(src, TD, scratch.data(), scratch.size(), D);
    expect(!ok && !drawable && D.n == 1 && !strcmp(D.p[0].reason, why) && !strcmp(D.p[0].file, "theme.json"),
           std::string("draft_missing_manifest: false, one problem, strict's reason (got ") + std::to_string(D.n) + " \"" +
               (D.n ? D.p[0].reason : "") + "\")");
}

// Stage b1 Task 3: block-level recovery. Scan's nine go: buttons as one group (one top-level item), so a test can hold scan
// to a few items and keep every screen reachable.
static std::string goGroup() {
    std::string g = "{\"type\":\"group\",\"rect\":[0,52,480,44],\"blocks\":[";
    std::string s = v2min::scanGo();
    for (size_t at; (at = s.find(",52,44,44]")) != std::string::npos;) s.replace(at, 10, ",0,44,44]");
    return g + s + "]}";
}
static Files withScan(const std::string& blocks) { Files f = valid(); f["screens/scan.json"] = v2min::engineFile("scan", blocks); return f; }
static std::string problems() {
    std::string got;
    for (int i = 0; i < D.n; ++i)
        got += std::string(" \"") + D.p[i].reason + "\"@" + D.p[i].file + "/" + std::to_string(D.p[i].item) + "." + std::to_string(D.p[i].child) + "/" + D.p[i].key;
    return got;
}
static bool draftOf(Files& f) { Source src{&readMem, &f, nullptr}; return loadDraft(src, TD, scratch.data(), scratch.size(), D); }
static int topLevel(const Theme& t, int s) {   // a screen's top-level blocks (not group children)
    int k = 0;
    for (int i = 0; i < t.screens[s].n; ++i) k += t.blocks[t.screens[s].first + i].group < 0;
    return k;
}
static bool isProblem(int i, const char* file, int item, int child, const char* key) {
    return i < D.n && !strcmp(D.p[i].file, file) && D.p[i].item == item && D.p[i].child == child && !strcmp(D.p[i].key, key);
}

// Layer 2: a dropped item gives back the alertX slot its video alert block took (a group whose later child fails).
static void draft_alert_x_restored() {
    const std::string grp = "{\"type\":\"group\",\"rect\":[96,44,288,228],\"when\":\"scan.alert\",\"blocks\":[" +
                            alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\"", "[0,0,288,228]") + "," +
                            text(0, 0, 60, 12, "B", ",\"colour\":1") + "]}";
    Files f = withAlert(alertBlk(",\"when\":\"scan.alert\",\"video\":\"omen.vid\"") + "," + grp, kVid);
    const bool drawable = draftOf(f);
    expect(drawable && D.n >= 1 && TD.nAlertX == 1 && TD.alertX[0].video == 0 && TD.alertX[1].inMs == 0,
           "draft_alert_x_restored: the dropped group's slot is given back (nAlertX " + std::to_string(TD.nAlertX) + problems() + ")");
}

static void draft_bad_block_dropped() {
    Files f = withScan(text(8, 8, 60, 12, "A") + "," + text(8, 24, 60, 12, "B", ",\"colour\":1") + "," + goGroup());
    char why[160]; const bool ok = run(f, why, sizeof why);
    const bool drawable = draftOf(f);
    expect(!ok && drawable && D.n == 1 && isProblem(0, "screens/scan.json", 1, -1, "colour") && !strcmp(D.p[0].reason, why),
           "draft_bad_block_dropped: one problem at scan item 1, key colour (got" + problems() + ")");
    const Screen& sc = TD.screens[0];
    bool origins = topLevel(TD, 0) == 2 && sc.n == 11 && TD.blocks[sc.first].type == B_TEXT && !strcmp(TD.str(TD.blocks[sc.first].str), "A") &&
                   TD.blocks[sc.first + 1].type == B_GROUP && D.origin[sc.first].item == 0 && D.origin[sc.first].child == -1 &&
                   D.origin[sc.first + 1].item == 2 && D.origin[sc.first + 1].child == -1;
    for (int k = 0; origins && k < 9; ++k) origins = D.origin[sc.first + 2 + k].item == 2 && D.origin[sc.first + 2 + k].child == k;
    expect(origins, "draft_bad_block_dropped: scan keeps 2 top-level blocks, origins items 0 and 2 (children 2.0 .. 2.8)");
    bool none = true;
    for (int i = TD.nBlocks; none && i < v2lim::MAX_BLOCKS; ++i) none = D.origin[i].item == -1 && D.origin[i].child == -1;
    expect(none, "draft_bad_block_dropped: no origin past the Theme's blocks");
}
static void draft_bad_child_drops_group() {
    const std::string grp = "{\"type\":\"group\",\"rect\":[0,200,200,60],\"blocks\":[" + text(0, 0, 60, 12, "G0") + "," + text(0, 14, 60, 12, "G1") +
                            ",{\"type\":\"text\",\"rect\":[0,0,0,12],\"text\":\"G2\"}]}";
    Files f = withScan(grp + "," + goGroup());
    char why[160]; run(f, why, sizeof why);
    const bool drawable = draftOf(f);
    expect(drawable && D.n == 1 && isProblem(0, "screens/scan.json", 0, 2, "rect") && !strcmp(D.p[0].reason, why),
           "draft_bad_child_drops_group: one problem at item 0, child 2, key rect (got" + problems() + ")");
    const Screen& sc = TD.screens[0];
    bool gone = sc.n == 10 && topLevel(TD, 0) == 1;
    for (int i = 0; gone && i < sc.n; ++i) gone = TD.blocks[sc.first + i].type != B_TEXT;
    expect(gone && D.origin[sc.first].item == 1, "draft_bad_child_drops_group: the group and its children are gone (the go group is item 1)");
}
static void draft_dropped_block_leaves_nothing() {
    const std::string badText = text(8, 8, 200, 12, std::string(31, 'Z'), ",\"bg\":\"nocolour\"");
    // ... and a list whose rows (cells) are read before its bad key: no cell left behind either.
    const std::string badList = "{\"type\":\"list\",\"rect\":[8,104,380,176],\"rows\":[{\"kind\":\"text\",\"rect\":[10,6,300,30],"
                                "\"field\":\"name\"},{\"kind\":\"box\",\"rect\":[0,0,10,10]}],\"bg\":\"nocolour\"}";
    const struct { const char* id; const std::string& bad; } where[] = {{"scan", badText}, {"files", badText}, {"files", badList}};
    for (const auto& w : where) {
        const char* id = w.id;
        const std::string& bad = w.bad;
        Files a = valid();
        Files b = valid();
        std::string& s = b[std::string("screens/") + id + ".json"];
        s.insert(s.rfind(']'), "," + bad);
        char why[160];
        const bool okA = run(a, why, sizeof why);
        const bool drawable = draftOf(b);
        expect(okA && drawable && D.n == 1 && !strcmp(D.p[0].key, "bg") && !memcmp(&T, &TD, sizeof T),
               std::string("draft_dropped_block_leaves_nothing: ") + id + (&bad == &badList ? " (list)" : "") + ": the draft Theme of A + a bad block is A's, byte for byte (got" + problems() + ")");
    }
}
static void draft_syntax_error_mid_file() {
    const std::string i0 = text(8, 8, 60, 12, "A"), i1 = goGroup(), i2 = text(8, 120, 60, 12, "C");
    const std::string full = v2min::engineFile("scan", i0 + "," + i1 + "," + i2);
    const size_t from = full.find(i2), to = from + i2.size();
    bool all = true;
    for (size_t cut = from + 1; cut < to; ++cut) {
        Files f = valid();
        f["screens/scan.json"] = full.substr(0, cut);
        char why[160]; run(f, why, sizeof why);
        const bool drawable = draftOf(f);
        const Screen& sc = TD.screens[0];
        const bool good = drawable && D.n == 1 && !strcmp(D.p[0].reason, why) && !strcmp(D.p[0].file, "screens/scan.json") && sc.n == 11 &&
                          topLevel(TD, 0) == 2 && D.origin[sc.first].item == 0 && D.origin[sc.first + 1].item == 1;
        if (!good) { all = false; printf("    cut %zu:%s\n", cut, problems().c_str()); }
    }
    expect(all, "draft_syntax_error_mid_file: every cut inside item 2: one problem, items 0 and 1 kept, true");
}
static void draft_problem_cap() {
    std::string blocks = v2min::scanGo();
    for (int i = 0; i < 200; ++i) blocks += ",{\"type\":\"text\",\"colour\":1}";
    Files f = withScan(blocks);
    char why[160]; run(f, why, sizeof why);
    const bool drawable = draftOf(f);
    bool all = D.n == kMaxProblems && D.more;
    for (int i = 0; all && i < D.n; ++i) all = isProblem(i, "screens/scan.json", 9 + i, -1, "colour");
    expect(drawable && all && TD.screens[0].n == 9, "draft_problem_cap: 200 bad blocks: 64 problems (items 9 ..), more, the go buttons kept (got " +
                                                        std::to_string(D.n) + (D.more ? " more" : "") + ")");
}
static void draft_include_unknown_set() {
    const std::string two = text(0, 0, 100, 20, "A") + "," + text(0, 280, 100, 20, "B");
    Files f = withSet(two, text(0, 100, 100, 20, "S") + ",{\"include\":\"bars\"},{\"include\":\"nope\"}");
    char why[160]; run(f, why, sizeof why);
    const bool drawable = draftOf(f);
    expect(drawable && D.n == 1 && isProblem(0, "screens/scan.json", 2, -1, "") && !strcmp(D.p[0].reason, "unknown set \"nope\""),
           "draft_include_unknown_set: one problem at the include's item (got" + problems() + ")");
    const Screen& sc = TD.screens[0];
    bool kept = sc.n == 12 && !strcmp(TD.str(TD.blocks[sc.first + 2].str), "B") && D.origin[sc.first].item == 0;
    for (int k = 1; kept && k <= 2; ++k) kept = D.origin[sc.first + k].item == 1 && D.origin[sc.first + k].child == -1;
    for (int k = 3; kept && k < 12; ++k) kept = D.origin[sc.first + k].item == k;
    expect(kept, "draft_include_unknown_set: the rest of scan kept; the set's copies carry the include's origin (item 1)");
}

// A wrong type (or a string over its buffer) stops the Reader, but the item is valid JSON: it is skipped like a rule failure.
// A rule failure before a syntax error in the same item: two problems at that item, and the file ends there.
static void draft_wrong_type_skipped() {
    Files f = withScan(text(8, 8, 60, 12, "A") + ",{\"type\":\"text\",\"rect\":[8,24,60,12],\"text\":5}," + goGroup());
    char why[160]; run(f, why, sizeof why);
    const bool drawable = draftOf(f);
    expect(drawable && D.n == 1 && isProblem(0, "screens/scan.json", 1, -1, "text") && !strcmp(D.p[0].reason, why) && topLevel(TD, 0) == 2 &&
               D.origin[TD.screens[0].first + 1].item == 2,
           "draft_wrong_type_skipped: \"text\": 5 is one problem at item 1; item 2 kept (got" + problems() + ")");
    f = withScan(text(8, 8, 60, 12, "A") + "," + goGroup() + ",{\"type\":\"text\",\"colour\":1,\"rect\":[1,2,3,4]}");
    std::string& cut = f["screens/scan.json"];
    cut.resize(cut.rfind("[1,2") + 4);
    run(f, why, sizeof why);
    draftOf(f);
    expect(D.n == 2 && isProblem(0, "screens/scan.json", 2, -1, "colour") && !strcmp(D.p[0].reason, why) && isProblem(1, "screens/scan.json", 2, -1, "") &&
               strstr(D.p[1].reason, "unexpected end") && TD.screens[0].n == 11,
           "draft_wrong_type_skipped: a rule then a cut in item 2: two problems there, items 0 and 1 kept (got" + problems() + ")");
}

// Stage b1 Task 4: the screen and graph rules. Plan decision 1: an engine rule failure drops the block (listed); tap and
// navigation rules, engine-once, missing engine screens and reachability are listed and nothing is dropped. A problem tied
// to a screen names its file; one tied to a block also its item (child) there. A missing engine screen names no file ("").
static bool everyScreenLoaded(const Theme& t) {   // every screen read (n > 0), in order, blocks contiguous, and menu set
    int at = 0;
    for (int s = 0; s < t.nScreens; ++s) {
        if (t.screens[s].first != at || t.screens[s].n == 0) return false;
        at += t.screens[s].n;
    }
    return at == t.nBlocks && t.menu == t.screenFor(C_MENU);
}
static void draft_engine_rule_drops() {
    const std::string radar = "{\"type\":\"radar\",\"rect\":[188,100,209,209]}";
    Files f = withScan(v2min::scanGo() + "," + radar + "," + radar);
    f["screens/codex.json"] = v2min::engineFile("codex", v2min::codexOpen() + "," + blk("map", 328, 52, 144, 168));
    char why[160]; const bool ok = run(f, why, sizeof why);
    const bool drawable = draftOf(f);
    expect(!ok && drawable && D.n == 2 && !strcmp(why, "screen \"scan\": more than one radar") && !strcmp(D.p[0].reason, why) &&
               isProblem(0, "screens/scan.json", 10, -1, "") && D.p[0].screen == 0 &&
               !strcmp(D.p[1].reason, "screen \"codex\": block 1: map needs the domain screen") && isProblem(1, "screens/codex.json", 1, -1, "") &&
               D.p[1].screen == 2,
           "draft_engine_rule_drops: scan's second radar (item 10) and codex's map (item 1) listed (got" + problems() + ")");
    const Screen& scan = TD.screens[0];
    const Screen& codex = TD.screens[2];
    int radars = 0;
    for (int i = 0; i < scan.n; ++i) radars += TD.blocks[scan.first + i].type == B_RADAR;
    bool origins = true;
    for (int i = 0; origins && i < scan.n; ++i) origins = D.origin[scan.first + i].item == i && D.origin[scan.first + i].child == -1;
    origins = origins && codex.n == 1 && TD.blocks[codex.first].type == B_LIST && D.origin[codex.first].item == 0;
    bool none = true;
    for (int i = TD.nBlocks; none && i < v2lim::MAX_BLOCKS; ++i) none = D.origin[i].item == -1 && TD.blocks[i].type == B_NONE;
    expect(scan.n == 10 && radars == 1 && origins && none && everyScreenLoaded(TD),
           "draft_engine_rule_drops: both blocks gone, scan and codex otherwise intact, every later screen loaded, nothing past nBlocks");
}
static void draft_engine_rule_drops_group() {   // a group holding an engine-only block: the child goes, the group stays
    const std::string grp = "{\"type\":\"group\",\"rect\":[0,100,480,100],\"blocks\":[" + text(0, 0, 60, 12, "G0") + "," +
                            blk("map", 0, 10, 144, 80) + "," + text(0, 0, 60, 12, "G2") + "]}";
    Files f = withScan(grp + "," + goGroup() + "," + text(8, 8, 60, 12, "Z"));
    char why[160]; run(f, why, sizeof why);
    const bool drawable = draftOf(f);
    expect(drawable && D.n == 1 && isProblem(0, "screens/scan.json", 0, 1, "") && !strcmp(D.p[0].reason, why) &&
               !strcmp(why, "screen \"scan\": block 2: map needs the domain screen"),
           "draft_engine_rule_drops_group: one problem at item 0, child 1 (got" + problems() + ")");
    const Screen& sc = TD.screens[0];
    bool kept = sc.n == 14 && TD.blocks[sc.first].type == B_GROUP && TD.blocks[sc.first + 1].group == sc.first &&
                TD.blocks[sc.first + 2].group == sc.first && !strcmp(TD.str(TD.blocks[sc.first + 2].str), "G2") &&
                D.origin[sc.first + 2].item == 0 && D.origin[sc.first + 2].child == 2 &&
                TD.blocks[sc.first + 3].type == B_GROUP && D.origin[sc.first + 3].item == 1;
    for (int k = 0; kept && k < 9; ++k) kept = TD.blocks[sc.first + 4 + k].group == sc.first + 3 && D.origin[sc.first + 4 + k].child == k;
    expect(kept && D.origin[sc.first + 13].item == 2 && everyScreenLoaded(TD),
           "draft_engine_rule_drops_group: group indices and origins shifted down by one");
}
static void draft_taps_listed_not_dropped() {
    const std::string small = "{\"type\":\"button\",\"rect\":[0,0,40,40],\"label\":\"B\",\"on_tap\":\"back\"},"
                              "{\"type\":\"button\",\"rect\":[100,0,40,40],\"label\":\"B\",\"on_tap\":\"back\"}";
    Files f = v2min::files(manifest(allIds()), {{"menu", v2min::filler() + "," + small}});
    char why[160]; const bool ok = run(f, why, sizeof why);
    const bool drawable = draftOf(f);
    const int m = 3;
    expect(!ok && drawable && D.n == 2 && !strcmp(D.p[0].reason, why) && !strcmp(why, "screen \"menu\": block 1: taps need 44x44") &&
               isProblem(0, "screens/menu.json", 1, -1, "") && D.p[0].screen == m &&
               !strcmp(D.p[1].reason, "screen \"menu\": block 2: taps need 44x44") && isProblem(1, "screens/menu.json", 2, -1, ""),
           "draft_taps_listed_not_dropped: two problems, at menu items 1 and 2 (got" + problems() + ")");
    expect(TD.screens[m].n == 3 && TD.blocks[TD.screens[m].first + 2].type == B_BUTTON && everyScreenLoaded(TD),
           "draft_taps_listed_not_dropped: both buttons kept");
}
static void draft_all_missing_engines() {
    const std::string scan = "{\"type\":\"button\",\"rect\":[0,52,44,44],\"label\":\"B\",\"on_tap\":\"go:codex\"},"
                             "{\"type\":\"button\",\"rect\":[52,52,44,44],\"label\":\"B\",\"on_tap\":\"go:menu\"}";
    Files f = v2min::files(manifest("\"scan\",\"codex\",\"menu\""), {{"scan", scan}});
    char why[160]; const bool ok = run(f, why, sizeof why);
    const bool drawable = draftOf(f);
    bool all = !ok && drawable && D.n == 8 && !strcmp(D.p[0].reason, why);
    int k = 0;
    for (int c = 0; all && c < C_N; ++c) {
        if (c == C_SCAN || c == C_CODEX || c == C_MENU) continue;
        all = !strcmp(D.p[k].reason, (std::string("engine screen \"") + kindName((ScreenKind)c) + "\" missing").c_str()) &&
              isProblem(k, "", -1, -1, "") && D.p[k].screen == -1;
        ++k;
    }
    expect(all, "draft_all_missing_engines: eight problems in kKinds order, no file (got" + problems() + ")");
    expect(TD.menu == 2 && everyScreenLoaded(TD), "draft_all_missing_engines: the three screens loaded, menu = the menu screen");
}
static void draft_all_unreachable() {
    Files f = v2min::files(manifest(allIds() + ",\"p1\",\"p2\",\"p3\""));
    for (const char* id : {"p1", "p2", "p3"}) f[std::string("screens/") + id + ".json"] = "{\"blocks\":[" + v2min::filler() + "]}";
    char why[160]; const bool ok = run(f, why, sizeof why);
    const bool drawable = draftOf(f);
    bool all = !ok && drawable && D.n == 3 && !strcmp(D.p[0].reason, why);
    for (int i = 0; all && i < 3; ++i) {
        const std::string id = "p" + std::to_string(i + 1);
        all = !strcmp(D.p[i].reason, ("screen \"" + id + "\" cannot be reached from \"scan\"").c_str()) &&
              isProblem(i, ("screens/" + id + ".json").c_str(), -1, -1, "") && D.p[i].screen == 11 + i;
    }
    expect(all && everyScreenLoaded(TD), "draft_all_unreachable: p1, p2, p3 in manifest order, each at its file (got" + problems() + ")");
}
static void draft_engine_twice_listed() {
    Files f = v2min::files(manifest(allIds() + ",\"dup\""));
    f["screens/dup.json"] = v2min::engineFile("codex", v2min::filler());
    char why[160]; const bool ok = run(f, why, sizeof why);
    const bool drawable = draftOf(f);
    expect(!ok && drawable && D.n == 2 && !strcmp(D.p[0].reason, why) && isProblem(0, "screens/dup.json", -1, -1, "engine") && D.p[0].screen == 11 &&
               !strcmp(D.p[1].reason, "screen \"dup\" cannot be reached from \"scan\"") && TD.screens[11].n == 1 && everyScreenLoaded(TD),
           "draft_engine_twice_listed: dup listed at its engine key, kept, then unreachable (got" + problems() + ")");
}

// Draft mode: the alert coverage rule is a screen's, listed once (no item), nothing dropped; a covering block is dropped.
static void draft_alert_coverage_listed() {
    Files f = withAlert(alertBlk(",\"when\":\"scan.alert.low\"") + "," + text(100, 120, 100, 20, "A"));
    char why[96]; const bool ok = run(f, why);
    const bool drawable = draftOf(f);
    const int s = 0;   // scan is screen 0
    expect(!ok && drawable && D.n == 2 && !strcmp(D.p[0].reason, why) && !strcmp(why, "screen \"scan\": block 10: covers the alert block") &&
               isProblem(0, "screens/scan.json", 10, -1, "") && !strcmp(D.p[1].reason, "screen \"scan\": no alert block shows at MED") &&
               isProblem(1, "screens/scan.json", -1, -1, "") && TD.screens[s].n == 10 && TD.blocks[TD.screens[s].first + 9].type == B_ALERT,
           "draft_alert_coverage_listed: the covering text dropped, then the screen's coverage listed, the alert kept (got" + problems() + ")");
}

// ---- GRIMOIRE: the seal block (scan screen only, square, 120 to 300 px; inks ground, bone, ember, blood, ash, violet) ----
static const Block* sealOf(const char* screen) {
    const Screen& sc = T.screens[indexOf(screen)];
    for (int i = 0; i < sc.n; ++i) if (T.blocks[sc.first + i].type == B_SEAL) return &T.blocks[sc.first + i];
    return nullptr;
}
static bool colourIs(const Color& c, uint8_t kind, uint16_t v) { return c.kind == kind && c.v == v; }
static void seal_keys() {
    static_assert(B_SEAL == B_ALERT + 1, "seal follows alert: earlier block type numbers unchanged");
    static_assert(v2lim::MIN_SEAL_BOX == v2seal::MIN_SIDE && v2lim::MAX_SEAL_BOX == v2seal::MAX_SIDE, "the loader's seal bounds are the renderer's");
    if (loads(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[136,56,208,208]}"), "seal_keys: a seal on the scan screen loads")) {
        const Block* b = sealOf("scan");
        expect(b && rectIs(b->r, 136, 56, 208, 208), "seal_keys: a seal block at its rect");
        expect(b && colourIs(b->seal.ground, 1, themepack::R_VOID) && colourIs(b->seal.bone, 1, themepack::R_BONE) &&
               colourIs(b->seal.ember, 1, themepack::R_LIVEHI) && colourIs(b->seal.blood, 1, themepack::R_SWEEP) &&
               colourIs(b->seal.ash, 1, themepack::R_DIM) && colourIs(b->seal.violet, 1, themepack::R_WITCH),
               "seal_keys: inks default as v2seal::defaultInks (void, bone, liveHi, sweep, dim, witch)");
    }
    if (loads(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[136,56,208,208],\"when\":\"!scan.alert\",\"inks\":{\"ember\":\"#E0412A\","
                         "\"blood\":\"red\",\"ash\":\"mix:void,bone,1/2\"}}"), "seal_keys: inks and when load")) {
        const Block* b = sealOf("scan");
        expect(b && b->seal.ember.kind == 2 && colourIs(b->seal.blood, 1, themepack::R_RED) && b->seal.ash.kind == 3 &&
               colourIs(b->seal.ground, 1, themepack::R_VOID) && colourIs(b->seal.violet, 1, themepack::R_WITCH) && b->modeNot,
               "seal_keys: inks stored (hex, role, mix), the rest default; the mode stored");
    }
    loads(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[0,60,120,120]}"), "seal_keys: side 120 loads");
    loads(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[0,0,300,300]}"), "seal_keys: side 300 loads");
    refuses(withMesh("{\"type\":\"seal\",\"rect\":[136,56,208,208]}"), "screen \"mesh\": block 0: seal needs the scan screen", "seal_keys: a seal on mesh");
    refuses(withX("{\"type\":\"seal\",\"rect\":[136,56,208,208]}"), "screen \"x\": block 0: seal needs the scan screen", "seal_keys: a seal on a plain screen");
    refuses(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[0,0,200,208]}"), "screen \"scan\": block 6: seal must be square", "seal_keys: 200 x 208");
    refuses(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[0,60,100,100]}"), "screen \"scan\": block 6: seal must be 120 to 300 px", "seal_keys: side 100");
    refuses(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[0,0,119,119]}"), "screen \"scan\": block 6: seal must be 120 to 300 px", "seal_keys: side 119");
    refuses(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[0,0,310,310]}"), "screen \"scan\": block 6: seal must be 120 to 300 px", "seal_keys: side 310");
    refuses(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[0,0,301,301]}"), "screen \"scan\": block 6: seal must be 120 to 300 px", "seal_keys: side 301");
    refuses(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[136,56,208,208]},{\"type\":\"seal\",\"rect\":[0,60,120,120]}"),
            "screen \"scan\": more than one seal", "seal_keys: two seals");
    for (const char* ink : {"glow", "panel", "edge", "cross"})
        refuses(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[136,56,208,208],\"inks\":{\"" + ink + "\":\"red\"}}"),
                "screen \"scan\": block 6: bad inks", std::string("seal_keys: ink ") + ink + " refused on a seal");
    refuses(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[136,56,208,208],\"inks\":{\"bone\":\"bone\",\"bone\":\"text\"}}"),
            "screen \"scan\": block 6: bad inks", "seal_keys: an ink twice");
    refuses(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[136,56,208,208],\"inks\":{\"bone\":\"nope\"}}"),
            "screen \"scan\": block 6: bad colour \"nope\"", "seal_keys: a bad colour");
    for (const char* k : {"\"bg\":\"void\"", "\"on_tap\":\"back\"", "\"ink\":\"dim\"", "\"on_hold\":\"back\""})
        refuses(withEngine(scanBlocks() + ",{\"type\":\"seal\",\"rect\":[136,56,208,208]," + k + "}"),
                (std::string("screens/scan.json: unknown key \"") + std::string(k).substr(1, std::string(k).find('"', 1) - 1) + "\"").c_str(),
                std::string("seal_keys: ") + k + " refused on a seal");
    for (const char* ink : {"ground", "violet"})
        refuses(withDomain(mapBlk(328, 52, 144, 168, std::string(",\"inks\":{\"") + ink + "\":\"edge\"}")), "screen \"domain\": block 0: bad inks",
                std::string("seal_keys: seal ink ") + ink + " refused on a map");
    refuses(withDetail(blk("chart", 8, 224, 464, 44, ",\"inks\":{\"ash\":\"edge\"}")), "screen \"detail\": block 0: bad inks", "seal_keys: seal ink refused on a chart");
    refuses(withAspect(blk("touchpad", 8, 80, 464, 140, ",\"inks\":{\"ember\":\"edge\"}")), "screen \"aspect\": block 0: bad inks", "seal_keys: seal ink refused on a touchpad");
}

// ---- EM3RITUS: the living parts ("em3" blocks) and the sigil alert ----
static std::string em3(const char* part, const char* rect, const std::string& more = "") {
    return std::string("{\"type\":\"em3\",\"part\":\"") + part + "\",\"rect\":" + rect + more + "}";
}
static Files scanOnly(const std::string& blocks) { Files f = withEngine(em3("scan", "[0,0,480,320]")); f["screens/scan.json"] = "{\"engine\":\"scan\",\"blocks\":[" + blocks + "]}";
    f["screens/attune.json"] = "{\"engine\":\"attune\",\"blocks\":[{\"type\":\"button\",\"rect\":[8,60,80,44],\"label\":\"A\",\"on_tap\":\"go:aspect\"}]}"; return f; }
static void em3_keys() {
    static_assert(B_EM3 == B_SEAL + 1, "em3 follows seal: earlier block type numbers unchanged");
    const std::string whole = "[0,0,480,320]";
    if (loads(scanOnly(em3("scan", whole.c_str())), "em3_keys: the daemon alone is a scan screen")) {
        const Screen& sc = T.screens[indexOf("scan")];
        expect(sc.n == 1 && T.blocks[sc.first].type == B_EM3 && T.blocks[sc.first].part == v2em3::PT_SCAN, "em3_keys: the part is stored");
        bool seen[v2lim::MAX_SCREENS]; v2nav::reachable(T, seen); bool all = true;
        for (int k : {C_CODEX, C_DOMAIN, C_MESH, C_FILES, C_ATTUNE, C_ECHOES, C_OMENS}) all = all && seen[T.screenFor((ScreenKind)k)];
        expect(all, "em3_keys: the halo menu leads to its eight screens");
    }
    loads(withMesh(em3("frame", whole.c_str()) + "," + em3("web", "[20,56,440,234]", ",\"when\":\"mesh.handheld\"")), "em3_keys: frame and web on mesh");
    refuses(withMesh(em3("scan", whole.c_str())), "screen \"mesh\": block 0: em3 scan needs the scan screen", "em3_keys: the daemon elsewhere");
    refuses(withEngine(scanBlocks() + "," + em3("web", "[20,56,440,234]")), "screen \"scan\": block 6: em3 web needs the mesh screen", "em3_keys: the web elsewhere");
    refuses(withEngine(scanBlocks() + "," + em3("gauge", "[221,71,250,125]")), "screen \"scan\": block 6: em3 gauge needs the detail screen", "em3_keys: the gauge elsewhere");
    refuses(withEngine(scanBlocks() + "," + em3("compass", "[22,52,236,236]")), "screen \"scan\": block 6: em3 compass needs the domain screen", "em3_keys: the compass elsewhere");
    refuses(scanOnly(em3("scan", "[0,0,480,300]")), "screen \"scan\": block 0: em3 scan must be at 0, 0, 480 x 320", "em3_keys: another rect");
    refuses(scanOnly(em3("scan", whole.c_str()) + "," + em3("frame", whole.c_str())), "screen \"scan\": block 1: em3 frame is part of em3 scan", "em3_keys: a frame over the daemon");
    refuses(withMesh(em3("frame", whole.c_str()) + "," + em3("frame", whole.c_str())), "screen \"mesh\": more than one em3 frame", "em3_keys: two frames");
    refuses(scanOnly("{\"type\":\"em3\",\"rect\":[0,0,480,320]}"), "screen \"scan\": block 0: missing \"part\"", "em3_keys: no part");
    refuses(scanOnly(em3("moon", whole.c_str())), "screen \"scan\": block 0: bad part", "em3_keys: an unknown part");
    refuses(withEngine(scanBlocks() + ",{\"type\":\"text\",\"rect\":[0,0,100,20],\"text\":\"A\",\"part\":\"scan\"}"), "screens/scan.json: unknown key \"part\"", "em3_keys: part on a text");
}
static void sigil_rite() {
    const std::string low = "{\"type\":\"alert\",\"rect\":[110,214,260,74],\"rite\":\"sigil\",\"when\":\"scan.alert.low\"},"
                            "{\"type\":\"alert\",\"rect\":[110,214,260,74],\"rite\":\"sigil\",\"when\":\"scan.alert.med\"},";
    auto high = [](const char* rect) { return std::string("{\"type\":\"alert\",\"rect\":") + rect + ",\"rite\":\"sigil\",\"when\":\"scan.alert.high\"}"; };
    if (loads(scanOnly(em3("scan", "[0,0,480,320]") + "," + low + high("[0,0,480,320]")), "sigil_rite: loads"))
        expect(T.blocks[T.screens[indexOf("scan")].first + 3].rite == scanr::RITE_SIGIL, "sigil_rite: stored");
    refuses(scanOnly(em3("scan", "[0,0,480,320]") + "," + low + high("[0,0,480,300]")), "screen \"scan\": block 3: alert: the sigil rite at HIGH needs the whole screen", "sigil_rite: HIGH smaller than the screen");
    refuses(scanOnly(em3("scan", "[0,0,480,320]") + ",{\"type\":\"alert\",\"rect\":[110,214,190,74],\"rite\":\"sigil\",\"when\":\"scan.alert.low\"}"),
            "screen \"scan\": block 1: alert: rect too small for the alert words (min 200x70)", "sigil_rite: a card too small");
}

// List rows: a font for the list's words and one per cell, the bars-and-dots tally, the burning sigil, names that fade.
static void cell_fonts_and_kinds() {
    auto files = [](const std::string& rows, const std::string& keys = "") {
        Files f = withEngine(scanBlocks());
        const size_t at = f["theme.json"].find('{') + 1; f["theme.json"].insert(at, "\"fonts\":[\"a.fnt\",\"b.fnt\"],");
        f["screens/omens.json"] = "{\"engine\":\"omens\",\"blocks\":[{\"type\":\"list\",\"rect\":[20,60,440,168],\"source\":\"omens.rows\",\"row_h\":56" + keys + ",\"rows\":[" + rows + "]}]}";
        return f;
    };
    if (loads(files("{\"kind\":\"sigil\",\"rect\":[4,4,48,48],\"field\":\"conf\"},{\"kind\":\"text\",\"rect\":[60,8,200,24],\"field\":\"omen\",\"font\":\"b.fnt\",\"fade\":true},"
                    "{\"kind\":\"text\",\"rect\":[60,34,200,16],\"field\":\"source\"}", ",\"font\":\"a.fnt\""), "cell_fonts: a list with fonts loads")) {
        const Block& b = T.blocks[T.screens[T.screenFor(C_OMENS)].first]; const Cell* c = &T.cells[b.firstCell];
        expect(b.font == 0 && c[0].kind == CK_SIGIL && c[1].font == 1 && c[1].fade && c[2].font == 0xFF && !c[2].fade, "cell_fonts: stored");
    }
    refuses(files("{\"kind\":\"text\",\"rect\":[60,8,200,24],\"field\":\"omen\",\"font\":\"c.fnt\"}"), "font \"c.fnt\" not listed", "cell_fonts: an unlisted font");
    refuses(files("{\"kind\":\"tally\",\"rect\":[4,4,48,16]}"), "screen \"omens\": block 0: cell 0: missing \"field\"", "cell_fonts: a tally without a field");
}

int main() {
    cell_fonts_and_kinds(); em3_keys(); sigil_rite();
    valid_theme_loads(); min_fixture_loads(); start_not_first(); kind_names(); refusals(); limits();
    truncated_screen_file(); why_truncates(); small_scratch(); format_of();
    blocks_parse(); group_relative(); sets_include(); strings_limit(); sizes(); fields();
    assets_listed(); menu_key(); theme_size(); blocks_96_per_screen(); text_y_and_underline_box();
    engine_screen_loads(); engine_rules(); scan_only_on_engine(); scan_block_sizes(); count_defaults(); parse_new_actions();
    text_y_bounds(); underline_bounds(); names_19();
    list_loads(); engine_codex_echoes(); list_rules(); list_needs_engine(); colour_forms(); button_edge_disabled(); parse_list_actions(); stage3_messages();
    engine_omens_files(); mode_keys(); para_keys(); para_align(); list_ext_keys(); row_actions(); new_actions_need_screen();
    engine_mesh_domain(); mesh_modes(); mesh_sources(); screen_actions(); map_keys(); para_fit();
    engine_menu_detail(); menu_detail_modes(); detail_sources(); detail_actions(); chart_keys(); band_ink(); value_clip();
    engine_attune(); attune_names(); taps_per_view(); view_of();
    engine_aspect(); aspect_names(); touchpad_keys(); aspect_taps_per_view();
    classic_refused(); classic_refused_in_set(); classic_refused_in_group(); classic_why_fits(); engine_twice(); engine_missing(); none_never_picked();
    taps_22_everywhere();
    draft_manifest_lists_all(); draft_files_list_all(); draft_manifest_syntax_once(); draft_missing_manifest();
    draft_bad_block_dropped(); draft_bad_child_drops_group(); draft_dropped_block_leaves_nothing(); draft_syntax_error_mid_file();
    draft_problem_cap(); draft_include_unknown_set(); draft_wrong_type_skipped();
    draft_engine_rule_drops(); draft_engine_rule_drops_group(); draft_taps_listed_not_dropped(); draft_all_missing_engines();
    draft_all_unreachable(); draft_engine_twice_listed();
    alert_block_loads(); alert_seance_font(); alert_rite_default(); alert_rite_and_clip_refused(); alert_clip(); alert_needs_alert_mode(); alert_too_small();
    alert_scan_only(); alert_coverage(); alert_covered(); scan_without_alert_loads(); draft_alert_coverage_listed();
    fx_names_roundtrip(); alert_video_loads(); alert_video_manifest(); alert_video_exclusive(); alert_fx_needs_video(); alert_fx_unknown();
    alert_fx_ms_range(); alert_video_unlisted(); alert_video_odd_rect(); alert_x_count();
    words_loads(); words_needs_all(); words_outside(); words_overlap(); words_too_small_5x7(); words_font_unlisted(); words_on_rite_block();
    draft_alert_x_restored();
    seal_keys();
    expect(drafts > 400, "draft invariant checked on " + std::to_string(drafts) + " loads");
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
