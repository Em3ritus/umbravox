// The Rune Source's pass logic (device/rune_cursor.h): a session's (cursor, gen) pair walks a table in
// passes and yields only sightings that changed since the previous pass started, so an unchanged AP is
// not re-streamed every pass, and nothing updated mid-pass is lost.
#include "../device/rune_cursor.h"
#include <cassert>
#include <cstdio>
#include <vector>

// A table in first-seen order; each entry is its last-seen time. Like cap::bridgeNext, the fake fetch
// advances the index and returns 1 (a record), 0 (nothing usable here) or -1 (end of table).
struct Table {
    std::vector<uint32_t> at; std::vector<bool> usable;
    Table(std::vector<uint32_t> a,std::vector<bool> u={}):at(a),usable(u){}
    int fetch(uint32_t& index,uint32_t& last){
        if(index>=at.size())return -1;
        const uint32_t i=index++;
        if(!usable.empty()&&!usable[i])return 0;
        last=at[i];return 1;
    }
};
// One whole pass (a -1 ends it); returns which indices came back as "send".
static std::vector<uint32_t> pass(Table& t,uint32_t& cur,uint32_t& gen,uint32_t now){
    std::vector<uint32_t> got;
    for(int guard=0;guard<100000;++guard){
        uint32_t idx=cur&runecursor::INDEX_MASK;
        if(!(cur>>16))idx=0;
        const int r=runecursor::next(cur,gen,now,[&](uint32_t& i,uint32_t& a){return t.fetch(i,a);});
        if(r<0)return got;
        if(r>0)got.push_back(idx);
    }
    assert(!"pass did not end");
    return got;
}

static void first_pass_sends_every_fresh_entry(){
    Table t({1000,2000,3000});
    uint32_t cur=0,gen=0;
    auto got=pass(t,cur,gen,5000);
    assert(got.size()==3);
    assert(cur==0);                       // a finished pass leaves the cursor ready for the next
    puts("first_pass_sends_every_fresh_entry ok");
}

static void unchanged_entries_are_not_resent(){
    Table t({1000,2000,3000});
    uint32_t cur=0,gen=0;
    pass(t,cur,gen,5000);
    assert(pass(t,cur,gen,5100).empty());
    assert(pass(t,cur,gen,9000).empty());
    t.at[1]=9200;                         // heard again, after the last pass started
    auto got=pass(t,cur,gen,9500);
    assert(got.size()==1&&got[0]==1);
    assert(pass(t,cur,gen,9600).empty());
    puts("unchanged_entries_are_not_resent ok");
}

// An entry updated after this pass visited it is sent in the next pass, never lost.
static void update_after_visit_is_sent_next_pass(){
    Table t({1000,2000,3000});
    uint32_t cur=0,gen=0;
    pass(t,cur,gen,5000);
    // Pass 2 starts at 6000: visit entry 0, then entry 0 is heard at 6500 while the pass goes on.
    const uint32_t start=6000;
    uint32_t idx=0; std::vector<uint32_t> got;
    auto step=[&](uint32_t now){
        const uint32_t i=(cur>>16)?(cur&runecursor::INDEX_MASK):0;
        const int r=runecursor::next(cur,gen,now,[&](uint32_t& k,uint32_t& a){return t.fetch(k,a);});
        if(r>0)got.push_back(i);
        idx=i; return r;
    };
    assert(step(start)==0);               // entry 0 unchanged
    t.at[0]=6500;
    assert(step(6600)==0&&step(6700)==0&&step(6800)<0);
    assert(got.empty());
    auto next=pass(t,cur,gen,7000);
    assert(next.size()==1&&next[0]==0);
    (void)idx;
    puts("update_after_visit_is_sent_next_pass ok");
}

// A cursor left idle (stream off) for longer than the freshness window starts over with only what is
// fresh; the 60 s rule itself is the session's (bridgewire::stale), the cursor just never asks for less.
static void idle_cursor_resends_what_is_fresh(){
    Table t({1000,2000,3000});
    uint32_t cur=0,gen=0;
    pass(t,cur,gen,5000);
    t.at[2]=100000;
    const uint32_t now=200000;            // 195 s later
    t.at[0]=now-30000;                    // heard 30 s ago: fresh, never sent
    auto got=pass(t,cur,gen,now);
    assert(got.size()==1&&got[0]==0);     // entry 2 (100 s old) is not offered
    puts("idle_cursor_resends_what_is_fresh ok");
}

static void zero_results_keep_their_place(){
    Table t({1000,2000,3000,4000},{true,false,false,true});
    uint32_t cur=0,gen=0;
    std::vector<int> rs;
    for(int i=0;i<5;++i)rs.push_back(runecursor::next(cur,gen,5000,[&](uint32_t& k,uint32_t& a){return t.fetch(k,a);}));
    assert((rs==std::vector<int>{1,0,0,1,-1}));
    puts("zero_results_keep_their_place ok");
}

static void millis_wrap(){
    const uint32_t base=0xFFFFF000u;
    Table t({base+100,base+200});
    uint32_t cur=0,gen=0;
    auto got=pass(t,cur,gen,base+1000);
    assert(got.size()==2);
    t.at[1]=base+0x1100;                  // past the wrap
    got=pass(t,cur,gen,base+0x1200);
    assert(got.size()==1&&got[0]==1);
    assert(pass(t,cur,gen,base+0x1300).empty());
    puts("millis_wrap ok");
}

// Two sessions over the same table keep independent state.
static void sessions_are_independent(){
    Table t({1000,2000});
    uint32_t c1=0,g1=0,c2=0,g2=0;
    assert(pass(t,c1,g1,3000).size()==2);
    assert(pass(t,c1,g1,3100).empty());
    assert(pass(t,c2,g2,3200).size()==2);
    puts("sessions_are_independent ok");
}

// An index past 16 bits cannot be held: the pass ends rather than wrapping to the start.
static void index_overflow_ends_the_pass(){
    uint32_t cur=0,gen=0;
    const int r=runecursor::next(cur,gen,5000,[](uint32_t& k,uint32_t& a){k=0x10000;a=4000;return 1;});
    assert(r<0&&cur==0);
    puts("index_overflow_ends_the_pass ok");
}

int main(){
    first_pass_sends_every_fresh_entry();
    unchanged_entries_are_not_resent();
    update_after_visit_is_sent_next_pass();
    idle_cursor_resends_what_is_fresh();
    zero_results_keep_their_place();
    millis_wrap();
    sessions_are_independent();
    index_overflow_ends_the_pass();
    puts("test_rune_cursor: all ok");
}
