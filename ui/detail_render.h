// detail_render.h -- static DETAIL (one device) compositor + scene.
//
// Everything known about one device: identity, signature verdict, an RSSI
// history chart, and first/last-seen. RSSI history shows changes in observed
// signal strength; it does not establish direction or transmitter distance.
// Regions come from uieng::detail(W,H); the caller supplies the identity/
// signature strings pre-formatted and the raw RSSI history for the chart.
// Reuses subr:: chrome + domr::bandColor. Host + device compilable.
#pragma once
#include "scan_render.h"
#include "sub_render.h"
#include "domain_render.h"   // domr::bandColor (shared legend)
#include "layout_engine.h"
#include "palette.h"
#include "font5x7.h"
#include "canvas.h"
#include "model.h"           // ui::HIST_N (chart sample cap)
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace detr {

using scanr::Sink;
using scanr::GnssFix;
using scanr::Rec;

struct DetailScene {
    GnssFix  gps;
    int      nodes = 0;
    bool     hasCell = false; int battPct = 0;
    ui::PoiStatus poi = ui::PoiStatus::Ready;
    bool pmuOk = false, charging = false;
    ui::StorageState sd=ui::StorageState::Missing;
    bool bridgeOn = false;
    Rec      rec = Rec::Off;
    // the device (invalid -> the selection is gone; render "GONE")
    uint8_t page=0;
    ui::ClientList clients;
    const char* clientLines[ui::CLIENT_ROWS][3]={{"","",""},{"","",""}};
    const char* facts[7]={"","","","","","",""};
    bool     valid = false;
    bool located = false; int32_t lat7 = 0, lon7 = 0; int bestRssi = 0;
    const char* coordinates = "";
    const char* name = "";       // SSID, or "" for hidden
    const char* mac = "";        // "AA:BB:CC:DD:EE:FF"
    const char* bandChan = "";   // "2.4GHZ CH6" / "BLE"
    uint8_t  band = 0;           // for the chart ink
    int      rssi = 0;           // dBm
    const char* auth = "";       // "WPA2" / "OPEN" / "" (BLE)
    const char* cipher = ""; // Observed pairwise ciphers; not group cipher or negotiated security.
    bool     authOpen = false;   // open network -> amber
    const char* threat = "";     // threat name, "" if none
    uint8_t  conf = 0;           // 0 LOW 1 MED 2 HIGH
    const char* why = "";        // signature reason
    const char* firstSeen = "";  // "3H"
    const char* lastSeen = "";   // "45S"
    const int8_t* hist = nullptr; int histN = 0;   // RSSI samples (oldest..newest)
    uint8_t  theme = 0;
    uint32_t now = 0;
};

inline uint16_t confInk(uint8_t c) { return c >= 2 ? pal::RED : c == 1 ? pal::AMBER : pal::WITCH; }

// RSSI -> chart y within [top,bot] px rows, clamped to the -30..-95 dBm band.
inline int rssiToY(int rssi, int top, int h) {
    const int RT = -30, RB = -95;
    if (rssi > RT) rssi = RT; if (rssi < RB) rssi = RB;
    return top + h - 1 - (rssi - RB) * (h - 1) / (RT - RB);
}

// Detail's text, formatted once per present (as mshr::PageText) so every drawer reads the same strings. The arrays are the
// longest v1 strings: name 32 printable + NUL (or "<HIDDEN>"); addr "BSSID " + 19; band 15; rssi "-100 dBm"; page "3/3";
// auth "AUTH " + 111 (DetailStore's auth_[112]) + NUL; cipher "CIPHER " + 23; where0 "HEARD HERE / BEST -100 dBm" and where1
// the 39-char coordinates or the 29-char hint; seen "FIRST 7 AGO / LAST 7 AGO" (a 7-char age each); threat 32 + " / HIGH";
// why 32; fact 95 (DetailStore facts_[96]); client 79 (clientLines_[80]); cHead 29; cRange and cDrops under 40.
// Not clipped here: the drawer clips facts and client lines to its own width. Tones are v2theme::Tone indices (T_NEUTRAL 0,
// T_GOOD 1, T_WARN 2, T_OFF 3, T_ALERT 5): authOpen -> T_WARN, threat by confidence (HIGH alert, MED warn, LOW good), the
// queue-drop line T_WARN when anything dropped or was evicted, else T_OFF. An invalid scene (GONE) is all empty.
struct DetailText {
    char name[40], addr[32], band[16], rssi[12], page[6], auth[120], cipher[48], where0[48], where1[48],
         seen[48], threat[48], why[64], fact[7][96], cHead[40], cRange[40], cDrops[40], client[2][3][96];
    uint8_t authTone, cipherTone, threatTone, dropsTone;
};

inline void detailText(const DetailScene& sc, DetailText& t) {
    t = DetailText{};
    if (!sc.valid) return;
    const bool ble = sc.band == ui::BAND_BLE;
    const char* name = (sc.name && sc.name[0]) ? sc.name : "<HIDDEN>";
    snprintf(t.name, sizeof t.name, "%s", name);
    snprintf(t.addr, sizeof t.addr, "%s %s", ble ? "ADDR" : "BSSID", sc.mac ? sc.mac : "");
    snprintf(t.band, sizeof t.band, "%s", sc.bandChan ? sc.bandChan : "");
    snprintf(t.rssi, sizeof t.rssi, "%d dBm", sc.rssi);
    snprintf(t.page, sizeof t.page, "%u/%u", unsigned(sc.page + 1), ble ? 2u : 3u);
    // Observed authentication and pairwise cipher capabilities, one line each.
    for (int row = 0; row < 2; ++row) {
        const char* value = row ? sc.cipher : sc.auth;
        if (ble) value = "N/A (WIFI ONLY)";
        snprintf(row ? t.cipher : t.auth, row ? sizeof t.cipher : sizeof t.auth, "%s %s", row ? "CIPHER" : "AUTH", value && value[0] ? value : "NOT REPORTED");
    }
    t.authTone = t.cipherTone = sc.authOpen ? 2 : 0;
    if (sc.located) {
        snprintf(t.where0, sizeof t.where0, "HEARD HERE / BEST %d dBm", sc.bestRssi);
        snprintf(t.where1, sizeof t.where1, "%s", sc.coordinates ? sc.coordinates : "");
    } else {
        snprintf(t.where0, sizeof t.where0, "NO RECORDED LOCATION");
        snprintf(t.where1, sizeof t.where1, "GPS fix needed when observed.");
    }
    snprintf(t.seen, sizeof t.seen, "FIRST %s AGO / LAST %s AGO", sc.firstSeen ? sc.firstSeen : "?", sc.lastSeen ? sc.lastSeen : "?");
    if (sc.threat && sc.threat[0]) {
        snprintf(t.threat, sizeof t.threat, "%s / %s", sc.threat, sc.conf >= 2 ? "HIGH" : sc.conf == 1 ? "MED" : "LOW");
        snprintf(t.why, sizeof t.why, "%s", sc.why ? sc.why : "");
        t.threatTone = sc.conf >= 2 ? 5 : sc.conf == 1 ? 2 : 1;
    } else snprintf(t.threat, sizeof t.threat, "NO SIGNATURE MATCH");
    for (int row = 0; row < 7; ++row) snprintf(t.fact[row], sizeof t.fact[row], "%s", sc.facts[row] ? sc.facts[row] : "");
    const ui::ClientList& list = sc.clients;
    snprintf(t.cHead, sizeof t.cHead, "OBSERVED CLIENTS / LAST 5 MIN");
    snprintf(t.cRange, sizeof t.cRange, "%u-%u / %u OBSERVED", list.total ? list.offset + 1 : 0, list.offset + list.count, list.total);
    snprintf(t.cDrops, sizeof t.cDrops, "QDROP %lu / EVICT %lu", (unsigned long)list.drops, (unsigned long)list.evictions);
    t.dropsTone = (list.drops || list.evictions) ? 2 : 3;
    for (int i = 0; i < ui::CLIENT_ROWS && i < 2; ++i)
        for (int j = 0; j < 3; ++j) snprintf(t.client[i][j], sizeof t.client[i][j], "%s", sc.clientLines[i][j] ? sc.clientLines[i][j] : "");
}

// The RSSI history chart: filled bars, reference lines at -50 and -75, in rect ch. panel fills it, edge frames it and draws the
// reference lines, text inks NO HISTORY; the bars are the scene's band colour.
inline void drawChart(scanr::S& s, uieng::Rect ch, const DetailScene& sc, uint16_t panel, uint16_t edge, uint16_t text) {
    using scanr::box; using scanr::frame; using scanr::centered;
    const uint16_t bc = domr::bandColor(sc.band);
    scanr::panelFill(s, ch, panel);
    frame(s, ch.x, ch.y, ch.w, ch.h, edge);
    const int top = ch.y + 2, hgt = ch.h - 4;
    for (int k = 0; k < 2; k++) { const int ry = rssiToY(k ? -75 : -50, top, hgt);
        for (int x = ch.x + 2; x < ch.x + ch.w - 2; x += 3) scanr::pt(s, x, ry, edge); }
    if (sc.histN == 0 || !sc.hist) {
        centered(s, ch.x + ch.w / 2, ch.y + ch.h / 2 - 3, "NO HISTORY", 1, text);
    } else {
        const int span = ch.w - 6, step = (sc.histN > 1) ? span / (sc.histN - 1 > 0 ? sc.histN : 1) : span;
        const uint16_t fill = ui::Canvas::mix(pal::VOID, bc, 1, 3);
        for (int i = 0; i < sc.histN && i < ui::HIST_N; i++) {
            const int x = ch.x + 3 + (step ? i * step : 0);
            const int y = rssiToY(sc.hist[i], top, hgt);
            box(s, x, y, 1, (top + hgt - 1) - y, fill);
            scanr::pt(s, x, y, bc);
            if (i == sc.histN - 1) { scanr::pt(s, x, y, pal::BRIGHT); scanr::pt(s, x, y - 1, pal::BRIGHT); }
        }
    }
}

inline void composeStrip(scanr::S& s, int W, int H, const DetailScene& sc, const DetailText& t) {
    using scanr::box; using scanr::txt; using scanr::frame; using scanr::centered;
    const uieng::DetailLayout L = uieng::detail(W, H);
    // shared design-1 chrome (header + nav, no tab lit) + STOP/REC record control
    scanr::drawChrome(s, W, H, L.body, {sc.gps, sc.nodes, sc.hasCell, sc.battPct, sc.rec, sc.theme, sc.bridgeOn, sc.pmuOk, sc.charging, sc.poi, sc.sd}, -1);

    // BACK button (always present)
    box(s, L.back.x, L.back.y + 1, 44, 42, ui::Canvas::mix(pal::PANEL, pal::VOID, 1, 3));
    frame(s, L.back.x, L.back.y + 1, 44, 42, pal::EDGE_LIT);
    centered(s, L.back.x + 22, L.back.y + 15, "<", 2, pal::WITCH_HI);

    if (!sc.valid) {
        centered(s, L.body.x + L.body.w / 2, L.body.y + L.body.h / 2 - 3, "GONE", 1, pal::DIM);
        return;
    }

    frame(s,L.more.x,L.more.y,44,44,pal::EDGE_LIT);
    centered(s,L.more.x+22,L.more.y+12,"MORE",1,pal::WITCH_HI);
    centered(s,L.more.x+22,L.more.y+26,t.page,1,pal::TEXT);
    const uint16_t bc = domr::bandColor(sc.band);
    // Full 32-byte printable SSID: 2x when it fits, otherwise 1x, never truncated.
    const uieng::Rect hd = L.header;
    { scanr::RoleScope title(scanr::ROLE_TITLE);
    const int ns=scanr::fitScale(t.name,hd.w-8,2);
    txt(s,hd.x+4,hd.y+2,t.name,ns,pal::BRIGHT); }
    txt(s,hd.x+4,hd.y+20,t.addr,1,pal::TEXT);
    txt(s,hd.x+4,hd.y+33,t.band,1,bc);
    txt(s,hd.x+hd.w-4-scanr::textW(t.rssi,1),hd.y+33,t.rssi,1,pal::BRIGHT);

    if(sc.page==2 && sc.band!=ui::BAND_BLE){
        const auto c=uieng::detailClients(W,H);const auto& list=sc.clients;
        txt(s,c.heading.x+3,c.heading.y+2,t.cHead,1,pal::DIM);
        if(!list.available || !list.total){
            txt(s,c.rows[0].x+3,c.rows[0].y+3,list.available?"NONE OBSERVED ON THIS RADIO":"CLIENT CAPTURE UNAVAILABLE",1,pal::TEXT);
            txt(s,c.rows[0].x+3,c.rows[0].y+14,"Not a live association count.",1,pal::DIM);
        }
        for(int i=0;i<list.count && i<c.nRows;i++){
            const auto r=c.rows[i];const int step=W>=400?16:10;
            frame(s,r.x,r.y,r.w,r.h,pal::EDGE);
            for(int j=0;j<3;j++){
                char clipped[80];const int maxChars=std::min(79,(r.w-6)/6);
                snprintf(clipped,sizeof clipped,"%.*s",maxChars,t.client[i][j]);
                if(int(strlen(t.client[i][j]))>maxChars && maxChars>=3)memcpy(clipped+maxChars-3,"...",3);
                const char* line=clipped;
                txt(s,r.x+3,r.y+2+j*step,line,scanr::fitScale(line,r.w-6,W>=400?2:1),j==0?pal::BRIGHT:pal::TEXT);
            }
        }
        frame(s,c.prev.x,c.prev.y,c.prev.w,c.prev.h,pal::EDGE_LIT);centered(s,c.prev.x+22,c.prev.y+15,"<",2,pal::TEXT);
        frame(s,c.next.x,c.next.y,c.next.w,c.next.h,pal::EDGE_LIT);centered(s,c.next.x+22,c.next.y+15,">",2,pal::TEXT);
        centered(s,c.page.x+c.page.w/2,c.page.y+6,t.cRange,1,pal::TEXT);
        centered(s,c.page.x+c.page.w/2,c.page.y+20,t.cDrops,scanr::fitScale(t.cDrops,c.page.w,1),(list.drops||list.evictions)?pal::AMBER:pal::DIM);
        return;
    }
    const auto st=L.stats;
    const int scale=W>=400?2:1, step=W>=400?18:10;
    const int x=st.x+4, y=st.y+3;
    if(sc.page){
        for(int row=0;row<7;row++){
            const char* value=t.fact[row];
            char line[80];const int limit=std::max(0,std::min(79,(st.w-8)/6));
            snprintf(line,sizeof line,"%.*s",limit,value);
            if((int)strlen(value)>limit && limit>=3){line[limit-3]=line[limit-2]=line[limit-1]='.';}
            txt(s,x,y+row*step,line,scanr::fitScale(line,st.w-8,scale),row==0?pal::BRIGHT:pal::TEXT);
        }
    }else{
    // Each complete line is fitted independently; a mixed-mode network is not clipped.
    const uint16_t secInk=sc.authOpen?pal::AMBER:pal::TEXT;
    txt(s,x,y,t.auth,scanr::fitScale(t.auth,st.w-8,scale),secInk);
    txt(s,x,y+step,t.cipher,scanr::fitScale(t.cipher,st.w-8,scale),secInk);
    if(sc.located) {
        txt(s,x,y+2*step,t.where0,scanr::fitScale(t.where0,st.w-8,scale),pal::DIM);
        txt(s,x,y+3*step,t.where1,scanr::fitScale(t.where1,st.w-8,scale),pal::TEXT);
    } else {
        txt(s,x,y+2*step,t.where0,scale,pal::DIM);
        txt(s,x,y+3*step,t.where1,scanr::fitScale(t.where1,st.w-8,scale),pal::DIM);
    }
    txt(s,x,y+4*step,t.seen,scanr::fitScale(t.seen,st.w-8,scale),pal::TEXT);
    if(sc.threat && sc.threat[0]) {
        txt(s,x,y+5*step,t.threat,scanr::fitScale(t.threat,st.w-8,scale),confInk(sc.conf));
        txt(s,x,y+6*step,t.why,scanr::fitScale(t.why,st.w-8,scale),pal::DIM);
    } else txt(s,x,y+5*step,t.threat,scale,pal::DIM);

    }
    // RSSI history chart: filled bars, reference lines at -50 and -75
    drawChart(s, L.spark, sc, ui::Canvas::mix(pal::VOID, pal::PANEL, 1, 2), pal::EDGE, pal::DIM);

}

// Formats the text itself: for tests and one-off callers. A strip loop formats one DetailText and uses the overload above.
inline void composeStrip(scanr::S& s, int W, int H, const DetailScene& sc) {
    DetailText t; detailText(sc, t);
    composeStrip(s, W, H, sc, t);
}

class Compositor {
public:
    static constexpr int MAXW = 480, STRIP_H = 16, BUF_BYTES = MAXW * STRIP_H * 2;
    void renderRows(int W, int H, const DetailScene& sc, int y0, int y1, Sink& sink) {
        if (y0 < 0) y0 = 0; if (y1 > H) y1 = H;
        DetailText t; detailText(sc, t);   // once per call, not per strip
        for (int sy = y0; sy < y1; sy += STRIP_H) {
            const int sh = (sy + STRIP_H > y1) ? (y1 - sy) : STRIP_H;
            scanr::S s{ buf_, W, sy, sh }; composeStrip(s, W, H, sc, t); sink.strip(0, sy, W, sh, buf_);
        }
    }
    void renderFull(int W, int H, const DetailScene& sc, Sink& sink) { renderRows(W, H, sc, 0, H, sink); }
    void renderRegion(int W, int H, const DetailScene& sc, uieng::Rect r, Sink& sink) {
        renderRows(W, H, sc, (r.y / STRIP_H) * STRIP_H, r.y + r.h, sink);
    }
private:
    uint16_t buf_[MAXW * STRIP_H];
};

}  // namespace detr
