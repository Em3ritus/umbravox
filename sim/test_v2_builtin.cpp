// Host test for ui/v2/builtin.* -- the built-in UMBRAVOX interface as a format-2
// theme compiled into flash (ui/v2/builtin/*.json -> ui/v2/builtin_theme.inc).
#include "../ui/v2/builtin.h"
#include <cstdio>
#include <cstring>
#include <vector>
using namespace v2theme;

static int fails = 0, checks = 0;
static void expect(bool c, const char* m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m); } else printf("  ok   %s\n", m); }

static Theme T;

int main() {
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    expect(v2builtin::load(T, scratch.data(), scratch.size()), "builtin_loads");
    expect(T.nScreens == 12 && !strcmp(T.screens[T.start].id, "scan") && !strcmp(T.screens[11].id, "themes"), "builtin_loads: 12 screens (the 11 classics and themes), start scan");
    expect(!strcmp(T.name, "UMBRAVOX"), "builtin_loads: name");
    bool each = true;
    for (int c = 0; c < C_N; ++c) { const int i = T.screenFor((ScreenKind)c); each &= i >= 0 && !strcmp(T.screens[i].id, kindName((ScreenKind)c)); }
    expect(each, "builtin_wraps_each_classic_once: screen id == classic name");
    {   const int c = T.screenFor(C_CODEX), e = T.screenFor(C_ECHOES);
        int lists = 0;
        for (int s : {c, e}) for (int i = 0; s >= 0 && i < T.screens[s].n; ++i) lists += T.blocks[T.screens[s].first + i].type == B_LIST;
        expect(c >= 0 && e >= 0 && T.classicBlock(c) < 0 && T.classicBlock(e) < 0 && T.screens[c].engine == C_CODEX && T.screens[e].engine == C_ECHOES && lists == 2,
               "builtin_no_classic_codex_echoes: Codex and Echoes are engine screens, one list each"); }
    const Source src = v2builtin::source();
    char buf[64];
    expect(src.read(src.ctx, "screens/nope.json", buf, sizeof buf) == -1, "builtin_missing_file: -1");
    expect(src.read(src.ctx, "theme.json", buf, 8) == -2, "builtin_small_cap: -2");
    const size_t total = v2builtin::totalBytes();
    printf("    embedded bytes: %zu\n", total);
    expect(total > 0 && total < 65536, "builtin_size: under 65536 bytes");   // stage 6b: Attune and Aspect as blocks (was 32768)
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
