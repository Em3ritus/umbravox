// The handheld's logs as Rune names them (device/vfiles.h): which names are allowed, where each lives on the
// card, how a card listing becomes wire names, which entries are kept, and the base64 for vchunk lines.
// Rune side: app/src/umbravox/pullcore.ts (okName) and desktop/vfiles.js (target).
#include "../device/vfiles.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
using namespace vfiles;

static Entry ent(const char* leaf,bool dir){Entry e; snprintf(e.leaf,sizeof e.leaf,"%s",leaf); e.dir=dir; return e;}

static void names_allowed(){
    assert(okName("sessions/WD-20261219-0102.csv"));
    assert(okName("sessions/WD-20261219-0102.gpx"));
    assert(okName("captures/capture0007.pcap"));
    assert(okName("captures/a_b-c.1"));
    puts("names_allowed ok");
}

static void names_refused(){
    assert(!okName(nullptr));
    assert(!okName(""));
    assert(!okName("sessions/"));                 // no leaf
    assert(!okName("sessions/.."));               // never a parent
    assert(!okName("sessions/../settings.json"));
    assert(!okName("sessions/.hidden"));
    assert(!okName("captures/a/b.pcap"));         // one level only
    assert(!okName("themes/x.png"));              // only the two folders
    assert(!okName("/umbravox/sessions/x.csv"));  // wire names are relative
    assert(!okName("Sessions/x.csv"));            // folder names exactly
    assert(!okName("sessions/a b.csv"));
    assert(!okName("sessions/a\\b.csv"));
    assert(!okName("sessions/a%2f.csv"));
    // Length: NAME includes the NUL, so 47 characters is the most.
    std::string n47="sessions/"+std::string(47-9,'a');
    assert(okName(n47.c_str()));
    std::string n48=n47+"a";
    assert(!okName(n48.c_str()));
    puts("names_refused ok");
}

static void card_paths(){
    char p[2][PATH];
    // A session CSV: the session folder's wifi.csv first, then an old flat file.
    assert(cardPaths("sessions/WD-0012.csv",p)==2);
    assert(!strcmp(p[0],"/umbravox/sessions/WD-0012/wifi.csv"));
    assert(!strcmp(p[1],"/umbravox/sessions/WD-0012.csv"));
    // Its track: track.gpx.
    assert(cardPaths("sessions/WD-0012.gpx",p)==2);
    assert(!strcmp(p[0],"/umbravox/sessions/WD-0012/track.gpx"));
    assert(!strcmp(p[1],"/umbravox/sessions/WD-0012.gpx"));
    // Anything else in sessions is only a flat file (clients.csv/probes.csv are never named on the wire).
    assert(cardPaths("sessions/notes.txt",p)==1);
    assert(!strcmp(p[0],"/umbravox/sessions/notes.txt"));
    // ".csv" alone is not a session folder name.
    assert(cardPaths("sessions/x.csv",p)==2);
    assert(!strcmp(p[0],"/umbravox/sessions/x/wifi.csv"));
    // Captures are flat.
    assert(cardPaths("captures/capture0003.pcap",p)==1);
    assert(!strcmp(p[0],"/umbravox/captures/capture0003.pcap"));
    // Refused names give no path at all.
    assert(cardPaths("sessions/../x.csv",p)==0);
    assert(cardPaths("logs/x.csv",p)==0);
    // nofix/WD-X.csv is the session's nofix.csv, with no flat fallback.
    assert(cardPaths("nofix/WD-X.csv",p)==1);
    assert(!strcmp(p[0],"/umbravox/sessions/WD-X/nofix.csv"));
    assert(cardPaths("nofix/WD-X.gpx",p)==0);
    assert(cardPaths("nofix/.csv",p)==0);
    assert(cardPaths("nofix/../x.csv",p)==0);
    assert(cardPaths("nofix/a/b.csv",p)==0);
    puts("card_paths ok");
}

static void listing_to_wire_names(){
    char n[NAME];
    // A session folder gives its CSV then its GPX.
    const Entry sf=ent("WD-0012",true);
    assert(filesIn(SESSIONS,sf)==3);
    assert(wireName(SESSIONS,sf,0,n,sizeof n)&&!strcmp(n,"sessions/WD-0012.csv"));
    assert(wireName(SESSIONS,sf,1,n,sizeof n)&&!strcmp(n,"sessions/WD-0012.gpx"));
    assert(wireName(SESSIONS,sf,2,n,sizeof n)&&!strcmp(n,"nofix/WD-0012.csv"));
    assert(!wireName(SESSIONS,sf,3,n,sizeof n));
    assert(!wireName(SESSIONS,sf,-1,n,sizeof n));
    // An old flat session file is itself.
    const Entry ff=ent("WD-0001.csv",false);
    assert(filesIn(SESSIONS,ff)==1);
    assert(wireName(SESSIONS,ff,0,n,sizeof n)&&!strcmp(n,"sessions/WD-0001.csv"));
    // A capture file is itself; a folder in captures is skipped.
    const Entry cf=ent("capture0007.pcap",false);
    assert(filesIn(CAPTURES,cf)==1);
    assert(wireName(CAPTURES,cf,0,n,sizeof n)&&!strcmp(n,"captures/capture0007.pcap"));
    assert(filesIn(CAPTURES,ent("junk",true))==0);
    // Names Rune would refuse are never offered.
    assert(filesIn(SESSIONS,ent(".Trashes",true))==0);
    assert(filesIn(CAPTURES,ent("a b.pcap",false))==0);
    assert(filesIn(SESSIONS,ent("",false))==0);
    // A leaf that fits the card but not the wire name is not sent (out is emptied).
    const Entry lf=ent(std::string(39,'a').c_str(),true);
    assert(!wireName(SESSIONS,lf,0,n,sizeof n)&&n[0]==0);
    // Too small a buffer is refused, not truncated.
    char small[12];
    assert(!wireName(SESSIONS,sf,0,small,sizeof small)&&small[0]==0);
    assert(!wireName(SESSIONS,sf,0,nullptr,0));
    puts("listing_to_wire_names ok");
}

