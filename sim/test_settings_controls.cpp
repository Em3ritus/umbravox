#include "../ui/attune_present.h"
#include "png_writer.h"
#include <cassert>
#include <vector>
#include <string>
using namespace settingsctl;
static bool overlap(uieng::Rect a,uieng::Rect b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
static std::vector<uint16_t> render(int w,int h,const atnr::AttuneScene& sc){std::vector<uint16_t> p(w*h);for(int y=0;y<h;y+=16){scanr::S s{p.data()+y*w,w,y,std::min(16,h-y)};atnr::composeStrip(s,w,h,sc);}return p;}
int main(int argc,char**argv){
 pal::setTheme(0);const char* names[]={"scanning","recording","alerts","bridge","nodes"};
 { // DISCOVERY card: a saved ACTIVE setting reads PAUSED REC while a session records.
  Data d;char b[32];d.settings.activeDiscovery=1;value(d,0,b,sizeof b);assert(!strcmp(b,"ACTIVE"));
  d.paused=true;value(d,0,b,sizeof b);assert(!strcmp(b,"PAUSED REC"));
  d.settings.activeDiscovery=0;value(d,0,b,sizeof b);assert(!strcmp(b,"PASSIVE"));   // never "paused" when it was off
 }
 { // PAIRED PHONES card (bridge tab, 4th card): count, armed confirm, and a tap target.
  Data d;d.settings.bleBridge=1;char b[32];
  assert(!strcmp(title(11),"PAIRED PHONES"));
  d.phones=-1;value(d,11,b,sizeof b);assert(!strcmp(b,"UNKNOWN"));
  d.phones=0;value(d,11,b,sizeof b);assert(!strcmp(b,"NONE"));
  d.phones=1;value(d,11,b,sizeof b);assert(!strcmp(b,"1 PHONE"));
  d.phones=3;value(d,11,b,sizeof b);assert(!strcmp(b,"3 PHONES"));
  d.forgetArmed=true;value(d,11,b,sizeof b);assert(!strcmp(b,"TAP AGAIN"));      // armed beats the count
  for(int w:{320,480}){State v{3,-1};auto hs=hits(w,w==320?240:320,v);int found=0;
   for(int i=0;i<hs.count;i++)if(hs.items[i].action==uieng::Action::SettingsControl&&hs.items[i].payload==FORGET_PHONES){found++;assert(hs.items[i].rect.w>=44&&hs.items[i].rect.h>=44);}
   assert(found==1);                                                           // exactly one forget target, on the bridge tab
   for(int tab:{0,1,2,4}){State o{tab,-1};auto oh=hits(w,w==320?240:320,o);for(int i=0;i<oh.count;i++)assert(!(oh.items[i].payload==FORGET_PHONES&&oh.items[i].action==uieng::Action::SettingsControl));}}
  // Two-tap confirm: the first tap arms, a second inside ARM_MS forgets; a late second tap only re-arms.
  ForgetArm a;assert(!a.armed(1000));
  assert(!a.tap(1000)&&a.armed(1000)&&a.armed(1000+ARM_MS-1)&&!a.armed(1000+ARM_MS));
  assert(a.tap(1000+ARM_MS-1)&&!a.armed(1000+ARM_MS-1));                         // confirmed, disarmed
  assert(!a.tap(9000)&&!a.tap(9000+ARM_MS)&&a.armed(9000+ARM_MS));               // too late: re-armed, nothing forgotten
  ForgetArm w2;w2.tap(0xFFFFFFF0u);assert(w2.tap(0x00000010u));                  // across the 32-bit wrap
 }
 { // LINK STATUS row: the pairing code outranks the connection state, and only while the bridge is on.
  Data d;d.settings.bleBridge=1;char b[32];
  value(d,10,b,sizeof b);assert(!strcmp(b,"NO PHONE"));
  d.connected=true;value(d,10,b,sizeof b);assert(!strcmp(b,"CONNECTED"));
  d.pin=4217;value(d,10,b,sizeof b);assert(!strcmp(b,"PIN 004217"));
  d.pin=0;value(d,10,b,sizeof b);assert(!strcmp(b,"PIN 000000"));
  d.pin=-1;d.streaming=true;value(d,10,b,sizeof b);assert(!strcmp(b,"STREAMING"));
  d.pin=123456;d.settings.bleBridge=0;value(d,10,b,sizeof b);assert(!strcmp(b,"OFF"));
 }
 { // ALERT SOUND (recording tab, 4th card): volume 0 OFF .. 3 LOUD, default NORMAL, stepped like every other editor.
  Data d;char b[32];
  assert(validEditor(7)&&knob(7)==14&&!strcmp(title(7),"ALERT SOUND"));
  const char* want[]={"OFF","QUIET","NORMAL","LOUD"};
  for(int k=0;k<4;k++){d.settings.sound=(uint16_t)k;value(d,7,b,sizeof b);assert(!strcmp(b,want[k]));}
  ui::Settings s;assert(s.sound==2);
  ui::applyKnobStep(s,14,1);assert(s.sound==3);ui::applyKnobStep(s,14,1);assert(s.sound==3);   // stops at LOUD
  ui::applyKnobStep(s,14,-1);ui::applyKnobStep(s,14,-1);ui::applyKnobStep(s,14,-1);assert(s.sound==0);ui::applyKnobStep(s,14,-1);assert(s.sound==0);   // and at OFF
  State v;v.editor=7;s.sound=0;apply(v,s,32);assert(s.sound==2);                                // the card's own default
  s.sound=9;ui::clampSettings(s);assert(s.sound==2);                                            // junk from flash
  State t{2,-1};auto hs=hits(480,320,t);int found=0;for(int i=0;i<hs.count;i++)found+=hs.items[i].payload==17&&hs.items[i].action==uieng::Action::SettingsControl;assert(found==1);   // the card opens its editor
 }
 { // ALERTS tab (third): ALERT LEVEL, ALERT SOUND, ALERT REPEAT and an empty slot; RECORDING keeps 2 cards.
  for(int w:{320,480}){auto hs=hits(w,w==320?240:320,State{});int tabs=0;bool alertsThird=false;
   for(int i=0;i<hs.count;i++)if(hs.items[i].action==uieng::Action::SettingsControl&&hs.items[i].payload<5){tabs++;if(hs.items[i].payload==2&&!strcmp(hs.items[i].slot,"settings-alerts"))alertsThird=true;}
   assert(tabs==5&&alertsThird);}
  State al{2,-1};auto hs=hits(480,320,al);std::vector<int> cards;
  for(int i=0;i<hs.count;i++)if(hs.items[i].action==uieng::Action::SettingsControl&&hs.items[i].payload>=10&&hs.items[i].payload<30)cards.push_back(hs.items[i].payload);
  assert((cards==std::vector<int>{16,17,26}));
  assert(validEditor(16)&&knob(16)==15&&!strcmp(title(16),"ALERT REPEAT"));
  Data d;char b[32];const char* want[]={"1 MIN","10 MIN","1 HOUR","UNTIL REBOOT"};
  for(int k=0;k<4;k++){d.settings.alertRepeat=(uint16_t)k;value(d,16,b,sizeof b);assert(!strcmp(b,want[k]));}
  State v;ui::Settings s;apply(v,s,26);assert(v.editor==16);apply(v,s,31);assert(s.alertRepeat==2);
  value(Data{v,s},16,b,sizeof b);assert(!strcmp(b,"1 HOUR"));
  apply(v,s,32);assert(s.alertRepeat==1);
  Data x,y;y.settings.alertRepeat=3;assert(!same(x,y));
 }
 for(int w:{320,480}){int h=w==320?240:320;
  for(int tab=0;tab<5;tab++)for(int ed=-1;ed<17;ed++){
   if(ed>=0&&!validEditor(ed))continue;
   State v{tab,ed};auto hs=hits(w,h,v);int cards=0;
   for(int i=0;i<hs.count;i++){auto r=hs.items[i].rect;assert(r.w>=44&&r.h>=44&&r.x>=0&&r.y>=0&&r.x+r.w<=w&&r.y+r.h<=h);
    for(int j=0;j<i;j++)assert(!overlap(r,hs.items[j].rect));
    assert(hs.items[i].action!=uieng::Action::SettingReset);
    if(hs.items[i].action==uieng::Action::SettingsControl&&hs.items[i].payload>=10&&hs.items[i].payload<=26)cards++;
   }
   if(ed<0)assert(cards==(tab==0?4:tab==1?2:tab==2?3:2));
   Data d;d.view=v;d.settings.activeDiscovery=1;d.settings.dwellMs=150;d.settings.bleBridge=1;strcpy(d.name,"Umbravox-C55C");
   atnpres::AttuneStore store;store.begin(0,0);store.header(true,true,false);store.gps({true,3,12,300});store.storage(ui::StorageState::Ready);store.controls(d);auto a=store.scene();auto b=a;b.control.view.editor=ed<0?0:-1;b.control.connected=true;
   bool status=false,body=false;atnpres::sceneDirty(a,b,status,body);assert(body&&!status);
   auto full=render(w,h,b),partial=render(w,h,a);
   for(int y=32;y<h-32;y+=16){scanr::S strip{partial.data()+y*w,w,y,16};atnr::composeStrip(strip,w,h,b);}assert(full==partial);
   if(argc==2&&ed<0){auto p=render(w,h,a);std::string file=std::string(argv[1])+"/"+names[tab]+"-"+std::to_string(w)+".png";assert(png::write(file.c_str(),p.data(),w,h,1));}
   if(argc==2&&tab==0&&ed==9){auto p=render(w,h,a);std::string file=std::string(argv[1])+"/app-editor-"+std::to_string(w)+".png";assert(png::write(file.c_str(),p.data(),w,h,1));}
  }
 }
 for(int id=0;id<17;id++)if(validEditor(id)){
  State v;ui::Settings s,original=s;apply(v,s,10+id);assert(v.editor==id&&ui::settingsEqual(s,original));
  for(int dir:{-1,1}){auto expected=s;ui::applyKnobStep(expected,knob(id),dir);apply(v,s,dir<0?30:31);assert(ui::settingsEqual(s,expected));}
  s.bright=37;s.theme=1;s.idleIdx=1;apply(v,s,32);assert(s.bright==37&&s.theme==1&&s.idleIdx==1);
  auto saved=s;apply(v,s,33);assert(v.editor==-1&&ui::settingsEqual(s,saved));
 }
 State v;ui::Settings s;for(int p:{20,21,25,100,-1}){apply(v,s,p);assert(v.editor==-1);}
 v.editor=13;s.dwellMs=150;s.nodeDwellMs=220;apply(v,s,31);assert(s.dwellMs==150&&s.nodeDwellMs==230);
 v.editor=9;s.bleBridge=1;s.bridgeApp=1;apply(v,s,31);assert(s.bleBridge==2&&s.bridgeApp==2);apply(v,s,32);assert(s.bleBridge==1&&s.bridgeApp==1);
 v.editor=9;s.bleBridge=2;s.bridgeApp=2;apply(v,s,31);assert(s.bleBridge==3&&s.bridgeApp==3);{Data x;x.settings.bridgeApp=3;char t[32];value(x,9,t,sizeof t);assert(!strcmp(t,"RUNE"));}apply(v,s,31);assert(s.bleBridge==1&&s.bridgeApp==1);
 Data a,b;assert(same(a,b));b.connected=true;assert(!same(a,b));b=a;strcpy(b.name,"Umbravox-1234");assert(!same(a,b));b=a;strcpy(b.pcap,"SD ERROR");assert(!same(a,b));
 { // settings_text_matches_draw: text() gives v1's wording and valueInk v1's ink, as literals (pixels: the goldens).
  Data d;auto& st=d.settings;st.activeDiscovery=1;st.dwellMs=150;st.bleDuty=40;st.bands=3;st.autoLog=1;st.alertMin=1;st.sound=2;
  st.alertRepeat=1;st.bleBridge=1;st.bridgeApp=1;st.meshProfile=0;st.nodeDwellMs=220;d.phones=2;d.netId=7;strcpy(d.name,"Umbravox-C55C");
  struct Card{int id;const char *title,*value,*hint;Ink ink;};
  auto check=[](const Data& dd,const Card (&want)[4]){Text t;memset(&t,0x5a,sizeof t);text(dd,t);
   for(int i=0;i<4;i++){assert(t.id[i]==want[i].id);
    if(want[i].id<0){assert(!t.title[i][0]&&!t.value[i][0]&&!t.hint[i][0]);continue;}
    assert(!strcmp(t.title[i],want[i].title)&&!strcmp(t.value[i],want[i].value)&&!strcmp(t.hint[i],want[i].hint));
    assert(t.ink[i]==want[i].ink&&valueInk(dd,want[i].id)==want[i].ink);}};
  const Card none{-1,"","","",INK_BRIGHT};
  const Card tabs[5][4]={
   {{0,"DISCOVERY","ACTIVE","Active sends discovery probes",INK_AMBER},{1,"CHANNEL DWELL","150 MS","Time on each WiFi channel",INK_BRIGHT},
    {2,"BLE SCAN DUTY","40%","Requested BLE scan window",INK_BRIGHT},{3,"WIFI BANDS","2.4 + 5 GHZ","Coordinator radio bands",INK_BRIGHT}},
   {{4,"AUTO RECORD","ON","Record after a stable GPS fix",INK_BRIGHT},{5,"RAW PCAP","OFF","Raw WiFi frames to SD",INK_BRIGHT},none,none},
   {{6,"ALERT LEVEL","MEDIUM","On-screen warning threshold",INK_BRIGHT},{7,"ALERT SOUND","NORMAL","Beep volume (0 is silent)",INK_BRIGHT},
    {16,"ALERT REPEAT","10 MIN","Quiet time before the same device alerts again",INK_BRIGHT},none},
   {{8,"BLE BRIDGE","ON","Umbravox-C55C",INK_GREEN},{9,"PHONE APP","WARDRIVEGO","Changing app disconnects phone",INK_BRIGHT},
    {10,"LINK STATUS","NO PHONE","Current phone connection",INK_DIM},{11,"PAIRED PHONES","2 PHONES","Tap twice to forget them",INK_BRIGHT}},
   {{12,"SCAN PROFILE","TRACKING","Coordinator node policy",INK_BRIGHT},{13,"NODE DWELL","220 MS","Requested remote-node dwell",INK_BRIGHT},
    {14,"NODES","OPEN NODES","Status, enrollment, controls",INK_BRIGHT},{15,"NETWORK","7 / PRIVATE","Current node network ID",INK_DIM}}};
  for(int tab=0;tab<5;tab++){Data x=d;x.view.tab=tab;check(x,tabs[tab]);}
  {Data x=d;x.view.tab=9;check(x,tabs[4]);x.view.tab=-3;check(x,tabs[0]);}                    // tab clamped as draw
  {Data x=d;x.paused=true;const Card w[4]={{0,"DISCOVERY","PAUSED REC","Active sends discovery probes",INK_BRIGHT},tabs[0][1],tabs[0][2],tabs[0][3]};check(x,w);}
  {Data x=d;x.view.tab=3;x.pin=4217;x.forgetArmed=true;
   const Card w[4]={tabs[3][0],tabs[3][1],{10,"LINK STATUS","PIN 004217","Current phone connection",INK_AMBER},{11,"PAIRED PHONES","TAP AGAIN","Tap twice to forget them",INK_AMBER}};check(x,w);}
  {Data x=d;x.view.tab=3;x.settings.bleBridge=0;x.pin=4217;x.forgetArmed=true;x.phones=1;
   const Card w[4]={{8,"BLE BRIDGE","OFF","Advertise to your phone",INK_BRIGHT},tabs[3][1],{10,"LINK STATUS","OFF","Current phone connection",INK_DIM},
    {11,"PAIRED PHONES","TAP AGAIN","Tap twice to forget them",INK_AMBER}};check(x,w);}
  {Data x=d;x.view.tab=3;x.name[0]=0;assert(!strcmp(hintFor(x,8),"Advertise to your phone"));assert(!strcmp(hintFor(x,9),"Changing app disconnects phone"));}
  {Data x=d;x.view.tab=4;x.netId=0;const Card w[4]={tabs[4][0],tabs[4][1],tabs[4][2],{15,"NETWORK","0 / OPEN","Current node network ID",INK_DIM}};check(x,w);}
  // The editor: title, value and hint (the plain hint, never the BLE name) for every valid editor.
  const struct{int id;const char *title,*value,*hint;} eds[]={{0,"DISCOVERY","ACTIVE","Active sends discovery probes"},
   {1,"CHANNEL DWELL","150 MS","Time on each WiFi channel"},{2,"BLE SCAN DUTY","40%","Requested BLE scan window"},
   {3,"WIFI BANDS","2.4 + 5 GHZ","Coordinator radio bands"},{4,"AUTO RECORD","ON","Record after a stable GPS fix"},
   {5,"RAW PCAP","OFF","Raw WiFi frames to SD"},{6,"ALERT LEVEL","MEDIUM","On-screen warning threshold"},
   {7,"ALERT SOUND","NORMAL","Beep volume (0 is silent)"},{8,"BLE BRIDGE","ON","Advertise to your phone"},
   {9,"PHONE APP","WARDRIVEGO","Changing app disconnects phone"},{12,"SCAN PROFILE","TRACKING","Coordinator node policy"},
   {13,"NODE DWELL","220 MS","Requested remote-node dwell"},{16,"ALERT REPEAT","10 MIN","Quiet time before the same device alerts again"}};
  for(auto& e:eds){Data x=d;x.view.editor=e.id;Text t;text(x,t);assert(!strcmp(t.edTitle,e.title)&&!strcmp(t.edValue,e.value)&&!strcmp(t.edHint,e.hint));}
  for(int ed:{-1,10,11,14,15,17}){Data x=d;x.view.editor=ed;Text t;memset(&t,0x5a,sizeof t);text(x,t);assert(!t.edTitle[0]&&!t.edValue[0]&&!t.edHint[0]);}
  // Array sizes as Names: longest hint 46, title 13; value keeps v1's 32-byte buffer (31 chars).
  static_assert(sizeof(Text::title[0])==16&&sizeof(Text::value[0])==32&&sizeof(Text::hint[0])==48,"Names sizes");
  static_assert(sizeof(Text::edTitle)==16&&sizeof(Text::edValue)==32&&sizeof(Text::edHint)==48,"Names sizes");
 }
 { // card_hit_equals_hits: literal slot, action and payload per tab x slot; false for 10, 15 and empty slots.
  using uieng::Action;const uieng::Rect r{3,5,70,80};
  struct W{bool on;Action a;int p;const char* desc;};
  const W no{false,Action::SettingsControl,0,nullptr};const W ed[5][4]={
   {{true,Action::SettingsControl,10,"Open setting editor"},{true,Action::SettingsControl,11,"Open setting editor"},{true,Action::SettingsControl,12,"Open setting editor"},{true,Action::SettingsControl,13,"Open setting editor"}},
   {{true,Action::SettingsControl,14,"Open setting editor"},{true,Action::SettingsControl,15,"Open setting editor"},no,no},
   {{true,Action::SettingsControl,16,"Open setting editor"},{true,Action::SettingsControl,17,"Open setting editor"},{true,Action::SettingsControl,26,"Open setting editor"},no},
   {{true,Action::SettingsControl,18,"Open setting editor"},{true,Action::SettingsControl,19,"Open setting editor"},no,{true,Action::SettingsControl,40,"Forget paired phones"}},
   {{true,Action::SettingsControl,22,"Open setting editor"},{true,Action::SettingsControl,23,"Open setting editor"},{true,Action::Nav,int(uieng::ScreenId::Mesh),"Open nodes"},no}};
  const char* slots[]={"setting-card0","setting-card1","setting-card2","setting-card3"};
  for(int tab=0;tab<5;tab++)for(int i=0;i<4;i++){uieng::Hit h{};const bool on=cardHit(tab,i,r,h);assert(on==ed[tab][i].on);
   if(on)assert(!strcmp(h.slot,slots[i])&&h.rect.x==3&&h.rect.y==5&&h.rect.w==70&&h.rect.h==80&&h.action==ed[tab][i].a&&h.payload==ed[tab][i].p&&!h.key&&!strcmp(h.desc,ed[tab][i].desc));}
  for(int tab:{-1,5})for(int i=0;i<4;i++){uieng::Hit h{};assert(!cardHit(tab,i,r,h));}
  for(int i:{-1,4}){uieng::Hit h{};assert(!cardHit(0,i,r,h));}
  // hits() card entries are exactly cardHit at the layout's card rects.
  for(int w:{320,480}){int hh=w==320?240:320;const auto l=layout(w,hh);
   for(int tab=0;tab<5;tab++){auto hs=hits(w,hh,State{tab,-1});int n=0;
    for(int i=0;i<4;i++){uieng::Hit want{};if(!cardHit(tab,i,l.cards[i],want))continue;n++;bool found=false;
     for(int k=0;k<hs.count;k++){auto& g=hs.items[k];if(!strcmp(g.slot,want.slot)){found=true;assert(g.action==want.action&&g.payload==want.payload&&g.rect.x==want.rect.x&&g.rect.y==want.rect.y&&g.rect.w==want.rect.w&&g.rect.h==want.rect.h);}}
     assert(found);}
    int cards=0;for(int k=0;k<hs.count;k++)cards+=!strncmp(hs.items[k].slot,"setting-card",12);assert(cards==n);}}
  // live(id) (Decision 5) is the hit set: every id with a card tap.
  for(int id=-1;id<18;id++){const bool want=id>=0&&id<17&&id!=10&&id!=15;assert(live(id)==want);}
  assert(!strcmp(kCardSlot[3],"setting-card3")&&!strcmp(kTabSlot[0],"settings-scanning")&&!strcmp(kTabSlot[4],"settings-nodes"));
 }
 puts("settings controls: all categories/editors, geometry, actions, local defaults, live status and repaint PASS");
}
