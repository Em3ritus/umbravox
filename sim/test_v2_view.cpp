// Host test for ui/v2/view.h and sim/v2_samples.h: one screen of the built-in 2.0 theme drawn through the runner from the
// sample set (Designer 2.0 stage (a), task 2).
#include "../ui/v2/view.h"
#include "../ui/v2/meter.h"
#include "../ui/v2/builtin.h"
#include "../ui/themelayout.h"
#include "../ui/v2/assets.h"
#include "artfix.h"
#include "v2_min_fixture.h"
#include "v2_mode_samples.h"
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <cstdio>
#include <string>
#include <vector>
using namespace v2theme;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

constexpr int W = 480, H = 320;
static char scratch[v2lim::MAX_SCREEN_FILE];
static Theme builtin;

static uint32_t fnv(const uint16_t* p) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < W * H; ++i) { h = (h ^ (p[i] & 0xFF)) * 16777619u; h = (h ^ (p[i] >> 8)) * 16777619u; }
    return h;
}

using Files = std::map<std::string, std::string>;
static long readMem(void* ctx, const char* path, char* buf, size_t cap) {
    const Files& f = *static_cast<Files*>(ctx);
    auto it = f.find(path);
    if (it == f.end()) return -1;
    if (it->second.size() > cap) return -2;
    memcpy(buf, it->second.data(), it->second.size());
    return (long)it->second.size();
}
static long sizeMem(void* ctx, const char* path) {
    const Files& f = *static_cast<Files*>(ctx);
    auto it = f.find(path);
    return it == f.end() ? -1 : (long)it->second.size();
}
static void* aalloc(size_t n) { return malloc(n); }
static void afree(void* p) { free(p); }
static Theme T;
static v2assets::Loaded L;

