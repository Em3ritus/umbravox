// Node firmware: a headless C5 that sniffs the channels the Core gives it
// and reports what it hears.
//
// No display, no touch, no GPS -- the Core owns all of that. A node is a
// radio and a buffer. It spends almost all its time on its assigned
// channels and only visits the report channel to deliver a batch.
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <esp_mac.h>
#include <Preferences.h>
#include <atomic>
#include "mesh.h"
#include "mesh_timing.h"
#include "node_queue.h"
#include "active_discovery.h"
#include "rehome.h"
#include "wifi_auth.h"
#include "node_console.h"
#include "node_led.h"
#include "sigil_run.h"

namespace {

constexpr uint32_t HELLO_MS   = 1000;   // while unassigned
constexpr uint32_t DWELL_MS   = 220;    // per channel, matching the Core
constexpr uint32_t LISTEN_MS  = 60;     // linger on the report channel after a
                                        // report, to catch a (re)assignment the
                                        // Core sends back -- chiefly the
                                        // collector's redirect that migrates a
                                        // stranded node onto a coordinator
// 64 overflowed on a busy sweep -- 8 records lost in a 100s run, which is
// the only loss left in the chain now the link measures clean. At 32 bytes
// a record this is 4KB on a node using 15% of its RAM.
constexpr int      QUEUE      = 192;

uint8_t  selfMac[6];
uint8_t  bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};

uint8_t  coreMac[6];
volatile bool haveCore = false;
uint8_t  chans[mesh::MAX_ASSIGN];
uint8_t  nChan = 0;
bool     camp = false;
volatile bool assigned = false;
// Where to deliver. mesh::REPORT_CHAN against a lone Core -- which is all a
// Core ever assigns -- and a coordinator's own channel when one has taken us.
uint8_t  reportChan = mesh::REPORT_CHAN;
bool activeMode=false;
uint8_t appliedProfile=meshtiming::Tracking;
uint32_t bootId=0,reportRejected=0;
uint16_t queuePeak=0;
uint16_t dwellMs=DWELL_MS;
bool listening=false;
mesh::Assign pendingAssign{};uint8_t pendingSender[6]{};bool hasAssign=false;
meshtiming::Config pendingConfig{};uint8_t configSender[6]{};bool hasConfig=false;
int      hop = 0;
uint32_t hopAt = 0, lastHello = 0, lastReport = 0;
// The phaseMs last applied to lastReport. A coordinator's Assign (with the real
// per-node offset) arrives after the CYD's provisional one, so a CHANGED phase
// re-seeds the report timer, not just the first assignment.
uint16_t lastPhase = 0;

mesh::Rec queue_[QUEUE];
uint32_t  qAt[QUEUE];          // millis() when each was heard
int       qN = 0;
uint32_t  seen = 0, sent = 0, dropped = 0, failed = 0;
// Frames, as distinct from records. esp_now_send() returning ESP_OK means
// the frame was *queued*, not delivered -- so queued and confirmed are
// counted separately, and the gap between them is the thing to look at.
std::atomic<uint32_t> txQueued{0},txOk{0},txFail{0};
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

bool is5(uint8_t ch) { return ch > 14; }

void park(uint8_t ch) {
    esp_wifi_set_band(is5(ch) ? WIFI_BAND_5G : WIFI_BAND_2G);
    esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
}

void onPacket(void* buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT) return;
    const wifi_promiscuous_pkt_t* p = (const wifi_promiscuous_pkt_t*)buf;
    if (p->rx_ctrl.sig_len < 24) return;
    const uint8_t* f = p->payload;
    const uint8_t sub = (f[0] >> 4) & 0x0F;
    if (sub != 8 && sub != 5) return;          // beacon / probe response

    // Nothing is queued before an assignment arrives: there is nowhere to
    // send it, and the queue would simply fill and then discard everything
    // behind it. The Core is covering this channel anyway.
    portENTER_CRITICAL(&mux);
    if (!assigned || !listening) {portEXIT_CRITICAL(&mux);return;}
    const uint8_t cur = chans[hop];
    seen++;
    mesh::Rec r{};
    memcpy(r.bssid,f+16,6);
    r.rssi = (int8_t)p->rx_ctrl.rssi;
    r.chan = cur;
    r.band = is5(cur) ? 1 : 0;
    r.ssidLen = 0;
    r.ssid[0] = 0;
    r.auth = ui::parseAuth(f + 24, ui::beaconBodyLen((int)p->rx_ctrl.sig_len));
    if (p->rx_ctrl.sig_len >= 38 && f[36] == 0) {
        uint8_t n = f[37];
        if (n > 20) n = 20;
        if (36 + 2 + f[37] <= p->rx_ctrl.sig_len) {
            for (uint8_t k = 0; k < n; k++) {
                const char c = (char)f[38 + k];
                r.ssid[k] = (c >= 32 && c < 127) ? c : '.';
            }
            r.ssidLen = n;
        }
    }
    if(!nodequeue::put(queue_,qAt,qN,r,millis()))++dropped;
    if(qN>queuePeak)queuePeak=qN;
    portEXIT_CRITICAL(&mux);
}

