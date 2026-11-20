// The v2 console's OMENSDEMO: fake alerts so the Omens list and detail can be paged on a bench with no radio match.
// Every fake row is named DEMO, carries no address, no fix and no time, and they never join or refresh a real entry.
#include "../device/alertlog.h"
#include <cassert>
#include <cstdio>
#include <cstring>
int main(){
 ui::State s;alertlog::clear();
 assert(alertlog::pushDemo(100000,9)==9);assert(alertlog::count()==9);
 int shown=0,confs[4]={0,0,0,0};
 for(int off=0;off<9;off+=ui::MAX_OMEN_ROWS){alertlog::fill(s,off,100000);
  for(int i=0;i<s.nOmens;i++){const ui::Omen& o=s.omens[i];shown++;
   assert(!strncmp(o.name,"DEMO ",5));assert(!o.located&&o.epoch==0&&!o.test&&o.address==ui::AlertAddress::Missing);
   assert(o.threat!=ui::TH_NONE&&o.conf<4);confs[o.conf]++;}}
 assert(shown==9);assert(confs[ui::CONF_LOW]&&confs[ui::CONF_MED]&&confs[ui::CONF_HIGH]);
 alertlog::fill(s,0,100000);assert(s.omens[0].agoS<s.omens[1].agoS);           // staggered ages, newest first
 // A real alert with the same threat and name never coalesces into a demo row.
 ui::AlertRec r;r.threat=s.omens[0].threat;r.conf=ui::CONF_HIGH;snprintf(r.name,sizeof r.name,"%s",s.omens[0].name);
 alertlog::push(r,100001,0,false,0,0);assert(alertlog::count()==10);
 assert(alertlog::pushDemo(100002,0)==0&&alertlog::pushDemo(100002,-3)==0);
 assert(alertlog::pushDemo(100002,500)==alertlog::DEPTH);assert(alertlog::count()==alertlog::DEPTH);
 alertlog::clear();assert(alertlog::count()==0);
 puts("alert demo: OMENSDEMO rows are named, bounded, staggered and never merge with real ones PASS");
}
