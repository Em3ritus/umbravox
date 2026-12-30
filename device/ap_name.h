#pragma once
// A network's name between the air and the table. A hidden network sends an empty name or one of all zero bytes; both mean
// "no name", and must never be stored as one: the table keeps the first name it gets, so a made-up one locks the real one out.
#include <stdint.h>
namespace apname {

// The SSID element's bytes as text: up to `cap` characters (no NUL is written), a byte that cannot be shown as '.'.
// Returns the length; 0 for a hidden network.
inline int shown(const uint8_t* raw, int n, char* out, int cap) {
    bool any = false;
    for (int k = 0; k < n && !any; k++) any = raw[k] != 0;
    if (!any) return 0;
    if (n > cap) n = cap;
    for (int k = 0; k < n; k++) out[k] = (raw[k] >= 32 && raw[k] < 127) ? (char)raw[k] : '.';
    return n;
}

// Only dots: what nodes up to v2.2.0 send for a hidden network's zero bytes.
inline bool allDots(const char* name) {
    if (!name || !name[0]) return false;
    for (const char* c = name; *c; c++) if (*c != '.') return false;
    return true;
}

// The name in a relayed record (mesh::Rec), NUL-terminated.
inline void relayed(const char* name, int len, char (&out)[21]) {
    if (len > 20) len = 20;
    for (int k = 0; k < len; k++) out[k] = name[k];
    out[len] = 0;
    if (allDots(out)) out[0] = 0;
}

// A coordinator's stored name after another sighting. sameAp: the slot already held this network, so a sighting without a
// name leaves the known one alone.
inline void keep(char (&dst)[20], uint8_t& dstLen, const char* name, bool sameAp) {
    if (sameAp && (!name || !name[0])) return;
    int n = 0;
    if (name) for (; n < 20 && name[n]; n++) dst[n] = name[n];
    dstLen = (uint8_t)n;
    for (int k = n; k < 20; k++) dst[k] = 0;
}

}  // namespace apname