// Consecutive failed UNICAST sends to our Core. A unicast frame is ACKed by
// the radio, so a streak of failures means the Core is gone (a dead
// coordinator, say) rather than that one frame was unlucky. A live Core ACKs
// every report, so against a lone CYD this never builds. Broadcast sends
// (Hello, and reports before a Core is known) always report success and are
// not counted either way. The recovery itself runs in loop(), not here: this
// callback is in the Wi-Fi task and must not retune the radio.
constexpr uint8_t LOSS_STREAK = 8;
volatile uint8_t failStreak = 0;

// The last time the Core ACKed one of our unicast sends: what the status LED calls "getting
// through". Written in onSent (the Wi-Fi task) as plain stores; read only by the LED tick.
volatile uint32_t lastAckAt = 0;
volatile bool everAcked = false;
static_assert(nodeled::STALE_MS == 2 * mesh::REPORT_MS, "LED staleness is two report periods");

void onSent(const wifi_tx_info_t* info, esp_now_send_status_t st) {
    if (st == ESP_NOW_SEND_SUCCESS) txOk++; else txFail++;
    if (!haveCore || !info || !info->des_addr) return;
    if (memcmp(info->des_addr, coreMac, 6) != 0) return;     // not to the Core
    if (st == ESP_NOW_SEND_SUCCESS) { failStreak = 0; lastAckAt = millis(); everAcked = true; }
    else if (failStreak < 255) failStreak = failStreak + 1;
}

Preferences nv;

// --- status LED (XIAO only: NODE_LED_PIN comes from env:xiao-c5-node) -----------------------
// Ticked from loop(), so a hung loop shows as a frozen LED. LEDC (PWM) for the slow pulse.
bool ledEnabled = true;                  // `led on|off`, NVS key "led", default on
#if defined(NODE_LED_PIN)
#ifndef NODE_LED_ON
#define NODE_LED_ON HIGH
#endif
int ledLast = -1;                        // last brightness written; -1 = none yet
void ledWrite(uint8_t lv) {
    if (lv == ledLast) return;
    ledLast = lv;
    ledcWrite(NODE_LED_PIN, NODE_LED_ON == LOW ? 255 - lv : lv);
}
void ledBegin() {
    ledcAttach(NODE_LED_PIN, 5000, 8);
    ledWrite(0);
}
nodeled::Ticker ledTicker;
void ledTick(uint32_t now, bool show) {
    if (!show) { ledWrite(0); return; }
    ledWrite(ledTicker.step(nodeled::classify(assigned, haveCore, failStreak, everAcked, lastAckAt, now), now));
}
constexpr bool HAS_LED = true;
#else
inline void ledBegin() {}
inline void ledTick(uint32_t, bool) {}
constexpr bool HAS_LED = false;
#endif

// Which mesh this node joins (`mesh sigil` / `mesh umbravox` on the console, kept in NVS).
nodecon::Mode meshMode = nodecon::Mode::Umbravox;
nodecon::Line conLine{};

