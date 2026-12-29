// The transport-free Rune session (device/rune_session.h): which @SIGIL lines go out, when, and in
// what order, pulled from a fake Source and pushed into a recording Put.
#include "../device/rune_session.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace runesession;
using sigilwire::Pos; using sigilwire::BleSight; using sigilwire::NodeInfo; using sigilwire::Info; using sigilwire::CoordInfo;

struct FakeSource : Source {
    std::vector<bridgewire::Ap> aps; std::vector<BleSight> bles; std::vector<NodeInfo> nodeList; std::vector<CoordInfo> coordList;
    int carriedOnly=0;   // nodes counted in the total but not in the list (carried by a coordinator, never pinned here)
    Pos pos; int enrolls=0; bool alwaysSkip=false; int calls=0;
    int nextAp(uint32_t& cur,uint32_t&,bridgewire::Ap& out,uint32_t) override{
        ++calls;
        if(alwaysSkip)return 0;
        if(cur>=aps.size()){cur=0;return -1;}
        out=aps[cur++];return 1;
    }
    int nextBle(uint32_t& cur,uint32_t&,BleSight& out,uint32_t) override{
        ++calls;
        if(alwaysSkip)return 0;
        if(cur>=bles.size()){cur=0;return -1;}
        out=bles[cur++];return 1;
    }
    Pos fix() override{return pos;}
    int nodes(NodeInfo* out,int max,int& filled) override{
        filled=0;
        for(int i=0;i<max&&i<int(nodeList.size());++i)out[filled++]=nodeList[i];
        return int(nodeList.size())+carriedOnly;
    }
    int coords(CoordInfo* out,int max) override{
        for(int i=0;i<max&&i<int(coordList.size());++i)out[i]=coordList[i];
        return int(coordList.size());
    }
    void counts(unsigned& w,unsigned& b,int& ch) override{w=unsigned(aps.size());b=unsigned(bles.size());ch=6;}
    void plan(uint8_t* c,int& n) override{const uint8_t p[]={1,6,11,36};int k=n<4?n:4;memcpy(c,p,size_t(k));n=k;}
    Info info() override{Info in{}; in.board="umbravox-ws35"; memcpy(in.id,"1A2B",5); in.fw="umbravox/test"; in.gps=true; in.pairOpen=false; in.band=2; return in;}
    bool openEnroll() override{++enrolls;return true;}
    uint32_t anchorUtc=0, anchorMs=0; int anchors=0; bool anchorOk=false;
    bool timeAnchor(uint32_t utc,uint32_t nowMs,uint32_t& boot) override{
        ++anchors; anchorUtc=utc; anchorMs=nowMs; boot=42; return anchorOk;
    }
    // The card: wire name -> contents. noCard: listFiles says there is none. failAt: reads at or past it fail.
    std::vector<std::pair<std::string,std::string>> card; bool noCard=false; long failAt=-1; int reads=0;
    std::vector<int> unlisted;                          // indices fileAt skips (a file that vanished)
    int listFiles() override{return noCard?-1:int(card.size());}
    bool fileAt(int i,char* name,size_t cap,uint32_t& size) override{
        if(i<0||i>=int(card.size()))return false;
        for(int u:unlisted)if(u==i)return false;
        snprintf(name,cap,"%s",card[size_t(i)].first.c_str()); size=uint32_t(card[size_t(i)].second.size());
        return true;
    }
    int32_t readAt(const char* name,uint32_t off,uint8_t* buf,uint32_t len) override{
        ++reads;
        for(auto& f:card)if(f.first==name){
            if(failAt>=0&&long(off)>=failAt)return -1;
            if(off>=f.second.size())return 0;
            const uint32_t k=uint32_t(f.second.size()-off)<len?uint32_t(f.second.size()-off):len;
            memcpy(buf,f.second.data()+off,k); return int32_t(k);
        }
        return -1;
    }
};

struct Rec { std::vector<std::string> lines; int cap=-1; };   // cap<0: unlimited; 0: refuses
static bool put(void* ctx,const char* line){
    Rec* r=static_cast<Rec*>(ctx);
    if(r->cap==0)return false;
    if(r->cap>0)--r->cap;
    r->lines.push_back(line);
    return true;
}
static bool has(const std::string& s,const char* sub){return s.find(sub)!=std::string::npos;}
static int count(const Rec& r,const char* sub){int n=0;for(auto& l:r.lines)if(has(l,sub))++n;return n;}
static bool wellFormed(const Rec& r){
    for(auto& l:r.lines)if(l.compare(0,8,"@SIGIL {")||l.size()<10||l.substr(l.size()-2)!="}\n")return false;
    return true;
}

static bridgewire::Ap ap(uint8_t last,uint8_t ch,uint32_t at){
    bridgewire::Ap a; const uint8_t m[6]={0xde,0xad,0xbe,0xef,0x01,last};
    memcpy(a.mac,m,6); snprintf(a.ssid,sizeof a.ssid,"net%u",unsigned(last)); a.rssi=-61; a.channel=ch; a.at=at;
    return a;
}
static BleSight ble(uint8_t last,uint32_t at){
    BleSight b; const uint8_t m[6]={0xaa,0xbb,0xcc,0xdd,0xee,last};
    memcpy(b.mac,m,6); snprintf(b.name,sizeof b.name,"tag%u",unsigned(last)); b.rssi=-70; b.at=at;
    return b;
}
static NodeInfo node(const char* id){NodeInfo n; snprintf(n.id,sizeof n.id,"%.4s",id); n.rx=3; n.ageS=1; return n;}
static FakeSource withData(uint32_t now){
    FakeSource s;
    s.aps={ap(1,6,now),ap(2,36,now),ap(3,11,now)};
    s.bles={ble(1,now),ble(2,now)};
    return s;
}
// Active, streaming session with the stat/gps tick already used up at `now`.
static Session streaming(FakeSource& src,Rec& r,uint32_t now){
    Session s;
    assert(command(s,src,"info",now,put,&r));
    assert(command(s,src,"stream on",now,put,&r));
    pump(s,src,now,1,put,&r);          // the first stat
    r.lines.clear();
    return s;
}

