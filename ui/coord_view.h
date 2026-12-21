// Coordinator screen model: a plain snapshot of the cluster, stable node slots, a sighting history and an
// activity level. Header-only and Arduino-free so the host tests (and the drawing code) can use it.
// All time maths uses unsigned differences, so a millis() wrap is harmless.
#pragma once
#include <cstdint>
#include <cstring>

namespace cview {

constexpr int SCR_W = 320, SCR_H = 170, MAX_NODES = 12, HIST_N = 30;

struct NodeView {
    uint8_t slot;
    uint8_t mac[6];
    uint8_t nChan;
    uint8_t chans[10];
    bool live;
    uint32_t sinceReportMs;
    uint32_t reports;
    uint8_t lossPct;
};

struct CoordView {
    bool assigned, linked;
    uint8_t clusterId, reportChan, collectChan;
    uint32_t sinceSeekMs, sinceAssignMs, sinceDeliveryMs;
    uint32_t folded, relayed, dropped, txQueued, txOk, txFail;
    uint8_t lossPct;
    uint8_t nNodes, nKnown;  // nKnown: every node seen; nNodes: rows filled (at most MAX_NODES)
    NodeView nodes[MAX_NODES];
    int8_t batteryPct;       // -1 when absent
    bool charging;
};

// lost * 100 / (reports + lost); 0 when both are 0.
inline uint8_t lossPct(uint32_t reports, uint32_t lost) {
    const uint64_t tot = (uint64_t)reports + lost;
    if (tot == 0) return 0;
    return (uint8_t)((uint64_t)lost * 100 / tot);
}

// Keeps each node in the same row: a MAC keeps its slot until that slot is dead and another MAC needs it.
class SlotMap {
public:
    int slotFor(const uint8_t mac[6], bool live) {
        for (int i = 0; i < MAX_NODES; ++i)
            if (used_[i] && memcmp(mac_[i], mac, 6) == 0) { live_[i] = live; return i; }
        int pick = -1;
        for (int i = 0; i < MAX_NODES && pick < 0; ++i) if (!used_[i]) pick = i;
        for (int i = 0; i < MAX_NODES && pick < 0; ++i) if (!live_[i]) pick = i;
        if (pick < 0) return -1;
        used_[pick] = true;
        live_[pick] = live;
        memcpy(mac_[pick], mac, 6);
        return pick;
    }
private:
    uint8_t mac_[MAX_NODES][6] = {};
    bool used_[MAX_NODES] = {};
    bool live_[MAX_NODES] = {};
};

// New sightings per minute, 30 buckets, oldest first. The bucket still filling counts as the last one.
class History {
public:
    void feed(uint32_t folded, uint32_t nowMs) {
        if (!started_) {
            started_ = true; last_ = folded; start_ = nowMs; n_ = 1; h_[0] = 0;
            return;
        }
        const uint32_t steps = (nowMs - start_) / 60000u;
        if (steps) {
            start_ += steps * 60000u;
            const uint32_t push = steps < (uint32_t)HIST_N ? steps : (uint32_t)HIST_N;
            for (uint32_t i = 0; i < push; ++i) {
                if (n_ == HIST_N) memmove(h_, h_ + 1, sizeof(h_[0]) * (HIST_N - 1));
                else ++n_;
                h_[n_ - 1] = 0;
            }
        }
        const uint32_t d = folded >= last_ ? folded - last_ : 0;
        last_ = folded;
        const uint32_t v = (uint32_t)h_[n_ - 1] + d;
        h_[n_ - 1] = v > 65535u ? 65535u : (uint16_t)v;
    }
    int count() const { return n_; }
    uint16_t at(int i) const { return (i >= 0 && i < n_) ? h_[i] : 0; }
    uint16_t peak() const {
        uint16_t p = 0;
        for (int i = 0; i < n_; ++i) if (h_[i] > p) p = h_[i];
        return p;
    }
private:
    uint16_t h_[HIST_N] = {};
    int n_ = 0;
    bool started_ = false;
    uint32_t last_ = 0, start_ = 0;
};

// 0..255 "how busy": +8 per new sighting, half-life 4 s. Level kept in 1/256 steps.
class Activity {
public:
    void feed(uint32_t folded, uint32_t nowMs) {
        if (!started_) { started_ = true; last_ = folded; ms_ = nowMs; return; }
        uint32_t dt = nowMs - ms_;
        ms_ = nowMs;
        const uint32_t whole = dt / HALF_MS;
        const uint32_t rem = dt % HALF_MS;
        lvl_ = whole >= 24 ? 0 : (lvl_ >> whole);
        lvl_ -= (uint32_t)((uint64_t)(lvl_ / 2) * rem / HALF_MS);  // linear between L and L/2
        const uint32_t d = folded >= last_ ? folded - last_ : 0;
        last_ = folded;
        uint64_t v = (uint64_t)lvl_ + (uint64_t)d * 8u * 256u;
        if (v > 255u * 256u) v = 255u * 256u;
        lvl_ = (uint32_t)v;
    }
    uint8_t level() const { return (uint8_t)(lvl_ >> 8); }
private:
    static constexpr uint32_t HALF_MS = 4000;
    bool started_ = false;
    uint32_t last_ = 0, ms_ = 0, lvl_ = 0;
};

}  // namespace cview