// Reads whatever the console has sent. A mode change is saved and applied by a reboot, the
// same clean re-discovery an enrolment uses; asking for the current mode changes nothing.
void pollConsole() {
    while (Serial.available() > 0) {
        const nodecon::Cmd c = nodecon::feed(conLine, (char)Serial.read());
        if (c == nodecon::Cmd::None) continue;
        if (c == nodecon::Cmd::Usage) { Serial.println("usage: mesh [sigil|umbravox] | led [on|off]"); continue; }
        if (c == nodecon::Cmd::LedShow || c == nodecon::Cmd::LedOn || c == nodecon::Cmd::LedOff) {
            if (!HAS_LED) { Serial.println("led: none on this board"); continue; }
            if (c != nodecon::Cmd::LedShow) {
                ledEnabled = c == nodecon::Cmd::LedOn;
                nv.putUChar("led", ledEnabled ? 1 : 0);
            }
            Serial.printf("led: %s\n", ledEnabled ? "on" : "off");
            continue;
        }
        if (c == nodecon::Cmd::Show) { Serial.printf("mesh: mode %s\n", nodecon::modeName(meshMode)); continue; }
        const nodecon::Mode want = c == nodecon::Cmd::SetSigil ? nodecon::Mode::Sigil : nodecon::Mode::Umbravox;
        if (want == meshMode) { Serial.printf("mesh: already %s\n", nodecon::modeName(want)); continue; }
        nv.putUChar("mode", (uint8_t)want);
        Serial.printf("mesh: switching to %s -- rebooting\n", nodecon::modeName(want));
        Serial.flush();
        delay(50);
        ESP.restart();
    }
}

void setNetId(uint8_t id) {
    mesh::netId = id;
    nv.putUChar("netid", id);           // immediate: an enrolment must survive a reboot
}

// An enrol invite (reset=0) or un-enrol command (reset=1). An OPEN node adopts
// an invite's net; any node un-enrols on a command for its OWN net. An already-
// enrolled node ignores invites, so a neighbour's CYD cannot steal it. The net
// change is applied by rebooting onto it -- a clean re-discovery from setup(),
// which parks on the report channel; the CYD's window stays open to re-adopt.
void handleEnroll(const uint8_t* data, int len) {
    if (len < (int)sizeof(mesh::Enroll)) return;
    const mesh::Enroll* e = (const mesh::Enroll*)data;
    if (e->token != mesh::ENROLL_TOKEN) return;
    uint8_t newNet;
    if (e->reset) {
        if (e->h.netId != mesh::netId || mesh::netId == 0) return;  // not ours / already open
        newNet = 0;
    } else {
        if (mesh::netId != 0 || e->h.netId == 0) return;            // only an open node adopts
        newNet = e->h.netId;
    }
    setNetId(newNet);
    Serial.printf("node: moving to network %u -- rebooting\n", (unsigned)newNet);
    delay(150);
    ESP.restart();
}

void applyAssignment(const mesh::Assign* a,const uint8_t* sender) {
    // Learn the Core's address and peer with it, so reports can go unicast.
    // A later Assign naming a DIFFERENT Core is a hand-off -- the CYD's
    // collector moving this node onto a coordinator -- so drop the old peer and
    // bind the new one, instead of latching the first Core forever (the bug
    // that stranded nodes on the CYD and defeated the coordinators).
    const rehome::Action act = rehome::decide(haveCore, coreMac, a->coreMac, sender);
    if (act == rehome::IGNORE) return;   // a stranger naming a new Core -- do not trust it
    if (act == rehome::REHOME) {
        esp_now_del_peer(coreMac);
        haveCore   = false;
        failStreak = 0;
    }
    if (act != rehome::UPDATE) {           // BIND or REHOME: (re-)peer with the named Core
        esp_now_peer_info_t p = {};
        memcpy(p.peer_addr, a->coreMac, 6);
        p.channel = 0;
        p.ifidx   = WIFI_IF_STA;
        p.encrypt = false;
        if (esp_now_add_peer(&p) == ESP_OK) {
            memcpy(coreMac, a->coreMac, 6);
            haveCore = true;
            Serial.printf("node: core is %02X:%02X:%02X:%02X:%02X:%02X, reports now unicast\n",
                          coreMac[0], coreMac[1], coreMac[2],
                          coreMac[3], coreMac[4], coreMac[5]);
        }
    }

    // A re-home gets the same fresh-start treatment as a first assignment:
    // re-park on the new slice and re-seed the report phase below.
    const bool first = !assigned || act == rehome::REHOME || nChan!=a->nChan || memcmp(chans,a->chans,nChan)!=0;
    if(act==rehome::REHOME){activeMode=false;dwellMs=DWELL_MS;appliedProfile=meshtiming::Tracking;}
    nChan = a->nChan > mesh::MAX_ASSIGN ? mesh::MAX_ASSIGN : a->nChan;
    for (int i = 0; i < nChan; i++) chans[i] = a->chans[i];
    camp = a->camp;
    if (a->reportChan) reportChan = a->reportChan;
    assigned = nChan > 0;
    if (first && assigned) {
        Serial.printf("node: assigned %u channels (%u..%u), camp=%u\n",
                      nChan, chans[0], chans[nChan - 1], (unsigned)camp);
        hop = 0;
        park(chans[0]);
        hopAt = millis();
    }
    // Report at +phaseMs into the window, so a cluster's nodes interleave
    // rather than all reporting at once. phaseMs is < REPORT_MS and 0 for a
    // lone Core, which keeps the old report-almost-now timing. Re-seed on the
    // first assignment and whenever a later one carries a different offset.
    if (assigned && (first || a->phaseMs != lastPhase)) {
        lastPhase = a->phaseMs;
        lastReport = millis() - (mesh::REPORT_MS - a->phaseMs);
    }
}

