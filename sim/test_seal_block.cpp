// Host test for ui/v2/seal_block.* -- the Grimoire seal drawn into any square rect from the Scan scene.
// Seeking with no nodes, live sigils, a 13th node taking no slot, strips equal whole, nothing outside the rect,
// inks, the clock wrap, and golden hashes. Built with ASan/UBSan.
// With SEAL_PNG_DIR set, the golden frames are also written there as PNGs (2x) in the GRIMOIRE colours.
#include "../ui/v2/seal_block.h"
#include "png_writer.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
using v2theme::Rect16;

static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

constexpr int W = 480, H = 320, STRIP = 16;
constexpr uint16_t SENTINEL = 0xF81F;
using Fb = std::vector<uint16_t>;

// Distinct test inks (none is a lerp of two others).
static v2seal::Inks testInks() {
    v2seal::Inks k;
    k.ground = 0x0841; k.bone = 0xC5D2; k.ember = 0xE205; k.blood = 0xB0C5; k.ash = 0x4A28; k.violet = 0x3010;
    return k;
}
// The GRIMOIRE colours for the owner's PNGs (ash and violet as the T-Display coordinator's GRIMOIRE palette).
static constexpr uint16_t rgb(int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }
static v2seal::Inks grimoireInks() {
    v2seal::Inks k;
    k.ground = rgb(0x03, 0x02, 0x03); k.bone = rgb(0xC9, 0xB8, 0x97); k.ember = rgb(0xE0, 0x41, 0x2A);
    k.blood = rgb(0xB8, 0x18, 0x2A); k.ash = rgb(0x4A, 0x3F, 0x38); k.violet = rgb(0x3A, 0x1F, 0x52);
    return k;
}

// A scene with n node rows (ids 1..n, or the given ids), all live, the same age.
struct Scene {
    scanr::ScanScene sc;
    scanr::SealNode rows[16];
    scanr::FieldBlip blips[64];
    void nodes(int n, const int* ids = nullptr, uint32_t ageS = 2) {
        for (int i = 0; i < n; ++i) {
            const int id = ids ? ids[i] : i + 1;
            rows[i] = scanr::SealNode{{0x10, 0x20, (uint8_t)id}, true, ageS};
        }
        sc.sealNodes = rows; sc.nSealNodes = n;
    }
    void contacts(int n, uint32_t now) {
        for (int i = 0; i < n; ++i) blips[i] = scanr::FieldBlip{(uint16_t)(i * 37 % 360), (uint8_t)(20 + i % 70), 0, now - 500};
        sc.blips = blips; sc.nBlips = n; sc.now = now;
    }
};

static Fb drawWhole(const Rect16& r, const seal::State& st, const v2seal::Inks& k, uint16_t fill = SENTINEL) {
    Fb fb((size_t)W * H, fill);
    scanr::S s(fb.data(), W, 0, H);
    v2seal::draw(s, r, st, k);
    return fb;
}
static Fb drawStrips(const Rect16& r, const seal::State& st, const v2seal::Inks& k, uint16_t fill = SENTINEL) {
    Fb fb((size_t)W * H, fill);
    for (int y = 0; y < H; y += STRIP) {
        scanr::S s(fb.data() + (size_t)y * W, W, y, STRIP);
        v2seal::draw(s, r, st, k);
    }
    return fb;
}
static uint32_t fnv(const Fb& fb) {
    uint32_t h = 2166136261u;
    for (uint16_t p : fb) { h = (h ^ (p & 0xFF)) * 16777619u; h = (h ^ (p >> 8)) * 16777619u; }
    return h;
}

// Run the feed for `frames` frames 66 ms apart, from `t0`.
static uint32_t run(v2seal::Feed& f, seal::State& st, Scene& s, int frames, uint32_t t0 = 1000) {
    uint32_t now = t0;
    for (int i = 0; i < frames; ++i, now += 66) { s.sc.now = now; v2seal::feed(f, st, s.sc, now); }
    return now - 66;
}

