// The @SIGIL lines UMBRAVOX sends Rune. Golden strings, each tied to the source line it matches:
// sigil-sense 439d4b8 (firmware/sigil-sense/main/...) for what a Sigil board sends, and Rune f23df4d
// (app/src/boards/link.web.ts) for what Rune reads. Moving either pin means re-reading those lines.
#include "../device/sigil_wire.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
using namespace sigilwire;

// ---- a strict, minimal JSON validator (one object per line) ----
struct J {
    const char* p; const char* e;
    void ws(){while(p<e && (*p==' '||*p=='\t'))++p;}
    bool lit(const char* s){size_t n=strlen(s);if(size_t(e-p)<n||memcmp(p,s,n))return false;p+=n;return true;}
    bool hex(char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F');}
    // One UTF-8 sequence, strictly (no overlongs, no surrogates, nothing past U+10FFFF).
    bool utf8(){
        const unsigned char c=*p; int n; unsigned char lo=0x80,hi=0xBF;
        if(c<0x80){++p;return true;}
        if(c>=0xC2&&c<=0xDF)n=1; else if(c>=0xE0&&c<=0xEF)n=2; else if(c>=0xF0&&c<=0xF4)n=3; else return false;
        if(c==0xE0)lo=0xA0;
        if(c==0xED)hi=0x9F;
        if(c==0xF0)lo=0x90;
        if(c==0xF4)hi=0x8F;
        if(e-p<=n)return false;
        for(int i=1;i<=n;++i){unsigned char d=p[i];if(i==1?(d<lo||d>hi):(d<0x80||d>0xBF))return false;}
        p+=n+1;return true;
    }
    bool str(){
        if(p>=e||*p!='"')return false;
        ++p;
        while(p<e){
            unsigned char c=*p;
            if(c=='"'){++p;return true;}
            if(c<0x20)return false;                        // raw control byte: not JSON
            if(c=='\\'){
                ++p;if(p>=e)return false;
                if(strchr("\"\\/bfnrt",*p)&&*p){++p;continue;}
                if(*p!='u'||e-p<5)return false;
                for(int i=1;i<5;++i)if(!hex(p[i]))return false;
                p+=5;continue;
            }
            if(!utf8())return false;
        }
        return false;
    }
    bool num(){
        const char* s=p;
        if(p<e&&*p=='-')++p;
        if(p>=e||*p<'0'||*p>'9')return false;
        while(p<e&&*p>='0'&&*p<='9')++p;
        if(p<e&&*p=='.'){++p;if(p>=e||*p<'0'||*p>'9')return false;while(p<e&&*p>='0'&&*p<='9')++p;}
        return p>s;
    }
    bool val(int depth){
        if(depth>8)return false;
        ws();
        if(p>=e)return false;
        if(*p=='"')return str();
        if(*p=='{'){++p;ws();if(p<e&&*p=='}'){++p;return true;}
            for(;;){ws();if(!str())return false;ws();if(p>=e||*p!=':')return false;++p;if(!val(depth+1))return false;ws();
                if(p<e&&*p==','){++p;continue;} if(p<e&&*p=='}'){++p;return true;} return false;}}
        if(*p=='['){++p;ws();if(p<e&&*p==']'){++p;return true;}
            for(;;){if(!val(depth+1))return false;ws();
                if(p<e&&*p==','){++p;continue;} if(p<e&&*p==']'){++p;return true;} return false;}}
        if(*p=='t')return lit("true");
        if(*p=='f')return lit("false");
        if(*p=='n')return lit("null");
        return num();
    }
};
// A whole line: the "@SIGIL " prefix (Rune strips /^@SIGIL\s*/, link.web.ts:344), one JSON object, "\n".
static bool validLine(const char* s,size_t n){
    if(n!=strlen(s) || n<9 || strncmp(s,"@SIGIL {",8) || s[n-1]!='\n')return false;
    J j{s+7,s+n-1};
    return j.val(0) && j.p==j.e;
}
static bool has(const char* s,const char* sub){return strstr(s,sub)!=nullptr;}

static bridgewire::Ap ap(const char* ssid,uint16_t auth=ui::AUTH_ESS|ui::AUTH_PRIVACY|ui::AUTH_WPA2|ui::AUTH_PSK){
    bridgewire::Ap a; const uint8_t m[6]={0xde,0xad,0xbe,0xef,0x01,0x2a};
    memcpy(a.mac,m,6); snprintf(a.ssid,sizeof a.ssid,"%s",ssid); a.rssi=-61; a.channel=36; a.auth=auth; a.at=1000;
    return a;
}

static void info_identity(){
    Info in{}; in.board="umbravox-ws35"; memcpy(in.id,"1A2B",5); in.fw="umbravox/2.0.0"; in.gps=false; in.pairOpen=false; in.band=2;
    char out[MAX_LINE]; size_t n=fmtInfo(out,sizeof out,in);
    assert(n && validLine(out,n));
    // Field set and order: sigil_sense.c:906-907 (emit_info).
    assert(!strcmp(out,"@SIGIL {\"t\":\"info\",\"board\":\"umbravox-ws35\",\"id\":\"1A2B\",\"fw\":\"umbravox/2.0.0\","
        "\"chip\":\"esp32c5\",\"screen\":true,\"sd\":true,\"gps\":false,\"5g\":true,\"band\":\"dual\",\"role\":\"core\","
        "\"pair_open\":false,\"app\":\"umbravox\",\"ota\":false}\n"));
    assert(!strncmp(out,"@SIGIL {\"t\":\"info\",\"board\":\"umbravox-",37));
    assert(has(out,"\"fw\":\"umbravox/2.0.0\"") && has(out,"\"ota\":false") && has(out,"\"role\":\"core\""));
    assert(out[n-2]=='}' && out[n-1]=='\n');
    // A screenless core (a later task) says so; the band names are sigil_sense.c:903.
    in.screen=false; in.sd=false; in.gps=true; in.pairOpen=true; in.band=0;
    n=fmtInfo(out,sizeof out,in); assert(n && validLine(out,n));
    assert(has(out,"\"screen\":false,\"sd\":false,\"gps\":true,") && has(out,"\"band\":\"2g4\"") && has(out,"\"pair_open\":true"));
    in.band=1; n=fmtInfo(out,sizeof out,in); assert(n && has(out,"\"band\":\"5g\""));
    puts("info_identity ok");
}

static void wifi_with_and_without_fix(){
    char out[MAX_LINE];
    Pos fix{true,371000000,-1222000000,9.0f,3};
    size_t n=fmtWifi(out,sizeof out,ap("home"),fix);
    assert(n && validLine(out,n));
    // sigil_proto.c:56-66 (sigil_fmt_wifi) + :34-41 (append_gps); MAC as sigil_sense.c:232 (upper, colons).
    assert(!strcmp(out,"@SIGIL {\"t\":\"wifi\",\"mac\":\"DE:AD:BE:EF:01:2A\",\"ssid\":\"home\",\"ch\":36,\"rssi\":-61,"
        "\"enc\":\"WPA2\",\"lat\":37.100000,\"lon\":-122.200000,\"alt\":9.0,\"gps\":3}\n"));
    assert(has(out,"\"lat\":37.100000,\"lon\":-122.200000") && has(out,"\"gps\":3"));
    n=fmtWifi(out,sizeof out,ap("home"),Pos{});
    assert(n && validLine(out,n) && !has(out,"\"lat\"") && !has(out,"\"gps\""));
    assert(!strcmp(out,"@SIGIL {\"t\":\"wifi\",\"mac\":\"DE:AD:BE:EF:01:2A\",\"ssid\":\"home\",\"ch\":36,\"rssi\":-61,\"enc\":\"WPA2\"}\n"));
    // Small negatives keep their sign; rounding to 1e-6 degree.
    Pos s{true,-4,-14999995,0,1}; n=fmtWifi(out,sizeof out,ap("x"),s);
    assert(n && validLine(out,n) && has(out,"\"lat\":0.000000,\"lon\":-1.500000,"));
    Pos t{true,-9,0,0,1}; n=fmtWifi(out,sizeof out,ap("x"),t);
    assert(n && has(out,"\"lat\":-0.000001,"));
    puts("wifi_with_and_without_fix ok");
}

static void ble_line(){
    char out[MAX_LINE]; BleSight b; const uint8_t m[6]={1,2,3,4,5,6}; memcpy(b.mac,m,6);
    snprintf(b.name,sizeof b.name,"Tag \"x\""); b.rssi=-80; b.randomAddr=true;
    size_t n=fmtBle(out,sizeof out,b,Pos{});
    assert(n && validLine(out,n));
    // sigil_proto.c:69-79 (sigil_fmt_ble); atype words sigil_sense.c:374.
    assert(!strcmp(out,"@SIGIL {\"t\":\"ble\",\"mac\":\"01:02:03:04:05:06\",\"name\":\"Tag \\\"x\\\"\",\"rssi\":-80,\"atype\":\"random\"}\n"));
    b.randomAddr=false; b.name[0]=0; n=fmtBle(out,sizeof out,b,Pos{true,10000000,20000000,1.5f,2});
    assert(n && validLine(out,n) && has(out,"\"name\":\"\",") && has(out,"\"atype\":\"public\",\"lat\":1.000000,\"lon\":2.000000,\"alt\":1.5,\"gps\":2}"));
    puts("ble_line ok");
}

static void gps_stat_drive_chans(){
    char out[MAX_LINE]; size_t n;
    Pos g{true,371000000,-1222000000,12.25f,3,7,1.5f};
    n=fmtGps(out,sizeof out,g); assert(n && validLine(out,n));
    // sigil_proto.c:82-83 (sigil_fmt_gps).
    assert(!strcmp(out,"@SIGIL {\"t\":\"gps\",\"fix\":3,\"sats\":7,\"lat\":37.100000,\"lon\":-122.200000,\"alt\":12.2,\"spd\":1.50}\n")
        || !strcmp(out,"@SIGIL {\"t\":\"gps\",\"fix\":3,\"sats\":7,\"lat\":37.100000,\"lon\":-122.200000,\"alt\":12.3,\"spd\":1.50}\n"));
    n=fmtGps(out,sizeof out,Pos{}); assert(n && validLine(out,n) && has(out,"\"fix\":0,\"sats\":0,"));
    // sigil_sense.c gps_emit_status; Rune reads data and view (boards/views.tsx gpsText).
    Pos look; look.fitted=true; look.view=12;
    n=fmtGpsStat(out,sizeof out,look); assert(n && validLine(out,n));
    assert(!strcmp(out,"@SIGIL {\"t\":\"gpsstat\",\"ev\":\"status\",\"data\":true,\"view\":12,\"fix\":false,\"src\":\"none\"}\n"));
    n=fmtGpsStat(out,sizeof out,Pos{}); assert(n && validLine(out,n) && has(out,"\"data\":false,\"view\":0,"));
    // sigil_proto.c:98-99 (sigil_fmt_stat); Rune reads wifi/ble/up/run, link.web.ts:356-359.
    n=fmtStat(out,sizeof out,120,34,3600,149,true); assert(n && validLine(out,n));
    assert(!strcmp(out,"@SIGIL {\"t\":\"stat\",\"wifi\":120,\"ble\":34,\"up\":3600,\"ch\":149,\"run\":true}\n"));
    // sigil_sense.c:669.
    n=fmtDrive(out,sizeof out,false); assert(n && !strcmp(out,"@SIGIL {\"t\":\"drive\",\"run\":false}\n"));
    // sigil_sense.c:299-301 (emit_chans); Rune link.web.ts:377.
    const uint8_t ch[3]={1,6,149};
    n=fmtChans(out,sizeof out,ch,3); assert(n && validLine(out,n));
    assert(!strcmp(out,"@SIGIL {\"t\":\"chans\",\"mode\":\"auto\",\"chans\":[1,6,149]}\n"));
    n=fmtChans(out,sizeof out,ch,0); assert(n && !strcmp(out,"@SIGIL {\"t\":\"chans\",\"mode\":\"auto\",\"chans\":[]}\n"));
    // sigil_sense.c:860.
    n=fmtChansRefused(out,sizeof out); assert(n && !strcmp(out,"@SIGIL {\"t\":\"chans\",\"ok\":false}\n"));
    // lora.c:648.
    n=fmtLoraAbsent(out,sizeof out); assert(n && !strcmp(out,"@SIGIL {\"t\":\"lora\",\"present\":false}\n"));
    n=fmtUnsupported(out,sizeof out,"ota"); assert(n && validLine(out,n));
    assert(!strcmp(out,"@SIGIL {\"t\":\"err\",\"cmd\":\"ota\",\"why\":\"unsupported\"}\n"));
    n=fmtUnsupported(out,sizeof out,"set \"x\"\x01"); assert(n && validLine(out,n));
    std::string longCmd(400,'z'); n=fmtUnsupported(out,sizeof out,longCmd.c_str()); assert(n && n<MAX_LINE && validLine(out,n));
    puts("gps_stat_drive_chans ok");
}

static void json_escapes_hostile_names(){
    char out[MAX_LINE]; size_t n;
    const char* hostile[]={"a\"b","a\\b","\x01\x1f\x7f","\xff\xfe","new\nline\ttab\r",""};
    for(const char* s:hostile){
        n=fmtWifi(out,sizeof out,ap(s),Pos{}); assert(n && validLine(out,n));
        BleSight b; snprintf(b.name,sizeof b.name,"%s",s); n=fmtBle(out,sizeof out,b,Pos{}); assert(n && validLine(out,n));
    }
    n=fmtWifi(out,sizeof out,ap("a\"b"),Pos{}); assert(has(out,"\"ssid\":\"a\\\"b\""));
    n=fmtWifi(out,sizeof out,ap("a\\b"),Pos{}); assert(has(out,"\"ssid\":\"a\\\\b\""));
    n=fmtWifi(out,sizeof out,ap("\x01\x1f\x7f"),Pos{}); assert(has(out,"\"ssid\":\"\\u0001\\u001f\\u007f\""));
    // Invalid UTF-8 bytes become \u00XX (Latin-1), so the line still parses.
    n=fmtWifi(out,sizeof out,ap("\xff\xfe"),Pos{}); assert(has(out,"\"ssid\":\"\\u00ff\\u00fe\""));
    n=fmtWifi(out,sizeof out,ap(""),Pos{}); assert(has(out,"\"ssid\":\"\","));
    // Valid UTF-8 passes through untouched; a truncated sequence does not.
    n=fmtWifi(out,sizeof out,ap("caf\xc3\xa9 \xe2\x98\x83"),Pos{}); assert(n && validLine(out,n) && has(out,"\"ssid\":\"caf\xc3\xa9 \xe2\x98\x83\""));
    n=fmtWifi(out,sizeof out,ap("x\xe2\x98"),Pos{}); assert(n && validLine(out,n) && has(out,"\"ssid\":\"x\\u00e2\\u0098\""));
    n=fmtWifi(out,sizeof out,ap("\xc0\xaf\xed\xa0\x80"),Pos{}); assert(n && validLine(out,n));   // overlong, surrogate
    // A full 32-byte SSID, worst case: every byte escapes to six characters, with a fix. Still fits.
    std::string worst(32,'\x01'); bridgewire::Ap w=ap(""); memcpy(w.ssid,worst.data(),32); w.ssid[32]=0;
    n=fmtWifi(out,sizeof out,w,Pos{true,-899999999,-1799999999,-12345.6f,3}); assert(n && n<MAX_LINE && validLine(out,n));
    std::string full(32,'Q'); bridgewire::Ap f=ap(full.c_str()); n=fmtWifi(out,sizeof out,f,Pos{});
    assert(n && has(out,("\"ssid\":\""+full+"\"").c_str()));
    // A name with no terminator inside its array is still bounded.
    BleSight b; memset(b.name,'N',sizeof b.name); n=fmtBle(out,sizeof out,b,Pos{}); assert(n && validLine(out,n));
    assert(has(out,("\"name\":\""+std::string(sizeof b.name,'N')+"\"").c_str()));
    // jsonQuote itself: length includes quotes; 0 when it does not fit, and out stays a string.
    char q[16]; assert(jsonQuote(q,sizeof q,"ab",8)==4 && !strcmp(q,"\"ab\""));
    assert(jsonQuote(q,sizeof q,"abcdefgh",3)==5 && !strcmp(q,"\"abc\""));
    assert(jsonQuote(q,6,"abcd",8)==0 && q[0]==0);
    assert(jsonQuote(q,7,"abcd",8)==6);
    assert(jsonQuote(q,sizeof q,nullptr,8)==2 && !strcmp(q,"\"\""));
    puts("json_escapes_hostile_names ok");
}

static void enc_vocabulary(){
    using namespace ui;
    const uint16_t E=AUTH_ESS,P=AUTH_PRIVACY;
    // Sigil words: cluster_proto.c:19 (ENC_NAMES); precedence as secparse.c:52-59.
    assert(!strcmp(encName(E),"OPEN"));
    assert(!strcmp(encName(E|P|AUTH_WEP),"WEP"));
    assert(!strcmp(encName(E|P|AUTH_WPA|AUTH_PSK|AUTH_TKIP),"WPA"));
    assert(!strcmp(encName(E|P|AUTH_WPA2|AUTH_PSK|AUTH_CCMP),"WPA2"));
    assert(!strcmp(encName(E|P|AUTH_WPA2|AUTH_WPA3|AUTH_SAE),"WPA3"));
    assert(!strcmp(encName(E|P|AUTH_WPA2|AUTH_WPA3|AUTH_SAE|AUTH_PSK),"WPA2/WPA3"));
    assert(!strcmp(encName(E|P|AUTH_WPA2|AUTH_OWE),"OWE"));
    assert(!strcmp(encName(E|P|AUTH_WPA2|AUTH_EAP),"WPA2"));             // Sigil has no enterprise word
    assert(!strcmp(encName(E|P|AUTH_WPA|AUTH_WPA2|AUTH_PSK),"WPA2"));    // RSN wins over vendor WPA
    assert(!strcmp(encName(E|P),"WEP"));                                  // privacy bit alone
    assert(!strcmp(encName(0),"UNKNOWN"));                                // nothing known: never guessed
    puts("enc_vocabulary ok");
}

static void cluster_list_truncates_but_counts_all(){
    char out[MAX_LINE+64]; size_t n;
    NodeInfo nodes[40];
    for(int i=0;i<40;++i){snprintf(nodes[i].id,sizeof nodes[i].id,"%04X",0xA000+i); nodes[i].rx=100000u+i; nodes[i].ageS=3600u+i;}
    n=fmtCluster(out,sizeof out,"1A2B",40,nodes,40,123456);
    assert(n && n<MAX_LINE && validLine(out,n));
    assert(has(out,"\"nodes\":40"));
    int entries=0; for(const char* p=out;(p=strstr(p,"{\"id\":"));++p)++entries;
    assert(entries>0 && entries<40);
    assert(n>=15 && !strcmp(out+n-15,"],\"more\":true}\n"));   // cut short: more lines follow
    // Field set and order: sigil_sense.c:766-779 (cmd_cluster); Rune reads list[].id/rx/age, link.web.ts:384.
    n=fmtCluster(out,sizeof out,"1A2B",2,nodes,2,7);
    assert(n && validLine(out,n));
    assert(!strcmp(out,"@SIGIL {\"t\":\"cluster\",\"id\":\"1A2B\",\"role\":\"core\",\"linked\":true,\"nodes\":2,\"home\":0,"
        "\"rx\":7,\"tx\":0,\"drop\":0,\"list\":[{\"id\":\"A000\",\"rx\":100000,\"age\":3600},{\"id\":\"A001\",\"rx\":100001,\"age\":3601}]}\n"));
    n=fmtCluster(out,sizeof out,"1A2B",0,nullptr,0,0); assert(n && validLine(out,n) && has(out,"\"nodes\":0,") && has(out,"\"list\":[]}"));
    // A cap smaller than MAX_LINE truncates too, still valid.
    char small[200]; n=fmtCluster(small,sizeof small,"1A2B",40,nodes,40,1); assert(n && n<sizeof small && validLine(small,n) && has(small,"\"nodes\":40"));
    // cluster.c:139-142 (status_emit_node); Rune acts on ev alone, link.web.ts:390.
    n=fmtClusterEvent(out,sizeof out,"node_join","A000"); assert(n && validLine(out,n));
    assert(!strcmp(out,"@SIGIL {\"t\":\"cluster\",\"ev\":\"node_join\",\"node\":\"A000\"}\n"));
    n=fmtClusterEvent(out,sizeof out,"node_lost","A001"); assert(n && !strcmp(out,"@SIGIL {\"t\":\"cluster\",\"ev\":\"node_lost\",\"node\":\"A001\"}\n"));
    puts("cluster_list_truncates_but_counts_all ok");
}

static void cluster_tree(){
    // Coordinators go before the node list so they always fit; a node behind one carries "via".
    char out[MAX_LINE+64]; size_t n;
    NodeInfo nodes[2]; snprintf(nodes[0].id,5,"A1B2"); nodes[0].rx=120; nodes[0].ageS=3;
    snprintf(nodes[1].id,5,"C3D4"); nodes[1].rx=80; nodes[1].ageS=4; snprintf(nodes[1].via,5,"9F00");
    CoordInfo co[1]; snprintf(co[0].id,5,"9F00"); co[0].nodes=2; co[0].rx=200; co[0].ageS=1;
    n=fmtCluster(out,sizeof out,"1A2B",3,nodes,2,400,co,1);
    assert(n && validLine(out,n));
    assert(!strcmp(out,"@SIGIL {\"t\":\"cluster\",\"id\":\"1A2B\",\"role\":\"core\",\"linked\":true,\"nodes\":3,\"home\":0,"
        "\"rx\":400,\"tx\":0,\"drop\":0,\"coords\":[{\"id\":\"9F00\",\"nodes\":2,\"rx\":200,\"age\":1}],"
        "\"list\":[{\"id\":\"A1B2\",\"rx\":120,\"age\":3},{\"id\":\"C3D4\",\"rx\":80,\"age\":4,\"via\":\"9F00\"}]}\n"));
    // A big fleet behind two coordinators: both coordinators listed, the total true, the node list cut to fit.
    NodeInfo many[40];
    for(int i=0;i<40;++i){snprintf(many[i].id,5,"%04X",0xA000+i); many[i].rx=100000u+i; many[i].ageS=3600u+i; snprintf(many[i].via,5,i%2?"9F01":"9F00");}
    CoordInfo two[2]; for(int i=0;i<2;++i){snprintf(two[i].id,5,"9F0%d",i); two[i].nodes=20; two[i].rx=4000000000u; two[i].ageS=99999;}
    n=fmtCluster(out,sizeof out,"1A2B",40,many,40,1,two,2);
    assert(n && n<MAX_LINE && validLine(out,n) && has(out,"\"nodes\":40,"));
    assert(has(out,"{\"id\":\"9F00\",\"nodes\":20") && has(out,"{\"id\":\"9F01\",\"nodes\":20"));
    assert(has(out,"\"via\":\"9F00\"") && !strcmp(out+n-15,"],\"more\":true}\n"));
    // No coordinators: the line is exactly the old one (no "coords" key).
    n=fmtCluster(out,sizeof out,"1A2B",1,nodes,1,7,nullptr,0); assert(n && !has(out,"coords"));
    n=fmtClusterEvent(out,sizeof out,"coord_join","9F00");
    assert(n && !strcmp(out,"@SIGIL {\"t\":\"cluster\",\"ev\":\"coord_join\",\"node\":\"9F00\"}\n"));
    // listed: how many entries made the line, so the rest can follow in "more" lines.
    int listed=-1; n=fmtCluster(out,sizeof out,"1A2B",40,many,40,1,two,2,&listed);
    assert(n && listed>0 && listed<40);
    listed=-1; n=fmtCluster(out,sizeof out,"1A2B",3,nodes,2,400,co,1,&listed); assert(n && listed==2);
    int k=-1; n=fmtClusterMore(out,sizeof out,nodes,2,&k);
    assert(n && k==2 && !strcmp(out,"@SIGIL {\"t\":\"cluster\",\"ev\":\"more\",\"list\":[{\"id\":\"A1B2\",\"rx\":120,\"age\":3},"
        "{\"id\":\"C3D4\",\"rx\":80,\"age\":4,\"via\":\"9F00\"}]}\n"));
    k=-1; n=fmtClusterMore(out,sizeof out,many,40,&k); assert(n && n<MAX_LINE && validLine(out,n) && k>0 && k<40);
    // "more":true marks a line with more to follow, so Rune swaps the list in only when it is whole.
    assert(!strcmp(out+n-15,"],\"more\":true}\n"));
    listed=-1; n=fmtCluster(out,sizeof out,"1A2B",40,many,40,1,two,2,&listed); assert(has(out,"],\"more\":true}\n"));
    n=fmtCluster(out,sizeof out,"1A2B",3,nodes,2,400,co,1); assert(n && !has(out,"more"));
    puts("cluster_tree ok");
}

static void overflow_returns_zero(){
    char out[8]; const size_t cap=8;
    Info in{}; in.board="umbravox-ws35"; memcpy(in.id,"1A2B",5); in.fw="umbravox/2.0.0";
    BleSight b; NodeInfo nd; snprintf(nd.id,sizeof nd.id,"A000"); const uint8_t ch[1]={1};
    auto z=[&](size_t n){return n==0 && out[0]==0;};
    memset(out,'x',cap); assert(z(fmtInfo(out,cap,in)));
    memset(out,'x',cap); assert(z(fmtWifi(out,cap,ap("a"),Pos{})));
    memset(out,'x',cap); assert(z(fmtBle(out,cap,b,Pos{})));
    memset(out,'x',cap); assert(z(fmtGps(out,cap,Pos{})));
    memset(out,'x',cap); assert(z(fmtStat(out,cap,1,2,3,4,true)));
    memset(out,'x',cap); assert(z(fmtDrive(out,cap,true)));
    memset(out,'x',cap); assert(z(fmtChans(out,cap,ch,1)));
    memset(out,'x',cap); assert(z(fmtChansRefused(out,cap)));
    memset(out,'x',cap); assert(z(fmtCluster(out,cap,"1A2B",1,&nd,1,0)));
    { CoordInfo c; snprintf(c.id,5,"9F00"); memset(out,'x',cap); assert(z(fmtCluster(out,cap,"1A2B",1,&nd,1,0,&c,1))); }
    memset(out,'x',cap); assert(z(fmtClusterEvent(out,cap,"node_join","A000")));
    memset(out,'x',cap); assert(z(fmtLoraAbsent(out,cap)));
    memset(out,'x',cap); assert(z(fmtUnsupported(out,cap,"ota")));
    // Exactly fitting: a line of length L needs L+1 bytes (the terminator).
    char big[MAX_LINE]; size_t L=fmtDrive(big,sizeof big,true); assert(L);
    char fit[64]; assert(fmtDrive(fit,L+1,true)==L && !strcmp(fit,big));
    memset(fit,'x',sizeof fit); assert(fmtDrive(fit,L,true)==0 && fit[0]==0);
    assert(fmtDrive(nullptr,0,true)==0);
    puts("overflow_returns_zero ok");
}

static void constants(){
    // ble_ctl.c:44-48 SIGIL_UUID(last): little-endian bytes {last,0,0,0,0,0,0x45,0x53,0x4e,0x45,0x53,0x4c,0x49,0x47,0x49,0x53}.
    assert(!strcmp(SVC,"53494749-4c53-454e-5345-000000000000"));
    assert(!strcmp(CMD,"53494749-4c53-454e-5345-000000000001"));
    assert(!strcmp(EVT,"53494749-4c53-454e-5345-000000000002"));
    assert(!strcmp(PREFIX,"@SIGIL ") && MAX_LINE==bridgewire::MAX_LINE);   // sigil_proto.h:9
    puts("constants ok");
}

// The validator must reject what Rune's JSON.parse rejects, or the other tests prove nothing.
static void validator_rejects(){
    const char* ok="@SIGIL {\"t\":\"x\",\"a\":1.5}\n";
    assert(validLine(ok,strlen(ok)));
    const char* bad[]={
        "@SIGIL {\"t\":\"a\x01\"}\n",          // raw control byte in a string
        "@SIGIL {\"t\":\"a\xff\"}\n",          // raw invalid UTF-8
        "@SIGIL {\"t\":\"a\"b\"}\n",           // unescaped quote
        "@SIGIL {\"t\":\"gps\",\"alt\":nan}\n",  // printf's nan
        "@SIGIL {\"t\":\"gps\",\"alt\":-inf}\n",
        "@SIGIL {\"t\":\"x\"}",                  // no trailing newline
    };
    for(const char* b:bad)assert(!validLine(b,strlen(b)));
    puts("validator_rejects ok");
}

// A receiver that reports NaN or infinity must not put "nan"/"inf" on the wire: 0 instead.
static void non_finite_numbers(){
    char out[MAX_LINE]; size_t n;
    Pos g{true,371000000,-1222000000,NAN,3,7,INFINITY};
    n=fmtGps(out,sizeof out,g); assert(n && validLine(out,n) && has(out,"\"alt\":0.0,\"spd\":0.00}"));
    g.alt=-INFINITY; g.speed=NAN;
    n=fmtGps(out,sizeof out,g); assert(n && validLine(out,n) && has(out,"\"alt\":0.0,\"spd\":0.00}"));
    n=fmtWifi(out,sizeof out,ap("x"),Pos{true,1,1,NAN,3}); assert(n && validLine(out,n) && has(out,"\"alt\":0.0,"));
    BleSight b; n=fmtBle(out,sizeof out,b,Pos{true,1,1,INFINITY,3}); assert(n && validLine(out,n) && has(out,"\"alt\":0.0,"));
    puts("non_finite_numbers ok");
}

// ---- commands in (parseCmd) ----
// Vocabulary: sigil-sense 439d4b8 firmware/sigil-sense/main/sigil_sense.c:916-947 (handle_line: exact words)
// and firmware/sigil-sense/main/sigil_proto.c:129-162 (sigil_parse_cmd: bare word or {"cmd":"..."}, scan flags,
// band v). What Rune f23df4d sends: app/src/boards/link.web.ts:141 ('stream on'), :81/:143 ('lora'), :87 ('gps'),
// :98/:390 ('cluster'), :422 ('scan'), :425 ('stop'); app/src/map/devices.tsx:58 (JSON scan), :71 (JSON band);
// app/src/channels/views.tsx:41 ('chans'), :57/:65 ('chans 1,6,11' / 'chans auto').
// `stat` and `cluster accept` are UMBRAVOX's own (spec: docs/superpowers/specs/2026-12-10-rune-sigil-link-design.md).
static Cmd pc(const char* s){return parseCmd(s).cmd;}

static void parse_each_command(){
    assert(pc("stream on")==STREAM_ON); assert(pc("stream off")==STREAM_OFF);
    assert(pc("stream on\r\n")==STREAM_ON); assert(pc("  stream   off  \n")==STREAM_OFF);
    assert(pc("info")==INFO); assert(pc("id")==INFO); assert(pc("{\"cmd\":\"id\"}")==INFO);
    assert(pc("stat")==STAT); assert(pc("gps")==GPS);
    assert(pc("cluster")==CLUSTER); assert(pc("role")==CLUSTER); assert(pc("role core")==CLUSTER);
    assert(pc("cluster accept")==CLUSTER_ACCEPT);
    assert(pc("stop")==STOP); assert(pc("{\"cmd\":\"stop\"}")==STOP);
    assert(pc("lora")==LORA); assert(pc("lora nodes")==LORA);      // link.web.ts sends lora + args too
    assert(pc("chans")==CHANS_QUERY);
    assert(pc("chans auto")==CHANS_SET); assert(pc("chans 1,6,11")==CHANS_SET);

    Parsed p=parseCmd("scan"); assert(p.cmd==SCAN && p.wifi && p.ble);
    p=parseCmd("{\"cmd\":\"scan\",\"wifi\":true,\"ble\":false}"); assert(p.cmd==SCAN && p.wifi && !p.ble);
    p=parseCmd("{\"cmd\":\"scan\",\"wifi\":false,\"ble\":true}"); assert(p.cmd==SCAN && !p.wifi && p.ble);
    p=parseCmd("{ \"cmd\" : \"scan\", \"wifi\" : false }\r\n"); assert(p.cmd==SCAN && !p.wifi && p.ble);

    p=parseCmd("band"); assert(p.cmd==BAND && p.band==2);
    p=parseCmd("{\"cmd\":\"band\",\"v\":\"2g4\"}"); assert(p.cmd==BAND && p.band==0);
    p=parseCmd("{\"cmd\":\"band\",\"v\":\"5g\"}"); assert(p.cmd==BAND && p.band==1);
    p=parseCmd("{\"cmd\":\"band\",\"v\":\"dual\"}"); assert(p.cmd==BAND && p.band==2);
    p=parseCmd("band 5g"); assert(p.cmd==BAND && p.band==1);

    const char* unsup[][2]={{"upload","upload"},{"upload x.csv","upload"},{"set ssid x","set"},{"logs","logs"},
        {"log 3","log"},{"bonds","bonds"},{"unpair","unpair"},{"mode link","mode"},{"hop","hop"},
        {"role node","role"},{"{\"cmd\":\"hop\",\"ms\":500}","hop"},{"node stop","node"},{"subghz logs","subghz"},
        {"gps scan","gps"},{"stream","stream"},{"cluster x","cluster"},{"sd","sd"}};
    for(auto& u:unsup){p=parseCmd(u[0]); assert(p.cmd==UNSUPPORTED); assert(!strcmp(p.word,u[1]));}
    puts("parse_each_command ok");
}

// Nothing ever offers this board a firmware image: ota in any form is answered unsupported.
static void ota_is_only_unsupported(){
    Parsed p=parseCmd("ota"); assert(p.cmd==UNSUPPORTED && !strcmp(p.word,"ota"));
    p=parseCmd("ota begin 123"); assert(p.cmd==UNSUPPORTED && !strcmp(p.word,"ota"));
    p=parseCmd("{\"cmd\":\"ota\"}"); assert(p.cmd==UNSUPPORTED && !strcmp(p.word,"ota"));
    puts("ota_is_only_unsupported ok");
}

// Our own console words are upper case and must reach the console untouched.
static void uppercase_is_ours(){
    assert(pc("SDCAT")==NONE); assert(pc("BRIDGE")==NONE); assert(pc("GPS")==NONE);
    assert(pc("SDCAT /logs/a.csv\r\n")==NONE); assert(pc("  GPS")==NONE);
    assert(pc("CMD:getnodesnapshot:")==NONE);
    assert(pc("")==NONE); assert(pc("\r\n")==NONE); assert(pc("   ")==NONE); assert(pc(nullptr)==NONE);
    puts("uppercase_is_ours ok");
}

static void junk_is_safe(){
    char big[201]; memset(big,'a',200); big[200]=0;
    Parsed p=parseCmd(big); assert(p.cmd==UNSUPPORTED && strlen(p.word)==15);
    char bigj[260]; snprintf(bigj,sizeof bigj,"{\"cmd\":\"%s\"}",big);
    p=parseCmd(bigj); assert(p.cmd==UNSUPPORTED && strlen(p.word)==15);
    // No NUL within MAX_LINE bytes: reads stop at MAX_LINE (ASan flags any byte past the heap block).
    char* raw=new char[MAX_LINE]; memset(raw,'z',MAX_LINE); {const char* h="{\"cmd\":\"scan\",\"wifi\":"; memcpy(raw,h,strlen(h));}
    p=parseCmd(raw); assert(p.cmd==SCAN && p.wifi && p.ble);   // "wifi":zzz... is not false
    memset(raw,'b',MAX_LINE);
    p=parseCmd(raw); assert(p.cmd==UNSUPPORTED && strlen(p.word)==15); delete[] raw;
    const char nul[]="stop\0garbage"; assert(pc(nul)==STOP);
    const char nul2[]="{\"cmd\":\"sc\0an\"}"; Cmd c=pc(nul2); assert(c==NONE||c==UNSUPPORTED);
    const char* bad[]={"{\"cmd\":","{\"cmd\":\"","{\"cmd\":\"scan","{\"cmd\"","{","{}","{\"cmd\":5}",
        "{\"cmd\":\"\"}","\"cmd\":\"scan\"","\xff\xfe","\x01\x02"};
    for(const char* b:bad){c=pc(b); assert(c==NONE||c==UNSUPPORTED);}
    // A whole "cmd" with its value cut off: the command, with defaults (nothing read past the end).
    p=parseCmd("{\"cmd\":\"band\",\"v\":"); assert(p.cmd==BAND && p.band==2);
    p=parseCmd("{\"cmd\":\"band\",\"v\":\"5"); assert(p.cmd==BAND && p.band==2);
    p=parseCmd("{\"cmd\":\"scan\",\"wifi\":"); assert(p.cmd==SCAN && p.wifi && p.ble);
    p=parseCmd("{\"cmd\":\"scan\",\"wifi\":fals"); assert(p.cmd==SCAN && p.wifi);
    // Every result's word is NUL-terminated within its 16 bytes, and replying with it is a valid line.
    const char* all[]={big,bigj,"ota","\xff\xfe\xfd","a\"b\\c"};
    for(const char* a:all){
        p=parseCmd(a); assert(memchr(p.word,0,sizeof p.word));
        if(p.cmd==UNSUPPORTED){char out[MAX_LINE]; size_t n=fmtUnsupported(out,sizeof out,p.word); assert(n && validLine(out,n));}
    }
    puts("junk_is_safe ok");
}

// ---- the handheld's logs (files / file get / file stop) ----
static void parse_file_commands(){
    assert(pc("files")==FILES); assert(pc("{\"cmd\":\"files\"}")==FILES);
    assert(pc("files x")==UNSUPPORTED);
    assert(pc("file stop")==FILE_STOP);
    Parsed p=parseCmd("file get sessions/WD-0012.csv");
    assert(p.cmd==FILE_GET && !strcmp(p.arg,"sessions/WD-0012.csv") && p.off==0);
    p=parseCmd("file get captures/capture0007.pcap 4096\r\n");
    assert(p.cmd==FILE_GET && !strcmp(p.arg,"captures/capture0007.pcap") && p.off==4096);
    p=parseCmd("{\"cmd\":\"file get sessions/a.csv 10\"}");
    assert(p.cmd==FILE_GET && !strcmp(p.arg,"sessions/a.csv") && p.off==10);
    p=parseCmd("file get   sessions/a.csv   7  ");
    assert(p.cmd==FILE_GET && !strcmp(p.arg,"sessions/a.csv") && p.off==7);
    // A bad offset or a name too long to keep leaves arg empty: the session refuses it, never guesses.
    p=parseCmd("file get sessions/a.csv x1"); assert(p.cmd==FILE_GET && !p.arg[0]);
    p=parseCmd("file get sessions/a.csv 99999999999"); assert(p.cmd==FILE_GET && !p.arg[0]);
    p=parseCmd("file get sessions/a.csv 1 2"); assert(p.cmd==FILE_GET && !p.arg[0]);
    std::string longName="file get sessions/"+std::string(sizeof p.arg,'a');
    p=parseCmd(longName.c_str()); assert(p.cmd==FILE_GET && !p.arg[0]);
    p=parseCmd("file get"); assert(p.cmd==FILE_GET && !p.arg[0]);
    assert(pc("file")==UNSUPPORTED); assert(pc("file put x")==UNSUPPORTED); assert(pc("file stop now")==UNSUPPORTED);
    puts("parse_file_commands ok");
}

static void file_lines(){
    char out[MAX_LINE];
    size_t n=fmtVfile(out,sizeof out,"sessions/WD-0012.csv",48211);
    assert(n && !strcmp(out,"@SIGIL {\"t\":\"vfile\",\"n\":\"sessions/WD-0012.csv\",\"b\":48211}\n"));
    n=fmtVfiles(out,sizeof out,2,nullptr);
    assert(n && !strcmp(out,"@SIGIL {\"t\":\"vfiles\",\"count\":2}\n"));
    n=fmtVfiles(out,sizeof out,0,"no card");
    assert(n && !strcmp(out,"@SIGIL {\"t\":\"vfiles\",\"count\":0,\"err\":\"no card\"}\n"));
    n=fmtVchunk(out,sizeof out,"sessions/a.csv",5,(const uint8_t*)"world",5);
    assert(n && !strcmp(out,"@SIGIL {\"t\":\"vchunk\",\"n\":\"sessions/a.csv\",\"o\":5,\"e\":10,\"d\":\"d29ybGQ=\"}\n"));
    n=fmtVdone(out,sizeof out,"sessions/a.csv",10,nullptr);
    assert(n && !strcmp(out,"@SIGIL {\"t\":\"vdone\",\"n\":\"sessions/a.csv\",\"b\":10}\n"));
    n=fmtVdone(out,sizeof out,"x",0,"no such file");
    assert(n && !strcmp(out,"@SIGIL {\"t\":\"vdone\",\"n\":\"x\",\"err\":\"no such file\"}\n"));
    // The longest name with a full chunk still fits one line.
    std::string name="sessions/"+std::string(vfiles::NAME-1-9,'a');
    uint8_t full[vfiles::CHUNK]; memset(full,0xAB,sizeof full);
    n=fmtVchunk(out,sizeof out,name.c_str(),4000000000u,full,sizeof full);
    assert(n && n<MAX_LINE-1);
    assert(fmtVchunk(out,sizeof out,"x",0,full,vfiles::CHUNK+1)==0 && !out[0]);   // never more than a chunk
    puts("file_lines ok");
}

// ---- time <utc> ----
static void parse_and_format_time(){
    Parsed p=parseCmd("time 1766000000");
    assert(p.cmd==TIME && p.utc==1766000000u);
    p=parseCmd("time 1577836800 \r\n"); assert(p.cmd==TIME && p.utc==1577836800u);
    p=parseCmd("time 4102444800"); assert(p.cmd==TIME && p.utc==4102444800u);
    const char* bad[]={"time","time ","time abc","time 12","time 99999999999","time 1577836799","time 4102444801",
                       "time 17660000x0","time 1766000000 1","time -1766000000","time 01766000000"};
    for(const char* b:bad){p=parseCmd(b); assert(p.cmd==UNSUPPORTED && !strcmp(p.word,"time"));}
    char out[MAX_LINE]; size_t n=fmtTime(out,sizeof out,7,123456);
    assert(n && validLine(out,n));
    assert(!strcmp(out,"@SIGIL {\"t\":\"time\",\"boot\":7,\"ms\":123456}\n"));
    char tiny[8]; assert(fmtTime(tiny,sizeof tiny,7,1)==0);
    puts("time ok");
}

int main(){
    parse_and_format_time();
    validator_rejects();
    constants();
    info_identity();
    wifi_with_and_without_fix();
    ble_line();
    gps_stat_drive_chans();
    json_escapes_hostile_names();
    enc_vocabulary();
    cluster_list_truncates_but_counts_all();
    cluster_tree();
    overflow_returns_zero();
    non_finite_numbers();
    parse_each_command();
    ota_is_only_unsupported();
    uppercase_is_ours();
    junk_is_safe();
    parse_file_commands();
    file_lines();
    puts("test_sigil_wire: all ok");
    return 0;
}