void onRecv(const esp_now_recv_info_t* info,const uint8_t* data,int len){
    if(!info || !info->src_addr || len<(int)sizeof(mesh::Hdr))return;
    const auto* h=(const mesh::Hdr*)data;
    if(h->magic!=mesh::MAGIC || h->ver!=mesh::VERSION)return;
    if(h->kind==mesh::MSG_ENROLL){handleEnroll(data,len);return;}
    meshtiming::Config c;
    if(meshtiming::config(data,len,c) && !memcmp(c.h.mac,selfMac,6)){
        portENTER_CRITICAL(&mux);pendingConfig=c;memcpy(configSender,info->src_addr,6);hasConfig=true;portEXIT_CRITICAL(&mux);return;
    }
    if(!mesh::valid(data,len,mesh::MSG_ASSIGN,sizeof(mesh::Assign)))return;
    const auto* a=(const mesh::Assign*)data;
    if(memcmp(a->h.mac,selfMac,6))return;
    portENTER_CRITICAL(&mux);pendingAssign=*a;memcpy(pendingSender,info->src_addr,6);hasAssign=true;portEXIT_CRITICAL(&mux);
}
void receivePending(){
    mesh::Assign a;meshtiming::Config c;uint8_t src[6],cs[6];bool pa,pc;
    portENTER_CRITICAL(&mux);listening=false;pa=hasAssign;pc=hasConfig;a=pendingAssign;c=pendingConfig;memcpy(src,pendingSender,6);memcpy(cs,configSender,6);hasAssign=hasConfig=false;portEXIT_CRITICAL(&mux);
    if(pa)applyAssignment(&a,src);
    if(pc && haveCore && !memcmp(cs,coreMac,6)){
        activeMode=c.active;dwellMs=c.dwellMs;appliedProfile=c.profile;
        Serial.printf("node: applied discovery=%s dwell=%u profile=%u\n",activeMode?"ACTIVE":"PASSIVE",(unsigned)dwellMs,(unsigned)c.profile);
    }
    portENTER_CRITICAL(&mux);listening=assigned;portEXIT_CRITICAL(&mux);
}
void activeRecord(const wifi_ap_record_t& ap){
    mesh::Rec r{};memcpy(r.bssid,ap.bssid,6);r.rssi=ap.rssi;r.chan=ap.primary;r.band=ap.primary>14;
    r.ssidLen=strnlen((const char*)ap.ssid,20);memcpy(r.ssid,ap.ssid,r.ssidLen);r.auth=discovery::auth(ap);
    portENTER_CRITICAL(&mux);
    ++seen;
    if(!nodequeue::put(queue_,qAt,qN,r,millis()))++dropped;
    if(qN>queuePeak)queuePeak=qN;
    portEXIT_CRITICAL(&mux);
}