static void keep_newest(){
    Entry l[3]; int n=0;
    keepNewest(l,n,3,"WD-0002",true);
    keepNewest(l,n,3,"WD-0005",true);
    keepNewest(l,n,3,"WD-0001",true);
    assert(n==3);
    assert(!strcmp(l[0].leaf,"WD-0005")&&!strcmp(l[1].leaf,"WD-0002")&&!strcmp(l[2].leaf,"WD-0001"));
    // Full: an older one is dropped, a newer one pushes the oldest out.
    keepNewest(l,n,3,"WD-0000",true);
    assert(n==3&&!strcmp(l[2].leaf,"WD-0001"));
    keepNewest(l,n,3,"WD-0009",false);
    assert(n==3&&!strcmp(l[0].leaf,"WD-0009")&&!l[0].dir);
    assert(!strcmp(l[1].leaf,"WD-0005")&&l[1].dir&&!strcmp(l[2].leaf,"WD-0002"));
    // Case is ignored as on FAT: "wd-0007" sorts between 0009 and 0005.
    keepNewest(l,n,3,"wd-0007",true);
    assert(!strcmp(l[0].leaf,"WD-0009")&&!strcmp(l[1].leaf,"wd-0007")&&!strcmp(l[2].leaf,"WD-0005"));
    // A leaf too long to keep whole is not kept at all.
    keepNewest(l,n,3,std::string(40,'z').c_str(),false);
    assert(n==3&&!strcmp(l[0].leaf,"WD-0009"));
    // Bad arguments change nothing.
    keepNewest(l,n,0,"WD-9999",true);
    keepNewest(l,n,3,nullptr,true);
    keepNewest(nullptr,n,3,"WD-9999",true);
    assert(n==3&&!strcmp(l[0].leaf,"WD-0009"));
    // cap 1 keeps only the newest.
    Entry one[1]; int m=0;
    for(const char* s:{"capture0002","capture0010","capture0001"})keepNewest(one,m,1,s,false);
    assert(m==1&&!strcmp(one[0].leaf,"capture0010"));
    puts("keep_newest ok");
}

static void base64_encodes(){
    char o[64];
    const uint8_t* s=reinterpret_cast<const uint8_t*>("foobar");
    // RFC 4648 test vectors.
    const char* want[]={"","Zg==","Zm8=","Zm9v","Zm9vYg==","Zm9vYmE=","Zm9vYmFy"};
    for(size_t k=0;k<=6;++k){
        const size_t n=base64(s,k,o,sizeof o);
        assert(n==strlen(want[k])&&!strcmp(o,want[k]));
    }
    // Binary, every byte value through the alphabet's ends.
    const uint8_t bin[]={0x00,0xFF,0xFE,0xFB,0xEF,0xBE};
    assert(base64(bin,sizeof bin,o,sizeof o)==8&&!strcmp(o,"AP/+++++"));
    // A full chunk fits the line's buffer exactly: 192 bytes -> 256 chars + NUL.
    uint8_t chunk[CHUNK]; for(size_t i=0;i<CHUNK;++i)chunk[i]=uint8_t(i*7);
    char big[CHUNK/3*4+1];
    assert(base64(chunk,CHUNK,big,sizeof big)==256&&strlen(big)==256);
    // One byte short of room: refused, emptied.
    assert(base64(chunk,CHUNK,big,sizeof big-1)==0&&big[0]==0);
    assert(base64(s,3,o,4)==0&&o[0]==0);          // "Zm9v" needs 5 with its NUL
    assert(base64(s,3,o,5)==4&&!strcmp(o,"Zm9v"));
    assert(base64(nullptr,3,o,sizeof o)==0&&o[0]==0);
    assert(base64(s,3,nullptr,0)==0);
    puts("base64_encodes ok");
}

int main(){
    names_allowed();
    names_refused();
    card_paths();
    listing_to_wire_names();
    keep_newest();
    base64_encodes();
    puts("test_vfiles: all ok");
}
