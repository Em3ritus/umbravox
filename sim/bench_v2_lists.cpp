// Host speed gate for the list screens (not part of `test`; `make -C sim bench` runs it after bench_v2_scan): the
// built-in 2.0 Codex and Echoes, drawn from list blocks by the runner, against v1's Codex and Echoes engines over the
// same scripted 300-frame session, on three palettes, in the board's loop shape (ui/v2/loop.h: a snapshot only while
// no frame is pending, one 4-strip slice per pass):
//   v1: Engine::commit + the screen's composeStrip slices
//   v2: Engine::commit (its schedule drained without drawing) + Runner::present + v2frame::slice
// The session: entry; rows ageing (the scene clock, Echoes' ages every second); one row's rssi every 10th frame; NEXT
// at 60; a 3-row drag back at 120..122; PREV at 180; leave and re-enter at 240. Exit 1 when v2 composes more pixels
// in total than v1, or its median time per drawn frame is over 1.08x v1's (best of 3). Stage-4 plan Task 7. Stage 5 adds Mesh (every page kind) and Domain (3 rows, full dots).
#include "../ui/v2/runner.h"
#include "../ui/v2/frame.h"
#include "../ui/v2/builtin.h"
#include "../ui/codex_present.h"
#include "../ui/echoes_present.h"
#include "../ui/omens_present.h"
#include "../ui/files_present.h"
#include "../ui/mesh_present.h"
#include "../ui/domain_present.h"
#include "../ui/v2/loop.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <memory>
#include <vector>

constexpr int W = 480, H = 320, FRAMES = 300;
using Clock = std::chrono::steady_clock;
static uint32_t usSince(Clock::time_point t) { return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - t).count(); }

// The scripted list: 14 devices / 11 probes, the window starting at `off`, `per` rows shown.
struct Script {
    char keys[20][20], names[20][24], who[20][18];
    int off = 0;
    Script() {
        for (int i = 0; i < 20; ++i) { snprintf(keys[i], 20, "w:%02d", i); snprintf(names[i], 24, i % 5 == 4 ? "" : "NETWORK %d", i); snprintf(who[i], 18, "02:00:00:00:00:%02X", i); }
    }
    void step(int i, int per) {   // the offset at frame i
        if (i == 60) off += per;
        if (i >= 120 && i <= 122) off = std::max(0, off - 1);
        if (i == 180) off = std::max(0, off - per);
    }
    void fill(codpres::CodexStore& st, uint8_t theme, int i, int per) {
        st.begin(theme, 5000 + 16 * (uint32_t)i);
        st.gps({true, 3, 12, 500}); st.status(3, true, 78, scanr::Rec::Off); st.filter(0);
        const int total = 14, n = std::min(per, total - off);
        for (int k = 0; k < n; ++k) {
            const int r = off + k;
            const int rssi = (r == off + 1 && (i / 10) % 2) ? -82 : -45 - (r * 7) % 40;
            st.addRow(keys[r], names[r], (uint8_t)(r % 3), rssi, (uint8_t)(1 + r % 11), r % 7 == 3);
        }
        st.page(n ? off + 1 : 0, n ? off + n : 0, total);
    }
    void fill(echpres::EchoStore& st, uint8_t theme, int i, int per) {
        const uint32_t now = 5000 + 16 * (uint32_t)i;
        st.begin(theme, now);
        st.gps({true, 3, 12, 500}); st.status(3, true, 78, scanr::Rec::Off);
        const int total = 11, n = std::min(per, total - off);
        st.totals(total, 4); st.page(off, 0, 0, true);
        for (int k = 0; k < n; ++k) {
            const int r = off + k;
            const int rssi = (k == 1 && (i / 10) % 2) ? -82 : -50 - r;
            st.addRow(names[r], who[r], r & 1, 10u * r + now / 1000, rssi, (uint8_t)(1 + r), 3u + r, r == 2, r == 1 ? "SEEN WITH AP 00:11:22:33:44:55" : "");
        }
    }
};

