// Host test for ui/detail_render.h: strip tiling + no OOB both profiles; the
// "GONE" invalid state tiles cleanly; a new sighting (rssi + history) repainted
// over the body matches a full repaint; GPS cell region==full.
// Build:
//   g++ -std=c++17 -I. -Isim sim/test_detail_render.cpp ui/palette.cpp \
//       ui/themepack.cpp ui/muffinseal.cpp ui/motif.cpp ui/canvas.cpp ui/font5x7.cpp -o /tmp/tdtr1 -lm
#include "../ui/detail_render.h"
#include "../ui/palette.h"
#include "detail_fixture.h"
#include <cstdio>
#include <vector>
using namespace detr;

struct FbSink : Sink {
    int W,H; std::vector<uint16_t> fb; std::vector<int> cnt; bool oob=false;
    FbSink(int w,int h):W(w),H(h),fb(w*h,0),cnt(w*h,0){}
    void strip(int x,int y,int w,int h,const uint16_t* px) override {
        for(int ry=0;ry<h;ry++) for(int rx=0;rx<w;rx++){ const int gx=x+rx,gy=y+ry;
            if(gx<0||gx>=W||gy<0||gy>=H){ oob=true; continue; } fb[gy*W+gx]=px[ry*w+rx]; ++cnt[gy*W+gx]; } }
};
static int fails=0, checks=0;
static void expect(bool c,const char* m){ ++checks; if(!c){++fails;printf("  FAIL %s\n",m);} else printf("  ok   %s\n",m); }


// ---- stage 6a Task 1: detailText is exactly what composeStrip paints ----
// Paint the expected strings (from detailText) over a full v1 frame, at v1's positions, scales and inks: if every string is
// what composeStrip drew, no pixel changes. This checks positions, scales and inks (detailText is also what composeStrip reads,
// so a wrong string is caught only by the literal spot-checks below); pixel identity with v1 rests on test_engine_pixels and regress.
static bool overlayKeeps(int W,int H,const DetailScene& sc,int page){
    FbSink fb(W,H); Compositor comp; comp.renderFull(W,H,sc,fb);
    const std::vector<uint16_t> before=fb.fb;
    DetailText t; detailText(sc,t);
    scanr::S s(fb.fb.data(),W,0,H);
    const uieng::DetailLayout L=uieng::detail(W,H); const uieng::Rect hd=L.header, st=L.stats;
    { scanr::RoleScope title(scanr::ROLE_TITLE); scanr::txt(s,hd.x+4,hd.y+2,t.name,scanr::fitScale(t.name,hd.w-8,2),pal::BRIGHT); }
    scanr::txt(s,hd.x+4,hd.y+20,t.addr,1,pal::TEXT);
    scanr::txt(s,hd.x+4,hd.y+33,t.band,1,domr::bandColor(sc.band));
    scanr::txt(s,hd.x+hd.w-4-scanr::textW(t.rssi,1),hd.y+33,t.rssi,1,pal::BRIGHT);
    scanr::centered(s,L.more.x+22,L.more.y+26,t.page,1,pal::TEXT);
    const int scale=W>=400?2:1, step=W>=400?18:10, x=st.x+4, y=st.y+3;
    auto fit=[&](int row,const char* str,uint16_t ink){ scanr::txt(s,x,y+row*step,str,scanr::fitScale(str,st.w-8,scale),ink); };
    if(page==0){
        fit(0,t.auth,sc.authOpen?pal::AMBER:pal::TEXT); fit(1,t.cipher,sc.authOpen?pal::AMBER:pal::TEXT);
        if(sc.located){ fit(2,t.where0,pal::DIM); fit(3,t.where1,pal::TEXT); } else { scanr::txt(s,x,y+2*step,t.where0,scale,pal::DIM); fit(3,t.where1,pal::DIM); }
        fit(4,t.seen,pal::TEXT);
        if(sc.threat&&sc.threat[0]){ fit(5,t.threat,confInk(sc.conf)); fit(6,t.why,pal::DIM); } else scanr::txt(s,x,y+5*step,t.threat,scale,pal::DIM);
    }else if(page==1){
        for(int r=0;r<7;r++) fit(r,t.fact[r],r==0?pal::BRIGHT:pal::TEXT);
    }else{
        const auto c=uieng::detailClients(W,H);
        scanr::txt(s,c.heading.x+3,c.heading.y+2,t.cHead,1,pal::DIM);
        for(int i=0;i<sc.clients.count&&i<c.nRows;i++) for(int j=0;j<3;j++){ const auto r=c.rows[i];
            scanr::txt(s,r.x+3,r.y+2+j*(W>=400?16:10),t.client[i][j],scanr::fitScale(t.client[i][j],r.w-6,W>=400?2:1),j==0?pal::BRIGHT:pal::TEXT); }
        scanr::centered(s,c.page.x+c.page.w/2,c.page.y+6,t.cRange,1,pal::TEXT);
        scanr::centered(s,c.page.x+c.page.w/2,c.page.y+20,t.cDrops,scanr::fitScale(t.cDrops,c.page.w,1),(sc.clients.drops||sc.clients.evictions)?pal::AMBER:pal::DIM);
    }
    return fb.fb==before;
}
static void detail_text_matches_draw(){
    pal::setTheme(pal::TH_UMBRAVOX);
    for(int P=0;P<2;++P){
        const int W=P?320:480,H=P?240:320; char m[96];
        DetailScene w=detfix::demo(pal::TH_UMBRAVOX);
        w.located=true; w.lat7=-337000000; w.lon7=1512000000; w.bestRssi=-61; w.coordinates="-33.7000000, 151.2000000"; w.cipher="CCMP";
        w.facts[0]="FACT ZERO"; w.facts[1]="fact one"; w.facts[2]="fact two"; w.facts[3]="three"; w.facts[4]="four"; w.facts[5]="five"; w.facts[6]="six";
        w.clients.available=true; w.clients.total=2; w.clients.count=2; w.clients.drops=3;
        w.clientLines[0][0]="AA:BB:CC:00:00:01"; w.clientLines[0][1]="OUI ONE"; w.clientLines[0][2]="-60 dBm";
        w.clientLines[1][0]="AA:BB:CC:00:00:02"; w.clientLines[1][1]="OUI TWO"; w.clientLines[1][2]="-70 dBm";
        for(int pg=0;pg<3;++pg){ DetailScene a=w; a.page=pg; snprintf(m,sizeof m,"%dx%d wifi page %d: detailText == drawn",W,H,pg); expect(overlayKeeps(W,H,a,pg),m); }
        DetailScene u=w; u.located=false; u.threat=""; u.name=""; u.authOpen=true; u.auth="OPEN"; u.cipher="";
        snprintf(m,sizeof m,"%dx%d wifi page 0 unlocated/no threat/hidden/open: detailText == drawn",W,H); expect(overlayKeeps(W,H,u,0),m);
        DetailScene b=w; b.band=ui::BAND_BLE; b.bandChan="BLE"; b.auth=""; b.cipher="";
        for(int pg=0;pg<2;++pg){ DetailScene a=b; a.page=pg; snprintf(m,sizeof m,"%dx%d ble page %d: detailText == drawn",W,H,pg); expect(overlayKeeps(W,H,a,pg),m); }
        // literal spot-checks of the strings and tones
        DetailText t; detailText(w,t); expect(!strcmp(t.rssi,"-58 dBm") && !strcmp(t.page,"1/3") && !strcmp(t.addr,"BSSID AA:BB:CC:DD:EE:FF") && !strcmp(t.where0,"HEARD HERE / BEST -61 dBm") && !strcmp(t.threat,"FLOCK / HIGH") && t.threatTone==5 && t.authTone==0 && !strcmp(t.cipher,"CIPHER CCMP") && !strcmp(t.auth,"AUTH WPA2") && !strcmp(t.seen,"FIRST 3H AGO / LAST 2S AGO"),"detailText: spot values and tones");
        DetailScene g=detfix::demo(pal::TH_UMBRAVOX,false); detailText(g,t);
        FbSink gf(W,H); Compositor c; c.renderFull(W,H,g,gf); const auto before=gf.fb; scanr::S s(gf.fb.data(),W,0,H); const auto L=uieng::detail(W,H);
        scanr::centered(s,L.body.x+L.body.w/2,L.body.y+L.body.h/2-3,"GONE",1,pal::DIM);
        snprintf(m,sizeof m,"%dx%d GONE: composes GONE, detailText of an invalid scene is empty",W,H); expect(gf.fb==before && !t.name[0] && !t.auth[0] && !t.fact[0][0],m);
    }
}