// Deliver the queue: hop to the report channel, send batches, go back.
void report() {
    mesh::Rec batch[mesh::MAX_RECS];
    uint32_t  batchAt[mesh::MAX_RECS];
    int n;
    portENTER_CRITICAL(&mux);listening=false;portEXIT_CRITICAL(&mux);
    park(reportChan);
    delay(5);                                  // let the radio settle

    for (;;) {
        portENTER_CRITICAL(&mux);
        n = qN < mesh::MAX_RECS ? qN : mesh::MAX_RECS;
        for (int i = 0; i < n; i++) { batch[i] = queue_[i]; batchAt[i] = qAt[i]; }
        for (int i = n; i < qN; i++) { queue_[i - n] = queue_[i]; qAt[i - n] = qAt[i]; }
        qN -= n;
        portEXIT_CRITICAL(&mux);
        if (!n) break;

        static uint8_t seq = 0;
        mesh::Report r = {};
        r.h.magic = mesh::MAGIC;
        r.h.ver   = mesh::VERSION;
        r.h.netId = mesh::netId;
        r.h.kind  = mesh::MSG_REPORT;
        memcpy(r.h.mac, selfMac, 6);
        r.seq = seq++;
        r.count = (uint8_t)n;
        const uint32_t sendAt = millis();
        for (int i = 0; i < n; i++) {
            r.recs[i] = batch[i];
            const uint32_t age = sendAt - batchAt[i];
            r.recs[i].ageMs = (uint16_t)(age > 60000 ? 60000 : age);
        }
        // Unicast when we know where the Core is: that path is acknowledged
        // and retried by the radio. Broadcast is a fallback only.
        const uint8_t* to = haveCore ? coreMac : bcast;
        const uint32_t waitFrom = txOk + txFail;
        if (esp_now_send(to, (const uint8_t*)&r, sizeof r) == ESP_OK) {
            sent += n;
            txQueued++;
        } else {
            failed += n;++reportRejected;
        }
        // Wait for the send to complete rather than stuffing the queue.
        // ESP-NOW has a small transmit queue; filling it faster than the
        // radio drains it is how frames vanish with ESP_OK returned.
        const uint32_t until = millis() + 30;
        while ((txOk + txFail) == waitFrom && (int32_t)(millis() - until) < 0) delay(1);   // signed: safe across the millis() wrap
    }

    // Separate status packet: existing sighting reports remain byte-identical.
    // No extra channel visit; the usual listen window follows this send.
    if(haveCore){
        meshtiming::Telemetry t{};
        t.h={mesh::MAGIC,mesh::VERSION,mesh::netId,meshtiming::TELEMETRY,{0}};
        memcpy(t.h.mac,selfMac,6);t.profile=appliedProfile;t.active=activeMode;t.camp=camp;
        t.nChan=nChan;t.dwellMs=dwellMs;t.boot=bootId;t.uptime=millis();t.capacity=QUEUE;
        portENTER_CRITICAL(&mux);t.depth=qN;t.peak=queuePeak;t.drops=dropped;portEXIT_CRITICAL(&mux);
        t.reportQueued=txQueued.load();t.reportRejected=reportRejected;t.sendFailed=txFail.load();t.scanFailed=discovery::metrics().failed;
        esp_now_send(coreMac,reinterpret_cast<const uint8_t*>(&t),sizeof t);
    }

    // Stay on the report channel a short while so the recv callback can catch a
    // (re)assignment the Core broadcasts in response -- the collector's redirect
    // fires a loop-tick after our report arrives, and without this listen the
    // node would already have hopped back to sweeping and miss it (migration
    // then waits for a lucky coincidence, ~30s observed). ~60ms over a 2500ms
    // cycle is a negligible scan-time cost.
    const uint32_t listenUntil = millis() + LISTEN_MS;
    while ((int32_t)(listenUntil - millis()) > 0) delay(2);

    if (assigned) park(chans[hop]);
    portENTER_CRITICAL(&mux);listening=assigned;portEXIT_CRITICAL(&mux);
}

} // namespace

