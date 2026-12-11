// Host test for the Sigil-mode node state machine and capture queue (device/sigil_node.h).
// Timing values are the spec's: SEEK every 700 ms on 6/1/11, scan 2000 ms, check in for
// 180 ms on the home channel, lose the core after 12000 ms of silence.
#include "../device/sigil_node.h"
#include <stdio.h>
#include <string.h>
#include <vector>

static int fails = 0;
static void check(const char* what, bool ok) {
    printf(ok ? "  ok   %s\n" : "  FAIL %s\n", what);
    if (!ok) fails++;
}

using namespace sigilnode;
using sigilcluster::Rec;

static const uint8_t C[6] = {0x10, 0xBD, 0xA3, 0x00, 0x94, 0x84};   // our core
static const uint8_t D[6] = {0x10, 0xBD, 0xA3, 0x00, 0x11, 0x22};   // someone else's core

static std::vector<uint8_t> assignFrame(uint8_t home, uint16_t dwell, std::vector<uint8_t> chans) {
    std::vector<uint8_t> f = {0x53, 0x47, 0x01, 0x03, 0x02, (uint8_t)dwell, (uint8_t)(dwell >> 8), home,
                              (uint8_t)chans.size()};
    f.insert(f.end(), chans.begin(), chans.end());
    return f;
}
static const std::vector<uint8_t> STD_ASSIGN = assignFrame(6, 250, {1, 11, 36});
static const std::vector<uint8_t> STOP = {0x53, 0x47, 0x01, 0x07};
static const std::vector<uint8_t> ACK = {0x53, 0x47, 0x01, 0x06, 0x01, 0x00};
static std::vector<uint8_t> beacon(uint8_t home) { return {0x53, 0x47, 0x01, 0x02, 1, 2, 3, 4, home, 1}; }

static void feed(Node& n, const uint8_t* src, const std::vector<uint8_t>& f, uint32_t now) {
    onFrame(n, src, f.data(), (int)f.size(), now);
}
// Tick every 10 ms from `from` up to and including `to`; returns the last step.
static Step run(Node& n, uint32_t from, uint32_t to) {
    Step s{};
    for (uint32_t t = from; (int32_t)(to - t) >= 0; t += 10) s = tick(n, t);
    return s;
}
static Node pairedAt(uint32_t t) {
    Node n; begin(n, t);
    tick(n, t);
    feed(n, C, STD_ASSIGN, t);
    return n;
}

static void seeks_on_social_channels() {
    printf("seeks_on_social_channels:\n");
    Node n; begin(n, 0);
    Step s = tick(n, 0);
    check("t=0 parks 6 and seeks", s.park == 6 && s.sendSeek && !s.listening);
    s = tick(n, 300);
    check("t=300 nothing", s.park == 0 && !s.sendSeek);
    s = tick(n, 700);
    check("t=700 parks 1 and seeks", s.park == 1 && s.sendSeek);
    s = tick(n, 1400);
    check("t=1400 parks 11", s.park == 11 && s.sendSeek);
    s = tick(n, 2100);
    check("t=2100 parks 6 again", s.park == 6 && s.sendSeek);
    check("not paired", !n.paired && n.phase == Phase::Seeking);
}

static void assign_pairs_and_scans() {
    printf("assign_pairs_and_scans:\n");
    Node n = pairedAt(5000);
    check("paired to C", n.paired && !memcmp(n.coreMac, C, 6));
    Step s = tick(n, 5000);
    check("first tick parks 1, listening", s.park == 1 && s.listening && !s.sendSeek);
    s = tick(n, 5100);
    check("mid-dwell stays", s.park == 0 && s.listening);
    s = tick(n, 5250);
    check("+250 parks 11", s.park == 11);
    s = tick(n, 6990);
    check("still scanning at +1990", s.listening && !s.checkIn);
    s = tick(n, 7000);
    check("+2000 home 6, check in, not listening", s.park == 6 && s.checkIn && !s.listening);
    s = tick(n, 7100);
    check("home: no second check-in", !s.checkIn && s.park == 0 && !s.listening);
    s = tick(n, 7180);
    check("+2180 scanning again", n.phase == Phase::Scanning && s.park != 0 && s.listening);
}

