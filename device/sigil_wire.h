// The @SIGIL line protocol, records out: what UMBRAVOX sends Rune so it can be used as a Sigil core.
//
// One JSON object per line, "@SIGIL {...}\n". Field names and order follow sigil-sense 439d4b8 (the
// pinned version; see sim/test_sigil_wire.cpp for the source line behind each record). Anything we
// cannot fill is left out, never faked. Pure: no Arduino, host-tested.
//
// Every formatter writes one whole line into `out`, returns its length (without the terminator) and
// never writes more than min(cap, MAX_LINE) bytes. On overflow it returns 0 and leaves out[0]==0.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include "ble_bridge_protocol.h"
#include "../ui/wifi_auth.h"
#include "vfiles.h"

namespace sigilwire {

constexpr const char* PREFIX="@SIGIL ";
constexpr size_t MAX_LINE=bridgewire::MAX_LINE;
// sigil-sense's GATT UUIDs (ble_ctl.c SIGIL_UUID), so Rune and the Rune Link classify the board as Sigil.
// No OTA characteristic: an UMBRAVOX board is never offered a sigil-sense image.
constexpr const char* SVC="53494749-4c53-454e-5345-000000000000";
constexpr const char* CMD="53494749-4c53-454e-5345-000000000001";
constexpr const char* EVT="53494749-4c53-454e-5345-000000000002";

// The hub's own fix. Degrees x 1e7 so formatting needs no floating point for the position.
struct Pos { bool valid=false; int32_t lat7=0, lon7=0; float alt=0; uint8_t fix=0; uint8_t sats=0; float speed=0;
             bool fitted=false; uint8_t view=0; };   // a receiver is talking, fix or not; satellites it sees
struct BleSight { uint8_t mac[6]{}; char name[32]{}; int8_t rssi=0; bool randomAddr=false; uint32_t at=0; };
struct NodeInfo { char id[5]{}; uint32_t rx=0; uint32_t ageS=0; char via[5]{}; };   // via: its coordinator's id, "" = direct
struct CoordInfo { char id[5]{}; uint32_t nodes=0; uint32_t rx=0; uint32_t ageS=0; };  // a live coordinator
struct Info {
    const char* board; char id[5]; const char* fw; bool gps; bool pairOpen;
    uint8_t band;                 // 0 2g4, 1 5g, 2 dual
    bool screen=true, sd=true;    // a screenless core sets both false
};

namespace detail {
inline bool cont(unsigned char c){return (c&0xC0)==0x80;}
// printf writes NaN/inf as nan/inf, which is not JSON: a receiver glitch is sent as 0.
inline double fin(float v){return isfinite(v)?double(v):0.0;}
// Length of the valid UTF-8 sequence at s[0..n), or 0 if it is not one (overlong, surrogate,
// past U+10FFFF, truncated).
inline size_t utf8Len(const unsigned char* s,size_t n){
    const unsigned char c=s[0]; size_t len; unsigned char lo=0x80,hi=0xBF;
    if(c>=0xC2&&c<=0xDF)len=2; else if(c>=0xE0&&c<=0xEF)len=3; else if(c>=0xF0&&c<=0xF4)len=4; else return 0;
    if(c==0xE0)lo=0xA0; else if(c==0xED)hi=0x9F; else if(c==0xF0)lo=0x90; else if(c==0xF4)hi=0x8F;
    if(n<len || s[1]<lo || s[1]>hi)return 0;
    for(size_t i=2;i<len;++i)if(!cont(s[i]))return 0;
    return len;
}
// Appends to a bounded line; any overflow sticks, and the result is then 0 with out[0]==0.
struct Line {
    char* out; size_t cap; size_t n=0; bool ok;
    Line(char* o,size_t c):out(o),cap(c<MAX_LINE?c:MAX_LINE),ok(o!=nullptr&&cap>0){if(ok)out[0]=0;}
    // Room for `k` more bytes plus the terminator.
    bool room(size_t k)const{return ok && n+k<cap;}
    void put(const char* fmt,...) __attribute__((format(printf,2,3))){
        if(!ok)return;
        va_list ap;va_start(ap,fmt);int k=vsnprintf(out+n,cap-n,fmt,ap);va_end(ap);
        if(k<0||size_t(k)>=cap-n){ok=false;return;}
        n+=size_t(k);
    }
    void str(const char* s,size_t maxIn);
    void mac(const uint8_t m[6]){put("\"%02X:%02X:%02X:%02X:%02X:%02X\"",m[0],m[1],m[2],m[3],m[4],m[5]);}
    // Degrees x 1e7 as %.6f would print them, rounded half away from zero, with integers only.
    void deg(int32_t v7){
        const bool neg=v7<0; const uint64_t a=neg?uint64_t(-int64_t(v7)):uint64_t(v7);
        const uint64_t u=(a+5)/10;
        put("%s%u.%06u",neg&&u?"-":"",unsigned(u/1000000),unsigned(u%1000000));
    }
    void pos(const Pos& p){
        if(!p.valid)return;
        put(",\"lat\":");deg(p.lat7);put(",\"lon\":");deg(p.lon7);
        put(",\"alt\":%.1f,\"gps\":%u",fin(p.alt),unsigned(p.fix));
    }
    size_t end(){
        put("}\n");
        if(!ok){if(out&&cap)out[0]=0;return 0;}
        return n;
    }
};
} // namespace detail

// `s` as a JSON string, quotes included; reads at most `maxIn` bytes and stops at a NUL. Valid UTF-8
// passes through; ", \ and \n \r \t get short escapes; other control bytes, DEL and bytes that are not
// valid UTF-8 become \u00XX (so a hostile SSID still parses). Returns the length, or 0 (out[0]==0 when
// cap>0) if it does not fit with its terminator.
inline size_t jsonQuote(char* out,size_t cap,const char* s,size_t maxIn){
    if(!out||!cap)return 0;
    out[0]=0;
    const unsigned char* p=reinterpret_cast<const unsigned char*>(s?s:"");
    size_t n=0;
    auto put=[&](const char* b,size_t k){if(n+k>=cap)return false;memcpy(out+n,b,k);n+=k;return true;};
    if(!put("\"",1)){out[0]=0;return 0;}
    for(size_t i=0;i<maxIn&&p[i];){
        const unsigned char c=p[i];
        char esc[8]; const char* b=esc; size_t k;
        if(c=='"'){b="\\\"";k=2;}
        else if(c=='\\'){b="\\\\";k=2;}
        else if(c=='\n'){b="\\n";k=2;}
        else if(c=='\r'){b="\\r";k=2;}
        else if(c=='\t'){b="\\t";k=2;}
        else if(c>=0x20&&c<0x7f){esc[0]=char(c);k=1;}
        else if(c>=0x80){
            size_t avail=0; while(avail<4&&i+avail<maxIn&&p[i+avail])++avail;
            k=detail::utf8Len(p+i,avail);
            if(k){if(!put(reinterpret_cast<const char*>(p+i),k)){out[0]=0;return 0;}i+=k;continue;}
            snprintf(esc,sizeof esc,"\\u%04x",unsigned(c));k=6;
        }
        else{snprintf(esc,sizeof esc,"\\u%04x",unsigned(c));k=6;}
        if(!put(b,k)){out[0]=0;return 0;}
        ++i;
    }
    if(!put("\"",1)){out[0]=0;return 0;}
    out[n]=0;
    return n;
}

inline void detail::Line::str(const char* s,size_t maxIn){
    if(!ok)return;
    const size_t k=jsonQuote(out+n,cap-n,s,maxIn);
    if(!k){ok=false;return;}
    n+=k;
}

// Sigil's security words (cluster_proto.c ENC_NAMES), chosen as secparse.c does: RSN first, then
// vendor WPA, then the privacy bit. Enterprise is "WPA2", as Sigil has no word for it. No bits at all
// means we never learned it: "UNKNOWN", not a guess.
inline const char* encName(uint16_t a){
    using namespace ui;
    if(!a)return "UNKNOWN";
    if(a&(AUTH_WPA2|AUTH_WPA3|AUTH_OWE)){
        const bool sae=(a&(AUTH_SAE|AUTH_WPA3))!=0;
        if(sae&&(a&AUTH_PSK))return "WPA2/WPA3";
        if(sae)return "WPA3";
        if(a&AUTH_OWE)return "OWE";
        return "WPA2";
    }
    if(a&AUTH_WPA)return "WPA";
    if(a&(AUTH_WEP|AUTH_PRIVACY))return "WEP";
    return "OPEN";
}

inline size_t fmtInfo(char* out,size_t cap,const Info& in){
    static const char* const band[]={"2g4","5g","dual"};
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"info\",\"board\":",PREFIX); l.str(in.board,64);
    l.put(",\"id\":"); l.str(in.id,sizeof in.id);
    l.put(",\"fw\":"); l.str(in.fw,64);
    l.put(",\"chip\":\"esp32c5\",\"screen\":%s,\"sd\":%s,\"gps\":%s,\"5g\":true,\"band\":\"%s\",\"role\":\"core\","
          "\"pair_open\":%s,\"app\":\"umbravox\",\"ota\":false",
          in.screen?"true":"false",in.sd?"true":"false",in.gps?"true":"false",band[in.band%3],in.pairOpen?"true":"false");
    return l.end();
}

