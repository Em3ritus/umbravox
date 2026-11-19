// boot_choice.h -- which theme a boot loads (docs/v2/format.md "Choosing a theme").
//
// v2txt is the content of /themes/v2.txt (nullptr when absent): one folder name,
// surrounding whitespace ignored. guardFolder is the boot-loop guard (Preferences
// "v2load"): non-empty means the last boot reset while loading that folder, so this
// boot uses the built-in theme. The device clears the guard either way.
#pragma once
#include <stddef.h>
#include <stdio.h>
#include <string.h>

namespace v2boot {

struct Choice { bool loadSd = false; char folder[32] = ""; char why[96] = ""; };

inline Choice choose(const char* v2txt, size_t n, const char* guardFolder) {
    Choice c;
    if (guardFolder && guardFolder[0]) {
        snprintf(c.why, sizeof c.why, "%.31s: skipped, a reset happened while loading it", guardFolder);
        return c;
    }
    if (!v2txt) return c;
    auto space = [](char ch) { return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n'; };
    size_t a = 0, b = n;
    while (a < b && space(v2txt[a])) ++a;
    while (b > a && space(v2txt[b - 1])) --b;
    if (a == b) return c;
    bool ok = b - a <= 31;                       // v1 folder rule: ^[A-Za-z0-9_-]{1,31}$
    for (size_t i = a; ok && i < b; ++i) {
        const char ch = v2txt[i];
        ok = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
    }
    if (!ok) { snprintf(c.why, sizeof c.why, "v2.txt: bad folder name"); return c; }
    memcpy(c.folder, v2txt + a, b - a);
    c.folder[b - a] = 0;
    c.loadSd = true;
    return c;
}

}  // namespace v2boot