// A sigil's interior (inside its outline): "lit" when it holds an ink other than ash, violet or ground; "quiet" when it
// holds ash and nothing lit.
enum SigilInk { S_NONE, S_QUIET, S_LIT };
static SigilInk sigilInk(const Fb& fb, const Rect16& r, int k, const v2seal::Inks& ink) {
    int x, y, rs;
    v2seal::sigilAt(r, k, x, y, rs);
    bool ash = false, lit = false;
    for (int dy = -rs + 2; dy <= rs - 2; ++dy)
        for (int dx = -rs + 2; dx <= rs - 2; ++dx) {
            if (dx * dx + dy * dy > (rs - 2) * (rs - 2)) continue;
            const uint16_t p = fb[(size_t)(y + dy) * W + (x + dx)];
            if (p == ink.ash) ash = true;
            else if (p != ink.violet && p != ink.ground) lit = true;
        }
    return lit ? S_LIT : ash ? S_QUIET : S_NONE;
}
static void countSigils(const Fb& fb, const Rect16& r, const v2seal::Inks& k, int& lit, int& quiet) {
    lit = quiet = 0;
    for (int i = 0; i < cview::MAX_NODES; ++i) {
        const SigilInk s = sigilInk(fb, r, i, k);
        if (s == S_LIT) ++lit; else if (s == S_QUIET) ++quiet;
    }
}

static const Rect16 R208{20, 40, 208, 208};

static void seal_seeking_with_no_feed() {
    printf("seal_seeking_with_no_feed\n");
    const v2seal::Inks k = testInks();
    Scene s; v2seal::Feed f; seal::State st;
    run(f, st, s, 10);
    expect(st.seeking, "an empty scene leaves the seal seeking");
    const Fb fb = drawWhole(R208, st, k);
    bool inside = true, bad = false, ash = false;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const uint16_t p = fb[(size_t)y * W + x];
            const bool in = x >= R208.x && x < R208.x + R208.w && y >= R208.y && y < R208.y + R208.h;
            if (!in) { if (p != SENTINEL) inside = false; continue; }
            if (p == k.ash) ash = true;
            if (p == k.ember || p == k.blood || (p != k.ash && p != k.bone && p != k.ground && p != k.violet)) bad = true;
        }
    expect(inside, "nothing drawn outside the rect");
    expect(!bad, "no ember, blood or blended pixel while seeking (ash, bone, ground, violet only)");
    expect(ash, "the seeking seal is drawn in ash");
}

static void seal_lights_live_nodes() {
    printf("seal_lights_live_nodes\n");
    const v2seal::Inks k = testInks();
    Scene s; s.nodes(5); v2seal::Feed f; seal::State st;
    run(f, st, s, 10);
    expect(!st.seeking && st.liveN == 5, "five live nodes, assigned");
    const Fb fb = drawWhole(R208, st, k);
    int lit, quiet; countSigils(fb, R208, k, lit, quiet);
    expect(lit == 5, "5 sigils lit (" + std::to_string(lit) + ")");
    expect(quiet == 7, "7 sigils quiet in ash (" + std::to_string(quiet) + ")");
}

static void seal_fresh_report_flares() {
    printf("seal_fresh_report_flares\n");
    Scene s; s.nodes(3, nullptr, 9); v2seal::Feed f; seal::State st;
    uint32_t now = run(f, st, s, 5);
    expect(st.flare[0] == 0, "no flare while the age only grows");
    s.rows[0].ageS = 0;   // node 1 reported
    now += 66; s.sc.now = now; v2seal::feed(f, st, s.sc, now);
    expect(st.flare[0] > 0 && st.flare[1] == 0, "an age that drops back is a fresh report: that sigil flares");
}

static void seal_thirteen_nodes_keep_twelve_slots() {
    printf("seal_thirteen_nodes_keep_twelve_slots\n");
    const v2seal::Inks k = testInks();
    Scene s; s.nodes(13); v2seal::Feed f; seal::State st;
    run(f, st, s, 6);
    const Fb a = drawWhole(R208, st, k);
    int lit, quiet; countSigils(a, R208, k, lit, quiet);
    expect(lit == 12, "13 live rows: 12 lit sigils (" + std::to_string(lit) + ")");
    expect(st.liveN == 12, "the 13th row takes no slot");
    uint8_t macs[cview::MAX_NODES][6];
    memcpy(macs, st.mac, sizeof macs);
    int slot3 = -1;
    for (int i = 0; i < cview::MAX_NODES; ++i) if (macs[i][5] == 3) slot3 = i;
    expect(slot3 >= 0, "node 3 holds a slot");
    // Node 3 drops out and node 14 appears.
    const int ids[13] = {1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14};
    s.nodes(13, ids);
    run(f, st, s, 3, 2000);
    bool kept = true;
    for (int i = 0; i < cview::MAX_NODES; ++i) if (i != slot3 && memcmp(macs[i], st.mac[i], 6) != 0) kept = false;
    expect(kept, "the other 11 keep their slots");
    expect(st.present[slot3] && st.mac[slot3][5] != 3, "node 3's slot is taken by a waiting node");
    const Fb b = drawWhole(R208, st, k);
    bool same = true;
    for (int i = 0; i < cview::MAX_NODES; ++i) if (i != slot3 && sigilInk(a, R208, i, k) != sigilInk(b, R208, i, k)) same = false;
    expect(same, "the other 11 sigils keep their ink");
    countSigils(b, R208, k, lit, quiet);
    expect(lit == 12, "12 lit again (" + std::to_string(lit) + ")");
}

