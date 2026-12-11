#include "ble_bridge.h"
// The handheld engine builds and the screenless core (UMBRAVOX_CORE, device/core_main.cpp).
#if defined(UMBRAVOX_SCAN_ENGINE) || defined(UMBRAVOX_CORE)
#include "ble_bridge_protocol.h"
#include "ble_bridge_init.h"
#include "ble_bridge_auth.h"
#include "capture.h"
#include "rune_source.h"
#include "fw_version.h"
#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <esp_random.h>
#include <atomic>
#include <stdarg.h>
#include <new>
#include <host/ble_hs.h>
#include <services/gap/ble_svc_gap.h>
#include <services/gatt/ble_svc_gatt.h>
#include <host/ble_store.h>

// The bridge streams every captured AP to whoever connects, so by default it
// requires a bonded, passkey-authenticated link (see ble_bridge_auth.h). Build with
// -DUMBRAVOX_BRIDGE_AUTH=0 only to test a phone app that cannot handle pairing.
#ifndef UMBRAVOX_BRIDGE_AUTH
#define UMBRAVOX_BRIDGE_AUTH 1
#endif

namespace blebridge {
namespace {
using namespace bridgewire;
constexpr uint16_t NO_CONN=0xffff;
std::atomic<uint16_t> connection{NO_CONN}, mtu{23};
std::atomic<unsigned> epoch{0};
std::atomic<bool> subscribed{false}, streaming{false};
std::atomic<uint8_t> selected{OFF};
portMUX_TYPE rxMux=portMUX_INITIALIZER_UNLOCKED;
struct State {
    Outbox out; Command command; char scratch[MAX_LINE]{};
    RxRing rx;   // guarded by rxMux
    unsigned seenEpoch=0;bool greeted=false,timeSynced=false;
    ChannelFilter channels;
    uint8_t band=0;uint32_t reply=1,cursor=0,generation=0,sent=0;
    uint32_t connectedAt=0,lastTx=0,roundAt=0,timeAt=0,diagAt=0,advAt=0,notifyFails=0;
    uint32_t staleVisits=0,txLines=0;
    bool roundDone=false;
    runesession::Session rune;   // RUNE mode: the Sigil session on this link (loop task only)
};
State* st=nullptr;
// Every bridge line carries the uptime in ms, so security events can be ordered against each other
// and against the phone's actions. Never pass a pairing code to this.
void blog(const char* fmt,...) __attribute__((format(printf,1,2)));
void blog(const char* fmt,...){
    char buf[160];va_list ap;va_start(ap,fmt);vsnprintf(buf,sizeof buf,fmt,ap);va_end(ap);
    Serial.printf("[%lu] bridge: %s\n",(unsigned long)millis(),buf);
}
bridgeauth::PinWindow pinWin;
bridgeauth::PairLimiter pairLimiter;
uint32_t bondsAt=0;int bondsCached=-1;   // loop task only: cached bond count
bool securityRequested=false,dropRequested=false;   // loop task only: one Security Request and at most one drop per connection
std::atomic<bool> codeShown{false};   // a pairing attempt has displayed the current code
// One code per pairing window: the stack gets a static passkey, so a phone that
// reconnects mid-pairing is asked for the same code the owner is reading. It is
// replaced (loop task) only after the window expires or a phone has paired.
uint32_t newCode(){return esp_random()%1000000;}
#if defined(UMBRAVOX_CORE)
// Screenless core: no display for a passkey, so Just Works pairing with bonding, but a NEW bond is only
// accepted while the pairing window is open (opened by the BOOT button, ble_bridge_auth.h); bonded hosts
// always reconnect. The loop task opens and ticks the window; the NimBLE host task reads it when a new bond
// is about to be stored. PairWindow is plain fields and isOpen() latches expiry, so every access is under
// pairMux, like the rx ring under rxMux.
portMUX_TYPE pairMux=portMUX_INITIALIZER_UNLOCKED;
bridgeauth::PairWindow pairWin;
bool windowOpen(uint32_t now){
    portENTER_CRITICAL(&pairMux);const bool open=bridgeauth::mayPairNew(true,pairWin,now);portEXIT_CRITICAL(&pairMux);
    return open;
}
// NimBLE's own store holds CONFIG_BT_NIMBLE_MAX_BONDS and evicts the oldest bond when it is full; we
// refuse a new bond before that point, so the owner's hosts are never dropped silently.
#if defined(CONFIG_BT_NIMBLE_MAX_BONDS)
constexpr int BOND_LIMIT=CONFIG_BT_NIMBLE_MAX_BONDS<(int)bridgeauth::MAX_BONDS?CONFIG_BT_NIMBLE_MAX_BONDS:(int)bridgeauth::MAX_BONDS;
#else
constexpr int BOND_LIMIT=(int)bridgeauth::MAX_BONDS;
#endif
// Per-link gate state, guarded by pairMux (written by the host task, read by the loop task):
//   candConn/candAt: this link is encrypted with a bond that is in the store (a bonded host restoring its
//     keys), or we just stored its bond in an open window; servable once VET_SETTLE_MS pass unrefused.
//   refused: a key write on this link was refused (sticky until connect/disconnect): never vetted.
// Just Works authenticates no address, so neither a matching peer address nor an identity address handed
// over during key distribution vets a link on its own (bridgeauth::bondWrite / mayVet).
struct Gate { uint16_t candConn=NO_CONN; uint32_t candAt=0; bool refused=false; };
Gate gate;
// The served link's handle: set by the loop task after the settle, cleared by a refusal and every link
// change. Written only under pairMux, so a refusal and the vetting store cannot interleave.
std::atomic<uint16_t> vettedConn{NO_CONN};
void gateReset(){portENTER_CRITICAL(&pairMux);gate=Gate{};vettedConn=NO_CONN;portEXIT_CRITICAL(&pairMux);}
void gateCandidate(uint16_t conn){
    portENTER_CRITICAL(&pairMux);
    if(!gate.refused){gate.candConn=conn;gate.candAt=millis();}
    portEXIT_CRITICAL(&pairMux);
}
// The host task asks the loop task to drop a link whose pairing it refused (never terminate from inside
// the store callback: the host may hold its lock there).
std::atomic<bool> dropPending{false};
void refuseLink(){
    portENTER_CRITICAL(&pairMux);gate.refused=true;gate.candConn=NO_CONN;vettedConn=NO_CONN;portEXIT_CRITICAL(&pairMux);
    // Commands queued while the link settled are never run (mayQueueWrite refuses any more on this link).
    if(st){portENTER_CRITICAL(&rxMux);st->rx.clear();portEXIT_CRITICAL(&rxMux);}
    dropPending=true;
}
bool peerBonded(const ble_addr_t& addr){
    ble_store_key_sec key{};key.peer_addr=addr;
    ble_store_value_sec value{};
    return ble_store_read_peer_sec(&key,&value)==0;
}
ble_store_write_fn* storeWrite=nullptr;   // NimBLE's own store (ble_store_config), wrapped below
// Host task. A bonded host restoring its keys writes nothing, so every key write is a pairing on this link
// and goes through the window; a bond already held under that address only waives the bond limit.
int coreStoreWrite(int type,const union ble_store_value* value){
    if(type!=BLE_STORE_OBJ_TYPE_PEER_SEC && type!=BLE_STORE_OBJ_TYPE_OUR_SEC)return storeWrite(type,value);
    const bool known=peerBonded(value->sec.peer_addr);
    int bonds=0;
    if(ble_store_util_count(BLE_STORE_OBJ_TYPE_PEER_SEC,&bonds)!=0)bonds=BOND_LIMIT;   // unknown: fail closed
    const bool open=windowOpen(millis());
    portENTER_CRITICAL(&pairMux);const bool refused=gate.refused;portEXIT_CRITICAL(&pairMux);
    if(bridgeauth::bondWrite(open,known,bonds,BOND_LIMIT,refused)==bridgeauth::BOND_REFUSE){
        const bool first=!refused;
        refuseLink();
        if(first)blog("new pairing refused: %s",!open?"the pairing window is closed (press BOOT on the core)"
                                                   :"bond limit reached (hold BOOT 5 s to forget every host)");
        return BLE_HS_EREJECT;
    }
    const int rc=storeWrite(type,value);
    const uint16_t c=connection.load();
    if(rc==0 && type==BLE_STORE_OBJ_TYPE_PEER_SEC && c!=NO_CONN){
        gateCandidate(c);
        blog("host bonded%s",known?" (replacing its old keys)":"");
    }
    return rc;
}
// Host task: the link is encrypted (a new pairing, or a bonded host restoring its keys). Only a candidate:
// a refusal of this pairing's keys may come just after this event, and tick() waits VET_SETTLE_MS for it.
class SecurityCallbacks:public BLESecurityCallbacks {
    void onAuthenticationComplete(ble_gap_conn_desc* d) override {
        if(!d)return;
        const bool known=d->sec_state.encrypted && peerBonded(d->peer_id_addr);
        if(known && d->conn_handle==connection.load())gateCandidate(d->conn_handle);
        blog("link security encrypted=%d bonded=%d known=%d",(int)d->sec_state.encrypted,(int)d->sec_state.bonded,(int)known);
    }
} securityCallbacks;
constexpr uint32_t WRITE_SEC=BLECharacteristic::PROPERTY_WRITE_ENC, READ_SEC=BLECharacteristic::PROPERTY_READ_ENC;
// Encrypted, and this very link was vetted.
bool linkSecure(uint16_t conn){
    ble_gap_conn_desc d{};
    if(conn==NO_CONN || ble_gap_conn_find(conn,&d)!=0)return false;
    return d.sec_state.encrypted && vettedConn.load()==conn;
}
// onWrite (host task): queue once encrypted and unrefused, even before vetting (bridgeauth::mayQueueWrite).
bool mayQueue(uint16_t conn){
    ble_gap_conn_desc d{};
    if(conn==NO_CONN || ble_gap_conn_find(conn,&d)!=0)return false;
    portENTER_CRITICAL(&pairMux);const bool refused=gate.refused;portEXIT_CRITICAL(&pairMux);
    return bridgeauth::mayQueueWrite(true,vettedConn.load()==conn,d.sec_state.encrypted,refused);
}
} // namespace
} // namespace blebridge
// Called from the staged BLE library's REPEAT_PAIRING handler (tools/ble_callback_library.py, core envs only)
// on the host task, before it would delete the peer's bond and re-pair. Refused with the window closed, so a
// stranger claiming a bonded host's address cannot unbond it.
extern "C" bool umbravox_core_allow_repeat_pairing(void){
    using namespace blebridge;
    if(bridgeauth::mayRepeatPairing(windowOpen(millis())))return true;
    refuseLink();
    blog("repeat pairing refused: the pairing window is closed (press BOOT on the core)");
    return false;
}
namespace blebridge {
namespace {
#else
// Encryption / authentication state of a live link, from the host stack.
bool linkSecure(uint16_t conn){
    ble_gap_conn_desc d{};
    if(conn==NO_CONN || ble_gap_conn_find(conn,&d)!=0)return false;
    return bridgeauth::mayServe(UMBRAVOX_BRIDGE_AUTH!=0,d.sec_state.encrypted,d.sec_state.authenticated);
}
// onWrite: the handheld queues only on a secure link (bridgeauth::mayQueueWrite).
bool mayQueue(uint16_t conn){return bridgeauth::mayQueueWrite(false,linkSecure(conn),false,false);}
#endif
#if defined(UMBRAVOX_CORE)
// (security callbacks above)
#elif UMBRAVOX_BRIDGE_AUTH
// Runs on the BLE host task: only record the code and the result.
class SecurityCallbacks:public BLESecurityCallbacks {
    void onPassKeyNotify(uint32_t passkey) override {
        codeShown=true;   // this code has now been used for a pairing: tick() rotates it
        if(pairLimiter.blocked(millis())){
            // Locked out: refuse the NEW pairing at the link layer, before any guess is
            // checked (a bonded phone reconnects with its stored keys and never gets here).
            const uint16_t c=connection.load();
            if(c!=NO_CONN)ble_gap_terminate(c,BLE_ERR_REM_USER_CONN_TERM);
            blog("new pairing refused: locked out");
            return;
        }
        const bool started=pinWin.offer(passkey,millis());
        if(started)blog("phone is pairing; the code is on ATTUNE > BRIDGE > LINK STATUS");   // never log the code itself
    }
    void onAuthenticationComplete(ble_gap_conn_desc* d) override {
        if(!d)return;
        blog("link security encrypted=%d authenticated=%d bonded=%d",(int)d->sec_state.encrypted,(int)d->sec_state.authenticated,(int)d->sec_state.bonded);
        if(d->sec_state.encrypted && d->sec_state.authenticated){pairLimiter.noteSuccess();pinWin.clear();}
        else{
            // A failed pairing retires its code: the window ends and tick() rotates it, so
            // no code is ever reused after a failure. Three failures also lock out new pairing.
            pinWin.clear();
            if(pairLimiter.noteFailure(millis()))blog("pairing locked out after repeated failures; try again shortly");
        }
    }
} securityCallbacks;
constexpr uint32_t WRITE_SEC=BLECharacteristic::PROPERTY_WRITE_AUTHEN, READ_SEC=BLECharacteristic::PROPERTY_READ_AUTHEN;
#else
constexpr uint32_t WRITE_SEC=0, READ_SEC=0;
#endif
BLEServer* server=nullptr; BLECharacteristic *wdTx=nullptr,*bisTx=nullptr,*bisStatus=nullptr,*runeEvt=nullptr,*runeCmd=nullptr;
BLEService *wdService=nullptr,*biscuitService=nullptr,*runeService=nullptr;
BLECharacteristic *modelInfo=nullptr,*fwInfo=nullptr;
int identityMode=-1;
char name[24]{}, runeName[24]{};
// The firmware revision a mode shows: our release in RUNE mode, the WarDriveGo sentinel otherwise.
const char* fwRevision(Mode mode){return mode==RUNE?UMBRAVOX_VERSION:FW_VERSION;}
// RUNE lines into the outbox. false (full) makes the session hold the line and retry on a later pump.
bool runePut(void*,const char* line){
    if(!st || !st->out.free())return false;
    if(strlen(line)>=MAX_LINE)return true;   // can never fit: drop it rather than hold it forever
    return st->out.put(line);
}
void clearSession(uint32_t now){
    st->out.clear();st->command.reset();st->greeted=false;st->timeSynced=false;
    st->staleVisits=st->txLines=0;st->reply=1;st->cursor=0;st->sent=0;st->band=0;st->channels=ChannelFilter{};st->roundDone=false;st->connectedAt=now;
    runesession::reset(st->rune);   // a new link or subscription: no backlog, no stream, info answered again
    streaming=false;
}
void resetRx(){if(st){portENTER_CRITICAL(&rxMux);st->rx.clear();portEXIT_CRITICAL(&rxMux);}}
class ServerCallbacks:public BLEServerCallbacks {
    void onConnect(BLEServer* s,ble_gap_conn_desc* d) override {
        if(selected==OFF || connection!=NO_CONN){s->disconnect(d->conn_handle);return;}
        connection=d->conn_handle;mtu=23;subscribed=false;resetRx();++epoch;securityRequested=dropRequested=false;
#if defined(UMBRAVOX_CORE)
        gateReset();dropPending=false;
#endif
        s->updateConnParams(d->conn_handle,24,48,0,600);
    }
    void onDisconnect(BLEServer*,ble_gap_conn_desc* d) override {
        if(connection!=d->conn_handle)return;
        connection=NO_CONN;subscribed=false;streaming=false;resetRx();++epoch;pinWin.clear();
#if defined(UMBRAVOX_CORE)
        gateReset();
#endif
    }
    void onMtuChanged(BLEServer*,ble_gap_conn_desc* d,uint16_t m) override {if(connection==d->conn_handle)mtu=m;}
} serverCallbacks;
class Callbacks:public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic* c,ble_gap_conn_desc* d) override {
        // Unpaired writes are ignored. On the core a write on an encrypted link that is still settling is
        // queued: tick() runs nothing until the link is vetted.
        if(!st || selected==OFF || connection!=d->conn_handle || !mayQueue(d->conn_handle))return;
        const bool rune=c==runeCmd;
        if(rune!=(selected==RUNE))return;
        if(!rune){
            const auto uuid=c->getUUID().toString();
            const bool biscuit=uuid==BIS_CMD;
            if(biscuit!=(selected==BISCUIT))return;
        }
        // Copy only: the Sigil session runs on the loop task (tick), never on this NimBLE host task.
        auto value=c->getValue();const size_t n=value.length();
        portENTER_CRITICAL(&rxMux);st->rx.put(epoch.load(),value.c_str(),n);portEXIT_CRITICAL(&rxMux);
    }
    void onSubscribe(BLECharacteristic* c,ble_gap_conn_desc* d,uint16_t sub) override {
        if(connection!=d->conn_handle)return;
        if((selected==WARDRIVEGO && c==wdTx)||(selected==BISCUIT && c==bisTx)||(selected==RUNE && c==runeEvt)){
            subscribed=(sub&1)!=0;resetRx();++epoch;
        }
    }
    void onRead(BLECharacteristic* c,ble_gap_conn_desc*) override {
        if(c==bisStatus)c->setValue(streaming?"{\"status\":2,\"battery\":-1}":"{\"status\":1,\"battery\":-1}");
    }
} callbacks;
bool init(){
    if(server)return server->isStarted();
    if(!BLEDevice::getInitialized())return false; // blescan owns init
    if(!st){
        void* p=heap_caps_malloc(sizeof(State),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#if defined(UMBRAVOX_CORE)
        // A core board without PSRAM: internal RAM, and say how much it took.
        if(!p && (p=heap_caps_malloc(sizeof(State),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)))
            blog("no PSRAM: bridge state (%u bytes) in internal RAM",unsigned(sizeof(State)));
#endif
        if(!p){blog("no memory for the bridge state (%u bytes)",unsigned(sizeof(State)));return false;}
        st=new(p)State{};
    }
    BLEDevice::setMTU(247);
#if defined(UMBRAVOX_CORE)
    // No display: Just Works (no MITM), bonding, LE Secure Connections. New bonds are gated in coreStoreWrite.
    BLESecurity::setAuthenticationMode(true,false,true);
    BLESecurity::setCapability(ESP_IO_CAP_NONE);
    BLEDevice::setSecurityCallbacks(&securityCallbacks);
    if(!storeWrite){storeWrite=ble_hs_cfg.store_write_cb;ble_hs_cfg.store_write_cb=coreStoreWrite;}   // before the server starts
#elif UMBRAVOX_BRIDGE_AUTH
    // Handheld shows the code, phone types it: bonding + MITM + LE Secure Connections,
    // and a random 6-digit code per pairing window.
    BLESecurity::setAuthenticationMode(true,true,true);
    BLESecurity::setCapability(ESP_IO_CAP_OUT);
    BLESecurity::setPassKey(true,newCode());   // static for the window; rotated in tick()
    BLEDevice::setSecurityCallbacks(&securityCallbacks);
#endif
    uint8_t mac[6]{};
    if(esp_read_mac(mac,ESP_MAC_BT)!=ESP_OK)return false;
    formatDeviceName(name,sizeof name,mac);
    formatRuneName(runeName,sizeof runeName,mac);
    auto* scanner=BLEDevice::getScan();
    const auto result=bridgeinit::configure(*scanner,[&]() {
    server=BLEDevice::createServer();if(!server)return false;server->setCallbacks(&serverCallbacks);server->advertiseOnDisconnect(false);
    auto* wd=server->createService(WD_SERVICE);wdService=wd;
    wdTx=wd->createCharacteristic(WD_TX,BLECharacteristic::PROPERTY_NOTIFY);wdTx->setCallbacks(&callbacks);
    for(const char* uuid:{WD_RX,WD_CTRL})wd->createCharacteristic(uuid,BLECharacteristic::PROPERTY_WRITE|BLECharacteristic::PROPERTY_WRITE_NR|WRITE_SEC)->setCallbacks(&callbacks);
    if(!wd->start())return false;
    auto* bs=server->createService(BIS_SERVICE);biscuitService=bs;
    bisTx=bs->createCharacteristic(BIS_RSP,BLECharacteristic::PROPERTY_NOTIFY);bisTx->setCallbacks(&callbacks);
    bs->createCharacteristic(BIS_CMD,BLECharacteristic::PROPERTY_WRITE|BLECharacteristic::PROPERTY_WRITE_NR|WRITE_SEC)->setCallbacks(&callbacks);
    bisStatus=bs->createCharacteristic(BIS_STA,BLECharacteristic::PROPERTY_READ|READ_SEC);bisStatus->setCallbacks(&callbacks);
    if(!bs->start())return false;
    // Sigil's service (sigil-sense ble_ctl.c): CMD write, EVT notify. No OTA characteristic, ever.
    auto* rs=server->createService(sigilwire::SVC);runeService=rs;
    runeEvt=rs->createCharacteristic(sigilwire::EVT,BLECharacteristic::PROPERTY_NOTIFY);runeEvt->setCallbacks(&callbacks);
    runeCmd=rs->createCharacteristic(sigilwire::CMD,BLECharacteristic::PROPERTY_WRITE|BLECharacteristic::PROPERTY_WRITE_NR|WRITE_SEC);runeCmd->setCallbacks(&callbacks);
    if(!rs->start())return false;
    auto* info=server->createService(BLEUUID(uint16_t(0x180a)));
    modelInfo=info->createCharacteristic(BLEUUID(uint16_t(0x2a24)),BLECharacteristic::PROPERTY_READ);
    modelInfo->setValue(identity(Mode(selected.load())).model);
    info->createCharacteristic(BLEUUID(uint16_t(0x2a29)),BLECharacteristic::PROPERTY_READ)->setValue("Umbravox");
    fwInfo=info->createCharacteristic(BLEUUID(uint16_t(0x2a26)),BLECharacteristic::PROPERTY_READ);
    fwInfo->setValue(fwRevision(Mode(selected.load())));
    if(!info->start())return false;
    server->start();
    return server->isStarted();
    });
    if(!result.configured)blog("GATT initialization failed; bridge remains off");
    if(!result.resumed)blog("BLE scan resume failed; scanner recovery remains active");
    return result.configured && result.resumed;
}
void advertise(){
    auto* adv=BLEDevice::getAdvertising();adv->stop();
    const Mode mode=Mode(selected.load());
    const char* gap=mode==BISCUIT?"Biscuit":mode==RUNE?runeName:name;
    ble_svc_gap_device_name_set(gap);
    // The 128-bit service in the advertisement, the name in the scan response (both do not fit in one).
    BLEAdvertisementData data,response;data.setFlags(6);
    data.setCompleteServices(BLEUUID(mode==BISCUIT?BIS_SERVICE:mode==RUNE?sigilwire::SVC:WD_SERVICE));response.setName(gap);
    adv->setAdvertisementData(data);adv->setScanResponseData(response);adv->setScanResponse(true);
    adv->setMinPreferred(24);adv->setMaxPreferred(48);
    if(!adv->start())blog("advertising start failed; will retry");
}
void greet(){
    if(selected==WARDRIVEGO){
        char channels[128];cap::bridgePlan(channels,sizeof channels);
        snprintf(st->scratch,sizeof st->scratch,"%s chans=%s\n",WD_CAPS,channels);
        st->out.put(st->scratch,st->reply);
        st->out.put("WD:MODE mode=wifi\n",st->reply);
        st->out.put("WD:BEGIN type=wifi interval=0 channel=auto\n",st->reply);
        snprintf(st->scratch,sizeof st->scratch,"WD:PLAN chans=%s\n",channels);st->out.put(st->scratch,st->reply);
    }else if(selected==RUNE){
        // Rune subscribed: answer as if it had asked for info (the session was reset with the link).
        runesession::command(st->rune,runesource::source(),"info",millis(),runePut,nullptr);
    }else{
        st->out.put("TIME:REQUEST:\n");st->out.put("STATUS:1:Ready\n");
    }
    st->greeted=true;st->timeAt=millis();
}
// RUNE: each write carries whole Sigil lines (normally one). At most RUNE_LINES per write are run.
constexpr int RUNE_LINES=4;
void runeCommand(const Rx& rx,uint32_t now){
    char text[sizeof(Rx::data)+1];
    const size_t n=rx.len<sizeof(Rx::data)?rx.len:sizeof(Rx::data);
    memcpy(text,rx.data,n);text[n]=0;
    char* p=text;
    for(int lines=0;p && *p && lines<RUNE_LINES;++lines){
        char* nl=strchr(p,'\n');
        if(nl)*nl=0;
        // false: not a Sigil command (empty, upper case): nothing to answer on this link.
        runesession::command(st->rune,runesource::source(),p,now,runePut,nullptr);
        p=nl?nl+1:nullptr;
    }
}
void command(const Rx& rx,uint32_t now){
    if(selected==RUNE){runeCommand(rx,now);return;}
    const int result=st->command.accept(rx.data,rx.len,now);
    if(result==0)return;
    if(result<0){st->out.put(selected==BISCUIT?"RSP:command:ERROR:malformed\n":"Malformed command",st->reply,5,1);return;}
    st->reply=st->command.id;
    const auto parsed=parse(st->command.text,Mode(selected.load()));
    if(parsed.action==STOP || parsed.action==START)discardUnsent(st->out);
    if(selected==WARDRIVEGO && st->command.framed)st->out.put("",st->reply,2);
    char reply[128];
    if(parsed.action==START){
        streaming=true;st->band=parsed.band;st->channels=parsed.channels;st->cursor=0;st->sent=0;st->roundDone=false;st->roundAt=now;
        if(selected==WARDRIVEGO)greet();
        else {snprintf(reply,sizeof reply,"RSP:%s:OK\nSTATUS:2:Scan started: %s\n",parsed.name,parsed.name);st->out.put(reply);}
    }else if(parsed.action==STOP){
        streaming=false;
        st->out.put(selected==WARDRIVEGO?"WD:END reason=stop\n":"RSP:stopscan:OK\nSTATUS:1:Ready\n",st->reply);
        if(selected==WARDRIVEGO)st->out.put("",st->reply,4);
    }else if(parsed.action==TIME_SYNC){st->timeSynced=true;}
    else if(selected==BISCUIT){snprintf(reply,sizeof reply,"RSP:%s:ERROR:unsupported\n",parsed.name[0]?parsed.name:"command");st->out.put(reply);}
    else if(parsed.action==IDENTITY){ /* WDGO phone announcement; framed ACK already queued. */ }
    else st->out.put("Unsupported command",st->reply,5,1);
}
void transmit(uint32_t now){
    if(!subscribed || connection==NO_CONN || st->seenEpoch!=epoch.load())return;
    if(uint32_t(now-st->lastTx)<15)return;
    auto* line=st->out.front();if(!line)return;
    const Mode mode=Mode(selected.load());
    BLECharacteristic* tx=mode==WARDRIVEGO?wdTx:mode==RUNE?runeEvt:bisTx;
    uint8_t packetBytes[244];size_t n=0;
    const size_t len=packet(*line,mode,mtu.load(),packetBytes,sizeof packetBytes,n);   // RUNE: unframed, like Biscuit
    if(!len)return;
    auto* buffer=ble_hs_mbuf_from_flat(packetBytes,len);
    int rc=buffer?ble_gatts_notify_custom(connection.load(),tx->getHandle(),buffer):BLE_HS_ENOMEM;
    st->lastTx=now;
    if(rc){++st->notifyFails;return;} // same bytes retained; never advance on failure
    line->offset+=n;if(line->offset==line->len){st->out.pop();++st->txLines;}
}
}
void setMode(uint8_t mode){
    if(mode>RUNE)mode=OFF;
    if(mode==selected)return;
    selected=mode;
    if(server){BLEDevice::getAdvertising()->stop();if(connection!=NO_CONN)server->disconnect(connection.load());}
    subscribed=false;streaming=false;resetRx();++epoch;
    if(mode && !init()){selected=OFF;blog("initialization unavailable");return;}
    if(st){clearSession(millis());st->seenEpoch=epoch.load();}
    blog("%s",mode==WARDRIVEGO?"WarDriveGo enabled":mode==BISCUIT?"Biscuit enabled":mode==RUNE?"Rune enabled":"off");
}
void tick(uint32_t now){
#if defined(UMBRAVOX_CORE)
    // Every pass: latch the pairing window's expiry (ble_bridge_auth.h), and drop a link whose pairing the
    // host task refused.
    portENTER_CRITICAL(&pairMux);pairWin.tick(now);portEXIT_CRITICAL(&pairMux);
    {   // The drop is consumed only with a link to drop; with none, the flag waits and onConnect clears it,
        // so it never reaches the next link. Connection is read first, so a link that replaced the refused one
        // after this read finds the flag already cleared by its onConnect.
        const uint16_t c=connection.load();
        if(c!=NO_CONN && server && dropPending.exchange(false)){server->disconnect(c);return;}   // nothing more for a refused link
    }
    {   // Vet the link once its candidate has settled with no refusal (bridgeauth::mayVet). The store is under
        // pairMux, like refuseLink's clear, so a refusal can never be overwritten by a vet that read before it.
        const uint16_t c=connection.load();
        portENTER_CRITICAL(&pairMux);
        if(c!=NO_CONN && bridgeauth::mayVet(gate.candConn==c,gate.refused,gate.candAt,now) && vettedConn.load()!=c)vettedConn=c;
        portEXIT_CRITICAL(&pairMux);
    }
#endif
    if(!st || !server || selected==OFF)return;
#if UMBRAVOX_BRIDGE_AUTH && !defined(UMBRAVOX_CORE)
    {uint32_t shown;
     // The window ended (expired, or a phone paired): the next phone gets a new code.
     if(codeShown.load() && !pinWin.get(now,shown)){codeShown=false;BLESecurity::setPassKey(true,newCode());blog("pairing code rotated");}}
#endif
    if(st->seenEpoch!=epoch.load()){clearSession(now);st->seenEpoch=epoch.load();}
    if(identityMode!=selected.load()){
        // setMode requests disconnect first; never change discovery while connected.
        if(connection!=NO_CONN)return;
        const Mode mode=Mode(selected.load());
        uint16_t handles[3]{};
        const BLEUUID wdUuid(WD_SERVICE),bisUuid(BIS_SERVICE),runeUuid(sigilwire::SVC);
        const int wdRc=ble_gatts_find_svc(&wdUuid.getNative()->u,&handles[SVC_WD]);
        const int bisRc=ble_gatts_find_svc(&bisUuid.getNative()->u,&handles[SVC_BISCUIT]);
        const int runeRc=ble_gatts_find_svc(&runeUuid.getNative()->u,&handles[SVC_RUNE]);
        const bool ok=wdRc==0 && bisRc==0 && runeRc==0 && selectServices(mode,[&](Service svc,bool visible){
            const int rc=ble_gatts_svc_set_visibility(handles[svc],visible?1:0);
            if(rc)blog("visibility handle=%u visible=%u rc=%d",handles[svc],unsigned(visible),rc);
            return rc==0;
        });
        if(wdRc || bisRc || runeRc)blog("lookup wd=%d biscuit=%d rune=%d",wdRc,bisRc,runeRc);
        if(!ok){selected=OFF;blog("service visibility failed; advertising remains off");return;}
        modelInfo->setValue(identity(mode).model);
        fwInfo->setValue(fwRevision(mode));
        ble_svc_gatt_changed(1,0xFFFF); // let bonded peers invalidate cached discovery
        identityMode=mode;
    }
    if(connection==NO_CONN){
        if(uint32_t(now-st->advAt)>=1500){st->advAt=now;if(!BLEDevice::getAdvertising()->isAdvertising())advertise();}
        return;
    }
#if UMBRAVOX_BRIDGE_AUTH || defined(UMBRAVOX_CORE)
    if(!linkSecure(connection.load())){
        // Unpaired phone: serve nothing, ask it to pair once (Android opens its
        // passkey dialog), and drop it if it never does so it cannot hold the slot.
        if(!securityRequested){
            securityRequested=true;int rc=0;const bool ok=BLESecurity::startSecurity(connection.load(),&rc);
            blog("phone connected unpaired; security request %s rc=%d",ok?"sent":"failed",rc);
        }
        // Only a connection that never secures itself is dropped. A lockout never drops a link
        // here: a bonded phone is briefly "unsecure" while it re-encrypts with its stored keys.
        if(!dropRequested && bridgeauth::pairingExpired(now,st->connectedAt)){
            dropRequested=true;server->disconnect(connection.load());   // never paired: free the slot
            blog("dropping a connection that never paired");
        }
        return;
    }
#endif
    if(!subscribed)return;
    if(!st->greeted){greet();if(selected==WARDRIVEGO){streaming=true;st->roundAt=now;}}
    { // RX control remains responsive even while notifications are congested.
        Rx rx{};bool have=false;
        portENTER_CRITICAL(&rxMux);
        have=st->rx.take(rx);
        portEXIT_CRITICAL(&rxMux);
        if(have && rx.epoch==st->seenEpoch)command(rx,now);
    }
    if(selected==RUNE){
        runesession::pump(st->rune,runesource::source(),now,2,runePut,nullptr);
        streaming=st->rune.stream && st->rune.run;
    }
    if(selected==BISCUIT && !st->timeSynced && uint32_t(now-st->timeAt)>=5000 && st->out.free()){
        st->out.put("TIME:REQUEST:\n");st->timeAt=now;
    }
    if(selected!=RUNE && streaming && apReady(now,st->connectedAt,st->out.free())){
        if(restartRound(st->roundDone,now,st->roundAt)){st->roundDone=false;st->cursor=0;st->roundAt=now;}
        {
            Ap ap;const int result=cap::bridgeNext(st->cursor,st->generation,ap,now,st->staleVisits);
            if(result<0 && !st->roundDone){st->roundDone=true;
                if(selected==WARDRIVEGO){char line[80];snprintf(line,sizeof line,"WD:STATUS aps=%lu scans=0\n",(unsigned long)st->sent);st->out.put(line,st->reply);}}
            else if(result>0 && allows(st->band,ap.channel) && st->channels.allows(ap.channel)){st->roundDone=false;if(apLine(st->scratch,sizeof st->scratch,ap,Mode(selected.load()))){st->out.put(st->scratch,st->reply);++st->sent;}}
        }
    }
    transmit(now);
    if(uint32_t(now-st->diagAt)>=10000){
        st->diagAt=now;Serial.printf("[bridge] t %lu mode %u stream %u queued %lu queue %u rx-drop %lu tx-retry %lu heap %u stale-visits %lu tx-lines %lu mtu %u\n",(unsigned long)millis(),unsigned(selected.load()),unsigned(streaming.load()),(unsigned long)st->sent,st->out.count,(unsigned long)st->rx.drops,(unsigned long)st->notifyFails,unsigned(ESP.getFreeHeap()),(unsigned long)st->staleVisits,(unsigned long)st->txLines,unsigned(mtu.load()));
    }
}
const char* deviceName(){return !name[0]?"NOT STARTED":selected==RUNE?runeName:name;}
Stats stats(){
    Stats s;s.mode=selected.load();s.connected=connection!=NO_CONN;s.streaming=streaming.load();
    {uint32_t p=0;if(pinWin.get(millis(),p))s.pin=(int32_t)p;}
    if(st && server){   // bonded-phone count, refreshed at most once a second
        const uint32_t now=millis();
        if(bondsAt==0 || (int32_t)(now-bondsAt)>=1000){int n=0;bondsCached=ble_store_util_count(BLE_STORE_OBJ_TYPE_PEER_SEC,&n)==0?n:-1;bondsAt=now?now:1;}
        s.bonds=bondsCached;
    }
    if(st){s.queued=st->out.count;s.txRetries=st->notifyFails;portENTER_CRITICAL(&rxMux);s.rxDrops=st->rx.drops;portEXIT_CRITICAL(&rxMux);}
    return s;
}
uint8_t mode(){return selected.load();}
void forgetPhones(){
    if(!st || !server)return;   // BLE stack never started: nothing is bonded through us
    const int rc=ble_store_clear();
    pinWin.clear();
#if defined(UMBRAVOX_CORE)
    portENTER_CRITICAL(&pairMux);pairWin.close();gate=Gate{};vettedConn=NO_CONN;portEXIT_CRITICAL(&pairMux);
#endif
    bondsAt=0;bondsCached=0;
    const uint16_t c=connection.load();
    if(c!=NO_CONN)server->disconnect(c);
    blog("forgot all paired phones rc=%d",rc);
}
const char* status(){return selected==OFF?"OFF":streaming?"STREAMING":connection!=NO_CONN?"CONNECTED":"ADVERTISING";}
#if defined(UMBRAVOX_CORE)
void openPairing(uint32_t now){
    portENTER_CRITICAL(&pairMux);pairWin.openFor(now,bridgeauth::PAIR_WINDOW_MS);portEXIT_CRITICAL(&pairMux);
    blog("pairing window open for %lus",(unsigned long)(bridgeauth::PAIR_WINDOW_MS/1000));
}
bool pairingOpen(uint32_t now){return windowOpen(now);}
#else
void openPairing(uint32_t){}
bool pairingOpen(uint32_t){return false;}
#endif
}
#else
namespace blebridge {const char* deviceName(){return "UNAVAILABLE";} Stats stats(){return {};} uint8_t mode(){return 0;} void setMode(uint8_t){} void tick(uint32_t){} void forgetPhones(){} const char* status(){return "UNAVAILABLE";} void openPairing(uint32_t){} bool pairingOpen(uint32_t){return false;}}
#endif
