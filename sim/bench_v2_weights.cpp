// Host bench (not part of `test`; `make -C sim bench` runs it): the per-block-type weights of the v2 meter (ui/v2/meter.h).
// For every block type the built-in theme uses, a one-screen theme made of that type's first built-in block alone is composed
// 200 times through the runner (Runner::compose -> v2draw::compose), host ns per block pixel, normalised so a text block is
// 1000; the background weight comes from an empty screen. Each figure is the median of REPEATS repeats (host timing is noisy).
// A type the built-in does not use gets the largest measured weight. With `--write [path]` it writes ui/v2/meter_weights.inc
// (integers only; the checked-in file is the record: tests never re-run this bench). Without it, it only prints.
#include "../ui/v2/runner.h"
#include "../ui/v2/builtin.h"
#include "../ui/themelayout.h"
#include "v2_samples.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
using namespace v2theme;

constexpr int SEAL_SIDE = 208;
constexpr int W = 480, H = 320, COMPOSES = 200, REPEATS = 7;

static double median(std::vector<double> v) { std::sort(v.begin(), v.end()); return v[v.size() / 2]; }

// A runner on screen 0 of `t`, presented once, composing strips [sy0, sy1) on demand.
struct Rig {
    std::unique_ptr<v2run::Runner> r{new v2run::Runner()};
    v2data::Ctx d;
    std::vector<uint16_t> buf = std::vector<uint16_t>((size_t)W * 16);
    Rig(const Theme& t, const Theme& builtin, int engine, const v2sample::Set& set) {
        r->begin(&t, &builtin);
        r->go(0);
        d = v2sample::ctx(set, engine);
        v2esc::Detector esc;
        r->present(d, set.now, false, 0, 0, false, esc, 0);
    }
    // The whole panel as composed, for "does this block paint anything".
    void render(std::vector<uint16_t>& fb) {
        fb.assign((size_t)W * H, 0);
        for (int sy = 0; sy < H; sy += 16) { scanr::S s{buf.data(), W, sy, 16}; r->compose(s, d); memcpy(fb.data() + (size_t)sy * W, buf.data(), (size_t)W * 32); }
    }
    double ns(int sy0, int sy1, int n) {
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < n; ++i)
            for (int sy = sy0; sy < sy1; sy += 16) { scanr::S s{buf.data(), W, sy, 16}; r->compose(s, d); }
        return (double)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count() / n;
    }
};

// ns that `block` adds over `bg` (the same screen without it) on the strips it meets: median of REPEATS paired measurements.
static double extraNs(Rig& block, Rig& bg, int sy0, int sy1, int n) {
    std::vector<double> diff;
    for (int k = 0; k < REPEATS; ++k) {
        const double a = block.ns(sy0, sy1, n), c = bg.ns(sy0, sy1, n);
        diff.push_back(a - c);
    }
    return median(diff);
}

