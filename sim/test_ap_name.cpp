// Hidden networks' names on their way from a node to the handheld's table (device/ap_name.h).
#include "../device/ap_name.h"
#include "../device/node_queue.h"
#include <cstdio>
#include <cstring>
static int checks, fails;
static void check(const char* what, bool ok) { checks++; if (!ok) { fails++; printf("FAIL %s\n", what); } }
int main() {
    char o[33]; const uint8_t zero[32] = {};
    auto is = [&](const uint8_t* raw, int n, int cap, const char* want) { const int k = apname::shown(raw, n, o, cap); return k == (int)strlen(want) && !memcmp(o, want, k); };
    auto S = [](const char* s) { return (const uint8_t*)s; };
    check("a plain name", is(S("LAFAYETTE"), 9, 20, "LAFAYETTE"));
    check("an empty name is hidden", is(zero, 0, 20, ""));
    check("eight zero bytes are hidden", is(zero, 8, 20, ""));
    check("32 zero bytes, cut at 20, are hidden", is(zero, 32, 20, ""));
    check("zeros in the part kept, a letter past the cut: not hidden", apname::shown(S("\0\0\0\0A"), 5, o, 4) == 4);
    check("an unreadable byte is a dot", is(S("caf\xe9"), 4, 20, "caf."));
    check("a network really called ... keeps its name", is(S("..."), 3, 20, "..."));
    check("a long name is cut", is(S("abcdefghijklmnopqrstuvwxyz"), 26, 20, "abcdefghijklmnopqrst"));

    // The node's queue: a hidden repeat leaves the name learned earlier in the batch alone.
    mesh::Rec q[2]{}, r{}; uint32_t ages[2]{}; int n = 0;
    r.bssid[5] = 1; r.ssidLen = (uint8_t)apname::shown(S("name"), 4, r.ssid, 20); nodequeue::put(q, ages, n, r, 1);
    r.ssidLen = (uint8_t)apname::shown(zero, 8, r.ssid, 20); nodequeue::put(q, ages, n, r, 2);
    check("queue: a zero-filled repeat keeps the name", n == 1 && q[0].ssidLen == 4 && !memcmp(q[0].ssid, "name", 4));

    // Records off the air: nodes on older firmware still send dots.
    char t[21];
    apname::relayed("home", 4, t);                 check("relayed: a name", !strcmp(t, "home"));
    apname::relayed("........", 8, t);             check("relayed: dots from an older node are no name", !t[0]);
    apname::relayed("caf.", 4, t);                 check("relayed: a dot in a name stays", !strcmp(t, "caf."));
    apname::relayed("abcdefghijklmnopqrstu", 255, t); check("relayed: a bad length is clamped", strlen(t) == 20);
    apname::relayed("x", 0, t);                    check("relayed: no name", !t[0]);

    // A coordinator's store.
    char d[20] = {}; uint8_t len = 0; auto holds = [&](const char* w) { return len == strlen(w) && !memcmp(d, w, len); };
    apname::keep(d, len, "home", false);           check("store: a new network's name", holds("home"));
    apname::keep(d, len, "", true);                check("store: a hidden repeat keeps the name", holds("home"));
    apname::keep(d, len, "den", true);             check("store: a new name replaces it, no leftovers", holds("den") && !d[3]);
    apname::keep(d, len, "", false);               check("store: a reused slot does not keep the last network's name", len == 0 && !d[0]);
    printf("test_ap_name: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
