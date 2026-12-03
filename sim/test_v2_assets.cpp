// Host test for ui/v2/assets.* -- a theme's pictures and fonts, read once into PSRAM at boot:
// measured before reading, size-capped, parsed in place, picture sizes and the animated area
// checked, everything freed on any failure. Built with ASan/UBSan (untrusted SD input).
#include "../ui/v2/assets.h"
#include "artfix.h"
#include "fontfix.h"
#include "v2_min_fixture.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using namespace v2theme;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

using Files = std::map<std::string, std::string>;
struct Fake { Files f; int reads = 0; long forceSize = -1; };
static long readMem(void* ctx, const char* path, char* buf, size_t cap) {
    Fake& k = *static_cast<Fake*>(ctx);
    auto it = k.f.find(path);
    if (it == k.f.end()) return -1;
    if (strncmp(path, "art/", 4) == 0 || strncmp(path, "fonts/", 6) == 0) ++k.reads;
    if (it->second.size() > cap) return -2;
    memcpy(buf, it->second.data(), it->second.size());
    return (long)it->second.size();
}
static long sizeMem(void* ctx, const char* path) {
    Fake& k = *static_cast<Fake*>(ctx);
    if (k.forceSize >= 0 && (strncmp(path, "art/", 4) == 0)) return k.forceSize;
    auto it = k.f.find(path);
    return it == k.f.end() ? -1 : (long)it->second.size();
}

static int live = 0, allocs = 0, failAt = 0;
static void* countAlloc(size_t n) { ++allocs; if (failAt && allocs == failAt) return nullptr; ++live; return malloc(n); }
static void countFree(void* p) { if (p) { --live; free(p); } }

static std::string bytes(const std::vector<uint8_t>& v) { return std::string(v.begin(), v.end()); }

// A theme: the v2min set (11 engine screens), menu holding a go:x button, block-only "x" with the given blocks.
static Fake theme(const std::string& xBlocks, const std::string& assets) {
    Fake k;
    k.f = v2min::files("{\"format\":2,\"board\":\"waveshare35\",\"name\":\"ART\",\"start\":\"scan\",\"screens\":[" + v2min::ids() + ",\"x\"]" + assets + "}",
                       {{"menu", "{\"type\":\"button\",\"rect\":[0,276,96,44],\"label\":\"X\",\"on_tap\":\"go:x\"}"}, {"x", xBlocks}});
    return k;
}
static std::string picture(int x, int y, int w, int h, const char* art) {
    return "{\"type\":\"picture\",\"rect\":[" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(w) + "," + std::to_string(h) + "],\"art\":\"" + art + "\"}";
}

static Theme T;
static v2assets::Loaded L;
static std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);

static bool loadTheme(Fake& k) {
    char why[96];
    const bool ok = load(Source{&readMem, &k, &sizeMem}, T, scratch.data(), scratch.size(), why, sizeof why);
    if (!ok) printf("    theme: %s\n", why);
    return ok;
}
static bool loadAssets(Fake& k, char* why) {
    allocs = 0;
    return v2assets::load(Source{&readMem, &k, &sizeMem}, T, L, &countAlloc, &countFree, why, 96);
}
static void refuses(Fake k, const char* want, const std::string& name) {
    if (!loadTheme(k)) { expect(false, name + ": theme loads"); return; }
    char why[96] = "";
    const bool ok = loadAssets(k, why);
    if (ok) v2assets::release(L, &countFree);
    expect(!ok && !strcmp(why, want) && live == 0, name + ": \"" + want + "\"" + (ok ? " (loaded!)" : strcmp(why, want) ? std::string(" got \"") + why + "\"" : "") +
           (live ? " (leak " + std::to_string(live) + ")" : ""));
}

static void picture_loads() {
    Fake k = theme(picture(10, 10, 16, 12, "a.art"), ",\"art\":[\"a.art\"]");
    k.f["art/a.art"] = bytes(artfix::make(16, 12, 2, true));
    char why[96] = "";
    if (!loadTheme(k)) { expect(false, "picture_loads: theme"); return; }
    const bool ok = loadAssets(k, why);
    expect(ok && L.view.art[0] == &L.art[0] && L.view.art[0]->frames == 2 && L.view.art[0]->w == 16 && live == 1, std::string("picture_loads: 2 frames, one allocation (") + why + ")");
    v2assets::release(L, &countFree);
    expect(live == 0 && L.view.art[0] == nullptr, "picture_loads: release frees it");
}

