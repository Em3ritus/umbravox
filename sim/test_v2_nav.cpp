// Host test for ui/v2/nav.h + the loader's navigation checks: the fixed action list, what each
// action opens, reachability, and the tap rules (44 px, one hold, the hit-list budget). Built with ASan/UBSan.
#include "../ui/v2/nav.h"
#include "../ui/layout_engine.h"
#include "v2_min_fixture.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using namespace v2theme;
using namespace v2nav;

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
static std::string allIds() { std::string s; for (const char* id : kIds) { if (!s.empty()) s += ","; s += std::string("\"") + id + "\""; } return s; }
static std::string manifest(const std::string& screens, const std::string& extra = "") {
    return "{\"format\":2,\"board\":\"waveshare35\",\"name\":\"NAV\",\"start\":\"scan\",\"screens\":[" + screens + "]" + extra + "}";
}
static const std::string kMenuBtn = "{\"type\":\"button\",\"rect\":[0,0,44,44],\"icon\":\"menu\",\"on_tap\":\"menu\"}";
static std::string button(int x, int y, int w, int h, const std::string& tap) {
    return "{\"type\":\"button\",\"rect\":[" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(w) + "," + std::to_string(h) +
           "],\"label\":\"B\",\"on_tap\":\"" + tap + "\"}";
}
// The shared classic-free shape (v2min: 11 engine screens, scan's nine go: buttons reach the rest), and "about", a plain
// screen nothing links to until a test wires it.
static Files shape(const std::map<std::string, std::string>& blocks = {}) { return v2min::files(manifest(allIds()), blocks); }
static Files withAbout(const std::string& aboutBlocks) { return v2min::files(manifest(allIds() + ",\"about\""), {{"about", aboutBlocks}}); }
// ... and the menu holding the MENU button then a go:about button, so about is reachable.
static Files aboutReachable(const std::string& aboutBlocks) {
    Files f = withAbout(aboutBlocks);
    f["screens/menu.json"] = v2min::engineFile("menu", kMenuBtn + "," + button(0, 276, 96, 44, "go:about"));
    return f;
}
static Theme T;
static std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
static bool run(Files& f, char* why) { Source src{&readMem, &f}; why[0] = 0; return load(src, T, scratch.data(), scratch.size(), why, 96); }
static void refuses(Files f, const char* want, const std::string& name) {
    char why[96]; const bool ok = run(f, why);
    expect(!ok && !strcmp(why, want), name + ": \"" + want + "\"" + (ok ? " (loaded!)" : strcmp(why, want) ? std::string(" got \"") + why + "\"" : ""));
}
static bool loads(Files f, const std::string& name) {
    char why[96]; const bool ok = run(f, why);
    expect(ok, name + (ok ? "" : std::string(" (") + why + ")"));
    return ok;
}
static int indexOf(const char* id) { for (int i = 0; i < T.nScreens; ++i) if (!strcmp(T.screens[i].id, id)) return i; return -1; }

static void parse_actions() {
    const char* ids[] = {"scan", "files", "about"};
    struct { const char* s; uint8_t kind; } ok[] = {
        {"go:files", ACT_GO}, {"back", ACT_BACK}, {"menu", ACT_MENU}, {"mark_poi", ACT_MARK_POI}, {"record.start", ACT_REC_START},
        {"record.stop", ACT_REC_STOP}, {"record.toggle", ACT_REC_TOGGLE}, {"set:bridge=on", ACT_BRIDGE_ON}, {"set:bridge=off", ACT_BRIDGE_OFF},
        {"set:bridge=toggle", ACT_BRIDGE_TOGGLE}, {"open:gps", ACT_OPEN_GPS}, {"open:power", ACT_OPEN_POWER}, {"open:bridge", ACT_OPEN_BRIDGE}};
    bool all = true;
    for (auto& k : ok) {
        Action a{0, 0}; char why[64] = "";
        if (!parseAction(k.s, ids, 3, a, why, sizeof why) || a.kind != k.kind) { all = false; printf("    %s -> %d (%s)\n", k.s, a.kind, why); }
    }
    expect(all, "parse_actions: every action of decision 6 parses to its kind");
    Action a{0, 0}; char why[64];
    expect(parseAction("go:files", ids, 3, a, why, sizeof why) && a.kind == ACT_GO && a.arg == 1, "parse_actions: go:files -> {ACT_GO, 1}");
    struct { const char* s; const char* why; } bad[] = {
        {"go:", "go to unknown screen \"\""}, {"go:nope", "go to unknown screen \"nope\""}, {"Go:scan", "unknown action \"Go:scan\""},
        {"set:bridge=maybe", "unknown action \"set:bridge=maybe\""}, {"record", "unknown action \"record\""}, {"", "unknown action \"\""}};
    for (auto& k : bad) {
        why[0] = 0;
        const bool r = parseAction(k.s, ids, 3, a, why, sizeof why);
        expect(!r && !strcmp(why, k.why), std::string("parse_actions: \"") + k.s + "\" refused: " + why);
    }
}