inline size_t fmtWifi(char* out,size_t cap,const bridgewire::Ap& a,const Pos& p){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"wifi\",\"mac\":",PREFIX); l.mac(a.mac);
    l.put(",\"ssid\":"); l.str(a.ssid,sizeof a.ssid);
    l.put(",\"ch\":%u,\"rssi\":%d,\"enc\":\"%s\"",unsigned(a.channel),int(a.rssi),encName(a.auth));
    l.pos(p);
    return l.end();
}

inline size_t fmtBle(char* out,size_t cap,const BleSight& b,const Pos& p){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"ble\",\"mac\":",PREFIX); l.mac(b.mac);
    l.put(",\"name\":"); l.str(b.name,sizeof b.name);
    l.put(",\"rssi\":%d,\"atype\":\"%s\"",int(b.rssi),b.randomAddr?"random":"public");
    l.pos(p);
    return l.end();
}

inline size_t fmtGps(char* out,size_t cap,const Pos& p){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"gps\",\"fix\":%u,\"sats\":%u,\"lat\":",PREFIX,unsigned(p.fix),unsigned(p.sats));
    l.deg(p.lat7); l.put(",\"lon\":"); l.deg(p.lon7);
    l.put(",\"alt\":%.1f,\"spd\":%.2f",detail::fin(p.alt),detail::fin(p.speed));
    return l.end();
}

