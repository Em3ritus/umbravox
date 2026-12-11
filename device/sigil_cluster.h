// The Sigil cluster wire format: what a sigil-sense core (the friend's firmware) and its
// nodes say to each other over ESP-NOW. A node in Sigil mode (`mesh sigil`) speaks it so a
// Sigil core takes it as one of its own nodes. Written fresh from the wire description in
// docs/superpowers/specs/2026-12-11-sigil-node-mode-design.md (sigil-sense 8d8bd92,
// firmware/sigil-sense/main/cluster_proto.h and cluster_proto.c), not copied.
//
// Every frame is 'S','G', version 1, type, then a type-specific body; integers are
// little-endian; a frame is at most 250 bytes. Every decoder demands the exact length, as
// the Sigil side does, so a truncated or padded frame is refused. A node only ever encodes
// SEEK, HEARTBEAT and DATA, and only decodes BEACON, ASSIGN, DATA_ACK and STOP.
//
// Pure byte work: no Arduino or ESP-IDF, host-tested by sim/test_sigil_cluster.cpp.
#pragma once
#include <stdint.h>
#include <string.h>
#include "wifi_auth.h"

namespace sigilcluster {

constexpr int HDR = 4, MAX_PAYLOAD = 250, MAX_CHANS = 24, MAX_NAME = 32;
constexpr uint8_t MAGIC0 = 'S', MAGIC1 = 'G', VERSION = 1;

enum Type : uint8_t { SEEK = 1, BEACON = 2, ASSIGN = 3, HEARTBEAT = 4, DATA = 5, DATA_ACK = 6, STOP = 7 };

// Capability bits a node offers in SEEK.
constexpr uint8_t CAP_2G4 = 0x01, CAP_5G = 0x02;

// Record flags inside DATA. A node of ours never sets either: it captures Wi-Fi only and
// carries no position (the core stamps its own fix on arrival).
constexpr uint8_t REC_BLE = 0x01, REC_POS = 0x02;

struct Assign {
    uint8_t band;       // 0 = 2.4 GHz, 1 = 5 GHz, 2 = both
    uint16_t dwellMs;   // time on each channel
    uint8_t homeCh;     // where the core waits for check-ins
    uint8_t nch;
    uint8_t chans[MAX_CHANS];
};

// One Wi-Fi capture as it goes upstream.
struct Rec {
    uint8_t mac[6];
    int8_t rssi;
    uint8_t channel;
    uint8_t sec;        // Sigil security code, see secCode()
    uint8_t nameLen;    // bytes of name used; anything over MAX_NAME is sent as MAX_NAME
    char name[MAX_NAME];
};

inline void putU16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
inline uint16_t getU16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline uint32_t getU32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

inline void header(uint8_t* out, uint8_t type) { out[0] = MAGIC0; out[1] = MAGIC1; out[2] = VERSION; out[3] = type; }

// The frame's type, or -1 if it is too short or not a version-1 Sigil frame.
inline int frameType(const uint8_t* buf, int len) {
    if (!buf || len < HDR) return -1;
    if (buf[0] != MAGIC0 || buf[1] != MAGIC1 || buf[2] != VERSION) return -1;
    return buf[3];
}

// The body of a frame of this type whose body is exactly `body` bytes, or nullptr.
inline const uint8_t* bodyOf(const uint8_t* buf, int len, uint8_t type, int body) {
    if (frameType(buf, len) != type || len - HDR != body) return nullptr;
    return buf + HDR;
}

inline int encSeek(uint8_t* out, int cap, uint8_t caps, uint16_t fw) {
    if (cap < HDR + 3) return -1;
    header(out, SEEK);
    out[HDR] = caps;
    putU16(out + HDR + 1, fw);
    return HDR + 3;
}

// A node's heartbeat (the from_core byte is 0).
inline int encHeartbeat(uint8_t* out, int cap, uint16_t wifiUniq, uint16_t bleUniq) {
    if (cap < HDR + 5) return -1;
    header(out, HEARTBEAT);
    out[HDR] = 0;
    putU16(out + HDR + 1, wifiUniq);
    putU16(out + HDR + 3, bleUniq);
    return HDR + 5;
}

inline bool decBeacon(const uint8_t* buf, int len, uint32_t& clusterId, uint8_t& homeCh, uint8_t& nodeCount) {
    const uint8_t* b = bodyOf(buf, len, BEACON, 6);
    if (!b) return false;
    clusterId = getU32(b); homeCh = b[4]; nodeCount = b[5];
    return true;
}

inline bool decAssign(const uint8_t* buf, int len, Assign& a) {
    if (frameType(buf, len) != ASSIGN || len < HDR + 5) return false;
    const uint8_t* p = buf + HDR;
    const uint8_t nch = p[4];
    if (nch > MAX_CHANS || len - HDR != 5 + nch) return false;
    a.band = p[0]; a.dwellMs = getU16(p + 1); a.homeCh = p[3]; a.nch = nch;
    memcpy(a.chans, p + 5, nch);
    return true;
}

inline bool decDataAck(const uint8_t* buf, int len, uint16_t& seq) {
    const uint8_t* b = bodyOf(buf, len, DATA_ACK, 2);
    if (!b) return false;
    seq = getU16(b);
    return true;
}

inline bool isStop(const uint8_t* buf, int len) { return bodyOf(buf, len, STOP, 0) != nullptr; }

// DATA: header, seq u16, record count u8, then records. A Wi-Fi record without position is
// flags(1) rssi(1) mac(6) channel(1) sec(1) nameLen(1) name.
struct Batch {
    uint8_t buf[MAX_PAYLOAD];
    int len;
    uint8_t nrec;
};
constexpr int DATA_HDR = HDR + 3;

inline void batchBegin(Batch& b, uint16_t seq) {
    header(b.buf, DATA);
    putU16(b.buf + HDR, seq);
    b.buf[HDR + 2] = 0;
    b.len = DATA_HDR;
    b.nrec = 0;
}

// Adds r, or returns false (and adds nothing) when it would not fit.
inline bool batchAdd(Batch& b, const Rec& r) {
    const int nl = r.nameLen > MAX_NAME ? MAX_NAME : r.nameLen;
    const int need = 11 + nl;
    if (b.nrec == 255 || b.len + need > MAX_PAYLOAD) return false;
    uint8_t* p = b.buf + b.len;
    *p++ = 0;                       // flags: Wi-Fi, no position
    *p++ = (uint8_t)r.rssi;
    memcpy(p, r.mac, 6); p += 6;
    *p++ = r.channel;
    *p++ = r.sec;
    *p++ = (uint8_t)nl;
    memcpy(p, r.name, nl);
    b.len += need;
    b.nrec++;
    return true;
}

// The frame's length, or -1 when nothing was added.
inline int batchFinish(Batch& b) {
    if (b.nrec == 0) return -1;
    b.buf[HDR + 2] = b.nrec;
    return b.len;
}

// Our parsed security bits (ui::AuthBits) as Sigil's code: 0 UNKNOWN, 1 OPEN, 2 WEP, 3 WPA,
// 4 WPA2, 5 WPA3, 6 WPA2/WPA3, 7 OWE. OWE is checked first: its beacons carry an RSN
// element too. parseAuth sets WPA2 for any RSN element, so "WPA2 as well as WPA3" means
// RSN with a PSK or EAP key method beside SAE (the rule ui/wifi_auth.cpp uses for WiGLE).
inline uint8_t secCode(uint16_t a) {
    if (a & ui::AUTH_OWE) return 7;
    if (a & ui::AUTH_WPA3) return (a & ui::AUTH_WPA2) && (a & (ui::AUTH_PSK | ui::AUTH_EAP)) ? 6 : 5;
    if (a & ui::AUTH_WPA2) return 4;
    if (a & ui::AUTH_WPA) return 3;
    if (a & ui::AUTH_WEP) return 2;
    if ((a & (ui::AUTH_ESS | ui::AUTH_IBSS)) && !(a & ui::AUTH_PRIVACY)) return 1;
    return 0;
}

} // namespace sigilcluster
