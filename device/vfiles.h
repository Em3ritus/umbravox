// The handheld's logs as Rune imports them over the Sigil link ("files", "file get", rune_session.h).
// Rune names a file "<folder>/<leaf>" with folder sessions or captures and a plain leaf; anything else is
// refused. A session on the card is a folder (/umbravox/sessions/WD-<stamp>/wifi.csv, track.gpx, ...);
// Rune keeps flat files, so a session folder goes on the wire as sessions/WD-<stamp>.csv (its wifi.csv)
// and sessions/WD-<stamp>.gpx (its track.gpx); its nofix.csv (Wi-Fi rows without GPS) goes as the third
// name nofix/WD-<stamp>.csv, skipped by the caller when the session has none. Its clients.csv and probes.csv are not offered: Rune lists
// every sessions/*.csv as a WiGLE upload. Pure: no Arduino, no heap. Host-tested in sim/test_vfiles.cpp.
// Rune side: rune app/src/umbravox/pullcore.ts (okName) and desktop/vfiles.js (target).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

namespace vfiles {

constexpr size_t NAME=48;     // a wire name with its NUL
constexpr size_t PATH=80;     // a card path with its NUL
constexpr size_t CHUNK=192;   // raw bytes per vchunk line: 256 base64 chars, so the line stays under 384
enum Folder:uint8_t { SESSIONS, CAPTURES };

// One directory entry kept for the listing. A longer leaf is never kept (it would name another file).
struct Entry { char leaf[40]{}; bool dir=false; };

namespace detail {
inline bool leafChar(char c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-';
}
inline bool hasPrefix(const char* s,const char* p){return strncmp(s,p,strlen(p))==0;}
inline bool endsWith(const char* s,size_t n,const char* suf){
    const size_t k=strlen(suf);
    return n>=k&&memcmp(s+n-k,suf,k)==0;
}
inline char lower(char c){return (c>='A'&&c<='Z')?char(c+32):c;}
// strcmp ignoring ASCII case, as FAT does.
inline int cmpNoCase(const char* a,const char* b){
    for(;;++a,++b){
        const char x=lower(*a), y=lower(*b);
        if(x!=y||!x)return int((unsigned char)x)-int((unsigned char)y);
    }
}
} // namespace detail

// A plain file name: letters, digits, '.', '_', '-'; not empty; not starting with '.' (so never "." or "..").
inline bool okLeaf(const char* s,size_t n){
    if(!s||!n||s[0]=='.')return false;
    for(size_t i=0;i<n;++i)if(!detail::leafChar(s[i]))return false;
    return true;
}

// "sessions/<leaf>", "captures/<leaf>" or "nofix/<leaf>", short enough for NAME.
inline bool okName(const char* n){
    if(!n)return false;
    const size_t len=strnlen(n,NAME);
    if(len>=NAME)return false;
    const char* leaf=nullptr;
    if(detail::hasPrefix(n,"nofix/"))leaf=n+6;
    else if(detail::hasPrefix(n,"sessions/"))leaf=n+9;
    else if(detail::hasPrefix(n,"captures/"))leaf=n+9;
    else return false;
    return okLeaf(leaf,len-size_t(leaf-n));
}

// Where a wire name may be on the card, in the order to try: for sessions/X.csv the session folder's
// wifi.csv, then an old flat file; X.gpx likewise with track.gpx; nofix/X.csv the folder's nofix.csv only. Returns how many (0: refused).
inline int cardPaths(const char* name,char out[2][PATH]){
    if(!okName(name))return 0;
    int k=0;
    if(detail::hasPrefix(name,"nofix/")){
        const char* nl=name+6;
        const size_t nn=strlen(nl);
        if(nn>4&&detail::endsWith(nl,nn,".csv")){
            const int z=snprintf(out[0],PATH,"/umbravox/sessions/%.*s/nofix.csv",int(nn-4),nl);
            if(z>0&&size_t(z)<PATH)k=1;
        }
        return k;
    }
    const char* leaf=name+9;
    const size_t n=strnlen(leaf,NAME);
    if(detail::hasPrefix(name,"sessions/")){
        const char* inner=detail::endsWith(leaf,n,".csv")?"wifi.csv":detail::endsWith(leaf,n,".gpx")?"track.gpx":nullptr;
        if(inner&&n>4){
            const int z=snprintf(out[k],PATH,"/umbravox/sessions/%.*s/%s",int(n-4),leaf,inner);
            if(z>0&&size_t(z)<PATH)++k;
        }
        const int z=snprintf(out[k],PATH,"/umbravox/sessions/%s",leaf);
        if(z>0&&size_t(z)<PATH)++k;
    }else{
        const int z=snprintf(out[k],PATH,"/umbravox/captures/%s",leaf);
        if(z>0&&size_t(z)<PATH)++k;
    }
    return k;
}

// How many wire names an entry of `f` gives: a session folder 3, a plain file 1, a folder in captures or
// any name Rune would refuse 0.
inline int filesIn(Folder f,const Entry& e){
    if(!okLeaf(e.leaf,strnlen(e.leaf,sizeof e.leaf)))return 0;
    if(e.dir)return f==SESSIONS?3:0;
    return 1;
}

// The k-th wire name of an entry (k < filesIn). False if there is none or it does not fit.
inline bool wireName(Folder f,const Entry& e,int k,char* out,size_t cap){
    if(!out||!cap||k<0||k>=filesIn(f,e))return false;
    const char* folder=f==SESSIONS?(k==2?"nofix":"sessions"):"captures";
    const char* ext=!e.dir?"":k==1?".gpx":".csv";
    const int z=snprintf(out,cap,"%s/%s%s",folder,e.leaf,ext);
    if(z<0||size_t(z)>=cap||!okName(out)){out[0]=0;return false;}
    return true;
}

// Keeps the `cap` greatest leaves (newest, for WD-<date> and capture<NNNN> names), greatest first.
inline void keepNewest(Entry* list,int& n,int cap,const char* leaf,bool dir){
    if(!list||cap<=0||!leaf)return;
    const size_t len=strnlen(leaf,sizeof list[0].leaf);
    if(len>=sizeof list[0].leaf)return;
    int at=0;
    while(at<n&&detail::cmpNoCase(list[at].leaf,leaf)>=0)++at;
    if(at>=cap)return;
    const int last=n<cap?n:cap-1;            // the slot that receives the shifted tail's end
    for(int i=last;i>at;--i)list[i]=list[i-1];
    memcpy(list[at].leaf,leaf,len); list[at].leaf[len]=0; list[at].dir=dir;
    if(n<cap)++n;
}

// Standard base64 with padding. Returns the length, or 0 with out[0]==0 when it does not fit with its NUL.
inline size_t base64(const uint8_t* in,size_t n,char* out,size_t cap){
    static const char A[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if(!out||!cap)return 0;
    out[0]=0;
    const size_t need=(n+2)/3*4;
    if(need+1>cap||(n&&!in))return 0;
    size_t o=0;
    for(size_t i=0;i<n;i+=3){
        const uint32_t v=uint32_t(in[i])<<16|(i+1<n?uint32_t(in[i+1])<<8:0)|(i+2<n?uint32_t(in[i+2]):0);
        out[o++]=A[(v>>18)&63]; out[o++]=A[(v>>12)&63];
        out[o++]=i+1<n?A[(v>>6)&63]:'=';
        out[o++]=i+2<n?A[v&63]:'=';
    }
    out[o]=0;
    return o;
}

} // namespace vfiles
