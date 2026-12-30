// Host test: the EM3RITUS living parts (ui/v2/em3.*): marks kept for good, reactions, repainting only what changed equals
// the full picture, strips, clipping, the menu, the alert, a wrapping clock. EM3_PNG_DIR=<dir> also writes pictures.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "../ui/v2/em3.h"
#include "png_writer.h"
using namespace v2em3;
static int fails = 0, runs = 0;
static void expect(bool ok, const char* what) { ++runs; if (!ok) { ++fails; printf("FAIL %s\n", what); } }
constexpr int W = 480, H = 320;
using Fb = std::vector<uint16_t>;

static scanr::SealNode rows[14]; static int nRows = 0;
static scanr::ScanScene scene(uint32_t now) {
    scanr::ScanScene s; s.now = now; s.wifi = 212; s.g5 = 96; s.ble = 141; s.ch = "CH 06"; s.gps.sats = 9; s.gps.valid = true;
    s.sealNodes = rows; s.nSealNodes = nRows; return s;
}
static void nodes(int n, uint32_t age = 1) { nRows = n; for (int i = 0; i < n; ++i) rows[i] = scanr::SealNode{{1, 2, (uint8_t)(i + 1)}, true, age}; }
static void paint(Fb& fb, Part p, const Look& k, const scanr::AlertScene* al, uieng::Rect r, int strip = 16) {   // as the device: strips, columns packed
    for (int y = r.y; y < r.y + r.h; y += strip) {
        const int h = std::min(strip, r.y + r.h - y); std::vector<uint16_t> buf((size_t)r.w * h, 0);
        scanr::S s(buf.data(), W, y, h, r.x, r.x + r.w);
        draw(s, p, k, p == PT_SCAN ? 0 : 4); (void)al; drawMenu(s, k);
        for (int j = 0; j < h; ++j) memcpy(&fb[(size_t)(y + j) * W + r.x], &buf[(size_t)j * r.w], r.w * 2);
    }
}
static Fb full(Part p, const Look& k, const scanr::AlertScene* al = nullptr, int strip = 16) { Fb fb(W * H, 0xDEAD); paint(fb, p, k, al, {0, 0, W, H}, strip); return fb; }
static void tick(State& s, uint32_t& t) { t += TICK_MS; stepScan(s, scene(t), t); }
static long light(const Fb& f) { long t = 0; for (uint16_t c : f) t += (c >> 11) + ((c >> 5) & 63) / 2 + (c & 31); return t; }
static void shot_(const Fb& f, const std::string& n) { if (const char* d = getenv("EM3_PNG_DIR")) png::write((std::string(d) + "/" + n + ".png").c_str(), f.data(), W, H, 1); }

