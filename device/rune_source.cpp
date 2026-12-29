#include "rune_source.h"
#if defined(UMBRAVOX_SCAN_ENGINE) || defined(UMBRAVOX_CORE)
#include "rune_cursor.h"
#include "fw_version.h"
#include "capture.h"
#include "blescan.h"
#include "meshcore.h"
#include "enroll.h"
#include "gnss.h"
#include <Arduino.h>
#include <esp_mac.h>
#include <esp_wifi.h>
#include <stdlib.h>
#include <string.h>
#if !defined(UMBRAVOX_CORE)
#include "collector.h"
#include "sdlog.h"
#include "vfiles.h"
#include "logging.h"
#include "nofixrow.h"
#include <esp_heap_caps.h>
#endif

namespace runesource {
namespace {
#if defined(UMBRAVOX_CORE) && defined(UMBRAVOX_CORE_XIAO)
constexpr const char* BOARD="umbravox-core-xiao";      // the screenless core (core_main.cpp)
#elif defined(UMBRAVOX_CORE)
constexpr const char* BOARD="umbravox-core-devkit";
#elif defined(WS_C5_28)
constexpr const char* BOARD="umbravox-ws-c5-28";
#elif defined(NM_CYD_C5)
constexpr const char* BOARD="umbravox-nm-cyd-c5";
#else
constexpr const char* BOARD="umbravox-ws-c5-35";
#endif
constexpr const char* FW="umbravox/" UMBRAVOX_VERSION_STR;

struct Device final : runesession::Source {
    // The tables' own generations (a rollover empties them). Shared by every session: when one session
    // sees a new generation its cursor restarts; another may carry on from its old index, which only
    // delays new rows to its next pass (they are newer than that pass's start, so rune_cursor offers them).
    uint32_t apTable=0, bleTable=0, staleVisits=0;
    char id[5]{};

