// Sigil mode on the node: drives the radio from the sigilnode state machine. It captures
// Wi-Fi beacons and probe responses while scanning, and at each check-in sends them to the
// Sigil core as DATA batches followed by a HEARTBEAT. Passive: the only frames it sends are
// these ESP-NOW ones (no probe requests; active discovery is never started in this mode).
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <atomic>
#include "sigil_run.h"
#include "sigil_node.h"
#include "sigil_wire.h"
#include "wifi_auth.h"

namespace sigilrun {
namespace {

constexpr int QUEUE = 128;          // captures waiting for the next check-in (as a Sigil node's)
constexpr int RING = 4;             // received frames waiting for loop()
constexpr uint8_t SEEK_CAPS = sigilwire::CAP_2G4 | sigilwire::CAP_5G;
constexpr uint16_t SEEK_FW = 0x0200;   // UMBRAVOX 2.0, as major<<8 | minor
constexpr uint32_t STATUS_MS = 5000;
constexpr uint32_t SEND_WAIT_MS = 30;

const uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
uint8_t self[6];
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

sigilnode::Node node;

// Shared with the Wi-Fi task (capture and receive callbacks): guarded by mux.
sigilwire::Rec queue_[QUEUE];
int qN = 0;
uint32_t dropped = 0;
bool listening = false;
uint8_t curCh = sigilnode::HOME_DEFAULT;
struct Pending { uint8_t src[6]; int len; uint8_t buf[sigilwire::MAX_PAYLOAD]; };
Pending ring[RING];
int ringHead = 0, ringCount = 0;

std::atomic<uint32_t> txDone{0};
uint32_t sent = 0;
uint16_t seq = 0;
bool peerAdded = false;
uint8_t peerMac[6];
bool wasPaired = false;
uint32_t statusAt = 0;

bool is5(uint8_t ch) { return ch > 14; }

void park(uint8_t ch) {
    esp_wifi_set_band(is5(ch) ? WIFI_BAND_5G : WIFI_BAND_2G);
    esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
}

void onPacket(void* buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT) return;
    const wifi_promiscuous_pkt_t* p = (const wifi_promiscuous_pkt_t*)buf;
    const int sigLen = (int)p->rx_ctrl.sig_len;
    if (sigLen < 24) return;
    const uint8_t* f = p->payload;
    const uint8_t sub = (f[0] >> 4) & 0x0F;
    if (sub != 8 && sub != 5) return;          // beacon / probe response
    sigilwire::Rec r{};
    memcpy(r.mac, f + 16, 6);
    r.rssi = (int8_t)p->rx_ctrl.rssi;
    r.sec = sigilwire::secCode(ui::parseAuth(f + 24, ui::beaconBodyLen(sigLen)));
    if (sigLen >= 38 && f[36] == 0) {          // SSID element first in the body
        const int n = f[37] > sigilwire::MAX_NAME ? sigilwire::MAX_NAME : f[37];
        if (38 + f[37] <= sigLen) {
            for (int k = 0; k < n; k++) {
                const char c = (char)f[38 + k];
                r.name[k] = (c >= 32 && c < 127) ? c : '.';
            }
            r.nameLen = (uint8_t)n;
        }
    }
    portENTER_CRITICAL(&mux);
    if (listening) {
        r.channel = curCh;
        if (!sigilnode::queuePut(queue_, qN, r)) dropped++;
    }
    portEXIT_CRITICAL(&mux);
}

void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
    if (!info || !info->src_addr || len > sigilwire::MAX_PAYLOAD) return;
    if (sigilwire::frameType(data, len) < 0) return;   // not a Sigil frame
    portENTER_CRITICAL(&mux);
    if (ringCount < RING) {
        Pending& slot = ring[(ringHead + ringCount) % RING];
        memcpy(slot.src, info->src_addr, 6);
        memcpy(slot.buf, data, len);
        slot.len = len;
        ringCount++;
    }
    portEXIT_CRITICAL(&mux);
}

void onSent(const wifi_tx_info_t*, esp_now_send_status_t) { txDone++; }

// Sends and waits (briefly) for the radio to finish, so batches do not overrun the small
// ESP-NOW transmit queue. Unicast frames are acknowledged and retried by the radio itself.
void sendWait(const uint8_t* to, const uint8_t* buf, int len) {
    const uint32_t from = txDone.load();
    if (esp_now_send(to, buf, len) != ESP_OK) return;
    const uint32_t until = millis() + SEND_WAIT_MS;
    while (txDone.load() == from && (int32_t)(millis() - until) < 0) delay(1);
}

void dropPeer() {
    if (peerAdded) esp_now_del_peer(peerMac);
    peerAdded = false;
}

