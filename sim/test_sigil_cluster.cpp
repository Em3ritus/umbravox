// Host test for the Sigil cluster wire codec (device/sigil_cluster.h): byte vectors written
// out by hand from the format in docs/superpowers/specs/2026-12-11-sigil-node-mode-design.md.
#include "../device/sigil_cluster.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
static void check(const char* what, bool ok) {
    printf(ok ? "  ok   %s\n" : "  FAIL %s\n", what);
    if (!ok) fails++;
}
static bool bytesEq(const uint8_t* got, const uint8_t* want, int n) { return memcmp(got, want, n) == 0; }

using namespace sigilcluster;

static void seek_bytes() {
    printf("seek_bytes:\n");
    uint8_t out[250];
    const uint8_t want[] = {0x53, 0x47, 0x01, 0x01, 0x03, 0x00, 0x02};
    check("encSeek returns 7", encSeek(out, 250, 0x03, 0x0200) == 7);
    check("encSeek bytes", bytesEq(out, want, 7));
    check("encSeek too small -> -1", encSeek(out, 6, 0x03, 0x0200) == -1);
}

static void heartbeat_bytes() {
    printf("heartbeat_bytes:\n");
    uint8_t out[250];
    const uint8_t want[] = {0x53, 0x47, 0x01, 0x04, 0x00, 0x0A, 0x00, 0x00, 0x00};
    check("encHeartbeat returns 9", encHeartbeat(out, 250, 10, 0) == 9);
    check("encHeartbeat bytes", bytesEq(out, want, 9));
    check("encHeartbeat too small -> -1", encHeartbeat(out, 8, 10, 0) == -1);
}

static void beacon_decode() {
    printf("beacon_decode:\n");
    const uint8_t f[] = {0x53, 0x47, 0x01, 0x02, 0x78, 0x56, 0x34, 0x12, 0x06, 0x02, 0x00};
    uint32_t id = 0; uint8_t home = 0, count = 0;
    check("decBeacon ok", decBeacon(f, 10, id, home, count));
    check("cluster id", id == 0x12345678u);
    check("home 6", home == 6);
    check("count 2", count == 2);
    check("one extra byte -> false", !decBeacon(f, 11, id, home, count));
    check("one short -> false", !decBeacon(f, 9, id, home, count));
}

static void assign_decode() {
    printf("assign_decode:\n");
    uint8_t f[] = {0x53, 0x47, 0x01, 0x03, 0x02, 0xFA, 0x00, 0x06, 0x03, 0x01, 0x0B, 0x24, 0x00};
    Assign a{};
    check("decAssign ok", decAssign(f, 12, a));
    check("band 2", a.band == 2);
    check("dwell 250", a.dwellMs == 250);
    check("home 6", a.homeCh == 6);
    check("nch 3", a.nch == 3);
    check("chans 1,11,36", a.chans[0] == 1 && a.chans[1] == 11 && a.chans[2] == 36);
    check("trailing byte -> false", !decAssign(f, 13, a));
    check("length 8 -> false", !decAssign(f, 8, a));
    f[8] = 25;
    uint8_t big[4 + 5 + 25] = {0x53, 0x47, 0x01, 0x03, 0x02, 0xFA, 0x00, 0x06, 25};
    check("nch 25 -> false", !decAssign(big, sizeof big, a));
}

static void ack_and_stop() {
    printf("ack_and_stop:\n");
    const uint8_t ack[] = {0x53, 0x47, 0x01, 0x06, 0x34, 0x12};
    uint16_t seq = 0;
    check("decDataAck ok", decDataAck(ack, 6, seq) && seq == 0x1234);
    check("decDataAck short -> false", !decDataAck(ack, 5, seq));
    const uint8_t stop[] = {0x53, 0x47, 0x01, 0x07, 0x00};
    check("isStop exact", isStop(stop, 4));
    check("isStop with extra byte -> false", !isStop(stop, 5));
    check("isStop on an ack -> false", !isStop(ack, 4));
}

