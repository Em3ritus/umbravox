// v2_goldens: render goldens for the v2 viewer (Designer 2.0 stage (a), task 4).
//   ./v2_goldens                prints the goldens JSON
//   ./v2_goldens --check FILE   exits 1 on any difference from FILE and prints the first one
// For the built-in theme (ui/v2/builtin/) and the example theme (docs/v2/examples/blocks-demo/), every screen drawn through
// v2view::draw at palette 0 from the named sample set (v2sample::demo(0)): the frame's FNV-1a 32 over the 480x320 RGB565 bytes
// (little-endian), and the v2 meter's cost and status. Task 5's node test checks the wasm build against the same file.
// Run from sim/ (the theme folders are found relative to it).
#include "../ui/v2/meter.h"
#include "../ui/v2/view.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <vector>

using namespace v2theme;

static const uint8_t PALETTE = 0;

struct Dir { std::string root; };
static long readFn(void* ctx, const char* path, char* buf, size_t cap) {
    const std::string p = static_cast<Dir*>(ctx)->root + "/" + path;
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return -1;
    const size_t n = fread(buf, 1, cap + 1, f);
    fclose(f);
    return n > cap ? -2 : (long)n;
}
static long sizeFn(void* ctx, const char* path) {
    struct stat st;
    const std::string p = static_cast<Dir*>(ctx)->root + "/" + path;
    return stat(p.c_str(), &st) ? -1 : (long)st.st_size;
}

static bool loadDir(const std::string& root, Theme& t) {
    static std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    Dir d{root};
    Source src{&readFn, &d, &sizeFn};
    char why[256];
    if (!load(src, t, scratch.data(), scratch.size(), why, sizeof why)) { fprintf(stderr, "%s: %s\n", root.c_str(), why); return false; }
    return true;
}

static uint32_t fnv(const uint16_t* px, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) { h = (h ^ (px[i] & 0xFF)) * 16777619u; h = (h ^ (px[i] >> 8)) * 16777619u; }
    return h;
}

static std::string theme(const char* name, const Theme& t, const Theme& builtin, const v2sample::Set& set, bool last) {
    std::vector<int> order;
    for (int s = 0; s < t.nScreens; ++s) order.push_back(s);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return strcmp(t.screens[a].id, t.screens[b].id) < 0; });
    std::vector<uint16_t> fb((size_t)v2loop::W * v2loop::H);
    v2meter::Budget cache[v2theme::C_N + 1];
    bool have[v2theme::C_N + 1] = {};
    std::string out = std::string("\"") + name + "\":{\n";
    for (size_t k = 0; k < order.size(); ++k) {
        const int s = order[k];
        if (!v2view::draw(t, builtin, s, set, fb.data())) { fprintf(stderr, "%s/%s: no frame\n", name, t.screens[s].id); exit(2); }
        const v2meter::Cost c = v2meter::run(t, builtin, s, PALETTE);
        const int e = t.wraps(s), slot = e >= 0 ? e : v2theme::C_N;   // budgets are per engine screen, one for a plain one
        if (!have[slot]) { cache[slot] = v2meter::budget(builtin, e, PALETTE); have[slot] = true; }
        const v2meter::Status st = v2meter::judge(c, cache[slot]);
        char line[200];
        snprintf(line, sizeof line, "\"%s\":{\"fnv\":\"%08x\",\"entry\":%u,\"slow\":%u,\"avg\":%u,\"status\":\"%s\"}%s\n", t.screens[s].id,
                 (unsigned)fnv(fb.data(), fb.size()), c.entry, c.slow, c.avg, st == v2meter::GREEN ? "green" : st == v2meter::AMBER ? "amber" : "red",
                 k + 1 < order.size() ? "," : "");
        out += line;
    }
    return out + (last ? "}\n" : "},\n");
}

static std::string generate() {
    static Theme builtin, demo;
    if (!loadDir("../ui/v2/builtin", builtin) || !loadDir("../docs/v2/examples/blocks-demo", demo)) exit(2);
    std::unique_ptr<v2sample::Set> set(new v2sample::Set(v2sample::demo(PALETTE)));
    // Keys sorted: "blocks-demo" before "builtin".
    return "{\"palette\":0,\"themes\":{\n" + theme("blocks-demo", demo, builtin, *set, false) + theme("builtin", builtin, builtin, *set, true) + "}}\n";
}

static std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> v;
    size_t i = 0;
    while (i < s.size()) { size_t j = s.find('\n', i); if (j == std::string::npos) j = s.size(); v.push_back(s.substr(i, j - i)); i = j + 1; }
    return v;
}

int main(int argc, char** argv) {
    const std::string got = generate();
    if (argc == 3 && !strcmp(argv[1], "--check")) {
        std::string want;
        if (FILE* f = fopen(argv[2], "rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) want.append(b, n); fclose(f); }
        else { printf("v2_goldens: cannot read %s\n", argv[2]); return 1; }
        const std::vector<std::string> g = split(got), w = split(want);
        for (size_t i = 0; i < g.size() || i < w.size(); ++i) {
            const std::string a = i < g.size() ? g[i] : "(end)", b = i < w.size() ? w[i] : "(end)";
            if (a != b) { printf("v2_goldens: line %zu differs\n  file: %s\n  now:  %s\n", i + 1, b.c_str(), a.c_str()); return 1; }
        }
        printf("v2_goldens: %zu lines match %s\n", g.size(), argv[2]);
        return 0;
    }
    if (argc != 1) { fprintf(stderr, "usage: v2_goldens [--check FILE]\n"); return 2; }
    fputs(got.c_str(), stdout);
    return 0;
}