static void usb_session_silent_until_sigil_command(){
    uint32_t now=10000; FakeSource src=withData(now); src.pos.valid=true; src.pos.lat7=515000000;
    Session s; Rec r;
    for(int i=0;i<100;++i)pump(s,src,now+uint32_t(i)*100,8,put,&r);
    assert(r.lines.empty());
    assert(!command(s,src,"SDCAT 3",now,put,&r));
    for(int i=0;i<10;++i)pump(s,src,now+20000,8,put,&r);
    assert(r.lines.empty() && !s.active);
    assert(command(s,src,"info",now,put,&r));
    assert(s.active && r.lines.size()==1 && has(r.lines[0],"\"t\":\"info\""));
    pump(s,src,now,8,put,&r);
    assert(count(r,"\"t\":\"stat\"")==1);
    assert(count(r,"\"t\":\"wifi\"")==0 && count(r,"\"t\":\"ble\"")==0);   // stream not on
    assert(wellFormed(r));
}

static void command_return_owns_line(){
    uint32_t now=5000; FakeSource src=withData(now); Session s; Rec r;
    assert(!command(s,src,"help",now,put,&r));          // UNSUPPORTED while not active: the console's
    assert(r.lines.empty() && !s.active);
    assert(!command(s,src,"SDCAT 3",now,put,&r));       // NONE
    assert(r.lines.empty() && !s.active);
    assert(command(s,src,"info",now,put,&r));
    r.lines.clear();
    assert(command(s,src,"ota",now,put,&r));
    assert(r.lines.size()==1 && has(r.lines[0],"\"t\":\"err\""));
    r.lines.clear();
    assert(!command(s,src,"SDCAT 3",now,put,&r));       // NONE stays the console's when active too
    assert(r.lines.empty());
}

static void stream_gates_sightings(){
    uint32_t now=10000; FakeSource src=withData(now); Rec r; Session s;
    assert(command(s,src,"info",now,put,&r));
    pump(s,src,now,1,put,&r); r.lines.clear();
    for(int i=0;i<5;++i)pump(s,src,now,16,put,&r);
    assert(count(r,"\"t\":\"wifi\"")==0 && count(r,"\"t\":\"ble\"")==0);
    assert(command(s,src,"stream on",now,put,&r));
    assert(r.lines.empty());                             // flag only
    pump(s,src,now,16,put,&r);
    assert(count(r,"\"t\":\"wifi\"")>=1 && count(r,"\"t\":\"ble\"")>=1);
    r.lines.clear();
    assert(command(s,src,"stop",now,put,&r));
    assert(r.lines.size()==1 && has(r.lines[0],"\"t\":\"drive\",\"run\":false") && !s.run);
    r.lines.clear();
    for(int i=0;i<5;++i)pump(s,src,now,16,put,&r);
    assert(count(r,"\"t\":\"wifi\"")==0 && count(r,"\"t\":\"ble\"")==0);
    assert(command(s,src,"scan",now,put,&r));
    assert(r.lines.size()==1 && has(r.lines[0],"\"t\":\"drive\",\"run\":true") && s.run);
    r.lines.clear();
    pump(s,src,now,16,put,&r);
    assert(count(r,"\"t\":\"wifi\"")>=1 && count(r,"\"t\":\"ble\"")>=1);
    // alternating: the first two sightings are one of each
    assert(has(r.lines[0],"\"t\":\"wifi\"")!=has(r.lines[1],"\"t\":\"wifi\""));
    assert(wellFormed(r));
}

static void stale_never_sent(){
    uint32_t now=200000; FakeSource src; src.aps={ap(9,6,now-61000),ap(1,6,now)}; src.bles={ble(9,now-61000)};
    Rec r; Session s=streaming(src,r,now);
    for(int i=0;i<10;++i)pump(s,src,now,16,put,&r);
    assert(count(r,"DE:AD:BE:EF:01:09")==0 && count(r,"AA:BB:CC:DD:EE:09")==0);
    assert(count(r,"DE:AD:BE:EF:01:01")>=1);
}

static void positions_follow_fix(){
    uint32_t now=10000; FakeSource src=withData(now);
    src.pos.valid=true; src.pos.lat7=515000000; src.pos.lon7=-1000000; src.pos.fix=3;
    Rec r; Session s=streaming(src,r,now);
    pump(s,src,now,16,put,&r);
    int n=0;
    for(auto& l:r.lines)if(has(l,"\"t\":\"wifi\"")||has(l,"\"t\":\"ble\"")){++n;assert(has(l,"\"lat\""));}
    assert(n>0);
    r.lines.clear(); src.pos.valid=false;
    pump(s,src,now,16,put,&r);
    n=0;
    for(auto& l:r.lines)if(has(l,"\"t\":\"wifi\"")||has(l,"\"t\":\"ble\"")){++n;assert(!has(l,"\"lat\""));}
    assert(n>0);
}

