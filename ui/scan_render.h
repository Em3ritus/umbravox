// scan_render.h — static SCAN compositor through a small RGB565 strip buffer.
//
// Regions come from uieng::scan(W,H); colors come from the existing theme model
// (pal::, set by pal::setTheme) -- this adds a renderer, it does NOT touch
// theme-pack loading/authoring. The screen is painted as horizontal strips: each
// strip is composed COMPLETELY from scene state (background first, then every
// element clipped into it), then handed to a Sink once. No full framebuffer, no
// animation. Host and device compilable (no Arduino deps).
#pragma once
#include "storage_status.h"
#include "runes.h"
#include "sigil.h"
#include "model.h"
#include "poi_state.h"
#include "ring_gen.h"
#include "hepta_geometry.h"
#include "crew_art.h"
#include "layout_engine.h"
#include "palette.h"
#include "themepack.h"
#include "font5x7.h"
#include "fontpack.h"
#include "artpack.h"
#include "packassets.h"
#include "themelayout.h"
#include "gnss.h"
#include <algorithm>
#include <optional>
#include "canvas.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace scanr {

// Fully-composed RGB565 strip output. Device pushes to the panel; host collects.
struct Sink {
    virtual void strip(int x, int y, int w, int h, const uint16_t* px) = 0;
    virtual ~Sink() {}
};

// --- presentation inputs: caller-supplied scene data (no embedded fixtures) ---
enum class GpsState : uint8_t { Acquiring, Fresh, Stale };   // never render Stale as Fresh
enum class Rec : uint8_t { Off, On, NoCard, Saving, Incomplete };

struct GnssFix {                 // raw receiver state; projected to a label below
    bool     valid = false;      // a position has been fixed (ui::Gnss::Fix::valid)
    uint8_t  mode  = 0;          // GSA fix mode: 1=none, 2=2D, 3=3D (0=no GSA yet)
    int      sats  = 0;          // satellites used
    uint32_t ageMs = 0;          // ms since the fix landed (now - atMs)
};

struct FieldContact {            // a raw sighting (host/fixture convenience)
    const char* key;             // identity, for a stable SYNTHETIC bearing
    int         rssi;            // dBm
    int         band;            // 0=2.4GHz, 1=5GHz, 2=BLE
    uint32_t    lastSeen;        // ms; age = now - lastSeen
};

// What the compositor actually draws: a contact already reduced to its field
// placement. The device supplies the REAL on-dial bearing and distance from
// capture (no identity is invented); host fixtures derive one from a raw
// FieldContact via toBlip(). Pre-projected geometry, not a fabricated key.
struct FieldBlip {
    uint16_t bearing;            // 0..359 degrees on the field
    uint8_t  dist;               // 0..100; 0 = on top of us (centre), 100 = rim
    uint8_t  band;               // 0=2.4GHz, 1=5GHz, 2=BLE
    uint32_t lastSeen;           // ms; age = now - lastSeen
};

// The alert as the engine draws it. Copied by value into the scene (a few dozen bytes), filled by ui/project.h.
struct AlertScene {
    bool active = false;
    uint8_t threat = 0, conf = 0, style = 0;   // conf = ui::CONF_*, style = ui::AlertStyle (the muffin's chosen rite)
    uint16_t age = 0;                          // ms since this alert first appeared
    char label[20] = {0};                      // threat name ("DRONE")
    char name[24] = {0};                       // matched device
    char why[20] = {0};                        // supporting detail
};

// Texture and motion for the side panels of a wide (>= 400 px) panel: a sparkline in each count card and a peak-hold
// cap in the spectrum, plus a glint and a baseline pulse that move on a 500 ms tick of `now`. Opt-in (`on`): a scene
// that leaves it off, and every compact panel, draws exactly what it always did. The history lives in the engine
// (scanpres::FxTracker) and is copied into each snapshot, so a sliced redraw never sees it move.
static constexpr int      kSpark = 24;            // samples per card, one per kSparkTicks ticks (one per second)
static constexpr uint32_t kFxMs = 500;            // one animation tick
static constexpr int      kSparkTicks = 2;
struct Fx {
    bool on = false;
    uint8_t spark[3][kSpark] = {};                // new sightings per sample, oldest first
    uint8_t peak[21] = {};                        // peak-hold per spectrum channel, 0..100
};

// A looping clip drawn 2x inside the radar disc of a wide panel (replaces the picture there). 4-bit grey, two pixels
// per byte (high nibble first), row-major, `frames` frames back to back. The data is owned by the caller (flash).
struct RadarVideo { int w, h, frames, fps; const uint8_t* px; const uint8_t* pal = nullptr; };   // pal: 16 RGB565 LE, or null = grey levels in the theme's colours
inline int videoFrame(const RadarVideo& v, uint32_t now) { return int((uint64_t(now) * uint64_t(v.fps) / 1000u) % uint64_t(v.frames)); }

// One node as the Grimoire seal block lists it (the same fields the mesh page's rows carry).
struct SealNode { uint8_t id[3]; bool live; uint32_t ageS; };

struct ScanScene {
    bool bridgeOn = false;
    // status
    GnssFix  gps;                 // GNSS receiver state (projected by gpsLabel)
    int      nodes = 0;
    bool     hasCell = false; int battPct = 0;
    ui::PoiStatus poi = ui::PoiStatus::Ready;
    bool pmuOk = false, charging = false;
    ui::StorageState sd=ui::StorageState::Missing;
    Rec      rec = Rec::Off;
    // counts
    long     wifi = 0, g5 = 0, ble = 0;
    // hero
    const char* ch = "CH --"; const char* chBand = "2.4 GHz";
    const FieldBlip* blips = nullptr; int nBlips = 0;           // caller-owned, pre-projected
    const SealNode*  sealNodes = nullptr; int nSealNodes = 0;   // caller-owned; the seal block's node list
    const int*       channels = nullptr; int nChannels = 0;    // 0..100 each; kChannels entries
    uint32_t            now = 0;                                 // clock for contact age
    // theme
    uint8_t  theme = 0;          // pal::ThemeId; drives artwork selection
    bool animateSweep = false; // caller opt-in; static fixtures retain their exact pixels
    uint8_t sweep = 0;         // ui::Sweep id; only read when animateSweep (wide panels)
    AlertScene alert;          // takeover (wide panels only); a device with no alert leaves it inactive
    Fx fx;                     // side-panel texture and motion (wide panels only)
    const RadarVideo* video = nullptr;   // a clip in the radar disc (wide panels only)
    char find[34] = {};        // the newest find, ready to show ("2.4G ESP_3C71 -46 DBM"); findSeq grows with each new one
    uint32_t findSeq = 0;
};

// --- projections (pure, host-testable): scene data -> draw-ready values --------
static constexpr uint32_t kContactExpireMs = 60000;   // matches capture's unseen-drop

struct Marker { int dx, dy, band, sizePx; bool shown; };   // dx,dy relative to field centre
inline unsigned keyHash(const char* k) {                   // stable synthetic angle source
    unsigned h = 2166136261u; while (k && *k) h = (h ^ (unsigned char)*k++) * 16777619u; return h;
}
// Place a contact already reduced to polar form: a bearing (degrees) and a
// 0..100 distance (0 = on top of us -> field centre, 100 = rim). This is the
// one source of truth for field placement -- expiry, the band guard, the
// radius and the age fade. The device's capture field is already polar and
// feeds this directly; host/raw contacts are reduced to it by projectContact.
inline Marker placeMarker(int bearingDeg, int dist, int band, uint32_t ageMs, int fr) {
    Marker m{0, 0, band, 3, false};
    if (band < 0 || band > 2) return m;                    // invalid band -> rejected, not shown
    if (ageMs > kContactExpireMs) return m;                // expired -> not shown
    m.shown = true;
    if (dist < 0) dist = 0; else if (dist > 100) dist = 100;
    const int rr = fr * dist / 100;                        // 0=centre, 100=rim
    const int deg = bearingDeg % 360;                      // synthetic bearing, not geographic
    if (rr <= heptageom::R_MAX) {                          // fixed-point table, the double formula's very offsets (no FPU on the C5)
        heptageom::degree(deg < 0 ? -deg : deg, rr, m.dx, m.dy);
        if (deg < 0) m.dy = -m.dy;                         // cos is even, sin odd, and both truncations are symmetric
    } else {
        const double a = deg * 3.14159265 / 180.0;
        m.dx = (int)(rr * std::cos(a)); m.dy = (int)(rr * std::sin(a));
    }
    m.sizePx = ageMs < 20000u ? 4 : ageMs < 40000u ? 3 : 2;    // fade with age
    return m;
}
// Reduce a raw sighting to a drawable blip: a SYNTHETIC bearing from its key
// and a distance from its signal. The device does not use this -- it supplies
// the real on-dial bearing/distance from capture -- but host fixtures and the
// projection tests do.
inline FieldBlip toBlip(const FieldContact& c) {
    const int rssi = c.rssi < -90 ? -90 : (c.rssi > -30 ? -30 : c.rssi);
    return FieldBlip{ (uint16_t)(keyHash(c.key) % 360),
                      (uint8_t)((-(rssi + 30)) * 100 / 60),   // strong(-30)=0, weak(-90)=100
                      (uint8_t)c.band, c.lastSeen };
}
inline Marker projectContact(const FieldContact& c, uint32_t now, int fr) {
    if (c.band < 0 || c.band > 2) return Marker{0, 0, c.band, 3, false};   // guard before cast
    const FieldBlip b = toBlip(c);
    return placeMarker(b.bearing, b.dist, b.band, now - b.lastSeen, fr);
}
// Freshness mirrors ui::Gnss::fresh(now) exactly: a valid position no older than
// FRESH_MS (strict <). It does NOT depend on GSA mode -- a valid-but-aged
// position reads STALE, never ACQUIRING. Mode only chooses the label's
// dimensionality; a fresh fix with no GSA yet is shown without claiming one.
static constexpr uint32_t kGpsFreshMs = ui::Gnss::FRESH_MS;   // single source of truth
inline GpsState gpsState(const GnssFix& f) {
    if (!f.valid) return GpsState::Acquiring;             // no valid position
    return f.ageMs < kGpsFreshMs ? GpsState::Fresh : GpsState::Stale;   // strict 5s boundary
}
inline uint16_t gpsLabel(const GnssFix& f, char* buf, int n) {     // text -> buf, returns colour
    switch (gpsState(f)) {
        case GpsState::Fresh:                                      // dimensionality only when GSA says so
            if      (f.mode == 3) snprintf(buf,n,"3D %dSV",  f.sats);
            else if (f.mode == 2) snprintf(buf,n,"2D %dSV",  f.sats);
            else                  snprintf(buf,n,"FIX %dSV", f.sats);   // valid, dimension unknown
            return pal::GREEN;                                    // colour tracks freshness, not mode
        case GpsState::Stale:
            snprintf(buf,n,"STALE %us",(unsigned)(f.ageMs/1000));  return pal::AMBER;
        default:
            snprintf(buf,n,"ACQUIRING");                           return pal::DIM;
    }
}
inline uint16_t recLabel(const ScanScene& s, char* buf, int n) {
    switch (s.rec) {
        case Rec::On:     snprintf(buf,n,"STOP");   return pal::RED;
        case Rec::Incomplete: snprintf(buf,n,"RECORD"); return pal::AMBER;
        case Rec::Saving: snprintf(buf,n,"SAVING"); return pal::AMBER;
        case Rec::NoCard: snprintf(buf,n,"NO SD"); return pal::AMBER;
        default:          snprintf(buf,n,"RECORD");  return pal::DIM;
    }
}

