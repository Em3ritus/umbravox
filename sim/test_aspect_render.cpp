// Host test for ui/aspect_render.h: strip tiling + no OOB both profiles; a
// sweep-name change repainted over its row matches a full repaint; GPS cell
// region==full; a not-live ALERT still tiles cleanly.
// Build:
//   g++ -std=c++17 -I. -Isim sim/test_aspect_render.cpp ui/palette.cpp \
//       ui/themepack.cpp ui/muffinseal.cpp ui/motif.cpp ui/canvas.cpp ui/font5x7.cpp -o /tmp/tasr1 -lm
#include "../ui/aspect_render.h"
#include "../ui/palette.h"
#include "aspect_fixture.h"
#include <cstdio>
#include <cstring>
#include <vector>
using namespace aspr;

struct FbSink : Sink {
    int W,H; std::vector<uint16_t> fb; std::vector<int> cnt; bool oob=false;
    FbSink(int w,int h):W(w),H(h),fb(w*h,0),cnt(w*h,0){}
    void strip(int x,int y,int w,int h,const uint16_t* px) override {
        for(int ry=0;ry<h;ry++) for(int rx=0;rx<w;rx++){ const int gx=x+rx,gy=y+ry;
            if(gx<0||gx>=W||gy<0||gy>=H){ oob=true; continue; } fb[gy*W+gx]=px[ry*w+rx]; ++cnt[gy*W+gx]; } }
};
static int fails=0, checks=0;
static void expect(bool c,const char* m){ ++checks; if(!c){++fails;printf("  FAIL %s\n",m);} else printf("  ok   %s\n",m); }

// The live (controls) half: the CYD goldens and regress do not draw it, so these states are pinned by pixel hashes
// captured from v1 drawControls before the Task 7 extraction (62bca44). Never refreshed to make a change pass.
static void ctlStates(std::vector<AspectScene>& out,uint8_t theme,int W,int H){
    auto base=[&](){AspectScene s=aspfix::demo(theme);s.controls=true;s.brightness=30;s.idleIdx=3;s.idleMode=ui::IDLE_ANIM;return s;};
    for(int tab=0;tab<3;tab++)for(bool live:{false,true})for(int sens:{-1,12}){AspectScene s=base();s.alertLive=live;s.control.tab=tab;s.control.sensitivity=sens;out.push_back(s);}
    {AspectScene s=base();s.idleIdx=0;s.idleMode=ui::IDLE_OFF;out.push_back(s);}
    {AspectScene s=base();s.idleMode=ui::IDLE_DIM;s.plain=true;s.control.tab=2;out.push_back(s);}
    for(int ed=0;ed<12;ed++){if(ed==4)continue;AspectScene s=base();s.alertLive=true;s.control.editor=ed;out.push_back(s);}
    {AspectScene s=base();s.control.editor=6;s.control.sensitivity=-1;out.push_back(s);}
    for(int ed:{0,6}){AspectScene s=base();s.control.editor=ed;s.control.error=true;out.push_back(s);}
    const auto pad=displayctl::layout(W,H).pad;
    {AspectScene s=base();s.control.editor=4;out.push_back(s);}                                   // empty, never touched
    {AspectScene s=base();s.control.editor=4;auto& v=s.control;v.down=true;v.x=pad.x+40;v.y=pad.y+30;v.count=5;
     for(int i=0;i<5;i++)v.trail[i]={int16_t(pad.x+20+i*7),int16_t(pad.y+30+i*3),i==0};out.push_back(s);}   // pressed
    {AspectScene s=base();s.control.editor=4;auto& v=s.control;v.down=true;v.x=pad.x+pad.w-3;v.y=pad.y+pad.h-3;v.count=32;
     for(int i=0;i<32;i++)v.trail[i]={int16_t(pad.x+2+i*9%(pad.w-4)),int16_t(pad.y+2+i*5%(pad.h-4)),i%8==0};out.push_back(s);}  // 32 dots
    {AspectScene s=out.back();s.control.down=false;out.push_back(s);}                             // released
}
static uint32_t fnv(const std::vector<uint16_t>& fb){uint32_t h=2166136261u;for(uint16_t p:fb){h=(h^(p&0xff))*16777619u;h=(h^(p>>8))*16777619u;}return h;}
static std::vector<uint32_t> ctlHashes(int W,int H,uint8_t theme){
    pal::setTheme(theme);std::vector<AspectScene> st;ctlStates(st,theme,W,H);std::vector<uint32_t> out;Compositor comp;
    for(auto& s:st){FbSink fb(W,H);comp.renderFull(W,H,s,fb);out.push_back(fnv(fb.fb));}
    return out;
}