int main(){
    pal::setTheme(pal::TH_UMBRAVOX);
    Compositor comp;
    for (int P=0;P<2;++P){
        const int W=P?320:480, H=P?240:320; char m[96];
        const DetailScene sc = detfix::demo(pal::TH_UMBRAVOX);
        FbSink fb(W,H); comp.renderFull(W,H,sc,fb);
        snprintf(m,sizeof m,"%dx%d no OOB",W,H); expect(!fb.oob,m);
        bool once=true; for(int i=0;i<W*H;i++) if(fb.cnt[i]!=1){ once=false; break; }
        snprintf(m,sizeof m,"%dx%d strips tile exactly once",W,H); expect(once,m);

        DetailScene gone = detfix::demo(pal::TH_UMBRAVOX, false);
        FbSink gf(W,H); comp.renderFull(W,H,gone,gf);
        bool gonce=true; for(int i=0;i<W*H;i++) if(gf.cnt[i]!=1){ gonce=false; break; }
        snprintf(m,sizeof m,"%dx%d GONE (invalid) tiles cleanly",W,H); expect(gonce && !gf.oob,m);

        const uieng::DetailLayout L = uieng::detail(W,H);
        // a new sighting: rssi + extended history -> body region == full
        static int8_t H2[13]; for(int i=0;i<12;i++) H2[i]=detfix::HIST[i]; H2[12]=-55;
        DetailScene nw = sc; nw.rssi=-55; nw.hist=H2; nw.histN=13; nw.lastSeen="1S";
        FbSink full(W,H); comp.renderFull(W,H,nw,full);
        FbSink reg(W,H);  comp.renderFull(W,H,sc,reg);
        uieng::Rect bodyRect{L.body.x,L.body.y,L.body.w,L.body.h};
        comp.renderRegion(W,H,nw,bodyRect,reg);
        bool match=true; for(int i=0;i<W*H;i++) if(reg.fb[i]!=full.fb[i]){ match=false; break; }
        snprintf(m,sizeof m,"%dx%d new sighting: body region == full",W,H); expect(match,m);

        const uieng::Rect gcell = L.statusCells[0];
        DetailScene stl = sc; stl.gps = {true,3,12,30000};
        FbSink sf(W,H); comp.renderFull(W,H,stl,sf);
        FbSink sr(W,H); comp.renderFull(W,H,sc,sr);
        comp.renderRegion(W,H,stl,gcell,sr);
        bool gmatch=true; for(int i=0;i<W*H;i++) if(sr.fb[i]!=sf.fb[i]){ gmatch=false; break; }
        snprintf(m,sizeof m,"%dx%d GPS fresh->stale: GPS cell region == full",W,H); expect(gmatch,m);
    }
    detail_text_matches_draw();
    printf("\n%s  %d/%d checks passed\n", fails?"FAILED":"PASSED", checks-fails, checks);
    return fails?1:0;
}