// ---- stage 4b: Omens and Files (plan Task 8). Sessions have the Script's interface (off: the list offset the device
// keeps, read by omens.rows' page text).
struct OmenList {   // entry; ages ticking (the scene clock); NEXT at 60; PREV at 180; leave and re-enter at 240
    int off = 0;
    void step(int i, int per) { if (i == 60) off += per; if (i == 180) off = std::max(0, off - per); }
    void fill(omnpres::OmenStore& st, uint8_t theme, int i, int per) {
        const uint32_t now = 5000 + 16 * (uint32_t)i;
        st.begin(theme, now);
        st.gps({true, 3, 12, 500}); st.status(3, true, 78, scanr::Rec::Off); st.level(1);
        const int total = 14, n = std::min(per, total - off);
        st.total(total);
        for (int k = 0; k < n; ++k) { const int r = off + k; st.addRow(r % 3 ? "FLOCK-CAM" : "AIRTAG", r % 2 ? "camera-7" : "", (uint8_t)(r % 3), 10u * r + now / 1000, r % 4 == 1, false, 100 - r); }
    }
};
struct OmenDetail {   // a 20-frame cycle: detail page 1 (0..4), page 2 (5..9), page 1 (10..14), back to the list (15..19)
    int off = 0;
    void step(int, int) {}
    void fill(omnpres::OmenStore& st, uint8_t theme, int i, int per) {
        st.begin(theme, 5000 + 16 * (uint32_t)i);
        st.gps({true, 3, 12, 500}); st.status(3, true, 78, scanr::Rec::Off); st.level(1);
        const int total = 14, n = std::min(per, total);
        st.total(total);
        for (int k = 0; k < n; ++k) st.addRow(k % 3 ? "FLOCK-CAM" : "AIRTAG", "camera-7", (uint8_t)(k % 3), 10u * k + 5, false, false, 100 - k);
        const int ph = i % 20;
        if (ph < 15) {
            ui::Omen o; o.threat = 1; o.conf = 2; o.address = ui::AlertAddress::WifiBssid;
            static uint8_t mac[6] = {0, 0, 0, 0xDD, 0xEE, 0xFF};
            if (!mac[1] && !mac[2]) {   // a registrant whose long name wraps: the detail runs over two pages
                for (unsigned p = 1; p < 65536; ++p) { uint8_t m[6] = {0, (uint8_t)(p >> 8), (uint8_t)p, 0, 0, 0}; if (strlen(oui::identify(m).vendor) >= 60) { mac[1] = m[1]; mac[2] = m[2]; break; } }
            }
            memcpy(o.mac, mac, 6);
            snprintf(o.why, sizeof o.why, "SSID PATTERN AND BSSID PREFIX");
            st.detail(o, ph >= 5 && ph < 10 ? 1 : 0);
        }
    }
};
struct FileList {   // entry; NEXT at 60; a row selected at 120; PREV at 180; leave and re-enter at 240
    int off = 0, sel = -1;
    void step(int i, int per) { if (i == 60) { off += per; sel = -1; } if (i == 120) sel = 1; if (i == 180) { off = std::max(0, off - per); sel = -1; } }
    void fill(flspres::FilesStore& st, uint8_t theme, int i, int per) {
        st.begin(theme, 5000 + 16 * (uint32_t)i);
        st.gps({true, 3, 12, 500}); st.status(3, true, 78, scanr::Rec::Off);
        const int total = 14, n = std::min(per, total - off);
        st.list(true, total, off, sel, sel >= 0); st.bar(sel >= 0 ? "820K" : "TAP A FILE", sel >= 0 ? pal::BRIGHT : pal::DIM); st.modal(false, "", "");
        for (int k = 0; k < n; ++k) { char nm[32]; snprintf(nm, sizeof nm, "umbravox/sessions/WD-%02d.csv", off + k); st.addRow(nm, "1.2M", off + k == 0); }
    }
};
struct FileConfirm {   // a 20-frame cycle: list with row 1 selected (0..4), DELETE -> confirm (5..9), NO -> list (10..19)
    int off = 0;
    void step(int, int) {}
    void fill(flspres::FilesStore& st, uint8_t theme, int i, int per) {
        st.begin(theme, 5000 + 16 * (uint32_t)i);
        st.gps({true, 3, 12, 500}); st.status(3, true, 78, scanr::Rec::Off);
        const int total = 14, n = std::min(per, total);
        const bool confirm = i % 20 >= 5 && i % 20 < 10;
        st.list(true, total, 0, 1, true); st.bar("820K", pal::BRIGHT);
        st.modal(confirm, confirm ? "umbravox/sessions/WD-01.csv" : "", confirm ? "1.2M" : "");
        for (int k = 0; k < n; ++k) { char nm[32]; snprintf(nm, sizeof nm, "umbravox/sessions/WD-%02d.csv", k); st.addRow(nm, "1.2M", k == 0); }
    }
};

