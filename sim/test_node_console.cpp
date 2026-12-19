// Host test for the node's console line parser (device/node_console.h): `mesh`,
// `mesh sigil` and `mesh umbravox`; anything else, or an overlong line, is a usage hint.
#include "../device/node_console.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
static void check(const char* what, bool ok) {
    printf(ok ? "  ok   %s\n" : "  FAIL %s\n", what);
    if (!ok) fails++;
}

using namespace nodecon;

// Feeds every character; returns the last non-None command (None if there was none) and
// how many non-None commands came out.
static Cmd feedAll(Line& l, const char* s, int* count = nullptr) {
    Cmd last = Cmd::None; int n = 0;
    for (const char* p = s; *p; p++) {
        Cmd c = feed(l, *p);
        if (c != Cmd::None) { last = c; n++; }
    }
    if (count) *count = n;
    return last;
}

int main() {
    printf("words:\n");
    { Line l{}; check("mesh -> Show", feedAll(l, "mesh\n") == Cmd::Show); }
    { Line l{}; check("mesh sigil -> SetSigil", feedAll(l, "mesh sigil\n") == Cmd::SetSigil); }
    { Line l{}; check("mesh umbravox -> SetUmbravox", feedAll(l, "mesh umbravox\n") == Cmd::SetUmbravox); }
    { Line l{}; check("CR alone ends a line", feedAll(l, "mesh\r") == Cmd::Show); }

    printf("line endings and spaces:\n");
    { Line l{}; int n; check("CRLF gives one command", feedAll(l, "mesh sigil\r\n", &n) == Cmd::SetSigil && n == 1); }
    { Line l{}; check("surrounding spaces trimmed", feedAll(l, "  mesh  \n") == Cmd::Show); }
    { Line l{}; int n; feedAll(l, "\n\r\n", &n); check("blank lines -> nothing", n == 0); }
    { Line l{}; check("nothing until the line ends", feedAll(l, "mesh sigil") == Cmd::None); }

    printf("noise (Review Focus 5):\n");
    { Line l{}; check("mesh foo -> Usage", feedAll(l, "mesh foo\n") == Cmd::Usage); }
    { Line l{}; check("other word -> Usage", feedAll(l, "reboot\n") == Cmd::Usage); }
    { Line l{}; check("MESH SIGIL (case) -> Usage", feedAll(l, "MESH SIGIL\n") == Cmd::Usage); }
    {
        Line l{};
        char longLine[64]; memset(longLine, 'x', 40); strcpy(longLine + 40, "\n");
        check("40-char line -> Usage", feedAll(l, longLine) == Cmd::Usage);
        check("next line parses normally", feedAll(l, "mesh sigil\n") == Cmd::SetSigil);
    }
    {
        Line l{};
        // An overlong line that happens to begin with a real command must not run it.
        check("mesh sigil + 30 more chars -> Usage",
              feedAll(l, "mesh sigil xxxxxxxxxxxxxxxxxxxxxxxxxxxxxx\n") == Cmd::Usage);
    }

    printf("led words (Review Focus 5):\n");
    { Line l{}; check("led -> LedShow", feedAll(l, "led\n") == Cmd::LedShow); }
    { Line l{}; check("led on -> LedOn", feedAll(l, "led on\n") == Cmd::LedOn); }
    { Line l{}; int n; check("led off CRLF -> one LedOff", feedAll(l, "led off\r\n", &n) == Cmd::LedOff && n == 1); }
    { Line l{}; check("spaces around led off trimmed", feedAll(l, "  led off  \n") == Cmd::LedOff); }
    { Line l{}; check("LED ON (case) -> Usage", feedAll(l, "LED ON\n") == Cmd::Usage); }
    { Line l{}; check("led foo -> Usage", feedAll(l, "led foo\n") == Cmd::Usage); }
    {
        Line l{};
        check("led off + 30 more chars -> Usage",
              feedAll(l, "led off xxxxxxxxxxxxxxxxxxxxxxxxxxxxxx\n") == Cmd::Usage);
        check("next line led on parses", feedAll(l, "led on\n") == Cmd::LedOn);
    }

    printf("mode values:\n");
    check("modeFrom(1) is Sigil", modeFrom(1) == Mode::Sigil);
    check("modeFrom(0) is Umbravox", modeFrom(0) == Mode::Umbravox);
    check("modeFrom(7) is Umbravox", modeFrom(7) == Mode::Umbravox);
    check("names", !strcmp(modeName(Mode::Sigil), "sigil") && !strcmp(modeName(Mode::Umbravox), "umbravox"));

    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