static void band_filters_export_only(){
    uint32_t now=10000; FakeSource src=withData(now); Rec r; Session s=streaming(src,r,now);
    assert(command(s,src,"{\"cmd\":\"band\",\"v\":\"5g\"}",now,put,&r));
    assert(r.lines.size()==1 && has(r.lines[0],"\"t\":\"info\"") && has(r.lines[0],"\"band\":\"5g\""));
    r.lines.clear();
    for(int i=0;i<5;++i)pump(s,src,now,16,put,&r);
    int w=0;
    for(auto& l:r.lines)if(has(l,"\"t\":\"wifi\"")){++w;assert(has(l,"\"ch\":36,"));}
    assert(w>=1);
    assert(count(r,"\"t\":\"ble\"")>=1);                 // BLE has no band
    r.lines.clear();
    assert(command(s,src,"band 2g4",now,put,&r));
    r.lines.clear();
    for(int i=0;i<5;++i)pump(s,src,now,16,put,&r);
    assert(count(r,"\"ch\":36,")==0 && count(r,"\"ch\":6,")>=1 && count(r,"\"ch\":11,")>=1);
}

static void node_events_once_per_change(){
    uint32_t now=10000; FakeSource src; Rec r; Session s=streaming(src,r,now);
    src.nodeList={node("AAAA"),node("BBBB")};
    pump(s,src,now,16,put,&r);
    assert(count(r,"\"ev\":\"node_join\"")==2 && count(r,"\"node\":\"AAAA\"")==1 && count(r,"\"node\":\"BBBB\"")==1);
    r.lines.clear();
    pump(s,src,now,16,put,&r);
    assert(r.lines.empty());
    src.nodeList={node("AAAA")};
    pump(s,src,now,16,put,&r);
    assert(r.lines.size()==1 && has(r.lines[0],"\"ev\":\"node_lost\"") && has(r.lines[0],"\"node\":\"BBBB\""));
    r.lines.clear();
    // 30 nodes: 24 fit in `known`, the rest are skipped, but cluster still counts all 30
    src.nodeList.clear();
    char id[8];
    for(int i=0;i<30;++i){snprintf(id,sizeof id,"N%03d",i);src.nodeList.push_back(node(id));}
    for(int i=0;i<10;++i)pump(s,src,now,8,put,&r);    // budget forces several calls
    assert(count(r,"\"ev\":\"node_lost\"")==1);          // AAAA
    assert(count(r,"\"ev\":\"node_join\"")==24);
    assert(s.nKnown==24);
    for(int i=0;i<24;++i){snprintf(id,sizeof id,"\"N%03d\"",i);assert(count(r,id)==1);}
    r.lines.clear();
    pump(s,src,now,16,put,&r);
    assert(r.lines.empty());
    assert(command(s,src,"cluster",now,put,&r));
    assert(r.lines.size()==1 && has(r.lines[0],"\"nodes\":30,"));
    for(int i=0;i<10;++i)pump(s,src,now,8,put,&r);        // the rest of the list, in "more" lines
    assert(count(r,"\"ev\":\"more\"")>=1);
    r.lines.clear();
    // churn: first 10 leave, so 10 lost; the 6 skipped earlier now fit
    src.nodeList.erase(src.nodeList.begin(),src.nodeList.begin()+10);
    for(int i=0;i<10;++i)pump(s,src,now,8,put,&r);
    assert(count(r,"\"ev\":\"node_lost\"")==10 && count(r,"\"ev\":\"node_join\"")==6);
    assert(s.nKnown==20);
    for(int i=0;i<10;++i){snprintf(id,sizeof id,"\"N%03d\"",i);assert(count(r,id)==1);}
    for(int i=24;i<30;++i){snprintf(id,sizeof id,"\"N%03d\"",i);assert(count(r,id)==1);}
    assert(wellFormed(r));
}

static CoordInfo coord(const char* id,uint32_t nodes,uint32_t rx){CoordInfo c; snprintf(c.id,sizeof c.id,"%.4s",id); c.nodes=nodes; c.rx=rx; c.ageS=2; return c;}
static NodeInfo behind(const char* id,const char* via){NodeInfo n=node(id); n.rx=0; snprintf(n.via,sizeof n.via,"%.4s",via); return n;}

static void cluster_reports_the_tree(){
    uint32_t now=10000; FakeSource src; Rec r; Session s;
    src.nodeList={node("AAAA"),behind("BBBB","9F00"),behind("CCCC","9F00")};
    src.coordList={coord("9F00",2,500)};
    assert(command(s,src,"cluster",now,put,&r));
    assert(r.lines.size()==1 && wellFormed(r));
    const std::string& l=r.lines[0];
    assert(has(l,"\"nodes\":3,") && has(l,"\"rx\":503,"));            // direct rx + what the coordinator delivered
    assert(has(l,"\"coords\":[{\"id\":\"9F00\",\"nodes\":2,\"rx\":500,\"age\":2}]"));
    assert(has(l,"{\"id\":\"AAAA\",\"rx\":3,\"age\":1}") && has(l,"{\"id\":\"BBBB\",\"rx\":0,\"age\":1,\"via\":\"9F00\"}"));
}