// --- strip drawing (all coords global; writes clipped to the strip) -----------
// A strip surface: rows [y0,y0+h) of a W-wide frame. By default it is the full width. A column window
// [lo,hi) makes the buffer hold ONLY those columns (packed, stride hi-lo) while every primitive keeps
// using absolute frame coordinates, so the same drawing code redraws just one region of the screen.
struct S {
    uint16_t* px; int W, y0, h;
    int lo, hi, stride;
    S(uint16_t* p, int w, int y, int hh, int xlo = 0, int xhi = -1)
        : px(p), W(w), y0(y), h(hh), lo(xlo), hi(xhi < 0 ? w : xhi), stride(hi - lo) {}
};
inline void pt(S& s, int x, int y, uint16_t c) {
    if (x < s.lo || x >= s.hi || y < s.y0 || y >= s.y0 + s.h) return;
    s.px[(y - s.y0) * s.stride + (x - s.lo)] = c;
}
inline void box(S& s, int rx, int ry, int rw, int rh, uint16_t c) {
    int x0 = rx<s.lo?s.lo:rx, x1 = rx+rw>s.hi?s.hi:rx+rw;
    int y0 = ry<s.y0?s.y0:ry, y1 = (ry+rh>s.y0+s.h)?s.y0+s.h:ry+rh;
    for (int y=y0; y<y1; y++){ uint16_t* r=s.px+(y-s.y0)*s.stride; for (int x=x0;x<x1;x++) r[x-s.lo]=c; }
}
// --- text fonts ---------------------------------------------------------------
// Text is drawn in the built-in 5x7 unless a theme's pack font is active. The active font is the innermost
// FontScope's (a piece's own font, clipped to the piece), else the font of the current text role (set per
// screen from the theme's style block), else none. With no pack font every routine below is exactly the 5x7.
enum TextRole : uint8_t { ROLE_BODY, ROLE_TITLE, ROLE_NUMBERS, ROLE_N };
namespace textstate {
inline const fontpack::Font* roleFont[ROLE_N] = {};
inline TextRole role = ROLE_BODY;
inline const fontpack::Font* scopeFont = nullptr;
inline uieng::Rect clip{0, 0, 0x7FFF, 0x7FFF};
inline uint8_t scaleCap = 0;   // a piece style's scale: fitScale's upper bound while it is set
}
inline void setRoleFonts(const fontpack::Font* const fonts[ROLE_N]) {
    for (int i = 0; i < ROLE_N; ++i) textstate::roleFont[i] = fonts ? fonts[i] : nullptr;
}
// Back to the built-in 5x7, no clip, no scale cap. Every strip starts here, so nothing a theme's look set (font
// pointers into media the loader may since have replaced, a content-area clip) carries over to the next frame.
inline void resetText() {
    for (auto& f : textstate::roleFont) f = nullptr;
    textstate::role = ROLE_BODY;
    textstate::scopeFont = nullptr;
    textstate::clip = uieng::Rect{0, 0, 0x7FFF, 0x7FFF};
    textstate::scaleCap = 0;
}
inline const fontpack::Font* activeFont() {
    return textstate::scopeFont ? textstate::scopeFont : textstate::roleFont[textstate::role];
}
struct RoleScope {
    TextRole prev;
    explicit RoleScope(TextRole r) : prev(textstate::role) { textstate::role = r; }
    ~RoleScope() { textstate::role = prev; }
    RoleScope(const RoleScope&) = delete; RoleScope& operator=(const RoleScope&) = delete;
};
struct FontScope {
    const fontpack::Font* prevFont; uieng::Rect prevClip;
    FontScope(const fontpack::Font* f, uieng::Rect c) : prevFont(textstate::scopeFont), prevClip(textstate::clip) {
        if (f) textstate::scopeFont = f;
        textstate::clip = c;
    }
    ~FontScope() { textstate::scopeFont = prevFont; textstate::clip = prevClip; }
    FontScope(const FontScope&) = delete; FontScope& operator=(const FontScope&) = delete;
};
inline int lineH(int sc) { const fontpack::Font* f = activeFont(); return (f ? f->h : Font::H) * sc; }
inline int textW(const char* t, int sc) { const fontpack::Font* f = activeFont(); return f ? fontpack::width(*f, t, sc) : Font::width(t, sc); }
inline int charAdv(char c, int sc) { const fontpack::Font* f = activeFont(); return (f ? fontpack::advance(*f, c) : Font::ADV) * sc; }
inline int glyphW(char c, int sc) {
    const fontpack::Font* f = activeFont();
    if (!f) return Font::W * sc;
    const int a = fontpack::advance(*f, c);
    return (a > 1 ? a - 1 : a) * sc;
}
// c over d by k thirds (1, 2; 3 is c), for a version 2 font's edges.
inline uint16_t third(uint16_t d, uint16_t c, int k) {
    if (k >= 3) return c;
    const uint32_t a = (d | (uint32_t)d << 16) & 0x07E0F81Fu, b = (c | (uint32_t)c << 16) & 0x07E0F81Fu;
    const uint32_t m = ((a * (32 - k * 11) + b * (k * 11)) >> 5) & 0x07E0F81Fu;
    return (uint16_t)(m | m >> 16);
}
// Pack-font text: proportional glyphs at integer scale, clipped to textstate::clip and to the strip.
inline void txtPack(S& s, const fontpack::Font& f, int gx, int gy, const char* t, int sc, uint16_t fg) {
    const uieng::Rect& c = textstate::clip;
    const int cy0 = std::max({gy, c.y, s.y0}), cy1 = std::min({gy + f.h * sc, c.y + c.h, s.y0 + s.h});
    if (cy0 >= cy1) return;
    const int cx0 = std::max(c.x, s.lo), cx1 = std::min(c.x + c.w, s.hi);
    if (cx0 >= cx1) return;
    int x = gx;
    for (int i = 0; t[i] && x < cx1; ++i) {
        const int adv = fontpack::advance(f, t[i]);
        if (x + adv * sc > cx0) {
            for (int y = cy0; y < cy1; ++y) {
                const int ry = (y - gy) / sc;
                uint16_t* row = s.px + (y - s.y0) * s.stride;
                for (int px = 0; px < adv; ++px) {
                    const int lv = fontpack::level(f, t[i], px, ry);
                    if (!lv) continue;
                    const int x0 = std::max(x + px * sc, cx0), x1 = std::min(x + px * sc + sc, cx1);
                    for (int xx = x0; xx < x1; ++xx) row[xx - s.lo] = lv == 3 ? fg : third(row[xx - s.lo], fg, lv);
                }
            }
        }
        x += adv * sc;
    }
}
inline void txt(S& s, int gx, int gy, const char* t, int sc, uint16_t fg) {
    if (const fontpack::Font* f = activeFont()) { txtPack(s, *f, gx, gy, t, sc, fg); return; }
    if (gy >= s.y0+s.h || gy+Font::H*sc <= s.y0) return;
    if (s.lo > 0 || s.hi < s.W) { int n = 0; while (t[n]) n++; if (gx >= s.hi || gx + n*Font::ADV*sc <= s.lo) return; }   // a window skips whole labels
    for (int i=0;t[i];i++) for (int ry=0;ry<Font::H;ry++){ uint8_t b=Font::row(t[i],ry);
        for (int cx=0;cx<Font::W;cx++){ if(!(b&(0x10>>cx))) continue;
            for (int ky=0;ky<sc;ky++) for (int kx=0;kx<sc;kx++)
                pt(s, gx+i*Font::ADV*sc+cx*sc+kx, gy+ry*sc+ky, fg); } }
}
inline void line(S& s, int x0,int y0,int x1,int y1, uint16_t c) {
    int dx=std::abs(x1-x0), dy=-std::abs(y1-y0), sx=x0<x1?1:-1, sy=y0<y1?1:-1, e=dx+dy;
    for(;;){ pt(s,x0,y0,c); if(x0==x1&&y0==y1) break; int e2=2*e;
             if(e2>=dy){e+=dy;x0+=sx;} if(e2<=dx){e+=dx;y0+=sy;} }
}
// A count for a tile: the full number up to 99,999, then 106K, 1.2M (never wider than 5 glyphs).
inline void fmtCount(long v, char* out, int n) {
    if (v < 0) v = 0;
    if (v < 100000) snprintf(out, n, "%ld", v);
    else if (v < 1000000) snprintf(out, n, "%ldK", v / 1000);
    else { const long t = v / 100000; snprintf(out, n, "%ld.%ldM", t / 10, t % 10); }
}
inline int  fitScale(const char* t, int maxW, int hi) {         // largest scale <= hi that fits
    if (textstate::scaleCap) hi = textstate::scaleCap;
    for (int s=hi; s>1; --s) if (textW(t,s) <= maxW) return s; return 1;
}
inline void centered(S& s, int cx, int gy, const char* t, int sc, uint16_t c) {
    txt(s, cx - textW(t,sc)/2, gy, t, sc, c);
}

// --- field artwork (follows the theme's selection) ----------------------------
inline void disc(S& s, int cx, int cy, int r, uint16_t c) {
    for (int y=std::max(cy-r,s.y0);y<=std::min(cy+r,s.y0+s.h-1);y++) for (int x=cx-r;x<=cx+r;x++)
        if ((x-cx)*(x-cx)+(y-cy)*(y-cy) <= r*r) pt(s,x,y,c);
}
inline void frame(S& s, int x, int y, int w, int h, uint16_t c) {
    box(s,x,y,w,1,c); box(s,x,y+h-1,w,1,c); box(s,x,y,1,h,c); box(s,x+w-1,y,1,h,c);
}
// The ring and star points come from fixed-point tables (hepta_geometry.h) that give the double formula's very pixels:
// the C5 has no FPU, and 158 emulated cos/sin calls per strip cost a built-in theme's alert ~75 ms a frame.
// A radius past the tables (none on a 480 px panel) keeps the double formula.
inline void heptaInto(S& s, int cx, int cy, int r, uint16_t ring, uint16_t star) {
    const bool tab = r >= -heptageom::R_MAX && r <= heptageom::R_MAX;
    for (int k=0;k<heptageom::RING_N;k++){
        int dx, dy;
        if (tab) heptageom::ring(k, r, dx, dy);
        else { const double t=(k*5)*3.14159265/180.0; dx=(int)(r*std::cos(t)); dy=(int)(r*std::sin(t)); }
        pt(s, cx+dx, cy+dy, ring);
    }
    int vx[7], vy[7];
    for (int i=0;i<7;i++){
        int dx, dy;
        if (tab) heptageom::vertex(i, r, dx, dy);
        else { const double t=(-90.0+i*360.0/7)*3.14159265/180.0; dx=(int)(r*std::cos(t)); dy=(int)(r*std::sin(t)); }
        vx[i]=cx+dx; vy[i]=cy+dy;
    }
    int k=0; for (int n=0;n<7;n++){ int nk=(k+3)%7; line(s,vx[k],vy[k],vx[nk],vy[nk],star); k=nk; }
}
// Procedural badge: no bitmap or heap allocation.
inline void diamondInto(S& s,int cx,int cy,int r,uint16_t color){
    line(s,cx,cy-r,cx+r,cy,color);line(s,cx+r,cy,cx,cy+r,color);
    line(s,cx,cy+r,cx-r,cy,color);line(s,cx-r,cy,cx,cy-r,color);
}
// --- integer trigonometry (the C5 has no FPU) ---------------------------------
// Angles are 1/1024 turn; results are x1024. Built at compile time, 2 KB of flash, no runtime cost.
struct SinTab {
    int16_t v[1024];
    constexpr SinTab() : v() {
        for (int i = 0; i < 1024; i++) {
            double x = i * 6.283185307179586 / 1024;
            if (x > 3.141592653589793) x -= 6.283185307179586;
            if (x > 1.5707963267948966) x = 3.141592653589793 - x; else if (x < -1.5707963267948966) x = -3.141592653589793 - x;
            const double x2 = x * x; double term = x, sum = x;
            for (int n = 1; n <= 7; n++) { term *= -x2 / ((2 * n) * (2 * n + 1)); sum += term; }
            const double r = sum * 1024; v[i] = (int16_t)(r >= 0 ? r + 0.5 : r - 0.5);
        }
    }
};
inline constexpr SinTab kSinTab{};
inline int isin(int a) { return kSinTab.v[a & 1023]; }
inline int icos(int a) { return kSinTab.v[(a + 256) & 1023]; }