void ensurePeer(const uint8_t* mac) {
    if (peerAdded && !memcmp(peerMac, mac, 6)) return;
    dropPeer();
    esp_now_peer_info_t p = {};
    memcpy(p.peer_addr, mac, 6);
    p.channel = 0;                  // whatever channel the radio is on when sending
    p.ifidx = WIFI_IF_STA;
    p.encrypt = false;
    if (esp_now_add_peer(&p) == ESP_OK || esp_now_is_peer_exist(mac)) {
        memcpy(peerMac, mac, 6);
        peerAdded = true;
    }
}

// Check-in on the home channel: every queued capture as DATA batches, then a heartbeat.
void checkIn() {
    ensurePeer(node.coreMac);
    for (;;) {
        static sigilwire::Batch b;
        sigilwire::batchBegin(b, seq);
        int taken = 0;
        portENTER_CRITICAL(&mux);
        while (taken < qN && sigilwire::batchAdd(b, queue_[taken])) taken++;
        for (int i = taken; i < qN; i++) queue_[i - taken] = queue_[i];
        qN -= taken;
        portEXIT_CRITICAL(&mux);
        const int len = sigilwire::batchFinish(b);
        if (len < 0) break;
        seq++;
        sendWait(node.coreMac, b.buf, len);
        sent += taken;
    }
    // The heartbeat's Wi-Fi count is the records sent so far, not a count of unique networks:
    // a node of ours keeps no list of what it has seen. It is only shown, never acted on.
    uint8_t hb[sigilwire::HDR + 5];
    const int n = sigilwire::encHeartbeat(hb, sizeof hb, sent > 65535 ? 65535 : (uint16_t)sent, 0);
    sendWait(node.coreMac, hb, n);
}

void drainRing(uint32_t now) {
    static Pending f;
    for (;;) {
        portENTER_CRITICAL(&mux);
        const bool have = ringCount > 0;
        if (have) { f = ring[ringHead]; ringHead = (ringHead + 1) % RING; ringCount--; }
        portEXIT_CRITICAL(&mux);
        if (!have) return;
        sigilnode::onFrame(node, f.src, f.buf, f.len, now);
    }
}

void status(uint32_t now) {
    if (node.paired != wasPaired) {
        char id[5];
        sigilnode::shortId(node.coreMac, id);
        if (node.paired) Serial.printf("sigil: paired with core %s\n", id);
        else { Serial.println("sigil: lost core, seeking"); dropPeer(); }
        wasPaired = node.paired;
    }
    if (now - statusAt < STATUS_MS) return;
    statusAt = now;
    int q; uint32_t drop; uint8_t ch;
    portENTER_CRITICAL(&mux); q = qN; drop = dropped; ch = curCh; portEXIT_CRITICAL(&mux);
    if (node.paired) {
        char id[5];
        sigilnode::shortId(node.coreMac, id);
        Serial.printf("sigil: paired core=%s ch=%u q=%d sent=%u drop=%u\n", id, ch, q, (unsigned)sent, (unsigned)drop);
    } else {
        Serial.printf("sigil: seeking ch=%u\n", ch);
    }
}

} // namespace

void setup(const uint8_t selfMac[6]) {
    memcpy(self, selfMac, 6);
    char id[5];
    sigilnode::shortId(self, id);
    Serial.printf("sigil: node %s, looking for a Sigil core\n", id);
    park(sigilnode::HOME_DEFAULT);
    if (esp_now_init() != ESP_OK) {
        Serial.println("sigil: esp_now_init FAILED");
        for (;;) delay(1000);
    }
    esp_now_register_recv_cb(onRecv);
    esp_now_register_send_cb(onSent);
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, bcast, 6);
    peer.channel = 0;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    esp_now_add_peer(&peer);

    wifi_promiscuous_filter_t filt = {};
    filt.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
    esp_wifi_set_promiscuous_filter(&filt);
    esp_wifi_set_promiscuous_rx_cb(&onPacket);
    esp_wifi_set_promiscuous(true);

    sigilnode::begin(node, millis());
}

void loop() {
    const uint32_t now = millis();
    drainRing(now);
    const sigilnode::Step s = sigilnode::tick(node, now);
    if (s.park) {
        portENTER_CRITICAL(&mux); listening = false; portEXIT_CRITICAL(&mux);
        park(s.park);
        portENTER_CRITICAL(&mux); curCh = s.park; portEXIT_CRITICAL(&mux);
    }
    portENTER_CRITICAL(&mux); listening = s.listening; portEXIT_CRITICAL(&mux);
    if (s.sendSeek) {
        uint8_t out[sigilwire::HDR + 3];
        const int n = sigilwire::encSeek(out, sizeof out, SEEK_CAPS, SEEK_FW);
        esp_now_send(bcast, out, n);
    }
    if (s.checkIn) checkIn();
    status(now);
    delay(2);
}

} // namespace sigilrun