// 12 nodes behind a coordinator do not fit one line: the reply lists what fits and "more" lines follow from
// pump, so Rune sees every node exactly once.
static void cluster_rest_follows_in_more_lines(){
    uint32_t now=10000; FakeSource src; Rec r; Session s=streaming(src,r,now);
    char id[8];
    for(int i=0;i<12;++i){snprintf(id,sizeof id,"N%03d",i); src.nodeList.push_back(behind(id,"9F00"));}
    src.coordList={coord("9F00",12,500)};
    for(int i=0;i<10;++i)pump(s,src,now,32,put,&r);   // the join events first
    r.lines.clear();
    assert(command(s,src,"cluster",now,put,&r));
    assert(r.lines.size()==1 && has(r.lines[0],"\"nodes\":12,"));
    for(int i=0;i<10;++i)pump(s,src,now,2,put,&r);
    assert(count(r,"\"ev\":\"more\"")>=1 && wellFormed(r));
    // Every line but the last says more follows; the last does not.
    for(size_t i=0;i+1<r.lines.size();++i)assert(has(r.lines[i],"\"more\":true"));
    assert(!has(r.lines.back(),"\"more\":true"));
    for(int i=0;i<12;++i){snprintf(id,sizeof id,"\"N%03d\"",i); assert(count(r,id)==1);}
    r.lines.clear();
    pump(s,src,now,8,put,&r);
    assert(r.lines.empty());                              // done: nothing more
    // A refused "more" line is held and resent, not skipped.
    assert(command(s,src,"cluster",now,put,&r)); r.lines.clear();
    Rec full; full.cap=0;
    pump(s,src,now,8,put,&full);
    assert(strstr(s.pending,"\"ev\":\"more\""));
    for(int i=0;i<10;++i)pump(s,src,now,8,put,&r);
    int listedMore=0; for(int i=0;i<12;++i){snprintf(id,sizeof id,"\"N%03d\"",i); listedMore+=count(r,id);}
    assert(listedMore>0 && listedMore<12);               // the nodes the first line did not hold, once each
    // Everything fits: no "more" line at all. A reset forgets a paging in progress.
    src.nodeList.resize(2); r.lines.clear();
    assert(command(s,src,"cluster",now,put,&r));
    for(int i=0;i<5;++i)pump(s,src,now,8,put,&r);
    assert(count(r,"\"ev\":\"more\"")==0);
    src.nodeList.clear();
    for(int i=0;i<12;++i){snprintf(id,sizeof id,"N%03d",i); src.nodeList.push_back(behind(id,"9F00"));}
    assert(command(s,src,"cluster",now,put,&r));
    reset(s); assert(s.clusterNext<0);
}

static void coord_events_once_per_change(){
    uint32_t now=10000; FakeSource src; Rec r; Session s=streaming(src,r,now);
    src.coordList={coord("9F00",0,0),coord("9F01",0,0)};
    pump(s,src,now,16,put,&r);
    assert(count(r,"\"ev\":\"coord_join\"")==2 && count(r,"\"node\":\"9F00\"")==1 && count(r,"\"node\":\"9F01\"")==1);
    r.lines.clear();
    pump(s,src,now,16,put,&r);
    assert(r.lines.empty());
    src.coordList={coord("9F01",0,0)};
    pump(s,src,now,16,put,&r);
    assert(r.lines.size()==1 && has(r.lines[0],"\"ev\":\"coord_lost\"") && has(r.lines[0],"\"node\":\"9F00\""));
    r.lines.clear();
    // A coordinator never shows up as a node event, and nodes behind it do.
    src.nodeList={behind("BBBB","9F01")};
    pump(s,src,now,16,put,&r);
    assert(r.lines.size()==1 && has(r.lines[0],"\"ev\":\"node_join\"") && has(r.lines[0],"\"node\":\"BBBB\""));
    r.lines.clear();
    // A refused coordinator event is held and resent, not lost or doubled.
    src.coordList={};
    Rec full; full.cap=0;
    pump(s,src,now,16,put,&full);
    assert(strstr(s.pending,"coord_lost"));
    pump(s,src,now,16,put,&r);
    assert(count(r,"coord_lost")==1);
    pump(s,src,now,16,put,&r);
    assert(count(r,"coord_lost")==1);
    assert(wellFormed(r));
    // reset forgets them: a new link hears coord_join again.
    reset(s); src.coordList={}; r.lines.clear();
    s=streaming(src,r,now);
    src.coordList={coord("9F01",0,0)};
    pump(s,src,now,16,put,&r);
    assert(count(r,"coord_join")==1);
}

// A coordinator can carry nodes this handheld never pinned (it rebooted, or the pin table is full): they count in
// the total but have no entry. The reply must not list blank ids for them, here or in "more" lines.
static void cluster_total_above_the_list_lists_no_blanks(){
    uint32_t now=10000; FakeSource src; Rec r; Session s=streaming(src,r,now);
    src.nodeList={node("AAAA"),behind("BBBB","9F00")};
    src.carriedOnly=10;
    src.coordList={coord("9F00",11,500)};
    pump(s,src,now,16,put,&r);
    r.lines.clear();
    assert(command(s,src,"cluster",now,put,&r));
    for(int i=0;i<10;++i)pump(s,src,now,16,put,&r);
    assert(wellFormed(r));
    assert(has(r.lines[0],"\"nodes\":12,"));
    assert(count(r,"\"id\":\"\"")==0);
    assert(count(r,"\"node\":\"\"")==0);
    assert(count(r,"\"ev\":\"more\"")==0);
    assert(count(r,"\"AAAA\"")==1 && count(r,"\"BBBB\"")==1);
}

static void cluster_accept_opens_enrollment(){
    uint32_t now=10000; FakeSource src; src.nodeList={node("AAAA")}; Rec r; Session s;
    assert(command(s,src,"cluster accept",now,put,&r));
    assert(src.enrolls==1);
    assert(r.lines.size()==1 && has(r.lines[0],"\"t\":\"cluster\"") && has(r.lines[0],"\"nodes\":1,"));
}

