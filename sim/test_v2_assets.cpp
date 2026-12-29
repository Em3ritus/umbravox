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
    if (strncmp(path, "art/", 4) == 0 || strncmp(path, "fonts/", 6) == 0 || strncmp(path, "video/", 6) == 0) ++k.reads;
    if (it->second.size() > cap) return -2;
    memcpy(buf, it->second.data(), it->second.size());
    return (long)it->second.size();
}
static long sizeMem(void* ctx, const char* path) {
    Fake& k = *static_cast<Fake*>(ctx);
    if (k.forceSize >= 0 && (strncmp(path, "art/", 4) == 0 || strncmp(path, "video/", 6) == 0)) return k.forceSize;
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

// alerts layer 2: an alert block's video, read from video/<name> at its rect halved; videos share one byte cap and are not
// held to the animated budget.
static std::string vidBytes(int w, int h, int frames) {
    const size_t fb = ((size_t)w * h + 1) / 2;
    std::string v(12 + 32 + (size_t)frames * fb, '\0');
    v[0] = 'U'; v[1] = 'V'; v[2] = 'R'; v[3] = 'V'; v[4] = 2; v[5] = (char)w; v[6] = (char)h; v[7] = 12;
    v[8] = (char)(frames & 255); v[9] = (char)(frames >> 8);
    return v;
}
static Fake videoTheme(const std::string& alerts, const std::string& videos = "[\"omen.vid\"]") {
    Fake k = theme("{\"type\":\"text\",\"rect\":[0,0,100,20],\"text\":\"A\"}", ",\"videos\":" + videos);
    k.f["screens/scan.json"] = v2min::engineFile("scan", v2min::scanGo() + "," + alerts);
    return k;
}
static std::string vidAlert(const char* name, const char* when = "scan.alert", const char* rect = "[96,44,288,228]") {
    return std::string("{\"type\":\"alert\",\"rect\":") + rect + ",\"when\":\"" + when + "\",\"video\":\"" + name + "\"}";
}
static void video_loads() {
    Fake k = videoTheme(vidAlert("omen.vid"));
    k.f["video/omen.vid"] = vidBytes(144, 114, 3);
    char why[96] = "";
    const bool ok = loadTheme(k) && loadAssets(k, why);
    const scanr::RadarVideo* v = L.view.video[0];
    expect(ok && v == &L.video[0] && v->w == 144 && v->h == 114 && v->frames == 3 && v->fps == 12 && v->pal && v->px && live == 1 &&
           L.view.video[1] == nullptr, std::string("video_loads: 144x114 for a 288x228 block, one allocation (") + why + ")");
    if (ok) v2assets::release(L, &countFree);
    expect(live == 0 && L.view.video[0] == nullptr, "video_loads: release frees it");
    // A listed video no alert block names is measured and charged against the total, but never read or parsed.
    Fake spare = videoTheme(vidAlert("omen.vid"), "[\"omen.vid\",\"spare.vid\"]");
    spare.f["video/omen.vid"] = vidBytes(144, 114, 1);
    spare.f["video/spare.vid"] = "not a video at all";
    spare.reads = 0;
    const bool ok2 = loadTheme(spare) && loadAssets(spare, why);
    expect(ok2 && L.view.video[0] && L.view.video[1] == nullptr && live == 1 && spare.reads == 1,
           std::string("video_loads: a listed video no block names loads unread and unparsed (") + why + ")");
    if (ok2) v2assets::release(L, &countFree);
    Fake gone = videoTheme(vidAlert("omen.vid"), "[\"omen.vid\",\"spare.vid\"]");
    gone.f["video/omen.vid"] = vidBytes(144, 114, 1);
    refuses(gone, "video/spare.vid missing", "video_loads: a listed video no block names must still be there");
    Fake heavy = videoTheme(vidAlert("omen.vid"), "[\"spare.vid\",\"omen.vid\"]");
    heavy.f["video/omen.vid"] = vidBytes(144, 114, 1);
    heavy.f["video/spare.vid"] = std::string(393216 - 100, 'x');   // within the cap alone; omen.vid then passes it
    refuses(heavy, "video: over 393216 bytes in all", "video_loads: a listed video no block names is charged against the total");
}
static void video_wrong_size() {
    Fake k = videoTheme(vidAlert("omen.vid"));
    k.f["video/omen.vid"] = vidBytes(102, 102, 1);
    refuses(k, "video/omen.vid: video is 102x102, the block needs 144x114", "video_wrong_size: 102x102 for a 288x228 block");
    // Two blocks naming one video must want the same size (the first block's is what it is parsed at).
    Fake two = videoTheme(vidAlert("omen.vid", "scan.alert.low") + "," + vidAlert("omen.vid", "scan.alert.med") + "," +
                          vidAlert("omen.vid", "scan.alert.high", "[0,0,480,320]"));
    two.f["video/omen.vid"] = vidBytes(144, 114, 1);
    refuses(two, "video/omen.vid: video is 144x114, the block needs 240x160", "video_wrong_size: a second block wanting another size");
}
static void video_missing() {
    refuses(videoTheme(vidAlert("omen.vid")), "video/omen.vid missing", "video_missing");
}
static void video_over_total() {
    // Three ~330 KB videos, one block each (LOW, MED, HIGH: each shown alone).
    Fake k = videoTheme(vidAlert("a.vid", "scan.alert.low") + "," + vidAlert("b.vid", "scan.alert.med") + "," + vidAlert("c.vid", "scan.alert.high"),
                        "[\"a.vid\",\"b.vid\",\"c.vid\"]");
    k.f["video/a.vid"] = k.f["video/b.vid"] = k.f["video/c.vid"] = vidBytes(144, 114, 40);
    k.reads = 0;
    refuses(k, "video: over 393216 bytes in all", "video_over_total: three ~330 KB videos");
    // Measured before it is read: one file over the whole cap is never read.
    Fake big = videoTheme(vidAlert("omen.vid"));
    big.f["video/omen.vid"] = vidBytes(144, 114, 1);
    big.forceSize = 393217;
    refuses(big, "video: over 393216 bytes in all", "video_over_total: one file over the cap (by its size)");
    Fake b2 = big; loadTheme(b2); char why[96]; b2.reads = 0; loadAssets(b2, why); v2assets::release(L, &countFree);
    expect(b2.reads == 0, "video_over_total: read never called");
}
static void video_not_anim_capped() {
    Fake k = videoTheme(vidAlert("omen.vid", "scan.alert", "[0,0,480,320]"));
    k.f["video/omen.vid"] = vidBytes(240, 160, 4);
    char why[96] = "";
    const bool ok = loadTheme(k) && loadAssets(k, why);
    expect(ok && L.view.video[0] && L.view.video[0]->w == 240, std::string("video_not_anim_capped: a 480x320 HIGH video block loads (") + why + ")");
    if (ok) v2assets::release(L, &countFree);
}
static void video_every_prefix_refused() {
    const std::string full = vidBytes(144, 114, 2);
    bool all = true;
    for (size_t n = 0; n < full.size(); n += n < 64 ? 1 : 257) {
        Fake k = videoTheme(vidAlert("omen.vid", "scan.alert", "[96,44,288,228]"));
        k.f["video/omen.vid"] = full.substr(0, n);
        if (!loadTheme(k)) all = false;
        char why[96] = "";
        if (loadAssets(k, why)) { v2assets::release(L, &countFree); all = false; }
        if (live) all = false;
    }
    expect(all, "video_every_prefix_refused: nothing accepted, nothing leaked");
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

// alerts layer 2, Task 8: a placed line with a theme font is measured with that font's widths and height once it is loaded
// (the loader can only measure the 5x7).
static Fake wordsFontTheme(const std::string& nameRect, const std::string& whyRect) {
    Fake k = theme("{\"type\":\"text\",\"rect\":[0,0,100,20],\"text\":\"A\"}", ",\"videos\":[\"omen.vid\"],\"fonts\":[\"grim.fnt\"]");
    k.f["screens/scan.json"] = v2min::engineFile("scan", v2min::scanGo() +
        ",{\"type\":\"alert\",\"rect\":[0,0,480,320],\"when\":\"scan.alert\",\"video\":\"omen.vid\",\"words\":{"
        "\"name\":{\"rect\":" + nameRect + ",\"font\":\"grim.fnt\"},\"why\":{\"rect\":" + whyRect + ",\"font\":\"grim.fnt\"},"
        "\"conf\":{\"rect\":[40,262,400,20]},\"eye\":{\"rect\":[224,150,32,32]},\"device\":{\"rect\":[40,286,400,14]}}}");
    k.f["video/omen.vid"] = vidBytes(240, 160, 1);
    k.f["fonts/grim.fnt"] = bytes(fontfix::make());   // h 8: a row taller than the 5x7's 7
    return k;
}
static void words_too_small_font() {
    const std::vector<uint8_t> fb = fontfix::make();
    fontpack::Font f;
    const char* r = nullptr;
    if (!fontpack::parse(fb.data(), fb.size(), f, &r)) { expect(false, "words_too_small_font: the fixture font parses"); return; }
    int nw = 0, nh = 0, n5w = 0, n5h = 0, ww = 0, wh = 0;
    scanr::alertLineMin(v2theme::AW_NAME, &f, nw, nh);
    scanr::alertLineMin(v2theme::AW_NAME, nullptr, n5w, n5h);
    scanr::alertLineMin(v2theme::AW_WHY, &f, ww, wh);
    expect(nh == 8 * 2 + 2 && n5h == 7 * 2 + 2 && wh == 8 + 2, "words_too_small_font: the font's height sets the line's (name 18, its 5x7 16; why 10)");
    auto rc = [](int x, int y, int w, int h) { return "[" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(w) + "," + std::to_string(h) + "]"; };
    {
        Fake k = wordsFontTheme(rc(40, 200, 400, nh), rc(40, 240, 400, wh));
        char why[96] = "";
        const bool ok = loadTheme(k) && loadAssets(k, why);
        expect(ok, std::string("words_too_small_font: each font line at its minimum loads (") + why + ")");
        if (ok) v2assets::release(L, &countFree);
    }
    const std::string wantName = "screen \"scan\": block 9: alert: words name too small for grim.fnt (min " + std::to_string(nw) + "x" + std::to_string(nh) + ")";
    refuses(wordsFontTheme(rc(40, 200, 400, n5h), rc(40, 240, 400, wh)), wantName.c_str(), "words_too_small_font: name fits the 5x7 (16 tall) but not grim.fnt");
    const std::string wantWhy = "screen \"scan\": block 9: alert: words why too small for grim.fnt (min " + std::to_string(ww) + "x" + std::to_string(wh) + ")";
    refuses(wordsFontTheme(rc(40, 200, 400, nh), rc(40, 240, 400, wh - 1)), wantWhy.c_str(), "words_too_small_font: why 1 px short of grim.fnt");
    refuses(wordsFontTheme(rc(40, 200, 400, nh), rc(40, 240, ww - 1, wh)), wantWhy.c_str(), "words_too_small_font: why 1 px narrow of grim.fnt");
}

// GRIMOIRE: the seance's words sit inside its ring: a font of 16 px loads, a taller one is refused.
static void seance_font_height() {
    auto with = [](int h) {
        Fake k = theme("{\"type\":\"text\",\"rect\":[0,0,100,20],\"text\":\"A\"}", ",\"fonts\":[\"grim.fnt\"]");
        k.f["screens/scan.json"] = v2min::engineFile("scan", v2min::scanGo() + ",{\"type\":\"alert\",\"rect\":[0,0,480,320],\"when\":\"scan.alert\",\"rite\":\"seance\",\"font\":\"grim.fnt\"}");
        k.f["fonts/grim.fnt"] = bytes(fontfix::make(h));
        return k; };
    Fake k = with(16); char why[96] = ""; const bool ok = loadTheme(k) && loadAssets(k, why);
    expect(ok, std::string("seance_font_height: 16 px loads (") + why + ")");
    if (ok) v2assets::release(L, &countFree);
    refuses(with(17), "screen \"scan\": block 9: alert: grim.fnt is too tall for the seance (max 16)", "seance_font_height: 17 px is refused");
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
    video_loads(); video_wrong_size(); video_missing(); video_over_total(); video_not_anim_capped(); video_every_prefix_refused();
    words_too_small_font();
    seance_font_height();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