// Stage 5: Mesh (one session per page kind) and Domain (3 rows, every dot and track point the store holds). The board's
// frame shape: a scene change every frame (ages tick, counters climb, dots drift), so every frame redraws the body.
template <int KIND>   // 0 handheld, 1 node scanning fresh, 2 scanning stale, 3 connection fresh, 4 connection stale, 5 network
struct MeshPage {
    int off = 0;
    void step(int, int) {}
    void fill(mshpres::MeshStore& st, uint8_t theme, int i, int) {
        st.begin(theme, 5000 + 16 * (uint32_t)i);
        st.gps({true, 3, 12, 500}); st.status(3, true, 78, scanr::Rec::Off);
        st.header(0, false, 6, i % 7, KIND == 5 ? 2 : 0, KIND == 5 ? 200 - i / 2 : 0);
        st.coordNodes(0);
        ui::LocalDiagnostics l; l.valid = true; l.active = true; l.connected = true; l.dwellMs = 220; l.started = 120 + i; l.completed = 118 + i / 3;
        l.failed = 1; l.omitted = 2; l.bridgeMode = 1; l.bridgeQueued = (uint16_t)(i % 9); l.rxDrops = 4; l.txRetries = 5;
        st.local(l);
        st.page(KIND == 0 ? 0 : KIND == 5 ? 255 : (KIND <= 2 ? 1 : 2));
        st.target(220, 0, true);
        const bool stale = KIND == 2 || KIND == 4;
        for (int n = 0; n < 2; ++n) {
            ui::NodeDiagnostics d; d.known = true; d.active = true; d.camp = true; d.hasReport = true; d.reportAgeS = 2 + i % 3;
            d.assignedCount = 3; d.assignedChannels[0] = 1; d.assignedChannels[1] = 6; d.assignedChannels[2] = 11;
            d.dwellMs = 220; d.depth = (uint16_t)(3 + i % 5); d.capacity = 16; d.peak = 9; d.drops = 4 + i / 20; d.sendFailed = 2; d.reportRejected = 1; d.scanFailed = 5;
            d.ageS = (stale ? 12 : 3) + i % 5;
            const uint8_t id[3] = {0x10, 0xAA, (uint8_t)(1 + n)};
            st.addNode(id, 3 + (uint32_t)n + i % 4, (uint8_t)(n * 3 + i % 5), true, d);
        }
    }
};
struct DomainFull {
    void step(int, int) {}
    void fill(dompres::DomainStore& st, uint8_t theme, int i, int) {
        st.begin(theme, 5000 + 16 * (uint32_t)i);
        st.gps({true, 3, 12, 500}); st.status(3, true, 78, scanr::Rec::Off);
        for (int k = 0; k < dompres::DomainStore::MAXDOTS; ++k) st.addDot(((k * 37 + i) % 91) - 45, ((k * 53 + i * 2) % 81) - 40, (uint8_t)(k % 3), k % 11 == 0);
        for (int k = 0; k < dompres::DomainStore::MAXTRACK; ++k) st.addTrack(-30 + k + i % 5, 20 - k);
        st.counts(dompres::DomainStore::MAXDOTS, 90, 26, 250);
        st.addRow("w:aabbccddeeff", "FLOCK-CAM", 0, -52 - i % 4, 6, "AA:BB:CC:DD:EE:FF");
        st.addRow("w:112233445566", "ROUTER-5G", 1, -67, 44, "11:22:33:44:55:66");
        st.addRow("b:665544332211", "TILE-TAG", 2, -80 + i % 3, 0, "66:55:44:33:22:11");
        st.page(1, 3, 9);
    }
};

struct Run { std::vector<uint32_t> drawn, us; };