static void frame_type() {
    printf("frame_type:\n");
    const uint8_t ok[] = {0x53, 0x47, 0x01, 0x05};
    const uint8_t v2[] = {0x53, 0x47, 0x02, 0x05};
    const uint8_t sx[] = {0x53, 0x58, 0x01, 0x05};
    check("good header -> 5", frameType(ok, 4) == 5);
    check("version 2 -> -1", frameType(v2, 4) == -1);
    check("3 bytes -> -1", frameType(ok, 3) == -1);
    check("'S','X' -> -1", frameType(sx, 4) == -1);
    check("null -> -1", frameType(nullptr, 4) == -1);
}

static Rec rec(const uint8_t mac[6], int8_t rssi, uint8_t ch, uint8_t sec, const char* name, uint8_t nameLen) {
    Rec r{};
    memcpy(r.mac, mac, 6); r.rssi = rssi; r.channel = ch; r.sec = sec; r.nameLen = nameLen;
    memcpy(r.name, name, nameLen > MAX_NAME ? MAX_NAME : nameLen);
    return r;
}

static void data_bytes() {
    printf("data_bytes:\n");
    const uint8_t mac[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    Batch b; batchBegin(b, 0x0102);
    check("add one", batchAdd(b, rec(mac, -60, 6, 4, "hi", 2)));
    const uint8_t want[] = {0x53, 0x47, 0x01, 0x05, 0x02, 0x01, 0x01, 0x00, 0xC4, 0xAA, 0xBB, 0xCC, 0xDD,
                            0xEE, 0xFF, 0x06, 0x04, 0x02, 0x68, 0x69};
    check("finish == 20", batchFinish(b) == 20);
    check("data bytes", bytesEq(b.buf, want, 20));
}

static void data_full() {
    printf("data_full:\n");
    const uint8_t mac[6] = {1, 2, 3, 4, 5, 6};
    char name[40]; memset(name, 'n', sizeof name);
    Batch b; batchBegin(b, 7);
    bool five = true;
    for (int i = 0; i < 5; i++) five = five && batchAdd(b, rec(mac, -50, 1, 1, name, 32));
    check("five 32-byte names fit", five);
    check("sixth rejected", !batchAdd(b, rec(mac, -50, 1, 1, name, 32)));
    check("finish == 222", batchFinish(b) == 222);
    check("record count 5", b.buf[6] == 5);

    Batch c; batchBegin(c, 8);
    Rec longName = rec(mac, -50, 1, 1, name, 32); longName.nameLen = 40;
    batchAdd(c, longName);
    check("nameLen 40 sent as 32", c.buf[7 + 10] == 32 && batchFinish(c) == 7 + 11 + 32);

    Batch e; batchBegin(e, 9);
    check("empty finish -> -1", batchFinish(e) == -1);
}

static void sec_codes() {
    printf("sec_codes:\n");
    check("0 -> 0", secCode(0) == 0);
    check("ESS -> OPEN 1", secCode(ui::AUTH_ESS) == 1);
    check("WEP -> 2", secCode(ui::AUTH_ESS | ui::AUTH_PRIVACY | ui::AUTH_WEP) == 2);
    check("WPA -> 3", secCode(ui::AUTH_ESS | ui::AUTH_PRIVACY | ui::AUTH_WPA) == 3);
    check("WPA2 PSK -> 4", secCode(ui::AUTH_WPA2 | ui::AUTH_PSK) == 4);
    // parseAuth sets WPA2 for any RSN element and WPA3 for SAE (ui/wifi_auth.cpp:85,95), so a
    // WPA3-only network arrives as WPA2|WPA3|SAE with no PSK; transition mode also has PSK.
    check("WPA3 only (as parsed) -> 5", secCode(ui::AUTH_PRIVACY | ui::AUTH_WPA2 | ui::AUTH_WPA3 | ui::AUTH_SAE) == 5);
    check("WPA2/WPA3 transition (as parsed) -> 6",
          secCode(ui::AUTH_PRIVACY | ui::AUTH_WPA2 | ui::AUTH_WPA3 | ui::AUTH_SAE | ui::AUTH_PSK) == 6);
    check("OWE wins -> 7", secCode(ui::AUTH_WPA2 | ui::AUTH_OWE) == 7);
    check("privacy, nothing known -> 0", secCode(ui::AUTH_ESS | ui::AUTH_PRIVACY) == 0);
}

int main() {
    seek_bytes(); heartbeat_bytes(); beacon_decode(); assign_decode(); ack_and_stop();
    frame_type(); data_bytes(); data_full(); sec_codes();
    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
