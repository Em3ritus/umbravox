// Host test for ui/v2/theme.h + ui/v2/loader.cpp -- the format-2 theme loader.
// Every refusal reason is pinned, because it is what the owner reads in the log.
// Built with ASan/UBSan (untrusted SD input).
#include "../ui/v2/theme.h"
#include "../ui/themepack.h"
#include "../ui/v2/nav.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using namespace v2theme;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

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

static std::string screenFile(const std::string& classic) {
    return "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,320],\"screen\":\"" + classic + "\"}]}";
}
static std::string manifest(const std::string& screens, const std::string& extra = "", const std::string& start = "scan") {
    return "{\"format\":2,\"board\":\"waveshare35\",\"name\":\"UMBRAVOX\",\"author\":\"Em3ritus\",\"start\":\"" + start +
           "\",\"screens\":[" + screens + "]" + extra + "}";
}
static std::string allIds() { std::string s; for (const char* id : kIds) { if (!s.empty()) s += ","; s += std::string("\"") + id + "\""; } return s; }
static Files valid() {
    Files f;
    f["theme.json"] = manifest(allIds());
    for (const char* id : kIds) f[std::string("screens/") + id + ".json"] = screenFile(id);
    return f;
}

static Theme T;                           // big: static, not on the stack
static std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);

static bool run(Files& f, char* why, size_t whyCap = 96) {
    Source src{&readMem, &f};
    why[0] = 0;
    return load(src, T, scratch.data(), scratch.size(), why, whyCap);
}
static void refuses(Files f, const char* want, const char* name) {
    char why[96];
    const bool ok = run(f, why);
    expect(!ok && !strcmp(why, want), std::string(name) + ": \"" + want + "\"" + (ok ? " (loaded!)" : strcmp(why, want) ? std::string(" got \"") + why + "\"" : ""));
}
static void refusesPrefix(Files f, const char* want, const char* name) {
    char why[96];
    const bool ok = run(f, why);
    expect(!ok && !strncmp(why, want, strlen(want)) && strstr(why, " at byte "), std::string(name) + ": got \"" + why + "\"");
}

static int indexOf(const char* id) { for (int i = 0; i < T.nScreens; ++i) if (!strcmp(T.screens[i].id, id)) return i; return -1; }

static void valid_theme_loads() {
    Files f = valid(); char why[96];
    const bool ok = run(f, why);
    expect(ok, std::string("valid_theme_loads: loads (") + why + ")");
    expect(T.nScreens == 11 && T.nBlocks == 11, "valid_theme_loads: 11 screens, 11 blocks");
    expect(T.start == indexOf("scan"), "valid_theme_loads: start is scan");
    expect(T.screenFor(C_MENU) == indexOf("menu") && T.screenFor(C_FILES) == indexOf("files"), "valid_theme_loads: screenFor");
    expect(!strcmp(T.name, "UMBRAVOX") && !strcmp(T.author, "Em3ritus"), "valid_theme_loads: name + author");
    bool full = true;
    for (int i = 0; i < T.nBlocks; ++i) { const Rect16 r = T.blocks[i].r; full &= r.x == 0 && r.y == 0 && r.w == 480 && r.h == 320 && T.blocks[i].type == B_CLASSIC; }
    expect(full, "valid_theme_loads: every block is a full-panel classic");
    bool own = true;
    for (int i = 0; i < T.nScreens; ++i) own &= T.screens[i].n == 1 && T.blocks[T.screens[i].first].classic == T.screens[i].first;  // valid() wraps in kIds order
    expect(own, "valid_theme_loads: screen i owns block i");
}

static void start_not_first() {
    Files f = valid();
    std::string ids = "\"menu\"";
    for (const char* id : kIds) if (strcmp(id, "menu")) ids += std::string(",\"") + id + "\"";
    f["theme.json"] = manifest(ids, "", "files");
    char why[96];
    expect(run(f, why) && T.start == indexOf("files") && T.screens[0].id == std::string("menu"), "start_not_first: start = files, menu first");
}