static void reset_drops_backlog_and_stream(){
    uint32_t now=10000; FakeSource src=withData(now); Rec r; Session s=streaming(src,r,now);
    r.cap=0;
    pump(s,src,now,16,put,&r);
    assert(s.pending[0]!=0);
    r.cap=-1;
    reset(s);
    assert(s.pending[0]==0 && !s.stream && !s.active && s.run && s.band==2 && s.nKnown==0);
    assert(command(s,src,"info",now,put,&r));
    assert(r.lines.size()==1 && has(r.lines[0],"\"t\":\"info\""));
}

// A new link (reset) that asks for the stream again gets fresh sightings (rune_usb and the BLE bridge both
// reset the session when a link drops, then Rune sends info and stream on).
static void stream_resumes_after_reset(){
    uint32_t now=10000; FakeSource src=withData(now); Rec r; Session s=streaming(src,r,now);
    pump(s,src,now,16,put,&r);
    assert(count(r,"\"t\":\"wifi\"")>0);
    reset(s); r.lines.clear();
    const uint32_t later=now+120000;                     // the old sightings are stale now
    src.aps.push_back(ap(9,1,later)); src.bles.push_back(ble(9,later));
    pump(s,src,later,16,put,&r);
    assert(r.lines.empty());                             // not active, not streaming: silent
    assert(command(s,src,"info",later,put,&r));
    assert(command(s,src,"stream on",later,put,&r));
    pump(s,src,later,16,put,&r);
    assert(wellFormed(r));
    assert(count(r,"\"t\":\"wifi\"")==1 && count(r,"DE:AD:BE:EF:01:09")==1);   // only the fresh AP
    assert(count(r,"\"t\":\"ble\"")==1 && count(r,"AA:BB:CC:DD:EE:09")==1);
}

// USB: Rune can close the port and a later Rune open it with no reset in between. Its `info` must not be
// followed by a sighting (or a reply) held minutes ago for the old link: no line older than AP_FRESH_MS.
static void info_on_active_session_drops_held_lines(){
    uint32_t now=10000; FakeSource src=withData(now); Rec r; Session s=streaming(src,r,now);
    r.cap=0;
    pump(s,src,now,16,put,&r);                           // a sighting is held
    assert(command(s,src,"stop",now,put,&r));            // and a reply
    assert(s.pending[0]!=0 && s.reply[0]!=0);
    const std::string held=s.pending;
    r.cap=-1;
    const uint32_t later=now+180000;                     // the port sat unread for three minutes
    assert(command(s,src,"info",later,put,&r));
    pump(s,src,later,16,put,&r);
    assert(!r.lines.empty() && has(r.lines[0],"\"t\":\"info\""));
    for(auto& l:r.lines)assert(l!=held && !has(l,"\"t\":\"drive\""));
    assert(s.pending[0]==0 && s.reply[0]==0);
    // The first info of a session is answered like before.
    Session f; Rec q; assert(command(f,src,"info",later,put,&q) && q.lines.size()==1);
}

static void pending_resent_first(){
    uint32_t now=10000; FakeSource src=withData(now); Rec r; Session s=streaming(src,r,now);
    r.cap=0;
    pump(s,src,now,16,put,&r);
    std::string held=s.pending;
    assert(!held.empty());
    r.cap=-1;
    pump(s,src,now,4,put,&r);
    assert(!r.lines.empty() && r.lines[0]==held && s.pending[0]==0);
}

static void reply_survives_congestion(){
    uint32_t now=10000; FakeSource src=withData(now); Rec r; Session s=streaming(src,r,now);
    r.cap=0;
    pump(s,src,now,16,put,&r);                           // a sighting is now held
    assert(s.pending[0]!=0);
    assert(command(s,src,"stop",now,put,&r));            // refused too
    assert(r.lines.empty());
    r.cap=-1;
    pump(s,src,now,16,put,&r);
    assert(count(r,"\"t\":\"drive\",\"run\":false")==1);
    assert(has(r.lines[0],"\"t\":\"drive\""));       // replies go first
    assert(s.pending[0]==0 && s.reply[0]==0);
}

static void reply_does_not_evict_node_event(){
    uint32_t now=10000; FakeSource src; Rec r; Session s=streaming(src,r,now);
    src.nodeList={node("AAAA")};
    r.cap=0;
    pump(s,src,now,16,put,&r);
    assert(strstr(s.pending,"node_join"));
    assert(command(s,src,"info",now,put,&r));
    assert(r.lines.empty());
    r.cap=-1;
    pump(s,src,now,16,put,&r);
    assert(count(r,"\"t\":\"info\"")==1 && count(r,"\"ev\":\"node_join\"")==1);
    r.lines.clear();
    pump(s,src,now,16,put,&r);
    assert(count(r,"node_join")==0);                     // not sent twice
}

static void budget_respected(){
    uint32_t now=10000; FakeSource src=withData(now); src.pos.valid=true;
    for(uint8_t i=10;i<60;++i)src.aps.push_back(ap(i,6,now));
    src.nodeList={node("AAAA"),node("BBBB"),node("CCCC"),node("DDDD")};
    Session s; Rec r;
    assert(command(s,src,"info",now,put,&r));
    assert(command(s,src,"stream on",now,put,&r));
    r.lines.clear();
    for(int i=0;i<20;++i){size_t b=r.lines.size();pump(s,src,now+uint32_t(i)*6000,3,put,&r);assert(r.lines.size()-b<=3);}
    pump(s,src,now,0,put,&r);
    // a source that only ever skips does not hang the pump
    FakeSource skip; skip.alwaysSkip=true; Session s2; Rec r2;
    assert(command(s2,skip,"stream on",now,put,&r2));
    pump(s2,skip,now,1000,put,&r2);
    assert(skip.calls<=256);
}