// How the receiver is doing (sigil_sense.c gps_emit_status): what Rune shows while there is no fix.
inline size_t fmtGpsStat(char* out,size_t cap,const Pos& p){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"gpsstat\",\"ev\":\"status\",\"data\":%s,\"view\":%u,\"fix\":%s,\"src\":\"%s\"",PREFIX,
          p.fitted?"true":"false",unsigned(p.view),p.valid?"true":"false",p.valid?"gps":"none");
    return l.end();
}

inline size_t fmtStat(char* out,size_t cap,unsigned wifi,unsigned ble,unsigned upS,int ch,bool run){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"stat\",\"wifi\":%u,\"ble\":%u,\"up\":%u,\"ch\":%d,\"run\":%s",PREFIX,wifi,ble,upS,ch,run?"true":"false");
    return l.end();
}

inline size_t fmtDrive(char* out,size_t cap,bool run){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"drive\",\"run\":%s",PREFIX,run?"true":"false");
    return l.end();
}

// Always "auto": UMBRAVOX plans its own channels; a hand-set list is refused (fmtChansRefused).
inline size_t fmtChans(char* out,size_t cap,const uint8_t* chans,int n){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"chans\",\"mode\":\"auto\",\"chans\":[",PREFIX);
    for(int i=0;chans&&i<n;++i)l.put("%s%u",i?",":"",unsigned(chans[i]));
    l.put("]");
    return l.end();
}