void setup() {
    ledBegin();                          // first: the XIAO LED is active-low, hold it dark
    Serial.begin(115200);
    delay(300);
    Serial.println("\nUMBRAVOX node");

    WiFi.mode(WIFI_MODE_STA);
    WiFi.disconnect();
    delay(100);
    esp_wifi_set_band_mode(WIFI_BAND_MODE_AUTO);
    esp_read_mac(selfMac, ESP_MAC_WIFI_STA);
    Serial.printf("mac   : %02X:%02X:%02X:%02X:%02X:%02X\n",
                  selfMac[0], selfMac[1], selfMac[2], selfMac[3], selfMac[4], selfMac[5]);

    nv.begin("umbravox", false);
    mesh::netId = nv.getUChar("netid", mesh::netId);     // NVS overrides the build default
    meshMode = nodecon::modeFrom(nv.getUChar("mode", 0));
    ledEnabled = nv.getUChar("led", 1) != 0;
    Serial.printf("mesh: mode %s\n", nodecon::modeName(meshMode));
    if (meshMode == nodecon::Mode::Sigil) {   // a sigil-sense core's cluster, not ours
        sigilrun::setup(selfMac);
        return;
    }
    Serial.printf("mesh: network id %u%s\n", (unsigned)mesh::netId,
                  mesh::netId == 0 ? " (open -- enrol me from a CYD)" : "");

    park(mesh::REPORT_CHAN);

    if (esp_now_init() != ESP_OK) {
        Serial.println("node: esp_now_init FAILED");
        for (;;) delay(1000);
    }
    esp_now_register_recv_cb(onRecv);
    esp_now_register_send_cb(onSent);
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, bcast, 6);
    peer.channel = 0;
    peer.ifidx   = WIFI_IF_STA;
    peer.encrypt = false;
    esp_now_add_peer(&peer);

    wifi_promiscuous_filter_t filt = {};
    filt.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
    esp_wifi_set_promiscuous_filter(&filt);
    esp_wifi_set_promiscuous_rx_cb(&onPacket);
    esp_wifi_set_promiscuous(true);

    bootId=esp_random();
    discovery::begin();
    Serial.println("node: up, waiting for an assignment");
}

void loop() {
    pollConsole();
    const uint32_t now = millis();
    ledTick(now, ledEnabled && meshMode != nodecon::Mode::Sigil);   // before any early return
    if (meshMode == nodecon::Mode::Sigil) { sigilrun::loop(); return; }
    if(discovery::service(now,activeRecord)){delay(2);return;}
    receivePending();

    if (!assigned) {
        if (now - lastHello >= HELLO_MS) {
            lastHello = now;
            mesh::Hello h = {};
            h.h.magic = mesh::MAGIC;
            h.h.ver   = mesh::VERSION;
            h.h.netId = mesh::netId;
            h.h.kind  = mesh::MSG_HELLO;
            memcpy(h.h.mac, selfMac, 6);
            h.fw = 1; h.wants5 = 1;
            esp_now_send(bcast, (const uint8_t*)&h, sizeof h);
        }
        delay(5);
        return;
    }

    if (!camp && nChan > 1 && now - hopAt >= dwellMs) {
        portENTER_CRITICAL(&mux);listening=false;portEXIT_CRITICAL(&mux);
        hop = (hop + 1) % nChan;
        park(chans[hop]);
        hopAt = now;
        portENTER_CRITICAL(&mux);listening=true;portEXIT_CRITICAL(&mux);
    }

    if (now - lastReport >= mesh::REPORT_MS) {
        lastReport = now;
        report();
        if (failStreak >= LOSS_STREAK) {
            // The Core has stopped answering. Forget it entirely -- the
            // learn-once peer guard included, or a re-Hello'd node would keep
            // unicasting the dead address -- and go back to asking for one,
            // on the channel every Core and CYD listens on.
            Serial.printf("node: core %02X:%02X:%02X silent (%u failed sends) -- "
                          "re-registering\n", coreMac[3], coreMac[4], coreMac[5],
                          (unsigned)failStreak);
            esp_now_del_peer(coreMac);
            haveCore = false;
            assigned = false;
            failStreak = 0;
            everAcked = false;
            reportChan = mesh::REPORT_CHAN;
            park(mesh::REPORT_CHAN);
            lastHello = 0;
            return;
        }
        Serial.printf("node: ch%-3u q=%-3d recs seen=%-5u sent=%-5u drop=%-4u | "
                      "frames queued=%-4u ok=%-4u fail=%-4u %s\n",
                      chans[hop], qN, (unsigned)seen, (unsigned)sent,
                      (unsigned)dropped,
                      (unsigned)txQueued, (unsigned)txOk, (unsigned)txFail,
                      haveCore ? "unicast" : "bcast");
    }
    if(activeMode)discovery::start(chans[hop],dwellMs,millis());
    delay(2);
}