template <class Engine, class Scene, class Sess = Script>
static Run runV1(uint8_t theme, void (*compose)(scanr::S&, int, int, const Scene&), int per) {
    Run out;
    std::vector<uint16_t> buf(W * 16);
    std::unique_ptr<Engine> e(new Engine());
    e->reset(W, H); e->enter();
    Sess sc;
    int i = 0;
    uint32_t px = 0, us = 0;
    while (true) {
        const auto t0 = Clock::now();
        if (!e->pending()) {
            if (i > FRAMES) break;
            if (i == 240) e->enter();
            sc.step(i, per);
            sc.fill(e->back(), theme, i++, per);
            e->commit();
            if (!e->pending()) { if (i > 1) { out.drawn.push_back(0); out.us.push_back(usSince(t0)); } continue; }
        }
        const auto sl = e->nextSlice(4);
        for (int y = sl.y0; y < sl.y1; y += 16) { scanr::S s(buf.data(), W, y, std::min(16, sl.y1 - y)); compose(s, W, H, e->scene()); px += (uint32_t)W * (uint32_t)s.h; }
        us += usSince(t0);
        if (sl.done) { if (i > 1) { out.drawn.push_back(px); out.us.push_back(us); } px = us = 0; }
    }
    return out;
}

// The device's snapshot on an engine Codex/Echoes: commit, the v1 schedule drained, then present.
template <class Engine, class Sess = Script>
struct Feed {
    Engine& e;
    uint8_t theme;
    int screen, menu, per;
    Sess sc;
    v2esc::Detector esc;
    scanr::ChromeState chrome;
    int i = 0;
    bool present(v2run::Runner& r) {
        if (i > FRAMES) return false;
        if (i == 240) { e.enter(); r.go(menu); r.go(screen); }
        sc.step(i, per);
        sc.fill(e.back(), theme, i++, per);
        e.commit();
        while (e.pending()) e.nextSlice(H / 16);
        r.present(ctx(), e.scene().now, false, -1, -1, false, esc, 0);
        return true;
    }
    v2data::Ctx ctx() {
        chrome = v2draw::chromeOf(e.scene());
        v2data::Ctx d{&chrome, {}, nullptr};
        if constexpr (std::is_same_v<Engine, codpres::CodexEngine>) d.sc.codex = &e.scene();
        else if constexpr (std::is_same_v<Engine, echpres::EchoEngine>) d.sc.echoes = &e.scene();
        else if constexpr (std::is_same_v<Engine, omnpres::OmenEngine>) { d.sc.omens = &e.scene(); d.omenOffset = sc.off; }
        else if constexpr (std::is_same_v<Engine, mshpres::MeshEngine>) d.sc.mesh = &e.scene();
        else if constexpr (std::is_same_v<Engine, dompres::DomainEngine>) d.sc.domain = &e.scene();
        else d.sc.files = &e.scene();
        return d;
    }
};

template <class Engine, class Sess = Script>
static Run runV2(uint8_t theme, const v2theme::Theme& builtin, v2theme::ScreenKind c, int per) {
    Run out;
    std::unique_ptr<Engine> e(new Engine());
    std::unique_ptr<v2run::Runner> r(new v2run::Runner());
    e->reset(W, H); e->enter();
    r->begin(&builtin, &builtin);
    r->go(builtin.screenFor(c));
    Feed<Engine, Sess> feed{*e, theme, builtin.screenFor(c), builtin.screenFor(v2theme::C_MENU), per};
    const v2loop::Stats st = v2loop::run(*r, feed, (FRAMES + 2) * 30, 4);
    for (size_t k = 1; k < st.frames.size(); ++k) { out.drawn.push_back(st.frames[k].px); out.us.push_back(st.frames[k].us); }
    return out;
}

// The median time of the frames that composed something (a present that marks nothing makes no frame on the board:
// FRAMELOG records finished frames only).
static uint32_t median(const Run& r) {
    std::vector<uint32_t> v;
    for (size_t i = 0; i < r.us.size(); ++i) if (r.drawn[i]) v.push_back(r.us[i]);
    std::sort(v.begin(), v.end());
    return v.empty() ? 0 : v[v.size() / 2];
}
static uint64_t total(const std::vector<uint32_t>& v) { uint64_t s = 0; for (uint32_t x : v) s += x; return s; }

