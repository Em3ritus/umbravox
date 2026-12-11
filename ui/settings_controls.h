#pragma once
#include "display_controls.h"
#include "nav.h"
#include "scan_render.h"
#include "sub_render.h"
namespace settingsctl {
struct State { int tab=0, editor=-1; };
struct Data {
 State view; ui::Settings settings; bool connected=false,streaming=false;
 int32_t pin=-1; // pairing code to show (0..999999) while a phone is pairing; -1 = none
 int phones=-1;   // bonded phones, -1 = not known yet
 bool paused=false;        // active discovery is saved ON but held off while recording
 bool forgetArmed=false;   // first tap of the two-tap "forget phones" confirm is waiting
 uint8_t netId=0; char name[24]="NOT STARTED", pcap[24]="OFF";
};
constexpr int FORGET_PHONES=40;          // SettingsControl payload of the PAIRED PHONES card
constexpr uint32_t ARM_MS=5000;          // second tap must land within this
// Two-tap confirm for a destructive action. tap() returns true when this tap confirms it.
struct ForgetArm {
 bool on=false;uint32_t at=0;
 bool armed(uint32_t now)const{return on&&(int32_t)(now-at)<(int32_t)ARM_MS;}
 bool tap(uint32_t now){if(armed(now)){on=false;return true;}on=true;at=now;return false;}
};
inline bool validEditor(int id){return id>=0&&id<17&&id!=10&&id!=11&&id!=14&&id!=15;}
inline int knob(int id){static constexpr int map[]={12,1,2,3,6,13,0,14,8,9,-1,-1,10,11,-1,-1,15};return id>=0&&id<17?map[id]:-1;}
// Five tabs of up to four cards: SCANNING, RECORDING, ALERTS, BRIDGE, NODES. Card ids keep their old numbers (the
// editors, knobs and saved settings key on them); ALERT REPEAT is 16. -1 is an empty slot (no hit, a plain panel).
constexpr int TABS=5;
inline int cardId(int tab,int i){static constexpr int ids[TABS][4]={{0,1,2,3},{4,5,-1,-1},{6,7,16,-1},{8,9,10,11},{12,13,14,15}};return tab>=0&&tab<TABS&&i>=0&&i<4?ids[tab][i]:-1;}
inline displayctl::Layout layout(int w,int h){return displayctl::layout(w,h);}
inline uieng::Rect tabRect(int w,int i){return {i*w/TABS,44,(i+1)*w/TABS-i*w/TABS,44};}
// A card with a tap (and v1's live underline): every valid editor, PAIRED PHONES (11) and NODES (14).
inline bool live(int id){return validEditor(id)||id==11||id==14;}
static constexpr const char* kTabSlot[TABS]={"settings-scanning","settings-recording","settings-alerts","settings-bridge","settings-nodes"};
static constexpr const char* kCardSlot[4]={"setting-card0","setting-card1","setting-card2","setting-card3"};
// The hit slot i of tab emits at rect r: false for an empty slot and the cards without a tap (10, 15).
inline bool cardHit(int tab,int i,uieng::Rect r,uieng::Hit& out){
 using namespace uieng;const int id=cardId(tab,i);
 if(id==14){out={kCardSlot[i],r,Action::Nav,int(ScreenId::Mesh),nullptr,"Open nodes"};return true;}
 if(id==11){out={kCardSlot[i],r,Action::SettingsControl,FORGET_PHONES,nullptr,"Forget paired phones"};return true;}
 if(validEditor(id)){out={kCardSlot[i],r,Action::SettingsControl,10+id,nullptr,"Open setting editor"};return true;}
 return false;
}
inline uieng::HitList hits(int w,int h,const State& v){
 using namespace uieng;HitList out;addChromeHits(out,w,h);auto l=layout(w,h);
 if(validEditor(v.editor)){
  out.add("setting-minus",l.minus,Action::SettingsControl,30,nullptr,"Decrease");
  out.add("setting-plus",l.plus,Action::SettingsControl,31,nullptr,"Increase");
  out.add("setting-default",l.reset,Action::SettingsControl,32,nullptr,"Default for this setting");
  out.add("setting-done",l.done,Action::SettingsControl,33,nullptr,"Return to category");return out;
 }
 for(int i=0;i<TABS;i++)out.add(kTabSlot[i],tabRect(w,i),Action::SettingsControl,i,nullptr,"Settings category");
 const int tab=std::max(0,std::min(TABS-1,v.tab));
 for(int i=0;i<4;i++){Hit c;if(cardHit(tab,i,l.cards[i],c))out.add(c.slot,c.rect,c.action,c.payload,c.key,c.desc);}
 return out;
}
// Opening a card is navigation only. Changes reuse the production setting path.
inline void apply(State& v,ui::Settings& s,int p){
 if(p>=0&&p<TABS){v.tab=p;v.editor=-1;return;}
 if(p>=10&&p<=26&&validEditor(p-10)){v.editor=p-10;return;}
 if(p==33){v.editor=-1;return;}
 if(!validEditor(v.editor))return;
 if(p==30||p==31){ui::applyKnobStep(s,knob(v.editor),p==30?-1:1);return;}
 if(p!=32)return;
 const ui::Settings d;
 switch(v.editor){
 case 0:s.activeDiscovery=d.activeDiscovery;break;case 1:s.dwellMs=d.dwellMs;break;
 case 2:s.bleDuty=d.bleDuty;break;case 3:s.bands=d.bands;break;
 case 4:s.autoLog=d.autoLog;break;case 5:s.pcapEnabled=d.pcapEnabled;break;
 case 6:s.alertMin=d.alertMin;break;case 7:s.sound=d.sound;break;case 8:s.bleBridge=d.bleBridge;break;
 case 9:s.bridgeApp=d.bridgeApp;if(s.bleBridge)s.bleBridge=s.bridgeApp;break;
 case 12:s.meshProfile=d.meshProfile;break;case 13:s.nodeDwellMs=d.nodeDwellMs;break;
 case 16:s.alertRepeat=d.alertRepeat;break;
 }
}
inline const char* title(int id){static const char* t[]={"DISCOVERY","CHANNEL DWELL","BLE SCAN DUTY","WIFI BANDS","AUTO RECORD","RAW PCAP","ALERT LEVEL","ALERT SOUND","BLE BRIDGE","PHONE APP","LINK STATUS","PAIRED PHONES","SCAN PROFILE","NODE DWELL","NODES","NETWORK","ALERT REPEAT"};return id>=0&&id<17?t[id]:"";}
inline const char* hint(int id){static const char* t[]={"Active sends discovery probes","Time on each WiFi channel","Requested BLE scan window","Coordinator radio bands","Record after a stable GPS fix","Raw WiFi frames to SD","On-screen warning threshold","Beep volume (0 is silent)","Advertise to your phone","Changing app disconnects phone","Current phone connection","Tap twice to forget them","Coordinator node policy","Requested remote-node dwell","Status, enrollment, controls","Current node network ID","Quiet time before the same device alerts again"};return id>=0&&id<17?t[id]:"";}
inline void value(const Data& d,int id,char* b,int n){const auto& s=d.settings;
 switch(id){
 case 0:snprintf(b,n,"%s",s.activeDiscovery?(d.paused?"PAUSED REC":"ACTIVE"):"PASSIVE");break;
 case 1:snprintf(b,n,"%u MS",s.dwellMs);break;case 2:snprintf(b,n,"%u%%",s.bleDuty);break;
 case 3:snprintf(b,n,"%s",s.bands==1?"2.4 GHZ":s.bands==2?"5 GHZ":"2.4 + 5 GHZ");break;
 case 4:snprintf(b,n,"%s",s.autoLog?"ON":"OFF");break;case 5:snprintf(b,n,"%s",d.pcap);break;
 case 6:snprintf(b,n,"%s",(s.alertMin==0?"LOW":s.alertMin==1?"MEDIUM":s.alertMin==2?"HIGH":"OFF"));break;case 7:snprintf(b,n,"%s",s.sound==0?"OFF":s.sound==1?"QUIET":s.sound==2?"NORMAL":"LOUD");break;
 case 8:snprintf(b,n,"%s",s.bleBridge?"ON":"OFF");break;
 case 9:snprintf(b,n,"%s",s.bridgeApp==3?"RUNE":s.bridgeApp==2?"BISCUIT":"WARDRIVEGO");break;
 case 10:if(s.bleBridge&&d.pin>=0)snprintf(b,n,"PIN %06ld",(long)(d.pin>999999?999999:d.pin));else snprintf(b,n,"%s",!s.bleBridge?"OFF":d.streaming?"STREAMING":d.connected?"CONNECTED":"NO PHONE");break;
 case 11:if(d.forgetArmed)snprintf(b,n,"TAP AGAIN");else if(d.phones<0)snprintf(b,n,"UNKNOWN");else if(d.phones==0)snprintf(b,n,"NONE");else if(d.phones==1)snprintf(b,n,"1 PHONE");else snprintf(b,n,"%d PHONES",d.phones>99?99:d.phones);break;
 case 12:snprintf(b,n,"%s",s.meshProfile?"DISCOVERY":"TRACKING");break;
 case 13:snprintf(b,n,"%u MS",s.nodeDwellMs);break;case 14:snprintf(b,n,"OPEN NODES");break;
 case 15:if(d.netId)snprintf(b,n,"%u / PRIVATE",d.netId);else snprintf(b,n,"0 / OPEN");break;
 case 16:snprintf(b,n,"%s",s.alertRepeat==0?"1 MIN":s.alertRepeat==2?"1 HOUR":s.alertRepeat==3?"UNTIL REBOOT":"10 MIN");break;
 }
}
inline bool sameSettings(const ui::Settings& a,const ui::Settings& b){return a.activeDiscovery==b.activeDiscovery&&a.dwellMs==b.dwellMs&&a.bleDuty==b.bleDuty&&a.bands==b.bands&&a.autoLog==b.autoLog&&a.pcapEnabled==b.pcapEnabled&&a.alertMin==b.alertMin&&a.sound==b.sound&&a.alertRepeat==b.alertRepeat&&a.bleBridge==b.bleBridge&&a.bridgeApp==b.bridgeApp&&a.meshProfile==b.meshProfile&&a.nodeDwellMs==b.nodeDwellMs;}
inline bool same(const Data& a,const Data& b){return a.view.tab==b.view.tab&&a.view.editor==b.view.editor&&sameSettings(a.settings,b.settings)&&a.connected==b.connected&&a.paused==b.paused&&a.streaming==b.streaming&&a.pin==b.pin&&a.phones==b.phones&&a.forgetArmed==b.forgetArmed&&a.netId==b.netId&&!strcmp(a.name,b.name)&&!strcmp(a.pcap,b.pcap);}
// A card value's ink, v1's rule in v1's order: the PIN and the armed forget are amber, a card without a tap dim,
// ACTIVE discovery amber, the bridge on green.
enum Ink : uint8_t { INK_BRIGHT, INK_AMBER, INK_GREEN, INK_DIM };
inline Ink valueInk(const Data& d,int id){
 if((id==10&&d.settings.bleBridge&&d.pin>=0)||(id==11&&d.forgetArmed))return INK_AMBER;
 if(!live(id))return INK_DIM;
 if(id==0&&d.settings.activeDiscovery&&!d.paused)return INK_AMBER;
 if(id==8&&d.settings.bleBridge)return INK_GREEN;
 return INK_BRIGHT;
}
inline uint16_t inkColor(Ink k){return k==INK_AMBER?pal::AMBER:k==INK_GREEN?pal::GREEN:k==INK_DIM?pal::DIM:pal::BRIGHT;}
// A card's hint: the advertised BLE name on BLE BRIDGE while the bridge is on, else the fixed hint.
inline const char* hintFor(const Data& d,int id){return (id==8&&d.settings.bleBridge&&d.name[0])?d.name:hint(id);}
// Everything Attune writes, for the clamped tab's four slots (id -1: empty, all strings empty) and the open editor
// (strings empty when no valid editor is open).
struct Text { int8_t id[4]; char title[4][16], value[4][32], hint[4][48]; Ink ink[4]; char edTitle[16], edValue[32], edHint[48]; };
inline void text(const Data& d,Text& t){
 const int tab=std::max(0,std::min(TABS-1,d.view.tab));
 for(int i=0;i<4;i++){const int id=cardId(tab,i);t.id[i]=(int8_t)id;t.ink[i]=INK_BRIGHT;
  if(id<0){t.title[i][0]=t.value[i][0]=t.hint[i][0]=0;continue;}
  snprintf(t.title[i],sizeof t.title[i],"%s",title(id));value(d,id,t.value[i],sizeof t.value[i]);
  snprintf(t.hint[i],sizeof t.hint[i],"%s",hintFor(d,id));t.ink[i]=valueInk(d,id);}
 const int ed=d.view.editor;t.edTitle[0]=t.edValue[0]=t.edHint[0]=0;
 if(validEditor(ed)){snprintf(t.edTitle,sizeof t.edTitle,"%s",title(ed));value(d,ed,t.edValue,sizeof t.edValue);snprintf(t.edHint,sizeof t.edHint,"%s",hint(ed));}
}
// The editor's fixed note (drawn when the panel is 320 high or more; the engine's panel always is).
constexpr const char* EDITOR_NOTE="Changes apply live and save automatically";
inline void draw(scanr::S& s,int w,int h,const Data& d){
 using namespace scanr;const auto l=layout(w,h);const int ed=d.view.editor;Text t;text(d,t);
 if(validEditor(ed)){
  centered(s,w/2,56,t.edTitle,1,pal::DIM);
  centered(s,w/2,85,t.edValue,fitScale(t.edValue,w-24,3),pal::BRIGHT);
  centered(s,w/2,119,t.edHint,fitScale(t.edHint,w-16,1),pal::DIM);
  if(h>=320)centered(s,w/2,148,EDITOR_NOTE,1,pal::DIM);
  subr::stepBtn(s,l.minus,"-",true);subr::stepBtn(s,l.plus,"+",true);
  for(int i=0;i<2;i++){auto r=i?l.done:l.reset;frame(s,r.x,r.y,r.w,r.h,pal::EDGE_LIT);centered(s,r.x+r.w/2,r.y+17,i?"DONE":"DEFAULT",1,pal::BRIGHT);}return;
 }
 const char* tabs[]={"SCANNING","RECORDING","ALERTS","BRIDGE","NODES"};const int tab=std::max(0,std::min(TABS-1,d.view.tab));
 for(int i=0;i<TABS;i++){auto r=tabRect(w,i);box(s,r.x,r.y,r.w,r.h,pal::PANEL);centered(s,r.x+r.w/2,61,tabs[i],1,i==tab?pal::BRIGHT:pal::DIM);if(i==tab)box(s,r.x+8,84,r.w-16,2,scanr::highlightEdge(s.W,pal::WITCH_HI));}
 for(int i=0;i<4;i++){auto r=l.cards[i];const int id=t.id[i];if(id<0){box(s,r.x,r.y,r.w,r.h,pal::PANEL);continue;}const char* v=t.value[i];
  box(s,r.x,r.y,r.w,r.h,pal::PANEL);frame(s,r.x,r.y,r.w,r.h,pal::EDGE);txt(s,r.x+8,r.y+7,t.title[i],1,pal::DIM);
  txt(s,r.x+8,r.y+(r.h>=70?28:24),v,fitScale(v,r.w-16,2),inkColor(t.ink[i]));
  if(r.h>=70){const char* hn=t.hint[i];txt(s,r.x+8,r.y+r.h-21,hn,fitScale(hn,r.w-16,1),pal::DIM);}
  if(live(id))box(s,r.x+8,r.y+r.h-3,r.w-16,1,pal::WITCH_HI);
 }
}
}
