// Host test for ui/v2/nav.h + the loader's navigation checks: the fixed action list, what each
// action opens, the edges today's screen bodies provide (checked against the v1 hit functions),
// reachability, and the tap rules (44 px, one hold, the hit-list budget). Built with ASan/UBSan.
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
static std::string body(const char* c) { return std::string("{\"type\":\"classic\",\"rect\":[0,44,480,230],\"screen\":\"") + c + "\"}"; }
static const std::string kMenuBtn = "{\"type\":\"button\",\"rect\":[0,0,44,44],\"icon\":\"menu\",\"on_tap\":\"menu\"}";
// Domain is opened only by its footer tab today (no body links to it), so the shape has that tab too.
static const std::string kDomainTab = "{\"type\":\"button\",\"rect\":[96,276,96,44],\"label\":\"DOMAIN\",\"on_tap\":\"go:domain\"}";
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
// The classic shape (11 classic bodies, each with a header MENU button and the DOMAIN tab): only for the tests whose subject
// is the classic block itself (deleted with it in Task 3).
static Files classicShape() {
    Files f;
    f["theme.json"] = manifest(allIds());
    for (const char* id : kIds) f[std::string("screens/") + id + ".json"] = "{\"blocks\":[" + body(id) + "," + kMenuBtn + "," + kDomainTab + "]}";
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

// The screen a v1 body hit opens, or -1 (not a screen change).
static int hitTarget(const uieng::Hit& h) {
    using A = uieng::Action;
    switch (h.action) {
    case A::Nav: return h.payload == (int)uieng::ScreenId::Files ? C_FILES : h.payload;
    case A::CodexFilter: case A::OpenLocatedCodex: return C_CODEX;
    case A::OpenMesh: return C_MESH;
    case A::OpenDeviceDetail: case A::OpenThreatDetail: return C_DETAIL;
    default: return -1;
    }
}

static void classic_edges_match_v1_hits() {
    const char* keys[] = {"k0", "k1", "k2", "k3", "k4", "k5", "k6", "k7"};
    uieng::HitCtx ctx;
    ctx.matchKey = "m"; ctx.hasFix = true; ctx.rowKeys = keys; ctx.nRowKeys = 8;
    const int W = 480, H = 320;
    std::vector<uieng::HitList> lists[C_N];
    lists[C_SCAN] = {uieng::scanHits(W, H, ctx)};
    lists[C_DOMAIN] = {uieng::domainHits(W, H, ctx)};
    lists[C_CODEX] = {uieng::codexHits(W, H, ctx)};
    lists[C_MENU] = {uieng::menuHits(W, H)};
    lists[C_MESH] = {uieng::meshHits(W, H, 0, 12), uieng::meshHits(W, H, 1, 12)};
    lists[C_OMENS] = {uieng::omensHits(W, H, keys, 8, false), uieng::omensHits(W, H, keys, 8, true)};
    lists[C_ECHOES] = {uieng::echoesHits(W, H)};
    lists[C_ATTUNE] = {uieng::attuneHits(W, H, 0), uieng::attuneHits(W, H, 1), uieng::attuneHits(W, H, 2)};
    lists[C_ASPECT] = {uieng::aspectHits(W, H, false), uieng::aspectHits(W, H, true)};
    lists[C_DETAIL] = {uieng::detailHits(W, H, false), uieng::detailHits(W, H, true)};
    lists[C_FILES] = {uieng::filesHits(W, H, false, true, 6, 12, 0), uieng::filesHits(W, H, true, true, 6, 12, 0)};
    static const char* const chrome[] = {"gps", "mesh", "power", "bridge", "nav-menu", "nav-scan", "nav-domain", "nav-codex", "mark-poi", "stop"};
    bool all = true;
    for (int c = 0; c < C_N; ++c) {
        uint16_t mask = 0;
        for (const uieng::HitList& h : lists[c])
            for (int i = 0; i < h.count; ++i) {
                bool isChrome = false;
                for (const char* s : chrome) isChrome |= !strcmp(h.items[i].slot, s);
                const int t = isChrome ? -1 : hitTarget(h.items[i]);
                if (t >= 0) mask |= (uint16_t)(1u << t);
            }
        printf("    %-7s 0x%03x (table 0x%03x)\n", kindName((ScreenKind)c), mask, kClassicEdges[c]);
        all &= mask == kClassicEdges[c];
    }
    expect(all, "classic_edges_match_v1_hits: kClassicEdges == today's body hits, every screen");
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

static void taps_limit_classic() {
    auto scanWith = [](int taps) {
        Files f = classicShape();
        std::string b = body("scan") + "," + kMenuBtn + "," + kDomainTab;
        for (int i = 2; i < taps; ++i) b += "," + button(44 + (i - 1) * 4, 0, 44, 44, "back");
        f["screens/scan.json"] = "{\"blocks\":[" + b + "]}";
        return f;
    };
    loads(scanWith(22 - kBodyHits[C_SCAN]), "taps_limit_classic: 22 - kBodyHits[scan] taps beside the scan classic load");
    refuses(scanWith(23 - kBodyHits[C_SCAN]), "screen \"scan\": too many taps", "taps_limit_classic: one more refused");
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

static void stage1_full_classics_reachable() {
    Files f;
    f["theme.json"] = manifest(allIds());
    for (const char* id : kIds) f[std::string("screens/") + id + ".json"] = std::string("{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,320],\"screen\":\"") + id + "\"}]}";
    loads(f, "stage1_full_classics_reachable: a full-panel classic keeps today's chrome edges");
}


// ---- stage 3: per-classic tap limits, engine screens ----
static void body_hits_match_v1() {
    const char* keys[] = {"k0", "k1", "k2", "k3", "k4", "k5", "k6", "k7"};
    const int W = 480, H = 320;
    std::vector<uieng::HitList> lists[C_N];
    for (int full = 0; full < 2; ++full) {   // the emptiest and the fullest fixture context
        uieng::HitCtx ctx;
        if (full) { ctx.matchKey = "m"; ctx.hasFix = true; ctx.rowKeys = keys; ctx.nRowKeys = 8; }
        lists[C_SCAN].push_back(uieng::scanHits(W, H, ctx));
        lists[C_DOMAIN].push_back(uieng::domainHits(W, H, ctx));
        lists[C_CODEX].push_back(uieng::codexHits(W, H, ctx));
    }
    lists[C_MENU] = {uieng::menuHits(W, H)};
    lists[C_MESH] = {uieng::meshHits(W, H, 0, 12), uieng::meshHits(W, H, 1, 12)};
    lists[C_OMENS] = {uieng::omensHits(W, H, keys, 8, false), uieng::omensHits(W, H, keys, 8, true)};
    lists[C_ECHOES] = {uieng::echoesHits(W, H)};
    lists[C_ATTUNE] = {uieng::attuneHits(W, H, 0), uieng::attuneHits(W, H, 1), uieng::attuneHits(W, H, 2)};
    lists[C_ASPECT] = {uieng::aspectHits(W, H, false), uieng::aspectHits(W, H, true)};
    lists[C_DETAIL] = {uieng::detailHits(W, H, false), uieng::detailHits(W, H, true)};
    lists[C_FILES] = {uieng::filesHits(W, H, false, true, 6, 12, 0), uieng::filesHits(W, H, true, true, 6, 12, 0)};
    bool all = true;
    for (int c = 0; c < C_N; ++c) {
        int most = 0;
        for (const uieng::HitList& h : lists[c]) {
            int n = 0;
            for (int i = 0; i < h.count; ++i) {
                const uieng::Rect& q = h.items[i].rect;
                n += q.x >= 0 && q.y >= 44 && q.x + q.w <= 480 && q.y + q.h <= 274;
            }
            if (n > most) most = n;
        }
        printf("    %-7s body hits %d (table %d)\n", kindName((ScreenKind)c), most, kBodyHits[c]);
        all &= most == kBodyHits[c];
    }
    expect(all, "body_hits_match_v1: kBodyHits == the most body hits today's screen adds, every screen");
}

static void taps_limit_per_classic() {
    auto menuWith = [](int taps) {
        Files f = classicShape();
        std::string b = body("menu") + "," + kMenuBtn + "," + kDomainTab;
        for (int i = 2; i < taps; ++i) b += "," + button(44 + (i - 1) * 4, 0, 44, 44, "back");
        f["screens/menu.json"] = "{\"blocks\":[" + b + "]}";
        return f;
    };
    loads(menuWith(16), "taps_limit_per_classic: menu with 16 taps loads");
    refuses(menuWith(17), "screen \"menu\": too many taps", "taps_limit_per_classic: menu 17");
    Files f = classicShape();
    std::string b = body("codex") + "," + kMenuBtn + "," + kDomainTab;
    for (int i = 2; i < 22 - kBodyHits[C_CODEX] + 1; ++i) b += "," + button(44 + (i - 1) * 4, 0, 44, 44, "back");
    f["screens/codex.json"] = "{\"blocks\":[" + b + "]}";
    refuses(f, "screen \"codex\": too many taps", "taps_limit_per_classic: codex one over 22 - kBodyHits");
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
        expect(T.classicBlock(indexOf("codex")) < 0 && !codexReachesDetail(), "reach_open: no classic edge, no block edge to detail");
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
// The same with mesh a classic body (v1 node-tune reached attune from it): the classic-subject check, deleted with the block.
static Files classicEngineMenu(int drop) {
    Files f = classicShape();
    std::string blocks = kMenuBtn + "," + kDomainTab + (drop < 0 ? "" : "," + tileButtons(drop));
    f["screens/menu.json"] = "{\"engine\":\"menu\",\"blocks\":[" + blocks + "]}";
    return f;
}
static void reach_engine_menu() {
    if (loads(engineMenu(-1), "reach_engine_menu: an engine menu with its six tiles loads")) {
        const int mn = indexOf("menu");
        expect(T.classicBlock(mn) < 0 && T.wraps(mn) == C_MENU && unreachable(T) == -1, "reach_engine_menu: no classic edge, every screen reachable");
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
    // classic subject: mesh's classic body still reaches attune with its tile gone (the shape also gives every screen a MENU button)
    {   Files f = classicEngineMenu(4);
        if (loads(f, "reach_engine_menu: without the attune tile, mesh's classic body still reaches attune"))
            expect(unreachable(T) == -1, "reach_engine_menu: (mesh's classic edge)"); }
}

int main() {
    parse_actions(); classic_edges_match_v1_hits(); reachable_min_shape(); unreachable_reported(); tap_size();
    taps_limit_classic(); taps_limit_plain(); one_hold(); button_needs_tap(); stage1_full_classics_reachable();
    body_hits_match_v1(); taps_limit_per_classic(); reach_engine(); reach_open(); reach_engine_menu();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