int main() {
    {   // a node keeps its mark through silence, and the thirteenth takes a dead one's
        State s; const uint8_t a[3] = {9, 9, 1}, b[3] = {9, 9, 2};
        const int ka = slotFor(s, a, true), kb = slotFor(s, b, true);
        expect(ka == 0 && kb == 1, "marks: in order of arrival");
        expect(s.slotsChanged, "marks: a new owner is worth saving");
        State r; r.slots = s.slots;
        expect(slotFor(r, b, true) == 1 && !r.slotsChanged, "marks: kept across a restart");
        for (int i = 2; i < 12; ++i) { const uint8_t c[3] = {9, 9, (uint8_t)(i + 1)}; s.live[slotFor(s, c, true)] = true; }
        s.live[0] = s.live[1] = true;
        const uint8_t late[3] = {7, 7, 7};
        expect(slotFor(s, late, true) == -1, "marks: twelve living nodes hold them all");
        s.live[4] = false;
        expect(slotFor(s, late, true) == 4, "marks: the dead one's mark goes to the newcomer");
    }
    {   // the reactions
        State s; nodes(0); uint32_t t = 10000 + INTRO_MS;
        for (int i = 0; i < 60; ++i) tick(s, t);
        const long dark = light(full(PT_SCAN, s.look)); shot_(full(PT_SCAN, s.look), "scan-dark");
        expect(s.look.nodes == 0 && s.look.win[0] == 0, "no nodes: every window dark");
        nodes(1); tick(s, t);
        expect(s.look.win[0] >= 8 && s.look.spark[0] > 0, "a node joins: its window flares gold and a spark leaves");
        for (int i = 0; i < 40; ++i) tick(s, t);
        expect(s.look.win[0] == 1 && s.look.spark[0] == 0 && s.look.sigil == 1, "then it stays lit, with its piece of the sigil");
        nodes(12); for (int i = 0; i < 60; ++i) tick(s, t);
        expect(s.look.nodes == 12 && s.look.sigil == 12, "twelve nodes: the whole sigil");
        const long lit = light(full(PT_SCAN, s.look)); shot_(full(PT_SCAN, s.look), "scan-12");
        expect(lit > dark * 3 / 2, "awake is brighter than asleep");
        nodes(12, 0); tick(s, t);
        expect(s.look.win[3] >= 2 && s.look.win[3] < 8, "a fresh report flares its window green");
        scanr::ScanScene sc = scene(t += TICK_MS); sc.wifi = 215; stepScan(s, sc, t);
        expect(s.look.hot[0] > 0 && s.look.wave > 0, "a find lights its count and runs through the traces");
        nodes(5); for (int i = 0; i < 40; ++i) tick(s, t);
        expect(s.look.nodes == 5 && s.look.win[7] == 0, "a lost node goes dark");
    }
    for (int wrap = 0; wrap < 2; ++wrap) {   // repainting the changed rects is the full picture, tick by tick
        State s; nodes(0); uint32_t t = wrap ? 0xFFFFFFFFu - 4000u : 5000; const uint32_t t0 = t;
        Fb fb; Look was; bool bad = false; long px = 0; int maxR = 0, n = 0;
        for (int i = 0; i < 220; ++i, t += TICK_MS) {
            const int nn = i < 60 ? 0 : std::min(12, (i - 60) / 6); nodes(nn, i % 45 == 0 ? 0 : 1);
            scanr::ScanScene sc = scene(t); sc.wifi += i / 9; sc.ble += i / 20; if (i % 30 > 20) sc.ch = "CH 149";
            stepScan(s, sc, t);
            if (i == 150) openMenu(s, t); if (i == 180) touchMenu(s, 3); if (i == 190) closeMenu(s);
            if (i == 150 || i == 180 || i == 190) stepScan(s, sc, t);
            if (i == 0) { fb = full(PT_SCAN, s.look); was = s.look; continue; }
            uieng::Rect r[2 * MAX_RECTS]; int k = changed(PT_SCAN, was, s.look, r, MAX_RECTS); k += changedMenu(was, s.look, r + k, MAX_RECTS);
            maxR = std::max(maxR, k); if (i > 130 && i < 150) { for (int j = 0; j < k; ++j) px += r[j].w * r[j].h; ++n; }
            for (int j = 0; j < k; ++j) paint(fb, PT_SCAN, s.look, nullptr, r[j]);
            if (!bad && fb != full(PT_SCAN, s.look)) { bad = true; printf("  first difference at step %d (wrap %d, t0 %u)\n", i, wrap, (unsigned)t0); shot_(fb, "bad-inc"); shot_(full(PT_SCAN, s.look), "bad-full"); }
            if (i == 165) shot_(fb, "menu"); if (i == 12) shot_(fb, "intro");
            was = s.look;
        }
        expect(!bad, wrap ? "only what changed equals the full picture (clock wrap)" : "only what changed equals the full picture");
        expect(maxR <= 12, "at most twelve rects a tick (the runner's regions)");
        printf("awake, 12 nodes: %ld px a tick on average\n", n ? px / n : 0);
        expect(n && px / n < 60000, "a quiet tick repaints well under half the screen");
    }
    {   // the colour tables are kept between strips: no field of the look may be missed (the same look drawn after a near one and after a far one)
        Look base; base.nodes = 6; base.act = 2; base.sigil = 6; base.tip = 1; base.wave = 5; base.light = 29; for (int i = 0; i < 6; ++i) base.win[i] = 1;
        Look far; far.nodes = 1; far.act = 4; far.rot = 90; far.smoke = 3;
        uint8_t Look::* const f[] = {&Look::nodes, &Look::act, &Look::rot, &Look::light, &Look::smoke, &Look::wave, &Look::sigil, &Look::tip, &Look::pulse, &Look::hue};
        bool same = true, moved = true;
        for (int i = 0; i < 10 + NODES; ++i) {
            Look v = base; uint8_t& b = i < 10 ? v.*f[i] : v.win[i - 10]; b = b ? b - 1 : 2;
            full(PT_SCAN, far); const Fb want = full(PT_SCAN, v);
            const Fb was = full(PT_SCAN, base), got = full(PT_SCAN, v);
            if (got != want) { same = false; printf("  field %d is stale\n", i); } if (got == was) { moved = false; printf("  field %d draws nothing\n", i); }
        }
        expect(same, "kept tables: never stale"); expect(moved, "kept tables: every field shows");
    }
    {   // the halo and the smoke never move in the same frame
        State m; uint32_t mt = 1000; nodes(12); for (int i = 0; i < 80; ++i) tick(m, mt);
        int both = 0, smoke = 0; for (int i = 0; i < 300; ++i) { const Look a = m.look; tick(m, mt); smoke += a.smoke != m.look.smoke; both += a.smoke != m.look.smoke && a.rot != m.look.rot; }
        expect(smoke > 5 && !both, "smoke and halo take turns");
    }
    {   // the pictures copied to other memory draw the same; no memory is no harm
        Look l; l.nodes = 6; l.act = 3; l.rot = 40; const Fb a = full(PT_SCAN, l);
        useRam([](size_t) -> void* { return nullptr; }); expect(full(PT_SCAN, l) == a, "useRam: no memory");
        static std::vector<std::vector<uint8_t>> own; useRam([](size_t n) -> void* { own.emplace_back(n); return own.back().data(); });
        expect(own.size() == 2 && full(PT_SCAN, l) == a, "useRam: the same picture");
    }
    {   // strips
        State s; nodes(12); uint32_t t = 9000; for (int i = 0; i < 80; ++i) tick(s, t);
        expect(full(PT_SCAN, s.look, nullptr, 16) == full(PT_SCAN, s.look, nullptr, 320), "strips equal the whole frame");
        openMenu(s, t); for (int i = 0; i < 20; ++i) tick(s, t);
        expect(s.look.open == 5 && s.look.pop == 8, "the menu opens all the way");
        expect(full(PT_SCAN, s.look, nullptr, 16) == full(PT_SCAN, s.look, nullptr, 320), "the menu's too");
        touchMenu(s, itemAt(315, 85)); tick(s, t); expect(s.look.pick == 1, "the symbol under the finger lights");
        touchMenu(s, itemAt(240, 160)); tick(s, t); expect(s.look.pick == -1, "and goes out when the finger leaves");
        closeMenu(s); tick(s, t); expect(s.look.open == 0, "closed is closed");
    }
    {   // touch areas: big enough and apart
        bool ok = true; for (int i = 0; i < ITEMS; ++i) { const uieng::Rect a = itemRect(i); ok = ok && a.w >= 44 && a.h >= 44 && a.x >= 0 && a.y >= 0 && a.x + a.w <= W && a.y + a.h <= H;
            for (int j = 0; j < i; ++j) { const uieng::Rect b = itemRect(j); ok = ok && !(a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h); } }
        expect(ok, "eight symbols, 44 px or more, none over another");
        expect(itemScreen(0) == v2theme::C_SCAN && itemScreen(3) == v2theme::C_MESH && itemScreen(7) == v2theme::C_OMENS, "each symbol's screen");
    }
    {   // the Nodes screen
        mshr::MeshNode mn[12]; mshr::MeshScene m; m.rows = mn; m.nRows = 12; State s; uint32_t t = 4000;
        for (int i = 0; i < 12; ++i) { mn[i] = mshr::MeshNode{}; mn[i].id[2] = (uint8_t)(i + 1); mn[i].live = i != 8; mn[i].ageS = 2; mn[i].lossPct = 3; mn[i].diag.assignedCount = 3; mn[i].diag.assignedChannels[0] = 36; mn[i].diag.assignedChannels[1] = 44; mn[i].diag.assignedChannels[2] = 149; }
        stepMesh(s, m, t); Fb fb = full(PT_WEB, s.look); Look was = s.look; bool bad = false;
        for (int i = 0; i < 60; ++i) { mn[i % 12].ageS = i % 5 == 0 ? 0 : 2; if (i == 20) s.chosen = 3; if (i == 40) mn[2].live = false; stepMesh(s, m, t += TICK_MS);
            uieng::Rect r[MAX_RECTS]; const int k = changed(PT_WEB, was, s.look, r, MAX_RECTS); for (int j = 0; j < k; ++j) paint(fb, PT_WEB, s.look, nullptr, r[j]);
            if (!bad && fb != full(PT_WEB, s.look)) { bad = true; printf("  web: first difference at %d\n", i); shot_(fb, "web-inc"); } was = s.look; }
        expect(!bad, "web: only what changed equals the full picture");
        expect(s.look.node[3] == (2 | 4) && s.look.node[8] == 1, "web: the chosen node and a dark one"); shot_(fb, "web");
        expect(strstr(s.look.foot[2], "36") && strstr(s.look.foot[2], "149"), "web: the chosen node's channels");
    }
    {   // the alert
        scanr::AlertScene a; a.active = true; a.conf = ui::CONF_HIGH; strcpy(a.label, "DRONE"); strcpy(a.name, "60:60:1F:AA:BB:CC"); strcpy(a.why, "DRONE ID");
        State s; nodes(12); uint32_t t = 9000; for (int i = 0; i < 80; ++i) tick(s, t);
        s.look.hue = 6; const uieng::Rect all{0, 0, W, H};
        auto shot = [&](int age, int strip) { a.age = (uint16_t)age; Fb fb(W * H); for (int y = 0; y < H; y += strip) { scanr::S q(&fb[(size_t)y * W], W, y, std::min(strip, H - y)); draw(q, PT_SCAN, s.look, 0); drawAlert(q, all, a); } return fb; };
        Fb fb = shot(0, 16); bool bad = false; int was = 0; long late = 0; int nl = 0;
        for (int age = 40; age < 6000; age += 55) { a.age = (uint16_t)age; uieng::Rect r[MAX_RECTS]; const int k = movedAlert(all, a, was, r, MAX_RECTS); const Fb want = shot(age, 16);
            for (int j = 0; j < k; ++j) { if (age > 4000) late += r[j].w * r[j].h; for (int y = r[j].y; y < r[j].y + r[j].h; ++y) for (int x = r[j].x; x < r[j].x + r[j].w; ++x) fb[(size_t)y * W + x] = want[(size_t)y * W + x]; }
            nl += age > 4000; if (!bad && fb != want) { bad = true; printf("  alert: first difference at age %d\n", age); } was = age; }
        expect(!bad, "alert: only what moved equals the full picture");
        expect(nl && late / nl < 20000, "alert: once drawn, only the fire moves");
        expect(shot(2500, 16) == shot(2500, 320), "alert: strips");
        for (int age : {300, 900, 1500, 1800, 3000}) shot_(shot(age, 16), "alert-" + std::to_string(age));
        a.conf = ui::CONF_MED; const uieng::Rect low{110, 216, 260, 76}; Fb g(W * H, 0x1234); { scanr::S q(g.data(), W, 0, H); a.age = 3000; drawAlert(q, low, a); }
        bool in = true; for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) if ((x < low.x || x >= low.x + low.w || y < low.y || y >= low.y + low.h) && g[(size_t)y * W + x] != 0x1234) in = false;
        expect(in, "alert: the small card stays inside its block"); shot_(g, "alert-low");
    }
    {   // the idle halo and the frames of the other parts
        auto idle = [&](uint32_t ms, int strip) { Fb fb(W * H); for (int y = 0; y < H; y += strip) { scanr::S q(&fb[(size_t)y * W], W, y, std::min(strip, H - y)); drawIdle(q, ms); } return fb; };
        expect(idle(5000, 16) == idle(5000, 320), "idle: strips"); expect(idle(5000, 16) != idle(6000, 16), "idle: it moves");
        {   // smooth: at 15 frames a second every frame changes, by about as much as the others (no ticking)
            long lo = 1L << 60, hi = 0; Fb was = idle(5000, 320);
            for (int i = 1; i <= 45; ++i) {
                const Fb is = idle(5000 + i * 66, 320); long d = 0;
                for (int k = 0; k < W * H; ++k) d += std::abs((is[k] >> 5 & 63) - (was[k] >> 5 & 63));
                lo = std::min(lo, d); hi = std::max(hi, d); was = is;
            }
            printf("idle halo: change a frame %ld to %ld\n", lo, hi);
            expect(hi < lo * 2, "idle: the halo turns evenly");
        } shot_(idle(5000, 16), "idle");
        State s; stepFrame(s, 100); setGauge(s, -58); expect(s.look.gauge > 6 && s.look.gauge < 14, "gauge: -58 is most of the way"); setGauge(s, -100); expect(s.look.gauge <= 1, "gauge: -100 is nothing");
        setGauge(s, -58); shot_(full(PT_GAUGE, s.look), "gauge"); shot_(full(PT_FRAME, s.look), "frame"); shot_(full(PT_COMPASS, s.look), "compass");
    }
    printf("test_em3: %d checks, %d failed\n", runs, fails);
    return fails != 0;
}