inline size_t fmtChansRefused(char* out,size_t cap){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"chans\",\"ok\":false",PREFIX);
    return l.end();
}

namespace detail {
// Node entries for a "list" array, while each still leaves room for the line's end and a "more" marker.
// Returns how many went in.
constexpr char MORE[]=",\"more\":true";
inline int nodeEntries(Line& l,const NodeInfo* list,int n){
    constexpr size_t TAIL=3+sizeof MORE-1;   // "]" + MORE + "}\n"
    int i=0;
    for(;l.ok&&list&&i<n;++i){
        char e[96]; char q[16]; char v[32]="";
        if(!jsonQuote(q,sizeof q,list[i].id,sizeof list[i].id))break;
        if(list[i].via[0]){
            char vq[16];
            if(!jsonQuote(vq,sizeof vq,list[i].via,sizeof list[i].via))break;
            snprintf(v,sizeof v,",\"via\":%s",vq);
        }
        const int k=snprintf(e,sizeof e,"%s{\"id\":%s,\"rx\":%u,\"age\":%u%s}",i?",":"",q,unsigned(list[i].rx),unsigned(list[i].ageS),v);
        if(k<0||size_t(k)>=sizeof e||!l.room(size_t(k)+TAIL))break;
        l.put("%s",e);
    }
    return i;
}
} // namespace detail

// A core's status with its coordinators and node list. `nodes` is always the true total. Coordinators go first
// (at most a few, so they always fit); node entries are added only while the line stays within the cap (and under
// MAX_LINE), so a big fleet is counted but not all listed. A node behind a coordinator carries "via". With no
// coordinators there is no "coords" key: the line is the one older Rune already reads.
inline size_t fmtCluster(char* out,size_t cap,const char* selfId,unsigned nodesTotal,const NodeInfo* list,int n,uint32_t rx,
                         const CoordInfo* coords=nullptr,int nc=0,int* listed=nullptr){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"cluster\",\"id\":",PREFIX); l.str(selfId,4);
    l.put(",\"role\":\"core\",\"linked\":true,\"nodes\":%u,\"home\":0,\"rx\":%u,\"tx\":0,\"drop\":0,",
          nodesTotal,unsigned(rx));
    constexpr size_t TAIL=3;   // "]}\n"
    if(coords&&nc>0){
        l.put("\"coords\":[");
        for(int i=0;l.ok&&i<nc;++i){
            char e[96]; char q[16];
            if(!jsonQuote(q,sizeof q,coords[i].id,sizeof coords[i].id))break;
            const int k=snprintf(e,sizeof e,"%s{\"id\":%s,\"nodes\":%u,\"rx\":%u,\"age\":%u}",i?",":"",q,
                                 unsigned(coords[i].nodes),unsigned(coords[i].rx),unsigned(coords[i].ageS));
            if(k<0||size_t(k)>=sizeof e||!l.room(size_t(k)+2+TAIL+9))break;   // "]," + ,"list":[ + tail
            l.put("%s",e);
        }
        l.put("],");
    }
    l.put("\"list\":[");
    const int k=detail::nodeEntries(l,list,n);
    l.put("]%s",k<n?detail::MORE:"");   // more lines follow: Rune keeps its list until the last one
    const size_t len=l.end();
    if(listed)*listed=len?k:0;
    return len;
}

// The nodes a cluster line had no room for: {"t":"cluster","ev":"more","list":[...]}, as many as fit (listed).
// Rune adds these to the list from the reply; an older Rune ignores an ev it does not know.
inline size_t fmtClusterMore(char* out,size_t cap,const NodeInfo* list,int n,int* listed=nullptr){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"cluster\",\"ev\":\"more\",\"list\":[",PREFIX);
    const int k=detail::nodeEntries(l,list,n);
    l.put("]%s",k<n?detail::MORE:"");   // more lines follow: Rune keeps its list until the last one
    const size_t len=l.end();
    if(listed)*listed=len?k:0;
    return len;
}