static void classic_names() {
    Classic c;
    bool all = true;
    for (int i = 0; i < C_N; ++i) all &= classicFrom(kIds[i], c) && c == i && !strcmp(classicName((Classic)i), kIds[i]);
    expect(all && !classicFrom("grimoire", c), "classic_names: round trip, unknown refused");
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
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,320],\"screen\":\"scan\"}],\"fx\":1}"; refuses(f, "screens/scan.json: unknown key \"fx\"", "unknown screen key"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,320],\"screen\":\"scan\",\"fx\":1}]}"; refuses(f, "screens/scan.json: unknown key \"fx\"", "unknown block key"); }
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
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"list\",\"rect\":[0,0,480,320]}]}"; refuses(f, "screen \"scan\": unknown block type \"list\"", "unknown type"); }
    { Files f = valid(); f["screens/scan.json"] = screenFile("grimoire"); refuses(f, "screen \"scan\": unknown classic screen \"grimoire\"", "unknown classic"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect 3 ints"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,320,1],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect 5 ints"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,0,320],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect zero width"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[1,0,480,320],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect off the right edge"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[-1,0,10,10],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect negative x"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,2147483647,320],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect huge w (no overflow)"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,\"320\"],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect string"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,240,320],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": a classic block must fill the screen or the body", "classic not full"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,320]}]}"; refuses(f, "screen \"scan\": missing \"screen\"", "classic without screen"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"rect\":[0,0,480,320],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": missing \"type\"", "block without type"); }
    { Files f = valid(); std::string b = "{\"type\":\"classic\",\"rect\":[0,0,480,320],\"screen\":\"scan\"}";
      f["screens/scan.json"] = "{\"blocks\":[" + b + "," + b + "]}"; refuses(f, "screen \"scan\": a classic block must be first", "two blocks"); }
    { Files f = valid(); f["screens/scan.json"] = screenFile("menu"); refuses(f, "classic screen \"menu\" used twice", "classic twice"); }
    { Files f = valid(); std::string ids; for (const char* id : kIds) if (strcmp(id, "echoes")) { if (!ids.empty()) ids += ","; ids += std::string("\"") + id + "\""; }
      f["theme.json"] = manifest(ids); refuses(f, "classic screen \"echoes\" missing", "classic missing"); }
}

