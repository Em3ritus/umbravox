// The Designer 2.0 bridge: uv2_* exports beside bridge.cpp's uv_*, in the same wasm module.
//
// Nothing here loads, draws or measures. JS hands over a theme as files; the bridge serves them through v2theme::Source
// (read + size, the device's contract: -1 missing, -2 over the cap given, other negative = I/O error) and then does exactly
// what device/v2dev.cpp does: v2theme::load, then v2assets::load (always, as the device). Pixels come from v2view::draw (the
// device's runner), the cost from v2meter. Returned strings and the framebuffer are static: valid until the next call.
#include "../../../ui/v2/theme.h"
#include "../../../ui/v2/assets.h"
#include "../../../ui/v2/builtin.h"
#include "../../../ui/v2/limits.h"
#include "../../../ui/v2/view.h"
#include "../../../ui/v2/nav.h"
#include "../../../sim/v2_mode_samples.h"
#include "../../../ui/v2/meter.h"
#include "../../../ui/v2/tryit.h"
#include "../../../ui/palette.h"
#include <emscripten/emscripten.h>
#include <stdlib.h>
#include <string.h>
#include <memory>
#include <string>
#include <vector>

namespace {

struct VFile { std::string path; std::vector<char> bytes; long size; bool unreadable; };

std::vector<VFile> g_files;
v2theme::Theme g_theme, g_builtin;      // big: static, never on the wasm stack
v2theme::Theme g_originTheme;           // the draft pass after an accepted load: only g_draft.origin is kept from it
v2assets::Loaded g_assets;
v2theme::Draft g_draft;                 // big: static. Filled when strict load refused (n = 0 after an accepted load)
bool g_drawable = false;                // screens can be rendered: accepted, or the draft is drawable
char g_pjson[512];
bool g_loaded = false, g_assetsHeld = false, g_builtinOk = false;
char g_why[256];
char g_scratch[v2lim::MAX_SCREEN_FILE];
uint16_t g_fb[v2loop::W * v2loop::H];

// Try it: one driver for the loaded theme. It points into g_theme and g_assets, so every clear/load ends it first.
v2try::Driver g_try;
bool g_trying = false;

// Sample set and meter budgets: per palette, rebuilt when the palette changes. The built-in reference never changes.
std::unique_ptr<v2sample::Set> g_set;
int g_setSeal = 0;                      // g_set was made for a theme with: 0 neither, 1 a seal block, 2 em3 blocks
int g_setPal = -1;
v2meter::Budget g_budget[v2theme::C_N + 1];
bool g_haveBudget[v2theme::C_N + 1];
int g_budgetPal = -1;
int g_edgeN = 0;
v2meter::Cost g_cost{0, 0, 0};
v2meter::AlertCost g_alert{0, 0, 0, 0};
v2meter::Budget g_lastBudget{0, 0, 0};

const VFile* find(const char* p) { for (const VFile& f : g_files) if (f.path == p) return &f; return nullptr; }

long vsize(void*, const char* p) { const VFile* f = find(p); return f && f->size != 0 ? f->size : -1; }   // a 0-byte file is missing, as on the device
long vread(void*, const char* p, char* buf, size_t cap) {
    const VFile* f = find(p);
    if (!f || f->size == 0) return -1;                                  // a 0-byte file is missing, as on the device
    if (f->size > 0 && (size_t)f->size > cap) return -2;               // as the device: measured first, never read over the cap
    if (f->unreadable) return -3;                                       // an I/O error
    if ((long)f->bytes.size() < f->size) return -2;                     // JS sent only the first n bytes of a bigger file
    if (f->bytes.size() > cap) return -2;                               // never copy more than the caller's buffer holds
    memcpy(buf, f->bytes.data(), f->bytes.size());
    return (long)f->bytes.size();
}
void* aalloc(size_t n) { return malloc(n); }
void afree(void* p) { free(p); }

void releaseAssets() {
    if (g_assetsHeld) v2assets::release(g_assets, &afree);
    g_assetsHeld = false;
}
void forget() {                  // the theme, its pictures, the frame and the meter's last result
    g_trying = false;
    releaseAssets();
    g_loaded = false;
    g_drawable = false;
    g_why[0] = 0;
    memset(&g_draft, 0, sizeof g_draft);
    memset(&g_assets, 0, sizeof g_assets);
    memset(&g_theme, 0, sizeof g_theme);
    memset(g_fb, 0, sizeof g_fb);
    g_cost = {0, 0, 0}; g_alert = {0, 0, 0, 0};
    g_lastBudget = {0, 0, 0};
    memset(g_haveBudget, 0, sizeof g_haveBudget);
    g_budgetPal = -1;
}
bool builtin() {
    if (!g_builtinOk) g_builtinOk = v2builtin::load(g_builtin, g_scratch, sizeof g_scratch);
    return g_builtinOk;
}
bool palOk(int p) { return p >= 0 && p < pal::themeCount(); }
bool screenOk(int s) { return g_drawable && s >= 0 && s < g_theme.nScreens; }
const v2sample::Set& sample(int palette) {
    const int seal = v2sample::hasEm3(g_theme) ? 2 : v2sample::hasSeal(g_theme);   // GRIMOIRE: a theme with a seal is shown with nodes in range
    if (!g_set || g_setPal != palette || g_setSeal != seal) { g_set.reset(new v2sample::Set(v2sample::demoFor(g_theme, (uint8_t)palette))); g_setPal = palette; g_setSeal = seal; }
    return *g_set;
}

// Add the assets refusal to the draft's list (the list is capped; past the cap it is "more").
void addProblem(const char* reason) {
    if (g_draft.n >= v2theme::kMaxProblems) { g_draft.more = true; return; }
    v2theme::Problem& p = g_draft.p[g_draft.n++];
    memset(&p, 0, sizeof p);
    p.screen = -1; p.item = -1; p.child = -1;
    snprintf(p.reason, sizeof p.reason, "%s", reason);
}

}  // namespace