// node_join / node_lost, and coord_join / coord_lost for coordinators: Rune asks for the list again on any.
inline size_t fmtClusterEvent(char* out,size_t cap,const char* ev,const char* nodeId){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"cluster\",\"ev\":",PREFIX); l.str(ev,16);
    l.put(",\"node\":"); l.str(nodeId,4);
    return l.end();
}

inline size_t fmtLoraAbsent(char* out,size_t cap){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"lora\",\"present\":false",PREFIX);
    return l.end();
}

// Any Sigil command UMBRAVOX does not implement. The echoed command is bounded so the line always fits.
inline size_t fmtUnsupported(char* out,size_t cap,const char* cmd){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"err\",\"cmd\":",PREFIX); l.str(cmd,48);
    l.put(",\"why\":\"unsupported\"");
    return l.end();
}

// time <utc>: the anchor is recorded; the reply says which power-on (boot) and its millis clock at that moment.
inline size_t fmtTime(char* out,size_t cap,uint32_t boot,uint32_t ms){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"time\",\"boot\":%lu,\"ms\":%lu",PREFIX,(unsigned long)boot,(unsigned long)ms);
    return l.end();
}

// ---- the handheld's logs (Rune's UMBRAVOX import; names and paths in vfiles.h) ----
// files -> one vfile per file, then vfiles; file get -> vchunk lines (raw bytes o..e as base64), then vdone.
inline size_t fmtVfile(char* out,size_t cap,const char* name,uint32_t size){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"vfile\",\"n\":",PREFIX); l.str(name,vfiles::NAME);
    l.put(",\"b\":%lu",(unsigned long)size);
    return l.end();
}
inline size_t fmtVfiles(char* out,size_t cap,unsigned count,const char* err){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"vfiles\",\"count\":%u",PREFIX,count);
    if(err){l.put(",\"err\":"); l.str(err,48);}
    return l.end();
}
inline size_t fmtVchunk(char* out,size_t cap,const char* name,uint32_t off,const uint8_t* data,size_t n){
    if(n>vfiles::CHUNK){if(out&&cap)out[0]=0;return 0;}
    char d[vfiles::CHUNK/3*4+8];
    if(n&&!vfiles::base64(data,n,d,sizeof d)){if(out&&cap)out[0]=0;return 0;}
    if(!n)d[0]=0;
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"vchunk\",\"n\":",PREFIX); l.str(name,vfiles::NAME);
    l.put(",\"o\":%lu,\"e\":%lu,\"d\":\"%s\"",(unsigned long)off,(unsigned long)(off+n),d);
    return l.end();
}
// err set: the transfer failed or was stopped, and no size is given.
inline size_t fmtVdone(char* out,size_t cap,const char* name,uint32_t size,const char* err){
    detail::Line l(out,cap);
    l.put("%s{\"t\":\"vdone\",\"n\":",PREFIX); l.str(name,vfiles::NAME);
    if(err){l.put(",\"err\":"); l.str(err,48);}
    else l.put(",\"b\":%lu",(unsigned long)size);
    return l.end();
}

// ---- commands in ----
// What Rune (or anything on the USB port) sends a Sigil core. Same vocabulary as sigil-sense 439d4b8
// handle_line + sigil_parse_cmd: a bare lowercase line ("stream on", "chans 1,6,11") or a JSON object
// {"cmd":"scan","wifi":true,"ble":false}. A line that is empty or starts with an upper-case letter is
// NONE: it belongs to our own console (SDCAT, BRIDGE, GPS ...), which matches words case-sensitively.
// The input is hostile: reads stop at the NUL or MAX_LINE bytes, no heap, `word` always NUL-terminated.
enum Cmd:uint8_t { NONE, STREAM_ON, STREAM_OFF, INFO, STAT, GPS, CLUSTER, CLUSTER_ACCEPT, SCAN, STOP, BAND,
                   CHANS_QUERY, CHANS_SET, LORA, FILES, FILE_GET, FILE_STOP, TIME, UNSUPPORTED };
