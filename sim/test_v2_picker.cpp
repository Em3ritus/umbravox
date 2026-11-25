// Host test for ui/v2/picker.h and the built-in THEMES screen: choosing a format-2 theme on the device
// (plan decisions 6-8). The picker is pure (no I/O): the device lists /themes and writes /themes/v2.txt.
// Built with ASan/UBSan (folder names come from the SD card).
#include "../ui/v2/picker.h"
#include "../ui/v2/runner.h"
#include "../ui/v2/builtin.h"
#include "scan_fixture.h"
#include <cstdio>
#include <map>
#include <cstring>
#include <string>
#include <vector>
using namespace v2pick;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

static void list_rules() {
    Picker p;
    p.reset("", true);
    expect(!p.add("") && !p.add(std::string(32, 'a').c_str()) && !p.add("a b") && !p.add("../x") && !p.add(nullptr),
           "list_rules: empty, 32 chars, a space, a path refused");
    expect(p.add(std::string(31, 'a').c_str()), "list_rules: 31 chars fit");
    Picker q;
    q.reset("", true);
    bool fit = true;
    for (int i = 0; i < 15; ++i) fit &= q.add(("t" + std::to_string(i)).c_str());
    expect(fit && !q.add("t15") && q.count() == 15, "list_rules: 15 folders fit, the 16th refused");
    Picker r;
    r.reset("", true);
    r.add("b"); r.add("A_x"); r.add("a-y"); r.sort();
    std::string order;
    for (int i = 0; i < 4; ++i) { order += r.shown(); order += ","; r.step(1); }
    expect(order == "BUILT-IN,A-Y,A_X,B,", "list_rules: sorted by upper-cased bytes, shown upper-cased (" + order + ")");
}

static void step_wraps() {
    Picker p;
    p.reset("", true);
    p.add("one"); p.add("two"); p.sort();
    p.step(-1);
    const std::string last = p.shown();
    p.step(1);
    expect(last == "TWO" && !strcmp(p.shown(), "BUILT-IN"), "step_wraps: BUILT-IN -1 -> last; last +1 -> BUILT-IN");
}

static void starts_on_configured() {
    Picker p;
    p.reset("demo", true);
    p.add("alpha"); p.add("demo"); p.add("zed"); p.sort();
    expect(!strcmp(p.shown(), "DEMO") && p.shownIsConfigured() && !strcmp(p.configured(), "demo"), "starts_on_configured: DEMO shown, configured");
    Picker q;
    q.reset("", true);
    q.add("demo"); q.sort();
    expect(!strcmp(q.shown(), "BUILT-IN") && q.shownIsConfigured(), "starts_on_configured: built-in configured -> BUILT-IN shown");
}

static void use_cases() {
    Use u{};
    Picker p;
    p.reset("demo", true); p.add("demo"); p.add("other"); p.sort();
    expect(!p.use(u) && p.status() == ST_IN_USE, "use_cases: the configured one -> nothing, IN USE");
    p.step(1);
    expect(p.use(u) && !u.builtin && !strcmp(u.folder, "other"), "use_cases: another folder -> {false, \"other\"}");
    p.step(1);
    expect(!strcmp(p.shown(), "BUILT-IN") && p.use(u) && u.builtin && !u.folder[0], "use_cases: BUILT-IN while a folder is configured -> {true, \"\"}");
    Picker n;
    n.reset("demo", false);
    expect(!strcmp(n.shown(), "BUILT-IN") && !n.use(u) && n.status() == ST_NO_CARD, "use_cases: no card -> nothing, NO CARD");
    n.add("x"); n.sort(); n.step(1);
    expect(!n.use(u) && n.status() == ST_NO_CARD, "use_cases: no card and a folder shown -> NO CARD");
    Picker b;
    b.reset("", false);
    expect(!b.use(u) && b.status() == ST_IN_USE, "use_cases: no card, BUILT-IN configured -> IN USE");
    p.setStatus(ST_WRITE_FAILED); p.step(1);
    expect(p.status() == ST_NONE, "use_cases: a step clears the status");
}

static v2theme::Theme builtin;
static int idx(const char* id) { for (int i = 0; i < builtin.nScreens; ++i) if (!strcmp(builtin.screens[i].id, id)) return i; return -1; }
static int blockWith(const v2theme::Theme& t, int screen, uint8_t tap) {
    const v2theme::Screen& sc = t.screens[screen];
    for (int i = 0; i < sc.n; ++i) if (t.blocks[sc.first + i].tap.kind == tap) return i;
    return -1;
}
static int valueOf(const v2theme::Theme& t, int screen, uint8_t src) {
    const v2theme::Screen& sc = t.screens[screen];
    for (int i = 0; i < sc.n; ++i) if (t.blocks[sc.first + i].type == v2theme::B_VALUE && t.blocks[sc.first + i].source == src) return i;
    return -1;
}

static void themes_reachable() {
    const int themes = idx("themes"), menu = builtin.screenFor(v2theme::C_MENU);
    expect(themes >= 0 && builtin.screens[themes].engine == v2theme::C_N && v2nav::unreachable(builtin) == -1, "themes_reachable: a plain block themes screen, every screen reachable");
    int go = -1;
    for (int i = 0; i < builtin.screens[menu].n; ++i) {
        const v2theme::Block& b = builtin.blocks[builtin.screens[menu].first + i];
        if (v2nav::target(builtin, menu, b.tap) == themes) go = i;
    }
    const v2theme::Block* g = go >= 0 ? &builtin.blocks[builtin.screens[menu].first + go] : nullptr;
    expect(g && g->r.x == 44 && g->r.y == 0 && g->r.w == 164 && g->r.h == 44 && !strcmp(builtin.str(g->str), "THEMES"),
           "themes_reachable: MENU's THEMES button at [44,0,164,44] opens it");
    v2run::Runner r; r.begin(&builtin, &builtin);
    bool only = true;
    for (int s = 0; s < builtin.nScreens; ++s) { r.go(s); only &= r.wantsPicker() == (s == themes); }
    expect(only, "themes_reachable: wantsPicker() only on the themes screen");
}