static seal::State busyState(int nodes, int contacts, int frames = 40) {
    Scene s; s.nodes(nodes); s.contacts(contacts, 1000);
    v2seal::Feed f; seal::State st;
    run(f, st, s, frames);
    return st;
}

static void seal_strips_equal_whole() {
    printf("seal_strips_equal_whole\n");
    const v2seal::Inks k = testInks();
    for (int n : {0, 5, 12}) {
        const seal::State st = busyState(n, 25);
        const Rect16 r{37, 50, 250, 250};
        expect(drawWhole(r, st, k) == drawStrips(r, st, k), std::to_string(n) + " nodes: 16-row strips equal the whole frame");
    }
}

// The board also composes column regions (a strip window [lo,hi)) and short strips: the seal's span and early-exit
// drawing (rings as spans, segments walked only through the strip) must give the whole frame's pixels there too.
static void seal_windows_equal_whole() {
    printf("seal_windows_equal_whole\n");
    const v2seal::Inks k = testInks();
    for (int n : {0, 5, 12}) {
        const seal::State st = busyState(n, 25);
        for (const Rect16 r : {Rect16{37, 50, 250, 250}, Rect16{144, 57, 192, 192}, Rect16{0, 0, 121, 121}}) {
            const Fb whole = drawWhole(r, st, k);
            Fb fb((size_t)W * H, SENTINEL);
            const int cut[4] = {0, r.x + r.w / 3, r.x + 2 * r.w / 3 + 1, W};
            for (int strip : {16, 7}) {
                std::fill(fb.begin(), fb.end(), SENTINEL);
                for (int y = 0; y < H; y += strip) {
                    const int h = y + strip > H ? H - y : strip;
                    for (int c = 0; c < 3; ++c) {
                        const int lo = cut[c], hi = cut[c + 1];
                        std::vector<uint16_t> buf((size_t)(hi - lo) * h, SENTINEL);
                        scanr::S s(buf.data(), W, y, h, lo, hi);
                        v2seal::draw(s, r, st, k);
                        for (int yy = 0; yy < h; ++yy) memcpy(&fb[(size_t)(y + yy) * W + lo], &buf[(size_t)yy * (hi - lo)], (size_t)(hi - lo) * 2);
                    }
                }
                char m[112]; snprintf(m, sizeof m, "%d nodes, rect side %d, %d-row strips in 3 column regions equal the whole frame", n, r.w, strip);
                expect(fb == whole, m);
            }
        }
    }
}

static void seal_stays_in_rect() {
    printf("seal_stays_in_rect\n");
    const v2seal::Inks k = testInks();
    const seal::State st = busyState(12, 40);
    for (const Rect16 r : {Rect16{280, 116, 200, 204}, Rect16{0, 0, 120, 120}, Rect16{180, 20, 300, 300}}) {
        const Fb fb = drawStrips(r, st, k);
        bool ok = true, drew = false;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const bool in = x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
                const uint16_t p = fb[(size_t)y * W + x];
                if (!in && p != SENTINEL) ok = false;
                if (in && p != SENTINEL) drew = true;
            }
        char m[96]; snprintf(m, sizeof m, "rect [%d,%d,%d,%d]: every pixel outside is the sentinel", r.x, r.y, r.w, r.h);
        expect(ok && drew, m);
    }
}

static void seal_inks_follow_the_block() {
    printf("seal_inks_follow_the_block\n");
    const seal::State st = busyState(5, 30);
    v2seal::Inks k = testInks();
    const uint32_t h0 = fnv(drawWhole(R208, st, k));
    expect(fnv(drawWhole(R208, st, k)) == h0, "the same inks give the same hash");
    k.ember = 0x07E0;
    expect(fnv(drawWhole(R208, st, k)) != h0, "a new ember ink changes pixels");
    k = testInks(); k.violet = 0x001F;
    expect(fnv(drawWhole(R208, st, k)) != h0, "a new violet ink changes pixels");
}

