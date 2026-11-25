// aspect_render.h -- static ASPECT (display) compositor + scene.
//
// The shared chrome plus the display tabs and cards, or the open editor
// (drawControls, the live view the device draws). The caller supplies the
// appearance names (theme, sweep, alert) pre-formatted and whether ALERT is
// actionable. Host + device compilable (no Arduino deps).
#pragma once
#include "scan_render.h"
#include "display_controls.h"
#include "sub_render.h"
#include "layout_engine.h"
#include "palette.h"
#include "font5x7.h"
#include "canvas.h"
#include <cstdint>
#include <cstdio>

namespace aspr {

using scanr::Sink;
using scanr::GnssFix;
using scanr::Rec;

struct AspectScene {
    displayctl::State control;
    uint8_t brightness=80,idleIdx=2,idleMode=0;
    GnssFix  gps;
    int      nodes = 0;
    bool     hasCell = false; int battPct = 0;
    ui::PoiStatus poi = ui::PoiStatus::Ready;
    bool pmuOk = false, charging = false;
    ui::StorageState sd=ui::StorageState::Missing;
    bool bridgeOn = false;
    Rec      rec = Rec::Off;
    const char* themeName = "";
    const char* sweepName = "";
    const char* alertName = "";
    bool plain = false;
    bool     alertLive = false;     // ALERT row actionable (a theme with a choice)
    uint8_t  theme = 0;
    uint32_t now = 0;
};

// A card's value (v1 wording): id 0..11 = tab*4+slot.
inline void controlValue(const AspectScene& sc,int id,char* b,int n){
 const char* name=nullptr;const int sens=sc.control.sensitivity;
 switch(id){
  case 0:snprintf(b,n,"%u%%",sc.brightness);return;
  case 1:if(sc.idleIdx==0)snprintf(b,n,"NEVER");else snprintf(b,n,"%u SEC",ui::IDLE_S[sc.idleIdx%ui::IDLE_N]);return;
  case 2:name=sc.idleMode==ui::IDLE_OFF?"OFF":sc.idleMode==ui::IDLE_ANIM?"ANIMATION":"DIM";break;
  case 3:name="LANDSCAPE";break;case 4:name="OPEN PAD";break;case 5:name="FACTORY MAP";break;
  case 6:if(sens<0)snprintf(b,n,"FACTORY");else snprintf(b,n,"%d",sens);return;
  case 7:name="WAKE ONLY";break;case 8:name=sc.themeName;break;case 9:name=sc.sweepName;break;case 10:name=sc.alertName;break;
  case 11:name=sc.plain?"PLAIN":"BRAND";break;
 }
 snprintf(b,n,"%s",name?name:"");
}
// Everything Aspect writes: the (clamped) tab's four cards, and the open editor's title, value, note, pad status and
// DEFAULT/CLEAR label (each empty where v1 paints nothing: editor fields outside 0-11, value and note on the pad (4),
// status off the pad). Names longer than 31 cannot occur (asppres::AspectStore::STRMAX is 20).
struct ControlText { char title[4][16], value[4][32]; bool enabled[4];
 char edTitle[16], edValue[32], edNote[48], status[48], dflt[8]; bool error; };
inline void controlText(const AspectScene& sc,ControlText& t){
 static constexpr const char* titles[12]={"BRIGHTNESS","IDLE AFTER","WHEN IDLE","ORIENTATION","TOUCH TEST","CALIBRATION","SENSITIVITY","WAKE TOUCH","THEME","SWEEP","ALERT STYLE","LABELS"};
 const auto& v=sc.control;const int tab=v.tab<0?0:v.tab>2?2:v.tab;
 for(int i=0;i<4;i++){const int id=tab*4+i;snprintf(t.title[i],sizeof t.title[i],"%s",titles[id]);
  controlValue(sc,id,t.value[i],sizeof t.value[i]);t.enabled[i]=displayctl::cardEnabled(id,v.sensitivity,sc.alertLive);}
 t.edTitle[0]=t.edValue[0]=t.edNote[0]=t.status[0]=t.dflt[0]=0;t.error=v.error;
 const int ed=v.editor;if(ed<0||ed>11)return;
 snprintf(t.edTitle,sizeof t.edTitle,"%s",titles[ed]);snprintf(t.dflt,sizeof t.dflt,"%s",ed==4?"CLEAR":"DEFAULT");
 if(ed==4){snprintf(t.status,sizeof t.status,"X %d  Y %d  %s",v.x,v.y,v.down?"PRESSED":"RELEASED");return;}
 controlValue(sc,ed,t.edValue,sizeof t.edValue);
 snprintf(t.edNote,sizeof t.edNote,"%s",v.error?"WRITE FAILED - RETRY DONE":ed==6?"Lower = more sensitive. DONE applies.":"Changes preview live and save automatically");
}
// The touch-test pad at r: its frame, a cross near each corner and the trail's dots (not clipped to r, as v1).
inline void drawPad(scanr::S& s,uieng::Rect r,const displayctl::State& v,uint16_t edge,uint16_t cross,uint16_t dot){
 using namespace scanr;frame(s,r.x,r.y,r.w,r.h,edge);
 for(int x:{r.x+14,r.x+r.w-15})for(int y:{r.y+14,r.y+r.h-15}){box(s,x-6,y,13,1,cross);box(s,x,y-6,1,13,cross);}
 for(int i=0;i<v.count;i++){const auto d=v.trail[i];box(s,d.x,d.y,2,2,dot);}
}

inline void drawControls(scanr::S& s,int W,int H,const AspectScene& sc){
 using namespace scanr;const auto l=displayctl::layout(W,H);const auto& v=sc.control;ControlText t;controlText(sc,t);
 if(v.editor>=0){
  centered(s,W/2,53,t.edTitle,1,pal::BRIGHT);
  if(v.editor==4){
   drawPad(s,l.pad,v,pal::EDGE,pal::WITCH_HI,pal::GREEN);
   centered(s,W/2,67,t.status,1,pal::TEXT);
  }else{
   centered(s,W/2,86,t.edValue,fitScale(t.edValue,W-24,3),pal::BRIGHT);
   centered(s,W/2,118,t.edNote,1,t.error?pal::AMBER:pal::DIM);
   subr::stepBtn(s,l.minus,"-",true);subr::stepBtn(s,l.plus,"+",true);
  }
  frame(s,l.reset.x,l.reset.y,l.reset.w,l.reset.h,pal::EDGE_LIT);centered(s,l.reset.x+l.reset.w/2,l.reset.y+17,t.dflt,1,pal::TEXT);
  frame(s,l.done.x,l.done.y,l.done.w,l.done.h,pal::EDGE_LIT);centered(s,l.done.x+l.done.w/2,l.done.y+17,"DONE",1,pal::BRIGHT);return;
 }
 const char* tabs[]={"DISPLAY","TOUCH","APPEARANCE"};
 for(int i=0;i<3;i++){auto r=l.tabs[i];box(s,r.x,r.y,r.w,r.h,pal::PANEL);centered(s,r.x+r.w/2,61,tabs[i],1,i==v.tab?pal::BRIGHT:pal::DIM);if(i==v.tab)box(s,r.x+10,84,r.w-20,2,scanr::highlightEdge(s.W,pal::WITCH_HI));}
 for(int i=0;i<4;i++){auto r=l.cards[i];const bool enabled=t.enabled[i];
  scanr::panelFill(s,r,pal::PANEL);frame(s,r.x,r.y,r.w,r.h,pal::EDGE);txt(s,r.x+8,r.y+7,t.title[i],1,pal::DIM);
  { scanr::RoleScope numbers(scanr::ROLE_NUMBERS); txt(s,r.x+8,r.y+(r.h>=70?30:24),t.value[i],fitScale(t.value[i],r.w-16,2),enabled?pal::BRIGHT:pal::DIM); }
  if(enabled)box(s,r.x+8,r.y+r.h-3,r.w-16,1,pal::WITCH_HI);
 }
}

inline void composeStrip(scanr::S& s, int W, int H, const AspectScene& sc) {
    const uieng::AspectLayout L = uieng::aspect(W, H);
    // shared design-1 chrome (header + nav, no tab lit) + STOP/REC record control
    scanr::drawChrome(s, W, H, L.body, {sc.gps, sc.nodes, sc.hasCell, sc.battPct, sc.rec, sc.theme, sc.bridgeOn, sc.pmuOk, sc.charging, sc.poi, sc.sd}, -1);

    drawControls(s, W, H, sc);
}

class Compositor {
public:
    static constexpr int MAXW = 480, STRIP_H = 16, BUF_BYTES = MAXW * STRIP_H * 2;
    void renderRows(int W, int H, const AspectScene& sc, int y0, int y1, Sink& sink) {
        if (y0 < 0) y0 = 0; if (y1 > H) y1 = H;
        for (int sy = y0; sy < y1; sy += STRIP_H) {
            const int sh = (sy + STRIP_H > y1) ? (y1 - sy) : STRIP_H;
            scanr::S s{ buf_, W, sy, sh }; composeStrip(s, W, H, sc); sink.strip(0, sy, W, sh, buf_);
        }
    }
    void renderFull(int W, int H, const AspectScene& sc, Sink& sink) { renderRows(W, H, sc, 0, H, sink); }
    void renderRegion(int W, int H, const AspectScene& sc, uieng::Rect r, Sink& sink) {
        renderRows(W, H, sc, (r.y / STRIP_H) * STRIP_H, r.y + r.h, sink);
    }
private:
    uint16_t buf_[MAXW * STRIP_H];
};

}  // namespace aspr