    int nextAp(uint32_t& cursor,uint32_t& gen,bridgewire::Ap& out,uint32_t now) override {
        return runecursor::next(cursor,gen,now,[&](uint32_t& index,uint32_t& at){
            const int r=cap::bridgeNext(index,apTable,out,now,staleVisits);
            if(r>0)at=out.at;
            return r;
        });
    }
    int nextBle(uint32_t& cursor,uint32_t& gen,sigilwire::BleSight& out,uint32_t now) override {
        return runecursor::next(cursor,gen,now,[&](uint32_t& index,uint32_t& at){
            const int r=blescan::bridgeNext(index,bleTable,out,now);
            if(r>0)at=out.at;
            return r;
        });
    }
    sigilwire::Pos fix() override {
        sigilwire::Pos p;
        const uint32_t now=millis();
        p.fitted=ui::Gnss::heard(now); p.view=ui::Gnss::inView();
        if(!ui::Gnss::fresh(now))return p;
        const ui::Gnss::Fix& f=ui::Gnss::fix();
        p.valid=true; p.lat7=f.lat7; p.lon7=f.lon7; p.sats=f.used;
        // GSA mode when the receiver gave one (2 = 2D, 3 = 3D); a fresh GGA fix without GSA is at least 2D.
        const uint8_t mode=ui::Gnss::status().mode;
        p.fix=mode>=2?mode:2;
        p.alt=f.altDm/10.0f; p.speed=f.spdCms/100.0f;
        return p;
    }
    int nodes(sigilwire::NodeInfo* out,int max,int& filled) override {
        const uint32_t now=millis();
        int total=0;
#if !defined(UMBRAVOX_CORE)
        collector::PinSnap pins[meshcore::MAX_NODES];
        const int np=collector::pinSnap(pins,meshcore::MAX_NODES,now);
#endif
        for(int i=0;i<meshcore::MAX_NODES;++i){
            const meshcore::NodeRec* n=meshcore::node(i);
            if(!n||!n->live)continue;
#if !defined(UMBRAVOX_CORE)
            bool moved=false;   // sent to a coordinator; meshcore has not expired it yet
            for(int k=0;k<np&&!moved;++k)moved=!memcmp(pins[k].mac,n->mac,6);
            if(moved)continue;
#endif
            if(out&&total<max){
                sigilwire::NodeInfo& o=out[total];
                o=sigilwire::NodeInfo{};
                bridgewire::formatRuneId(o.id,sizeof o.id,n->mac);   // node short id: last two MAC bytes
                o.rx=n->recs;
                const int32_t age=int32_t(now-n->lastMs);
                o.ageS=age>0?uint32_t(age)/1000:0;
            }
            ++total;
        }
#if !defined(UMBRAVOX_CORE)
        // Nodes behind a coordinator. This handheld knows which node it sent where, not each one's records or
        // last report (those stay on the coordinator), so a listed node shows rx 0 and its coordinator's age.
        // The total is the coordinators' own counts, which are true even when the list is not.
        int listed=total<max?total:max;
        for(int i=0;i<np&&out&&listed<max;++i){
            sigilwire::NodeInfo& o=out[listed++];
            o=sigilwire::NodeInfo{};
            bridgewire::formatRuneId(o.id,sizeof o.id,pins[i].mac);
            bridgewire::formatRuneId(o.via,sizeof o.via,pins[i].coordMac);
            o.ageS=pins[i].coordAgeMs/1000;
        }
        total+=collector::carriedNodes();
        if(total<listed)total=listed;   // never claim fewer than we list
        filled=out?listed:0;            // the total can exceed the entries: carried nodes this board never pinned
#else
        filled=out?(total<max?total:max):0;
#endif
        return total;
    }
#if !defined(UMBRAVOX_CORE)
    int coords(sigilwire::CoordInfo* out,int max) override {
        collector::CoordSnap cs[4];
        const int n=collector::coordSnap(cs,max<4?max:4,millis());
        for(int i=0;i<n;++i){
            out[i]=sigilwire::CoordInfo{};
            bridgewire::formatRuneId(out[i].id,sizeof out[i].id,cs[i].mac);
            out[i].nodes=cs[i].nodes; out[i].rx=cs[i].recs; out[i].ageS=cs[i].ageMs/1000;
        }
        return n;
    }
#endif
    void counts(unsigned& wifi,unsigned& ble,int& ch) override {
        wifi=unsigned(cap::uniques()); ble=unsigned(blescan::uniques());
        uint8_t primary=0; wifi_second_chan_t second=WIFI_SECOND_CHAN_NONE;
        ch=esp_wifi_get_channel(&primary,&second)==ESP_OK?int(primary):0;
    }
    void plan(uint8_t* chans,int& n) override {
        char text[256];
        cap::bridgePlan(text,sizeof text);       // "1,6,11,36,..." or "" on overflow
        int k=0;
        for(const char* p=text;*p&&k<n;){
            char* end=nullptr;
            const long v=strtol(p,&end,10);
            if(end==p)break;
            if(v>0&&v<256)chans[k++]=uint8_t(v);
            p=*end==','?end+1:end;
        }
        n=k;
    }
    sigilwire::Info info() override {
        if(!id[0]){
            uint8_t mac[6]{};
            if(esp_read_mac(mac,ESP_MAC_BT)==ESP_OK)bridgewire::formatRuneId(id,sizeof id,mac);
            else memcpy(id,"0000",5);
        }
        sigilwire::Info in{};
        in.board=BOARD; memcpy(in.id,id,sizeof in.id); in.fw=FW;
        const uint32_t now=millis();
        in.gps=ui::Gnss::heard(now);              // a receiver, as Sigil means it; the fix has its own line
        in.pairOpen=enroll::active(now);
        in.band=2;                               // the session overrides it with the band Rune chose
#if defined(UMBRAVOX_CORE)
        in.screen=false; in.sd=false;            // no display, no card: Rune logs
#endif
        return in;
    }
    bool openEnroll() override {enroll::open(millis());return true;}
#if !defined(UMBRAVOX_CORE)
    // The handheld's logs for Rune (vfiles.h). "files" walks the two folders once (bounded) and keeps the
    // newest entries; sizes are read one per fileAt, so the pump's line budget spreads the card time.
    // Shared by the BLE and USB sessions: a second "files" rebuilds the same list.
    static constexpr int KEEP_SESSIONS=32, KEEP_CAPTURES=16;
    vfiles::Entry* ses=nullptr; vfiles::Entry* caps=nullptr; int nSes=0, nCaps=0;
    char lastName[vfiles::NAME]{}; char lastPath[vfiles::PATH]{};   // the card path readAt found for lastName
    // Read-ahead: one card read of AHEAD bytes serves ~21 chunks. The card shares the SPI bus with the panel,
    // and a 192-byte open+seek+read per chunk halved the frame rate (50 -> 22 fps on the Waveshare 3.5).
    static constexpr uint32_t AHEAD=4096;
    uint8_t* ahead=nullptr; uint32_t aheadOff=0, aheadLen=0;