static void reachable_min_shape() {
    if (loads(shape(), "reachable_min_shape: loads")) expect(unreachable(T) == -1, "reachable_min_shape: every screen reachable");
    std::string noMenu;   // scan's go: buttons without the one to menu (the same rects as v2min::scanGo)
    static const char* const to[9] = {"domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "files"};
    for (int k = 0; k < 9; ++k)
        if (strcmp(to[k], "menu")) noMenu += (noMenu.empty() ? "" : ",") + button(8 + 52 * k, 52, 44, 44, std::string("go:") + to[k]);
    refuses(shape({{"scan", noMenu}}), "screen \"menu\" cannot be reached from \"scan\"", "reachable_min_shape: no MENU button anywhere");
}

static void unreachable_reported() {
    refuses(withAbout(button(0, 0, 100, 44, "back")), "screen \"about\" cannot be reached from \"scan\"", "unreachable_reported: about");
    Files f = aboutReachable(button(0, 0, 100, 44, "back"));
    if (loads(f, "unreachable_reported: go:about on menu loads")) {
        const int m = indexOf("menu"), a = indexOf("about");
        const Block& b = T.blocks[T.screens[m].first + 1];
        expect(b.tap.kind == ACT_GO && b.tap.arg == a && target(T, m, b.tap) == a, "unreachable_reported: the button's target is about");
        expect(target(T, m, T.blocks[T.screens[m].first].tap) == T.menu && target(T, a, T.blocks[T.screens[a].first].tap) == -1,
               "unreachable_reported: menu -> T.menu, back -> -1");
    }
    refuses(withAbout(button(0, 0, 100, 44, "go:detail")), "screen \"about\": block 0: go:detail needs a row (stage 4)", "unreachable_reported: go:detail");
    refuses(withAbout(button(0, 0, 100, 44, "go:nowhere")), "screen \"about\": block 0: go to unknown screen \"nowhere\"", "unreachable_reported: unknown screen");
    refuses(withAbout(button(0, 0, 100, 44, "jump")), "screen \"about\": block 0: unknown action \"jump\"", "unreachable_reported: unknown action");
}

static void tap_size() {
    refuses(withAbout(button(0, 0, 43, 44, "back")), "screen \"about\": block 0: taps need 44x44", "tap_size: 43 wide");
    Files f = withAbout("{\"type\":\"value\",\"rect\":[0,0,44,44],\"source\":\"gps.fix\",\"on_tap\":\"back\"}");
    f["screens/menu.json"] = v2min::engineFile("menu", kMenuBtn + "," + button(0, 276, 96, 44, "go:about"));
    loads(f, "tap_size: a 44x44 value with on_tap loads");
    refuses(withAbout("{\"type\":\"group\",\"rect\":[0,0,200,100],\"on_tap\":\"back\",\"blocks\":[" + button(0, 0, 50, 50, "back") + "]}"),
            "screen \"about\": a group with on_tap cannot hold taps", "tap_size: tap inside a tap group");
    refuses(withAbout("{\"type\":\"text\",\"rect\":[0,0,40,40],\"text\":\"A\",\"on_hold\":\"back\"}"), "screen \"about\": block 0: taps need 44x44", "tap_size: hold needs 44 too");
}

static void taps_limit_plain() {
    auto aboutWith = [](int taps) {
        std::string b;
        for (int i = 0; i < taps; ++i) b += std::string(i ? "," : "") + button(i * 4, 0, 44, 44, "back");
        return aboutReachable(b);
    };
    loads(aboutWith(22), "taps_limit_plain: 22 on a block-only screen load");
    refuses(aboutWith(23), "screen \"about\": too many taps", "taps_limit_plain: 23");
}

static void one_hold() {
    refuses(withAbout("{\"type\":\"text\",\"rect\":[0,0,50,50],\"text\":\"A\",\"on_hold\":\"back\"},{\"type\":\"text\",\"rect\":[60,0,50,50],\"text\":\"B\",\"on_hold\":\"menu\"}"),
            "screen \"about\": more than one on_hold", "one_hold: two holds");
}

static void button_needs_tap() {
    refuses(withAbout("{\"type\":\"button\",\"rect\":[0,0,50,50],\"label\":\"A\"}"), "screen \"about\": a button needs on_tap", "button_needs_tap");
}

// Scan is an engine screen; Codex can be reached only from Scan, and Domain only from Codex. The menu holds the six tile
// buttons, so the rest is reachable (Detail by the domain list's open).
static const char* const kTiles[] = {"echoes", "mesh", "omens", "files", "attune", "aspect"};
static std::string tileButtons(int drop) {
    const uieng::MenuLayout m = uieng::menu(480, 320);
    std::string blocks;
    for (int i = 0; i < 6; ++i)
        if (i != drop) blocks += (blocks.empty() ? "" : ",") + button(m.cells[i].x, m.cells[i].y, m.cells[i].w, m.cells[i].h, std::string("go:") + kTiles[i]);
    return blocks;
}
static Files engineReach(const std::string& scanTap) {
    return shape({{"scan", button(0, 276, 96, 44, "go:menu") + (scanTap.empty() ? "" : "," + button(96, 276, 96, 44, scanTap))},
                  {"menu", tileButtons(-1)},
                  {"codex", button(0, 276, 96, 44, "go:domain")}});
}
static void reach_engine() {
    refuses(engineReach(""), "screen \"domain\" cannot be reached from \"scan\"", "reach_engine: no filter or go:codex -> codex (and domain) unreachable");
    loads(engineReach("filter:wifi"), "reach_engine: filter:wifi reaches codex");
    loads(engineReach("go:codex"), "reach_engine: go:codex reaches codex");
    if (loads(engineReach("filter:ble"), "reach_engine: filter:ble loads"))
        expect(target(T, indexOf("scan"), Action{ACT_FILTER, 2}) == T.screenFor(C_CODEX), "reach_engine: target(filter) is codex");
}


// Stage 4: an engine Codex has no classic edges; Detail is reached through a list's open.
static Files openReach(bool open) {
    Files f = engineReach("go:codex");
    f["screens/codex.json"] = v2min::engineFile("codex", "{\"type\":\"list\",\"rect\":[0,88,396,132],\"source\":\"codex.filtered\",\"row_h\":44,\"rows\":[]" +
                              std::string(open ? ",\"on_tap\":\"open\"" : "") + "}," + button(0, 276, 96, 44, "go:domain"));
    return f;
}
// Any valid theme also reaches Detail through the domain list's open, so the check is on the codex screen's own edges.
static bool codexReachesDetail() {
    const int cs = indexOf("codex");
    const Screen& sc = T.screens[cs];
    bool d = false;
    for (int i = 0; i < sc.n; ++i) { const Block& b = T.blocks[sc.first + i]; d |= target(T, cs, b.tap) == T.screenFor(C_DETAIL) || target(T, cs, b.hold) == T.screenFor(C_DETAIL); }
    return d;
}
static void reach_open() {
    if (loads(openReach(false), "reach_open: an engine codex without open loads"))
        expect(T.wraps(indexOf("codex")) == C_CODEX && !codexReachesDetail(), "reach_open: an engine codex, no block edge to detail");
    if (loads(openReach(true), "reach_open: a list with open loads"))
        expect(codexReachesDetail() && target(T, indexOf("codex"), Action{ACT_OPEN_ROW, 0}) == T.screenFor(C_DETAIL) && T.screenFor(C_DETAIL) >= 0,
               "reach_open: the list's open is the codex screen's edge to detail");
    expect(target(T, indexOf("codex"), Action{ACT_FILTER, 3}) == T.screenFor(C_CODEX), "reach_open: filter:located targets codex");
}

// Stage 6a (T6 carry): an engine Menu has no classic block, so its six tile buttons (go:) are the only edges to Echoes, Mesh,
// Omens, Files, Attune and Aspect (v1's menuHits Navs). Each tile's edge counts: drop one and that screen is unreachable.
// (Here scan reaches only menu, codex and domain, so dropping a tile loses its screen; attune also lost, as mesh holds no classic body.)
static Files engineMenu(int drop) {
    return shape({{"scan", button(0, 276, 96, 44, "go:menu") + "," + button(96, 276, 96, 44, "go:codex") + "," + button(192, 276, 96, 44, "go:domain")},
                  {"menu", tileButtons(drop)}});
}
static void reach_engine_menu() {
    if (loads(engineMenu(-1), "reach_engine_menu: an engine menu with its six tiles loads")) {
        const int mn = indexOf("menu");
        expect(T.wraps(mn) == C_MENU && unreachable(T) == -1, "reach_engine_menu: an engine menu, every screen reachable");
        const Screen& sc = T.screens[mn];
        int n = 0;
        for (int i = 0; i < sc.n; ++i) {
            const Block& b = T.blocks[sc.first + i];
            for (int k = 0; k < 6; ++k) n += b.tap.kind == ACT_GO && target(T, mn, b.tap) == indexOf(kTiles[k]);
        }
        expect(n == 6, "reach_engine_menu: the six tiles are the menu's edges to their screens");
    }
    for (int i = 0; i < 6; ++i)
        refuses(engineMenu(i), (std::string("screen \"") + kTiles[i] + "\" cannot be reached from \"scan\"").c_str(),
                std::string("reach_engine_menu: without the ") + kTiles[i] + " tile");
}

// ---- stage 6c pins (plan decision 5): green before and after the classic code goes ----
// Every edge is a block's action: the v2min theme reaches every screen through scan's go: buttons, and Detail only
// through the codex and domain lists' open rows.
static void reach_go_and_open_only() {
    if (!loads(shape(), "reach_go_and_open_only: v2min loads")) return;
    const int detail = T.screenFor(C_DETAIL), scan = indexOf("scan");
    bool goOnly = true, openOnly = true; int toDetail = 0, fromScan = 0;
    for (int s = 0; s < T.nScreens; ++s) {
        const Screen& sc = T.screens[s];
        for (int i = 0; i < sc.n; ++i) {
            const Block& b = T.blocks[sc.first + i];
            for (const Action* a : {&b.tap, &b.hold}) {
                const int to = target(T, s, *a);
                if (to < 0) continue;
                if (to == detail) { ++toDetail; openOnly &= a->kind == ACT_OPEN_ROW && b.type == B_LIST && (T.wraps(s) == C_CODEX || T.wraps(s) == C_DOMAIN); }
                else { goOnly &= a->kind == ACT_GO; fromScan += s == scan; }
            }
        }
    }
    expect(unreachable(T) == -1 && fromScan == 9, "reach_go_and_open_only: every screen reached, scan's nine go: buttons");
    expect(goOnly && openOnly && toDetail == 2, "reach_go_and_open_only: the other edges are go:, Detail's are the two list opens");
}
static void unreachable_names_omens() {
    std::string noOmens;   // scan's go: buttons without the one to omens (the same rects as v2min::scanGo)
    static const char* const to[9] = {"domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "files"};
    for (int k = 0; k < 9; ++k)
        if (strcmp(to[k], "omens")) noOmens += (noOmens.empty() ? "" : ",") + button(8 + 52 * k, 52, 44, 44, std::string("go:") + to[k]);
    refuses(shape({{"scan", noOmens}}), "screen \"omens\" cannot be reached from \"scan\"", "unreachable_names_omens: scan without go:omens");
}
// Review focus 3: a theme that loses Detail's only edges (no list open anywhere) is refused naming detail.
static void unreachable_names_detail() {
    const std::string codexNoOpen = "{\"type\":\"list\",\"rect\":[8,104,380,176],\"source\":\"codex.filtered\",\"row_h\":44,"
                                    "\"rows\":[{\"kind\":\"text\",\"rect\":[10,6,300,30],\"field\":\"name\"}]}";
    const std::string domainNoOpen = "{\"type\":\"list\",\"rect\":[8,104,312,132],\"source\":\"domain.rows\",\"row_h\":44,"
                                     "\"rows\":[{\"kind\":\"text\",\"rect\":[10,6,200,30],\"field\":\"label\"}]}";
    refuses(shape({{"codex", codexNoOpen}, {"domain", domainNoOpen}}), "screen \"detail\" cannot be reached from \"scan\"",
            "unreachable_names_detail: codex and domain lists without on_tap");
}

// Stage b1 Task 4: reachable() is unreachable()'s walk; the first screen it leaves unseen is the one unreachable() names.
static void reachable_matches_unreachable() {
    const Files cases[] = {shape(), engineReach(""), engineReach("go:codex"), openReach(false), engineMenu(0), engineMenu(5),
                           withAbout(button(0, 0, 100, 44, "back")), aboutReachable(button(0, 0, 100, 44, "back"))};
    bool all = true;
    int lost = 0;
    for (const Files& c : cases) {
        Files f = c;
        char why[96];
        run(f, why);
        bool seen[v2lim::MAX_SCREENS];
        reachable(T, seen);
        int first = -1;
        for (int i = 0; i < T.nScreens && first < 0; ++i) if (!seen[i]) first = i;
        all = all && first == unreachable(T) && seen[T.start];
        lost += first >= 0;
    }
    expect(all && lost >= 4, "reachable_matches_unreachable: the first unseen screen is unreachable()'s, on eight fixtures (" + std::to_string(lost) + " lose one)");
}

int main() {
    parse_actions(); reachable_min_shape(); unreachable_reported(); tap_size();
    taps_limit_plain(); one_hold(); button_needs_tap();
    reach_engine(); reach_open(); reach_engine_menu();
    reach_go_and_open_only(); unreachable_names_omens(); unreachable_names_detail();
    reachable_matches_unreachable();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