static void unsupported_answers_cleanly(){
    uint32_t now=10000; FakeSource src=withData(now); Rec r; Session s=streaming(src,r,now);
    Session before=s;
    assert(command(s,src,"ota",now,put,&r));
    assert(r.lines.size()==1 && r.lines[0]=="@SIGIL {\"t\":\"err\",\"cmd\":\"ota\",\"why\":\"unsupported\"}\n");
    assert(s.stream==before.stream && s.run==before.run && s.band==before.band && s.active);
}

static void other_records(){
    uint32_t now=10000; FakeSource src; src.pos.valid=true; src.pos.fix=3; src.pos.sats=7; Rec r; Session s;
    assert(command(s,src,"stat",now,put,&r));  assert(has(r.lines.back(),"\"t\":\"stat\""));
    assert(command(s,src,"gps",now,put,&r));   assert(has(r.lines.back(),"\"t\":\"gps\",\"fix\":3,\"sats\":7"));
    assert(command(s,src,"chans",now,put,&r)); assert(has(r.lines.back(),"\"chans\":[1,6,11,36]"));
    assert(command(s,src,"chans 1,6",now,put,&r)); assert(has(r.lines.back(),"\"ok\":false"));
    assert(command(s,src,"lora status",now,put,&r)); assert(has(r.lines.back(),"\"present\":false"));
    assert(command(s,src,"stream off",now,put,&r)); assert(r.lines.size()==5 && !s.stream);
    r.lines.clear();
    // stat and gps every 5 s
    pump(s,src,now,16,put,&r);
    assert(count(r,"\"t\":\"stat\"")==1 && count(r,"\"t\":\"gps\"")==1);
    pump(s,src,now+4999,16,put,&r);
    assert(count(r,"\"t\":\"stat\"")==1 && count(r,"\"t\":\"gps\"")==1);
    pump(s,src,now+5000,16,put,&r);
    assert(count(r,"\"t\":\"stat\"")==2 && count(r,"\"t\":\"gps\"")==2);
    src.pos.valid=false;
    pump(s,src,now+10000,16,put,&r);
    // The fix is gone: said once (sigil_sense.c gps_expire), or Rune would go on showing the last position.
    assert(count(r,"\"t\":\"stat\"")==3 && count(r,"\"t\":\"gps\"")==3 && count(r,"\"t\":\"gps\",\"fix\":0")==1);
    pump(s,src,now+15000,16,put,&r);
    assert(count(r,"\"t\":\"gps\"")==3);
    // Back again: sent at once, not up to 5 s later.
    src.pos.valid=true; pump(s,src,now+15100,16,put,&r);
    assert(count(r,"\"t\":\"gps\",\"fix\":3")==3);
    // Asked while searching: how the receiver is doing, as a Sigil answers.
    src.pos=Pos{}; src.pos.fitted=true; src.pos.view=9;
    assert(command(s,src,"gps",now+15200,put,&r)); assert(has(r.lines.back(),"\"t\":\"gpsstat\"") && has(r.lines.back(),"\"view\":9"));
    // A lost-fix line that did not fit is not forgotten.
    { Rec q; Session z; FakeSource f; f.pos.valid=true; f.pos.fix=3; command(z,f,"stream off",now,put,&q); pump(z,f,now,16,put,&q);
      f.pos.valid=false; q.lines.clear(); q.cap=0; pump(z,f,now+100,16,put,&q); q.cap=-1; pump(z,f,now+200,16,put,&q);
      assert(count(q,"\"t\":\"gps\",\"fix\":0")==1); }
    assert(wellFormed(r));
}

// ---- the handheld's logs ----
static std::string unb64(const std::string& in){
    auto v=[](char c)->int{if(c>='A'&&c<='Z')return c-'A';if(c>='a'&&c<='z')return c-'a'+26;if(c>='0'&&c<='9')return c-'0'+52;return c=='+'?62:c=='/'?63:-1;};
    std::string out; int acc=0,bits=0;
    for(char c:in){int x=v(c);if(x<0)continue;acc=((acc<<6)|x)&0xFFFFFF;bits+=6;if(bits>=8){bits-=8;out+=char((acc>>bits)&0xFF);}}
    return out;
}
static std::string field(const std::string& l,const char* key){   // a string or number field's raw text
    std::string k=std::string("\"")+key+"\":"; size_t p=l.find(k); if(p==std::string::npos)return "";
    p+=k.size(); if(l[p]=='"'){size_t e=l.find('"',p+1);return l.substr(p+1,e-p-1);}
    size_t e=l.find_first_of(",}",p); return l.substr(p,e-p);
}
// Pumps until nothing more comes out (or a limit), returning every line in order.
static void drain(Session& s,FakeSource& src,Rec& r,uint32_t now,unsigned budget=8,int rounds=200){
    for(int i=0;i<rounds;++i){size_t before=r.lines.size();pump(s,src,now,budget,put,&r);if(r.lines.size()==before&&!s.pending[0]&&!s.reply[0])break;}
}
static std::string joined(const Rec& r,const char* name){   // the bytes of every vchunk of `name`, in order, checked contiguous
    std::string out; uint32_t at=0;
    for(auto& l:r.lines)if(has(l,"\"t\":\"vchunk\"")&&field(l,"n")==name){
        assert(uint32_t(std::stoul(field(l,"o")))==at);
        std::string d=unb64(field(l,"d")); at+=uint32_t(d.size());
        assert(uint32_t(std::stoul(field(l,"e")))==at);
        out+=d;
    }
    return out;
}
static std::string bytes(size_t n){std::string b;for(size_t i=0;i<n;++i)b+=char((i*31+7)&0xFF);return b;}

