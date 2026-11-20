// Host test for ui/mesh_render.h (static MESH compositor): strip tiling + no
// OOB both profiles; empty node list tiles cleanly; a pairing-window change
// repainted over the control row matches a full repaint; GPS cell region==full.
// Build:
//   g++ -std=c++17 -I. -Isim sim/test_mesh_render.cpp ui/palette.cpp \
//       ui/themepack.cpp ui/muffinseal.cpp ui/motif.cpp ui/canvas.cpp ui/font5x7.cpp -o /tmp/tmr1 -lm
#include "../ui/mesh_render.h"
#include "../ui/palette.h"
#include "mesh_fixture.h"
#include <cstdio>
#include <cstring>
#include <vector>
using namespace mshr;

struct FbSink : Sink {
    int W,H; std::vector<uint16_t> fb; std::vector<int> cnt; bool oob=false;
    FbSink(int w,int h):W(w),H(h),fb(w*h,0),cnt(w*h,0){}
    void strip(int x,int y,int w,int h,const uint16_t* px) override {
        for(int ry=0;ry<h;ry++) for(int rx=0;rx<w;rx++){ const int gx=x+rx,gy=y+ry;
            if(gx<0||gx>=W||gy<0||gy>=H){ oob=true; continue; } fb[gy*W+gx]=px[ry*w+rx]; ++cnt[gy*W+gx]; } }
};
static int fails=0, checks=0;
static void expect(bool c,const char* m){ ++checks; if(!c){++fails;printf("  FAIL %s\n",m);} else printf("  ok   %s\n",m); }