int main() {
    if (!v2builtin::load(builtin, scratch, sizeof scratch)) { printf("builtin did not load\n"); return 1; }
    const v2sample::Set set = v2sample::demo(0);
    std::vector<uint16_t> a((size_t)W * H), b((size_t)W * H);

    bool all = builtin.nScreens == 12, varied = true;
    for (int i = 0; i < builtin.nScreens; ++i) {
        const bool ok = v2view::draw(builtin, builtin, i, set, a.data());
        all &= ok;
        bool same = true;
        for (size_t k = 1; k < a.size(); ++k) if (a[k] != a[0]) { same = false; break; }
        if (!ok || same) { varied = false; printf("  screen %d ok=%d single-colour=%d\n", i, ok, same); }
    }
    expect(all, "view_draws_every_builtin_screen: 12 screens, every draw true");
    expect(varied, "view_draws_every_builtin_screen: no frame is a single colour");
    expect(!v2view::draw(builtin, builtin, builtin.nScreens, set, a.data()) && !v2view::draw(builtin, builtin, -1, set, a.data()), "view_bad_screen: false");

    // A, B, A: a draw leaves nothing behind for the next one.
    bool det = true;
    for (int i = 0; i < builtin.nScreens; ++i) {
        const int other = (i + 1) % builtin.nScreens;
        v2view::draw(builtin, builtin, i, set, a.data());
        v2view::draw(builtin, builtin, other, set, b.data());
        std::vector<uint16_t> c((size_t)W * H);
        v2view::draw(builtin, builtin, i, set, c.data());
        if (a != c) { det = false; printf("  screen %d differs after screen %d\n", i, other); }
    }
    expect(det, "view_is_deterministic: screen A, screen B, screen A: both A draws byte-equal");

    // The sample picker and selection are fed: themes.* and selected.* have data, and the themes screen draws it.
    {
        int themes = -1;
        for (int i = 0; i < builtin.nScreens; ++i)
            for (int k = 0; k < builtin.screens[i].n; ++k) {
                const Block& bl = builtin.blocks[builtin.screens[i].first + k];
                if (bl.type == B_VALUE && bl.source >= v2data::S_PICK && bl.source <= v2data::S_PSTATUS) themes = i;
            }
        expect(themes >= 0, "view_sample_picker: the built-in has a themes screen");
        v2sample::Set bare = set;
        bare.picker.reset("", true);
        bare.context = {};
        std::vector<uint16_t> with((size_t)W * H), without((size_t)W * H);
        v2view::draw(builtin, builtin, themes, set, with.data());
        v2view::draw(builtin, builtin, themes, bare, without.data());
        expect(with != without, "view_sample_picker: the themes screen draws differently with the sample folders");
        char t[64];
        v2theme::Tone tone;
        v2data::read(v2data::S_PICK, v2sample::ctx(set, -1), t, sizeof t, tone);
        expect(std::string(t) == "AURORA", "view_sample_picker: themes.* reads the sample's second entry (" + std::string(t) + ")");
        v2data::read(v2data::S_SEL_NAME, v2sample::ctx(set, C_DETAIL), t, sizeof t, tone);
        expect(t[0] != 0, "view_sample_selection: selected.name has data (" + std::string(t) + ")");
        v2data::read(v2data::S_SEL_NAME, v2sample::ctx(bare, C_DETAIL), t, sizeof t, tone);
        expect(t[0] == 0, "view_sample_selection: without the context it reads empty");
    }

    // The spike's path: v2draw::compose over the Scan screen's panel, whole, in 16-row strips.
    const int scr = builtin.screenFor(C_SCAN);
    std::vector<uint16_t> ref((size_t)W * H), buf((size_t)W * 16);
    {
        const v2data::Ctx d = v2sample::ctx(set, C_SCAN);
        v2data::Ctx d0 = d;
        for (int i = 0; i < builtin.screens[scr].n; ++i) {
            const Block& bl = builtin.blocks[builtin.screens[scr].first + i];
            if (bl.type == B_LIST) d0.listRows = bl.r.h / bl.rowH;
        }
        v2draw::BlockState st[v2lim::MAX_BLOCKS_PER_SCREEN] = {};
        for (int i = 0; i < builtin.screens[scr].n; ++i) v2draw::stateOf(builtin, scr, builtin.screens[scr].first + i, d0, st[i]);
        const v2draw::Assets none = {};
        const v2draw::Ring noRing = {false, 0, 0, 0};
        for (int y = 0; y < H; y += 16) {
            scanr::S s(buf.data(), W, y, 16);
            v2draw::compose(s, builtin, scr, st, d, none, noRing);
            memcpy(ref.data() + (size_t)y * W, buf.data(), buf.size() * 2);
        }
    }
    v2view::draw(builtin, builtin, scr, set, a.data());
    printf("  scan fnv %08x (compose %08x)\n", fnv(a.data()), fnv(ref.data()));
    expect(a == ref, "view_scan_matches_compose: the runner's Scan frame equals compose");
    expect(fnv(ref.data()) == 0x823f096fu, "view_scan_matches_compose: palette 0 hash 823f096f");

    // Art: the viewer draws what the device draws. A 16x12 picture on a plain screen; with the loaded assets the frame shows
    // the art's pixels in the block's rect, without them it does not.
    {
        const std::vector<uint8_t> art = artfix::make(16, 12, 1, false);
        Files f = v2min::files("{\"format\":2,\"board\":\"waveshare35\",\"name\":\"ART\",\"start\":\"scan\",\"screens\":[" + v2min::ids() + ",\"x\"],\"art\":[\"a.art\"]}",
                               {{"menu", "{\"type\":\"button\",\"rect\":[0,276,96,44],\"label\":\"X\",\"on_tap\":\"go:x\"}"},
                                {"x", "{\"type\":\"picture\",\"rect\":[100,100,16,12],\"art\":\"a.art\"}"}});
        f["art/a.art"] = std::string(art.begin(), art.end());
        char why[96] = "";
        const v2theme::Source src{&readMem, &f, &sizeMem};
        const bool ok = v2theme::load(src, T, scratch, sizeof scratch, why, sizeof why) && v2assets::load(src, T, L, &aalloc, &afree, why, sizeof why);
        expect(ok, std::string("view_art: the art theme loads (") + why + ")");
        int x = -1;
        for (int i = 0; i < T.nScreens; ++i) if (!strcmp(T.screens[i].id, "x")) x = i;
        std::vector<uint16_t> with((size_t)W * H), without((size_t)W * H);
        const bool d1 = ok && x >= 0 && v2view::draw(T, builtin, x, set, with.data(), &L.view);
        const bool d2 = ok && x >= 0 && v2view::draw(T, builtin, x, set, without.data(), nullptr);
        expect(d1 && d2 && with != without, "view_art: the frame drawn with assets differs from the one without");
        bool inRect = d1;
        for (int yy = 0; yy < 12 && inRect; ++yy)
            for (int xx = 1; xx < 16; ++xx)   // x == 0 is the art's index 0 (black); the rest follow artfix::indexAt
                if (with[(size_t)(100 + yy) * W + 100 + xx] != artfix::PAL[artfix::indexAt(xx, yy, 0)]) { inRect = false; break; }
        expect(inRect, "view_art: the art's pixels are in the block's rect");
        bool outside = d1;
        for (size_t k = 0; k < with.size() && outside; ++k) {
            const int px = (int)(k % W), py = (int)(k / W);
            if (!(px >= 100 && px < 116 && py >= 100 && py < 112) && with[k] != without[k]) outside = false;
        }
        expect(outside, "view_art: nothing outside the block's rect changes");
        // The meter counts what the device draws: the same call with the assets is deterministic and accepts them.
        const v2meter::Cost c1 = v2meter::run(T, builtin, x, 0, &L.view), c2 = v2meter::run(T, builtin, x, 0, nullptr);
        expect(c1.entry > 0 && c2.entry > 0, "view_art: the meter runs with and without assets");
        if (ok) v2assets::release(L, &afree);
    }

    // The viewer's Built-in button draws what the device draws for its built-in theme, every screen, every palette.
    // Device (device/v2dev.cpp): v2builtin::load from the embedded .inc, Runner::begin(builtin, builtin), no setAssets.
    // Viewer (web/designer/wasm/bridge_v2.cpp): the ui/v2/builtin/ JSON files fetched, v2theme::load then v2assets::load
    // (always), and the draw gets &assets.view (non-null, empty). Run from sim/.
    {
        Files f;
        auto slurp = [&](const std::string& rel) {
            std::string s;
            if (FILE* fp = fopen(("../ui/v2/builtin/" + rel).c_str(), "rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, fp)) > 0) s.append(b, n); fclose(fp); }
            f[rel] = s;
        };
        slurp("theme.json");
        slurp("sets/bars.json");
        for (int i = 0; i < builtin.nScreens; ++i) slurp(std::string("screens/") + builtin.screens[i].id + ".json");
        char why[96] = "";
        const v2theme::Source src{&readMem, &f, &sizeMem};
        const bool ok = v2theme::load(src, T, scratch, sizeof scratch, why, sizeof why) && v2assets::load(src, T, L, &aalloc, &afree, why, sizeof why);
        expect(ok && T.nScreens == builtin.nScreens, std::string("view_builtin_as_device: the built-in JSON loads as the viewer loads it (") + why + ")");
        std::vector<uint16_t> dev((size_t)W * H), view((size_t)W * H);
        int bad = 0, drawn = 0;
        std::string first;
        for (int p = 0; ok && p < pal::TH_COUNT; ++p) {
            pal::setTheme((uint8_t)p);
            const std::unique_ptr<v2sample::Set> s(new v2sample::Set(v2sample::demo((uint8_t)p)));
            for (int i = 0; i < T.nScreens; ++i) {
                int d = -1;
                for (int k = 0; k < builtin.nScreens; ++k) if (!strcmp(builtin.screens[k].id, T.screens[i].id)) d = k;
                const bool a = d >= 0 && v2view::draw(builtin, builtin, d, *s, dev.data(), nullptr);
                const bool b = v2view::draw(T, builtin, i, *s, view.data(), &L.view);
                ++drawn;
                if (!a || !b || dev != view) { if (!bad++) first = std::string(T.screens[i].id) + " palette " + std::to_string(p); }
            }
        }
        pal::setTheme(0);
        expect(ok && bad == 0, "view_builtin_as_device: " + std::to_string(drawn) + " frames equal the device path" + (bad ? " (first differs: " + first + ")" : ""));
        if (ok) v2assets::release(L, &afree);
    }

    // Draft mode: a refused theme still draws. The built-in's ids, scan without its engine key, the menu file gone, and a
    // picture whose art is over the cap. loadDraft is true, every listed screen draws with no assets, ASan stays quiet.
    {
        Files f = v2min::files("{\"format\":2,\"board\":\"waveshare35\",\"name\":\"DRAFT\",\"start\":\"scan\",\"screens\":[" + v2min::ids() + ",\"x\"],\"art\":[\"big.art\"]}",
                               {{"x", "{\"type\":\"picture\",\"rect\":[100,100,16,12],\"art\":\"big.art\"}"}});
        f["screens/scan.json"] = "{\"blocks\":[" + v2min::scanGo() + "]}";   // no "engine": scan is now a plain screen
        f.erase("screens/menu.json");
        f["art/big.art"] = std::string(196609, 'x');
        static v2theme::Draft dr;
        memset(&dr, 0, sizeof dr);
        const v2theme::Source src{&readMem, &f, &sizeMem};
        const bool ok = v2theme::loadDraft(src, T, scratch, sizeof scratch, dr);
        expect(ok, "draft_renders_every_screen: loadDraft is true for a drawable refused theme");
        expect(dr.n >= 2, "draft_renders_every_screen: it lists the problems (" + std::to_string(dr.n) + ")");
        int drawn = 0;
        const std::unique_ptr<v2sample::Set> s(new v2sample::Set(v2sample::demo(0)));
        for (int i = 0; ok && i < T.nScreens; ++i) if (v2view::draw(T, builtin, i, *s, a.data(), nullptr)) ++drawn;
        expect(ok && T.nScreens > 0 && drawn == T.nScreens, "draft_renders_every_screen: all " + std::to_string(T.nScreens) + " screens draw (" + std::to_string(drawn) + ")");
    }

    // A sample scene for every mode: withMode turns it on from the plain demo; M_NONE and out-of-range refuse and leave s alone.
    {
        using namespace v2data;
        int bad = 0, n = 0;
        std::string first;
        for (int m = M_NONE + 1; m < M_N; ++m) {
            std::unique_ptr<v2sample::Set> s(new v2sample::Set(v2sample::demo(0)));
            const bool a = v2sample::withMode(*s, (Mode)m);
            const bool b = a && modeOn((Mode)m, v2sample::ctx(*s, engineOf((Mode)m)));
            ++n;
            if (!b && !bad++) first = modeName((Mode)m);
        }
        expect(bad == 0, "every_mode_has_a_sample: " + std::to_string(n) + " modes" + (bad ? " (first off: " + first + ")" : ""));
        std::unique_ptr<v2sample::Set> s(new v2sample::Set(v2sample::demo(0)));
        expect(!v2sample::withMode(*s, M_NONE) && !v2sample::withMode(*s, M_N) && !v2sample::withMode(*s, (Mode)200),
               "every_mode_has_a_sample: M_NONE and out of range are refused");
        const Mode differs[] = {M_OMENS_DETAIL, M_FILES_CONFIRM, M_MESH_PAIRING, M_ATTUNE_EDITOR, M_DETAIL_PAGE2};
        int ok = 0;
        for (Mode m : differs) {
            std::unique_ptr<v2sample::Set> p(new v2sample::Set(v2sample::demo(0)));
            const bool off = !modeOn(m, v2sample::ctx(*p, engineOf(m)));
            const bool set = v2sample::withMode(*p, m) && modeOn(m, v2sample::ctx(*p, engineOf(m)));
            if (off && set) ++ok;
        }
        expect(ok == 5, "mode_sample_differs: 5 modes off in demo(0), on after withMode (" + std::to_string(ok) + ")");
    }

    // Check 7 (alerts-v2): a Scan screen with no alert block previews a fired alert as the board draws it, today's whole
    // Scan with v1's takeover (the v1-chrome fallback, spec loader rule 3), not the plain screen.
    {
        static Theme noAlert;
        static char naScratch[v2lim::MAX_SCREEN_FILE];
        v2min::Files f = v2min::files("{\"format\":2,\"board\":\"waveshare35\",\"name\":\"NOALERT\",\"author\":\"Em3ritus\",\"start\":\"scan\",\"screens\":[" + v2min::ids() + "]}");
        char why[96] = {0};
        const bool loaded = v2theme::load(v2theme::Source{&v2min::readMem, &f, nullptr}, noAlert, naScratch, sizeof naScratch, why, sizeof why);
        expect(loaded, std::string("view_alert_fallback: the minimal theme loads ") + why);
        if (loaded) {
            const int sc = noAlert.screenFor(C_SCAN);
            for (v2data::Mode m : {v2data::M_SCAN_ALERT_HIGH, v2data::M_SCAN_ALERT_LOW}) {
                const std::string L = m == v2data::M_SCAN_ALERT_HIGH ? " (HIGH)" : " (LOW)";
                std::unique_ptr<v2sample::Set> p(new v2sample::Set(v2sample::demo(0)));
                v2view::draw(noAlert, builtin, sc, *p, a.data());
                v2sample::withMode(*p, m);
                v2view::draw(noAlert, builtin, sc, *p, b.data());
                std::vector<uint16_t> v1((size_t)W * H), strip((size_t)W * 16);
                for (int y = 0; y < H; y += 16) {
                    scanr::S s(strip.data(), W, y, 16);
                    scanr::composeStrip(s, W, H, p->scan);
                    memcpy(v1.data() + (size_t)y * W, strip.data(), strip.size() * 2);
                }
                expect(a != b, "view_alert_fallback: the alert changes the preview" + L);
                expect(b == v1, "view_alert_fallback: the preview is v1's alert frame of the same scene" + L);
            }
        }
    }

    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