static Rec only(const Rec& r,const char* t){   // the lines of one record type ("vfile", "vchunk" ...)
    Rec o; std::string k=std::string("\"t\":\"")+t+"\""; for(auto& l:r.lines)if(has(l,k.c_str()))o.lines.push_back(l); return o;
}
static void files_listed_then_counted(){
    FakeSource src; src.card={{"sessions/WD-2.csv","abc"},{"sessions/WD-2.gpx","<gpx/>"},{"captures/capture0001.pcap",bytes(10)}};
    Session s; Rec r;
    assert(command(s,src,"files",0,put,&r));
    drain(s,src,r,0);
    assert(count(r,"\"t\":\"vfile\"")==3);
    const Rec v=only(r,"vfile");
    assert(has(v.lines[0],"\"n\":\"sessions/WD-2.csv\",\"b\":3"));
    assert(has(v.lines[2],"\"n\":\"captures/capture0001.pcap\",\"b\":10"));
    int lastFile=-1,done=-1; for(int i=0;i<int(r.lines.size());++i){if(has(r.lines[size_t(i)],"\"vfile\""))lastFile=i;if(has(r.lines[size_t(i)],"\"vfiles\""))done=i;}
    assert(done>lastFile && has(r.lines[size_t(done)],"\"count\":3}"));
    assert(wellFormed(r));
    puts("files_listed_then_counted ok");
}
static void files_skip_vanished_and_no_card(){
    FakeSource src; src.card={{"sessions/a.csv","1"},{"sessions/b.csv","22"},{"sessions/c.csv","333"}}; src.unlisted={1};
    Session s; Rec r;
    command(s,src,"files",0,put,&r); drain(s,src,r,0);
    assert(count(r,"\"vfile\"")==2 && count(r,"b.csv")==0 && count(r,"\"count\":2}")==1);
    FakeSource none; none.noCard=true; Session s2; Rec r2;
    command(s2,none,"files",0,put,&r2);
    assert(r2.lines.size()==1 && has(r2.lines[0],"\"t\":\"vfiles\",\"count\":0,\"err\":\"no card\""));
    drain(s2,none,r2,0); assert(count(r2,"vfile")==1);
    FakeSource empty; Session s3; Rec r3;
    command(s3,empty,"files",0,put,&r3); drain(s3,empty,r3,0);
    assert(count(r3,"\"vfiles\",\"count\":0}")==1);
    puts("files_skip_vanished_and_no_card ok");
}
static void file_get_streams_every_byte(){
    const std::string data=bytes(450);
    FakeSource src; src.card={{"captures/capture0001.pcap",data}};
    Session s; Rec r;
    command(s,src,"file get captures/capture0001.pcap",0,put,&r);
    drain(s,src,r,0);
    assert(joined(r,"captures/capture0001.pcap")==data);
    assert(count(r,"\"vchunk\"")==3);
    assert(has(only(r,"vdone").lines.at(0),"\"t\":\"vdone\",\"n\":\"captures/capture0001.pcap\",\"b\":450}"));
    assert(wellFormed(r));
    // From an offset, as Rune resumes after a gap.
    Session s2; Rec r2;
    command(s2,src,"file get captures/capture0001.pcap 400",0,put,&r2); drain(s2,src,r2,0);
    const Rec c2=only(r2,"vchunk");
    assert(c2.lines.size()==1 && has(c2.lines[0],"\"o\":400,\"e\":450"));
    assert(unb64(field(c2.lines[0],"d"))==data.substr(400));
    assert(count(r2,"\"b\":450}")==1);
    // An offset at the end: done at once, with the size.
    Session s3; Rec r3;
    command(s3,src,"file get captures/capture0001.pcap 450",0,put,&r3); drain(s3,src,r3,0);
    assert(only(r3,"vdone").lines.size()==1 && count(r3,"vchunk")==0 && count(r3,"\"b\":450}")==1);
    // Empty file.
    FakeSource e; e.card={{"sessions/z.csv",""}}; Session s4; Rec r4;
    command(s4,e,"file get sessions/z.csv",0,put,&r4); drain(s4,e,r4,0);
    assert(only(r4,"vdone").lines.size()==1 && has(only(r4,"vdone").lines[0],"\"b\":0}"));
    puts("file_get_streams_every_byte ok");
}
static void file_get_refusals_and_errors(){
    FakeSource src; src.card={{"sessions/a.csv",bytes(500)}};
    const char* refused[]={"file get ../prefs.bin","file get sessions/../x","file get themes/a.json","file get","file get sessions/a.csv x"};
    for(const char* c:refused){
        Session s; Rec r; src.reads=0;
        assert(command(s,src,c,0,put,&r));
        drain(s,src,r,0);
        assert(only(r,"vdone").lines.size()==1 && count(r,"\"err\":\"refused\"")==1 && count(r,"vchunk")==0);
        assert(src.reads==0);                           // never touched the card
    }
    Session s; Rec r;
    command(s,src,"file get sessions/missing.csv",0,put,&r); drain(s,src,r,0);
    assert(count(r,"\"n\":\"sessions/missing.csv\",\"err\":\"no such file\"")==1 && count(r,"vchunk")==0);
    src.failAt=192; Session s2; Rec r2;
    command(s2,src,"file get sessions/a.csv",0,put,&r2); drain(s2,src,r2,0);
    assert(count(r2,"\"vchunk\"")==1 && count(r2,"\"err\":\"read failed\"")==1);
    puts("file_get_refusals_and_errors ok");
}
static void file_stop_ends_transfer(){
    FakeSource src; src.card={{"sessions/a.csv",bytes(5000)}};
    Session s; Rec r;
    command(s,src,"file get sessions/a.csv",0,put,&r);
    pump(s,src,0,2,put,&r);
    const int chunks=count(r,"\"vchunk\"");
    assert(chunks>=1);
    command(s,src,"file stop",0,put,&r);
    assert(has(r.lines.back(),"\"t\":\"vdone\",\"n\":\"sessions/a.csv\",\"err\":\"stopped\""));
    drain(s,src,r,0);
    assert(count(r,"\"vchunk\"")==chunks);
    Session idle; Rec ri;                             // nothing running: stop says nothing
    assert(command(idle,src,"file stop",0,put,&ri) && ri.lines.empty());
    drain(idle,src,ri,0); assert(count(ri,"vdone")==0);
    puts("file_stop_ends_transfer ok");
}
static void chunks_survive_congestion(){
    const std::string data=bytes(1000);
    FakeSource src; src.card={{"sessions/a.csv",data}};
    Session s; Rec r;
    command(s,src,"file get sessions/a.csv",0,put,&r);
    for(int i=0;i<400&&!count(r,"vdone");++i){
        r.cap=(i%3==0)?0:1;                            // the outbox is full two pumps in three... then takes one line
        pump(s,src,0,2,put,&r);
    }
    r.cap=-1; drain(s,src,r,0);
    assert(joined(r,"sessions/a.csv")==data);
    assert(count(r,"\"vdone\"")==1 && count(r,"\"b\":1000}")==1);
    puts("chunks_survive_congestion ok");
}
static void file_jobs_respect_budget_and_reset(){
    FakeSource src; src.card={{"sessions/a.csv",bytes(3000)},{"sessions/b.csv","x"}};
    Session s; Rec r;
    command(s,src,"files",0,put,&r);
    command(s,src,"file get sessions/a.csv",0,put,&r);
    const size_t before=r.lines.size();
    pump(s,src,0,2,put,&r);
    assert(r.lines.size()-before<=2);
    reset(s);
    Rec r2; drain(s,src,r2,0);
    assert(count(r2,"vfile")==0 && count(r2,"vchunk")==0 && count(r2,"vdone")==0);                        // a dropped link ends both jobs; Rune asks again
    puts("file_jobs_respect_budget_and_reset ok");
}
static void sightings_resume_after_transfer(){
    FakeSource src; src.card={{"sessions/a.csv",bytes(400)}}; src.aps={ap(1,6,0)};
    Session s; Rec r;
    command(s,src,"stream on",0,put,&r);
    command(s,src,"file get sessions/a.csv",0,put,&r);
    drain(s,src,r,0);
    assert(count(r,"\"vdone\"")==1 && count(r,"\"t\":\"wifi\"")>=1);
    puts("sightings_resume_after_transfer ok");
}

