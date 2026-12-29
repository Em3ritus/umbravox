// Host test for ui/v2/seance.* -- GRIMOIRE's alert: strips equal whole, nothing outside the rect, the settled regions cover
// all that moves, the words stay inside the ring, the pointer spells the name, the level is counted. ASan/UBSan.
// SEANCE_RAW=<file>: also writes 480x320 RGB565 frames (LOW, MED, HIGH; every 60 ms to 6 s) in GRIMOIRE's palette and font.
#include "../ui/v2/seance.h"
#include "../ui/signatures.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using namespace scanr;
static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }
constexpr int W = 480, H = 320;
using Fb = std::vector<uint16_t>;
static const uieng::Rect HERO{146, 59, 188, 188}, FULL{0, 0, W, H}, MID{96, 44, 288, 228}, SMALL{20, 30, 160, 160};
static const uint8_t CONF[3] = {ui::CONF_LOW, ui::CONF_MED, ui::CONF_HIGH};
static fontpack::Font carved; static std::vector<uint8_t> carvedBytes;

static AlertScene alert(int lv, int age, const char* label = "DRONE", const char* why = "DRONE ID", const char* name = "AA:BB:CC:DD:EE:FF") {
    AlertScene a; a.active = true; a.conf = CONF[lv]; a.age = (uint16_t)age;
    snprintf(a.label, sizeof a.label, "%s", label); snprintf(a.why, sizeof a.why, "%s", why); snprintf(a.name, sizeof a.name, "%s", name);
    return a;
}
static Fb whole(const uieng::Rect& r, const AlertScene& a, const fontpack::Font* f, uint16_t under = 0xF81F) {
    Fb px(W * H, under); S s{px.data(), W, 0, H}; FontScope fs(f, r); v2seance::draw(s, r, a, alertEdge(a.conf)); return px;
}
static bool in(const uieng::Rect& r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

static void fillsItsRectOnly() {
    int out = 0, holes = 0;
    for (const uieng::Rect& r : {HERO, FULL, MID, SMALL}) for (int lv = 0; lv < 3; lv++) for (int age = 0; age < 6000; age += 487) {
        const Fb a = whole(r, alert(lv, age), &carved, 0xF81F), b = whole(r, alert(lv, age), &carved, 0x07E0);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const int i = y * W + x; if (in(r, x, y)) holes += a[i] != b[i]; else out += a[i] != 0xF81F; }
    }
    expect(!out, "nothing is drawn outside the rect (" + std::to_string(out) + " px)");
    expect(!holes, "every pixel of the rect is painted (" + std::to_string(holes) + " px show what was under)");
}
static void stripsEqualWhole() {
    int bad = 0;
    for (const uieng::Rect& r : {HERO, FULL, MID}) for (int lv = 0; lv < 3; lv++) for (int age = 0; age < 6000; age += 331) {
        const AlertScene a = alert(lv, age); const Fb one = whole(r, a, &carved); Fb cut(W * H, 0xF81F);
        const int cols[6] = {0, 6, 152, 300, 474, 480}, step = age % 2 ? 16 : 7;
        for (int y = 0; y < H; y += step) for (int c = 0; c < 5; c++) {
            S t{cut.data() + y * W + cols[c], W, y, std::min(step, H - y)}; t.lo = cols[c]; t.hi = cols[c + 1]; t.stride = W;
            FontScope fs(&carved, r); v2seance::draw(t, r, a, alertEdge(a.conf));
        }
        bad += one != cut;
    }
    expect(!bad, "cut into strips and columns, the same pixels as in one piece (" + std::to_string(bad) + " frames differ)");
}
static void settledRegionsCover() {
    for (const uieng::Rect& r : {HERO, FULL, MID}) for (int lv = 0; lv < 3; lv++) {
        const int t0 = v2seance::settledAt(alert(lv, 0)); uieng::Rect rg[v2seance::MAX_REGIONS]; int n = v2seance::regions(r, alert(lv, t0), rg, v2seance::MAX_REGIONS), missed = 0, moved = 0; long area = 0;
        for (int i = 0; i < n; i++) { area += (long)rg[i].w * rg[i].h; if (rg[i].x < r.x || rg[i].y < r.y || rg[i].x + rg[i].w > r.x + r.w || rg[i].y + rg[i].h > r.y + r.h) missed += 100000; }
        const Fb base = whole(r, alert(lv, t0), &carved);
        for (int age = t0 + 40; age < t0 + 4000; age += 97) { const Fb now = whole(r, alert(lv, age), &carved);
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (now[y * W + x] != base[y * W + x]) { moved++; bool cov = false; for (int i = 0; i < n; i++) cov |= in(rg[i], x, y); missed += !cov; } }
        const std::string at = std::to_string(r.w) + "x" + std::to_string(r.h) + " level " + std::to_string(lv);
        expect(n > 0 && moved > 0 && !missed, at + ": once settled, only the regions change (" + std::to_string(missed) + " px missed, " + std::to_string(n) + " regions)");
        expect(n > 0 && area * 100 < (long)r.w * r.h * 45, at + ": the regions are under 45% of the rect (" + std::to_string(area * 100 / ((long)r.w * r.h)) + "%)");
    }
}
// Between any two frames only moved()'s regions change, and while it spells they are a small part of the rect.
static void movedRegionsCover() {
    static const char* const NAME[4] = {"DRONE", "FOLLOW", "GLASSES", ""};
    for (const uieng::Rect& r : {HERO, FULL, MID}) for (int lv = 0; lv < 3; lv++) {
        long missed = 0, outside = 0, spellPx = 0, spellN = 0, small = 0, stepped = 0; int most = 0; unsigned seed = 7 + lv;
        for (const char* nm : NAME) {
            const int end = v2seance::settledAt(alert(lv, 0, nm)) + 400; int was = 0; Fb p = whole(r, alert(lv, 0, nm), &carved);
            while (was < end) {
                seed = seed * 1103515245u + 12345u; const int now = was + 25 + (int)(seed >> 16) % 150;
                const AlertScene a = alert(lv, now, nm); const Fb q = whole(r, a, &carved); uieng::Rect rg[v2seance::MAX_REGIONS];
                int n; { FontScope fs(&carved, r); n = v2seance::moved(r, a, was, rg, v2seance::MAX_REGIONS); } most = std::max(most, n);
                std::vector<uint8_t> cov(W * H, 0); long px = 0;
                for (int i = 0; i < n; i++) { px += (long)rg[i].w * rg[i].h;
                    for (int y = rg[i].y; y < rg[i].y + rg[i].h; y++) for (int x = rg[i].x; x < rg[i].x + rg[i].w; x++) if (in(r, x, y)) cov[y * W + x] = 1; else outside++; }
                for (int i = 0; i < W * H; i++) missed += p[i] != q[i] && !cov[i];
                if (was > 1200 && now < end - 2300 && *nm) { spellPx += px; spellN++; small += px * 100 < (long)r.w * r.h * 30; stepped += now / 132 != was / 132; }
                p = q; was = now;
            }
        }
        const std::string at = std::to_string(r.w) + "x" + std::to_string(r.h) + " level " + std::to_string(lv); const long mean = spellN ? spellPx * 100 / spellN / ((long)r.w * r.h) : 100;
        expect(!missed && !outside, at + ": between frames only the moved regions change (" + std::to_string(missed) + " px missed, " + std::to_string(outside) + " outside, at most " + std::to_string(most) + " regions)");
        if (r.w == W) expect(mean < 65 && small + stepped >= spellN, at + ": while it spells, a frame without a step of the rings is under 30% of the screen (" + std::to_string(small) + " small, " + std::to_string(stepped) + " with a step, " + std::to_string(spellN) + " frames, " + std::to_string(mean) + "% on average)");
    }
}
// Full screen, the ring is a dial: it clicks round once as the pointer lands on each letter, and holds still in between and after.
static void ringClicks() {
    for (const char* nm : {"DRONE", "FOLLOW", "GLASSES"}) {
        int clicks = 0, turned = 0; const AlertScene z = alert(2, 0, nm); uieng::Rect rg[v2seance::MAX_REGIONS];
        for (int was = 1110; was < v2seance::settledAt(z); was += 10) {
            const AlertScene a = alert(2, was + 10, nm); FontScope fs(&carved, FULL); const int n = v2seance::moved(FULL, a, was, rg, v2seance::MAX_REGIONS); bool all = false;
            for (int i = 0; i < n; i++) all |= rg[i].w >= 290 && rg[i].h >= 290;
            if (!all) continue;
            clicks++; const Fb p = whole(FULL, alert(2, was, nm), &carved), q = whole(FULL, a, &carved); int diff = 0;
            for (int i = 0; i < W * H; i++) diff += p[i] != q[i];
            turned += diff > 1500;
        }
        expect(clicks == (int)strlen(nm) && turned == clicks, std::string(nm) + ": the full-screen ring clicks once a letter (" + std::to_string(clicks) + " clicks, " + std::to_string(turned) + " turn it)");
    }
}
static void wordsInsideRing() {
    int bad = 0, gone = 0, cutMac = 0, overlap = 0; std::string first;
    for (const fontpack::Font* f : {(const fontpack::Font*)nullptr, (const fontpack::Font*)&carved}) for (const uieng::Rect& r : {HERO, FULL, MID, SMALL}) for (int lv = 0; lv < 3; lv++)
        for (int t = ui::TH_NONE + 1; t < ui::TH_COUNT; t++) for (int k = 0; k < 3; k++) {
            static const char* why[3] = {"DRONE ID", "RAYBANMETA", "WWWWWWWWWWWWWWWWWWW"}; static const char* dev[3] = {"AA:BB:CC:DD:EE:FF", "TILE", "WWWWWWWWWWWWWWWWWWWWWWW"};
            FontScope fs(f, r); const AlertScene a = alert(lv, 5000, ui::threatName((uint8_t)t), why[k], dev[k]); const v2seance::Card c = v2seance::card(r, a);
            gone += !c.line[0].text[0] || strcmp(c.line[0].text, a.label); if (r.w >= 188 && k == 0) cutMac += strcmp(c.line[2].text, dev[0]) != 0 || strcmp(c.line[1].text, why[0]) != 0;
            for (int i = 0; i < 3; i++) { const v2seance::Line& l = c.line[i]; if (i && l.y < c.line[i - 1].y + c.line[i - 1].h) overlap++;
                for (int q = 0; q < 4; q++) { const int x = (q & 1 ? l.x + l.w : l.x) - c.cx, y = (q & 2 ? l.y + l.h : l.y) - c.cy; if (x * x + y * y > c.inner * c.inner) { if (!bad) first = std::string(l.text) + " in " + std::to_string(r.w); bad++; } } } }
    expect(!bad, "every line of every threat stays inside the ring (" + std::to_string(bad) + " corners out" + (bad ? ", first: " + first : "") + ")");
    expect(!gone, "the threat's name is never shortened"); expect(!cutMac, "a whole address and DRONE ID fit uncut (" + std::to_string(cutMac) + " cut)"); expect(!overlap, "the lines do not overlap");
}
static void pointerSpells() {
    int bad = 0, late = 0;
    for (int t = ui::TH_NONE + 1; t < ui::TH_COUNT; t++) { const char* n = ui::threatName((uint8_t)t); const AlertScene a = alert(2, 0, n); std::string got; int last = -1;
        for (int age = 0; age < v2seance::settledAt(a); age += 5) { const int l = v2seance::letterAt(a, age); if (l >= 0 && last < 0) got += char('A' + l); last = l; }
        bad += got != n; late += v2seance::settledAt(a) > 5000; }
    expect(!bad, "the pointer stops on each letter of the name in order, doubles included (" + std::to_string(bad) + " names wrong)");
    expect(!late, "every name is spelled and settled within 5 s");
    const AlertScene odd = alert(2, 0, "A-1"), none = alert(2, 0, ""); whole(FULL, odd, &carved); whole(FULL, none, &carved);
    expect(v2seance::settledAt(odd) > 0 && v2seance::settledAt(none) > 0, "a name with other characters, or none, still settles");
}
static void levelIsCounted() {
    int bad = 0; for (int lv = 0; lv < 3; lv++) { const v2seance::Card c = v2seance::card(HERO, alert(lv, 5000)); bad += c.flames != 4 * (lv + 1) || c.candles != lv + 1; }
    expect(!bad, "4, 8, 12 burning runes and 1, 2, 3 candles by level");
}
static void saysDroneId() {
    bool found = false, run = false; for (const char* p : {"DRONE ID", "DRONEID"}) { std::ifstream f("../ui/signatures.cpp"); std::string t((std::istreambuf_iterator<char>(f)), {}); (p[5] == ' ' ? found : run) = t.find(std::string("\"") + p + "\"") != std::string::npos; }
    expect(found && !run, "the drone's reason reads DRONE ID, with a space");
}
int main() {
    std::ifstream f("../docs/v2/examples/grimoire/fonts/carved.fnt", std::ios::binary); carvedBytes.assign((std::istreambuf_iterator<char>(f)), {}); const char* why = "";
    if (!fontpack::parse(carvedBytes.data(), carvedBytes.size(), carved, &why)) { printf("carved.fnt: %s\n", why); return 1; }
    pal::setTheme(pal::TH_GRIMOIRE);
    if (const char* raw = getenv("SEANCE_RAW")) { FILE* o = fopen(raw, "wb"); if (!o) return 1; for (int lv = 0; lv < 3; lv++) for (int age = 0; age < 6000; age += 60) { const Fb p = whole(lv == 2 ? FULL : HERO, alert(lv, age, lv == 2 ? "DRONE" : lv ? "TRACKER" : "ROGUE", lv == 2 ? "DRONE ID" : lv ? "AIRTAG" : "SAME NAME"), &carved, 0); fwrite(p.data(), 2, p.size(), o); } fclose(o); return 0; }
    fillsItsRectOnly(); stripsEqualWhole(); settledRegionsCover(); movedRegionsCover(); ringClicks(); wordsInsideRing(); pointerSpells(); levelIsCounted(); saysDroneId();
    printf("%d checks, %d failed\n", checks, fails); return fails ? 1 : 0;
}