    static bool keepSession(const char* name,bool dir,void* ctx){
        auto* d=static_cast<Device*>(ctx); vfiles::keepNewest(d->ses,d->nSes,KEEP_SESSIONS,name,dir); return true;
    }
    static bool keepCapture(const char* name,bool dir,void* ctx){
        auto* d=static_cast<Device*>(ctx); vfiles::keepNewest(d->caps,d->nCaps,KEEP_CAPTURES,name,dir); return true;
    }
    int listFiles() override {
        if(!sdlog::present())return -1;
        if(!ses){
            const size_t bytes=sizeof(vfiles::Entry)*(KEEP_SESSIONS+KEEP_CAPTURES);
            void* m=heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
            if(!m)m=heap_caps_malloc(bytes,MALLOC_CAP_8BIT);
            if(!m)return -1;
            ses=static_cast<vfiles::Entry*>(m); caps=ses+KEEP_SESSIONS;
        }
        nSes=nCaps=0; lastName[0]=0; aheadLen=0;
        sdlog::listNames("/umbravox/sessions",keepSession,this,sdlog::LIST_MAX);
        sdlog::listNames("/umbravox/captures",keepCapture,this,sdlog::LIST_MAX);
        int total=0;
        for(int i=0;i<nSes;++i)total+=vfiles::filesIn(vfiles::SESSIONS,ses[i]);
        for(int i=0;i<nCaps;++i)total+=vfiles::filesIn(vfiles::CAPTURES,caps[i]);
        return total;
    }
    // The first card path for `name` that is a regular file (one stat each), with its size, or false.
    static bool locate(const char* name,char* path,size_t cap,uint32_t* size=nullptr){
        char cand[2][vfiles::PATH];
        const int k=vfiles::cardPaths(name,cand);
        uint32_t sz=0;
        for(int i=0;i<k;++i)if(sdlog::statFile(cand[i],sz)){
            if(size)*size=sz;
            const size_t n=strnlen(cand[i],vfiles::PATH-1);
            if(n>=cap)return false;
            memcpy(path,cand[i],n); path[n]=0; return true;
        }
        return false;
    }
    bool fileAt(int i,char* name,size_t cap,uint32_t& size) override {
        if(!ses||i<0)return false;
        const vfiles::Entry* e=nullptr; vfiles::Folder f=vfiles::SESSIONS; int k=i;
        for(int j=0;j<nSes&&!e;++j){const int c=vfiles::filesIn(vfiles::SESSIONS,ses[j]); if(k<c)e=&ses[j]; else k-=c;}
        if(!e){f=vfiles::CAPTURES; for(int j=0;j<nCaps&&!e;++j){const int c=vfiles::filesIn(vfiles::CAPTURES,caps[j]); if(k<c)e=&caps[j]; else k-=c;}}
        if(!e||!vfiles::wireName(f,*e,k,name,cap))return false;
        char path[vfiles::PATH];
        return locate(name,path,sizeof path,&size);              // false e.g. for a session that never wrote a track
    }
    int32_t readAt(const char* name,uint32_t off,uint8_t* buf,uint32_t len) override {
        if(!sdlog::present()||!vfiles::okName(name))return -1;
        if(strcmp(name,lastName)){
            aheadLen=0;
            if(!locate(name,lastPath,sizeof lastPath)){lastName[0]=0;return -1;}
            snprintf(lastName,sizeof lastName,"%s",name);
        }
        if(!ahead){
            ahead=static_cast<uint8_t*>(heap_caps_malloc(AHEAD,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
            if(!ahead){                                            // no PSRAM to spare: read each chunk directly
                const uint32_t got=sdlog::readAt(lastPath,off,buf,len);
                if(got)return int32_t(got);
                uint32_t sz=0;
                return sdlog::statFile(lastPath,sz)&&off>=sz?0:-1;
            }
        }
        if(off<aheadOff||off>=aheadOff+aheadLen){                  // outside what is held: one card read
            aheadOff=off; aheadLen=sdlog::readAt(lastPath,off,ahead,AHEAD);
            uint32_t sz=0;
            if(!aheadLen)return sdlog::statFile(lastPath,sz)&&off>=sz?0:-1;   // nothing read: the end, or a failure
        }
        const uint32_t k=aheadOff+aheadLen-off<len?aheadOff+aheadLen-off:len;
        memcpy(buf,ahead+(off-aheadOff),k);
        return int32_t(k);
    }
    // Runs on the loop task (ble_bridge::tick, rune_usb), as noteAnchor requires. Works with no card.
    bool timeAnchor(uint32_t utc,uint32_t nowMs,uint32_t& boot) override {
        logging::noteAnchor(nowMs,utc,nofixrow::RUNE);
        boot=logging::bootId();
        return true;
    }
#endif
};
Device device;
} // namespace

runesession::Source& source(){return device;}
} // namespace runesource
#endif
