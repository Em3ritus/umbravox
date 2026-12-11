// The node's serial console: one command, `mesh`, that shows or picks which mesh the node
// joins. `mesh sigil` makes it a member of a sigil-sense core's cluster; `mesh umbravox` (the
// default) puts it back on our own mesh. The choice is kept in NVS and applied by a reboot.
//
// Pure character-at-a-time parsing, host-tested by sim/test_node_console.cpp. A line ends at
// CR or LF (so CRLF gives one command), surrounding spaces are ignored, and words are exact
// and lower-case. A line too long for the buffer is thrown away whole and answered with the
// usage hint, so a long paste that starts with a real command never runs it.
#pragma once
#include <stdint.h>
#include <string.h>

namespace nodecon {

enum class Cmd : uint8_t { None, Show, SetSigil, SetUmbravox, Usage };
enum class Mode : uint8_t { Umbravox = 0, Sigil = 1 };

struct Line {
    char buf[32];
    int n;
    bool overflow;
};

// The NVS byte as a mode: anything unknown is the default, Umbravox.
inline Mode modeFrom(uint8_t v) { return v == (uint8_t)Mode::Sigil ? Mode::Sigil : Mode::Umbravox; }
inline const char* modeName(Mode m) { return m == Mode::Sigil ? "sigil" : "umbravox"; }

inline Cmd parse(const char* s) {
    if (!strcmp(s, "mesh")) return Cmd::Show;
    if (!strcmp(s, "mesh sigil")) return Cmd::SetSigil;
    if (!strcmp(s, "mesh umbravox")) return Cmd::SetUmbravox;
    return Cmd::Usage;
}

inline Cmd feed(Line& l, char c) {
    if (c != '\r' && c != '\n') {
        if (l.n < (int)sizeof l.buf - 1) l.buf[l.n++] = c;
        else l.overflow = true;
        return Cmd::None;
    }
    const bool overflow = l.overflow;
    l.buf[l.n] = 0;
    l.n = 0;
    l.overflow = false;
    if (overflow) return Cmd::Usage;
    char* s = l.buf;
    while (*s == ' ') s++;
    char* e = s + strlen(s);
    while (e > s && e[-1] == ' ') *--e = 0;
    if (!*s) return Cmd::None;
    return parse(s);
}

} // namespace nodecon