int main(){
    pal::setTheme(pal::TH_UMBRAVOX);
    Compositor comp;
    for (int P=0;P<2;++P){
        const int W=P?320:480, H=P?240:320; char m[96];
        const AspectScene sc = aspfix::demo(pal::TH_UMBRAVOX);
        FbSink fb(W,H); comp.renderFull(W,H,sc,fb);
        snprintf(m,sizeof m,"%dx%d no OOB",W,H); expect(!fb.oob,m);
        bool once=true; for(int i=0;i<W*H;i++) if(fb.cnt[i]!=1){ once=false; break; }
        snprintf(m,sizeof m,"%dx%d strips tile exactly once",W,H); expect(once,m);

        AspectScene nl = aspfix::demo(pal::TH_UMBRAVOX, false);   // ALERT not live
        FbSink nf(W,H); comp.renderFull(W,H,nl,nf);
        bool nonce=true; for(int i=0;i<W*H;i++) if(nf.cnt[i]!=1){ nonce=false; break; }
        snprintf(m,sizeof m,"%dx%d not-live ALERT tiles cleanly",W,H); expect(nonce && !nf.oob,m);

        const uieng::AspectLayout L = uieng::aspect(W,H);
        AspectScene chg = sc; chg.sweepName = "PULSE";
        FbSink full(W,H); comp.renderFull(W,H,chg,full);
        FbSink reg(W,H);  comp.renderFull(W,H,sc,reg);
        comp.renderRegion(W,H,chg,L.rows[1],reg);
        bool match=true; for(int i=0;i<W*H;i++) if(reg.fb[i]!=full.fb[i]){ match=false; break; }
        snprintf(m,sizeof m,"%dx%d sweep change: row region == full",W,H); expect(match,m);

        AspectScene labels=sc;labels.plain=!sc.plain;
        FbSink lf(W,H),lp(W,H);comp.renderFull(W,H,labels,lf);comp.renderFull(W,H,sc,lp);
        comp.renderRegion(W,H,labels,L.labels,lp);
        expect(lp.fb==lf.fb && lf.fb!=fb.fb,"Labels toggle erases previous value; region equals full repaint");
        const uieng::Rect gcell = L.statusCells[0];
        AspectScene stl = sc; stl.gps = {true,3,12,30000};
        FbSink gf(W,H); comp.renderFull(W,H,stl,gf);
        FbSink gr(W,H); comp.renderFull(W,H,sc,gr);
        comp.renderRegion(W,H,stl,gcell,gr);
        bool gmatch=true; for(int i=0;i<W*H;i++) if(gr.fb[i]!=gf.fb[i]){ gmatch=false; break; }
        snprintf(m,sizeof m,"%dx%d GPS fresh->stale: GPS cell region == full",W,H); expect(gmatch,m);
    }

    { // controls_pixels_unchanged: v1's live half, hashed before the extraction (see ctlStates).
        struct G{int W,H,theme;uint32_t h[32];};
        static const G gold[]={
    {480,320,0,{0xfbe34ef1u,0xfbe34ef1u,0xfbe34ef1u,0xfbe34ef1u,0xd6013c00u,0x19d4ee75u,0xd6013c00u,0x19d4ee75u,0xa7a6dc84u,0xa7a6dc84u,0x5ad958c9u,0x5ad958c9u,0xd038c959u,0xebb31bd1u,0xc10e1894u,0x1e6c31ebu,0xb60019cfu,0xbfbc1357u,0xfc0c0ac3u,0xcd1ecf8bu,0x6d85d090u,0x7b52d3a3u,0x662f0880u,0xc1998f77u,0x20ecb9bcu,0x2fc167c7u,0x9e7ef6d8u,0x8b3ded87u,0x3b501f7bu,0x2b68c125u,0x4f464001u,0xc315e413u}},
    {480,320,2,{0x57077d9au,0x57077d9au,0x57077d9au,0x57077d9au,0xc0813672u,0x2c11a060u,0xc0813672u,0x2c11a060u,0xa464c356u,0xa464c356u,0xac6e477cu,0xac6e477cu,0x11ac9cc2u,0x35e3d564u,0x82d4aac7u,0xf8d2e756u,0x504b197eu,0x3d9ebb62u,0xa9aca636u,0xf1c2b062u,0xc9f0a407u,0x6f91d95eu,0x18954df7u,0xbb046036u,0xd23f7607u,0x7827fd72u,0x63f0d257u,0x2af28356u,0xed27304eu,0x7a80e8bcu,0x6429de0cu,0x5fa72b02u}},
    {320,240,0,{0x94f6c927u,0x94f6c927u,0x94f6c927u,0x94f6c927u,0xba15548au,0x914a77bfu,0xba15548au,0x914a77bfu,0xad625586u,0xad625586u,0x2ad9339bu,0x2ad9339bu,0x8b6e90dfu,0xf8ddbcf3u,0x8c2c299au,0xab305f29u,0xf07fa24du,0x2f2965a5u,0xe1a54121u,0xa4a26529u,0x8322efa6u,0x7f2b63d1u,0xc4a93866u,0xe1eac4c5u,0xd6a6ba62u,0x8cd71b55u,0x3ed12616u,0x5d0a63edu,0xd63fe2d1u,0x3c6ed003u,0x6b5ef943u,0xfee14da5u}},
    {320,240,2,{0xfff6099eu,0xfff6099eu,0xfff6099eu,0xfff6099eu,0x1ec0e25eu,0xdbd1a844u,0x1ec0e25eu,0xdbd1a844u,0xf8dbbdd2u,0xf8dbbdd2u,0xfe6f2150u,0xfe6f2150u,0x8742f166u,0x0ef28198u,0xe74e252bu,0x077c1e6au,0x08c52cf2u,0xf9b97076u,0xc704a40au,0x627b41d6u,0x81dd397bu,0x5553c882u,0x9ba70eabu,0x7618f50au,0xf0a6296bu,0xa6753536u,0x84e284e3u,0x441b8072u,0xba6c1962u,0x3b23d050u,0x0973bd64u,0xa82e4b02u}},
        };
        for(const auto& g:gold){auto h=ctlHashes(g.W,g.H,(uint8_t)g.theme);bool same=h.size()==32;
            for(size_t i=0;same&&i<h.size();i++)if(h[i]!=g.h[i]){same=false;printf("  state %zu: 0x%08xu\n",i,h[i]);}
            char m[96];snprintf(m,sizeof m,"%dx%d theme %d: controls pixels equal v1 (32 states)",g.W,g.H,g.theme);expect(same,m);}
        pal::setTheme(pal::TH_UMBRAVOX);
    }
    { // control_text_matches_draw: controlText gives v1's wording and enabled set, as literals (pixels: the hashes above).
        AspectScene sc=aspfix::demo(pal::TH_UMBRAVOX);sc.controls=true;sc.brightness=30;sc.idleIdx=3;sc.idleMode=ui::IDLE_ANIM;
        struct Card{const char *title,*value;bool on;};
        auto cards=[&](const AspectScene& x,const Card (&w)[4],const char* m){ControlText t;memset(&t,0x5a,sizeof t);controlText(x,t);bool ok=true;
            for(int i=0;i<4;i++)ok=ok&&!strcmp(t.title[i],w[i].title)&&!strcmp(t.value[i],w[i].value)&&t.enabled[i]==w[i].on;
            ok=ok&&!t.edTitle[0]&&!t.edValue[0]&&!t.edNote[0]&&!t.status[0]&&!t.dflt[0]&&t.error==x.control.error;expect(ok,m);};
        const Card tab0[4]={{"BRIGHTNESS","30%",true},{"IDLE AFTER","60 SEC",true},{"WHEN IDLE","ANIMATION",true},{"ORIENTATION","LANDSCAPE",false}};
        const Card tab1[4]={{"TOUCH TEST","OPEN PAD",true},{"CALIBRATION","FACTORY MAP",false},{"SENSITIVITY","12",true},{"WAKE TOUCH","WAKE ONLY",false}};
        const Card tab1f[4]={tab1[0],tab1[1],{"SENSITIVITY","FACTORY",false},tab1[3]};
        const Card tab2[4]={{"THEME","UMBRAVOX",true},{"SWEEP","RADAR",true},{"ALERT STYLE","WARD",true},{"LABELS","BRAND",true}};
        const Card tab2n[4]={tab2[0],tab2[1],{"ALERT STYLE","WARD",false},tab2[3]};
        {AspectScene x=sc;cards(x,tab0,"tab DISPLAY cards");}
        {AspectScene x=sc;x.control.tab=1;cards(x,tab1,"tab TOUCH cards, sensitivity 12");x.control.sensitivity=-1;cards(x,tab1f,"tab TOUCH cards, FACTORY dim");}
        {AspectScene x=sc;x.control.tab=2;x.alertLive=true;cards(x,tab2,"tab APPEARANCE cards, ALERT live");x.alertLive=false;cards(x,tab2n,"tab APPEARANCE cards, ALERT not live");}
        {AspectScene x=sc;x.idleIdx=0;x.idleMode=ui::IDLE_OFF;x.brightness=100;const Card w[4]={{"BRIGHTNESS","100%",true},{"IDLE AFTER","NEVER",true},{"WHEN IDLE","OFF",true},tab0[3]};cards(x,w,"NEVER, OFF, 100%");}
        {AspectScene x=sc;x.idleIdx=5;x.idleMode=ui::IDLE_DIM;const Card w[4]={tab0[0],{"IDLE AFTER","300 SEC",true},{"WHEN IDLE","DIM",true},tab0[3]};cards(x,w,"300 SEC, DIM");}
        {AspectScene x=sc;x.control.tab=2;x.plain=true;x.alertLive=true;x.themeName="GLACIER";const Card w[4]={{"THEME","GLACIER",true},tab2[1],tab2[2],{"LABELS","PLAIN",true}};cards(x,w,"PLAIN, theme name");}
        {AspectScene x=sc;x.control.error=true;cards(x,tab0,"error flag carried with no editor");}
        // Editors 0-11 (4 is the pad: no value or note, a status line, CLEAR).
        const char* const keep="Changes preview live and save automatically";
        const struct{int ed;const char *title,*value,*note,*dflt;} eds[]={{0,"BRIGHTNESS","30%",keep,"DEFAULT"},{1,"IDLE AFTER","60 SEC",keep,"DEFAULT"},
            {2,"WHEN IDLE","ANIMATION",keep,"DEFAULT"},{3,"ORIENTATION","LANDSCAPE",keep,"DEFAULT"},{4,"TOUCH TEST","","","CLEAR"},
            {5,"CALIBRATION","FACTORY MAP",keep,"DEFAULT"},{6,"SENSITIVITY","12","Lower = more sensitive. DONE applies.","DEFAULT"},
            {7,"WAKE TOUCH","WAKE ONLY",keep,"DEFAULT"},{8,"THEME","UMBRAVOX",keep,"DEFAULT"},{9,"SWEEP","RADAR",keep,"DEFAULT"},
            {10,"ALERT STYLE","WARD",keep,"DEFAULT"},{11,"LABELS","BRAND",keep,"DEFAULT"}};
        bool edOk=true;
        for(auto& e:eds){AspectScene x=sc;x.control.editor=e.ed;ControlText t;memset(&t,0x5a,sizeof t);controlText(x,t);
            const bool ok=!strcmp(t.edTitle,e.title)&&!strcmp(t.edValue,e.value)&&!strcmp(t.edNote,e.note)&&!strcmp(t.dflt,e.dflt)&&!t.error&&(e.ed==4)==(t.status[0]!=0);
            if(!ok){edOk=false;printf("  editor %d: '%s' '%s' '%s' '%s' '%s'\n",e.ed,t.edTitle,t.edValue,t.edNote,t.dflt,t.status);}}
        expect(edOk,"editors 0-11: title, value, note, DEFAULT/CLEAR");
        {AspectScene x=sc;x.control.editor=6;x.control.sensitivity=-1;ControlText t;controlText(x,t);expect(!strcmp(t.edValue,"FACTORY"),"sensitivity editor at FACTORY");}
        {AspectScene x=sc;x.control.editor=6;x.control.sensitivity=22;ControlText t;controlText(x,t);expect(!strcmp(t.edValue,"22"),"sensitivity editor at 22");}
        for(int ed:{0,6}){AspectScene x=sc;x.control.editor=ed;x.control.error=true;ControlText t;controlText(x,t);
            expect(t.error&&!strcmp(t.edNote,"WRITE FAILED - RETRY DONE"),ed?"error note, sensitivity":"error note, brightness");}
        for(int ed:{-1,12,-5}){AspectScene x=sc;x.control.editor=ed;ControlText t;memset(&t,0x5a,sizeof t);controlText(x,t);
            expect(!t.edTitle[0]&&!t.edValue[0]&&!t.edNote[0]&&!t.status[0]&&!t.dflt[0],"no editor text outside 0-11");}
        // The pad (editor 4): status per state.
        {AspectScene x=sc;x.control.editor=4;ControlText t;controlText(x,t);expect(!strcmp(t.status,"X -1  Y -1  RELEASED"),"pad empty status");
         x.control.down=true;x.control.x=120;x.control.y=97;controlText(x,t);expect(!strcmp(t.status,"X 120  Y 97  PRESSED"),"pad pressed status");
         x.control.count=32;controlText(x,t);expect(!strcmp(t.status,"X 120  Y 97  PRESSED"),"pad 32 dots status");
         x.control.down=false;controlText(x,t);expect(!strcmp(t.status,"X 120  Y 97  RELEASED"),"pad released status");
         x.control.error=true;controlText(x,t);expect(t.error&&!t.edNote[0],"pad: no note even on error (v1)");}
        static_assert(sizeof(ControlText::title[0])==16&&sizeof(ControlText::value[0])==32&&sizeof(ControlText::edTitle)==16&&sizeof(ControlText::edValue)==32,"Names sizes");
        static_assert(sizeof(ControlText::edNote)==48&&sizeof(ControlText::status)==48&&sizeof(ControlText::dflt)==8,"Names sizes");
    }
    { // drawPad at a moved rect paints the frame, four crosses and the dots in the given inks (sample pixels).
        const int W=480,H=320;std::vector<uint16_t> fb(W*H,0);displayctl::State v;v.count=2;v.trail[0]={300,200,true};v.trail[1]={20,20,false};
        const uieng::Rect r{100,120,200,100};
        for(int y=0;y<H;y+=16){scanr::S s{fb.data()+y*W,W,y,16};drawPad(s,r,v,0x1111,0x2222,0x3333);}
        auto at=[&](int x,int y){return fb[y*W+x];};
        expect(at(100,120)==0x1111&&at(299,219)==0x1111&&at(150,120)==0x1111&&at(100,170)==0x1111,"pad frame in edge ink");
        expect(at(114,134)==0x2222&&at(108,134)==0x2222&&at(114,128)==0x2222&&at(285,205)==0x2222&&at(285,134)==0x2222&&at(114,205)==0x2222,"pad crosses in cross ink");
        expect(at(300,200)==0x3333&&at(301,201)==0x3333&&at(20,20)==0x3333&&at(21,21)==0x3333,"dots in dot ink (v1 does not clip to the pad)");
        expect(at(150,170)==0&&at(99,120)==0,"inside and outside left alone");
    }
    printf("\n%s  %d/%d checks passed\n", fails?"FAILED":"PASSED", checks-fails, checks);
    return fails?1:0;
}