// --- sweep geometry -----------------------------------------------------------
// The head angle is continuous (1/1024 turn, 0 = up, clockwise) and driven by the
// millisecond clock, so the sweep moves as smoothly as frames arrive. The tail is
// a 90-degree wedge behind the head whose brightness falls off with angular
// distance. Integer cross-products only inside the strip: no atan2, sqrt,
// allocations or framebuffer-sized scratch per pixel.
static constexpr uint32_t kSweepPeriodMs = 3000;
static constexpr int      kTailLevels    = 32;
inline uint16_t sweepAngle(uint32_t now) { return (uint16_t)((now % kSweepPeriodMs) * 1024u / kSweepPeriodMs); }
struct SweepDir { int lx, ly, tx, ty; };   // head and tail-end directions, x1024
inline SweepDir sweepDir(uint16_t a) {
    if (a < 1024) { const heptageom::Dir16 d = heptageom::kSweep[a]; return { d.c, d.s, d.s, -d.c }; }   // every head angle sweepAngle gives
    const double t = a * 2.0 * 3.14159265358979 / 1024.0 - 3.14159265358979 / 2.0;
    return { int(std::cos(t) * 1024), int(std::sin(t) * 1024), int(std::sin(t) * 1024), int(-std::cos(t) * 1024) };
}
// 0 = outside the tail, else 1..levels (levels = at the head).
inline int trailLevel(const SweepDir& d, int dx, int dy, int levels) {
    const int c0 = d.tx * dy - d.ty * dx, c1 = dx * d.ly - dy * d.lx;
    if (c0 < 0 || c1 < 0 || c0 + c1 <= 0) return 0;
    const int f = c0 * 1024 / (c0 + c1);                              // 0 at the tail end, 1024 at the head (32-bit: the C5 has no 64-bit divide)
    return 1 + ((f * f >> 10) * (levels - 1) >> 10);                  // quadratic: bright head, long soft tail
}
// Bounding box (relative to the centre) of the tail wedge and needle: the centre, both edge tips and any
// compass point the arc passes through.
inline void wedgeBox(const SweepDir& d, int r, int& bx0, int& by0, int& bx1, int& by1) {
    bx0 = by0 = bx1 = by1 = 0;
    auto grow = [&](int x, int y) { if (x < bx0) bx0 = x; if (x > bx1) bx1 = x; if (y < by0) by0 = y; if (y > by1) by1 = y; };
    grow(r * d.lx / 1024, r * d.ly / 1024); grow(r * d.tx / 1024, r * d.ty / 1024);
    static const int card[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    for (const auto& c : card) if (trailLevel(d, c[0] * r, c[1] * r, 2)) grow(c[0] * r, c[1] * r);
}
// Every pixel the sweep (tail + needle) can touch at this head angle, in frame coordinates.
inline uieng::Rect sweepBounds(int cx, int cy, int r, uint16_t angle) {
    int bx0, by0, bx1, by1; wedgeBox(sweepDir(angle), r, bx0, by0, bx1, by1);
    return { cx + bx0 - 8, cy + by0 - 8, bx1 - bx0 + 17, by1 - by0 + 17 };   // 8 px margin: a flaring contact's halo
}
// --- runic ring (wide panel) ---------------------------------------------------
// Sixteen glyphs on a ring between the middle and outer rings, starting straight up and going clockwise.
// Dim until the sweep has just passed them, then they light up with it.
static constexpr int kRunes = 16;
inline int runeRingRadius(int r) { return r * 5 / 6; }                       // 102 -> 85
// What rides the ring between the middle and outer rings. CVLT keeps it clear for the goat-face seal, the cosmic
// muffin gets stars to match its galaxy, every other theme keeps the runes.
enum RingKind : uint8_t { RING_RUNES, RING_NONE, RING_STARS };
inline RingKind ringKind(uint8_t theme) {
    return theme == pal::TH_BAPH0MAU5 ? RING_NONE : theme == pal::TH_COSMICMUFFIN ? RING_STARS : RING_RUNES;
}
inline void runePos(int k, int R, int& x, int& y) {
    static const int16_t sn[16] = {0, 392, 724, 946, 1024, 946, 724, 392, 0, -392, -724, -946, -1024, -946, -724, -392};
    auto rnd = [](int v) { return (v >= 0 ? v + 512 : v - 512) / 1024; };
    x = rnd(R * sn[k & 15]);
    y = -rnd(R * sn[(k + 4) & 15]);
}
// Live (animated) contact look: larger than the static marker, and lit by the sweep. `flare` is the tail
// level over the contact (1..kTailLevels while the sweep has just passed it, 0 otherwise).
struct BlipLook { int size; int flare; };
inline BlipLook blipLook(const Marker& m, const SweepDir& d, int W) {
    return { m.sizePx + (W >= 400 ? 2 : 1), trailLevel(d, m.dx, m.dy, kTailLevels) };
}
// blend=true tints whatever is already there (a picture dial) instead of painting the dark fade over it.
inline void radarTrailDir(S& s, int cx, int cy, int r, const SweepDir& d, bool blend) {
    if (r < 1 || cy + r < s.y0 || cy - r >= s.y0 + s.h) return;
    uint16_t fade[kTailLevels + 1]; fade[0] = pal::VOID;
    for (int k = 1; k <= kTailLevels; k++) fade[k] = ui::Canvas::mix(pal::VOID, pal::SWEEP, k, kTailLevels + 8);
    // The wedge covers about a quarter of the circle: scan only its bounding box, not the whole disc.
    int bx0, by0, bx1, by1; wedgeBox(d, r, bx0, by0, bx1, by1);
    // Per row, solve the two linear edge inequalities for the exact span of dx (instead of testing every pixel
    // of the box). The span is widened by a pixel and every pixel is still checked with trailLevel, so the
    // result is identical to scanning the whole box.
    auto floorDiv = [](int n, int d) { int q = n / d; return (n % d != 0 && ((n < 0) != (d < 0))) ? q - 1 : q; };
    auto ceilDiv  = [&](int n, int d) { return -floorDiv(-n, d); };
    const int ya = std::max(cy + by0 - 2, s.y0), yb = std::min(cy + by1 + 2, std::min(cy + r, s.y0 + s.h - 1));
    const int xa = std::max(s.lo, std::max(cx - r, cx + bx0 - 2)), xb = std::min(s.hi - 1, std::min(cx + r, cx + bx1 + 2));
    for (int y = ya; y <= yb; y++) {
        const int dy = y - cy;
        int lo = xa - cx, hi = xb - cx;                       // dx range still to cover
        const int a0 = -d.ty, b0 = d.tx * dy;                 // c0 = a0*dx + b0 >= 0
        const int a1 = d.ly,  b1 = -d.lx * dy;                // c1 = a1*dx + b1 >= 0
        bool empty = false;
        for (int e = 0; e < 2; e++) {
            const int a = e ? a1 : a0, b = e ? b1 : b0;
            if (a == 0) { if (b < 0) empty = true; }
            else if (a > 0) lo = std::max(lo, ceilDiv(-b, a) - 1);
            else            hi = std::min(hi, floorDiv(-b, a) + 1);
        }
        if (empty) continue;
        for (int dx = lo; dx <= hi; dx++) {
            if (dx * dx + dy * dy > r * r) continue;
            const int lv = trailLevel(d, dx, dy, kTailLevels);
            if (!lv) continue;
            if (!blend) pt(s, cx + dx, y, fade[lv]);
            else { auto& dst = s.px[(y - s.y0) * s.stride + (cx + dx - s.lo)]; dst = ui::Canvas::mix(dst, pal::SWEEP, lv, kTailLevels + 8); }
        }
    }
}
// Wedge from integer trig: head at `head` (1/1024 turn, 0 = up, clockwise), tail `span` units behind it.
inline SweepDir sweepDirInt(int head, int span) { return { isin(head), -icos(head), isin(head - span), -icos(head - span) }; }
inline void radarTrail(S& s, int cx, int cy, int r, uint16_t angle, bool blend=false) { radarTrailDir(s, cx, cy, r, sweepDir(angle), blend); }
// The needle: a 3-line (2 px) head drawn AFTER the artwork, so it shows over any emblem, seal or star.
inline void radarNeedle(S& s, int cx, int cy, int r, uint16_t angle) {
    if (r < 1 || cy + r < s.y0 || cy - r >= s.y0 + s.h) return;
    const SweepDir d = sweepDir(angle);
    const int ex = cx + r * d.lx / 1024, ey = cy + r * d.ly / 1024;
    line(s, cx, cy, ex, ey, pal::SWEEP_HI);
    line(s, cx + 1, cy, ex + 1, ey, pal::SWEEP_HI);
    line(s, cx, cy + 1, ex, ey + 1, pal::SWEEP_HI);
}

// Integer square root (the C5 has no FPU).
inline int isqrt(int v) {                        // floor(sqrt(v)), bitwise: at most 15 steps, no division
    if (v <= 0) return 0;
    unsigned x = unsigned(v), r = 0, bit = 1u << 30;
    while (bit > x) bit >>= 2;
    while (bit) { if (x >= r + bit) { x -= r + bit; r = (r >> 1) + bit; } else r >>= 1; bit >>= 2; }
    return int(r);
}
// --- pack art (.art, artpack.h): placed at its exact size, never scaled -------------------------------
// Host tests only (no RAM on the device): artBlits counts artInto calls; coverEnabled false draws every layer
// (firstLayer always 0), so a test can compare skipping against drawing everything.
#if defined(ARDUINO)
inline void countArtBlit() {}
inline bool coverOn() { return true; }
#else
inline uint32_t& artBlits() { static uint32_t n = 0; return n; }
inline bool& coverEnabled() { static bool on = true; return on; }
inline void countArtBlit() { ++artBlits(); }
inline bool coverOn() { return coverEnabled(); }
#endif
// One frame of `a` with its top-left at (x,y); index 0 is skipped when the art is transparent.
inline void artInto(S& s, const artpack::Art& a, int x, int y, uint16_t frame) {
    countArtBlit();
    if (!a.px || a.w == 0) return;
    if (frame >= a.frames) frame = 0;
    const int y0 = std::max(y, s.y0), y1 = std::min(y + (int)a.h, s.y0 + s.h);
    const int x0 = std::max(x, s.lo), x1 = std::min(x + (int)a.w, s.hi);
    if (x1 <= x0) return;
    for (int yy = y0; yy < y1; ++yy)
        artpack::blitRun(a, frame, x0 - x, yy - y, x1 - x0, s.px + (yy - s.y0) * s.stride + (x0 - s.lo));
}
// Nine-slice: frame 0 of `a` stretched over `r` by repeating (not scaling) its edges and centre. slice = l,t,r,b.
inline int nineSrc(int d, int dn, int sn, int lo, int hi) {   // destination offset -> source offset on one axis
    if (d < lo) return d < sn ? d : sn - 1;
    if (d >= dn - hi) { const int v = sn - (dn - d); return v < 0 ? 0 : v; }
    const int mid = sn - lo - hi;
    return mid > 0 ? lo + (d - lo) % mid : (lo < sn ? lo : sn - 1);
}
inline void nineInto(S& s, const artpack::Art& a, uieng::Rect r, const uint8_t slice[4]) {
    if (!a.px || a.w == 0 || r.w <= 0 || r.h <= 0) return;
    const int y0 = std::max(r.y, s.y0), y1 = std::min(r.y + r.h, s.y0 + s.h);
    const int x0 = std::max(r.x, s.lo), x1 = std::min(r.x + r.w, s.hi);
    if (x1 <= x0) return;
    // Borders that fit (mid > 0, left + right <= the rect's width): each row is up to three kinds of run where the
    // source column steps by one -- the left border, the repeated middle (split where it wraps), the right border.
    const int L = slice[0], R = slice[2], mid = (int)a.w - L - R;
    const bool runs = mid > 0 && L + R <= r.w;
    for (int yy = y0; yy < y1; ++yy) {
        const int sy = nineSrc(yy - r.y, r.h, a.h, slice[1], slice[3]);
        uint16_t* row = s.px + (yy - s.y0) * s.stride;
        if (runs) {
            for (int d = x0 - r.x, d1 = x1 - r.x; d < d1;) {
                int sx, n;
                if (d < L)              { sx = d;                      n = std::min(d1, L) - d; }
                else if (d < r.w - R)   { sx = L + (d - L) % mid;      n = std::min(std::min(d1, r.w - R) - d, L + mid - sx); }
                else                    { sx = (int)a.w - (r.w - d);   n = d1 - d; }
                artpack::blitRun(a, 0, sx, sy, n, row + (r.x + d - s.lo));
                d += n;
            }
            continue;
        }
        for (int xx = x0; xx < x1; ++xx) {
            const int sx = nineSrc(xx - r.x, r.w, a.w, slice[0], slice[2]);
            const uint8_t ix = artpack::index(a, 0, sx, sy);
            if (ix == 0 && a.transparent) continue;
            row[xx - s.lo] = a.pal[ix];
        }
    }
}

inline void emblemInto(S& s, const themepack::Emblem& e, int cx, int cy, int r, bool transparentBlack=false, int opacity=100, bool circular=true, bool smooth=false) {   // same mask/scale as motif::drawEmblem
    if (r<=0 || !e.w || !e.h || !e.px || !e.ncol || e.ncol>16) return;
    if (cx + r < s.lo || cx - r >= s.hi) return;      // outside the column window
    const int d=2*r;
    uint16_t colors[16];for(int i=0;i<e.ncol;i++)colors[i]=ui::Canvas::mix(pal::VOID,e.pal[i],opacity,100);
    const bool area = smooth && d<e.w;                 // four-sample path, only the small badge
    // Source column for every destination column: once per call instead of two divisions per pixel.
    static constexpr int kMaxD = 256;
    int16_t sxTab[kMaxD + 1];
    const bool tab = !area && d <= kMaxD;
    if (tab) for (int i=0;i<=d;i++){ int sx=i*e.w/d; sxTab[i]=(int16_t)(sx>=e.w?e.w-1:sx); }
    for (int y=std::max(cy-r,s.y0);y<=std::min(cy+r,s.y0+s.h-1);y++){ const int dy=y-cy;
        const int hw = circular ? isqrt(r*r-dy*dy) : r;                    // same pixels as dx*dx+dy*dy<=r*r
        const int xa = std::max(cx-hw, s.lo), xb = std::min(cx+hw, s.hi-1);  // only the columns this strip holds
        int sy=(y-(cy-r))*e.h/d; if(sy<0)sy=0; else if(sy>=e.h)sy=e.h-1;
        uint16_t* row = s.px + (y-s.y0)*s.stride - s.lo;
        for (int x=xa;x<=xb;x++){
            if(area){
                // Four area samples per destination pixel; only the small badge,
                // never the radar/labels. Transparent samples use the background.
                uint16_t samples[4];int n=0;bool visible=false;
                for(int oy:{1,3})for(int ox:{1,3}){
                    const int ax=std::min(int(e.w)-1,((x-cx+r)*4+ox)*e.w/(d*4));
                    const int ay=std::min(int(e.h)-1,((y-cy+r)*4+oy)*e.h/(d*4));
                    const int index=themepack::pixel(e,ay*e.w+ax);
                    visible|=bool(e.pal[index]);
                    samples[n++]=transparentBlack && !e.pal[index]?pal::VOID:colors[index];
                }
                if(!transparentBlack || visible)pt(s,x,y,ui::Canvas::mix(
                    ui::Canvas::mix(samples[0],samples[1],1,2),
                    ui::Canvas::mix(samples[2],samples[3],1,2),1,2));
            }else{
                int sx = tab ? sxTab[x-(cx-r)] : (x-(cx-r))*e.w/d;
                if(sx<0)sx=0; else if(sx>=e.w)sx=e.w-1;
                const int index=themepack::pixel(e,sy*e.w+sx);
                if(!transparentBlack || e.pal[index])row[x]=colors[index];
            } } }
}
// Precomputed artwork: clipped spans, no heap use and no trigonometry.
inline void crewArt(S& s,int cx,int cy,int radius,int style,int opacity=100){
    const bool small=radius<=39; // never enlarge the 39px source when the 85px asset is available
    const crewart::Span* runs=nullptr;const uint16_t* colors=nullptr;size_t count=0;
    if(style==0 && small){runs=crewart::mascot39;colors=crewart::mascot39Colors;count=sizeof crewart::mascot39/sizeof(*runs);}
    else if(style==0){runs=crewart::mascot85;colors=crewart::mascot85Colors;count=sizeof crewart::mascot85/sizeof(*runs);}
    else if(style==1 && small){runs=crewart::cvlt39;colors=crewart::cvlt39Colors;count=sizeof crewart::cvlt39/sizeof(*runs);}
    else if(style==1){runs=crewart::cvlt85;colors=crewart::cvlt85Colors;count=sizeof crewart::cvlt85/sizeof(*runs);}
    else if(style==2 && small){runs=crewart::orbit39;colors=crewart::orbit39Colors;count=sizeof crewart::orbit39/sizeof(*runs);}
    else if(style==2){runs=crewart::orbit85;colors=crewart::orbit85Colors;count=sizeof crewart::orbit85/sizeof(*runs);}
    else if(style==3 && small){runs=crewart::sigil39;colors=crewart::sigil39Colors;count=sizeof crewart::sigil39/sizeof(*runs);}
    else if(style==3){runs=crewart::sigil85;colors=crewart::sigil85Colors;count=sizeof crewart::sigil85/sizeof(*runs);}
    // Native 55px artwork avoids shrinking away one-pixel orbit/sigil strokes.
    if(radius==55){
      switch(style){
        case 0:runs=crewart::mascot55;colors=crewart::mascot55Colors;count=sizeof crewart::mascot55/sizeof(*runs);break;
        case 1:runs=crewart::cvlt55;colors=crewart::cvlt55Colors;count=sizeof crewart::cvlt55/sizeof(*runs);break;
        case 2:runs=crewart::orbit55;colors=crewart::orbit55Colors;count=sizeof crewart::orbit55/sizeof(*runs);break;
        case 3:runs=crewart::sigil55;colors=crewart::sigil55Colors;count=sizeof crewart::sigil55/sizeof(*runs);break;
      }
    }
    if(!runs)return;
    const int base=radius==55?55:small?39:85;
    for(size_t i=0;i<count;i++){
      const auto& a=runs[i];
      // Map row edges, not only row origins. This fills enlarged rows and
      // samples a single source row on reduction, instead of stacking rows.
      const int y=cy-radius+(a.y+base)*radius/base;
      const int endY=cy-radius+(a.y+base+1)*radius/base;
      if(endY<=s.y0 || endY<=y)continue;
      if(y>=s.y0+s.h)break;
      const int x=cx-radius+(a.x+base)*radius/base;
      const int end=cx-radius+(a.x+base+a.n())*radius/base;
      if(end>x)box(s,x,y,end-x,endY-y,opacity==100?colors[a.c()]:ui::Canvas::mix(pal::VOID,colors[a.c()],opacity,100));
    }
}
// The CVLT seal: the same 4-bit bitmap the CYD blits (ui/sigil.h), read in chalk and scaled to a destination
// diameter with nearest-neighbour steps. One box per run of equal levels; only the strip's column window is walked.
inline void bitmapInto(S& s, int cx, int cy, int clipR, const uint8_t* bm, int bw, int bh) {
    static constexpr int kMaxD = 256;
    const int D = 2 * clipR;
    if (D <= 0 || D > kMaxD) return;
    uint16_t ink[16];
    for (int lv = 1; lv < 16; lv++) {
        auto ramp = [](int l) { const int p = l * 3, i = p / 15, f = p % 15;
            return i >= 3 ? pal::RAMP[3] : ui::Canvas::mix(pal::RAMP[i], pal::RAMP[i + 1], f, 15); };
        ink[lv] = ui::Canvas::mix(ramp(lv), ramp(lv < 13 ? lv + 2 : 15), 118, 255);       // the CYD's resting heartbeat lift
    }
    int16_t sxTab[kMaxD + 1];                           // D + 1 entries: the middle row reaches x0 + D
    for (int i = 0; i <= D; i++) sxTab[i] = (int16_t)std::min(bw - 1, i * bw / D);
    const int x0 = cx - clipR, y0 = cy - clipR;
    for (int y = std::max(y0, s.y0); y <= std::min(y0 + D - 1, s.y0 + s.h - 1); y++) {
        const int dy = y - cy; if (dy * dy >= clipR * clipR) continue;
        const int hw = isqrt(clipR * clipR - dy * dy);
        const int xa = std::max(cx - hw, s.lo), xb = std::min(cx + hw, s.hi - 1);
        const int sy = (y - y0) * bh / D;
        auto level = [&](int x) { const int k = sy * bw + sxTab[x - x0]; return (bm[k >> 1] >> (4 - 4 * (k & 1))) & 15; };
        for (int x = xa; x <= xb;) {
            const int lv = level(x); int n = 1;
            while (x + n <= xb && level(x + n) == lv) n++;
            if (lv) box(s, x, y, n, 1, ink[lv]);
            x += n;
        }
    }
}
// --- live sweep styles (wide panel) --------------------------------------------
// The CYD's search styles, redrawn for the engine: integer trig only, every pixel kept inside the radar disc
// and blended over whatever is already there (the artwork shows through), clocked in milliseconds. GAZE needs the
// seal's eyes and falls back to the radar sweep.
inline uint8_t liveStyle(uint8_t sweep, int W) {
    return (W >= 400 && sweep >= ui::SW_PULSE && sweep != ui::SW_GAZE && sweep < ui::SW_COUNT) ? sweep : uint8_t(ui::SW_RADAR);
}
inline int phase(uint32_t now, uint32_t period) { return int((now % period) * 1024u / period); }   // 0..1023 turn
static constexpr uint32_t kPulseMs = 2900, kStarMs = 5000, kOrbitMs = 1905, kCometMs = 1750, kGalaxyMs = 3490,
                          kAuroraMs = 2094, kStarfallMs = 1333, kTwinkleMs = 698;
inline int pulseHead(uint32_t now, int fr) { const int span = fr - 3; return 2 + int((now % kPulseMs) * uint32_t(span) / kPulseMs); }

struct Pen { S& s; int cx, cy, R; };
inline void penPx(Pen& p, int x, int y, uint16_t col, int lum) {
    if (x < p.s.lo || x >= p.s.hi || y < p.s.y0 || y >= p.s.y0 + p.s.h) return;
    const int dx = x - p.cx, dy = y - p.cy; if (dx * dx + dy * dy > p.R * p.R) return;
    uint16_t& d = p.s.px[(y - p.s.y0) * p.s.stride + (x - p.s.lo)];
    d = ui::Canvas::mix(d, col, lum, 255);
}
inline void penLine(Pen& p, int x0, int y0, int x1, int y1, uint16_t col, int lum, bool thick) {
    if ((y0 < p.s.y0 && y1 < p.s.y0) || (y0 >= p.s.y0 + p.s.h && y1 >= p.s.y0 + p.s.h)) return;
    const int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0;
    const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1; const bool flat = dx >= -dy;
    int err = dx + dy;
    for (;;) {
        penPx(p, x0, y0, col, lum);
        if (thick) { if (flat) penPx(p, x0, y0 + 1, col, lum); else penPx(p, x0 + 1, y0, col, lum); }
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
// Midpoint circle; dot > 0 draws only the first `dot` of every 4 steps (a dotted ring).
inline void penRing(Pen& p, int cx, int cy, int r, uint16_t col, int lum, int dot = 0) {
    if (r < 1 || cy + r < p.s.y0 || cy - r >= p.s.y0 + p.s.h) return;
    int x = r, y = 0, e = 1 - r, k = 0;
    while (x >= y) {
        if (!dot || (k & 3) < dot) {
            penPx(p, cx + x, cy + y, col, lum); penPx(p, cx - x, cy + y, col, lum); penPx(p, cx + x, cy - y, col, lum); penPx(p, cx - x, cy - y, col, lum);
            penPx(p, cx + y, cy + x, col, lum); penPx(p, cx - y, cy + x, col, lum); penPx(p, cx + y, cy - x, col, lum); penPx(p, cx - y, cy - x, col, lum);
        }
        y++; if (e < 0) e += 2 * y + 1; else { x--; e += 2 * (y - x) + 1; } k++;
    }
}
inline void penDisc(Pen& p, int cx, int cy, int r, uint16_t col, int lum) {
    for (int y = cy - r; y <= cy + r; y++) { const int hw = isqrt(r * r - (y - cy) * (y - cy)); for (int x = cx - hw; x <= cx + hw; x++) penPx(p, x, y, col, lum); }
}
inline void polarPt(int cx, int cy, int r, int turn, int& x, int& y) { x = cx + r * isin(turn) / 1024; y = cy - r * icos(turn) / 1024; }   // compass: 0 = up, clockwise

inline void drawSweepStyle(S& s, uint8_t st, int cx, int cy, int fr, uint32_t now) {
    if (fr < 8 || cy + fr < s.y0 || cy - fr >= s.y0 + s.h) return;
    const int R = fr - 1; Pen p{s, cx, cy, R};
    switch (st) {
    case ui::SW_PULSE: {                                   // a ring leaves the middle and dies at the bound
        const int span = fr - 3, r0 = pulseHead(now, fr);
        for (int t = 0; t < 6; t++) {
            const int r = r0 - t * 4; if (r < 2 || r > R) continue;
            const int out = 255 - r * 150 / span, lum = (t ? 165 - t * 26 : 255) * (160 + out * 95 / 255) / 255;
            if (lum < 10) continue;
            if (!t) { penRing(p, cx, cy, r, pal::SWEEP_HI, lum); penRing(p, cx, cy, r - 1, pal::SWEEP_HI, lum); penRing(p, cx, cy, r - 2, pal::SWEEP_HI, lum / 2); }
            else penRing(p, cx, cy, r, pal::SWEEP, lum, 2);
        }
        break; }
    case ui::SW_PULSAR: {                                  // three rings on the pulse clock
        const int span = fr - 3, h0 = pulseHead(now, fr);
        for (int k = 0; k < 3; k++) {
            const int r = (h0 - 2 + k * span / 3) % span + 2; if (r < 2 || r > R) continue;
            const int lum = 255 - r * 120 / span; const uint16_t col = (k & 1) ? pal::SWEEP : pal::SWEEP_HI;
            penRing(p, cx, cy, r, col, lum); penRing(p, cx, cy, r - 1, col, lum);
        }
        penDisc(p, cx, cy, 2, pal::BONE, 255);
        break; }
    case ui::SW_STAR: {                                    // five limbs, five refreshes a turn
        const int base = phase(now, kStarMs);
        for (int k = 0; k < 5; k++) {
            const int head = base + k * 205;
            radarTrailDir(s, cx, cy, R, sweepDirInt(head, 40), true);
            int ex, ey; polarPt(cx, cy, R, head, ex, ey);
            penLine(p, cx, cy, ex, ey, pal::SWEEP_HI, 170, true);
        }
        break; }
    case ui::SW_CANDLE: {                                  // no beam: the circle is lit from the middle by something guttering
        const int g = isin(int(now * 2)) + isin(int(now * 21 / 4)) * 3 / 5 + isin(int(now * 11)) * 3 / 10;   // ~ -1.9..1.9 x1024
        const int jx = isin(int(now * 9 / 8)) * 3 / 1024, jy = isin(int(now * 3 / 2)) * 2 / 1024;
        for (int t = 0; t < 4; t++) {
            const int r = R - 3 - t * 9; if (r < 3) break;
            const int lum = (84 - t * 14) * (1024 + g * 4 / 10) / 1024; if (lum < 6) continue;
            penRing(p, cx + jx, cy + jy, r, pal::SWEEP, lum, 2); penRing(p, cx + jx, cy + jy, r - 1, pal::SWEEP, lum, 2);
        }
        break; }
    case ui::SW_GALAXY: {                                  // two spiral arms turning about the core
        const int rot = phase(now, kGalaxyMs);
        for (int arm = 0; arm < 2; arm++) {
            int px = 0, py = 0;
            for (int i = 0; i < 24; i++) {
                const int f1000 = (20 + 12 * i) * 1000 / 300;                       // t / 3, x1000
                const int r = (400 + 600 * f1000 / 1000) * R / 1000;
                const int a = (20 + 12 * i) * 342 / 100 + arm * 512 + rot;
                const int x = cx + icos(a) * r / 1024, y = cy + isin(a) * r / 1024;
                if (i) penLine(p, px, py, x, y, arm ? pal::SWEEP : pal::SWEEP_HI, 255 - f1000 * 70 / 1000, true);
                px = x; py = y;
            }
        }
        break; }
    case ui::SW_ORBIT: {                                   // a planet on the rim, a comet tail behind it, a moon inside
        const int rr = R * 9 / 10, head = 256 + phase(now, kOrbitMs);
        int px = 0, py = 0;
        for (int k = 14; k >= 0; k--) {
            int x, y; polarPt(cx, cy, rr, head - k * 20, x, y);
            if (k < 14) penLine(p, px, py, x, y, k < 7 ? pal::SWEEP : pal::WITCH, 255 - k * 13, true);
            px = x; py = y;
        }
        penDisc(p, px, py, 3, pal::BONE, 255);
        const int m = -phase(now, 3170), mr = R * 6 / 10;
        penDisc(p, cx + icos(m) * mr / 1024, cy + isin(m) * mr / 1024, 2, pal::SWEEP_HI, 255);
        break; }
    case ui::SW_STARFALL: {                                // a field that twinkles in place and a shooting star
        const int bound = R - 2 > 1 ? R - 2 : 1, tw0 = phase(now, kTwinkleMs);
        for (int i = 0; i < 18; i++) {
            const uint32_t h = uint32_t(i) * 2654435761u;
            int x, y; polarPt(cx, cy, int((h >> 9) % uint32_t(bound)), int(h % 360u) * 1024 / 360, x, y);
            int tw = 150 + 105 * isin(tw0 + i * 163) / 1024; tw = tw < 40 ? 40 : tw > 255 ? 255 : tw;
            const uint16_t col = (i & 1) ? pal::SWEEP : pal::BONE;
            penPx(p, x, y, col, tw); penPx(p, x + 1, y, col, tw); penPx(p, x, y + 1, col, tw); penPx(p, x + 1, y + 1, col, tw);
            if (tw > 200) for (int a = 2; a <= 3; a++) { penPx(p, x - a, y, col, tw); penPx(p, x + 1 + a, y, col, tw); penPx(p, x, y - a, col, tw); penPx(p, x, y + 1 + a, col, tw); }
        }
        const int pr = int((now % kStarfallMs) * 1000u / kStarfallMs);               // 0..999
        const int hx = cx - R + pr * 2 * R / 1000, hy = cy - R / 2 + pr * R / 1000;
        for (int k = 9; k >= 0; k--) {
            penPx(p, hx - k * 4, hy - k * 2, k ? pal::SWEEP : pal::BONE, 255 - k * 22); penPx(p, hx - k * 4, hy - k * 2 + 1, k ? pal::SWEEP : pal::BONE, 255 - k * 22);
            if (!k) penDisc(p, hx, hy, 2, pal::BONE, 255);
        }
        break; }
    case ui::SW_COMET: {                                   // one comet whipping round the rim, a long tail behind it
        const int rr = R * 9 / 10, head = 256 + phase(now, kCometMs);
        int px = 0, py = 0;
        for (int k = 30; k >= 0; k--) {
            int x, y; polarPt(cx, cy, rr, head - k * 16, x, y);
            if (k < 30) penLine(p, px, py, x, y, k < 12 ? pal::SWEEP_HI : pal::SWEEP, 255 - k * 7, true);
            px = x; py = y;
        }
        penDisc(p, px, py, 3, pal::BONE, 255);
        break; }
    case ui::SW_AURORA: {                                  // three bands undulating round the dial
        const int w0 = phase(now, kAuroraMs);
        for (int band = 0; band < 3; band++) {
            const int baseR = (550 + 140 * band) * R / 1000; const uint16_t col = band == 0 ? pal::SWEEP : band == 1 ? pal::SWEEP_HI : pal::WITCH;
            int px = 0, py = 0;
            for (int i = 0; i <= 48; i++) {
                const int a = (i % 48) * 1024 / 48;
                int r = baseR + isin(a * 3 + w0 + band * 212) * R / 20 / 1024; if (r > R) r = R;
                const int x = cx + icos(a) * r / 1024, y = cy + isin(a) * r / 1024;
                if (i) penLine(p, px, py, x, y, col, 230, true);
                px = x; py = y;
            }
        }
        break; }
    default: break;
    }
}

// What the style is touching right now, as the radar's 1..kTailLevels flare (0 = nothing): contacts and ring
// marks light the way they do under the sweep. Wash styles (STARFALL, AURORA, GALAXY, CANDLE) find nothing.
struct Touch { uint8_t style; int head; int fr; SweepDir d[5]; };
inline Touch touchFor(uint8_t style, uint32_t now, int fr) {
    Touch t{style, 0, fr, {}};
    switch (style) {
    case ui::SW_RADAR: t.d[0] = sweepDir(sweepAngle(now)); break;
    case ui::SW_STAR: { const int b = phase(now, kStarMs); for (int k = 0; k < 5; k++) t.d[k] = sweepDirInt(b + k * 205, 40); break; }
    case ui::SW_ORBIT: t.d[0] = sweepDirInt(256 + phase(now, kOrbitMs), 300); break;
    case ui::SW_COMET: t.d[0] = sweepDirInt(256 + phase(now, kCometMs), 480); break;
    case ui::SW_PULSE: case ui::SW_PULSAR: t.head = pulseHead(now, fr); break;
    default: break;
    }
    return t;
}
inline int touchLevel(const Touch& t, int dx, int dy) {
    auto ring = [&](int head) { const int dd = isqrt(dx * dx + dy * dy) - head; return (dd <= 0 && dd > -6) ? 1 + (kTailLevels - 1) * (6 + dd) / 6 : 0; };
    switch (t.style) {
    case ui::SW_RADAR: case ui::SW_ORBIT: case ui::SW_COMET: return trailLevel(t.d[0], dx, dy, kTailLevels);
    case ui::SW_STAR: { int best = 0; for (int k = 0; k < 5; k++) { const int l = trailLevel(t.d[k], dx, dy, kTailLevels); if (l > best) best = l; } return best; }
    case ui::SW_PULSE: return ring(t.head);
    case ui::SW_PULSAR: { const int span = t.fr - 3; int best = 0; for (int k = 0; k < 3; k++) { const int r = (t.head - 2 + k * span / 3) % span + 2; const int l = ring(r); if (l > best) best = l; } return best; }
    default: return 0;
    }
}
// The rectangle a sweep-only frame must repaint: old and new wedge for the radar sweep, the whole radar for the rest.
inline uieng::Rect sweepBox(uint8_t style, const uieng::Rect& radar, uint32_t t0, uint32_t t1) {
    if (style != ui::SW_RADAR) return radar;
    const int fr = (radar.w - 5) / 2, fcx = radar.x + fr + 2, fcy = radar.y + fr + 2;
    const auto a = sweepBounds(fcx, fcy, fr, sweepAngle(t0)), b = sweepBounds(fcx, fcy, fr, sweepAngle(t1));
    const int x0 = std::max(radar.x, std::min(a.x, b.x)), y0 = std::max(radar.y, std::min(a.y, b.y));
    const int x1 = std::min(radar.x + radar.w, std::max(a.x + a.w, b.x + b.w)), y1 = std::min(radar.y + radar.h, std::max(a.y + a.h, b.y + b.h));
    return (x1 > x0 && y1 > y0) ? uieng::Rect{ x0, y0, x1 - x0, y1 - y0 } : radar;
}

// Up to `cap` rectangles covering everything that moves between two clocks: the radar's wedge, the rim arcs of ORBIT
// and COMET (and the moon), PULSE's ring band, STAR's five wedges. The wash styles repaint the whole radar.
inline int sweepRects(uint8_t style, const uieng::Rect& radar, uint32_t t0, uint32_t t1, uieng::Rect* out, int cap) {
    const int fr = (radar.w - 5) / 2, cx = radar.x + fr + 2, cy = radar.y + fr + 2, R = fr - 1;
    auto clampTo = [&](int x0, int y0, int x1, int y1) -> uieng::Rect {
        x0 = std::max(x0, radar.x); y0 = std::max(y0, radar.y); x1 = std::min(x1, radar.x + radar.w); y1 = std::min(y1, radar.y + radar.h);
        return (x1 > x0 && y1 > y0) ? uieng::Rect{ x0, y0, x1 - x0, y1 - y0 } : uieng::Rect{ 0, 0, 0, 0 };
    };
    auto whole = [&]() { out[0] = radar; return 1; };
    if (cap < 5) return whole();
    switch (style) {
    case ui::SW_RADAR: out[0] = sweepBox(style, radar, t0, t1); return 1;
    case ui::SW_ORBIT: case ui::SW_COMET: {
        // Contacts and ring marks answer by BEARING, so the touched area is the pie slice behind the head (the visible arc
        // is only its rim); old and new slice, plus a margin for contact halos. The moon gets its own small rectangle.
        const bool orbit = style == ui::SW_ORBIT;
        const int span = orbit ? 300 : 480; int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
        for (uint32_t t : { t0, t1 }) {
            int bx0, by0, bx1, by1; wedgeBox(sweepDirInt(256 + phase(t, orbit ? kOrbitMs : kCometMs), span), R, bx0, by0, bx1, by1);
            x0 = std::min(x0, bx0); y0 = std::min(y0, by0); x1 = std::max(x1, bx1); y1 = std::max(y1, by1);
        }
        out[0] = clampTo(cx + x0 - 9, cy + y0 - 9, cx + x1 + 10, cy + y1 + 10);
        int n = out[0].w ? 1 : 0;
        if (orbit) {
            const int mr = R * 6 / 10; int mx0 = 1 << 30, my0 = 1 << 30, mx1 = -(1 << 30), my1 = -(1 << 30);
            for (uint32_t t : { t0, t1 }) { const int m = -phase(t, 3170); const int x = cx + icos(m) * mr / 1024, y = cy + isin(m) * mr / 1024; mx0 = std::min(mx0, x); my0 = std::min(my0, y); mx1 = std::max(mx1, x); my1 = std::max(my1, y); }
            out[n] = clampTo(mx0 - 4, my0 - 4, mx1 + 5, my1 + 5); if (out[n].w) n++;
        }
        return n ? n : whole();
    }
    case ui::SW_PULSE: {
        const int fr2 = (radar.w - 5) / 2; const int h0 = pulseHead(t0, fr2), h1 = pulseHead(t1, fr2);
        if (h1 < h0) return whole();                                     // the ring restarted: repaint everything
        const int rmax = h1 + 10, rmin = h0 - 24;          // +10: contact halos and ring marks the ring lights reach past it
        const int rh = rmin * 7 / 10;                      // a ring pixel on the diagonal is only rmin/sqrt(2) from the centre along each axis
        if (rmin <= 4) { out[0] = clampTo(cx - rmax, cy - rmax, cx + rmax + 1, cy + rmax + 1); return out[0].w ? 1 : whole(); }
        int n = 0; uieng::Rect r;
        r = clampTo(cx - rmax, cy - rmax, cx + rmax + 1, cy - rh + 1);   if (r.w) out[n++] = r;     // top band
        r = clampTo(cx - rmax, cy + rh, cx + rmax + 1, cy + rmax + 1);   if (r.w) out[n++] = r;     // bottom band
        r = clampTo(cx - rmax, cy - rh, cx - rh + 1, cy + rh + 1);       if (r.w) out[n++] = r;     // left band
        r = clampTo(cx + rh, cy - rh, cx + rmax + 1, cy + rh + 1);       if (r.w) out[n++] = r;     // right band
        return n ? n : whole();
    }
    case ui::SW_STAR: {
        const int b0 = phase(t0, kStarMs), b1 = phase(t1, kStarMs); int n = 0;
        for (int k = 0; k < 5; k++) {
            int ax0, ay0, ax1, ay1, bx0, by0, bx1, by1;
            wedgeBox(sweepDirInt(b0 + k * 205, 40), R, ax0, ay0, ax1, ay1); wedgeBox(sweepDirInt(b1 + k * 205, 40), R, bx0, by0, bx1, by1);
            const uieng::Rect r = clampTo(cx + std::min(ax0, bx0) - 9, cy + std::min(ay0, by0) - 9, cx + std::max(ax1, bx1) + 10, cy + std::max(ay1, by1) + 10);
            if (r.w) out[n++] = r;
        }
        long area = 0; for (int i = 0; i < n; i++) area += long(out[i].w) * out[i].h;
        return (n && area < long(radar.w) * radar.h) ? n : whole();                     // five overlapping wedges can cost more than the whole radar
    }
    default: return whole();
    }
}

// Honor the theme's artwork, same policy as motif::drawMotif: a bitmap emblem
// when the theme carries one, else the {7/3} heptagram.
inline void drawArtwork(S& s, uint8_t theme, int cx, int cy, int r) {
    if(pal::centrepiece(theme)==pal::CP_RADAR)return;
    const themepack::Emblem* e = pal::emblem(theme);
    if (e && pal::centrepiece(theme) == pal::CP_EMBLEM) emblemInto(s, *e, cx, cy, r);
    else if (pal::showHeptagram(theme)) heptaInto(s, cx, cy, r, pal::GRID, pal::EDGE_LIT);
}

// Hero sub-layout (framed field + spectrum band). Exposed so the header/field/
// spectrum separation and no-intrusion invariants are host-testable. The channel
// plan is FIXED (count is size-independent); bar width/pitch adapt.
static constexpr int kChannels = 21, kCh24 = 13;   // 13 x 2.4GHz + 8 x 5GHz; one spectrum bar each
static_assert(kChannels == sizeof(Fx::peak), "Fx::peak holds one entry per spectrum channel");
// Hero sub-layout. Wide panels (layout A) keep the radar big in the middle and put the channel readout and
// the spectrum in a right-hand column (`side`); compact panels keep the spectrum under the radar.
struct HeroSub { uieng::Rect field, spectrum, side; int barBase, barMax; };
inline HeroSub heroSub(uieng::Rect hr) {
    const bool compact = hr.w < 280;
    const int hdrH = compact ? 16 : 30, specH = compact ? 26 : 44;               // compact uses a 1x channel heading; wide keeps the 2x readout
    HeroSub h{};
    h.field    = {hr.x+2, hr.y+hdrH, hr.w-4, hr.h-hdrH-specH};
    if (!compact) {
        h.side     = {hr.x+hr.w-66, hr.y, 66, hr.h};
        h.barMax   = 56;                                      // a real equaliser, 3 px per channel
        h.barBase  = hr.y+hr.h-14;
        h.spectrum = {h.side.x+1, h.barBase-h.barMax-4, 63, h.barMax+4+14};
        return h;
    }
    const int sw=std::min(140,hr.w-8);
    h.spectrum = {hr.x+(hr.w-sw)/2, hr.y+hr.h-specH, sw, specH};
    h.barBase  = hr.y+hr.h-11;
    h.barMax   = 8;                                           // compact half-height amplitude; every channel retained
    return h;
}

// Shared geometry for drawing and narrow animation invalidation.
// The radar's box (uieng::heroParts has the built-in formulas; a theme layout may place it).
inline uieng::Rect radarBounds(int W, int H) { return uieng::scan(W,H).radar; }
// Dirty regions of the wide layout (layout A) outside the radar: the channel readout (wide enough for an
// 8-glyph "CH 165" style string, right-aligned) and the spectrum column with its labels.
inline uieng::Rect chRect(int W, int H) { return uieng::scan(W, H).channel; }
inline uieng::Rect specRect(int W, int H) { return uieng::scan(W, H).spectrum; }
inline uint32_t sweepPhase(uint32_t now) { return uint32_t(sweepAngle(now)) * 72u / 1024u; }   // coarse, kept for callers that want a step count

// --- shared design-1 chrome (header + nav): composed by EVERY engine screen ---
// The UMBRAVOX wordmark + single-line GPS/MESH/BAT readouts, the four nav tabs
// (activeTab lit + underlined; -1 lights none) and the STOP/REC record control
// at the far right. Regions come from uieng::chrome(W,H); `body` (passed per
// screen) drives ONLY the inset dividers, so SCAN keeps its 16px body margin
// while the sub-screens keep 8px. Single-sourced so a chrome fix lands once.
// --- a layout theme's look (plan 4): piece styles, the style block, decor ---------------------------------------
// Every helper here does nothing when no layout theme is active, so built-in themes draw exactly as before.
inline uint16_t roleColor(int r) {
    switch (r) {
    case themepack::R_VOID: return pal::VOID;       case themepack::R_PANEL: return pal::PANEL;
    case themepack::R_GRID: return pal::GRID;       case themepack::R_EDGE: return pal::EDGE;
    case themepack::R_EDGELIT: return pal::EDGE_LIT; case themepack::R_DIM: return pal::DIM;
    case themepack::R_TEXT: return pal::TEXT;       case themepack::R_BRIGHT: return pal::BRIGHT;
    case themepack::R_WITCH: return pal::WITCH;     case themepack::R_WITCHHI: return pal::WITCH_HI;
    case themepack::R_BONE: return pal::BONE;       case themepack::R_SWEEP: return pal::SWEEP;
    case themepack::R_SWEEPHI: return pal::SWEEP_HI; case themepack::R_LIVE: return pal::LIVE;
    case themepack::R_LIVEHI: return pal::LIVE_HI;  case themepack::R_MAGENTA: return pal::MAGENTA;
    case themepack::R_ICE: return pal::ICE;         case themepack::R_GREEN: return pal::GREEN;
    case themepack::R_AMBER: return pal::AMBER;     default: return pal::RED;
    }
}
inline uint16_t resolveColor(const uieng::ColorRef& c, uint16_t fallback) {
    return c.kind == 2 ? c.v : c.kind == 1 ? roleColor(c.v) : fallback;
}
// The piece's art when it is loaded and exactly the piece's size (the device never scales art).
inline const artpack::Art* sizedArt(int idx, int w, int h) {
    const artpack::Art* a = assets::art(idx);
    return (a && a->w == w && a->h == h) ? a : nullptr;
}
// Animated decor limits (conservative until the plan-5 hardware calibration): one per board, area and frame rate capped.
inline int animAreaMax(int W) { return W >= 400 ? 25600 : 10000; }
inline int artMinDelay(int W) { return W >= 400 ? 50 : 100; }
inline uint16_t decorFrame(const artpack::Art& a, uint32_t now, int W) {   // frameAt with every delay floored to artMinDelay
    if (a.frames <= 1) return 0;
    const uint32_t floor = (uint32_t)artMinDelay(W);
    uint32_t cycle = 0;
    for (int i = 0; i < a.frames; i++) { const uint32_t d = a.delays[i * 2] | (a.delays[i * 2 + 1] << 8); cycle += d < floor ? floor : d; }
    uint32_t t = now % cycle;
    for (uint16_t i = 0; i < a.frames; i++) {
        uint32_t d = a.delays[i * 2] | (a.delays[i * 2 + 1] << 8); if (d < floor) d = floor;
        if (t < d) return i;
        t -= d;
    }
    return 0;
}
// The one decor that animates on this board: the first (by N) whose loaded art has frames and fits the area cap.
// (By index, not by picture: two decor may show the same picture, and only one of them moves.)
inline bool animatedDecor(int W, uieng::Rect* r, const artpack::Art** art = nullptr, int* index = nullptr) {
    const uieng::BoardLook* k = uieng::activeLook(W);
    if (!k) return false;
    for (int i = 0; i < uieng::MAX_DECOR; i++) {
        const uieng::Decor& d = k->decor[i];
        if (d.art < 0) continue;
        const artpack::Art* a = sizedArt(d.art, d.r.w, d.r.h);
        if (!a || !artpack::animated(*a) || d.r.w * d.r.h > animAreaMax(W)) continue;
        if (r) *r = d.r;
        if (art) *art = a;
        if (index) *index = i;
        return true;
    }
    return false;
}
// The lowest layer this strip must draw: 0 the VOID fill, 1 the screen background, 2 + i decor i. It is the highest
// layer whose picture is loaded at its rect's size, is opaque and covers the whole strip window (everything under it
// would be painted over); none: 0. Decor count only on Scan. Read from the live look every strip, nothing kept.
inline bool coversWindow(const uieng::Rect& r, const S& s) {
    return r.x <= s.lo && r.y <= s.y0 && r.x + r.w >= s.hi && r.y + r.h >= s.y0 + s.h;
}
inline int firstLayer(int W, int H, const S& s, bool scan) {
    if (!coverOn()) return 0;
    const uieng::BoardLook* k = uieng::activeLook(W);
    if (!k) return 0;
    if (scan)
        for (int i = uieng::MAX_DECOR - 1; i >= 0; i--) {
            const uieng::Decor& d = k->decor[i];
            if (d.art < 0 || !coversWindow(d.r, s)) continue;
            const artpack::Art* a = sizedArt(d.art, d.r.w, d.r.h);
            if (a && !a->transparent) return 2 + i;
        }
    if (k->screen.bg >= 0 && coversWindow({0, 0, W, H}, s))
        if (const artpack::Art* a = sizedArt(k->screen.bg, W, H)) if (!a->transparent) return 1;
    return 0;
}
inline void drawDecor(S& s, int W, uint32_t now, int from = 0) {   // from: the first decor to draw (firstLayer - 2)
    const uieng::BoardLook* k = uieng::activeLook(W);
    if (!k) return;
    int anim = -1;
    animatedDecor(W, nullptr, nullptr, &anim);
    for (int i = from; i < uieng::MAX_DECOR; i++) {
        const uieng::Decor& d = k->decor[i];
        if (d.art < 0) continue;
        const artpack::Art* a = sizedArt(d.art, d.r.w, d.r.h);
        if (a) artInto(s, *a, d.r.x, d.r.y, i == anim ? decorFrame(*a, now, W) : 0);
    }
}
// Role fonts and the screen background from the board's style block (none: the built-in 5x7, no picture).
inline void applyLook(S& s, int W, int H, bool scan, bool drawBg = true) {
    const uieng::BoardLook* k = uieng::activeLook(W);
    // Pack-font text on the other screens stays inside the content area (Scan's pieces clip to their own rects).
    textstate::clip = (k && !scan) ? uieng::chrome(W, H).body : uieng::Rect{0, 0, 0x7FFF, 0x7FFF};
    const fontpack::Font* f[ROLE_N] = {};
    if (k) for (int i = 0; i < ROLE_N; i++) f[i] = assets::font(k->screen.roleFont[i]);
    setRoleFonts(f);
    if (drawBg && k && k->screen.bg >= 0) if (const artpack::Art* a = sizedArt(k->screen.bg, W, H)) artInto(s, *a, 0, 0, 0);
}
inline TextRole roleOf(int piece) {
    if (piece == themelayout::P_COUNT_WIFI || piece == themelayout::P_COUNT_5G || piece == themelayout::P_COUNT_BLE) return ROLE_NUMBERS;
    return piece == themelayout::P_WORDMARK ? ROLE_TITLE : ROLE_BODY;
}
// While alive: the piece's text role, its font (clipped to the piece) and scale cap, and its ink/fill/edge colours in
// place of TEXT+BRIGHT / PANEL / EDGE+EDGE_LIT. Restores everything on exit.
struct PieceScope {
    bool on = false;
    uint16_t saved[5] = {};
    uint8_t savedScale = 0;
    std::optional<RoleScope> role;
    std::optional<FontScope> font;
    PieceScope(int W, int piece, uieng::Rect r) {
        const uieng::BoardLook* k = uieng::activeLook(W);
        if (!k || piece < 0 || piece >= uieng::PIECE_SLOTS) return;
        const uieng::PieceStyle& st = k->piece[piece];
        on = true;
        saved[0] = pal::TEXT; saved[1] = pal::BRIGHT; saved[2] = pal::PANEL; saved[3] = pal::EDGE; saved[4] = pal::EDGE_LIT;
        savedScale = textstate::scaleCap;
        const uint16_t ink = resolveColor(st.ink, 0), fill = resolveColor(st.fill, 0), edge = resolveColor(st.edge, 0);
        if (st.ink.kind) { pal::TEXT = ink; pal::BRIGHT = ink; }
        if (st.fill.kind) pal::PANEL = fill;
        if (st.edge.kind) { pal::EDGE = edge; pal::EDGE_LIT = edge; }
        if (st.scale) textstate::scaleCap = st.scale;
        role.emplace(roleOf(piece));
        font.emplace(assets::font(st.font), r);
    }
    ~PieceScope() {
        if (!on) return;
        font.reset(); role.reset();
        pal::TEXT = saved[0]; pal::BRIGHT = saved[1]; pal::PANEL = saved[2]; pal::EDGE = saved[3]; pal::EDGE_LIT = saved[4];
        textstate::scaleCap = savedScale;
    }
    PieceScope(const PieceScope&) = delete; PieceScope& operator=(const PieceScope&) = delete;
};
// The style block's panel: exactly box(fill) for a built-in theme; with a panel picture, that picture nine-sliced over it.
inline void panelFill(S& s, uieng::Rect r, uint16_t fill) {
    box(s, r.x, r.y, r.w, r.h, fill);
    const uieng::BoardLook* k = uieng::activeLook(s.W);
    if (k && k->screen.panel >= 0) if (const artpack::Art* a = assets::art(k->screen.panel)) nineInto(s, *a, r, k->screen.panelSlice);
}
// A selected row or tab: the style block's highlight colours, else the caller's.
inline void highlight(S& s, uieng::Rect r, uint16_t fill, uint16_t edge) {
    const uieng::BoardLook* k = uieng::activeLook(s.W);
    box(s, r.x, r.y, r.w, r.h, k ? resolveColor(k->screen.hiFill, fill) : fill);
    frame(s, r.x, r.y, r.w, r.h, k ? resolveColor(k->screen.hiEdge, edge) : edge);
}

// The style block's highlight edge (an active tab's underline), else the caller's colour.
inline uint16_t highlightEdge(int W, uint16_t fallback) {
    const uieng::BoardLook* k = uieng::activeLook(W);
    return k ? resolveColor(k->screen.hiEdge, fallback) : fallback;
}
// Menu entry i's icon when the theme has one loaded.
inline const artpack::Art* menuIcon(int W, int i) {
    const uieng::BoardLook* k = uieng::activeLook(W);
    return (k && i >= 0 && i < uieng::MENU_ICONS && k->screen.icon[i] >= 0) ? assets::art(k->screen.icon[i]) : nullptr;
}

// A piece's own background and frame art, and its edge, over its surface.
inline void pieceArt(S& s, int W, int piece, uieng::Rect r) {
    const uieng::BoardLook* k = uieng::activeLook(W);
    if (!k || piece < 0 || piece >= uieng::PIECE_SLOTS || r.w <= 0 || r.h <= 0) return;
    const uieng::PieceStyle& st = k->piece[piece];
    if (st.bg >= 0) if (const artpack::Art* a = sizedArt(st.bg, r.w, r.h)) artInto(s, *a, r.x, r.y, 0);
    if (st.frame >= 0) if (const artpack::Art* a = assets::art(st.frame)) nineInto(s, *a, r, st.slice);
    if (st.edge.kind) frame(s, r.x, r.y, r.w, r.h, resolveColor(st.edge, pal::EDGE));
}

struct ChromeState {
    GnssFix gps;
    int     nodes   = 0;
    bool    hasCell = false;
    int     batt    = 0;
    Rec     rec     = Rec::Off;
    uint8_t theme = 0;
    bool bridgeOn = false, pmuOk = false, charging = false;
    ui::PoiStatus poi = ui::PoiStatus::Ready;
    ui::StorageState sd=ui::StorageState::Missing;
    uint32_t now = 0;     // Scan only: the clock for animated decor
    bool scan = false;    // Scan draws the theme's decor; other screens do not
};
inline void drawChrome(S& s, int W, int H, const uieng::Rect& /*body*/,
                       const ChromeState& st, int activeTab) {
    const uieng::Chrome c = uieng::chrome(W, H);
    // Every piece draws at offsets from its OWN rect, so a theme layout can move it.
    // The offsets are today's numbers measured from today's rects (builtinChrome),
    // so the built-in layout draws exactly what it always did.
    const uieng::Chrome bc = uieng::builtinChrome(W, H);
    const int cover = firstLayer(W, H, s, st.scan);   // layers an opaque picture covers here are not drawn
    if (cover == 0) box(s, 0, 0, W, H, pal::VOID);   // the ground every screen's body sits on
    resetText();                     // then this frame's look, read from the registry afresh (no pointer kept between frames)
    applyLook(s, W, H, st.scan, cover <= 1);   // a layout theme's role fonts, text clip and background picture
    if (st.scan) drawDecor(s, W, st.now, cover > 2 ? cover - 2 : 0);   // under every piece
    if (!uieng::activeBoard(W)) {
        // Built-in: full-width status/nav surfaces and one-pixel dividers.
        box(s, 0, 0, W, 44, pal::PANEL);
        box(s, 0, H - 44, W, 44, pal::PANEL);
        box(s, 0, 43, W, 1, pal::EDGE);
        box(s, 0, H - 46, W, 1, pal::EDGE);
    } else {
        // A theme layout: each visible piece is its own surface; no bands.
        const uieng::Rect surf[] = {c.menu, c.wordmark, c.statusCells[0], c.statusCells[1], c.statusCells[2], c.bridge, c.sd,
                                    c.navCells[0], c.navCells[1], c.navCells[2], c.navCells[3], c.stop};
        for (int p = 0; p < 12; p++) {   // surf[] is in themelayout piece order, menu..stop
            const uieng::Rect& r = surf[p];
            if (r.w <= 0 || r.h <= 0) continue;
            PieceScope ps(W, p, r);
            box(s, r.x, r.y, r.w, r.h, pal::PANEL);
            pieceArt(s, W, p, r);
        }
    }

    const auto mn=c.menu;
    { PieceScope ps(W, themelayout::P_MENU, mn);
    for(int y:{8,13,18})box(s,mn.x+14,mn.y+y,16,2,activeTab==3?pal::BRIGHT:pal::TEXT);
    centered(s,mn.x+22,mn.y+28,"MENU",1,activeTab==3?pal::BRIGHT:pal::TEXT);
    if(activeTab==3)box(s,mn.x+10,mn.y+39,24,2,pal::WITCH_HI); }
    // Fixed title box: theme names fit without moving any controls.
    const char* name=pal::header(st.theme);
    const char* second=nullptr;
    const char* first=name;
    if (!strcmp(name,"CVLT OF BAPH0MAU5")){first="CVLT OF";second="BAPH0MAU5";}
    if (!strcmp(name,"COSMIC MUFFIN") || !strcmp(name,"COSMIC MVFFIN")){first="COSMIC";second="MUFFIN";}
    const auto wm=c.wordmark;
    { PieceScope wmScope(W, themelayout::P_WORDMARK, wm);
    if(wm.w<=0||wm.h<=0){}   // hidden by the theme's layout
    else if(second){centered(s,wm.x+wm.w/2,wm.y+11,first,1,pal::BRIGHT);centered(s,wm.x+wm.w/2,wm.y+25,second,1,pal::BRIGHT);}
    else {
      const int badge=pal::diamondBadge(st.theme)?22:0;
      char clipped[64];snprintf(clipped,sizeof clipped,"%s",name);
      const int scale=fitScale(name,c.wordmark.w-8-badge,2);
      const int limit=(c.wordmark.w-8-badge)/(6*scale);
      if(limit>=3 && int(strlen(clipped))>limit){clipped[limit]=0;clipped[limit-1]=clipped[limit-2]=clipped[limit-3]='.';}
      name=clipped;
      const int x=c.wordmark.x+(c.wordmark.w-textW(name,scale)-badge)/2;
      if(badge)diamondInto(s,x+7,wm.y+21,7,pal::WITCH);
      txt(s,x+badge,wm.y+(wm.h-lineH(scale))/2,name,scale,pal::BRIGHT);
    } }
    char hb[24];
    const GpsState gst = gpsState(st.gps);
    const uint16_t gcol = gst==GpsState::Fresh ? pal::GREEN : gst==GpsState::Stale ? pal::AMBER : pal::DIM;
    const char* fix=gst==GpsState::Fresh ? (st.gps.mode==3?"3D":st.gps.mode==2?"2D":"FIX") : gst==GpsState::Stale?"STALE":"ACQ";
    const auto gc=c.statusCells[0];
    { PieceScope ps(W, themelayout::P_GPS, gc);
    centered(s,gc.x+gc.w/2,gc.y+10,"GPS",1,pal::DIM);
    centered(s,gc.x+gc.w/2,gc.y+26,fix,1,gcol); }
    if(c.statusCells[1].w) {
        const auto nd=c.statusCells[1];
        PieceScope ps(W, themelayout::P_NODES, nd);
        centered(s,nd.x+nd.w/2,nd.y+10,"NODES",1,pal::DIM);
        snprintf(hb,sizeof hb,"%d",st.nodes);
        centered(s,nd.x+nd.w/2,nd.y+26,hb,1,pal::TEXT);
    }
    const auto bt=c.bridge;
    { PieceScope ps(W, themelayout::P_BRIDGE, bt);
    centered(s,bt.x+bt.w/2,bt.y+10,"BRIDGE",1,st.bridgeOn?pal::BRIGHT:pal::DIM);
    centered(s,bt.x+bt.w/2,bt.y+26,st.bridgeOn?"ON":"OFF",1,st.bridgeOn?pal::BRIGHT:pal::DIM);
    if(st.bridgeOn) {
        const int width=textW("BRIDGE",1);
        box(s,bt.x+(bt.w-width)/2,bt.y+37,width,2,pal::WITCH_HI);
    } }
    // The SD icon draws in the sd piece, the battery in the power piece. Their x offsets
    // are today's (equal gaps across the built-in sd + power area), measured per piece.
    const auto sdr=c.sd, pw=c.statusCells[2];
    { PieceScope ps(W, themelayout::P_POWER, pw);   // the battery's ink (the SD icon draws in status colours only)
    const bool sdShown=sdr.w>0&&sdr.h>0;
    // Read-only storage icon; adjacent battery keeps its own >=44px hit.
    const uint16_t sdInk=st.sd==ui::StorageState::Ready?pal::GREEN:st.sd==ui::StorageState::Error?pal::AMBER:pal::DIM;
    // Distribute free space equally before, between, and after the icons.
    if(W>=400){
    const int iconGap=(W-bc.sd.x-14-24)/3;
    const int sx=sdr.x+iconGap,sy=sdr.y+13;
    if(sdShown){
    box(s,sx,sy,10,1,sdInk);box(s,sx,sy,1,17,sdInk);box(s,sx,sy+16,14,1,sdInk);
    box(s,sx+13,sy+4,1,13,sdInk);
    for(int i=0;i<4;i++)box(s,sx+10+i,sy+i,1,1,sdInk);
    if(st.sd==ui::StorageState::Error){box(s,sx+6,sy+4,2,6,sdInk);box(s,sx+6,sy+12,2,2,sdInk);}
    else{
        for(int i=0;i<3;i++)box(s,sx+3+i*3,sy+3,1,4,sdInk);
        if(st.sd==ui::StorageState::Missing)for(int i=0;i<14;i++)box(s,sx+i,sy+14-i,1,2,sdInk);
    }
    }
    const bool cell=st.pmuOk&&st.hasCell,level=cell&&st.batt>=0&&st.batt<=100;
    const int bx=pw.x+(bc.sd.x+iconGap+14+iconGap-bc.statusCells[2].x),by=pw.y+(cell?8:16);
    const uint16_t bi=cell?(st.charging?pal::GREEN:level&&st.batt<=20?pal::AMBER:pal::TEXT):pal::DIM;
    frame(s,bx,by,22,11,bi);box(s,bx+22,by+3,2,5,bi);
    if(level&&st.batt>0)box(s,bx+2,by+2,std::max(1,18*st.batt/100),7,bi);
    if(!st.pmuOk)centered(s,bx+11,by+2,"?",1,pal::DIM);
    else if(!st.hasCell)for(int i=0;i<20;i++)box(s,bx+1+i,by+10-i/2,1,1,pal::DIM);
    if(cell){
        if(level)snprintf(hb,sizeof hb,"%d%%",st.batt);else snprintf(hb,sizeof hb,"?");
        centered(s,bx+12,pw.y+27,hb,1,bi);
        // A plus beside the battery identifies charging independently of color.
        if(st.charging){box(s,bx-5,by+5,3,1,bi);box(s,bx-4,by+4,1,3,bi);}
    }
    }else{
    const bool compact=W<400;
    const int sw=compact?12:14,sh=compact?15:17,bw=compact?18:22,bh=compact?9:11;
    const int iconGap=(W-bc.sd.x-sw-(bw+2))/3;
    const int sx=sdr.x+iconGap,sy=sdr.y+(44-sh)/2;
    if(sdShown){
    box(s,sx,sy,sw-4,1,sdInk);box(s,sx,sy,1,sh,sdInk);box(s,sx,sy+sh-1,sw,1,sdInk);
    box(s,sx+sw-1,sy+4,1,sh-4,sdInk);
    for(int i=0;i<4;i++)box(s,sx+sw-4+i,sy+i,1,1,sdInk);
    if(st.sd==ui::StorageState::Error){box(s,sx+sw/2,sy+4,1,5,sdInk);box(s,sx+sw/2,sy+11,1,1,sdInk);}
    else{
        for(int i=0;i<3;i++)box(s,sx+3+i*(compact?2:3),sy+3,1,4,sdInk);
        if(st.sd==ui::StorageState::Missing)for(int i=0;i<sw;i++)box(s,sx+i,sy+sh-3-i*(sh-4)/(sw-1),1,2,sdInk);
    }
    }
    const bool cell=st.pmuOk&&st.hasCell,level=cell&&st.batt>=0&&st.batt<=100;
    const int bx=pw.x+(bc.sd.x+iconGap+sw+iconGap-bc.statusCells[2].x),by=pw.y+(cell?8:(44-bh)/2);
    const uint16_t bi=cell?(st.charging?pal::GREEN:level&&st.batt<=20?pal::AMBER:pal::TEXT):pal::DIM;
    frame(s,bx,by,bw,bh,bi);box(s,bx+bw,by+3,2,bh-6,bi);
    if(level&&st.batt>0)box(s,bx+2,by+2,std::max(1,(bw-4)*st.batt/100),bh-4,bi);
    if(!st.pmuOk)centered(s,bx+bw/2,by+1,"?",1,pal::DIM);
    else if(!st.hasCell)for(int i=0;i<bw-2;i++)box(s,bx+1+i,by+bh-2-i*(bh-3)/(bw-3),1,1,pal::DIM);
    if(cell){
        if(level)snprintf(hb,sizeof hb,"%d%%",st.batt);else snprintf(hb,sizeof hb,"?");
        centered(s,bx+(bw+2)/2,pw.y+27,hb,1,bi);
        if(st.charging){box(s,bx-5,by+bh/2,3,1,bi);box(s,bx-4,by+bh/2-1,1,3,bi);}
    }
    }
    }

    // Three destinations, POI action, recording action. Header MENU opens the hub.
    static const char* const nav[3]={"SCAN","DOMAIN","CODEX"};
    for(int i=0;i<3;++i){
        const auto r=c.navCells[i];
        PieceScope ps(W, themelayout::P_NAV_SCAN + i, r);
        const int ns=fitScale(nav[i],r.w-8,2), width=textW(nav[i],ns);
        const int lx=r.x+(r.w-width)/2;
        const bool on=activeTab==i;
        txt(s,lx,r.y+(r.h-lineH(ns))/2,nav[i],ns,on?pal::BRIGHT:pal::TEXT);
        if(on)box(s,lx,r.y+r.h-8,width,2,pal::WITCH_HI);
    }
    const auto mark=c.navCells[3];
    const bool feedback=st.poi!=ui::PoiStatus::Ready;
    const uint16_t poiInk=st.poi==ui::PoiStatus::Saved?pal::GREEN:pal::AMBER;
    const int mb=mark.y+mark.h;   // offsets from the piece's bottom edge, as today's from H
    { PieceScope ps(W, themelayout::P_NAV_POI, mark);
    centered(s,mark.x+mark.w/2,mb-(feedback?36:30),"POI",2,feedback?poiInk:pal::TEXT);
    if(feedback)centered(s,mark.x+mark.w/2,mb-16,ui::poiLabel(st.poi),1,poiInk); }

    const auto record=c.stop;
    PieceScope stopScope(W, themelayout::P_STOP, record);
    ScanScene tmp;tmp.rec=st.rec;
    char label[16];recLabel(tmp,label,sizeof label);
    if(st.rec==Rec::Off)snprintf(label,sizeof label,"REC");
    const bool on=st.rec==Rec::On;
    const bool warning=st.rec==Rec::NoCard || st.rec==Rec::Saving || st.rec==Rec::Incomplete;
    const uint16_t ink=on?pal::RED:warning?pal::AMBER:pal::DIM;
    const int scale=fitScale(label,record.w-8,2),width=textW(label,scale);
    const int x=record.x+(record.w-width)/2;
    const int rb=record.y+record.h;
    txt(s,x,rb-30,label,scale,ink);
    if(on || st.rec==Rec::Saving)box(s,x,rb-8,width,2,ink);
    if(st.rec==Rec::Incomplete)centered(s,record.x+record.w/2,rb-12,"UNSAVED",1,ink);

}

// --- side-panel texture and motion (wide panel, ScanScene::fx.on) --------------------------------------------
// Everything below draws with the same strip-clipped box/pt as the rest, so it is independent of strip and column
// windows. Cheap by construction: a dot every 4 px, one glint row, 24 sparkline bars, 21 caps.
inline void fxCard(S& s, const uieng::Rect& t, uint16_t accent, uint32_t now, int idx, const uint8_t* spark) {
    const uint16_t dot = ui::Canvas::mix(pal::PANEL, accent, 3, 16);
    for (int y = t.y + 4; y < t.y + t.h - 2; y += 4) {                      // dot texture, a quarter of a card in rows
        if (y < s.y0 || y >= s.y0 + s.h) continue;
        for (int x = t.x + 6; x < t.x + t.w - 2; x += 4) pt(s, x, y, dot);
    }
    const int ticks = int((now / kFxMs + uint32_t(idx) * 2u) % 6u);         // the cards' glints chase each other, 3 s a pass
    box(s, t.x + 4, t.y + 2 + ticks * (t.h - 6) / 6, t.w - 5, 2, ui::Canvas::mix(pal::PANEL, accent, 5, 16));
    const int base = t.y + t.h - 5, top = 11, x0 = t.x + 12;               // sparkline, scaled to its own window
    int mx = 4; for (int k = 0; k < kSpark; k++) if (spark[k] > mx) mx = spark[k];
    box(s, x0, base, kSpark * 3 - 1, 1, pal::EDGE);
    for (int k = 0; k < kSpark; k++) {
        if (!spark[k]) continue;
        int h = spark[k] * top / mx; if (h < 1) h = 1;
        const uint16_t ink = k == kSpark - 1 ? ui::Canvas::mix(accent, pal::BRIGHT, 1, 2) : ui::Canvas::mix(pal::PANEL, accent, 6 + k / 3, 16);
        box(s, x0 + k * 3, base - h, 2, h, ink);
    }
}
inline void fxSpectrumBack(S& s, int sx0, int w, int barBase, int barMax) {         // the grid, under the bars
    const uint16_t g = ui::Canvas::mix(pal::VOID, pal::EDGE, 1, 2);
    for (int q = 1; q <= 3; q++) {
        const int y = barBase - barMax * q / 4;
        if (y < s.y0 || y >= s.y0 + s.h) continue;
        for (int x = sx0; x < sx0 + w; x += 2) pt(s, x, y, g);
    }
}
inline void fxSpectrumBar(S& s, int x, int bw, int barBase, int barMax, int hgt, int peak, uint16_t col) {   // under + over one bar
    const int ph = peak * barMax / 100;
    if (ph > hgt + 1) {
        box(s, x, barBase - ph, bw, ph - hgt, ui::Canvas::mix(pal::VOID, col, 1, 5));    // the afterglow of a bar that fell
        box(s, x, barBase - ph, bw, 1, ui::Canvas::mix(col, pal::BRIGHT, 1, 2));         // the held peak
    }
}
inline void fxBaseline(S& s, int sx0, int w, int barBase, uint32_t now) {                // a pulse running under the bars
    const int y = barBase + 1;
    box(s, sx0, y, w, 1, ui::Canvas::mix(pal::VOID, pal::EDGE, 3, 4));
    const int tick = int((now / kFxMs) % uint32_t((w + 16) / 8));
    const int px = sx0 - 12 + tick * 8;
    int a = px < sx0 ? sx0 : px, b = px + 12 > sx0 + w ? sx0 + w : px + 12;
    if (b > a) box(s, a, y, b - a, 1, pal::BRIGHT);
}

// The clip, 2x, inside the disc of radius r. One pass over the strip's rows; per row the disc's half width comes from
// an integer square root, and each pixel is one nibble lookup and one store.
inline void videoInto(S& s, const RadarVideo& v, uint32_t now, int cx, int cy, int r) {
    uint16_t lut[16];
    for (int g = 0; g < 16; g++)
        lut[g] = v.pal ? (uint16_t)(v.pal[2 * g] | (v.pal[2 * g + 1] << 8)) : ui::Canvas::mix(pal::VOID, pal::BRIGHT, g, 15);
    const uint8_t* fr = v.px + (size_t)videoFrame(v, now) * size_t((v.w * v.h + 1) / 2);
    const int ox = cx - v.w, oy = cy - v.h;                              // top-left of the 2x picture
    for (int y = s.y0; y < s.y0 + s.h; y++) {
        const int dy = y - cy; if (dy < -r || dy > r) continue;
        const int sy = (y - oy) >> 1; if (sy < 0 || sy >= v.h) continue;
        const int half = isqrt(r * r - dy * dy);
        int x0 = cx - half, x1 = cx + half + 1;
        if (x0 < s.lo) x0 = s.lo; if (x1 > s.hi) x1 = s.hi;
        uint16_t* row = s.px + (y - s.y0) * s.stride - s.lo;
        const uint8_t* src = fr + (size_t)sy * v.w;                       // pixel index sy*w + sx; nibble parity from the whole index
        for (int x = x0; x < x1; x++) {
            const int sx = (x - ox) >> 1; if (sx < 0 || sx >= v.w) continue;
            const size_t i = (size_t)sy * v.w + sx;
            const uint8_t b = fr[i >> 1];
            row[x] = lut[(i & 1) ? (b & 15) : (b >> 4)];
        }
        (void)src;
    }
}

// The clip drawn 2x filling `area` (alert videos; frame w,h = area.w/2, area.h/2). Grey (v1) takes the theme's colours as
// videoInto does, a palette (v2) is used as is. With a mask, only the 2x2 cells whose mask byte (row-major, `maskStride`
// bytes a row, one per source pixel) is non-zero are drawn; the others keep what was there. Writes only inside the strip
// and `area`, and each pixel depends on the clip and the clock alone, so any slicing gives the same pixels.
template <class Surf>
inline void videoRectInto(Surf& s, const RadarVideo& v, uint32_t ms, const uieng::Rect& area,
                          const uint8_t* cellMask = nullptr, int maskStride = 0) {
    uint16_t lut[16];
    for (int g = 0; g < 16; g++)
        lut[g] = v.pal ? (uint16_t)(v.pal[2 * g] | (v.pal[2 * g + 1] << 8)) : ui::Canvas::mix(pal::VOID, pal::BRIGHT, g, 15);
    const uint8_t* fr = v.px + (size_t)videoFrame(v, ms) * size_t((v.w * v.h + 1) / 2);
    const int y0 = area.y > s.y0 ? area.y : s.y0, y1 = area.y + area.h < s.y0 + s.h ? area.y + area.h : s.y0 + s.h;
    const int x0 = area.x > s.lo ? area.x : s.lo, x1 = area.x + area.w < s.hi ? area.x + area.w : s.hi;
    for (int y = y0; y < y1; y++) {
        const int sy = (y - area.y) >> 1; if (sy >= v.h) continue;
        uint16_t* row = s.px + (y - s.y0) * s.stride - s.lo;
        const uint8_t* mrow = cellMask ? cellMask + (size_t)sy * maskStride : nullptr;
        for (int x = x0; x < x1; x++) {
            const int sx = (x - area.x) >> 1; if (sx >= v.w) break;
            if (mrow && !mrow[sx]) continue;
            const size_t i = (size_t)sy * v.w + sx;
            const uint8_t b = fr[i >> 1];
            row[x] = lut[(i & 1) ? (b & 15) : (b >> 4)];
        }
    }
}

// --- compose one strip completely from the scene ------------------------------
}  // namespace scanr
#include "scan_alert.h"
namespace scanr {
inline void composeStripScene(S& s, int W, int H, const ScanScene& sc) {
    const uieng::ScanLayout L = uieng::scan(W, H);
    const uint16_t band[3] = { pal::MAGENTA, pal::ICE, pal::GREEN };
    // No VOID fill here: drawChrome lays the ground (or skips it where an opaque picture covers the strip).

    // shared design-1 chrome: header (wordmark + GPS/MESH/BAT) + nav (SCAN lit)
    // + the STOP/REC record control. SCAN passes its own 16px body for the dividers.
    drawChrome(s, W, H, L.body, {sc.gps, sc.nodes, sc.hasCell, sc.battPct, sc.rec, sc.theme, sc.bridgeOn, sc.pmuOk, sc.charging, sc.poi, sc.sd, sc.now, true}, 0);

    // count tiles
    static const char* const tlab[3] = {"WIFI","5 GHZ","BLE"};
    char num[16]; const long vals[3] = { sc.wifi, sc.g5, sc.ble };
    const bool fx = W >= 400 && sc.fx.on;                              // side-panel texture and motion
    for (int i=0;i<3;i++){ const uieng::Rect t=L.tiles[i];
        if (t.w <= 0 || t.h <= 0) continue;   // hidden by the theme's layout
        PieceScope ps(W, themelayout::P_COUNT_WIFI + i, t);
        box(s, t.x, t.y, t.w, t.h, pal::PANEL);
        pieceArt(s, W, themelayout::P_COUNT_WIFI + i, t);
        if (fx) fxCard(s, t, band[i], sc.now, i, sc.fx.spark[i]);
        box(s, t.x, t.y, 3, t.h, band[i]);
        frame(s, t.x, t.y, t.w, t.h, pal::EDGE);
        txt(s, t.x+12, t.y+9, tlab[i], 1, pal::DIM);
        fmtCount(vals[i], num, sizeof num);
        int ns = fitScale(num, t.w-16, t.h>=60?3:2);
        txt(s, t.x+12, t.y + (t.h>=60?28:22), num, ns, pal::BRIGHT); }

    // hero: readout / framed field (theme artwork + contacts) / labelled spectrum.
    // Channel readout and theme identity above the radar.
    const uieng::Rect hr = L.hero;
    // Theme identity occupies the former field heading, independently of radar clipping.
    // Each part of the hero draws in its own rect (uieng::heroParts has the built-in places; a theme layout may move them).
    const uieng::Rect bg = L.badge, chr = L.channel;
    if (bg.w > 0 && bg.h > 0 && (pal::centrepiece(sc.theme)==pal::CP_RADAR_EMBLEM || (sc.theme==pal::TH_COSMICMUFFIN && W<400))) {   // the muffin picture fills the wide radar, so no badge there
        const auto* headingEmblem=pal::emblem(sc.theme);
        const int badgeR=std::min(bg.w,bg.h)/2-4;   // 27 / 22 at the built-in size
        if(headingEmblem)emblemInto(s,*headingEmblem,bg.x+bg.w/2,bg.y+bg.h/2,badgeR,true,pal::artOpacity(sc.theme),false,true);
    }
    const int channelScale = W>=400 ? 2 : 1;
    if (chr.w > 0 && chr.h > 0) {
        PieceScope ps(W, themelayout::P_CHANNEL, chr);
        txt(s, chr.x + chr.w - 4 - textW(sc.ch,channelScale), chr.y+4, sc.ch, channelScale, pal::BRIGHT); }  // channel, right

    // Center between the top inset and spectrum; retain the approved radar sizes.
    const auto radar = radarBounds(W,H);
    const int fr = (radar.w-5)/2;
    const int fcx = radar.x+fr+2;
    const int fcy = radar.y+fr+2;
    // design #1: a CIRCULAR radar -- NO bounding box. Three thin 1px rings at
    // radii 23/46/69 (scaled to fr) in the chrome tone, a DELICATE heptagram in
    // the seal tone (EDGE_LIT = #574465) at 0.72r with verts from east, a sweep
    // ray, and a bright centre cross.
    if (fr>6 && fcy+fr >= s.y0 && fcy-fr < s.y0+s.h) {
        const bool cvlt=sc.theme==pal::TH_BAPH0MAU5;
        const bool mascot=pal::centrepiece(sc.theme)==pal::CP_MASCOT;
        const bool orbit=sc.theme==pal::TH_COSMICMUFFIN;
        const bool sigil=pal::centrepiece(sc.theme)==pal::CP_SIGIL;
        const bool logo=pal::centrepiece(sc.theme)==pal::CP_RADAR_EMBLEM;
        const bool clean=pal::centrepiece(sc.theme)==pal::CP_RADAR || cvlt || mascot || orbit || sigil || logo;
        const themepack::Emblem* picture = (orbit && W>=400) ? pal::emblem(sc.theme) : nullptr;     // the muffin picture fills the dial, as on the CYD
        if(picture)emblemInto(s,*picture,fcx,fcy,fr-1);
        const uint8_t sty=sc.animateSweep?liveStyle(sc.sweep,W):uint8_t(ui::SW_RADAR);   // which live search is drawn (radar sweep unless a wide panel asks otherwise)
        const Touch tc=touchFor(sty,sc.now,fr);
        if((clean||sc.animateSweep)&&sty==ui::SW_RADAR)radarTrail(s,fcx,fcy,fr,sc.animateSweep?sweepAngle(sc.now):uint16_t(384),picture!=nullptr);   // every theme sweeps with a tail when animated
        for (int k=1;k<=3;k++){
            if(cvlt && W>=400)continue;  // the seal carries its own circles
            if(cvlt && k==1)continue; // two range rings leave the quiet seal uncluttered
            if(picture)continue;      // the picture is the dial; rings over it only add clutter
            const int rr=fr*(k*23)/69;
            int count=0;
            const auto* ring=radargeometry::ringFor(rr,count);
            if (ring) {
                const bool thick = W>=400;       // layout A: 2 px rings (each table point also paints the pixel inward)
                auto plot=[&](int x,int y,int cov){
                    if(y<s.y0 || y>=s.y0+s.h || x<s.lo || x>=s.hi)return;
                    auto& dst=s.px[(y-s.y0)*s.stride+(x-s.lo)];
                    dst=ui::Canvas::mix(dst,pal::EDGE,cov,16);
                };
                int first=0;                     // tables are sorted by row: binary-search the first row this strip can touch
                { int lo2=0,hi2=count; const int want=s.y0-1-fcy; while(lo2<hi2){const int mid=(lo2+hi2)/2; if(ring[mid].y<want)lo2=mid+1; else hi2=mid;} first=lo2; }
                for (int i=first;i<count;++i) {
                    const int ry=ring[i].y, rx=ring[i].x;
                    if (fcy+ry >= s.y0+s.h+1) break; // sorted rows (+1: the inward pixel sits one row closer)
                    plot(fcx+rx, fcy+ry, ring[i].coverage);
                    if (thick) {
                        const int ax = rx<0?-rx:rx, ay = ry<0?-ry:ry;
                        const int ix = rx - (ax>=ay ? (rx>0?1:(rx<0?-1:0)) : 0), iy = ry - (ax<ay ? (ry>0?1:(ry<0?-1:0)) : 0);
                        plot(fcx+ix, fcy+iy, ring[i].coverage);
                    }
                }
            } else { // no table and no cache storage: the slow trig path (counted; tests require it unused)
                radargeometry::fallbackCalls()++;
                for (int a=0;a<1440;a++){ const double t=a*3.14159265/720.0;
                    pt(s, fcx+(int)(rr*std::cos(t)+0.5), fcy+(int)(rr*std::sin(t)+0.5), pal::EDGE); }
            }
        }
        if(sc.video && W>=400){                                              // a clip in the dial (device-supplied)
            videoInto(s,*sc.video,sc.now,fcx,fcy,fr-1);
        } else if(cvlt && W>=400){                                           // the whole CYD seal (face, figure, circles, runes) on the wide radar
            bitmapInto(s,fcx,fcy,fr-1,ui::BIG,ui::BIG_W,ui::BIG_H);
        } else if(cvlt || mascot || sigil || (orbit && !picture))crewArt(s,fcx,fcy,fr,cvlt?1:orbit?2:sigil?3:0,100);   // compact panels keep their pinned art
        const themepack::Emblem* e = pal::emblem(sc.theme);
        if (e && pal::centrepiece(sc.theme) == pal::CP_EMBLEM && !orbit) {
            emblemInto(s, *e, fcx, fcy, fr*72/100);         // bitmap themes keep their emblem
        } else if(!clean && pal::showHeptagram(sc.theme)) {   // theme.json "heptagram":"off"
            const int h7=fr*72/100; int vx[7], vy[7];       // delicate heptagram, verts from east
            const auto* star = h7==73 ? radargeometry::star73 : h7==61 ? radargeometry::star61 : h7==49 ? radargeometry::star49 : h7==19 ? radargeometry::star19 : nullptr;
            for (int i=0;i<7;i++) {
                if (star) { vx[i]=fcx+star[i].x; vy[i]=fcy+star[i].y; }
                else { const double t=i*2.0*3.14159265/7.0;
                    vx[i]=fcx+(int)(h7*std::cos(t)); vy[i]=fcy+(int)(h7*std::sin(t)); }
            }
            int kk=0; for (int n=0;n<7;n++){ const int nk=(kk+3)%7; line(s,vx[kk],vy[kk],vx[nk],vy[nk],pal::EDGE_LIT); kk=nk; }
        }
        if(sty!=ui::SW_RADAR)drawSweepStyle(s,sty,fcx,fcy,fr,sc.now);                   // the chosen search, over the artwork
        if (W>=400 && fr>=42 && ringKind(sc.theme)==RING_RUNES) {   // under r 42 the 11 px glyphs would collide // the runic ring: 2x glyphs, lit by the sweep
            const int R=runeRingRadius(fr);
            for (int k=0;k<kRunes;k++) {
                int rx,ry; runePos(k,R,rx,ry);
                const int gx=fcx+rx, gy=fcy+ry;
                if (gy+6<s.y0 || gy-6>=s.y0+s.h || gx+6<=s.lo || gx-6>=s.hi) continue;
                const int lv=sc.animateSweep?touchLevel(tc,rx,ry):0;
                const uint16_t ink=lv?ui::Canvas::mix(pal::EDGE_LIT,pal::BRIGHT,lv,kTailLevels):pal::EDGE_LIT;
                const uint8_t* g=ui::runeBits(k);
                for (int j=0;j<ui::RUNE_S;j++) {
                    const int ry0=gy-5+j*2;
                    if (ry0+2<=s.y0 || ry0>=s.y0+s.h) continue;           // this glyph row is outside the strip
                    for (int i=0;i<ui::RUNE_S;) {                          // one box per run of set pixels
                        if (!((g[j]>>(ui::RUNE_S-1-i))&1)) { i++; continue; }
                        int n=1; while (i+n<ui::RUNE_S && ((g[j]>>(ui::RUNE_S-1-(i+n)))&1)) n++;
                        box(s,gx-5+i*2,ry0,n*2,2,ink);
                        i+=n;
                    }
                }
            }
        }
        if (W>=400 && fr>=42 && ringKind(sc.theme)==RING_STARS) {  // the galaxy's stars: little sparkles on the ring, flaring as the sweep passes
            const int R=runeRingRadius(fr);
            const uint16_t hue[3]={pal::ICE,pal::MAGENTA,pal::AMBER};
            for (int k=0;k<kRunes;k++) {
                int rx,ry; runePos(k,R,rx,ry);
                const int gx=fcx+rx, gy=fcy+ry;
                const int lv=sc.animateSweep?touchLevel(tc,rx,ry):0;
                const uint16_t ink=lv?ui::Canvas::mix(hue[k%3],pal::BRIGHT,lv,kTailLevels):hue[k%3];
                const int arm=((k&1)?2:3)+(lv?1:0);                 // alternate big and small, swell when lit
                box(s,gx-arm,gy,2*arm+1,1,ink); box(s,gx,gy-arm,1,2*arm+1,ink);
                box(s,gx-1,gy-1,3,3,ink);
            }
        }
        if(!clean && !sc.animateSweep) line(s, fcx, fcy, fcx + fr*4/5, fcy - fr*7/20, pal::WITCH);   // static ray
        if((clean||sc.animateSweep)&&sty==ui::SW_RADAR)radarNeedle(s,fcx,fcy,fr,sc.animateSweep?sweepAngle(sc.now):uint16_t(384));   // over the artwork
        if(cvlt){box(s,fcx-2,fcy,5,1,pal::DIM);box(s,fcx,fcy-2,1,5,pal::DIM);}
        if(!cvlt && !mascot && !sigil && !logo){box(s, fcx-5, fcy, 11, 1, pal::BRIGHT); box(s, fcx, fcy-5, 1, 11, pal::BRIGHT);}  // centre cross
        // Markers are clipped to the radar box: a rim contact's marker, halo and outline would otherwise reach up to
        // 3 px past it, onto a neighbouring piece that the radar's repaint region does not cover.
        const auto mbox = [&](int x, int y, int w, int h, uint16_t c) {
            const int x0 = std::max(x, radar.x), y0 = std::max(y, radar.y);
            const int x1 = std::min(x + w, radar.x + radar.w), y1 = std::min(y + h, radar.y + radar.h);
            if (x1 > x0 && y1 > y0) box(s, x0, y0, x1 - x0, y1 - y0, c);
        };
        for (int i=0, nb=pal::showContacts(sc.theme)?sc.nBlips:0;i<nb;i++){   // theme.json "contacts":"off"; pre-projected contacts -> field markers
            const FieldBlip& b = sc.blips[i];
            const Marker m = placeMarker(b.bearing, b.dist, b.band, sc.now - b.lastSeen, fr);
            if (m.shown && m.band>=0 && m.band<3) {    // small SQUARE markers, not round dots
                if (sc.animateSweep) {                  // live: bigger, and flaring while the sweep is on them
                    const BlipLook lk{ m.sizePx + (W >= 400 ? 2 : 1), touchLevel(tc, m.dx, m.dy) };
                    const int sq = lk.size, px = fcx + m.dx, py = fcy + m.dy;
                    uint16_t ink = band[m.band];
                    if (lk.flare) {
                        const uint16_t halo = ui::Canvas::mix(pal::VOID, ink, lk.flare, kTailLevels * 2);
                        mbox( px - sq/2 - 2, py - sq/2, sq + 4, sq, halo);       // plus-shaped glow, soft corners
                        mbox( px - sq/2, py - sq/2 - 2, sq, sq + 4, halo);
                        ink = ui::Canvas::mix(ink, pal::BRIGHT, lk.flare, kTailLevels);
                    }
                    if (cvlt || mascot || orbit || sigil || logo) mbox( px - sq/2 - 1, py - sq/2 - 1, sq + 2, sq + 2, pal::VOID);
                    mbox( px - sq/2, py - sq/2, sq, sq, ink);
                } else {
                    const int sq = m.sizePx; if(cvlt || mascot || orbit || sigil || logo)mbox(fcx+m.dx-sq/2-1,fcy+m.dy-sq/2-1,sq+2,sq+2,pal::VOID); mbox( fcx+m.dx-sq/2, fcy+m.dy-sq/2, sq, sq, band[m.band]);
                }
            }
        }
    }

    // spectrum (design #1, readable): ONE bar per channel, 1:1 with the fixed
    // 21-channel plan (bar i = channels[i], no resampling/clumping). The colour
    // split is the TRUE band boundary -- bars 0..kCh24-1 (13) are 2.4 GHz
    // (MAGENTA), kCh24..20 (8) are 5 GHz (ICE), so the divider lands at bar 13.
    // Width/pitch derive from the spectrum band so it fits 480 and 320 alike; a
    // thin divider + a label under each group read it as data, not vibe.
    // The bars sit in the spectrum piece: a label band under them and a gap above the tallest
    // (Waveshare: inset 1 px, band 14, gap 4; CYD: band 11, gap 7) -- today's numbers at the built-in size.
    const uieng::Rect sp = L.spectrum;
    if (sp.w <= 0 || sp.h <= 0) return;   // hidden: nothing below this draws
    const bool wideSpec = W >= 400;
    const int specBand = wideSpec ? 14 : 11, specGap = wideSpec ? 4 : 7;
    const int specX = sp.x + (wideSpec ? 1 : 0), specW = sp.w - (wideSpec ? 3 : 0);
    struct { int barBase, barMax; } hs{ sp.y + sp.h - specBand, sp.h - specBand - specGap };
    const int sx0   = specX;
    const int pitch = (specW / kChannels >= 2) ? specW / kChannels : 2;
    const int bw    = (pitch > 3) ? pitch - 2 : (pitch > 2 ? pitch - 1 : 1);   // readable bar, small gap (don't merge)
    if (fx) fxSpectrumBack(s, sx0, kChannels * pitch, hs.barBase, hs.barMax);
    if (sc.channels && sc.nChannels == kChannels)
        for (int i = 0; i < kChannels; i++) {
            int a = sc.channels[i]; a = a < 0 ? 0 : (a > 100 ? 100 : a);
            const int x = sx0 + i * pitch, hgt = a * hs.barMax / 100;
            if (fx) fxSpectrumBar(s, x, bw, hs.barBase, hs.barMax, hgt, sc.fx.peak[i], i < kCh24 ? pal::MAGENTA : pal::ICE);
            box(s, x, hs.barBase - hgt, bw, hgt, i < kCh24 ? pal::MAGENTA : pal::ICE);
        }
    if (fx) fxBaseline(s, sx0, kChannels * pitch, hs.barBase, sc.now);
    const int boundX = sx0 + kCh24 * pitch;                   // 2.4 | 5 GHz split (start of bar 13)
    box(s, boundX - 1, hs.barBase - hs.barMax, 1, hs.barMax, pal::EDGE);   // thin band divider
    const int labY = sp.y + sp.h - 8;
    const bool shortLab = pitch < 4;                           // the narrow right-hand column
    txt(s, sx0,        labY, shortLab ? "2.4G" : "2.4 GHZ", 1, pal::DIM);   // under the 2.4 GHz (pink) group
    txt(s, boundX + 2, labY, shortLab ? "5G" : "5 GHZ", 1, pal::DIM);   // under the 5 GHz (cyan) group
    // nav bar + STOP/REC drawn by drawChrome above (shared design-1 chrome).
}

// The scene, then the alert card over it: by default LOW/MED over the hero, HIGH over everything; a theme's card
// rect (plan 5a) moves it. Both engine panels (the CYD engine build since plan 5a).
inline void composeStrip(S& s, int W, int H, const ScanScene& sc) {
    resetText();   // the alert words draw in the built-in 5x7 unless the card names a font (drawAlertCard)
    const int lvl = alertLevel(sc.alert);
    if (lvl) {
        const uieng::Rect card = alertCardRect(W, H, sc.alert.conf);
        const bool inside = s.lo >= card.x && s.hi <= card.x + card.w && s.y0 >= card.y && s.y0 + s.h <= card.y + card.h;
        if (!inside) { composeStripScene(s, W, H, sc); drawEffects(s, W, H, sc.alert); }   // a window wholly inside the card never shows the scene
        resetText();                                                 // the scene's look does not reach the alert words
        drawAlertCard(s, sc, W, card);
        return;
    }
    composeStripScene(s, W, H, sc);
}

// --- strip compositor: small buffer, compose-then-emit ------------------------
class Compositor {
public:
    static constexpr int MAXW    = 480;
    static constexpr int STRIP_H = 16;
    static constexpr int BUF_BYTES = MAXW * STRIP_H * 2;   // 15,360

    void renderRows(int W, int H, const ScanScene& sc, int y0, int y1, Sink& sink) {
        if (y0 < 0) y0 = 0; if (y1 > H) y1 = H;
        for (int sy = y0; sy < y1; sy += STRIP_H) {
            const int sh = (sy + STRIP_H > y1) ? (y1 - sy) : STRIP_H;
            S s{buf_, W, sy, sh};
            composeStrip(s, W, H, sc);        // compose the whole strip from scene
            sink.strip(0, sy, W, sh, buf_);   // then hand it off, once
        }
    }
    void renderFull(int W, int H, const ScanScene& sc, Sink& sink) { renderRows(W,H,sc,0,H,sink); }
    void renderRegion(int W, int H, const ScanScene& sc, uieng::Rect r, Sink& sink) {
        renderRows(W, H, sc, (r.y/STRIP_H)*STRIP_H, r.y + r.h, sink);   // snap to strip grid
    }
private:
    uint16_t buf_[MAXW * STRIP_H];
};

}  // namespace scanr