int main(){
    pal::setTheme(pal::TH_UMBRAVOX);
    Compositor comp;
    for (int P=0;P<2;++P){
        const int W=P?320:480, H=P?240:320; char m[96];
        const MeshScene sc = mshfix::demo(pal::TH_UMBRAVOX);
        FbSink fb(W,H); comp.renderFull(W,H,sc,fb);
        snprintf(m,sizeof m,"%dx%d no OOB",W,H); expect(!fb.oob,m);
        bool once=true; for(int i=0;i<W*H;i++) if(fb.cnt[i]!=1){ once=false; break; }
        snprintf(m,sizeof m,"%dx%d strips tile exactly once",W,H); expect(once,m);

        MeshScene empty = mshfix::demo(pal::TH_UMBRAVOX, true);
        FbSink ef(W,H); comp.renderFull(W,H,empty,ef);
        bool eonce=true; for(int i=0;i<W*H;i++) if(ef.cnt[i]!=1){ eonce=false; break; }
        snprintf(m,sizeof m,"%dx%d empty node list tiles cleanly",W,H); expect(eonce && !ef.oob,m);

        const uieng::MeshLayout L = uieng::mesh(W,H);
        MeshScene beforePair=sc;beforePair.page=uieng::MESH_NETWORK_PAGE;
        MeshScene pair = beforePair; pair.enrollSecs = 30;             // ENROLL -> PAIR 30S
        FbSink full(W,H); comp.renderFull(W,H,pair,full);
        FbSink reg(W,H);  comp.renderFull(W,H,beforePair,reg);
        comp.renderRegion(W,H,pair,L.enroll,reg);
        bool match=true; for(int i=0;i<W*H;i++) if(reg.fb[i]!=full.fb[i]){ match=false; break; }
        snprintf(m,sizeof m,"%dx%d pairing window: ENROLL region == full (old label erased)",W,H);
        expect(match,m);

        // Radio/Link page transitions and stale/unknown values erase old text.
        MeshNode node{{0,0,1},2,3,true};MeshScene radio=sc;radio.rows=&node;radio.nRows=1;radio.page=1;
        node.diag.known=true;node.diag.dwellMs=220;node.diag.assignedCount=1;node.diag.assignedChannels[0]=149;
        FbSink previous(W,H);comp.renderFull(W,H,radio,previous);
        for(int state=0;state<6;state++){
            if(state==0)radio.page=2;
            if(state==1){node.diag.ageS=11;node.diag.hasReport=true;node.diag.reportAgeS=12;}
            if(state==2)node.diag.known=false;
            if(state==3)radio.page=1;
            if(state==4)radio.page=uieng::MESH_NETWORK_PAGE;
            if(state==5)radio.page=0;
            FbSink expected(W,H);comp.renderFull(W,H,radio,expected);comp.renderRegion(W,H,radio,L.body,previous);
            expect(previous.fb==expected.fb && !previous.oob,"node page/state body repaint matches full frame");
        }
        const uieng::Rect gcell = L.statusCells[0];
        MeshScene stl = sc; stl.gps = {true,3,12,30000};
        FbSink gf(W,H); comp.renderFull(W,H,stl,gf);
        FbSink gr(W,H); comp.renderFull(W,H,sc,gr);
        comp.renderRegion(W,H,stl,gcell,gr);
        bool gmatch=true; for(int i=0;i<W*H;i++) if(gr.fb[i]!=gf.fb[i]){ gmatch=false; break; }
        snprintf(m,sizeof m,"%dx%d GPS fresh->stale: GPS cell region == full",W,H); expect(gmatch,m);
    }
    {   // the THIS HANDHELD subtitle: with a coordinator live the handheld lists no nodes of its own, so it says what it knows
        MeshScene h; char b[64];
        handheldHint(h,b,sizeof b);                        expect(!strcmp(b,"DEVICE 1/1 - LOCAL STATUS"), "no coordinator: the device pager text, as before");
        h.meshCoords=1; h.coordNodes=1; handheldHint(h,b,sizeof b);  expect(!strcmp(b,"1 COORD - 1 NODE VIA COORD"), "one coordinator, one node (singular)");
        h.meshCoords=2; h.coordNodes=5; handheldHint(h,b,sizeof b);  expect(!strcmp(b,"2 COORD - 5 NODES VIA COORD"), "two coordinators, five nodes");
        h.meshCoords=1; h.coordNodes=0; handheldHint(h,b,sizeof b);  expect(!strcmp(b,"1 COORD - NO NODES COUNTED"), "a coordinator with no node counted yet");
        h.meshCoords=1; h.coordNodes=2; h.nRows=2; handheldHint(h,b,sizeof b); expect(!strcmp(b,"DEVICE 1/3 - LOCAL STATUS"), "direct nodes listed: the pager text wins");
    }
    {   // page_text_matches_draw: pageText gives the strings composeStrip paints, for each page kind
        MeshScene sc = mshfix::demo(pal::TH_UMBRAVOX);
        PageText t;
        sc.page = 0; sc.local.valid = true; sc.local.active = false; sc.local.dwellMs = 220; sc.local.started = 5; sc.local.completed = 4;
        sc.local.failed = 1; sc.local.omitted = 2; sc.local.bridgeMode = 1; sc.local.streaming = true; sc.local.bridgeQueued = 3;
        sc.local.rxDrops = 6; sc.local.txRetries = 7;
        pageText(sc, t);
        expect(t.kind == 0 && !strcmp(t.title, "THIS HANDHELD") && !strcmp(t.hint, "DEVICE 1/5 - LOCAL STATUS"), "handheld: kind, title, hint");
        expect(t.nLines == 5 && !strcmp(t.line[0], "LOCAL PASSIVE 220MS") && !strcmp(t.line[1], "SCANS 5 DONE 4") && !strcmp(t.line[2], "SCANFAIL 1 OMIT 2")
               && !strcmp(t.line[3], "BRIDGE WDGO STREAM Q3") && !strcmp(t.line[4], "RXDROP 6 TXRETRY 7"), "handheld: five lines");
        sc.local.valid = false; pageText(sc, t);
        expect(!strcmp(t.line[0], "LOCAL DIAGNOSTICS UNAVAILABLE") && !t.line[1][0], "handheld: diagnostics unavailable");

        sc.page = 1; pageText(sc, t);   // node 0 scanning; known=false in the fixture
        expect(t.kind == 1 && !strcmp(t.title, "NODE 10:AA:01") && !strcmp(t.hint, "DEVICE 2/5 - SCANNING") && t.stale, "node scanning: kind, title, hint, stale (unknown)");
        expect(!strcmp(t.line[1], "ASSIGNED UNKNOWN") && !strcmp(t.line[2], "APPLIED UNKNOWN / NO TELEMETRY") && !strcmp(t.line[3], "TARGET PASSIVE 220MS TRACK")
               && !strcmp(t.line[4], "UNKNOWN / UPDATE NODE FIRMWARE"), "node scanning: unknown telemetry lines");
        MeshNode nd{{0x10,0xAA,0x01},3,4,true}; nd.diag.known = true; nd.diag.dwellMs = 220; nd.diag.active = false; nd.diag.camp = true;
        nd.diag.assignedCount = 2; nd.diag.assignedChannels[0] = 36; nd.diag.assignedChannels[1] = 149; nd.diag.ageS = 2;
        sc.rows = &nd; sc.nRows = 1; sc.page = 1; pageText(sc, t);
        expect(!t.stale && !strcmp(t.line[1], "ASSIGNED 36 149") && !strcmp(t.line[2], "APPLIED PASSIVE 220MS CAMP") && !strcmp(t.line[4], "MATCH / TRACK / STATUS 2S"), "node scanning: known, fresh");
        nd.diag.ageS = 10; pageText(sc, t); expect(t.stale, "node scanning: age 10 is stale");
        nd.diag.ageS = 2;
        sc.page = 2; nd.diag.hasReport = true; nd.diag.reportAgeS = 5; nd.diag.depth = 1; nd.diag.capacity = 8; nd.diag.peak = 3; nd.diag.drops = 9;
        nd.diag.sendFailed = 2; nd.diag.reportRejected = 1; nd.diag.scanFailed = 4; pageText(sc, t);
        expect(t.kind == 2 && !strcmp(t.hint, "DEVICE 2/2 - CONNECTION") && !strcmp(t.line[1], "REPORT 5S / HEARD 3S") && !strcmp(t.line[2], "Q 1/8 PEAK 3 DROP 9")
               && !strcmp(t.line[3], "DELIVERY FAIL 2 API REJECT 1") && !strcmp(t.line[4], "SCANFAIL 4 LOSS 4% "), "node connection: known lines");
        nd.diag.known = false; pageText(sc, t);
        expect(t.stale && !strcmp(t.line[2], "QUEUE / DELIVERY UNKNOWN") && !strcmp(t.line[3], "UPDATE NODE FIRMWARE") && !strcmp(t.line[4], "OBSERVED REPORT LOSS 4%"), "node connection: unknown lines");

        sc.page = uieng::MESH_NETWORK_PAGE; sc.netId = 7; sc.enrollSecs = 0; pageText(sc, t);
        expect(t.kind == 3 && !strcmp(t.title, "NETWORK") && !strcmp(t.hint, "NET 7") && !strcmp(t.enroll, "ENROLL NODES") && !t.pairing
               && !strcmp(t.help, "ENROLL ADOPTS NODES / RESET OPENS THE NETWORK"), "network: closed");
        sc.netId = 0; sc.enrollSecs = 120; pageText(sc, t);
        expect(!strcmp(t.hint, "NET OPEN") && !strcmp(t.enroll, "PAIR 120S") && t.pairing, "network: open net, pairing window");
    }
    printf("\n%s  %d/%d checks passed\n", fails?"FAILED":"PASSED", checks-fails, checks);
    return fails?1:0;
}