static void time_command(){
    uint32_t now=10000; FakeSource src; src.anchorOk=true; Rec r; Session s;
    assert(command(s,src,"time 1766000000",now,put,&r) && s.active);
    assert(src.anchors==1 && src.anchorUtc==1766000000u && src.anchorMs==now);
    assert(r.lines.size()==1 && r.lines[0]=="@SIGIL {\"t\":\"time\",\"boot\":42,\"ms\":10000}\n");
    // a Source that cannot anchor (the default) answers unsupported
    FakeSource plain; plain.anchorOk=false; Rec r2; Session s2;
    assert(command(s2,plain,"time 1766000000",now,put,&r2));
    assert(r2.lines.size()==1 && r2.lines[0]=="@SIGIL {\"t\":\"err\",\"cmd\":\"time\",\"why\":\"unsupported\"}\n");
    // bad time on an inactive session belongs to the console
    FakeSource f3; Rec r3; Session s3;
    assert(!command(s3,f3,"time x",now,put,&r3) && !s3.active && f3.anchors==0 && r3.lines.empty());
    // bad time on an active session is answered unsupported, no anchor
    assert(command(s,src,"time x",now,put,&r) && src.anchors==1 && has(r.lines.back(),"\"cmd\":\"time\""));
    puts("time_command ok");
}

int main(){
    time_command();
    usb_session_silent_until_sigil_command();
    command_return_owns_line();
    stream_gates_sightings();
    stale_never_sent();
    positions_follow_fix();
    band_filters_export_only();
    node_events_once_per_change();
    cluster_reports_the_tree();
    coord_events_once_per_change();
    cluster_rest_follows_in_more_lines();
    cluster_total_above_the_list_lists_no_blanks();
    cluster_accept_opens_enrollment();
    reset_drops_backlog_and_stream();
    stream_resumes_after_reset();
    info_on_active_session_drops_held_lines();
    pending_resent_first();
    reply_survives_congestion();
    reply_does_not_evict_node_event();
    budget_respected();
    unsupported_answers_cleanly();
    other_records();
    files_listed_then_counted();
    files_skip_vanished_and_no_card();
    file_get_streams_every_byte();
    file_get_refusals_and_errors();
    file_stop_ends_transfer();
    chunks_survive_congestion();
    file_jobs_respect_budget_and_reset();
    sightings_resume_after_transfer();
    puts("test_rune_session: all ok");
    return 0;
}