template <class Engine, class Scene, class Sess = Script>
static bool gate(const char* name, uint8_t theme, const v2theme::Theme& builtin, v2theme::ScreenKind c, void (*compose)(scanr::S&, int, int, const Scene&), int per) {
    Run a = runV1<Engine, Scene, Sess>(theme, compose, per), b = runV2<Engine, Sess>(theme, builtin, c, per);
    uint32_t ma = median(a), mb = median(b);
    for (int k = 1; k < 3; ++k) { ma = std::min(ma, median(runV1<Engine, Scene, Sess>(theme, compose, per))); mb = std::min(mb, median(runV2<Engine, Sess>(theme, builtin, c, per))); }
    const uint64_t ta = total(a.drawn), tb = total(b.drawn);
    const bool pass = tb <= ta && (uint64_t)mb * 100 <= (uint64_t)ma * 108;
    printf("  %-8s %-14s v1 %9llu px max %6u med %5u us | v2 %9llu px max %6u med %5u us  frames %zu/%zu  %s (time %u%%)\n", name, pal::header(theme),
           (unsigned long long)ta, a.drawn.empty() ? 0 : *std::max_element(a.drawn.begin(), a.drawn.end()), ma, (unsigned long long)tb,
           b.drawn.empty() ? 0 : *std::max_element(b.drawn.begin(), b.drawn.end()), mb, a.drawn.size(), b.drawn.size(), pass ? "ok" : "FAIL", ma ? mb * 100 / ma : 0);
    return pass;
}

int main() {
    static v2theme::Theme builtin;
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    if (!v2builtin::load(builtin, scratch.data(), scratch.size())) { printf("bench_v2_lists: built-in theme did not load\n"); return 1; }
    printf("bench_v2_lists: %d frames per screen, the board's loop shape; drawn px and median us per frame (best of 3)\n", FRAMES);
    bool ok = true;
    for (uint8_t theme : {(uint8_t)pal::TH_UMBRAVOX, (uint8_t)pal::TH_BAPH0MAU5, (uint8_t)pal::TH_COSMICMUFFIN}) {
        pal::setTheme(theme);
        ok &= gate<codpres::CodexEngine, codr::CodexScene>("CODEX", theme, builtin, v2theme::C_CODEX, &codr::composeStrip, uieng::codex(W, H).nRows);
        ok &= gate<echpres::EchoEngine, echr::EchoScene>("ECHOES", theme, builtin, v2theme::C_ECHOES, &echr::composeStrip, uieng::echoes(W, H).nRows);
        const int oper = std::min((int)omnpres::OmenStore::MAXROWS, uieng::omens(W, H).nRows), fper = std::min((int)flspres::FilesStore::MAXROWS, uieng::files(W, H).nRows);
        ok &= gate<omnpres::OmenEngine, omnr::OmenScene, OmenList>("OMENS", theme, builtin, v2theme::C_OMENS, &omnr::composeStrip, oper);
        ok &= gate<omnpres::OmenEngine, omnr::OmenScene, OmenDetail>("OMDETAIL", theme, builtin, v2theme::C_OMENS, &omnr::composeStrip, oper);
        ok &= gate<flspres::FilesEngine, flsr::FilesScene, FileList>("FILES", theme, builtin, v2theme::C_FILES, &flsr::composeStrip, fper);
        ok &= gate<flspres::FilesEngine, flsr::FilesScene, FileConfirm>("FCONFIRM", theme, builtin, v2theme::C_FILES, &flsr::composeStrip, fper);
        using MP = mshpres::MeshEngine; using MS = mshr::MeshScene;
        ok &= gate<MP, MS, MeshPage<0>>("MHAND", theme, builtin, v2theme::C_MESH, &mshr::composeStrip, 0);
        ok &= gate<MP, MS, MeshPage<1>>("MSCANOK", theme, builtin, v2theme::C_MESH, &mshr::composeStrip, 0);
        ok &= gate<MP, MS, MeshPage<2>>("MSCANST", theme, builtin, v2theme::C_MESH, &mshr::composeStrip, 0);
        ok &= gate<MP, MS, MeshPage<3>>("MCONNOK", theme, builtin, v2theme::C_MESH, &mshr::composeStrip, 0);
        ok &= gate<MP, MS, MeshPage<4>>("MCONNST", theme, builtin, v2theme::C_MESH, &mshr::composeStrip, 0);
        ok &= gate<MP, MS, MeshPage<5>>("MNET", theme, builtin, v2theme::C_MESH, &mshr::composeStrip, 0);
        ok &= gate<dompres::DomainEngine, domr::DomainScene, DomainFull>("DOMAIN", theme, builtin, v2theme::C_DOMAIN, &domr::composeStrip, 0);
    }
    printf("bench_v2_lists: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