static void times_out_to_seeking() {
    printf("times_out_to_seeking:\n");
    Node n = pairedAt(5000);
    run(n, 5000, 17000);
    check("still paired at 17000", n.paired);
    run(n, 17010, 25000);
    check("seeking by 25000", !n.paired && n.phase == Phase::Seeking);
}

static void ack_keeps_alive() {
    printf("ack_keeps_alive:\n");
    Node n = pairedAt(5000);
    run(n, 5000, 11000);
    feed(n, C, ACK, 11000);
    run(n, 11010, 20000);
    check("paired at 20000 thanks to the ack", n.paired);
}

static void beacon_keeps_alive_and_moves_home() {
    printf("beacon_keeps_alive_and_moves_home:\n");
    Node n = pairedAt(5000);
    run(n, 5000, 11000);
    feed(n, C, beacon(11), 11000);
    check("home now 11", n.homeCh == 11);
    run(n, 11010, 20000);
    check("paired at 20000 thanks to the beacon", n.paired);
}

static void stop_unpairs() {
    printf("stop_unpairs:\n");
    Node n = pairedAt(5000);
    run(n, 5000, 6000);
    feed(n, C, STOP, 6000);
    check("seeking after STOP", !n.paired && n.phase == Phase::Seeking);
    Step s = tick(n, 6010);
    check("seeks straight away", s.sendSeek && s.park == 6);
}

static void foreign_core_ignored() {
    printf("foreign_core_ignored:\n");
    Node n = pairedAt(5000);
    run(n, 5000, 6000);
    feed(n, D, assignFrame(11, 100, {2, 3}), 6000);
    feed(n, D, beacon(1), 6000);
    feed(n, D, STOP, 6000);
    check("still paired to C", n.paired && !memcmp(n.coreMac, C, 6));
    check("assignment unchanged", n.assign.nch == 3 && n.assign.chans[0] == 1 && n.assign.dwellMs == 250);
    check("home unchanged", n.homeCh == 6);
    check("still scanning", n.phase == Phase::Scanning);
}

static void assign_sanitised() {
    printf("assign_sanitised:\n");
    Node n; begin(n, 0); tick(n, 0);
    feed(n, C, assignFrame(0, 0, {0, 200, 6}), 0);
    check("home stays 6", n.homeCh == 6);
    check("only channel 6 kept", n.assign.nch == 1 && n.assign.chans[0] == 6);
    check("dwell 0 -> 300", n.assign.dwellMs == 300);
    Node m; begin(m, 0); tick(m, 0);
    feed(m, C, assignFrame(1, 200, {0}), 0);
    check("home 1 accepted", m.homeCh == 1);
    check("no valid channel -> scans home", m.assign.nch == 1 && m.assign.chans[0] == 1);
    check("validChan 14/15/36/177/178", validChan(14) && !validChan(15) && validChan(36) && validChan(177) &&
                                         !validChan(178) && !validChan(0));
    Node k; begin(k, 0); tick(k, 0);
    feed(k, C, assignFrame(36, 200, {1}), 0);
    check("5 GHz home refused (must be 1-14)", k.homeCh == 6);
}

static void wraps_millis() {
    printf("wraps_millis:\n");
    const uint32_t t0 = 0xFFFFF000u;   // 4096 ms before the wrap
    Node n = pairedAt(t0);
    Step s = run(n, t0, t0 + 1990);
    check("scanning at +1990 across the wrap", s.listening && n.phase == Phase::Scanning);
    s = tick(n, t0 + 2000);
    check("home at +2000", s.checkIn && s.park == 6);
    // Silence is checked at the end of each check-in: the first one past 12 s ends at +13080.
    run(n, t0 + 2010, t0 + 13070);
    check("paired at +13070", n.paired);
    run(n, t0 + 13080, t0 + 13080);
    check("timed out at +13080", !n.paired);
}

