// Host tests for the dedup table's probe (device/dedup.h): the lookup/insert
// that cap::insert and the BLE scan callback run with interrupts off.
//
// The field failure this pins: at a full table every frame from an unknown AP
// probed all 8192 slots, ran the evil-twin pass over all 8192 again, and then
// overwrote an unrelated AP's slot. Now a full (or nearly full) table answers
// FULL after a bounded probe, touches nothing, and skips the evil-twin pass.
#include "../device/dedup.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

static int fails = 0;
static void check(const char* what, bool ok) {
    printf(ok ? "  ok   %s\n" : "  FAIL %s\n", what);
    if (!ok) fails++;
}

// A miniature of capture's table: used flags plus a key per slot.
template <int N>
struct Tbl {
    bool     used[N];
    uint32_t key[N];
    uint32_t nUsed = 0;
    uint32_t maxProbe = 0;
    Tbl() { memset(used, 0, sizeof used); memset(key, 0, sizeof key); }

    dedup::Hit find(uint32_t k, uint32_t hash, uint32_t limit) {
        return dedup::find(hash, (uint32_t)N, nUsed, limit, maxProbe,
                           [&](uint32_t i) { return used[i]; },
                           [&](uint32_t i) { return key[i] == k; });
    }
    // What cap::insert does with the answer: claim the slot only on INSERT.
    dedup::Hit put(uint32_t k, uint32_t hash, uint32_t limit) {
        const dedup::Hit h = find(k, hash, limit);
        if (h.kind == dedup::INSERT) {
            used[h.slot] = true; key[h.slot] = k; nUsed++;
            dedup::noteInsert(maxProbe, h);
        }
        return h;
    }
};

static uint32_t mix(uint32_t x) {            // any decent spread will do
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}

// The probe as it was before this change, for the "same slots" check.
template <int N>
static int oldProbe(const Tbl<N>& t, uint32_t k, uint32_t hash) {
    const int home = (int)(hash % N);
    for (int p = 0; p < N; p++) {
        const int i = (home + p) % N;
        if (!t.used[i]) return i;
        if (t.key[i] == k) return i;
    }
    return home;
}