static void seal_clock_wrap_no_jump() {
    printf("seal_clock_wrap_no_jump\n");
    Scene s; s.nodes(5);
    v2seal::Feed fa, fb; seal::State a, b;
    s.sc.now = 0xFFFFFF00u; v2seal::feed(fa, a, s.sc, 0xFFFFFF00u);
    s.sc.now = 0x00000040u; v2seal::feed(fa, a, s.sc, 0x00000040u);
    s.sc.now = 5000; v2seal::feed(fb, b, s.sc, 5000);
    s.sc.now = 5000 + 0x140; v2seal::feed(fb, b, s.sc, 5000 + 0x140);
    expect(a.rotOuter == b.rotOuter && a.rotOuter != 0, "rotOuter advances by the 0x140 ms step only (" + std::to_string(a.rotOuter) + ")");
    expect(a.rotInner == b.rotInner, "rotInner too");
}

static void seal_activity_curve() {
    printf("seal_activity_curve\n");
    Scene s;
    s.contacts(0, 50000);
    expect(v2seal::activity(s.sc) == 0, "no contacts: 0");
    s.contacts(40, 50000);
    expect(v2seal::activity(s.sc) == 255, "40 contacts: 255");
    s.contacts(10, 50000);
    const int a10 = v2seal::activity(s.sc);
    expect(a10 >= 125 && a10 <= 130, "10 contacts: about half (sqrt curve) (" + std::to_string(a10) + ")");
    for (int i = 0; i < 10; ++i) s.blips[i].lastSeen = 50000 - 10000;   // 10 s old: not counted
    expect(v2seal::activity(s.sc) == 0, "contacts 10 s old do not count");
    s.contacts(10, 100);   // lastSeen wraps below 0
    expect(v2seal::activity(s.sc) == a10, "a wrapped clock counts the same");
}

static void writePng(const char* dir, const char* name, const Rect16& r, const seal::State& st) {
    const Fb fb = drawWhole(r, st, grimoireInks(), 0);
    std::vector<uint16_t> crop((size_t)r.w * r.h);
    for (int y = 0; y < r.h; ++y) memcpy(&crop[(size_t)y * r.w], &fb[(size_t)(r.y + y) * W + r.x], (size_t)r.w * 2);
    const std::string p = std::string(dir) + "/" + name;
    expect(png::write(p.c_str(), crop.data(), r.w, r.h, 2), std::string("wrote ") + p);
}

static void seal_golden() {
    printf("seal_golden\n");
    const v2seal::Inks k = testInks();
    const seal::State seek = busyState(0, 0, 20), five = busyState(5, 12), full = busyState(12, 40);
    expect(full.finalForm, "12 live: final form");
    const uint32_t h[3] = {fnv(drawWhole(R208, seek, k)), fnv(drawWhole(R208, five, k)), fnv(drawWhole(R208, full, k))};
    static const uint32_t want[3] = {0xa5d871cau, 0xa842fe79u, 0xf7115da5u};
    const char* names[3] = {"seeking", "5 live", "12 live (final form)"};
    for (int i = 0; i < 3; ++i) {
        char m[96]; snprintf(m, sizeof m, "side 208 %s: hash %08x", names[i], h[i]);
        expect(h[i] == want[i], m);
    }
    if (const char* dir = getenv("SEAL_PNG_DIR")) {
        writePng(dir, "seal-block-seeking.png", R208, seek);
        writePng(dir, "seal-block-5live.png", R208, five);
        writePng(dir, "seal-block-12live.png", R208, full);
        writePng(dir, "seal-block-120.png", Rect16{0, 0, 120, 120}, five);
        writePng(dir, "seal-block-300.png", Rect16{0, 0, 300, 300}, full);
    }
}

int main() {
    seal_seeking_with_no_feed();
    seal_lights_live_nodes();
    seal_fresh_report_flares();
    seal_thirteen_nodes_keep_twelve_slots();
    seal_strips_equal_whole();
    seal_windows_equal_whole();
    seal_stays_in_rect();
    seal_inks_follow_the_block();
    seal_clock_wrap_no_jump();
    seal_activity_curve();
    seal_golden();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
