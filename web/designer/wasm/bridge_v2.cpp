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
#include "../../../ui/v2/meter.h"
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
v2assets::Loaded g_assets;
bool g_loaded = false, g_assetsHeld = false, g_builtinOk = false;
char g_why[256];
char g_scratch[v2lim::MAX_SCREEN_FILE];
uint16_t g_fb[v2loop::W * v2loop::H];

// Sample set and meter budgets: per palette, rebuilt when the palette changes. The built-in reference never changes.
std::unique_ptr<v2sample::Set> g_set;
int g_setPal = -1;
v2meter::Budget g_budget[v2theme::C_N + 1];
bool g_haveBudget[v2theme::C_N + 1];
int g_budgetPal = -1;
v2meter::Cost g_cost{0, 0};
v2meter::Budget g_lastBudget{0, 0};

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
    releaseAssets();
    g_loaded = false;
    g_why[0] = 0;
    memset(&g_theme, 0, sizeof g_theme);
    memset(g_fb, 0, sizeof g_fb);
    g_cost = {0, 0};
    g_lastBudget = {0, 0};
    memset(g_haveBudget, 0, sizeof g_haveBudget);
    g_budgetPal = -1;
}
bool builtin() {
    if (!g_builtinOk) g_builtinOk = v2builtin::load(g_builtin, g_scratch, sizeof g_scratch);
    return g_builtinOk;
}
bool palOk(int p) { return p >= 0 && p < pal::themeCount(); }
bool screenOk(int s) { return g_loaded && s >= 0 && s < g_theme.nScreens; }
const v2sample::Set& sample(int palette) {
    if (!g_set || g_setPal != palette) { g_set.reset(new v2sample::Set(v2sample::demo((uint8_t)palette))); g_setPal = palette; }
    return *g_set;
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
    if (!builtin()) { snprintf(g_why, sizeof g_why, "built-in theme failed to load"); return 0; }
    const v2theme::Source src{&vread, nullptr, &vsize};
    bool ok = v2theme::load(src, g_theme, g_scratch, sizeof g_scratch, g_why, sizeof g_why);
    if (ok) {
        g_assetsHeld = true;   // a failed asset load frees everything itself; release() of that state is a no-op
        ok = v2assets::load(src, g_theme, g_assets, &aalloc, &afree, g_why, sizeof g_why);
        if (!ok) g_assetsHeld = false;
    }
    if (!ok) { releaseAssets(); memset(&g_theme, 0, sizeof g_theme); }
    g_loaded = ok;
    return ok ? 1 : 0;
}
EMSCRIPTEN_KEEPALIVE const char* uv2_why() { return g_why; }

EMSCRIPTEN_KEEPALIVE int uv2_screen_count() { return g_loaded ? g_theme.nScreens : 0; }
EMSCRIPTEN_KEEPALIVE const char* uv2_screen_id(int i) { return screenOk(i) ? g_theme.screens[i].id : ""; }
EMSCRIPTEN_KEEPALIVE int uv2_screen_engine(int i) { return screenOk(i) ? g_theme.wraps(i) : -1; }
EMSCRIPTEN_KEEPALIVE int uv2_start() { return g_loaded ? g_theme.start : -1; }
EMSCRIPTEN_KEEPALIVE const char* uv2_name() { return g_loaded ? g_theme.name : ""; }
EMSCRIPTEN_KEEPALIVE const char* uv2_author() { return g_loaded ? g_theme.author : ""; }

EMSCRIPTEN_KEEPALIVE int uv2_palette_count() { return pal::themeCount(); }
EMSCRIPTEN_KEEPALIVE const char* uv2_palette_name(int p) { return palOk(p) ? pal::themeName((uint8_t)p) : ""; }

// Screen `screen` drawn by the device's runner from the sample scene set at `palette`: 480x320 RGB565; null on bad arguments.
EMSCRIPTEN_KEEPALIVE const uint16_t* uv2_render(int screen, int palette) {
    if (!screenOk(screen) || !palOk(palette) || !builtin()) return nullptr;
    pal::setTheme((uint8_t)palette);
    if (!v2view::draw(g_theme, g_builtin, screen, sample(palette), g_fb, &g_assets.view)) return nullptr;
    return g_fb;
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
// Of the last uv2_meter: 0 entry, 1 slow, 2 budget entry, 3 budget slow.
EMSCRIPTEN_KEEPALIVE uint32_t uv2_meter_value(int k) {
    switch (k) { case 0: return g_cost.entry; case 1: return g_cost.slow; case 2: return g_lastBudget.entry; case 3: return g_lastBudget.slow; default: return 0; }
}

}  // extern "C"
