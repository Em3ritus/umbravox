// The Rune session: UMBRAVOX acting as a Sigil core, with no transport. It answers Sigil commands
// (sigilwire::parseCmd) and, from `pump`, streams records pulled from an abstract Source. The BLE
// (GATT notify) and USB (Serial) links wrap it; each owns one Session and calls reset() when the link
// drops. Pure: no Arduino, no heap, every loop bounded. Host-tested in sim/test_rune_session.cpp.
//
// Console safety: the USB port is shared with our own console, so the session stays silent until it
// sees a known Sigil command. Before that an unknown lowercase word ("help") is left to the console.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <initializer_list>
#include "sigil_wire.h"
#include "ble_bridge_protocol.h"
#include "vfiles.h"

namespace runesession {

struct Source {                       // implemented on the device by rune_source.cpp, by a fake in tests
    // 1 got one, 0 skip (nothing usable at this cursor, try the next), -1 end of pass.
    virtual int  nextAp(uint32_t& cursor, uint32_t& gen, bridgewire::Ap& out, uint32_t now) = 0;
    virtual int  nextBle(uint32_t& cursor, uint32_t& gen, sigilwire::BleSight& out, uint32_t now) = 0;
    virtual sigilwire::Pos fix() = 0;
    // Live nodes: fills out[0..filled) (filled <= max) and returns the total, which may be larger than filled
    // (more than max, or nodes a coordinator carries that this board has no entry for).
    virtual int  nodes(sigilwire::NodeInfo* out, int max, int& filled) = 0;
    // Live coordinators (the nodes behind them are in nodes(), with via). A board with none keeps this default.
    virtual int  coords(sigilwire::CoordInfo*, int) { return 0; }
    virtual void counts(unsigned& wifi, unsigned& ble, int& ch) = 0;
    virtual void plan(uint8_t* chans, int& n) = 0;               // n: capacity in, count out
    virtual sigilwire::Info info() = 0;
    virtual bool openEnroll() = 0;        // false if it cannot open now
    // The handheld's logs (vfiles.h). A board with no card keeps these defaults: "files" says "no card".
    // listFiles walks the card and returns how many indices fileAt answers (-1: no card); fileAt gives one
    // wire name and its size (false: skip it, e.g. it vanished). readAt reads up to len bytes of a wire name
    // at off: the count, 0 at the end, -1 if it does not exist or cannot be read.
    virtual int     listFiles() { return -1; }
    virtual bool    fileAt(int, char*, size_t, uint32_t&) { return false; }
    virtual int32_t readAt(const char*, uint32_t, uint8_t*, uint32_t) { return -1; }
    // time <utc>: tie this power-on's millis clock to UTC. Fills boot (this power-on's id); false: cannot.
    virtual bool    timeAnchor(uint32_t, uint32_t, uint32_t&) { return false; }
    virtual ~Source() = default;
};
using Put = bool(*)(void* ctx, const char* line);   // false = no room, try again later

constexpr int      MAX_KNOWN=24;          // node ids we track for join/lost events
constexpr int      NODE_SCAN=32;          // node list read per pump; above this, lost events wait
constexpr int      MAX_COORDS=4;          // coordinators we track (the handheld runs at most two)
constexpr uint32_t STAT_MS=5000, GPS_MS=5000;
constexpr unsigned MAX_SKIPS=64;          // Source skips (and filtered sightings) tolerated per pump call
constexpr int      MAX_CHANS=64;

struct Session {
    bool active=false, stream=false, run=true; uint8_t band=2;
    uint32_t apCur=0, apGen=0, bleCur=0, bleGen=0, statAt=0, gpsAt=0; bool hadFix=false;
    char known[MAX_KNOWN][5]{}; int nKnown=0;
    char knownC[MAX_COORDS][5]{}; int nKnownC=0;   // coordinators, for coord_join / coord_lost
    int clusterNext=-1;                     // the next node a "more" line lists after a cluster reply (-1: none)
    char pending[sigilwire::MAX_LINE]{};   // one pump line the transport refused; resent next pump
    char reply[sigilwire::MAX_LINE]{};     // one command reply the transport refused; sent before anything else
    bool bleTurn=false;                     // sightings alternate Wi-Fi / BLE
    // "files": the listing being sent (listN < 0: none). "file get": the transfer being sent.
    int listN=-1, listI=0; unsigned listSent=0;
    bool sending=false, readAny=false; char fname[vfiles::NAME]{}; uint32_t foff=0;
};

namespace detail {
// Tries a held line; true if the slot is now empty.
inline bool flush(char* slot,Put put,void* ctx){
    if(!slot[0])return true;
    if(!put(ctx,slot))return false;
    slot[0]=0;
    return true;
}
// A pump line: only called with both slots empty (pump flushes them first). If refused, held in `pending`.
inline bool emit(Session& s,const char* line,size_t n,Put put,void* ctx){
    if(!n)return false;
    if(put(ctx,line))return true;
    memcpy(s.pending,line,n+1);
    return false;
}
// A command reply. Replies do not recur (drive after stop, info after band), so they have their own slot,
// sent before `pending`, and never evict a held node event. If an older reply is still held, the newer one
// replaces it: replies describe the current state, so the latest is the one Rune needs.
inline void emitReply(Session& s,const char* line,size_t n,Put put,void* ctx){
    if(!n)return;
    if(flush(s.reply,put,ctx)&&put(ctx,line))return;
    memcpy(s.reply,line,n+1);
}
// A held Wi-Fi or BLE sighting line (these age; node events and replies do not carry a sighting time).
inline bool isSighting(const char* line){
    const size_t p=strlen(sigilwire::PREFIX);
    return !strncmp(line,sigilwire::PREFIX,p)&&
           (!strncmp(line+p,"{\"t\":\"wifi\"",11)||!strncmp(line+p,"{\"t\":\"ble\"",10));
}
inline bool isChunk(const char* line){
    const size_t p=strlen(sigilwire::PREFIX);
    return !strncmp(line,sigilwire::PREFIX,p)&&!strncmp(line+p,"{\"t\":\"vchunk\"",14);
}
// Ids are up to 4 chars; a source that fills all 5 bytes is still compared on the 4 we keep.
inline bool idEq(const char* a,const char* b){return strncmp(a,b,4)==0;}
inline int findKnown(const Session& s,const char* id){
    for(int i=0;i<s.nKnown;++i)if(idEq(s.known[i],id))return i;
    return -1;
}
inline int findKnownC(const Session& s,const char* id){
    for(int i=0;i<s.nKnownC;++i)if(idEq(s.knownC[i],id))return i;
    return -1;
}
inline bool bandOk(uint8_t band,uint8_t ch){
    if(band==0)return ch<36;
    if(band==1)return ch>=36;
    return true;
}
inline void activate(Session& s,uint32_t now){
    if(s.active)return;
    s.active=true;
    s.statAt=now-STAT_MS; s.gpsAt=now-GPS_MS;   // both due on the first pump
}
inline bool due(uint32_t now,uint32_t at,uint32_t every){return int32_t(now-at)>=int32_t(every);}
inline size_t cluster(char* out,Session& s,Source& src){
    sigilwire::NodeInfo list[NODE_SCAN];
    int filled=0;
    int total=src.nodes(list,NODE_SCAN,filled);
    if(total<0)total=0;
    const int n=filled<0?0:filled<NODE_SCAN?filled:NODE_SCAN;
    sigilwire::CoordInfo co[MAX_COORDS];
    int nc=src.coords(co,MAX_COORDS);
    nc=nc<0?0:nc>MAX_COORDS?MAX_COORDS:nc;
    // Records: the nodes' own counts plus what each coordinator delivered for the nodes behind it.
    uint32_t rx=0; for(int i=0;i<n;++i)rx+=list[i].rx;
    for(int i=0;i<nc;++i)rx+=co[i].rx;
    const sigilwire::Info in=src.info();
    int listed=0;
    const size_t len=sigilwire::fmtCluster(out,sigilwire::MAX_LINE,in.id,unsigned(total),list,n,rx,co,nc,&listed);
    s.clusterNext=len&&listed<n?listed:-1;   // the rest follow from pump
    return len;
}
inline size_t stat(char* out,const Session& s,Source& src,uint32_t now){
    unsigned w=0,b=0; int ch=0; src.counts(w,b,ch);
    return sigilwire::fmtStat(out,sigilwire::MAX_LINE,w,b,now/1000,ch,s.run);
}
} // namespace detail

// Link dropped: back to defaults, nothing pending.
inline void reset(Session& s){s=Session{};}

// One line from the link. True: the session handled it (a known Sigil command, or an unknown one once
// active). False: not ours; the caller's console keeps it. A reply that does not fit is held in `reply`.
inline bool command(Session& s,Source& src,const char* line,uint32_t now,Put put,void* ctx){
    using namespace sigilwire;
    const Parsed p=parseCmd(line);
    if(p.cmd==NONE)return false;
    if(p.cmd==UNSUPPORTED&&!s.active)return false;
    // Rune always opens with `info`. On a session that is already active this may be a new Rune on the same
    // link (USB: a port closed and opened again with no reset in between), so a sighting held for the old one,
    // which may be minutes old, is dropped (the 60 s freshness rule), and so is a reply to the old one's command.
    // A held node event is kept: it is still true, and the node is already in `known`, so it would not be sent
    // again. The stream state is kept.
    if(p.cmd==INFO&&s.active){
        if(detail::isSighting(s.pending))s.pending[0]=0;
        s.reply[0]=0;
    }
    detail::activate(s,now);
    char out[MAX_LINE]; size_t n=0;
    switch(p.cmd){
    case STREAM_ON: s.stream=true; return true;
    case STREAM_OFF: s.stream=false; return true;
    case INFO: { Info in=src.info(); in.band=s.band; n=fmtInfo(out,sizeof out,in); break; }
    case STAT: n=detail::stat(out,s,src,now); break;
    case GPS: { const Pos p=src.fix(); n=p.valid?fmtGps(out,sizeof out,p):fmtGpsStat(out,sizeof out,p); break; }
    case CLUSTER: n=detail::cluster(out,s,src); break;
    case CLUSTER_ACCEPT: src.openEnroll(); n=detail::cluster(out,s,src); break;
    case SCAN: s.run=true; n=fmtDrive(out,sizeof out,true); break;
    case STOP: s.run=false; n=fmtDrive(out,sizeof out,false); break;
    case BAND: { s.band=p.band; Info in=src.info(); in.band=s.band; n=fmtInfo(out,sizeof out,in); break; }
    case CHANS_QUERY: {
        uint8_t ch[MAX_CHANS]; int k=MAX_CHANS; src.plan(ch,k);
        if(k<0)k=0;
        if(k>MAX_CHANS)k=MAX_CHANS;
        n=fmtChans(out,sizeof out,ch,k); break;
    }
    case CHANS_SET: n=fmtChansRefused(out,sizeof out); break;   // our planner owns the channels
    case LORA: n=fmtLoraAbsent(out,sizeof out); break;
    case FILES: {
        const int k=src.listFiles();
        if(k<0){n=fmtVfiles(out,sizeof out,0,"no card");break;}
        s.listN=k; s.listI=0; s.listSent=0;           // sent from pump, then counted
        return true;
    }
    case FILE_GET:
        if(detail::isChunk(s.pending))s.pending[0]=0;   // a chunk of the job this replaces
        if(!p.arg[0]||!vfiles::okName(p.arg)){s.sending=false;n=fmtVdone(out,sizeof out,p.arg,0,"refused");break;}
        memcpy(s.fname,p.arg,sizeof s.fname); s.foff=p.off; s.sending=true; s.readAny=false;
        return true;
    case FILE_STOP:
        if(!s.sending)return true;
        s.sending=false;
        if(detail::isChunk(s.pending))s.pending[0]=0;
        n=fmtVdone(out,sizeof out,s.fname,0,"stopped");
        break;
    case TIME: {
        uint32_t boot=0;
        if(src.timeAnchor(p.utc,now,boot))n=fmtTime(out,sizeof out,boot,now);
        else n=fmtUnsupported(out,sizeof out,"time");
        break;
    }
    default: n=fmtUnsupported(out,sizeof out,p.word); break;
    }
    detail::emitReply(s,out,n,put,ctx);
    return true;
}

// At most `budget` lines. Order: a held reply, the held pump line, node join/lost events, stat (5 s), gps (5 s, with a
// fix), then, while streaming and running, alternating fresh Wi-Fi (band-filtered) and BLE sightings.
inline void pump(Session& s,Source& src,uint32_t now,unsigned budget,Put put,void* ctx){
    using namespace sigilwire;
    if(!s.active||!budget)return;
    for(char* slot:{s.reply,s.pending}){
        if(!slot[0])continue;
        if(!detail::flush(slot,put,ctx))return;
        if(!--budget)return;
    }
    char out[MAX_LINE];
    // Sends one line and spends budget. False: stop this call (refused, now held, or budget gone).
    auto send=[&](size_t n)->bool{
        if(!n)return true;              // could not format: skip it
        if(!detail::emit(s,out,n,put,ctx))return false;
        return --budget>0;
    };

    // Coordinator events, then node events.
    {
        CoordInfo co[MAX_COORDS];
        int total=src.coords(co,MAX_COORDS);
        if(total<0)total=0;
        const int n=total<MAX_COORDS?total:MAX_COORDS;
        if(total<=MAX_COORDS){           // only a full list proves a coordinator is gone
            for(int i=0;i<s.nKnownC;){
                bool live=false;
                for(int j=0;j<n&&!live;++j)live=detail::idEq(co[j].id,s.knownC[i]);
                if(live){++i;continue;}
                char id[5]; memcpy(id,s.knownC[i],5);
                memmove(s.knownC[i],s.knownC[i+1],size_t(s.nKnownC-1-i)*sizeof s.knownC[0]);
                --s.nKnownC;
                memset(s.knownC[s.nKnownC],0,sizeof s.knownC[0]);
                if(!send(fmtClusterEvent(out,sizeof out,"coord_lost",id)))return;
            }
        }
        for(int j=0;j<n;++j){
            if(!co[j].id[0]||s.nKnownC>=MAX_COORDS)continue;
            if(detail::findKnownC(s,co[j].id)>=0)continue;
            memcpy(s.knownC[s.nKnownC],co[j].id,4); s.knownC[s.nKnownC][4]=0; ++s.nKnownC;
            if(!send(fmtClusterEvent(out,sizeof out,"coord_join",s.knownC[s.nKnownC-1])))return;
        }
    }
    {
        NodeInfo list[NODE_SCAN];
        int filled=0;
        int total=src.nodes(list,NODE_SCAN,filled);
        if(total<0)total=0;
        const int n=filled<0?0:filled<NODE_SCAN?filled:NODE_SCAN;
        if(total<=NODE_SCAN||n<NODE_SCAN){   // only a list the source did not cut short proves a node is gone
            for(int i=0;i<s.nKnown;){
                bool live=false;
                for(int j=0;j<n&&!live;++j)live=detail::idEq(list[j].id,s.known[i]);
                if(live){++i;continue;}
                char id[5]; memcpy(id,s.known[i],5);
                memmove(s.known[i],s.known[i+1],size_t(s.nKnown-1-i)*sizeof s.known[0]);
                --s.nKnown;
                memset(s.known[s.nKnown],0,sizeof s.known[0]);
                if(!send(fmtClusterEvent(out,sizeof out,"node_lost",id)))return;
            }
        }
        for(int j=0;j<n;++j){
            if(!list[j].id[0]||s.nKnown>=MAX_KNOWN)continue;   // full: skipped, cluster still counts it
            if(detail::findKnown(s,list[j].id)>=0)continue;
            memcpy(s.known[s.nKnown],list[j].id,4); s.known[s.nKnown][4]=0; ++s.nKnown;
            if(!send(fmtClusterEvent(out,sizeof out,"node_join",s.known[s.nKnown-1])))return;
        }
    }

    // The rest of the last cluster reply's node list. The list is read again: a node that left since is simply
    // not sent, one that joined has its own node_join (Rune asks for cluster again).
    if(s.clusterNext>=0){
        NodeInfo list[NODE_SCAN];
        int filled=0;
        int total=src.nodes(list,NODE_SCAN,filled);
        if(total<0)total=0;
        const int n=filled<0?0:filled<NODE_SCAN?filled:NODE_SCAN;
        const int from=s.clusterNext;
        int k=0; size_t m=0;
        if(from<n)m=fmtClusterMore(out,sizeof out,list+from,n-from,&k);
        s.clusterNext=(m&&k>0&&from+k<n)?from+k:-1;   // advanced before sending: a refused line is held, not redone
        if(m&&k>0&&!send(m))return;
    }

    if(detail::due(now,s.statAt,STAT_MS)){
        s.statAt=now;
        if(!send(detail::stat(out,s,src,now)))return;
    }
    const Pos fix=src.fix();
    if(!fix.valid&&s.hadFix){                       // said once, or Rune would go on showing the last position
        s.hadFix=false; s.gpsAt=now-GPS_MS;         // and the next fix goes out at once
        if(!send(fmtGps(out,sizeof out,Pos{})))return;
    }
    if(fix.valid&&detail::due(now,s.gpsAt,GPS_MS)){
        s.hadFix=true;
        s.gpsAt=now;
        if(!send(fmtGps(out,sizeof out,fix)))return;
    }

    // The file listing, then the transfer: each card read is one line, so the budget bounds the card time.
    if(s.listN>=0){
        unsigned skips=0;
        while(s.listI<s.listN&&skips<MAX_SKIPS){
            char nm[vfiles::NAME]{}; uint32_t sz=0;
            const int i=s.listI++;
            if(!src.fileAt(i,nm,sizeof nm,sz)||!vfiles::okName(nm)){++skips;continue;}
            ++s.listSent;
            if(!send(fmtVfile(out,sizeof out,nm,sz)))return;
        }
        if(s.listI>=s.listN){
            s.listN=-1;
            if(!send(fmtVfiles(out,sizeof out,s.listSent,nullptr)))return;
        }
    }
    while(s.sending){
        uint8_t buf[vfiles::CHUNK];
        const int32_t k=src.readAt(s.fname,s.foff,buf,sizeof buf);
        if(k<=0){
            s.sending=false;
            if(!send(k<0?fmtVdone(out,sizeof out,s.fname,0,s.readAny?"read failed":"no such file")
                        :fmtVdone(out,sizeof out,s.fname,s.foff,nullptr)))return;
            break;
        }
        const uint32_t o=s.foff; s.foff+=uint32_t(k); s.readAny=true;
        if(!send(fmtVchunk(out,sizeof out,s.fname,o,buf,size_t(k))))return;
    }

    if(!(s.stream&&s.run))return;
    bool apDone=false, bleDone=false; unsigned skips=0;
    while(!(apDone&&bleDone)&&skips<MAX_SKIPS){
        const bool tryBle=apDone||(!bleDone&&s.bleTurn);
        if(tryBle){
            BleSight b; const int r=src.nextBle(s.bleCur,s.bleGen,b,now);
            if(r<0){bleDone=true;continue;}
            if(r==0||bridgewire::stale(now,b.at)){++skips;continue;}
            s.bleTurn=false;
            if(!send(fmtBle(out,sizeof out,b,fix)))return;
        }else{
            bridgewire::Ap a; const int r=src.nextAp(s.apCur,s.apGen,a,now);
            if(r<0){apDone=true;continue;}
            if(r==0||bridgewire::stale(now,a.at)||!detail::bandOk(s.band,a.channel)){++skips;continue;}
            s.bleTurn=true;
            if(!send(fmtWifi(out,sizeof out,a,fix)))return;
        }
    }
}

} // namespace runesession