// band: 0 2g4, 1 5g, 2 dual (left at 2 when the command names none or an unknown one).
// word: the command's first word (truncated to 15 bytes), for the "unsupported" reply. For CHANS_SET the
// channel list is not kept here: the handler reads it from the line after "chans ".
// arg/off: FILE_GET's name and byte offset. arg is left empty when the name does not fit or the offset is
// not a plain number below 2^32, so the session refuses the request rather than send the wrong bytes.
struct Parsed { Cmd cmd=NONE; uint8_t band=2; bool wifi=true, ble=true; char word[16]{}; char arg[vfiles::NAME]{}; uint32_t off=0; uint32_t utc=0; };

namespace detail {
struct Span { const char* p=nullptr; size_t n=0; };
inline bool sp(char c){return c==' '||c=='\t'||c=='\r'||c=='\n';}
inline bool eq(Span s,const char* w){size_t k=strlen(w);return s.n==k&&memcmp(s.p,w,k)==0;}
// The first occurrence of `pat` in s[0..n), bounded.
inline const char* find(const char* s,size_t n,const char* pat){
    const size_t k=strlen(pat);
    for(size_t i=0;i+k<=n;++i)if(memcmp(s+i,pat,k)==0)return s+i;
    return nullptr;
}
// The value after "key": in s[0..n) (spaces skipped around the colon), or an empty span.
inline Span keyVal(const char* s,size_t n,const char* qkey){
    const char* e=s+n; const char* p=find(s,n,qkey);
    if(!p)return {};
    p+=strlen(qkey);
    while(p<e&&sp(*p))++p;
    if(p>=e||*p!=':')return {};
    ++p;
    while(p<e&&sp(*p))++p;
    return {p,size_t(e-p)};
}
// A JSON string value "..." at v (no escapes needed for our words); empty span if unterminated.
inline Span strVal(Span v){
    if(!v.n||v.p[0]!='"')return {};
    for(size_t i=1;i<v.n;++i)if(v.p[i]=='"')return {v.p+1,i-1};
    return {};
}
inline bool startsWith(Span v,const char* w){size_t k=strlen(w);return v.n>=k&&memcmp(v.p,w,k)==0;}
inline uint8_t bandOf(Span v,uint8_t dflt){
    if(eq(v,"2g4"))return 0;
    if(eq(v,"5g"))return 1;
    if(eq(v,"dual"))return 2;
    return dflt;
}
} // namespace detail

namespace detail {
// "<name> [offset]" after "file get": fills r.arg and r.off, or leaves r.arg empty.
inline void parseGet(Span a,Parsed& r){
    const char* p=a.p; const char* e=a.p+a.n;
    while(p<e&&sp(*p))++p;
    const char* nb=p; while(p<e&&!sp(*p))++p;
    const size_t nl=size_t(p-nb);
    while(p<e&&sp(*p))++p;
    const char* ob=p; while(p<e&&!sp(*p))++p;
    const size_t ol=size_t(p-ob);
    while(p<e&&sp(*p))++p;
    if(!nl||nl>=sizeof r.arg||p!=e)return;          // no name, too long, or a third word
    uint64_t off=0;
    for(size_t i=0;i<ol;++i){
        if(ob[i]<'0'||ob[i]>'9'||i>=10)return;
        off=off*10+uint64_t(ob[i]-'0');
    }
    if(off>0xFFFFFFFFull)return;
    memcpy(r.arg,nb,nl); r.arg[nl]=0; r.off=uint32_t(off);
}
// "time <n>": 1 to 10 digits, 2020-01-01 .. 2100-01-01 UTC. Anything else leaves r.cmd NONE (-> UNSUPPORTED).
constexpr uint32_t TIME_MIN=1577836800u, TIME_MAX=4102444800u;
inline void parseTime(Span a,Parsed& r){
    if(!a.n||a.n>10)return;
    uint64_t v=0;
    for(size_t i=0;i<a.n;++i){if(a.p[i]<'0'||a.p[i]>'9')return; v=v*10+uint64_t(a.p[i]-'0');}
    if(v<TIME_MIN||v>TIME_MAX)return;
    r.cmd=TIME; r.utc=uint32_t(v);
}
} // namespace detail

