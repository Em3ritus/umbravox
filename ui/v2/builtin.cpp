// builtin.cpp -- see builtin.h.
#include "builtin.h"
#include <string.h>

namespace v2builtin {
#include "builtin_theme.inc"
}

namespace v2builtin {
namespace {

long readBuiltin(void*, const char* path, char* buf, size_t cap) {
    for (const File& f : kFiles) {
        if (strcmp(f.path, path)) continue;
        if (f.len > cap) return -2;
        memcpy(buf, f.text, f.len);
        return (long)f.len;
    }
    return -1;
}

}  // namespace

v2theme::Source source() { return v2theme::Source{&readBuiltin, nullptr, nullptr}; }

bool load(v2theme::Theme& out, char* scratch, size_t scratchCap) {
    char why[96];
    return v2theme::load(source(), out, scratch, scratchCap, why, sizeof why);
}

size_t totalBytes() {
    size_t n = 0;
    for (const File& f : kFiles) n += f.len;
    return n;
}

}  // namespace v2builtin
