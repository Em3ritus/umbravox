// project.h -- the Codex and Echoes projections with the theme's row count (stage 4, plan decision 9). Copies of
// uiproj::codex and uiproj::echoes (ui/project.h; v1 code is not touched) whose only change is `rows`: the list's
// visible rows (v2run::Runner::listRows()) instead of v1's layout count. With v1's count they equal the v1 projection
// (sim/test_v2_lists projection_matches_v1).
#pragma once
#include "../project.h"

namespace v2proj {

inline void codex(codpres::CodexStore& st, const ui::State& s, const uiproj::Chrome& c, int rows) {
    using uiproj::contactKey;
    st.begin(s.set.theme,c.now);st.gps(c.gps);st.status(ui::nodesLive(s),c.hasCell,c.batt,c.rec); st.header(s.set.bleBridge!=0,c.pmuOk,c.charging); st.poi(c.poi);st.storage(ui::storageState(s.sdOk,s.sdWriteError));st.filter(s.filter);
    const int n=std::min((int)s.nSights,rows);
    for(int i=0;i<n;++i){const auto& row=s.sights[i];char key[20];contactKey(key,sizeof key,row.band,row.mac);
        st.addRow(key,row.ssid,row.band,row.rssi,row.chan,false);}
    st.page(n?s.scroll+1:0,n?s.scroll+n:0,s.totalSights);
}

// The device's echo window holds at most `rows` probes (device/capture.cpp under UMBRAVOX_V2); the copy also stops there.
inline void echoes(echpres::EchoStore& st, const ui::State& s, const uiproj::Chrome& c, int rows) {
    using uiproj::macStr;
    st.begin(s.set.theme, c.now);
    st.gps(c.gps);
    st.status(ui::nodesLive(s), c.hasCell, c.batt, c.rec); st.header(s.set.bleBridge!=0,c.pmuOk,c.charging); st.poi(c.poi);st.storage(ui::storageState(s.sdOk,s.sdWriteError));
    st.totals(s.echoTotal, s.echoClients);st.page(s.scroll,s.echoDrops,s.echoEvicted,s.echoAvailable);
    for (int i = 0; i < s.nEchoes && i < rows; i++) {
        const auto& e=s.echoes[i];char who[18],link[40]="";macStr(who,e.mac);
        if(e.linked){char ap[18];macStr(ap,e.ap);snprintf(link,sizeof link,"SEEN WITH AP %s",ap);}
        st.addRow(e.ssid,who,e.randomised,e.agoS,e.rssi,e.chan,e.observations,e.wildcard,link);
    }
}

}  // namespace v2proj
