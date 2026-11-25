#include "../ui/aspect_present.h"
#include <cassert>
#include <vector>
#include <cstdio>
#include <cstring>
using namespace displayctl;
static bool overlap(uieng::Rect a,uieng::Rect b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
static std::vector<uint16_t> draw(int w,int h,const aspr::AspectScene& sc){std::vector<uint16_t> p(w*h);for(int y=0;y<h;y+=16){scanr::S s{p.data()+y*w,w,y,std::min(16,h-y)};aspr::composeStrip(s,w,h,sc);}return p;}
int main(){
 for(int w:{320,480}){int h=w==320?240:320;State v;ui::Settings settings;
  for(int tab=0;tab<3;tab++)for(int editor:{-1,0,1,2,4,6,8,9,10})for(bool live:{false,true}){
   v.tab=tab;v.editor=editor;auto hs=hits(w,h,v,live);
   for(int i=0;i<hs.count;i++){auto r=hs.items[i].rect;assert(r.w>=44&&r.h>=44&&r.x>=0&&r.y>=0&&r.x+r.w<=w&&r.y+r.h<=h);
    for(int j=0;j<i;j++)assert(!overlap(r,hs.items[j].rect));
    if(hs.items[i].action==uieng::Action::DisplayControl){int p=hs.items[i].payload;assert(p!=13&&p!=15&&p!=17);if(!live)assert(p!=20);}
   }
   if(editor==4){auto pad=layout(w,h).pad;for(int i=0;i<hs.count;i++)assert(!overlap(pad,hs.items[i].rect));}
   asppres::AspectStore store;store.begin(0,0);store.appearance("UMBRAVOX","RADAR","WARD",live,0);store.controls(v,settings);auto a=store.scene();auto b=a;
   b.control.error=true;b.control.sensitivity=22;b.brightness=30;b.control.tab=(tab+1)%3;
   auto full=draw(w,h,b),partial=draw(w,h,a);bool status,body;asppres::sceneDirty(a,b,status,body);assert(!status&&body);
   for(int y=32;y<h-32;y+=16){scanr::S strip{partial.data()+y*w,w,y,16};aspr::composeStrip(strip,w,h,b);}assert(full==partial);
  }
  v.editor=0;for(int i=0;i<30;i++)step(v,settings,-1);assert(settings.bright==1);for(int i=0;i<30;i++)step(v,settings,1);assert(settings.bright==100);
  v.editor=1;settings.idleIdx=0;step(v,settings,-1);assert(settings.idleIdx==ui::IDLE_N-1);step(v,settings,1);assert(settings.idleIdx==0);
  v.editor=2;settings.idleMode=0;step(v,settings,-1);assert(settings.idleMode==2);step(v,settings,1);assert(settings.idleMode==0);
  v.editor=6;for(int i=0;i<30;i++)step(v,settings,-1);assert(v.sensitivity==8);for(int i=0;i<30;i++)step(v,settings,1);assert(v.sensitivity==30);
  v.editor=4;v.count=0;auto pad=layout(w,h).pad;for(int i=0;i<100;i++)sample(v,pad,true,pad.x+2+i,pad.y+4);assert(v.count==32);int last=v.x;sample(v,pad,false,-1,-1);assert(!v.down&&v.x==last);sample(v,pad,true,0,0);assert(v.count==32);
 }
 { // card_rules: the draw rule (cardEnabled, by id) and the hit rule (cardTaps, by tab x slot), literal per id.
  // Ruling F1: they disable the same cells (3, 5, 7; 6 at FACTORY; 10 when ALERT is not live); both stay functions.
  for(int sens:{-1,12,8})for(bool live:{false,true}){
   const unsigned want=sens<0?(live?0xF17u:0xB17u):(live?0xF57u:0xB57u);
   for(int id=0;id<12;id++){const bool on=(want>>id)&1u;
    assert(cardEnabled(id,sens,live)==on);assert(cardTaps(id/4,id%4,sens,live)==on);
    assert(cardEnabled(id,sens,live)==cardTaps(id/4,id%4,sens,live));}}
  for(int id:{3,5,7})for(int sens:{-1,12})for(bool live:{false,true})assert(!cardEnabled(id,sens,live)&&!cardTaps(id/4,id%4,sens,live));
 }
 { // card_hit_equals_hits: literal slot, action, payload and rect; hits() card entries are exactly cardHit at the layout.
  assert(!strcmp(kTabSlot[0],"display-tab")&&!strcmp(kTabSlot[1],"touch-tab")&&!strcmp(kTabSlot[2],"appearance-tab"));
  const char* slots[]={"control-0","control-1","control-2","control-3"};for(int i=0;i<4;i++)assert(!strcmp(kCardSlot[i],slots[i]));
  const uieng::Rect r{3,5,70,80};
  for(int tab=0;tab<3;tab++)for(int sens:{-1,12})for(bool live:{false,true})for(int i=0;i<4;i++){
   State st;st.tab=tab;st.sensitivity=sens;uieng::Hit h{};const bool on=cardHit(st,live,i,r,h);assert(on==cardTaps(tab,i,sens,live));
   if(on)assert(!strcmp(h.slot,slots[i])&&h.rect.x==3&&h.rect.y==5&&h.rect.w==70&&h.rect.h==80&&h.action==uieng::Action::DisplayControl&&h.payload==10+tab*4+i&&!h.key&&!strcmp(h.desc,"Display control"));}
  {State st;uieng::Hit h{};assert(!cardHit(st,true,-1,r,h)&&!cardHit(st,true,4,r,h));}
  for(int w:{320,480}){int hh=w==320?240:320;const auto l=layout(w,hh);
   for(int tab=0;tab<3;tab++)for(int sens:{-1,12})for(bool live:{false,true}){State st;st.tab=tab;st.sensitivity=sens;auto hs=hits(w,hh,st,live);int n=0;
    for(int i=0;i<3;i++){bool found=false;for(int k=0;k<hs.count;k++)if(!strcmp(hs.items[k].slot,kTabSlot[i])){found=true;assert(hs.items[k].payload==i);}assert(found);}
    for(int i=0;i<4;i++){uieng::Hit want{};if(!cardHit(st,live,i,l.cards[i],want))continue;n++;bool found=false;
     for(int k=0;k<hs.count;k++){auto& g=hs.items[k];if(!strcmp(g.slot,want.slot)){found=true;assert(g.action==want.action&&g.payload==want.payload&&g.rect.x==want.rect.x&&g.rect.y==want.rect.y&&g.rect.w==want.rect.w&&g.rect.h==want.rect.h&&!strcmp(g.desc,want.desc));}}
     assert(found);}
    int cards=0;for(int k=0;k<hs.count;k++)cards+=!strncmp(hs.items[k].slot,"control-",8);assert(cards==n);}}
 }
 { // sample_rect: only a dot inside the given pad is kept; a zero rect keeps none; down/x/y follow either way.
  State v;v.editor=4;const uieng::Rect moved{300,240,60,40};   // outside layout(480,320).pad {8,80,464,140}
  sample(v,moved,true,310,250);assert(v.count==1&&v.trail[0].x==310&&v.trail[0].y==250&&v.trail[0].start&&v.down&&v.x==310&&v.y==250);
  sample(v,moved,true,100,100);assert(v.count==1&&v.down&&v.x==100&&v.y==100);          // inside the layout pad, outside the moved one
  sample(v,moved,true,359,279);assert(v.count==2&&!v.trail[1].start);                    // last pixel of the rect
  sample(v,moved,true,360,250);sample(v,moved,true,310,280);assert(v.count==2);            // one past each edge
  sample(v,moved,false,-1,-1);assert(!v.down&&v.x==310&&v.y==280&&v.count==2);
  State z;z.editor=4;const uieng::Rect zero{0,0,0,0};
  for(int x:{0,1,100})sample(z,zero,true,x,x);assert(z.count==0&&z.down&&z.x==100&&z.y==100);
  sample(z,zero,false,-1,-1);assert(!z.down&&z.x==100&&z.count==0);
  State e;e.editor=0;sample(e,moved,true,310,250);assert(e.count==0&&e.down&&e.x==310);  // not the touch test: no dot
 }
 puts("display controls: both sizes, all tabs/editors, hit isolation, repaint, bounds and trail PASS");
}
