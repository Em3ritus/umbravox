// Host test for ui/v2/theme.h + ui/v2/loader.cpp -- the format-2 theme loader.
// Every refusal reason is pinned, because it is what the owner reads in the log.
// Built with ASan/UBSan (untrusted SD input).
#include "../ui/v2/theme.h"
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
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,320],\"screen\":\"scan\"}],\"bg\":1}"; refuses(f, "screens/scan.json: unknown key \"bg\"", "unknown screen key"); }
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
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"radar\",\"rect\":[0,0,480,320]}]}"; refuses(f, "screen \"scan\": unknown block type \"radar\"", "unknown type"); }
    { Files f = valid(); f["screens/scan.json"] = screenFile("grimoire"); refuses(f, "screen \"scan\": unknown classic screen \"grimoire\"", "unknown classic"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect 3 ints"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,320,1],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect 5 ints"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,0,320],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect zero width"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[1,0,480,320],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect off the right edge"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[-1,0,10,10],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect negative x"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,2147483647,320],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect huge w (no overflow)"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,\"320\"],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": block 0: bad rect", "rect string"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,240,320],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": a classic block must fill the screen", "classic not full"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,320]}]}"; refuses(f, "screen \"scan\": missing \"screen\"", "classic without screen"); }
    { Files f = valid(); f["screens/scan.json"] = "{\"blocks\":[{\"rect\":[0,0,480,320],\"screen\":\"scan\"}]}"; refuses(f, "screen \"scan\": missing \"type\"", "block without type"); }
    { Files f = valid(); std::string b = "{\"type\":\"classic\",\"rect\":[0,0,480,320],\"screen\":\"scan\"}";
      f["screens/scan.json"] = "{\"blocks\":[" + b + "," + b + "]}"; refuses(f, "screen \"scan\": a classic block must be the only block", "two blocks"); }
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

int main() {
    valid_theme_loads(); start_not_first(); classic_names(); refusals(); limits();
    truncated_screen_file(); why_truncates(); small_scratch(); format_of();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