static void font_loads() {
    Fake k = theme("{\"type\":\"text\",\"rect\":[0,0,100,20],\"text\":\"A\",\"font\":\"f.fnt\"}", ",\"fonts\":[\"f.fnt\"]");
    k.f["fonts/f.fnt"] = bytes(fontfix::make());
    char why[96] = "";
    if (!loadTheme(k)) { expect(false, "font_loads: theme"); return; }
    const bool ok = loadAssets(k, why);
    expect(ok && L.view.font[0] == &L.font[0] && L.font[0].h == 8 && live == 1, std::string("font_loads (") + why + ")");
    v2assets::release(L, &countFree);
    Fake bad = theme("{\"type\":\"text\",\"rect\":[0,0,100,20],\"text\":\"A\",\"font\":\"f.fnt\"}", ",\"fonts\":[\"f.fnt\"]");
    bad.f["fonts/f.fnt"] = "UVFN";
    char got[96] = "";
    loadTheme(bad);
    const bool r = loadAssets(bad, got);
    expect(!r && !strncmp(got, "fonts/f.fnt: ", 13) && live == 0, std::string("font_loads: a bad font is refused with fontpack's reason (") + got + ")");
}

static void art_missing() {
    refuses(theme(picture(10, 10, 16, 12, "a.art"), ",\"art\":[\"a.art\"]"), "art/a.art missing", "art_missing");
}

static void art_size_checked_before_read() {
    Fake k = theme(picture(10, 10, 16, 12, "a.art"), ",\"art\":[\"a.art\"]");
    k.f["art/a.art"] = bytes(artfix::make(16, 12, 1, false));
    k.forceSize = 196609;
    k.reads = 0;
    refuses(k, "art/a.art over 196608 bytes", "art_size_checked_before_read");
    Fake k2 = k;   // refuses() works on a copy: check the read count on our own run
    loadTheme(k2); char why[96]; k2.reads = 0; loadAssets(k2, why); v2assets::release(L, &countFree);
    expect(k2.reads == 0, "art_size_checked_before_read: read never called");
}

static void art_total() {
    Fake k = theme("{\"type\":\"text\",\"rect\":[0,0,100,20],\"text\":\"A\"}", ",\"art\":[\"a.art\",\"b.art\",\"c.art\"]");
    const std::string big = bytes(artfix::make(480, 312, 2, false));   // ~150000 bytes each
    k.f["art/a.art"] = k.f["art/b.art"] = k.f["art/c.art"] = big;
    printf("    one art: %zu bytes\n", big.size());
    refuses(k, "art over 393216 bytes", "art_total: three ~150000-byte arts");
}

static void picture_wrong_size() {
    Fake k = theme(picture(10, 10, 16, 13, "a.art"), ",\"art\":[\"a.art\"]");
    k.f["art/a.art"] = bytes(artfix::make(16, 12, 1, false));
    refuses(k, "screen \"x\": block 0: picture must be 16x12", "picture_wrong_size");
}

static void anim_area() {
    Fake k = theme(picture(0, 0, 160, 100, "a.art") + "," + picture(0, 110, 160, 100, "a.art"), ",\"art\":[\"a.art\"]");
    k.f["art/a.art"] = bytes(artfix::make(160, 100, 2, false));
    refuses(k, "screen \"x\": animated pictures over 25600 px", "anim_area: two animated 160x100");
    Fake one = theme(picture(0, 0, 160, 100, "a.art"), ",\"art\":[\"a.art\"]");
    one.f["art/a.art"] = k.f["art/a.art"];
    loadTheme(one); char why[96] = "";
    const bool ok = loadAssets(one, why);
    v2assets::release(L, &countFree);
    expect(ok, std::string("anim_area: one animated 160x100 loads (") + why + ")");
}

