// A node's side of a Sigil cluster, as a pure state machine: the firmware (sigil_run.cpp)
// feeds it the frames it hears and asks it, every loop, what to do with the radio. It never
// touches the radio itself, so it is host-tested (sim/test_sigil_node.cpp) with time passed in.
//
// The rhythm is the Sigil node's (spec: docs/superpowers/specs/2026-12-11-sigil-node-mode-design.md,
// from sigil-sense cluster.c:25-31, :349, :380-416):
//   SEEKING   sweep 6, 1, 11, broadcasting SEEK every 700 ms, until a core sends ASSIGN;
//   SCANNING  hop the assigned channels at the assigned dwell for 2000 ms, capturing;
//   HOME      go to the core's home channel, deliver the captures and a heartbeat, and
//             listen 180 ms; then scan again, or seek again if the core has been silent
//             for 12000 ms. A STOP from the core also sends the node back to seeking.
// Once paired the node answers only to its own core: another core's frames are ignored.
// Every time comparison is an unsigned difference, so millis() wrapping is harmless.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "sigil_cluster.h"

namespace sigilnode {

constexpr uint8_t HOME_DEFAULT = 6;
constexpr uint8_t DISCOVER[3] = {6, 1, 11};
constexpr uint32_t SEEK_MS = 700, WINDOW_MS = 2000, HOME_MS = 180, TIMEOUT_MS = 12000;
constexpr uint16_t DWELL_DEFAULT = 300;

enum class Phase : uint8_t { Seeking, Scanning, Home };

struct Node {
    Phase phase;
    bool paired;
    uint8_t coreMac[6];
    uint8_t homeCh;
    sigilcluster::Assign assign;
    uint32_t phaseAt, coreSeenAt, seekAt, hopAt;
    uint8_t discIdx, hopIdx;
    bool parkPending;   // park on the current scan channel at the next tick
};

// What the firmware should do this tick.
struct Step {
    uint8_t park;       // channel to park on now; 0 = stay
    bool sendSeek;      // broadcast a SEEK
    bool checkIn;       // send the queued DATA batches, then a HEARTBEAT, to the core
    bool listening;     // captures may be queued (only while scanning)
};

// A channel the radio can be parked on: 2.4 GHz 1-14, or 5 GHz 36-177.
inline bool validChan(uint8_t ch) { return (ch >= 1 && ch <= 14) || (ch >= 36 && ch <= 177); }

inline void toSeeking(Node& n, uint32_t now) {
    n.phase = Phase::Seeking;
    n.paired = false;
    n.discIdx = 0;              // start the sweep on 6, the usual home channel
    n.seekAt = now - SEEK_MS;   // seek at the next tick
    n.parkPending = false;
}

inline void begin(Node& n, uint32_t now) {
    memset(&n, 0, sizeof n);
    n.homeCh = HOME_DEFAULT;
    toSeeking(n, now);
}

// Keeps the core's assignment, minus anything that would park the radio somewhere invalid.
inline void takeAssign(Node& n, const sigilcluster::Assign& a) {
    if (a.homeCh >= 1 && a.homeCh <= 14) n.homeCh = a.homeCh;
    sigilcluster::Assign s = a;
    s.homeCh = n.homeCh;
    s.nch = 0;
    for (int i = 0; i < a.nch; i++)
        if (validChan(a.chans[i])) s.chans[s.nch++] = a.chans[i];
    if (s.nch == 0) { s.nch = 1; s.chans[0] = n.homeCh; }
    if (s.dwellMs == 0) s.dwellMs = DWELL_DEFAULT;
    n.assign = s;
    n.hopIdx = 0;
}

inline void onFrame(Node& n, const uint8_t src[6], const uint8_t* buf, int len, uint32_t now) {
    const bool fromCore = n.paired && !memcmp(src, n.coreMac, 6);
    if (n.paired && !fromCore) return;   // not our core
    switch (sigilcluster::frameType(buf, len)) {
    case sigilcluster::ASSIGN: {
        sigilcluster::Assign a;
        if (!sigilcluster::decAssign(buf, len, a)) return;
        takeAssign(n, a);
        memcpy(n.coreMac, src, 6);
        n.coreSeenAt = now;
        if (!n.paired) {
            n.paired = true;
            n.phase = Phase::Scanning;
            n.phaseAt = now;
            n.hopAt = now;
        }
        n.parkPending = n.phase == Phase::Scanning;
        break;
    }
    case sigilcluster::BEACON: {
        uint32_t id; uint8_t home, count;
        if (!sigilcluster::decBeacon(buf, len, id, home, count)) return;
        if (home >= 1 && home <= 14) n.homeCh = home;
        if (fromCore) n.coreSeenAt = now;
        break;
    }
    case sigilcluster::DATA_ACK: {
        uint16_t seq;
        if (fromCore && sigilcluster::decDataAck(buf, len, seq)) n.coreSeenAt = now;
        break;
    }
    case sigilcluster::STOP:
        if (fromCore && sigilcluster::isStop(buf, len)) toSeeking(n, now);
        break;
    default:
        break;
    }
}

inline Step tick(Node& n, uint32_t now) {
    Step s{};
    switch (n.phase) {
    case Phase::Seeking:
        if (now - n.seekAt >= SEEK_MS) {
            n.seekAt = now;
            s.park = DISCOVER[n.discIdx++ % 3];
            s.sendSeek = true;
        }
        break;
    case Phase::Scanning:
        if (n.parkPending) {
            n.parkPending = false;
            n.hopAt = now;
            s.park = n.assign.chans[n.hopIdx % n.assign.nch];
        } else if (n.assign.nch > 1 && now - n.hopAt >= n.assign.dwellMs) {
            n.hopIdx = (uint8_t)((n.hopIdx + 1) % n.assign.nch);
            n.hopAt = now;
            s.park = n.assign.chans[n.hopIdx];
        }
        if (now - n.phaseAt >= WINDOW_MS) {
            n.phase = Phase::Home;
            n.phaseAt = now;
            s.park = n.homeCh;
            s.checkIn = true;
        }
        break;
    case Phase::Home:
        if (now - n.phaseAt >= HOME_MS) {
            if (now - n.coreSeenAt > TIMEOUT_MS) {
                toSeeking(n, now);
                return tick(n, now);   // start seeking in this same tick
            }
            n.phase = Phase::Scanning;
            n.phaseAt = now;
            n.hopIdx = (uint8_t)((n.hopIdx + 1) % n.assign.nch);   // pick up the sweep where it left off
            n.parkPending = false;
            n.hopAt = now;
            s.park = n.assign.chans[n.hopIdx];
        }
        break;
    }
    s.listening = n.phase == Phase::Scanning;
    return s;
}

// The network name from a beacon or probe response (`f` is the whole frame, `sigLen` its
// length including the 4-byte FCS), when its body opens with the SSID element. Up to 32
// bytes, non-printable bytes shown as '.'. A hidden network's name, empty or all zero bytes,
// leaves nameLen 0, so it never replaces a name already learned (and the core stores it
// empty, as Sigil's own nodes do).
inline void takeSsid(const uint8_t* f, int sigLen, sigilcluster::Rec& r) {
    r.nameLen = 0;
    if (sigLen < 38 || f[36] != 0) return;
    const int declared = f[37];
    if (38 + declared > sigLen) return;
    const int n = declared > sigilcluster::MAX_NAME ? sigilcluster::MAX_NAME : declared;
    bool allZero = true;
    for (int k = 0; k < n; k++) {
        const uint8_t c = f[38 + k];
        if (c) allZero = false;
        r.name[k] = (c >= 32 && c < 127) ? (char)c : '.';
    }
    if (!allZero) r.nameLen = (uint8_t)n;
}

// The short name a Sigil core shows for a board: the last two MAC bytes as upper-case hex.
inline void shortId(const uint8_t mac[6], char out[5]) { snprintf(out, 5, "%02X%02X", mac[4], mac[5]); }

// One queued row per BSSID: a repeat refreshes signal, channel and security, and keeps a
// name already learned when the repeat is hidden. False (and the row dropped) when full.
template <int N> bool queuePut(sigilcluster::Rec (&rows)[N], int& count, const sigilcluster::Rec& r) {
    for (int i = 0; i < count; i++) {
        if (memcmp(rows[i].mac, r.mac, 6)) continue;
        sigilcluster::Rec next = r;
        if (!next.nameLen && rows[i].nameLen) {
            next.nameLen = rows[i].nameLen;
            memcpy(next.name, rows[i].name, sizeof next.name);
        }
        rows[i] = next;
        return true;
    }
    if (count >= N) return false;
    rows[count++] = r;
    return true;
}

} // namespace sigilnode
