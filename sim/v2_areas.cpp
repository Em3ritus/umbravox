// v2_areas THEMEDIR: loads a format-2 theme folder through the strict loader and prints its START screen for the
// v2 meter calibration (tools/v2calib.py, tools/tests/test_v2calib.py):
//   screen <id> engine <name|-> s <uinav::Screen number | -1>
//   bg <W*H>
//   type <name> area <w*h>        one line per block (absolute rect, group children included); a text, value (text) or button
//                                 block reports its INK area, the label's extent as the meter charges it (v2meter, entry frame)
//   ink <name> x y w h            the same ink rect, for those blocks (the probe's band overlap is measured on it)
//   bgarea <name> <w*h>           only for those blocks when they have a bg: the box the meter also charges at the bg-fill weight
// Exit 0 when the theme loads, 2 when the strict loader refuses it (the reason goes to stderr), 1 on bad usage.
#include "../ui/v2/meter.h"
#include "../ui/v2/builtin.h"
#include <cstdio>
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

static Theme T;

int main(int argc, char** argv) {
    if (argc != 2) { fprintf(stderr, "usage: v2_areas THEMEDIR\n"); return 1; }
    Dir dir{argv[1]};
    const Source src{&dirRead, &dir, &dirSize};
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    char why[160] = "";
    if (!load(src, T, scratch.data(), scratch.size(), why, sizeof why)) { fprintf(stderr, "refused: %s\n", why); return 2; }
    static const char* const kType[] = {"none", "text", "value", "picture", "button", "group", "count", "badge", "channel",
                                        "radar", "spectrum", "list", "para", "map", "chart", "touchpad"};
    const Screen& s = T.screens[T.start];
    // ScreenKind order is uinav::Screen order (ui/v2/runner.h asserts it): the engine's index is the firmware's screen number.
    const bool eng = s.engine < C_N;
    printf("screen %s engine %s s %d\n", s.id, eng ? kindName((ScreenKind)s.engine) : "-", eng ? (int)s.engine : -1);
    printf("bg %d\n", 480 * 320);
    // The meter's own feed for one present (its entry frame), so a value's label is the one the meter shows.
    static Theme builtin;
    static char bscratch[v2lim::MAX_SCREEN_FILE];
    std::vector<Rect16> ink;
    if (!v2builtin::load(builtin, bscratch, sizeof bscratch)) {
        // Without the built-in theme there is no meter feed: text-like blocks would silently fall back to box areas.
        fprintf(stderr, "refused: the built-in theme does not load (no ink areas)\n");
        return 2;
    }
    {
        std::unique_ptr<v2run::Runner> r(new v2run::Runner());
        std::unique_ptr<v2sample::Set> set(new v2sample::Set(v2sample::demo(0)));
        r->begin(&T, &builtin);
        r->go(T.start);
        *set = v2sample::demo(0, 5000);
        v2esc::Detector esc;
        r->present(v2sample::ctx(*set, T.wraps(T.start)), 5000, false, 0, 0, false, esc, 0);
        v2meter::detail::inkOf(T, T.start, *r, ink);
    }
    for (int i = 0; i < s.n; ++i) {
        const Block& b = T.blocks[s.first + i];
        const bool tl = v2meter::detail::textLike(b) && (size_t)i < ink.size();
        const Rect16& a = tl ? ink[i] : b.r;
        printf("type %s area %d\n", b.type < sizeof kType / sizeof *kType ? kType[b.type] : "?", (int)a.w * (int)a.h);
        if (tl) printf("ink %s %d %d %d %d\n", kType[b.type], (int)a.x, (int)a.y, (int)a.w, (int)a.h);
        if (tl && b.bg.kind) printf("bgarea %s %d\n", kType[b.type], (int)b.r.w * (int)b.r.h);
    }
    return 0;
}
