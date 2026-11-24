// project.h -- the Codex, Echoes, Omens and Files projections with the theme's row count (stage 4, plan decision 9;
// stage 4b). Copies of uiproj::codex, echoes, omens and files (ui/project.h; v1 code is not touched) whose only change is
// `rows`: the list's visible rows (v2run::Runner::listRows()) instead of v1's layout count (Files' size text is
// fmtSize, integer maths). With v1's count they equal the v1 projection (sim/test_v2_lists projection_matches_v1,
// projection_rows).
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

// Omens: the rows the theme shows (the device's window holds at most ui::MAX_OMEN_ROWS, the store's capacity).
inline void omens(omnpres::OmenStore& st, const ui::State& s, const uiproj::Chrome& c, int rows) {
    st.begin(s.set.theme, c.now);
    st.gps(c.gps);
    st.status(ui::nodesLive(s), c.hasCell, c.batt, c.rec); st.header(s.set.bleBridge!=0,c.pmuOk,c.charging); st.poi(c.poi);st.storage(ui::storageState(s.sdOk,s.sdWriteError));
    st.total(s.omenTotal);st.level(s.set.alertMin);
    for (int i = 0; i < s.nOmens && i < rows; i++)
        st.addRow(s.omens[i].test?"TEST ALERT":ui::threatName(s.omens[i].threat), s.omens[i].name, s.omens[i].conf, s.omens[i].agoS, s.omens[i].located,s.omens[i].test,s.omens[i].id);
}

// A byte count as v1 Files writes it (uiproj::fmtBytes), with integer maths: "NB" below 1 KiB, "NK" (truncated) below
// 1 MiB, else "N.NM" with the tenth rounded to nearest, ties to even (what printf's %.1f does with the exact value
// bytes / 2^20). Cut to cap-1 characters and always terminated; returns the length written (0 when cap is 0).
inline size_t fmtSize(uint32_t bytes, char* out, size_t cap) {
    if (!out || !cap) return 0;
    char tmp[16];
    int n;
    if (bytes >= 1024u * 1024u) {
        const uint64_t t = (uint64_t)bytes * 10u;
        uint64_t q = t >> 20;
        const uint64_t r = t & 0xFFFFFu, half = 0x80000u;
        if (r > half || (r == half && (q & 1u))) ++q;
        n = snprintf(tmp, sizeof tmp, "%u.%uM", (unsigned)(q / 10u), (unsigned)(q % 10u));
    } else if (bytes >= 1024u) n = snprintf(tmp, sizeof tmp, "%uK", (unsigned)(bytes / 1024u));
    else n = snprintf(tmp, sizeof tmp, "%uB", (unsigned)bytes);
    size_t k = (size_t)n < cap - 1 ? (size_t)n : cap - 1;
    memcpy(out, tmp, k);
    out[k] = 0;
    return k;
}

// Files: the window of rows the theme shows (the store holds at most 4, the State FILE_VIS).
inline void files(flspres::FilesStore& st, const ui::State& s, const uiproj::Chrome& c, int rows) {
    st.begin(s.set.theme, c.now);
    st.gps(c.gps);
    st.status(ui::nodesLive(s), c.hasCell, c.batt, c.rec); st.header(s.set.bleBridge!=0,c.pmuOk,c.charging); st.poi(c.poi);st.storage(ui::storageState(s.sdOk,s.sdWriteError));
    const int visSel = (s.fileSel >= s.fileScroll && s.fileSel < s.fileScroll + s.nFileRows) ? (s.fileSel - s.fileScroll) : -1;
    const bool deletable = (s.fileSel >= 0 && s.fileSel != s.fileActive);
    st.list(s.fileCard, s.fileTotal, s.fileScroll, visSel, deletable);
    char bar[24]; uint16_t ink = pal::DIM;
    if (s.fileResult == 1) { snprintf(bar,sizeof bar,"DELETED"); ink = pal::GREEN; }
    else if (s.fileResult == 2) { snprintf(bar,sizeof bar,"FAILED"); ink = pal::RED; }
    else if (s.fileSel >= 0 && s.fileSel == s.fileActive) { snprintf(bar,sizeof bar,"IN USE"); ink = pal::AMBER; }
    else if (s.fileSel >= 0) { fmtSize(s.fileSelSize, bar, sizeof bar); ink = pal::BRIGHT; }
    else if (s.fileCard && s.fileTotal) { snprintf(bar,sizeof bar,"TAP A FILE"); ink = pal::DIM; }
    else bar[0] = 0;
    if(s.filePartial || s.fileFound>s.fileTotal){snprintf(bar,sizeof bar,"LIST INCOMPLETE");ink=pal::AMBER;}
    st.bar(bar, ink);
    char csize[12]; fmtSize(s.fileSelSize, csize, sizeof csize);
    st.modal(s.fileConfirm, s.fileSelName, csize);
    for (int i = 0; i < s.nFileRows && i < (int)ui::FILE_VIS && i < rows; i++) {
        char sz[12]; fmtSize(s.fileRows[i].size, sz, sizeof sz);
        st.addRow(s.fileRows[i].name, sz, s.fileRows[i].active || (s.fileScroll + i) == s.fileActive);
    }
}