int main() {
    printf("insert limit:\n");
    check("15/16 of 64 is 60",            dedup::insertLimit(64) == 60);
    check("15/16 of 32768 is 30720",      dedup::insertLimit(32768) == 30720);

    printf("normal load, same slots as the old probe:\n");
    {
        static Tbl<1024> t;
        bool same = true;
        for (uint32_t k = 1; k <= 600; k++) {
            const int want = oldProbe(t, k, mix(k));
            const dedup::Hit h = t.put(k, mix(k), dedup::insertLimit(1024));
            if (h.kind != dedup::INSERT || h.slot != want) same = false;
        }
        check("600 new keys land where the old probe put them", same);
        bool found = true;
        for (uint32_t k = 1; k <= 600; k++) {
            const dedup::Hit h = t.find(k, mix(k), dedup::insertLimit(1024));
            if (h.kind != dedup::FOUND || t.key[h.slot] != k) found = false;
        }
        check("every known key is FOUND in its own slot", found);
    }

    printf("table at the insert limit:\n");
    {
        static Tbl<64> t;
        const uint32_t lim = dedup::insertLimit(64);
        for (uint32_t k = 1; t.nUsed < lim && k < 100000; k++) t.put(k, mix(k), lim);
        check("filled to the limit", t.nUsed == lim);

        Tbl<64> before = t;
        const dedup::Hit h = t.put(999999, mix(999999), lim);
        check("an unknown key answers FULL",             h.kind == dedup::FULL);
        check("FULL names no slot",                      h.slot < 0);
        check("every slot is byte-identical after FULL",
              !memcmp(before.used, t.used, sizeof t.used) &&
              !memcmp(before.key, t.key, sizeof t.key) && before.nUsed == t.nUsed);
        check("unknown key probes at most maxProbe + 1", h.probes <= t.maxProbe + 1);

        bool found = true;
        for (uint32_t i = 0; i < 64; i++) {
            if (!t.used[i]) continue;
            const uint32_t k = t.key[i];
            const dedup::Hit f = t.find(k, mix(k), lim);
            if (f.kind != dedup::FOUND || f.slot != (int)i) found = false;
        }
        check("known keys are still FOUND at the limit", found);
    }

    printf("completely full table:\n");
    {
        static Tbl<64> t;
        for (uint32_t k = 1; t.nUsed < 64 && k < 100000; k++) t.put(k, mix(k), 64);   // limit = all
        check("all 64 slots used", t.nUsed == 64);
        const dedup::Hit h = t.put(424242, mix(424242), 64);
        check("unknown key in a full table is FULL, not an overwrite", h.kind == dedup::FULL);
        check("and stops within the table", h.probes <= 64);
        const dedup::Hit f = t.find(t.key[17], mix(t.key[17]), 64);
        check("a known key in a full table is FOUND", f.kind == dedup::FOUND && f.slot == 17);
    }

    printf("probe bound (crowded table only):\n");
    {
        // Every key hashes to slot 0: one cluster that grows past PROBE_LIMIT.
        // Below the crowd limit a long chain still inserts (a cluster must not
        // make a target AP invisible); it is flagged as a long probe.
        static Tbl<2048> t;
        const uint32_t lim = dedup::insertLimit(2048);
        int inserted = 0, longs = 0;
        for (uint32_t k = 1; k <= dedup::PROBE_LIMIT + 10; k++) {
            const dedup::Hit h = t.put(k, 0, lim);
            if (h.kind == dedup::INSERT) inserted++;
            if (dedup::longProbe(h)) longs++;
        }
        check("below the crowd limit every cluster key inserts", inserted == (int)dedup::PROBE_LIMIT + 10);
        check("and the keys past PROBE_LIMIT count as long probes", longs == 10);
        const dedup::Hit f = t.find(dedup::PROBE_LIMIT + 10, 0, lim);
        check("the last key in the cluster is FOUND",   f.kind == dedup::FOUND);

        // Fill the rest with spread keys up to the crowd limit: now the bound applies.
        for (uint32_t k = 100000; t.nUsed < dedup::crowdLimit(2048) && k < 400000; k++)
            t.put(k, mix(k), lim);
        check("table at the crowd limit", t.nUsed == dedup::crowdLimit(2048));
        const dedup::Hit h = t.put(77777, 0, lim);
        check("crowded: a key behind the long cluster is dropped as FULL", h.kind == dedup::FULL);
        check("after at most max(PROBE_LIMIT, maxProbe + 1) probes",
              h.probes <= (t.maxProbe + 1 > dedup::PROBE_LIMIT ? t.maxProbe + 1 : dedup::PROBE_LIMIT));
    }

    printf("deep known keys stay FOUND once crowded:\n");
    {
        // 600 keys share home 0 while the table is sparse, so the last ones
        // sit deeper than PROBE_LIMIT. Then the table crosses the crowd limit.
        static Tbl<2048> t;
        const uint32_t lim = dedup::insertLimit(2048);
        for (uint32_t k = 1; k <= 600; k++) t.put(k, 0, lim);
        check("maxProbe is the true deepest chain (599)", t.maxProbe == 599);
        for (uint32_t k = 100000; t.nUsed < dedup::crowdLimit(2048) + 10 && k < 400000; k++)
            t.put(k, mix(k), lim);
        check("table past the crowd limit", t.nUsed >= dedup::crowdLimit(2048));
        const dedup::Hit deep = t.find(600, 0, lim);
        check("a key at depth 599 > PROBE_LIMIT is still FOUND", deep.kind == dedup::FOUND && deep.probes == 600);
        Tbl<2048>* before = new Tbl<2048>(t);
        const dedup::Hit h = t.put(888888, 0, lim);    // never seen, homed in the cluster
        check("a never-seen key behind it is dropped (FULL)", h.kind == dedup::FULL);
        check("after no more than max(PROBE_LIMIT, maxProbe + 1) probes",
              h.probes <= (dedup::PROBE_LIMIT > t.maxProbe + 1 ? dedup::PROBE_LIMIT : t.maxProbe + 1));
        check("and the drop changed nothing", !memcmp(before->used, t.used, sizeof t.used) &&
              !memcmp(before->key, t.key, sizeof t.key));
        delete before;
        // Inserts refused (at the insert limit): lookups still reach depth 599.
        for (uint32_t k = 500000; t.nUsed < lim && k < 900000; k++) t.put(k, mix(k), lim);
        const dedup::Hit d2 = t.find(600, 0, lim);
        check("at the insert limit the deep key is still FOUND", d2.kind == dedup::FOUND);
        const dedup::Hit nx = t.find(999999, 0, lim);
        check("a never-seen key there stops at maxProbe + 1", nx.kind == dedup::FULL && nx.probes <= t.maxProbe + 1);
    }

    printf("no drop below the crowd limit:\n");
    {
        static Tbl<2048> t;
        const uint32_t lim = dedup::insertLimit(2048);
        int full = 0;
        uint32_t k = 1;
        for (; t.nUsed < dedup::crowdLimit(2048) - 1 && k < 400000; k++)
            if (t.put(k, (k % 3) ? 0 : mix(k), lim).kind == dedup::FULL) full++;  // 2/3 collide
        check("no FULL answer while under 75% full, whatever the collisions", full == 0);
    }

    printf("keyed hash:\n");
    {
        // An attacker precomputes MACs that share one home slot under seed A.
        const uint32_t A = 0x1234ABCDu, B = 0x9E3779B9u, CAP = 2048;
        static uint8_t cl[700][6];
        int n = 0;
        for (uint32_t x = 0; n < 700 && x < 50000000u; x++) {
            const uint8_t m[6] = {0x02, 0x11, (uint8_t)(x >> 24), (uint8_t)(x >> 16),
                                  (uint8_t)(x >> 8), (uint8_t)x};
            if (dedup::hashMac(m, A) % CAP == 0) { memcpy(cl[n], m, 6); n++; }
        }
        check("700 colliding MACs found under seed A", n == 700);
        static int homes[2048];
        memset(homes, 0, sizeof homes);
        int worst = 0;
        for (int i = 0; i < n; i++) {
            const int hm = (int)(dedup::hashMac(cl[i], B) % CAP);
            if (++homes[hm] > worst) worst = homes[hm];
        }
        printf("       largest shared home under seed B: %d of %d\n", worst, n);
        check("under seed B fewer than 5% share a home", worst * 100 < n * 5);

        // And the precomputed cluster against a table keyed with A itself: a
        // target AP is still inserted while the table is mostly empty.
        static Tbl<2048> t;
        const uint32_t lim = dedup::insertLimit(CAP);
        uint32_t longs = 0;
        for (int i = 0; i < n; i++) {
            uint32_t key; memcpy(&key, cl[i] + 2, 4);
            if (dedup::longProbe(t.put(key, dedup::hashMac(cl[i], A), lim))) longs++;
        }
        check("the whole cluster is inserted (table 34% full)", t.nUsed == (uint32_t)n);
        check("the collision indicator counted it", longs == (uint32_t)n - dedup::PROBE_LIMIT);
        const dedup::Hit tgt = t.put(0xFEEDBEEFu, 3, lim);     // home inside the chain
        check("a target AP homed inside the cluster is inserted", tgt.kind == dedup::INSERT);
        const uint8_t one[6] = {1, 2, 3, 4, 5, 6};
        check("the hash depends on the seed", dedup::hashMac(one, A) != dedup::hashMac(one, B));
        check("and is stable for one seed",   dedup::hashMac(one, A) == dedup::hashMac(one, A));
    }

    printf("evil-twin gate:\n");
    {
        dedup::Hit ins{dedup::INSERT, 3, 1}, fnd{dedup::FOUND, 3, 1}, full{dedup::FULL, -1, 9};
        check("a new AP with a name and auth runs the pass", dedup::runTwinPass(ins, "NET", 4));
        check("a known AP does not",                         !dedup::runTwinPass(fnd, "NET", 4));
        check("a dropped AP (FULL) does not",                !dedup::runTwinPass(full, "NET", 4));
        check("no name: no pass",                            !dedup::runTwinPass(ins, "", 4));
        check("null name: no pass",                          !dedup::runTwinPass(ins, nullptr, 4));
        check("no auth: no pass",                            !dedup::runTwinPass(ins, "NET", 0));
        // A node relays a hidden network's zero-filled SSID as one '.' per byte (device/node_main.cpp), so every
        // hidden network of the same length arrived as the same "name" and the city's hidden APs were each
        // other's evil twins (2026-12-21 handheld log: 123 of ~286 ROGUE flags were all-dot names).
        check("an all-dot (hidden, relayed) name: no pass",  !dedup::runTwinPass(ins, "........", 4));
        check("a one-dot name: no pass",                     !dedup::runTwinPass(ins, ".", 4));
        check("twenty dots (a long hidden name, cut at 20): no pass", !dedup::runTwinPass(ins, "....................", 4));
        check("a real name with dots still runs",            dedup::runTwinPass(ins, "Cafe..WiFi", 4));
        check("a name ending in dots still runs",            dedup::runTwinPass(ins, "NET...", 4));
    }

    printf("relayed BSSID check:\n");
    {
        // The same log had a relayed 00:00:00:00:00:00 "optimumwifi" with a garbled auth; as the open hotspot's
        // "twin" it flagged ~79 real optimumwifi APs ROGUE. A node relays addr3 unchecked.
        const uint8_t zero[6] = {0, 0, 0, 0, 0, 0};
        const uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        const uint8_t mcast[6] = {0x01, 0x00, 0x5E, 0x00, 0x00, 0x01};
        const uint8_t real[6] = {0x1C, 0x57, 0x3E, 0xB8, 0x65, 0x20};
        const uint8_t local[6] = {0x46, 0x25, 0x38, 0x20, 0x08, 0x37};   // locally administered: a real virtual BSSID
        check("an all-zero BSSID is refused",   !dedup::bssidOk(zero));
        check("broadcast is refused",           !dedup::bssidOk(bcast));
        check("a group (multicast) address is refused", !dedup::bssidOk(mcast));
        check("a vendor BSSID is kept",         dedup::bssidOk(real));
        check("a locally administered BSSID is kept", dedup::bssidOk(local));
        check("null is refused",                !dedup::bssidOk(nullptr));
    }

    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