int main(int argc, char** argv) {
    static char scratch[v2lim::MAX_SCREEN_FILE];
    std::unique_ptr<Theme> b(new Theme());
    if (!v2builtin::load(*b, scratch, sizeof scratch)) { printf("builtin did not load\n"); return 1; }
    std::unique_ptr<v2sample::Set> set(new v2sample::Set(v2sample::demo(0)));
    const char* out = nullptr;
    for (int i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "--write")) out = (i + 1 < argc) ? argv[i + 1] : "../ui/v2/meter_weights.inc";

    constexpr int N = B_TOUCHPAD + 1;
    double ns[N] = {};            // ns per block pixel (above the background), 0: unused by the built-in
    // The background: a screen with no blocks, per panel pixel (paired with a second empty screen: the noise floor).
    std::unique_ptr<Theme> t(new Theme(*b)), e(new Theme(*b));
    e->screens[0].n = 0;
    double bgPx;
    {
        Rig empty(*e, *b, -1, *set);
        std::vector<double> v;
        for (int k = 0; k < REPEATS; ++k) v.push_back(empty.ns(0, H, COMPOSES) / ((double)W * H));
        bgPx = median(v);
    }
    for (int ty = B_TEXT; ty < N; ++ty) {
        // The first built-in block of this type that paints something (its screen with and without it differ); if none does
        // (a bg-less group, a touchpad), the first one given a bg fill, so the weight is a painting block's, not a hit area's.
        int bi = -1, sc = -1;
        auto setup = [&](int s, int i, bool fill) {
            *t = *b;
            std::swap(t->screens[0], t->screens[s]);   // the screen under test is screen 0, with that block alone (engine kept)
            t->screens[0].first = (uint16_t)i; t->screens[0].n = 1;
            t->blocks[i].group = -1;
            if (fill) t->blocks[i].bg = Color{2, 0x07E0};
            *e = *t; e->screens[0].n = 0;
        };
        auto paints = [&](int s, int i, bool fill) {
            setup(s, i, fill);
            Rig x(*t, *b, t->wraps(0), *set), y(*e, *b, t->wraps(0), *set);
            std::vector<uint16_t> fx, fy;
            x.render(fx); y.render(fy);
            return fx != fy;
        };
        bool fill = false;
        int firstBi = -1, firstSc = -1;
        for (int s = 0; s < b->nScreens && bi < 0; ++s)
            for (int i = 0; i < b->screens[s].n; ++i) {
                const int g = b->screens[s].first + i;
                if (b->blocks[g].type != ty || b->blocks[g].r.w <= 0) continue;
                if (firstBi < 0) { firstBi = g; firstSc = s; }
                if (paints(s, g, false)) { bi = g; sc = s; break; }
            }
        if (bi < 0 && firstBi >= 0) { bi = firstBi; sc = firstSc; fill = true; }
        if (bi < 0) continue;
        setup(sc, bi, fill);
        const Rect16& r = t->blocks[bi].r;
        const int x0 = std::max<int>(r.x, 0), x1 = std::min<int>(r.x + r.w, W), y0 = std::max<int>(r.y, 0), y1 = std::min<int>(r.y + r.h, H);
        const double area = (double)std::max(0, x1 - x0) * std::max(0, y1 - y0);
        if (area <= 0) continue;
        const int sy0 = y0 / 16 * 16, sy1 = (y1 + 15) / 16 * 16;
        const int n = std::max(COMPOSES, (int)(4.0e8 / (area * 20.0 + 1)));   // ~20 ms per measurement even for a small block
        Rig blk(*t, *b, t->wraps(0), *set), bg(*e, *b, t->wraps(0), *set);
        const double extra = extraNs(blk, bg, sy0, sy1, std::min(n, 20000));
        ns[ty] = std::max(0.0, extra) / area;
        printf("type %2d: block %3d area %6.0f  +%9.0f ns  %8.3f ns/px\n", ty, bi, area, extra, ns[ty]);
    }
    // The seal (GRIMOIRE) is not in the built-in theme: the built-in Scan's radar block made a seal of side SEAL_SIDE, alone on screen 0,
    // measured as the types above (host ns per block pixel above the empty screen; kWeightSeal = that over text's x 1000).
    double sealNs = 0;
    {
        int bi = -1, sc = -1;
        for (int s = 0; s < b->nScreens && bi < 0; ++s)
            for (int i = 0; i < b->screens[s].n; ++i) if (b->blocks[b->screens[s].first + i].type == B_RADAR) { bi = b->screens[s].first + i; sc = s; break; }
        if (bi >= 0) {
            *t = *b;
            std::swap(t->screens[0], t->screens[sc]);
            t->screens[0].first = (uint16_t)bi; t->screens[0].n = 1;
            Block& sb = t->blocks[bi];
            sb.type = B_SEAL; sb.group = -1; sb.seal = {};
            sb.r = Rect16{(int16_t)((W - SEAL_SIDE) / 2), (int16_t)((H - SEAL_SIDE) / 2), SEAL_SIDE, SEAL_SIDE};
            *e = *t; e->screens[0].n = 0;
            const int sy0 = sb.r.y / 16 * 16, sy1 = (sb.r.y + SEAL_SIDE + 15) / 16 * 16;
            const double area = (double)SEAL_SIDE * SEAL_SIDE;
            Rig blk(*t, *b, t->wraps(0), *set), bg(*e, *b, t->wraps(0), *set);
            const double extra = extraNs(blk, bg, sy0, sy1, 400);
            sealNs = std::max(0.0, extra) / area;
            printf("seal   : side %d area %6.0f  +%9.0f ns  %8.3f ns/px\n", SEAL_SIDE, area, extra, sealNs);
        }
    }
    const double text = ns[B_TEXT];
    if (text <= 0) { printf("no text weight measured\n"); return 1; }
    const unsigned wbg = (unsigned)std::max(1.0, bgPx / text * 1000.0 + 0.5);
    unsigned w[N] = {};
    unsigned maxw = 0;
    for (int ty = B_TEXT; ty < N; ++ty) if (ns[ty] > 0) { w[ty] = (unsigned)std::min(60000.0, std::max(1.0, ns[ty] / text * 1000.0 + 0.5)); maxw = std::max(maxw, w[ty]); }
    for (int ty = B_TEXT; ty < N; ++ty) if (!w[ty]) w[ty] = maxw;
    for (int ty = B_TEXT; ty < N; ++ty) w[ty] = std::max(w[ty], wbg);   // a block never costs less than the background it covers
    printf("bg %.3f ns/px (weight %u), text %.3f ns/px (weight 1000)\n", bgPx, wbg, text);
    const unsigned wSeal = sealNs > 0 ? std::max(wbg, (unsigned)std::min(60000.0, sealNs / text * 1000.0 + 0.5)) : 0;
    printf("kWeightSeal %u (seal %.3f ns/px over text %.3f); radar here %u\n", wSeal, sealNs, text, w[B_RADAR]);
    if (!out) return 0;
    FILE* f = fopen(out, "w");
    if (!f) { printf("cannot write %s\n", out); return 1; }
    fprintf(f, "// ui/v2/meter_weights.inc -- GENERATED by `sim/bench_v2_weights --write` (a manual run; plain `make bench` does not write it): host ns per block pixel, a text\n"
               "// block = 1000, the median of %d repeats. The checked-in file is the record. A type the built-in does not use has the largest.\n", REPEATS);
    fprintf(f, "constexpr uint16_t kWeight[B_TOUCHPAD + 1] = {");
    for (int ty = 0; ty < N; ++ty) fprintf(f, "%s%u", ty ? ", " : "", w[ty]);
    fprintf(f, "};\nconstexpr uint16_t kWeightBg = %u;\n"
               "constexpr uint16_t kWeightFrame = 0;   // per frame that composed anything; 0 until validation shows partial frames need it\n"
               "constexpr uint16_t kWeightSeal = %u;   // a seal block's pixel (host bench, side %d)\n", wbg, wSeal, SEAL_SIDE);
    fclose(f);
    printf("wrote %s\n", out);
    return 0;
}