inline Parsed parseCmd(const char* line){
    using namespace detail;
    Parsed r;
    if(!line)return r;
    size_t n=0; while(n<MAX_LINE&&line[n])++n;
    const char* b=line; const char* e=line+n;
    while(b<e&&sp(*b))++b;
    while(e>b&&sp(e[-1]))--e;
    if(b==e)return r;
    const bool json=*b=='{';
    Span text;                                        // the command words
    if(json){
        text=strVal(keyVal(b,size_t(e-b),"\"cmd\""));
        if(!text.n)return r;                          // no usable "cmd": not a command
    }else{
        if(*b<'a'||*b>'z')return r;                   // upper case, digits, punctuation: the console's
        text={b,size_t(e-b)};
    }
    // First word and the rest.
    const char* te=text.p+text.n; const char* w=text.p;
    while(w<te&&!sp(*w))++w;
    Span w1{text.p,size_t(w-text.p)};
    while(w<te&&sp(*w))++w;
    Span rest{w,size_t(te-w)};
    while(rest.n&&sp(rest.p[rest.n-1]))--rest.n;
    const size_t wl=w1.n<sizeof r.word-1?w1.n:sizeof r.word-1;
    memcpy(r.word,w1.p,wl); r.word[wl]=0;
    const bool bare=rest.n==0;

    if(eq(w1,"stream")){ if(eq(rest,"on"))r.cmd=STREAM_ON; else if(eq(rest,"off"))r.cmd=STREAM_OFF; }
    else if((eq(w1,"info")&&bare)||eq(w1,"id"))r.cmd=INFO;
    else if(eq(w1,"stat")&&bare)r.cmd=STAT;
    else if(eq(w1,"gps")&&bare)r.cmd=GPS;
    else if(eq(w1,"cluster")){ if(bare)r.cmd=CLUSTER; else if(eq(rest,"accept"))r.cmd=CLUSTER_ACCEPT; }
    else if(eq(w1,"role")){ if(bare||eq(rest,"core"))r.cmd=CLUSTER; }   // a hub is always the core
    else if(eq(w1,"stop"))r.cmd=STOP;
    else if(eq(w1,"lora"))r.cmd=LORA;                 // any lora subcommand: answered "no LoRa here"
    else if(eq(w1,"chans"))r.cmd=bare?CHANS_QUERY:CHANS_SET;
    else if(eq(w1,"files")){ if(bare)r.cmd=FILES; }
    else if(eq(w1,"file")){
        if(eq(rest,"stop"))r.cmd=FILE_STOP;
        else if(startsWith(rest,"get")&&(rest.n==3||sp(rest.p[3]))){
            r.cmd=FILE_GET;
            parseGet(Span{rest.p+3,rest.n-3},r);
        }
    }
    else if(eq(w1,"time"))parseTime(rest,r);
    else if(eq(w1,"scan")){
        r.cmd=SCAN;
        if(json){
            const size_t jn=size_t(e-b);
            r.wifi=!startsWith(keyVal(b,jn,"\"wifi\""),"false");
            r.ble=!startsWith(keyVal(b,jn,"\"ble\""),"false");
        }
    }
    else if(eq(w1,"band")){
        r.cmd=BAND;
        r.band=json?bandOf(strVal(keyVal(b,size_t(e-b),"\"v\"")),2):bandOf(rest,2);
    }
    if(r.cmd==NONE)r.cmd=UNSUPPORTED;
    return r;
}

} // namespace sigilwire