static void limits() {
    { Files f = valid(); std::string ids = allIds();
      for (int i = 0; i < 22; ++i) { const std::string id = "x" + std::to_string(i); ids += ",\"" + id + "\""; f["screens/" + id + ".json"] = screenFile("scan"); }
      f["theme.json"] = manifest(ids); refuses(f, "too many screens", "33 screens"); }
    { Files f = valid(); std::string b = "{\"type\":\"classic\",\"rect\":[0,0,480,320],\"screen\":\"scan\"}", bl = b;
      for (int i = 1; i < 49; ++i) bl += "," + b;
      f["screens/scan.json"] = "{\"blocks\":[" + bl + "]}"; refuses(f, "screen \"scan\": too many blocks", "49 blocks"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.resize(v2lim::MAX_MANIFEST, ' '); f["theme.json"] = m; char why[96];
      expect(run(f, why), std::string("manifest exactly at cap loads (") + why + ")"); }
    { Files f = valid(); std::string m = manifest(allIds()); m.resize(v2lim::MAX_MANIFEST + 1, ' '); f["theme.json"] = m; refuses(f, "theme.json over 8192 bytes", "manifest one over cap"); }
}

static void truncated_screen_file() {
    const std::string full = screenFile("scan");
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
    const bool ok = load(src, T, scratch.data(), scratch.size(), why, 8);
    expect(!ok && strlen(why) == 7 && why[8] == 'Z', "why_truncates: 7 chars + NUL, nothing past the cap");
}

static void small_scratch() {
    Files f = valid(); char why[96];
    Source src{&readMem, &f};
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
static const char* kMenuBody = "{\"type\":\"classic\",\"rect\":[0,44,480,230],\"screen\":\"menu\"}";
static std::string body(const char* c) { return std::string("{\"type\":\"classic\",\"rect\":[0,44,480,230],\"screen\":\"") + c + "\"}"; }
static std::string text(int x, int y, int w, int h, const std::string& t, const std::string& extra = "") {
    return "{\"type\":\"text\",\"rect\":[" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(w) + "," + std::to_string(h) +
           "],\"text\":\"" + t + "\"" + extra + "}";
}
// valid() plus a block-only screen "x" (its blocks given), reached from a MENU footer button.
static Files withX(const std::string& xBlocks, const std::string& extra = "", const std::string& xKeys = "") {
    Files f = valid();
    f["theme.json"] = manifest(allIds() + ",\"x\"", extra);
    f["screens/menu.json"] = std::string("{\"blocks\":[") + kMenuBody + ",{\"type\":\"button\",\"rect\":[0,276,96,44],\"label\":\"X\",\"on_tap\":\"go:x\"}]}";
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

static void classic_body_rect() {
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[" + body("scan") + "]}"; loads(f, "classic_body_rect: body band loads"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,40,480,230],\"screen\":\"scan\"}]}";
      refuses(f, "screen \"scan\": a classic block must fill the screen or the body", "classic_body_rect: y 40"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[" + text(0, 0, 100, 20, "A") + "," + body("scan") + "]}";
      refuses(f, "screen \"scan\": a classic block must be first", "classic_body_rect: classic second"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[" + body("scan") + "," + text(0, 200, 100, 60, "A") + "]}";
      refuses(f, "screen \"scan\": block 1 overlaps the classic block", "classic_body_rect: overlap"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[" + body("scan") + "," + text(0, 274, 96, 46, "A") + "]}";
      loads(f, "classic_body_rect: footer block beside the body loads"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,320],\"screen\":\"scan\"}," + text(0, 0, 100, 20, "A") + "]}";
      refuses(f, "screen \"scan\": block 1 overlaps the classic block", "classic_body_rect: nothing beside a full-panel classic"); }
}

static Files withSet(const std::string& setBlocks, const std::string& scanBlocks) {
    Files f = valid();
    f["theme.json"] = manifest(allIds(), ",\"sets\":[\"bars\"]");
    f["sets/bars.json"] = "{\"blocks\":[" + setBlocks + "]}";
    f["screens/scan.json"] = "{\"blocks\":[" + scanBlocks + "]}";
    return f;
}

static void sets_include() {
    const std::string two = text(0, 0, 100, 20, "A") + "," + text(0, 280, 100, 20, "B");
    if (loads(withSet(two, body("scan") + ",{\"include\":\"bars\"}"), "sets_include: loads")) {
        const Screen& sc = T.screens[indexOf("scan")];
        expect(sc.n == 3 && T.blocks[sc.first].type == B_CLASSIC && !strcmp(T.str(T.blocks[sc.first + 1].str), "A") &&
               !strcmp(T.str(T.blocks[sc.first + 2].str), "B"), "sets_include: 3 blocks in order");
    }
    refuses(withSet(two, body("scan") + ",{\"include\":\"nope\"}"), "unknown set \"nope\"", "sets_include: unknown set");
    refuses(withSet(two + "," + body("scan"), body("scan")), "sets/bars.json: a set cannot hold a classic block or an include", "sets_include: classic in a set");
    refuses(withSet(two + ",{\"include\":\"bars\"}", body("scan")), "sets/bars.json: a set cannot hold a classic block or an include", "sets_include: include in a set");
    { Files f = withSet(two, body("scan")); f.erase("sets/bars.json"); refuses(f, "sets/bars.json missing", "sets_include: set file missing"); }
    { Files f = withSet(two, body("scan")); f["theme.json"] = manifest(allIds(), ",\"sets\":[\"a\",\"b\",\"c\",\"d\",\"e\"]"); refuses(f, "too many sets", "sets_include: 5 sets"); }
    {   const std::string grp = "{\"type\":\"group\",\"rect\":[0,0,480,44],\"blocks\":[" + text(0, 0, 100, 20, "G") + "]}";
        if (loads(withSet(grp, body("scan") + ",{\"include\":\"bars\"}"), "sets_include: a set with a group loads")) {
            const Screen& sc = T.screens[indexOf("scan")];
            expect(T.blocks[sc.first + 2].group == (int)sc.first + 1, "sets_include: the copied child points at the copied group");
        }
    }
    {   const std::string full = "{\"blocks\":[" + two + "]}";
        bool all = true;
        for (size_t n = 0; n < full.size(); ++n) {
            Files f = withSet(two, body("scan"));
            f["sets/bars.json"] = full.substr(0, n);
            char why[96];
            if (run(f, why) || !why[0]) { all = false; printf("    prefix %zu accepted\n", n); }
        }
        expect(all, "sets_include: every prefix of sets/bars.json refused");
    }
    {   std::string xb;
        for (int i = 0; i < 47; ++i) xb += text(0, 0, 100, 20, "T") + ",";
        xb += "{\"include\":\"bars\"}";
        Files f = withX(xb, ",\"sets\":[\"bars\"]");
        f["sets/bars.json"] = "{\"blocks\":[" + two + "]}";
        refuses(f, "screen \"x\": too many blocks", "sets_include: 49 blocks after include");
    }
}

static void strings_limit() {
    Files f = valid();
    int k = 0;
    for (const char* id : kIds) {
        std::string b = body(id);
        for (int i = 0; i < 28; ++i) { char t[32]; snprintf(t, sizeof t, "%031d", k++); b += "," + text(0, 0, 100, 20, t); }
        f[std::string("screens/") + id + ".json"] = "{\"blocks\":[" + b + "]}";
    }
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
        expect(b.source == 5 /* S_REC */ && b.show == SH_REC && !strcmp(T.str(b.str), "R {}") && b.tone[T_ALERT].kind == 2 && b.tone[T_ALERT].v == 0x07E0 &&
               b.tone[T_GOOD].kind == 1 && b.tone[T_GOOD].v == themepack::R_GREEN && b.ulY == 30 && b.ulWhen == UW_ON && b.ulInk.v == themepack::R_WITCHHI &&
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
    if (loads(valid(), "menu_key: absent loads")) expect(T.menu == indexOf("menu"), "menu_key: absent = the screen wrapping classic menu");
    if (loads(withX(text(0, 0, 100, 20, "A"), ",\"menu\":\"x\""), "menu_key: x loads")) expect(T.menu == indexOf("x"), "menu_key: menu = x");
}

static void stage1_themes_still_load() {
    if (!loads(valid(), "stage1_themes_still_load")) return;
    expect(T.nBlocks == 11 && T.blocks[0].type == B_CLASSIC && T.blocks[0].str == 0xFFFF && T.blocks[0].group == -1, "stage1_themes_still_load: 11 classics, no strings");
}

static void theme_size() {
    printf("    sizeof(Theme) = %zu, sizeof(Block) = %zu\n", sizeof(Theme), sizeof(Block));
    expect(sizeof(Theme) <= 65536, "theme_size: Theme <= 64 KB");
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
    f["screens/scan.json"] = "{\"engine\":\"" + engine + "\",\"blocks\":[" + blocks + "]}";
    return f;
}

static void engine_screen_loads() {
    if (!loads(withEngine(scanBlocks()), "engine_screen_loads: loads")) return;
    const int s = indexOf("scan");
    expect(T.wraps(s) == C_SCAN && T.screenFor(C_SCAN) == s && T.classicBlock(s) == -1 && T.screens[s].engine == C_SCAN,
           "engine_screen_loads: wraps scan, screenFor(C_SCAN), no classic block");
    const Block* b = &T.blocks[T.screens[s].first];
    expect(b[0].type == B_COUNT && b[1].type == B_BADGE && b[2].type == B_CHANNEL && b[3].type == B_RADAR && b[4].type == B_SPECTRUM,
           "engine_screen_loads: the five scan block types in file order");
    expect(T.wraps(indexOf("menu")) == C_MENU && T.screens[indexOf("menu")].engine == C_N, "engine_screen_loads: a classic screen wraps its classic");
}

static void engine_rules() {
    refuses(withEngine(scanBlocks(), "menu"), "screen \"scan\": bad engine \"menu\"", "engine_rules: engine menu");
    refuses(withEngine(body("scan") + "," + blk("badge", 124, 0, 62, 40)), "screen \"scan\": an engine screen cannot hold a classic block",
            "engine_rules: a classic block on an engine screen");
    {   Files f = withX(scanBlocks());
        f["screens/x.json"] = "{\"engine\":\"scan\",\"blocks\":[" + scanBlocks() + "]}";
        refuses(f, "scan is wrapped twice", "engine_rules: classic scan plus an engine scan screen"); }
    {   Files f = valid();
        f["screens/scan.json"] = "{\"blocks\":[" + blk("button", 0, 0, 96, 44, ",\"label\":\"M\",\"on_tap\":\"menu\"") + "]}";
        refuses(f, "classic screen \"scan\" missing", "engine_rules: no scan wrapper at all"); }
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

int main() {
    valid_theme_loads(); start_not_first(); classic_names(); refusals(); limits();
    truncated_screen_file(); why_truncates(); small_scratch(); format_of();
    blocks_parse(); group_relative(); classic_body_rect(); sets_include(); strings_limit(); sizes(); fields();
    assets_listed(); menu_key(); stage1_themes_still_load(); theme_size(); text_y_and_underline_box();
    engine_screen_loads(); engine_rules(); scan_only_on_engine(); scan_block_sizes(); count_defaults(); parse_new_actions();
    text_y_bounds(); underline_bounds(); names_19();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
