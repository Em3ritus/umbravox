// v2_features [--shape Y0 Y1] THEMEDIR|builtin ...: the meter's feature counts (ui/v2/meter.h Features) as CSV, one row per
// argument, for the end-to-end weight fit (tools/meterfit_v2.py). Columns: theme,frames (the frames averaged),bg_px,frame (Features.frames, 1 for a mean frame),passes, then px1_<type>,
// px2_<type>, touch_<type> for every block type in meterfit_v2.TYPES order. Values %.3f.
//   default: runFeatures on the theme's Scan screen (the mean frame of the meter's live walk, as run()'s avg)
//   --shape Y0 Y1: one full-width rows frame Shape{y0,y1,n=0} on the theme's START screen with the entry-frame ink (as v2_areas)
// "builtin" is the built-in theme. The theme column is the folder's basename. Exit 0, 2 when a theme does not load (reason on stderr), 1 on bad usage.
#include "../ui/v2/meter.h"
#include "../ui/v2/builtin.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <vector>
using namespace v2theme;

struct Dir { std::string root; };
static long dirSize(void* ctx, const char* path) {
    struct stat st;
    const std::string full = static_cast<const Dir*>(ctx)->root + "/" + path;
    return stat(full.c_str(), &st) == 0 && S_ISREG(st.st_mode) ? (long)st.st_size : -1;
}
static long dirRead(void* ctx, const char* path, char* buf, size_t cap) {
    const long n = dirSize(ctx, path);
    if (n < 0) return -1;
    if ((size_t)n > cap) return -2;
    FILE* f = fopen((static_cast<const Dir*>(ctx)->root + "/" + path).c_str(), "rb");
    if (!f) return -1;
    const size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    return got == (size_t)n ? n : -3;
}

static const char* const kType[] = {"text", "value", "picture", "button", "group", "count", "badge", "channel", "radar",
                                    "spectrum", "list", "para", "map", "chart", "touchpad"};   // block type i + 1

static int screenIdx(const Theme& t, const char* id) {
    for (int s = 0; s < t.nScreens; ++s) if (!strcmp(t.screens[s].id, id)) return s;
    return -1;
}

int main(int argc, char** argv) {
    int a = 1, y0 = 0, y1 = 0;
    bool shape = false;
    if (a < argc && !strcmp(argv[a], "--shape")) {
        if (a + 2 >= argc) { fprintf(stderr, "usage: v2_features [--shape Y0 Y1] THEMEDIR|builtin ...\n"); return 1; }
        shape = true; y0 = atoi(argv[a + 1]); y1 = atoi(argv[a + 2]); a += 3;
    }
    if (a >= argc) { fprintf(stderr, "usage: v2_features [--shape Y0 Y1] THEMEDIR|builtin ...\n"); return 1; }
    static Theme builtin;
    static char bscratch[v2lim::MAX_SCREEN_FILE];
    if (!v2builtin::load(builtin, bscratch, sizeof bscratch)) { fprintf(stderr, "refused: the built-in theme does not load\n"); return 2; }
    printf("theme,frames,bg_px,frame,passes");
    for (const char* pre : {"px1_", "px2_", "touch_"}) for (const char* ty : kType) printf(",%s%s", pre, ty);
    printf("\n");
    static Theme T;
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    for (; a < argc; ++a) {
        const bool isBuiltin = !strcmp(argv[a], "builtin");
        if (!isBuiltin) {
            T = Theme();
            Dir dir{argv[a]};
            const Source src{&dirRead, &dir, &dirSize};
            char why[160] = "";
            if (!load(src, T, scratch.data(), scratch.size(), why, sizeof why)) { fprintf(stderr, "refused: %s: %s\n", argv[a], why); return 2; }
        }
        const Theme& t = isBuiltin ? builtin : T;
        v2meter::Features f;
        double nframes = 1;   // frames the row averages: 1 in shape mode
        if (shape) {
            std::unique_ptr<v2run::Runner> r(new v2run::Runner());
            std::unique_ptr<v2sample::Set> set(new v2sample::Set(v2sample::demo(0)));
            std::vector<Rect16> ink;
            r->begin(&t, &builtin);
            r->go(t.start);
            *set = v2sample::demo(0, 5000);
            v2esc::Detector esc;
            r->present(v2sample::ctx(*set, t.wraps(t.start)), 5000, false, 0, 0, false, esc, 0);
            v2meter::detail::inkOf(t, t.start, *r, ink);
            v2loop::Shape sh;
            sh.y0 = y0; sh.y1 = y1; sh.n = 0;
            v2meter::detail::frameFeatures(sh, t, t.start, ink.data(), f);
        } else {
            const int sc = screenIdx(t, "scan");
            if (sc < 0) { fprintf(stderr, "refused: %s: no scan screen\n", argv[a]); return 2; }
            f = v2meter::runFeatures(t, builtin, sc, 0);
            std::vector<v2loop::Shape> shapes;
            std::vector<Rect16> ink;
            nframes = 0;
            if (v2meter::detail::walk(t, builtin, sc, 0, nullptr, shapes, ink))
                for (size_t i = 1; i < shapes.size(); ++i) if (shapes[i].n > 0 || shapes[i].y1 > shapes[i].y0) nframes += 1;
        }
        std::string name = argv[a];   // the folder's basename, as the cal and live CSVs name a theme
        while (name.size() > 1 && name.back() == '/') name.pop_back();
        if (name.find('/') != std::string::npos) name = name.substr(name.rfind('/') + 1);
        printf("%s,%.3f,%.3f,%.3f,%.3f", name.c_str(), nframes, f.bgPx, f.frames, f.passes);
        for (const double* tbl : {f.px1, f.px2, f.touch}) for (int i = 1; i <= B_TOUCHPAD; ++i) printf(",%.3f", tbl[i]);
        printf("\n");
    }
    return 0;
}
