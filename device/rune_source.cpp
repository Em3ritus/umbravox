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
        if(!ui::Gnss::fresh(now))return p;
        const ui::Gnss::Fix& f=ui::Gnss::fix();
        p.valid=true; p.lat7=f.lat7; p.lon7=f.lon7; p.sats=f.used;
        // GSA mode when the receiver gave one (2 = 2D, 3 = 3D); a fresh GGA fix without GSA is at least 2D.
        const uint8_t mode=ui::Gnss::status().mode;
        p.fix=mode>=2?mode:2;
        // Altitude and speed are not parsed (ui/gnss.h): left 0, as sigil-sense sends with no data.
        return p;
    }
    int nodes(sigilwire::NodeInfo* out,int max) override {
        const uint32_t now=millis();
        int total=0;
        for(int i=0;i<meshcore::MAX_NODES;++i){
            const meshcore::NodeRec* n=meshcore::node(i);
            if(!n||!n->live)continue;
            if(out&&total<max){
                sigilwire::NodeInfo& o=out[total];
                bridgewire::formatRuneId(o.id,sizeof o.id,n->mac);   // node short id: last two MAC bytes
                o.rx=n->recs;
                const int32_t age=int32_t(now-n->lastMs);
                o.ageS=age>0?uint32_t(age)/1000:0;
            }
            ++total;
        }
        return total;
    }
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
        in.gps=ui::Gnss::fresh(now);
        in.pairOpen=enroll::active(now);
        in.band=2;                               // the session overrides it with the band Rune chose
#if defined(UMBRAVOX_CORE)
        in.screen=false; in.sd=false;            // no display, no card: Rune logs
#endif
        return in;
    }
    bool openEnroll() override {enroll::open(millis());return true;}
};
Device device;
} // namespace

runesession::Source& source(){return device;}
} // namespace runesource
#endif
