#include "../device/ble_bridge_protocol.h"
#include "../device/ble_bridge_auth.h"
#include "../device/ble_bridge_init.h"
#include "../ui/nav.h"
#include "../ui/project.h"
#include <cassert>
#include <string>
#include <cstdio>
using namespace bridgewire;
struct FakeScanner {
    bool active=true,stopOk=true,startOk=true;int stops=0,starts=0;
    bool isScanning(){return active;}
    bool stop(){++stops;if(stopOk)active=false;return stopOk;}
    bool start(int,decltype(nullptr),bool){++starts;active=startOk;return startOk;}
};
int main(){
    // Pairing code window: shown only while a phone is pairing, then it expires.
    {bridgeauth::PinWindow w;uint32_t p=7;
     assert(!w.get(1000,p));                                              // nothing pairing: no code
     w.set(4217,1000);assert(w.get(1000,p)&&p==4217);
     assert(w.get(1000+bridgeauth::PIN_MS-1,p)&&!w.get(1000+bridgeauth::PIN_MS,p));   // expires
     w.set(0,5000);assert(w.get(5000,p)&&p==0);                           // 000000 is a valid code
     w.set(999999,5000);w.clear();assert(!w.get(5001,p));                 // cleared once paired
     w.set(123,2000);assert(w.get(1990,p)&&p==123);                       // stamped a few ms after `now` was read
     // One code per pairing window: a phone that reconnects mid-pairing must see the
     // same code, so the one the owner is typing stays right. The window ends PIN_MS
     // after it started, not after the last retry, and only then may a new code start.
     {bridgeauth::PinWindow v;
      assert(v.offer(111,1000));assert(v.get(1500,p)&&p==111);
      assert(!v.offer(222,2000));assert(v.get(2000,p)&&p==111);              // retry: same window, same code
      assert(v.get(1000+bridgeauth::PIN_MS-1,p)&&p==111);
      assert(!v.get(1000+bridgeauth::PIN_MS,p));                             // expires from the first offer
      assert(v.offer(333,1000+bridgeauth::PIN_MS)&&v.get(1000+bridgeauth::PIN_MS,p)&&p==333);   // then a new window
      v.clear();assert(v.offer(444,1000+bridgeauth::PIN_MS+5)&&v.get(1000+bridgeauth::PIN_MS+5,p)&&p==444);}   // pairing done: next phone gets a new code
     w.set(55,0xFFFFFF00u);assert(w.get(0x00000040u,p)&&p==55);           // across the 32-bit wrap
     assert(!w.get(0xFFFFFF00u+bridgeauth::PIN_MS,p));}
    // A link may carry data only when it is encrypted AND authenticated (the MITM
    // passkey), never merely encrypted ("Just Works" lets anyone in range pair).
    assert(bridgeauth::mayServe(true,true,true));
    assert(!bridgeauth::mayServe(true,true,false) && !bridgeauth::mayServe(true,false,false) && !bridgeauth::mayServe(true,false,true));
    assert(bridgeauth::mayServe(false,false,false));                      // auth switched off at build time
    // Brute-force limit: MAX_FAILS failed pairings end the window and block new ones
    // for a back-off that doubles up to BACKOFF_MAX_MS; a successful pairing resets it.
    {bridgeauth::PairLimiter L;const uint32_t B=bridgeauth::BACKOFF_BASE_MS;
     assert(!L.blocked(0));
     for(int i=0;i<bridgeauth::MAX_FAILS-1;i++)assert(!L.noteFailure(1000+i));    // a typo or two is allowed
     assert(!L.blocked(1100));
     assert(L.noteFailure(1200));assert(L.blocked(1200)&&L.blocked(1200+B-1)&&!L.blocked(1200+B));   // cap reached: blocked
     uint32_t t=1200+B;
     for(int i=0;i<bridgeauth::MAX_FAILS;i++)L.noteFailure(t+i);                   // fails again after the back-off
     uint32_t until=t+bridgeauth::MAX_FAILS-1;                                      // the capping failure; back-off doubled: 2*B
     assert(L.blocked(until+2*B-1)&&!L.blocked(until+2*B));
     for(int lvl=0;lvl<10;lvl++){t=until+bridgeauth::BACKOFF_MAX_MS+10;for(int i=0;i<bridgeauth::MAX_FAILS;i++)L.noteFailure(t+i);until=t+bridgeauth::MAX_FAILS-1;}
     assert(L.blocked(until+bridgeauth::BACKOFF_MAX_MS-1)&&!L.blocked(until+bridgeauth::BACKOFF_MAX_MS));   // capped
     L.noteSuccess();assert(!L.blocked(until+1));
     t=until+100000;for(int i=0;i<bridgeauth::MAX_FAILS;i++)L.noteFailure(t+i);
     assert(L.blocked(t+bridgeauth::MAX_FAILS-1+B-1)&&!L.blocked(t+bridgeauth::MAX_FAILS-1+B));              // back to the base back-off
     }
    // A connection that never pairs is dropped, so a stranger cannot hold the only
    // connection slot and lock the owner's phone out.
    assert(!bridgeauth::pairingExpired(1000+bridgeauth::PAIR_TIMEOUT_MS-1,1000) && bridgeauth::pairingExpired(1000+bridgeauth::PAIR_TIMEOUT_MS,1000));
    assert(!bridgeauth::pairingExpired(1000,1003));                       // connectedAt stamped just after `now`
    assert(bridgeauth::pairingExpired(bridgeauth::PAIR_TIMEOUT_MS-1,0xFFFFFFFFu) && !bridgeauth::pairingExpired(0x00000100u,0xFFFFFFFFu));  // across the wrap
    // Freshness is a signed difference: the Wi-Fi task stamps lastMs after the loop
    // sampled `now`, so a slightly-future stamp must read as fresh, and a counter
    // wrap must not turn a recent AP stale.
    assert(!stale(1000,1000) && !stale(1000,1003));
    assert(!stale(60000,0) && stale(60001,0));
    assert(!stale(5,0xFFFFFFF0u) && stale(60100u,0xFFFFFFF0u));
#if defined(NM_CYD_C5)
    const char* expectedModel="Umbravox NM CYD C5";
    assert(strstr(WD_CAPS,"board_name=Umbravox_NM_CYD_C5"));
#elif defined(WS_C5_28)
    const char* expectedModel="Umbravox WS C5 28";
#else
    const char* expectedModel="Umbravox WS C5 35";
#endif
    const uint8_t primary[6]={0x10,0xbd,0xa3,0x11,0x22,0x33};
    const uint8_t secondary[6]={0x10,0xbd,0xa3,0x44,0x55,0x66};
    char first[24],second[24];
    formatDeviceName(first,sizeof first,primary);formatDeviceName(second,sizeof second,secondary);
    assert(!strcmp(first,"Umbravox-112233") && !strcmp(second,"Umbravox-445566"));
    assert(strcmp(first,second));

    for(auto mode:{OFF,WARDRIVEGO,BISCUIT,RUNE}){
        bool vis[3]={true,true,true};int calls=0;
        assert(selectServices(mode,[&](Service svc,bool visible){++calls;vis[svc]=visible;return true;}));
        assert(vis[SVC_WD]==(mode==WARDRIVEGO) && vis[SVC_BISCUIT]==(mode==BISCUIT) && vis[SVC_RUNE]==(mode==RUNE));
        assert(int(vis[0])+int(vis[1])+int(vis[2])==(mode==OFF?0:1));
        assert(calls==(mode==OFF?3:4));
        assert(!strcmp(identity(mode).model,mode==BISCUIT?"Biscuit DIY":mode==RUNE?"UMBRAVOX":expectedModel));
        // Fail closed: every failing call stops the selection there.
        for(int fail=1;fail<=calls;++fail){int n=0;assert(!selectServices(mode,[&](Service,bool){return ++n!=fail;}));assert(n==fail);}
    }
    // Everything is hidden before anything is shown.
    {int order=0,lastHide=0,firstShow=99;
     assert(selectServices(RUNE,[&](Service,bool visible){++order;if(visible)firstShow=std::min(firstShow,order);else lastHide=order;return true;}));
     assert(lastHide<firstShow);}
    // RUNE's advertised name: UMBRAVOX- in upper case (Rune's GhostLink matcher /^Umbravox-/ must not match it)
    // and the same last two BT MAC bytes as info.id.
    {char rn[24];formatRuneName(rn,sizeof rn,primary);assert(!strcmp(rn,"UMBRAVOX-2233"));
     char id[5];formatRuneId(id,sizeof id,primary);assert(!strcmp(id,"2233"));
     const uint8_t lower[6]={0,0,0,0,0xab,0xcd};formatRuneName(rn,sizeof rn,lower);assert(!strcmp(rn,"UMBRAVOX-ABCD"));}

    {
        FakeScanner s;bool called=false;
        auto r=bridgeinit::configure(s,[&]{called=true;assert(!s.active);return true;});
        assert(called && r.configured && r.paused && r.resumed && s.active && s.stops==1 && s.starts==1);
        s={};s.active=false;
        r=bridgeinit::configure(s,[&]{assert(!s.active);return true;});
        assert(r.configured && !r.paused && !s.stops && !s.starts && !s.active);
        s={};s.stopOk=false;called=false;
        r=bridgeinit::configure(s,[&]{called=true;return true;});
        assert(!r.configured && !called && !s.starts);
        s={};r=bridgeinit::configure(s,[&]{assert(!s.active);return false;});
        assert(!r.configured && r.resumed && s.active && s.starts==1);
        s={};s.startOk=false;r=bridgeinit::configure(s,[&]{return true;});
        assert(r.configured && !r.resumed && !s.active);
    }

    assert(!strcmp(FW_VERSION,"99.99.99"));
    assert(strstr(WD_CAPS,"fw=99.99.99 ") && strstr(WD_CAPS,"ota=0 "));
#if defined(NM_CYD_C5)
    assert(strstr(WD_CAPS,"board_name=Umbravox_NM_CYD_C5"));
#elif defined(WS_C5_28)
    assert(strstr(WD_CAPS,"board_name=Umbravox_WS_C5_28"));
#else
    assert(strstr(WD_CAPS,"board_name=Umbravox_WS_C5_35"));
#endif
    assert(!restartRound(false,120000,0)); // a large table cannot starve its tail
    assert(!restartRound(true,59999,0) && restartRound(true,60000,0));
    Command c;uint8_t b[256];
    size_t n=frame(b,sizeof b,1,0x12345678,"wdstream start -wifi",20);
    assert(n==32 && u32(b+6)==0x12345678);
    assert(c.accept(b,n,0)==1 && c.framed && c.id==0x12345678);
    assert(parse(c.text,WARDRIVEGO).action==START);
    for(size_t i=2;i<n;++i)assert(c.accept(b,i,0)==-1);
    b[2]=2;assert(c.accept(b,n,0)==-1);b[2]=1;
    b[3]=3;assert(c.accept(b,n,0)==-1);b[3]=1;
    b[5]=4;assert(c.accept(b,n,0)==-1);
    n=frame(b,sizeof b,1,42,"wdstream ",9);b[5]=3;
    assert(c.accept(b,n,0)==0);
    n=frame(b,sizeof b,1,42,"start -wifi",11);b[5]=0;
    assert(c.accept(b,n,5)==1 && parse(c.text,WARDRIVEGO).action==START);
    n=frame(b,sizeof b,1,42,"wdstream ",9);b[5]=3;assert(c.accept(b,n,0)==0);
    n=frame(b,sizeof b,1,43,"start -wifi",11);b[5]=2;assert(c.accept(b,n,5)==-1);
    // Assembly cannot grow beyond the command bound, and timed-out fragments
    // cannot be joined to a later continuation.
    n=frame(b,sizeof b,1,7,"stop",4);b[5]=3;assert(c.accept(b,n,0)==0);
    b[5]=2;assert(c.accept(b,n,4000)==-1);
    std::string part(150,'x');n=frame(b,sizeof b,1,7,part.data(),part.size());b[5]=3;
    assert(c.accept(b,n,5000)==0);b[5]=2;assert(c.accept(b,n,5001)==-1);
    // Truncated, oversized, embedded NUL and command-injection inputs rejected.
    std::string huge(193,'x');assert(c.accept((const uint8_t*)huge.data(),huge.size(),0)==-1);
    const uint8_t bad[]={'s','t','o','p',0,'x'};assert(c.accept(bad,sizeof bad,0)==-1);
    assert(parse("stop\nwdstream start -wifi",WARDRIVEGO).action==INVALID);
    assert(parse("wdstream start -wifi EXTRA",WARDRIVEGO).action==UNSUPPORTED);
    assert(parse("iam a motorolaedge2024",WARDRIVEGO).action==IDENTITY);
    assert(parse("iam a ",WARDRIVEGO).action!=IDENTITY);
    assert(parse("iam a phone\nstop",WARDRIVEGO).action==INVALID);
    assert(parse("unknown command",WARDRIVEGO).action==UNSUPPORTED);
    auto selected=parse("wdstream start -wifi -ch 1,6,11,36,161",WARDRIVEGO);
    assert(selected.action==START && selected.channels.enabled);
    assert(selected.channels.allows(1) && selected.channels.allows(161));
    assert(!selected.channels.allows(2) && !selected.channels.allows(0));
    assert(parse("wdstream start -wifi",WARDRIVEGO).channels.allows(2));
    for(auto bad:{"", "0", "197", "256", "999999999", "1,", ",1", "1,,6", "-1", "1x", "1 EXTRA"}){
        std::string cmd=std::string("wdstream start -wifi -ch ")+bad;
        assert(parse(cmd.c_str(),WARDRIVEGO).action!=START);
    }
    assert(parse("CMD:wardrive5g:",BISCUIT).band==2);
    assert(parse("CMD:wardrive:",BISCUIT).band==1);
    assert(parse("CMD:wardriveall:",BISCUIT).band==0);
    assert(parse("CMD:stopscan:",BISCUIT).action==STOP);
    assert(parse("CMD:reboot:",BISCUIT).action==UNSUPPORTED);
    assert(parse("TIME:SYNC:2026-10-30",BISCUIT).action==TIME_SYNC);
    assert(allows(1,6) && !allows(1,36) && allows(2,36) && !allows(0,0));
    Ap ap;ap.mac[5]=0xab;ap.rssi=-40;ap.channel=36;ap.auth=ui::AUTH_WPA2|ui::AUTH_PSK;
    strcpy(ap.ssid,"a,b\n");char line[MAX_LINE];
    assert(apLine(line,sizeof line,ap,WARDRIVEGO));
    assert(strstr(line,"ssid_hex=612c620a") && strstr(line,"bssid=00:00:00:00:00:AB"));
    assert(apLine(line,sizeof line,ap,BISCUIT));assert(strstr(line,"DATA:AP:a_b_"));
    ap.ssid[0]=0;apLine(line,sizeof line,ap,WARDRIVEGO);assert(strstr(line,"hidden=1"));
    assert(!apLine(line,8,ap,WARDRIVEGO));
    memset(ap.ssid,'a',32);ap.ssid[32]=0;assert(apLine(line,sizeof line,ap,WARDRIVEGO));
    // Actual transmit packetizer: reassemble at default and negotiated MTUs.
    for(Mode mode:{WARDRIVEGO,BISCUIT})for(unsigned mtu:{23u,64u,247u,517u}){
        Outbox q;assert(q.put(line,123));std::string received;
        while(auto* l=q.front()){
            size_t consumed;size_t bytes=packet(*l,mode,mtu,b,244,consumed);
            assert(bytes && bytes<=mtu-3 && bytes<=244);
            const size_t hdr=mode==WARDRIVEGO?HEADER:0;
            if(hdr)assert(u32(b+6)==123 && b[3]==3 && size_t(b[10]|uint16_t(b[11])<<8)==consumed);
            // A failed notify leaves the exact same packet available for retry.
            uint8_t retry[244];size_t again;assert(packet(*l,mode,mtu,retry,sizeof retry,again)==bytes);
            assert(!memcmp(b,retry,bytes));received.append((char*)b+hdr,consumed);
            l->offset+=consumed;if(l->offset==l->len)q.pop();
        }
        assert(received==line);
    }
    {assert(!identity(RUNE).wdVisible&&!identity(RUNE).biscuitVisible&&identity(RUNE).runeVisible&&!strcmp(identity(RUNE).model,"UMBRAVOX"));
     assert(!identity(WARDRIVEGO).runeVisible&&!identity(BISCUIT).runeVisible&&!identity(OFF).runeVisible);
     assert(RUNE==3);}
    Outbox q;for(unsigned i=0;i<q.CAP;++i)assert(q.put("line\n"));
    assert(!q.put("overflow") && q.dropped==1);q.front()->offset=2;
    discardUnsent(q);assert(q.count==1 && q.front()->offset==2);
    q.clear();assert(q.put("",99,2));size_t consumed;
    assert(packet(*q.front(),WARDRIVEGO,23,b,sizeof b,consumed)==HEADER && consumed==0);
    q.clear();assert(!q.count);
    ui::Settings settings;assert(!settings.bleBridge);
    ui::applyKnobStep(settings,8,1);assert(settings.bleBridge==WARDRIVEGO);
    ui::applyKnobStep(settings,8,1);assert(settings.bleBridge==OFF);
    ui::applyKnobStep(settings,9,1);assert(settings.bridgeApp==BISCUIT && !settings.bleBridge);
    ui::applyKnobStep(settings,8,1);assert(settings.bleBridge==BISCUIT);
    ui::applyKnobStep(settings,9,1);assert(settings.bridgeApp==RUNE && settings.bleBridge==RUNE);
    ui::applyKnobStep(settings,9,1);assert(settings.bridgeApp==WARDRIVEGO && settings.bleBridge==WARDRIVEGO);
    ui::applyKnobStep(settings,9,1);ui::applyKnobStep(settings,8,1);assert(settings.bridgeApp==BISCUIT && !settings.bleBridge);
    settings.bleBridge=255;ui::clampSettings(settings);assert(!settings.bleBridge);
    for(int h:{240,320}){
        const int w=h==240?320:480;
        const auto layout=uieng::scan(w,h);assert(layout.bridge.w>=44 && layout.bridge.h>=44);
        const auto scanHits=uieng::scanHits(w,h,{});bool toggle=false;
        for(int i=0;i<scanHits.count;++i)if(scanHits.items[i].slot && !strcmp(scanHits.items[i].slot,"bridge")){
            assert(scanHits.items[i].rect==layout.bridge && scanHits.items[i].payload==9);toggle=true;
        }
        assert(toggle);
        scanpres::SceneStore store;ui::State uiState;uiproj::Chrome chrome;
        uiState.set.bleBridge=1;uiproj::scan(store,uiState,chrome);assert(store.scene().bridgeOn);
        const auto on=store.scene();uiState.set.bleBridge=0;uiproj::scan(store,uiState,chrome);
        bool status=false,body=false,field=false;scanpres::sceneDirty(w,h,on,store.scene(),status,body,&field);
        assert(status && !body);

        const int per=uieng::attuneRowsPerPage(h),page=5/per;
        const auto hits=uieng::attuneHits(h==240?320:480,h,page);
        bool found=false;for(int i=0;i<hits.count;++i)if(hits.items[i].action==uieng::Action::SettingStep && hits.items[i].payload==10)found=true;
        assert(found);
    }
    // Dense stationary burst: old 100ms producer loses fresh rows even with
    // a healthy notification sink. Exercise the production outbox admission
    // and packet fragmentation with both a normal and a small negotiated MTU.
    for(unsigned attMtu:{247u,80u}){
        auto run=[&](bool legacy){
            Outbox q; unsigned next=0,delivered=0,expired=0;
            uint32_t lastAp=0,lastTx=0;
            for(uint32_t now=0;now<120000;++now){
                if(next<1000 && apReady(now,0,q.free()) && (!legacy || now-lastAp>=100)){
                    if(now>AP_FRESH_MS){expired+=1000-next;next=1000;}
                    else { assert(q.put("WD:AP ts=0 bssid=02:00:00:00:00:01 ssid_hex=74657374 rssi=-70 ch=6 auth=WPA2 hidden=0\n"));++next;lastAp=now; }
                }
                if(q.front() && now-lastTx>=15){
                    uint8_t bytes[244];size_t consumed=0;
                    assert(packet(*q.front(),WARDRIVEGO,attMtu,bytes,sizeof bytes,consumed));
                    q.front()->offset+=consumed;lastTx=now;
                    if(q.front()->offset==q.front()->len){q.pop();++delivered;}
                }
            }
            assert(q.dropped==0);
            return std::pair<unsigned,unsigned>{delivered,expired};
        };
        const auto old=run(true),fixed=run(false);
        assert(old.first<600 && old.second>400);
        assert(fixed.first==1000 && fixed.second==0);
    }
    // Congestion must stop the producer, while startup and millis wrap remain bounded.
    assert(!apReady(4000,0,5));assert(apReady(4000,0,6));
    assert(!apReady(2999,0,12));assert(apReady(2000,UINT32_MAX-2000,12));
    // window_opens_and_expires: the screenless core's BOOT-button pairing window is
    // open for PAIR_WINDOW_MS from the press, then closes; wrap-safe like every timer.
    {using bridgeauth::PairWindow;using bridgeauth::PAIR_WINDOW_MS;
     static_assert(PAIR_WINDOW_MS==120000,"window length");
     static_assert(bridgeauth::MAX_BONDS==4 && bridgeauth::FORGET_HOLD_MS==5000,"bond limits");
     PairWindow w;assert(!w.isOpen(0)&&!w.isOpen(5000));                  // starts closed
     const uint32_t t=5000;w.openFor(t,PAIR_WINDOW_MS);
     assert(w.isOpen(t)&&w.isOpen(t+119999)&&!w.isOpen(t+120000));
     w.openFor(t,PAIR_WINDOW_MS);w.close();assert(!w.isOpen(t+1));          // closed early (bonded, or BOOT again)
     for(uint32_t s:{0xFFFFFFFFu,0xFFFFFF00u,0xFFFE0000u}){                // around the 32-bit wrap
         PairWindow v;v.openFor(s,PAIR_WINDOW_MS);
         assert(v.isOpen(s)&&v.isOpen(s+119999)&&!v.isOpen(s+120000)&&!v.isOpen(s+200000));
     }
     PairWindow e;e.openFor(0xFFFFFF00u,PAIR_WINDOW_MS);assert(e.isOpen(0x00000040u));}
    // unbonded_outside_window_refused: the headless core accepts a new (Just Works)
    // pairing only while its window is open; the handheld's passkey is its gate.
    {bridgeauth::PairWindow closed,open;open.openFor(1000,bridgeauth::PAIR_WINDOW_MS);
     assert(!bridgeauth::mayPairNew(true,closed,1000));
     assert(bridgeauth::mayPairNew(true,open,1000));
     assert(!bridgeauth::mayPairNew(true,open,1000+bridgeauth::PAIR_WINDOW_MS));   // expired
     assert(bridgeauth::mayPairNew(false,closed,1000));
     assert(bridgeauth::mayPairNew(false,open,1000));}
    // An expired window must stay closed: the signed compare would read open again
    // 2^31 ms later, so expiry latches (on a query, or on the loop's tick()).
    {bridgeauth::PairWindow w;w.openFor(1000,bridgeauth::PAIR_WINDOW_MS);const uint32_t until=1000+bridgeauth::PAIR_WINDOW_MS;
     assert(!w.isOpen(until+1));                                             // queried once after expiry
     assert(!w.isOpen(until+0x80000001u)&&!bridgeauth::mayPairNew(true,w,until+0x80000001u));
     bridgeauth::PairWindow k;k.openFor(1000,bridgeauth::PAIR_WINDOW_MS);
     k.tick(until-1);assert(k.open);k.tick(until);assert(!k.open);           // tick() alone latches it
     assert(!k.isOpen(until+0x80000001u)&&!bridgeauth::mayPairNew(true,k,until+0x80000001u));}
    // The command ring: Rune's opening burst (7 lines) fits with room to spare, FIFO, full drops count,
    // and clear() (a refused or dropped link) empties it.
    {bridgewire::RxRing r;bridgewire::Rx x{};
     static_assert(bridgewire::RX_SLOTS>=8,"Rune sends 7 lines on connect");
     const char* burst[]={"info","gps","batt","sd","cluster","stream on","ping","x"};
     for(unsigned i=0;i<bridgewire::RX_SLOTS;++i)assert(r.put(3,burst[i%8],strlen(burst[i%8])));
     assert(!r.put(3,"over",4)&&r.drops==1);                                // full: dropped and counted
     assert(!r.put(3,"",0)&&r.drops==2);                                    // empty write
     uint8_t big[sizeof(bridgewire::Rx::data)+1]{};assert(!r.put(3,big,sizeof big)&&r.drops==3);
     assert(r.take(x)&&x.epoch==3&&x.len==4&&!memcmp(x.data,"info",4));
     assert(r.take(x)&&x.len==3&&!memcmp(x.data,"gps",3));
     assert(r.put(4,"next",4));                                             // wraps
     unsigned n=0;while(r.take(x))++n;assert(n==bridgewire::RX_SLOTS-1&&x.epoch==4&&!memcmp(x.data,"next",4));
     assert(r.put(5,"a",1)&&r.put(5,"b",1));r.clear();assert(!r.take(x)&&r.count==0);
     assert(r.put(6,"c",1)&&r.take(x)&&x.data[0]=='c');}
    puts("bridge protocol, bounds, fragmentation, packet retry, queues and UI: PASS");
}