// alerts-v2: an alert block's clip plays unscaled inside its rect (refused larger) and shares the animated budget.
static Fake alertTheme(const std::string& rect, const std::string& extraBlocks = "") {
    Fake k = theme("{\"type\":\"text\",\"rect\":[0,0,100,20],\"text\":\"A\"}", ",\"art\":[\"a.art\"]");
    k.f["screens/scan.json"] = v2min::engineFile("scan", v2min::scanGo() + ",{\"type\":\"alert\",\"rect\":" + rect +
                                                             ",\"clip\":\"a.art\",\"when\":\"scan.alert\"}" + extraBlocks);
    return k;
}
static void alert_clip() {
    int mw = 0, mh = 0;
    alertMinSize(mw, mh, true);   // its when is scan.alert: the HIGH floor (ruling R3)
    const std::string rect = "[0,100," + std::to_string(mw + 10) + "," + std::to_string(mh) + "]";
    Fake k = alertTheme(rect);
    k.f["art/a.art"] = bytes(artfix::make(mw + 11, 10, 1, false));
    refuses(k, "screen \"scan\": block 9: alert: clip does not fit the rect", "alert_clip_too_big: 1 px wider than the rect");
    Fake tall = alertTheme(rect);
    tall.f["art/a.art"] = bytes(artfix::make(10, mh + 1, 1, false));
    refuses(tall, "screen \"scan\": block 9: alert: clip does not fit the rect", "alert_clip_too_big: 1 px taller than the rect");
    Fake fits = alertTheme(rect);
    fits.f["art/a.art"] = bytes(artfix::make(mw + 10, mh, 1, false));   // still: the HIGH floor is over the animated budget
    char why[96] = "";
    const bool themeOk = loadTheme(fits);
    const bool ok = themeOk && loadAssets(fits, why);
    if (ok) v2assets::release(L, &countFree);
    expect(ok, std::string("alert_clip: exactly the rect's size loads, never scaled (") + why + ")");
    // The budget: the alert's animated clip and a picture on the same screen add up.
    Fake both = alertTheme("[0,80,160,230]", ",{\"type\":\"picture\",\"rect\":[300,10,160,100],\"art\":\"a.art\",\"when\":\"!scan.alert\"}");
    both.f["art/a.art"] = bytes(artfix::make(160, 100, 2, false));
    refuses(both, "screen \"scan\": animated pictures over 25600 px", "alert_clip: shares the screen's animated budget");
}

static void alloc_fails() {
    Fake k = theme(picture(10, 10, 16, 12, "a.art") + "," + picture(40, 10, 16, 12, "b.art"), ",\"art\":[\"a.art\",\"b.art\"]");
    k.f["art/a.art"] = k.f["art/b.art"] = bytes(artfix::make(16, 12, 1, false));
    failAt = 2;
    refuses(k, "no memory for art/b.art", "alloc_fails: the second allocation fails, everything freed");
    failAt = 0;
}

static void every_prefix_refused() {
    const std::string full = bytes(artfix::make(16, 12, 2, true));
    bool all = true;
    for (size_t n = 0; n < full.size(); ++n) {
        Fake k = theme(picture(10, 10, 16, 12, "a.art"), ",\"art\":[\"a.art\"]");
        k.f["art/a.art"] = full.substr(0, n);
        loadTheme(k);
        char why[96] = "";
        const bool ok = loadAssets(k, why);
        if (ok) { v2assets::release(L, &countFree); all = false; printf("    prefix %zu accepted\n", n); }
        if (live) { all = false; printf("    prefix %zu leaked\n", n); }
    }
    expect(all, "every_prefix_refused: every prefix of the art bytes refused, nothing leaked");
}

static void builtin_has_no_assets() {
    Fake k = theme("{\"type\":\"text\",\"rect\":[0,0,100,20],\"text\":\"A\"}", "");
    loadTheme(k);
    char why[96] = "";
    allocs = 0;
    const bool ok = v2assets::load(Source{&readMem, &k, nullptr}, T, L, &countAlloc, &countFree, why, sizeof why);
    expect(ok && allocs == 0 && L.view.art[0] == nullptr, "builtin_has_no_assets: no size fn, no assets, nothing allocated");
    v2assets::release(L, &countFree);
}

int main() {
    picture_loads(); font_loads(); art_missing(); art_size_checked_before_read(); art_total(); picture_wrong_size(); anim_area();
    alloc_fails(); every_prefix_refused(); builtin_has_no_assets(); alert_clip();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