// Domain: the map's dots and track rescaled to `radius`, the map block's radius (v2dev::mapRadius(); v1's is 65), and at most
// `rows` located rows (the theme's list window). With v1's 3 rows and radius 65 the scene equals uiproj::domain's (sim/test_v2_lists
// projection_matches_v1). v1 builds it from the layout's radius; a themed map rect has its own.
inline void domain(dompres::DomainStore& st, const ui::State& s, const uiproj::Chrome& c, int rows, int radius) {
    using uiproj::contactKey; using uiproj::macStr;
    st.begin(s.set.theme,c.now);st.gps(c.gps);st.status(ui::nodesLive(s),c.hasCell,c.batt,c.rec); st.header(s.set.bleBridge!=0,c.pmuOk,c.charging); st.poi(c.poi);st.storage(ui::storageState(s.sdOk,s.sdWriteError));
    auto scale=[&](int x){if(!s.plotRadius || s.plotRadius==radius)return x;
        const int v=x*radius;return (v+(v<0?-(int)s.plotRadius/2:(int)s.plotRadius/2))/s.plotRadius;};
    const bool fresh=scanr::gpsState(c.gps)==scanr::GpsState::Fresh;
    st.counts(fresh?s.nPlots:0,s.plotTotal,fresh?s.plotBeyond:0,s.rangeM);
    if(fresh) {
        for(int i=0;i<s.nPlots;++i)st.addDot(scale(s.plots[i].dx),scale(s.plots[i].dy),s.plots[i].band,s.plots[i].threat!=ui::TH_NONE);
        for(int i=0;i<s.nTrack;++i)st.addTrack(scale(s.track[i].dx),scale(s.track[i].dy));
    }
    const int n=std::max(0,std::min({(int)s.nSights,rows,dompres::DomainStore::MAXROWS}));
    for(int i=0;i<n;++i){const auto& row=s.sights[i];char key[20];contactKey(key,sizeof key,row.band,row.mac);
        char mac[18];macStr(mac,row.mac);
        st.addRow(key,row.ssid[0]?row.ssid:"<HIDDEN>",row.band,row.rssi,row.chan,mac);}
    st.page(n?1:0,n,s.totalSights);
}

// Mesh: v1's projection unchanged (the page, the nodes and their diagnostics are the Mesh screen's own; no theme setting
// changes what is projected). One function per screen, so the runner reads like the others.
inline void mesh(mshpres::MeshStore& st, const ui::State& s, const uiproj::Chrome& c) { uiproj::mesh(st, s, c); }

// Menu and Detail (stage 6a): v1's projections unchanged, as Mesh. Menu's label set (set.labels) is the scene's `plain`, which
// the labels.brand / labels.plain modes read; Detail's page and client offset stay v1's (nav.detailPage, State::clients, the
// device clamps the offset), and its text is formatted from this scene once per present (detr::detailText).
inline void menu(menpres::MenuStore& st, const ui::State& s, const uiproj::Chrome& c) { uiproj::menu(st, s, c); }
inline void detail(detpres::DetailStore& st, const ui::State& s, const uiproj::Chrome& c) { uiproj::detail(st, s, c); }

}  // namespace v2proj