static void use_write_fails() {
    v2run::Runner r; r.begin(&builtin, &builtin);
    const int themes = idx("themes");
    r.go(themes);
    Picker& p = r.picker();
    p.reset("", true); p.add("demo"); p.sort();
    scanr::ChromeState c; uieng::Hit o{};
    const v2data::Ctx d{&c, {}, nullptr};
    const int next = blockWith(builtin, themes, v2nav::ACT_THEME_NEXT), use = blockWith(builtin, themes, v2nav::ACT_THEME_USE);
    const bool stepped = next >= 0 && !r.tap(next, d, o) && !strcmp(p.shown(), "DEMO");
    Use u{};
    const bool none = !r.takeUse(u);
    const bool hit = use >= 0 && !r.tap(use, d, o);
    const bool once = r.takeUse(u) && !u.builtin && !strcmp(u.folder, "demo") && !r.takeUse(u);
    expect(stepped && none && hit && once, "use_write_fails: > shows DEMO, USE gives {false, demo} once, no v1 hit");
    p.setStatus(ST_WRITE_FAILED);
    v2esc::Detector esc;
    r.present(d, 100, false, -1, -1, false, esc);
    const int st = valueOf(builtin, themes, v2data::S_PSTATUS), act = valueOf(builtin, themes, v2data::S_ACTIVE), pick = valueOf(builtin, themes, v2data::S_PICK);
    expect(st >= 0 && !strcmp(r.state(st).text, "WRITE FAILED") && r.state(st).tone == v2theme::T_WARN, "use_write_fails: status reads WRITE FAILED, warn");
    expect(act >= 0 && !strcmp(r.state(act).text, "NOW BUILT-IN") && !strcmp(p.configured(), ""), "use_write_fails: the configured choice is unchanged (NOW BUILT-IN)");
    expect(pick >= 0 && !strcmp(r.state(pick).text, "DEMO") && r.state(pick).tone == v2theme::T_NEUTRAL, "use_write_fails: the pick reads DEMO, not on");
    p.step(-1);
    r.present(d, 200, false, -1, -1, false, esc);
    expect(r.state(pick).tone == v2theme::T_ON && !r.state(st).text[0], "use_write_fails: BUILT-IN (configured) reads on; the status clears");
    const int prev = blockWith(builtin, themes, v2nav::ACT_THEME_PREV);
    expect(prev >= 0 && !r.tap(prev, d, o) && !strcmp(p.shown(), "DEMO"), "use_write_fails: < steps back");
}

// Final review I2: what USE writes, through a fake card. v2.txt changes only when the whole new name is on the card.
struct FakeCard {
    std::map<std::string, std::string> files;
    bool in = true, failWrite = false, failRename = false;
    bool present() const { return in; }
    uint32_t size(const char* p) const { auto it = files.find(p); return in && it != files.end() ? (uint32_t)it->second.size() : 0; }
    bool write(const char* p, const char* d, uint32_t n) { if (!in) return false; files[p] = failWrite ? std::string(d, n / 2) : std::string(d, n); return !failWrite; }
    bool remove(const char* p) { return in && files.erase(p) > 0; }
    bool rename(const char* a, const char* b) { if (!in || failRename || files.count(b) || !files.count(a)) return false; files[b] = files[a]; files.erase(a); return true; }
};
static void apply_use() {
    const Use demo{false, "demo"}, builtinUse{true, ""};
    { FakeCard c; c.files["/themes/v2.txt"] = "old"; c.in = false;
      expect(apply(builtinUse, c) == ST_NO_CARD && apply(demo, c) == ST_NO_CARD, "apply_use: card gone -> NO CARD, no restart"); }
    { FakeCard c; c.files["/themes/v2.txt"] = "old"; c.failWrite = true;
      expect(apply(demo, c) == ST_WRITE_FAILED && c.files["/themes/v2.txt"] == "old" && !c.files.count("/themes/v2.tmp"),
             "apply_use: a short write -> WRITE FAILED, v2.txt untouched, no temp left"); }
    { FakeCard c; c.files["/themes/v2.txt"] = "old";
      expect(apply(demo, c) == ST_RESTARTING && c.files["/themes/v2.txt"] == "demo" && !c.files.count("/themes/v2.tmp"), "apply_use: a folder -> v2.txt holds it, restart"); }
    { FakeCard c;
      expect(apply(demo, c) == ST_RESTARTING && c.files["/themes/v2.txt"] == "demo", "apply_use: no v2.txt before -> written"); }
    { FakeCard c; c.files["/themes/v2.txt"] = "old";
      expect(apply(builtinUse, c) == ST_RESTARTING && !c.files.count("/themes/v2.txt"), "apply_use: BUILT-IN -> v2.txt deleted, restart"); }
    { FakeCard c;
      expect(apply(builtinUse, c) == ST_RESTARTING, "apply_use: BUILT-IN with no v2.txt -> restart"); }
}

int main() {
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    if (!v2builtin::load(builtin, scratch.data(), scratch.size())) { printf("  FAIL builtin load\n"); return 1; }
    pal::setTheme(pal::TH_UMBRAVOX);
    list_rules(); step_wraps(); starts_on_configured(); use_cases(); themes_reachable(); use_write_fails(); apply_use();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