static Rec mk(uint8_t last, int8_t rssi, const char* name) {
    Rec r{};
    const uint8_t mac[6] = {1, 2, 3, 4, 5, last};
    memcpy(r.mac, mac, 6); r.rssi = rssi; r.channel = 6; r.sec = 4;
    r.nameLen = (uint8_t)strlen(name); memcpy(r.name, name, r.nameLen);
    return r;
}

static void queue_full_and_hidden_name() {
    printf("queue_full_and_hidden_name:\n");
    Rec rows[4]; int count = 0;
    bool ok = true;
    for (uint8_t i = 1; i <= 4; i++) ok = ok && queuePut(rows, count, mk(i, -70, "net"));
    check("four BSSIDs fit", ok && count == 4);
    check("fifth refused", !queuePut(rows, count, mk(5, -70, "x")) && count == 4);
    check("a repeat still fits when full", queuePut(rows, count, mk(1, -40, "")) && count == 4);
    check("hidden repeat keeps the name", rows[0].nameLen == 3 && !memcmp(rows[0].name, "net", 3));
    check("repeat updates rssi", rows[0].rssi == -40);
}

// A management frame whose body starts with an SSID element (24-byte header, 12 fixed bytes).
static std::vector<uint8_t> mgmt(std::vector<uint8_t> ssid, int declaredLen = -1) {
    std::vector<uint8_t> f(36, 0);
    f.push_back(0);
    f.push_back((uint8_t)(declaredLen < 0 ? ssid.size() : declaredLen));
    f.insert(f.end(), ssid.begin(), ssid.end());
    f.insert(f.end(), 4, 0);   // FCS, counted in sig_len
    return f;
}

static void ssid_parse() {
    printf("ssid_parse:\n");
    Rec r{};
    auto f = mgmt({'h', 'o', 'm', 'e'});
    takeSsid(f.data(), (int)f.size(), r);
    check("plain name", r.nameLen == 4 && !memcmp(r.name, "home", 4));
    r = Rec{}; f = mgmt({0, 0, 0, 0, 0, 0});
    takeSsid(f.data(), (int)f.size(), r);
    check("zero-filled hidden SSID -> no name", r.nameLen == 0);
    r = Rec{}; f = mgmt({});
    takeSsid(f.data(), (int)f.size(), r);
    check("empty SSID -> no name", r.nameLen == 0);
    r = Rec{}; f = mgmt({'a', 0x07, 'b'});
    takeSsid(f.data(), (int)f.size(), r);
    check("control byte -> dot", r.nameLen == 3 && !memcmp(r.name, "a.b", 3));
    r = Rec{}; f = mgmt(std::vector<uint8_t>(40, 'z'));
    takeSsid(f.data(), (int)f.size(), r);
    check("40-byte SSID kept to 32", r.nameLen == 32);
    r = Rec{}; f = mgmt({'h', 'o'}, 20);
    takeSsid(f.data(), (int)f.size(), r);
    check("declared length past the frame -> no name", r.nameLen == 0);
    r = Rec{}; f = mgmt({'x'}); f[36] = 3;   // first element is not the SSID
    takeSsid(f.data(), (int)f.size(), r);
    check("no SSID element -> no name", r.nameLen == 0);
}

static void short_id() {
    printf("short_id:\n");
    const uint8_t mac[6] = {0x10, 0xBD, 0xA3, 0xCB, 0xF5, 0x04};
    char out[5];
    shortId(mac, out);
    check("F504", !strcmp(out, "F504"));
}

int main() {
    seeks_on_social_channels(); assign_pairs_and_scans(); times_out_to_seeking(); ack_keeps_alive();
    beacon_keeps_alive_and_moves_home(); stop_unpairs(); foreign_core_ignored(); assign_sanitised();
    wraps_millis(); queue_full_and_hidden_name(); ssid_parse(); short_id();
    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