extern "C" {

// Forget every file and the loaded theme.
EMSCRIPTEN_KEEPALIVE void uv2_clear() { g_files.clear(); forget(); }

// size: the file's real size; n: how many bytes JS sent (at most 262144), so n < size is a file the loader must refuse by
// size alone. n < 0: a file whose read fails with an I/O error (the corpus's `fail`).
EMSCRIPTEN_KEEPALIVE void uv2_add_file(const char* path, const uint8_t* data, int n, int size) {
    VFile f{path, {}, (long)size, n < 0};
    if (n > 0 && data) f.bytes.assign((const char*)data, (const char*)data + n);
    for (VFile& e : g_files) if (e.path == f.path) { e = std::move(f); return; }
    g_files.push_back(std::move(f));
}

// 1 accepted, 0 refused (uv2_why). The device's order: v2theme::load, then v2assets::load.
EMSCRIPTEN_KEEPALIVE int uv2_load() {
    forget();
    if (!builtin()) {                              // internal: the theme is not read, so this is its one problem
        snprintf(g_why, sizeof g_why, "built-in theme failed to load");
        addProblem(g_why);
        return 0;
    }
    const v2theme::Source src{&vread, nullptr, &vsize};
    bool ok = v2theme::load(src, g_theme, g_scratch, sizeof g_scratch, g_why, sizeof g_why);
    if (ok) {
        g_assetsHeld = true;   // a failed asset load frees everything itself; release() of that state is a no-op
        ok = v2assets::load(src, g_theme, g_assets, &aalloc, &afree, g_why, sizeof g_why);
        if (!ok) g_assetsHeld = false;
    }
    g_loaded = ok;
    g_drawable = ok;
    if (ok) {
        // The editor needs each block's place in its file. The loader records that only in draft mode (draft and strict agree
        // on an accepted theme, the parity invariant), so run it once more and keep just the origins. Nothing here changes the verdict.
        memset(&g_draft, 0, sizeof g_draft);
        v2theme::loadDraft(src, g_originTheme, g_scratch, sizeof g_scratch, g_draft);
        return 1;
    }
    // Refused: list every problem and draw what can be drawn. Nothing here changes the verdict above.
    releaseAssets();
    memset(&g_assets, 0, sizeof g_assets);
    memset(&g_theme, 0, sizeof g_theme);
    memset(&g_draft, 0, sizeof g_draft);
    g_drawable = v2theme::loadDraft(src, g_theme, g_scratch, sizeof g_scratch, g_draft);
    if (g_drawable) {
        char why[256];
        g_assetsHeld = true;
        if (!v2assets::load(src, g_theme, g_assets, &aalloc, &afree, why, sizeof why)) {   // as the device; no pictures or fonts held
            g_assetsHeld = false;
            memset(&g_assets, 0, sizeof g_assets);
            addProblem(why);
        }
    } else {
        memset(&g_theme, 0, sizeof g_theme);
    }
    if (g_draft.n == 0) addProblem(g_why);
    return 0;
}
EMSCRIPTEN_KEEPALIVE const char* uv2_why() { return g_why; }

EMSCRIPTEN_KEEPALIVE int uv2_drawable() { return g_drawable ? 1 : 0; }
EMSCRIPTEN_KEEPALIVE int uv2_problem_count() { return g_loaded ? 0 : g_draft.n; }
EMSCRIPTEN_KEEPALIVE int uv2_problems_more() { return !g_loaded && g_draft.more ? 1 : 0; }
// One line of JSON: {"file":..,"screen":..,"item":..,"child":..,"key":..,"reason":..}; "" for an index out of range.
EMSCRIPTEN_KEEPALIVE const char* uv2_problem(int i) {
    g_pjson[0] = 0;
    if (g_loaded || i < 0 || i >= g_draft.n) return g_pjson;
    const v2theme::Problem& p = g_draft.p[i];
    size_t o = 0;
    auto put = [&](const char* t) { for (; *t && o + 2 < sizeof g_pjson; ++t) g_pjson[o++] = *t; };
    auto str = [&](const char* t) {
        put("\"");
        for (; *t && o + 3 < sizeof g_pjson; ++t) {
            const unsigned char c = (unsigned char)*t;
            if (c == '"' || c == '\\') g_pjson[o++] = '\\';
            g_pjson[o++] = (c < 0x20 || c > 0x7e) ? '?' : (char)c;
        }
        put("\"");
    };
    char num[16];
    put("{\"file\":"); str(p.file);
    snprintf(num, sizeof num, "%d", p.screen); put(",\"screen\":"); put(num);
    snprintf(num, sizeof num, "%d", p.item); put(",\"item\":"); put(num);
    snprintf(num, sizeof num, "%d", p.child); put(",\"child\":"); put(num);
    put(",\"key\":"); str(p.key);
    put(",\"reason\":"); str(p.reason);
    put("}");
    g_pjson[o] = 0;
    return g_pjson;
}

EMSCRIPTEN_KEEPALIVE int uv2_screen_count() { return g_drawable ? g_theme.nScreens : 0; }
EMSCRIPTEN_KEEPALIVE const char* uv2_screen_id(int i) { return screenOk(i) ? g_theme.screens[i].id : ""; }
EMSCRIPTEN_KEEPALIVE int uv2_screen_engine(int i) { return screenOk(i) ? g_theme.wraps(i) : -1; }
// The blocks of a screen, for the canvas editor: n rows of 8 int32: type, x, y, w, h (absolute), group (index inside this
// screen, -1 none), item, child (the block's place in its screen file, -1 none). Static: valid until the next call.
EMSCRIPTEN_KEEPALIVE int uv2_block_count(int s) { return screenOk(s) ? g_theme.screens[s].n : 0; }
EMSCRIPTEN_KEEPALIVE const int32_t* uv2_blocks(int s) {
    static int32_t out[v2lim::MAX_BLOCKS * 8];
    if (!screenOk(s)) return nullptr;
    const v2theme::Screen& sc = g_theme.screens[s];
    for (int k = 0; k < sc.n; ++k) {
        const v2theme::Block& b = g_theme.blocks[sc.first + k];
        const v2theme::Origin& o = g_draft.origin[sc.first + k];
        int32_t* r = out + k * 8;
        r[0] = (int32_t)b.type; r[1] = b.r.x; r[2] = b.r.y; r[3] = b.r.w; r[4] = b.r.h;
        r[5] = b.group < 0 ? -1 : b.group - sc.first; r[6] = o.item; r[7] = o.child;
    }
    return out;
}
// The navigation map: rows of 4 int32 (from, to, block, hold) for every block whose tap (hold 0) or hold (hold 1) opens a screen
// (v2nav::target, the device's own rule). block = index in that screen's list (as uv2_blocks). Self-edges included.
EMSCRIPTEN_KEEPALIVE const int32_t* uv2_edges() {
    static int32_t out[v2lim::MAX_SCREENS * v2lim::MAX_BLOCKS * 2 * 4 + 4];
    int n = 0;
    if (g_drawable) {
        for (int s = 0; s < g_theme.nScreens; ++s) {
            const v2theme::Screen& sc = g_theme.screens[s];
            for (int k = 0; k < sc.n; ++k) {
                const v2theme::Block& b = g_theme.blocks[sc.first + k];
                for (int h = 0; h < 2; ++h) {
                    const int to = v2nav::target(g_theme, s, h ? b.hold : b.tap);
                    if (to < 0) continue;
                    int32_t* r = out + n++ * 4;
                    r[0] = s; r[1] = to; r[2] = k; r[3] = h;
                }
            }
        }
    }
    g_edgeN = n;
    return out;
}
EMSCRIPTEN_KEEPALIVE int uv2_edge_count() { uv2_edges(); return g_edgeN; }
EMSCRIPTEN_KEEPALIVE int uv2_reachable(int s) {
    if (!screenOk(s) || g_theme.start < 0 || g_theme.start >= g_theme.nScreens) return 0;
    bool seen[v2lim::MAX_SCREENS];
    v2nav::reachable(g_theme, seen);
    return seen[s] ? 1 : 0;
}

// The screen modes screen s can be put in (its engine's), as a JSON array of names in enum order; "[]" for a plain screen.
EMSCRIPTEN_KEEPALIVE const char* uv2_screen_modes(int s) {
    static std::string out;
    out = "[";
    const int e = screenOk(s) ? g_theme.wraps(s) : -1;
    bool first = true;
    if (e >= 0)
        for (int m = v2data::M_NONE + 1; m < v2data::M_N; ++m)
            if ((int)v2data::engineOf((v2data::Mode)m) == e) { out += (first ? "\"" : ",\"") + std::string(v2data::modeName((v2data::Mode)m)) + "\""; first = false; }
    out += "]";
    return out.c_str();
}

namespace {
// The sample set at `palette` with `mode` on ("" = as is) for screen s; false: bad arguments, unknown mode or another engine's.
bool forced(int s, int palette, const char* mode, v2sample::Set& out) {
    if (!screenOk(s) || !palOk(palette) || !mode || !builtin()) return false;
    out = sample(palette);
    if (!*mode) return true;
    v2data::Mode m;
    if (!v2data::modeFrom(mode, m) || (int)v2data::engineOf(m) != g_theme.wraps(s)) return false;
    return v2sample::withMode(out, m);
}
}  // namespace

// uv2_render with a screen mode forced on in the sample scene; null for an unknown mode or one of another engine.
EMSCRIPTEN_KEEPALIVE const uint16_t* uv2_render_mode(int screen, int palette, const char* mode) {
    std::unique_ptr<v2sample::Set> set(new v2sample::Set(sample(palette < 0 ? 0 : palette)));
    if (!forced(screen, palette, mode, *set)) return nullptr;
    pal::setTheme((uint8_t)palette);
    if (!v2view::draw(g_theme, g_builtin, screen, *set, g_fb, &g_assets.view)) return nullptr;
    return g_fb;
}

// One byte per block of screen s: 1 when the block (and every group holding it) shows under the forced sample's modes.
EMSCRIPTEN_KEEPALIVE const uint8_t* uv2_shown(int s, int palette, const char* mode) {
    static uint8_t out[v2lim::MAX_BLOCKS];
    std::unique_ptr<v2sample::Set> set(new v2sample::Set(sample(palette < 0 ? 0 : palette)));
    if (!forced(s, palette, mode, *set)) return nullptr;
    pal::setTheme((uint8_t)palette);
    const uint64_t bits = v2draw::modeBits(v2sample::ctx(*set, g_theme.wraps(s)));
    const v2theme::Screen& sc = g_theme.screens[s];
    for (int k = 0; k < sc.n; ++k) out[k] = v2draw::shownUnder(g_theme, sc.first + k, bits) ? 1 : 0;
    return out;
}

// The field names of list block k's source on screen s, as JSON; "[]" when it is not a list or the source has no spec.
EMSCRIPTEN_KEEPALIVE const char* uv2_list_fields(int s, int k) {
    static std::string out;
    out = "[";
    if (screenOk(s) && k >= 0 && k < g_theme.screens[s].n) {
        const v2theme::Block& b = g_theme.blocks[g_theme.screens[s].first + k];
        if (b.type == v2theme::B_LIST) {
            const v2data::Src src = (v2data::Src)b.source;
            if (const v2list::Spec* p = v2list::spec(src))
                for (int f = 0; f < p->nFields; ++f) out += (f ? ",\"" : "\"") + std::string(v2data::fieldName(src, (uint8_t)f)) + "\"";
        }
    }
    out += "]";
    return out.c_str();
}
EMSCRIPTEN_KEEPALIVE int uv2_start() { return g_drawable ? g_theme.start : -1; }
EMSCRIPTEN_KEEPALIVE const char* uv2_name() { return g_drawable ? g_theme.name : ""; }
EMSCRIPTEN_KEEPALIVE const char* uv2_author() { return g_drawable ? g_theme.author : ""; }

EMSCRIPTEN_KEEPALIVE int uv2_palette_count() { return pal::themeCount(); }
EMSCRIPTEN_KEEPALIVE const char* uv2_palette_name(int p) { return palOk(p) ? pal::themeName((uint8_t)p) : ""; }

// Screen `screen` drawn by the device's runner from the sample scene set at `palette`: 480x320 RGB565; null on bad arguments.
EMSCRIPTEN_KEEPALIVE const uint16_t* uv2_render(int screen, int palette) {
    if (!screenOk(screen) || !palOk(palette) || !builtin()) return nullptr;
    pal::setTheme((uint8_t)palette);
    if (!v2view::draw(g_theme, g_builtin, screen, sample(palette), g_fb, &g_assets.view)) return nullptr;
    return g_fb;
}

// 2.0 alerts, layer 2 (the designer's Fire alert, static preview): uv2_render with the sample scene's alert at `level` (0 LOW,
// 1 MED, 2 HIGH) on the runner's timeline at alert age `ms` (v2view::drawAlert): outAt < 0 never dismissed; outAt >= 0 dismissed
// at outAt, so ms > outAt draws the lingering out (then the screen without the alert). Stateless; null on bad arguments.
EMSCRIPTEN_KEEPALIVE const uint16_t* uv2_render_alert(int screen, int palette, int level, uint32_t ms, int32_t outAt) {
    if (!screenOk(screen) || !palOk(palette) || !builtin() || level < 0 || level > 2) return nullptr;
    pal::setTheme((uint8_t)palette);
    if (!v2view::drawAlert(g_theme, g_builtin, screen, sample(palette), level, ms, outAt, g_fb, &g_assets.view)) return nullptr;
    return g_fb;
}

namespace {
int g_timing[2] = {0, 0};
}  // namespace
// The video alert block screen `screen` shows at `level` (0 LOW, 1 MED, 2 HIGH; the last shown, the topmost): 1 and then
// uv2_alert_timing_value(k) (0 its in's length in ms, 1 its out's, as the runner plays them: cut is 0); 0 when no video alert
// block shows at that level (a rite, a clip, or the built-in look: nothing to time); -1 on bad arguments.
EMSCRIPTEN_KEEPALIVE int uv2_alert_timing(int screen, int level) {
    g_timing[0] = g_timing[1] = 0;
    if (!screenOk(screen) || level < 0 || level > 2) return -1;
    std::unique_ptr<v2sample::Set> set(new v2sample::Set(sample(g_setPal < 0 ? 0 : g_setPal)));
    v2sample::withMode(*set, level == 0 ? v2data::M_SCAN_ALERT_LOW : level == 1 ? v2data::M_SCAN_ALERT_MED : v2data::M_SCAN_ALERT_HIGH);
    const uint64_t bits = v2draw::modeBits(v2sample::ctx(*set, g_theme.wraps(screen)));
    const v2theme::Screen& sc = g_theme.screens[screen];
    int found = 0;
    for (int k = 0; k < sc.n; ++k) {
        const v2theme::Block& b = g_theme.blocks[sc.first + k];
        const v2theme::AlertX* x = b.type == v2theme::B_ALERT ? v2draw::alertVideoX(g_theme, b) : nullptr;
        if (!x || !v2draw::shownUnder(g_theme, sc.first + k, bits)) continue;
        g_timing[0] = (int)v2draw::alertInLen(*x); g_timing[1] = (int)v2draw::alertOutLen(*x); found = 1;
    }
    return found;
}
EMSCRIPTEN_KEEPALIVE int uv2_alert_timing_value(int k) { return k == 0 || k == 1 ? g_timing[k] : 0; }

// The smallest rect a placed alert line takes (scanr::alertLineMin, the loader's own rule): line 0 eye, 1 name, 2 why, 3 device,
// 4 conf (v2theme::AW_*); font: an index in the loaded theme's fonts, -1 the 5x7. w | h << 16; -1 on bad arguments or a font
// that is not loaded.
EMSCRIPTEN_KEEPALIVE int uv2_alert_line_min(int line, int font) {
    if (line < 0 || line >= v2theme::AW_N || font < -1 || font >= v2lim::MAX_FONT_FILES) return -1;
    const fontpack::Font* f = nullptr;
    if (font >= 0) {
        f = g_drawable && g_assetsHeld && font < g_theme.nFonts ? g_assets.view.font[font] : nullptr;
        if (!f) return -1;
    }
    int w = 0, h = 0;
    scanr::alertLineMin(line, f, w, h);
    return w | h << 16;
}

// Role `role` (0..19, the order of the theme.json colour names) at `palette` as RGB565, the device's own roleColor; -1 on bad arguments.
EMSCRIPTEN_KEEPALIVE int uv2_role_rgb(int palette, int role) {
    if (!palOk(palette) || role < 0 || role >= themepack::N_COLORS) return -1;
    pal::setTheme((uint8_t)palette);
    return scanr::roleColor(role);
}

// The meter's status (0 green, 1 amber, 2 red), -1 on bad arguments; then uv2_meter_value(k).
EMSCRIPTEN_KEEPALIVE int uv2_meter(int screen, int palette) {
    if (!screenOk(screen) || !palOk(palette) || !builtin()) return -1;
    pal::setTheme((uint8_t)palette);
    if (g_budgetPal != palette) { memset(g_haveBudget, 0, sizeof g_haveBudget); g_budgetPal = palette; }
    const int e = g_theme.wraps(screen), slot = e >= 0 ? e : v2theme::C_N;   // one budget per engine screen, one for a plain one
    if (!g_haveBudget[slot]) { g_budget[slot] = v2meter::budget(g_builtin, e, (uint8_t)palette); g_haveBudget[slot] = true; }
    g_cost = v2meter::run(g_theme, g_builtin, screen, (uint8_t)palette, &g_assets.view);
    g_lastBudget = g_budget[slot];
    return (int)v2meter::judge(g_cost, g_lastBudget);
}
// Of the last uv2_meter: 0 entry, 1 slow, 2 budget entry, 3 budget slow, 4 avg, 5 budget avg (slow is information only).
EMSCRIPTEN_KEEPALIVE uint32_t uv2_meter_value(int k) {
    switch (k) { case 0: return g_cost.entry; case 1: return g_cost.slow; case 2: return g_lastBudget.entry; case 3: return g_lastBudget.slow; case 4: return g_cost.avg; case 5: return g_lastBudget.avg; default: return 0; }
}

// The alert estimate of a Scan screen (v2meter::alertEstimate; the same ~ ratios as the board's meter, not a refit): 1 and then
// uv2_alert_value(k) (0 LOW, 1 MED, 2 HIGH, 3 worst, 4 the screen's average-frame budget); 0 when the screen is not a Scan screen or
// holds no alert block (the built-in takeover then draws and is not modelled), -1 on bad arguments.
EMSCRIPTEN_KEEPALIVE int uv2_alert_meter(int screen, int palette) {
    if (!screenOk(screen) || !palOk(palette) || !builtin()) return -1;
    if (g_theme.wraps(screen) != v2theme::C_SCAN || !v2theme::screenHasAlert(g_theme, screen)) return 0;
    pal::setTheme((uint8_t)palette);
    uv2_meter(screen, palette);   // the budget of this engine screen (g_lastBudget)
    g_alert = v2meter::alertEstimate(g_theme, g_builtin, screen, (uint8_t)palette);
    return 1;
}
EMSCRIPTEN_KEEPALIVE uint32_t uv2_alert_value(int k) {
    switch (k) { case 0: return g_alert.low; case 1: return g_alert.med; case 2: return g_alert.high; case 3: return g_alert.worst; case 4: return g_lastBudget.avg; default: return 0; }
}

// Try it. begin: 1 when the loaded theme is drawable and the try started on its start screen; 0 otherwise (and none runs).
EMSCRIPTEN_KEEPALIVE int uv2_try_begin(int palette) {
    g_trying = false;
    if (!g_drawable || !palOk(palette) || !builtin()) return 0;
    g_try.begin(&g_theme, &g_builtin, g_assetsHeld ? &g_assets.view : nullptr, (uint8_t)palette);
    g_trying = true;
    return 1;
}
// One touch sample (panel coordinates): 0 nothing, 1 moved, 2 a device action (uv2_try_note). 0 when no try runs.
EMSCRIPTEN_KEEPALIVE int uv2_try_step(uint32_t now, int down, int x, int y) {
    return g_trying ? (int)g_try.step(now, down != 0, x, y) : 0;
}
EMSCRIPTEN_KEEPALIVE const uint16_t* uv2_try_frame() { return g_trying ? g_try.frame() : nullptr; }
EMSCRIPTEN_KEEPALIVE int uv2_try_screen() { return g_trying ? g_try.screen() : -1; }
EMSCRIPTEN_KEEPALIVE int uv2_try_ring() { return g_trying && g_try.ringShown() ? 1 : 0; }
EMSCRIPTEN_KEEPALIVE int uv2_try_can_back() { return g_trying && g_try.canBack() ? 1 : 0; }
EMSCRIPTEN_KEEPALIVE const char* uv2_try_note() { return g_trying ? g_try.lastNote() : ""; }
EMSCRIPTEN_KEEPALIVE void uv2_try_back() { if (g_trying) g_try.back(); }
EMSCRIPTEN_KEEPALIVE void uv2_try_restart() { if (g_trying) g_try.restart(); }
// The fire-alert control: level 0 LOW, 1 MED, 2 HIGH, -1 off, at the clock `now` of uv2_try_step; 1 done, 0 for a bad level or no try.
EMSCRIPTEN_KEEPALIVE int uv2_try_alert(int level, uint32_t now) {
    if (!g_trying || level < -1 || level > 2) return 0;
    g_try.fireAlert(level, now);
    return 1;
}
// The Fire alert timeline's dismiss (2.0 alerts, layer 2): the fired alert taken down at `now` as a tap on it does, so its out
// plays (v2try::Driver::dismiss); then as uv2_try_step's result. 0 with no alert up or no try.
EMSCRIPTEN_KEEPALIVE int uv2_try_dismiss(uint32_t now) { return g_trying ? (int)g_try.dismiss(now) : 0; }
// 1 while a fired alert is up (a tap on it takes it down); 0 otherwise or with no try.
EMSCRIPTEN_KEEPALIVE int uv2_try_alert_on() { return g_trying && g_try.alertOn() ? 1 : 0; }
EMSCRIPTEN_KEEPALIVE void uv2_try_end() { g_trying = false; }

}  // extern "C"
