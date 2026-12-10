// engine_adapter.cpp -- device glue for the whole UI engine. See engine_adapter.h.
//
// Compiled always (device/*.cpp), but its body exists only under the opt-in so
// legacy targets carry none of it.
#include "sound.h"
#include "engine_adapter.h"
#include <new>

#if defined(UMBRAVOX_SCAN_ENGINE)

#include <Arduino.h>
#include "poi.h"
#include "ble_bridge.h"
#include "logging.h"
#include "alertlog.h"
#include "alert_gate.h"
#include <esp_heap_caps.h>
#include "touch.h"
#include "../ui/pending_hit.h"
#include "../ui/frame_present.h"
#include "panel_dma.h"
#include <Arduino_GFX_Library.h>
#include "../ui/layout_engine.h"
#include "../ui/router.h"
#include "../ui/project.h"
// every screen's pure core (render + present), shared from ui/
#include "../ui/scan_present.h"
#include "../ui/scan_frame.h"
#if defined(UMBRAVOX_V2)
#include "../ui/v2/draw.h"      // v2draw::chromeOf
#include "../ui/v2/frame.h"     // v2frame::slice
#include "../ui/v2/project.h"   // v2proj::codex/echoes/omens/files (the theme's row count)
#include "../ui/v2/runner.h"    // v2run::fileSelectIndex, v2run::alertDetailPage (stage 4b)
#endif
#include "../ui/domain_present.h"
#include "../ui/codex_present.h"
#include "../ui/menu_present.h"
#include "../ui/mesh_present.h"
#include "../ui/omens_present.h"
#include "../ui/echoes_present.h"
#include "../ui/attune_present.h"
#include "../ui/aspect_present.h"
#include "../ui/detail_present.h"
#include "../ui/files_present.h"
#include "../ui/files.h"
// The built-in themes that play an animated radar clip compiled into flash: COSMIC MUFFIN (a colour radar.vid, tools/gif2radar.py, from
// ui/art/cosmic-muffin.gif) and CVLT OF BAPH0MAU5 (the owner's grey-level radar.vid, drawn in the theme's colours).
// Each is parsed once with the same themepack::parseClip a pack's radar.vid goes through; if that ever fails the theme keeps its
// still picture, which is also what compact panels and the legacy CYD canvas show.
#include "cosmic_muffin_clip.h"
#include "cvlt_clip.h"
#include "../ui/themepack.h"
static const scanr::RadarVideo* builtinVideo(uint8_t theme) {
    struct Slot { scanr::RadarVideo v; int state; };        // state: 0 not parsed yet, 1 ok, 2 refused
    static Slot muffin{}, cvlt{};
    Slot* sl; const uint8_t* data; size_t len; const char* name;
    if (theme == pal::TH_COSMICMUFFIN) { sl = &muffin; data = COSMIC_CLIP; len = sizeof COSMIC_CLIP; name = "COSMIC MUFFIN"; }
    else if (theme == pal::TH_BAPH0MAU5) { sl = &cvlt; data = CVLT_CLIP; len = sizeof CVLT_CLIP; name = "CVLT OF BAPH0MAU5"; }
    else return nullptr;
    if (sl->state == 0) {
        themepack::Clip c{}; char why[64];
        if (themepack::parseClip(data, len, c, why, sizeof why)) { sl->v = scanr::RadarVideo{ c.w, c.h, c.frames, c.fps, c.px, c.pal }; sl->state = 1; }
        else { Serial.printf("theme: built-in %s clip refused (%s)\n", name, why); sl->state = 2; }
    }
    return sl->state == 1 ? &sl->v : nullptr;
}

namespace engineadapter {
namespace {
bool sweepOn_ = true;   // bench only (V2SWEEP): false freezes the Scan sweep; never saved

Arduino_TFT* gfx_ = nullptr;
int          W_ = 0, H_ = 0;
alignas(4) uint16_t buf_[480 * 16];        // ONE shared strip buffer for every screen (also the DMA push's ping-pong)
bool         dmaStalled_ = false;          // a DMA block never reached the panel (panel_dma.h): repaint the frame
uint32_t     sliceTransferUs_ = 0, sliceCompareUs_ = 0;
uinav::Screen cur_ = uinav::Screen::Scan;  // the screen currently composed
uinav::Router router_;                     // navigation authority (remembers DETAIL origin)
scanr::Rec sceneRec_ = scanr::Rec::Off;
inputevents::PendingHit pendingHit_;
settingsctl::ForgetArm forgetArm_;   // two-tap confirm for PAIRED PHONES
bool holdToBridge_ = false;   // a long press on the header bridge chip is waiting to navigate
#if defined(UMBRAVOX_V2)
const V2Hooks* v2_ = nullptr; // the 2.0 runner (device/v2dev.cpp); null: today's behaviour
bool v1Chrome_ = false;       // today's chrome shows instead of the blocks (Scan alert takeover, a v1 layout pack)
bool v2Owned() { return v2_ && !v1Chrome_; }   // the runner draws the whole screen (not the fallback)
}  // namespace
void drainV1();
namespace {
void v2Over(scanr::S& s) { if (v2_) v2_->over(s, v1Chrome_); }
void v2Over(const uint16_t* b, int sy, int sh, int lo, int hi) {   // a staged strip or window, in place
    scanr::S s{const_cast<uint16_t*>(b), W_, sy, sh, lo, hi};
    v2Over(s);
}
#endif
uint32_t inputEpoch_ = 0;
framepresent::Frame frame_;
bool buffered_ = false;
int stagedY0_=0, stagedY1_=0;
bool entryTiming_=false;
uint32_t entryAt_=0;
// Interaction burst: a screen enter/change, a wake, a theme change, or a touch
// that dispatched a hit all produce a NEW state the user is waiting to see. For
// that one repaint, service() widens its composition budget. The staged frame
// stays invisible until composition completes, then changed regions transfer;
// it clears when the frame completes, so idle/animation falls back to the
// steady slice and the single core's capture time is not starved continuously.
bool burst_ = false;
scanpres::PresentMetrics metrics_;         // adapter-level render timing (for /perf)

// one engine per screen -- just scheduler/transition/double Store, no compositor
scanpres::Engine  eScan_;
dompres::DomainEngine eDomain_;
codpres::CodexEngine  eCodex_;
menpres::MenuEngine   eMenu_;
mshpres::MeshEngine   eMesh_;
omnpres::OmenEngine   eOmens_;
ui::Omen alertDetail_;
alertgate::Latch alert_;         // a tap dismisses the alert takeover; it stays hidden while the same alert is re-detected
// The snapshot's alert (a filled State): feeds the gate and latches what the screen shows. Touch dispatch reads the latch
// (alert_.takeover/dismiss), never this: main.cpp dispatches touch once before it fills the State's alert, and an empty
// State fed to the gate reads as "the alert ended" and undoes a dismissal (ui/alert_gate.h).
bool alertShown(const ui::State& s) {
    return alert_.frame(alertgate::Alert{s.alertActive, s.alertThreat, s.alertConf == ui::CONF_HIGH, s.alertName, s.alertConf});
}
bool alertDetailOpen_=false;
int alertDetailPage_=0;
echpres::EchoEngine   eEchoes_;
atnpres::AttuneEngine eAttune_;
asppres::AspectEngine eAspect_;
displayctl::State display_;
settingsctl::State settings_;
int pendingSensitivity_=-1;
detpres::DetailEngine eDetail_;
flspres::FilesEngine  eFiles_;

struct PanelSink : scanr::Sink {
    void strip(int x, int y, int w, int h, const uint16_t* px) override {
        const uint32_t t = micros();
        gfx_->startWrite();
        gfx_->writeAddrWindow((int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h);
        gfx_->writePixels(const_cast<uint16_t*>(px), (uint32_t)w * h);
        gfx_->endWrite();
        sliceTransferUs_ += micros() - t;
    }
};
PanelSink sink_;

uinav::Screen toNav(uint8_t sc) {
    switch (sc) {
        case ui::SCR_DOMAIN: return uinav::Screen::Domain;
        case ui::SCR_CODEX:  return uinav::Screen::Codex;
        case ui::SCR_GRIMOIRE: return uinav::Screen::Menu;
        case ui::SCR_MESH:   return uinav::Screen::Mesh;
        case ui::SCR_OMENS:  return uinav::Screen::Omens;
        case ui::SCR_ECHOES: return uinav::Screen::Echoes;
        case ui::SCR_ATTUNE: return uinav::Screen::Attune;
        case ui::SCR_ASPECT: return uinav::Screen::Aspect;
        case ui::SCR_DETAIL: return uinav::Screen::Detail;
        case ui::SCR_FILES:  return uinav::Screen::Files;
        default:             return uinav::Screen::Scan;
    }
}
uint8_t fromNav(uinav::Screen s) {
    switch (s) {
        case uinav::Screen::Domain: return ui::SCR_DOMAIN;
        case uinav::Screen::Codex:  return ui::SCR_CODEX;
        case uinav::Screen::Menu:   return ui::SCR_GRIMOIRE;
        case uinav::Screen::Mesh:   return ui::SCR_MESH;
        case uinav::Screen::Omens:  return ui::SCR_OMENS;
        case uinav::Screen::Echoes: return ui::SCR_ECHOES;
        case uinav::Screen::Attune: return ui::SCR_ATTUNE;
        case uinav::Screen::Aspect: return ui::SCR_ASPECT;
        case uinav::Screen::Detail: return ui::SCR_DETAIL;
        case uinav::Screen::Files:  return ui::SCR_FILES;
        default:                    return ui::SCR_SCAN;
    }
}

// Compose one screen's dirty rows into the shared buffer and push them.
template <class Scene, class CS>
void renderSliceT(const Scene& sc, int y0, int y1, CS cs, int wlo = 0, int whi = -1) {
    if(y0<stagedY0_)stagedY0_=y0;
    if(y1>stagedY1_)stagedY1_=y1;
    // A column window (sweep-only frame) composes and stages just those columns, but only against a valid
    // panel mirror: with no mirror the whole frame must be repainted.
    const bool win = whi > wlo && (!buffered_ || frame_.valid());
    for (int sy = y0; sy < y1; sy += 16) {
        const int sh = (sy + 16 > y1) ? (y1 - sy) : 16;
        // Compose hot drawing primitives in internal SRAM, then copy sequentially
        // to PSRAM. Never expose the partially composed frame to the panel.
        scanr::S s = win ? scanr::S{ buf_, W_, sy, sh, wlo, whi } : scanr::S{ buf_, W_, sy, sh };
#if defined(UMBRAVOX_V2)
        if (!v2Owned()) cs(s, W_, H_, sc);   // the fallback shows today's screen (the one left behind)
        v2Over(s);
#else
        cs(s, W_, H_, sc);
#endif
        if (buffered_) {
            const uint32_t t=micros();
            if (win) frame_.stageWindow(sy,buf_,sh,wlo,whi-wlo);
            else frame_.stage(sy,buf_,sh);
            sliceCompareUs_ += micros()-t;
        }
        else if (win) sink_.strip(wlo, sy, whi-wlo, sh, buf_);
        else sink_.strip(0, sy, W_, sh, buf_);
    }
}

// Detail: its text is formatted once per slice (one DetailText on this frame), not once per 16-row strip.
void renderDetail(int y0, int y1) {
    const detr::DetailScene& sc = eDetail_.scene();
    detr::DetailText dt; detr::detailText(sc, dt);
    renderSliceT<detr::DetailScene>(sc, y0, y1, [&dt](scanr::S& s, int w, int h, const detr::DetailScene& x) { detr::composeStrip(s, w, h, x, dt); });
}

// SCAN: the shared slice loop (ui/scan_frame.h) chooses regions, the radar window or whole strips; this stage
// sends what it composed to the PSRAM frame (timed as compare) or, with no frame, straight to the panel.
struct ScanStage {
    void full(int sy, const uint16_t* b, int sh) {
#if defined(UMBRAVOX_V2)
        v2Over(b, sy, sh, 0, W_);
#endif
        if (buffered_) { const uint32_t t=micros(); frame_.stage(sy,b,sh); sliceCompareUs_ += micros()-t; }
        else sink_.strip(0, sy, W_, sh, b);
    }
    void window(int sy, const uint16_t* b, int sh, int lo, int w) {
#if defined(UMBRAVOX_V2)
        v2Over(b, sy, sh, lo, lo + w);
#endif
        if (buffered_) { const uint32_t t=micros(); frame_.stageWindow(sy,b,sh,lo,w); sliceCompareUs_ += micros()-t; }
        else sink_.strip(lo, sy, w, sh, b);
    }
    void region(int sy, const uint16_t* b, int sh, int lo, int w, int id) {
#if defined(UMBRAVOX_V2)
        v2Over(b, sy, sh, lo, lo + w);
#endif
        if (buffered_) { const uint32_t t=micros(); frame_.stageRegion(sy,b,sh,lo,w,id); sliceCompareUs_ += micros()-t; }
        else sink_.strip(lo, sy, w, sh, b);
    }
};

// FRAMELOG's accumulators live in PSRAM just past the end of the back frame (begin() allocates them with it), so
// they cost no internal RAM: the ws-c5-35-engine .dram0.bss is at its cap. Null when there is no PSRAM frame.
struct FrameLogState { bool on; uint32_t drawn, us, lastAt; bool have; FrameRec rec; uint32_t cus; bool redraw; int16_t band0, band1, bandx0, bandx1, bandparts; };
static_assert(alignof(alertrepeat::Table) <= alignof(FrameLogState), "the repeat table sits right after FRAMELOG's state");
FrameLogState* flogState() { return buffered_ ? reinterpret_cast<FrameLogState*>(frame_.rows(H_)) : nullptr; }
#if defined(UMBRAVOX_V2)
// V2REDRAW's band (or rect: bandx0..bandx1-1 of its rows) marked again for the next frame.
void v2RedrawRect(const FrameLogState& f) { v2_->invalidateRect(f.bandx0, f.band0, f.bandx1, f.band1, f.bandparts); }
#endif

void renderScan(int y0, int y1) {
    if(y0<stagedY0_)stagedY0_=y0;
    if(y1>stagedY1_)stagedY1_=y1;
    ScanStage st;
    uimeter::Count n;               // counted for FRAMELOG (plan 5c); no static state: the ws .bss is at its cap
    scanframe::slice(eScan_, eScan_.scene(), W_, H_, y0, y1, buf_, !buffered_ || frame_.valid(), st, n);
    if (FrameLogState* fl = flogState(); fl && fl->on) fl->drawn += n.drawn;
}

// Bind taps to the rows actually presented, not the next live collection.
char visibleKeys_[ui::MAX_SIGHTS][20]{};
int visibleRows_=0;
void saveVisibleRows() {
    visibleRows_=0;
    if(cur_==uinav::Screen::Codex){const auto& sc=eCodex_.scene();
        for(int i=0;i<sc.nRows && i<ui::MAX_SIGHTS;++i)
            snprintf(visibleKeys_[visibleRows_++],20,"%s",sc.rows[i].key);
    } else if(cur_==uinav::Screen::Omens){const auto& sc=eOmens_.scene();
        if(!sc.detail)for(int i=0;i<sc.nRows && i<ui::MAX_SIGHTS;++i)
            snprintf(visibleKeys_[visibleRows_++],20,"%s",sc.rows[i].key);
    } else if(cur_==uinav::Screen::Domain){const auto& sc=eDomain_.scene();
        for(int i=0;i<sc.nRows && i<ui::MAX_SIGHTS;++i)
            snprintf(visibleKeys_[visibleRows_++],20,"%s",sc.rows[i].key);
    }
}

}  // namespace

uint8_t uiScreenOf(int navScreen) { return fromNav((uinav::Screen)navScreen); }
int navScreenOf(uint8_t uiScreen) { return (int)toNav(uiScreen); }

void begin(Arduino_TFT* gfx, int W, int H) {
    gfx_ = gfx; W_ = W; H_ = H; stagedY0_=H; stagedY1_=0;
    {   // The header bridge chip: tap toggles the bridge, a hold jumps to its settings card.
        const auto chip = uieng::chrome(W, H).bridge;
        touch::setHoldTarget(chip.x, chip.y, chip.w, chip.h);
    }
    auto* front = static_cast<uint16_t*>(heap_caps_malloc(W*H*2, MALLOC_CAP_SPIRAM));
    auto* back = static_cast<uint16_t*>(heap_caps_malloc(W*H*2 + sizeof(FrameLogState) + sizeof(alertrepeat::Table), MALLOC_CAP_SPIRAM));   // + FRAMELOG's state + the alert repeat table
    buffered_ = front && back;
    if (buffered_) { frame_.begin(front, back, W, H); *flogState() = FrameLogState{}; new (flogState() + 1) alertrepeat::Table(); }
    else { free(front); free(back); Serial.println("ui: frame allocation failed; progressive fallback"); }
#if defined(WS_C5_35) || defined(WS_C5_28)
    if (buffered_) Serial.printf("panel: DMA push %s\n", paneldma::begin(buf_, sizeof buf_) ? "on" : "off");
#endif
    eScan_.reset(W, H); eDomain_.reset(W, H); eCodex_.reset(W, H); eMenu_.reset(W, H);
    eMesh_.reset(W, H); eOmens_.reset(W, H); eEchoes_.reset(W, H); eAttune_.reset(W, H);
    eAspect_.reset(W, H); eDetail_.reset(W, H); eFiles_.reset(W, H);
    metrics_.clear();
}

void enter(uint8_t uiScreen) {
    entryTiming_=true; entryAt_=millis();
    cur_ = toNav(uiScreen);
    router_.setScreen(cur_);
    switch (cur_) {
        case uinav::Screen::Scan:   eScan_.enter(); break;
        case uinav::Screen::Domain: eDomain_.enter(); break;
        case uinav::Screen::Codex:  eCodex_.enter(); break;
        case uinav::Screen::Menu:   eMenu_.enter(); break;
        case uinav::Screen::Mesh:   eMesh_.enter(); break;
        case uinav::Screen::Omens:  alertDetailOpen_=false;alertDetailPage_=0;eOmens_.enter(); break;
        case uinav::Screen::Echoes: eEchoes_.enter(); break;
        case uinav::Screen::Attune: eAttune_.enter(); break;
        case uinav::Screen::Aspect: eAspect_.enter(); break;
        case uinav::Screen::Detail: eDetail_.enter(); break;
        case uinav::Screen::Files:  eFiles_.enter(); break;
    }
    pendingHit_.cancel(); ++inputEpoch_; touch::newScreen();
    burst_ = true;                              // paint the entered screen fast (2-pass burst)
}
void wake() { frame_.invalidate(); enter(fromNav(cur_)); }   // wake the current screen, including MENU and sub-screens
void themeChanged() {
    // a theme change repaints whatever is current
    switch (cur_) {
        case uinav::Screen::Scan:   eScan_.themeChanged(); break;
        case uinav::Screen::Aspect: eAspect_.themeChanged(); break;
        default: enter(fromNav(cur_)); break;   // force a full repaint via re-enter (sets burst_)
    }
    burst_ = true;
#if defined(UMBRAVOX_V2)
    if (v2Owned()) v2_->invalidate();   // a v2-owned screen's block signatures do not include the palette (stage 6b, plan decision 1)
#endif
}
void cancelInput() { pendingHit_.cancel(); touch::cancelPresses(); }
void invalidatePanel() { frame_.invalidate(); }

void leave() {
    switch (cur_) {
        case uinav::Screen::Scan:   eScan_.leave(); break;
        case uinav::Screen::Domain: eDomain_.leave(); break;
        case uinav::Screen::Codex:  eCodex_.leave(); break;
        case uinav::Screen::Menu:   eMenu_.leave(); break;
        case uinav::Screen::Mesh:   eMesh_.leave(); break;
        case uinav::Screen::Omens:  eOmens_.leave(); break;
        case uinav::Screen::Echoes: eEchoes_.leave(); break;
        case uinav::Screen::Attune: eAttune_.leave(); break;
        case uinav::Screen::Aspect: eAspect_.leave(); break;
        case uinav::Screen::Detail: eDetail_.leave(); break;
        case uinav::Screen::Files:  eFiles_.leave(); break;
    }
    pendingHit_.cancel(); ++inputEpoch_; touch::newScreen();
    frame_.invalidate();
    if (gfx_) gfx_->fillScreen(RGB565_BLACK);
}

bool acceptsTouch() {
#if defined(UMBRAVOX_V2)
    if (v2Owned() && !v2_->entryShown()) return false;   // stage-3 minor M6: not before the runner's entry frame is shown
#endif
    switch (cur_) {
        case uinav::Screen::Scan:   return eScan_.acceptsTouch();
        case uinav::Screen::Domain: return eDomain_.acceptsTouch();
        case uinav::Screen::Codex:  return eCodex_.acceptsTouch();
        case uinav::Screen::Menu:   return eMenu_.acceptsTouch();
        case uinav::Screen::Mesh:   return eMesh_.acceptsTouch();
        case uinav::Screen::Omens:  return eOmens_.acceptsTouch();
        case uinav::Screen::Echoes: return eEchoes_.acceptsTouch();
        case uinav::Screen::Attune: return eAttune_.acceptsTouch();
        case uinav::Screen::Aspect: return eAspect_.acceptsTouch();
        case uinav::Screen::Detail: return eDetail_.acceptsTouch();
        case uinav::Screen::Files:  return eFiles_.acceptsTouch();
    }
    return true;
}
// The current v1 engine's frame (today's pending()).
static bool v1EnginePending() {
    switch (cur_) {
        case uinav::Screen::Scan:   return eScan_.pending();
        case uinav::Screen::Domain: return eDomain_.pending();
        case uinav::Screen::Codex:  return eCodex_.pending();
        case uinav::Screen::Menu:   return eMenu_.pending();
        case uinav::Screen::Mesh:   return eMesh_.pending();
        case uinav::Screen::Omens:  return eOmens_.pending();
        case uinav::Screen::Echoes: return eEchoes_.pending();
        case uinav::Screen::Attune: return eAttune_.pending();
        case uinav::Screen::Aspect: return eAspect_.pending();
        case uinav::Screen::Detail: return eDetail_.pending();
        case uinav::Screen::Files:  return eFiles_.pending();
    }
    return false;
}
// A frame is pending: on a screen the runner owns, the runner's (main.cpp snapshots, and so presents, only between
// frames, as v1 does); else today's v1 engine's.
bool pending() {
#if defined(UMBRAVOX_V2)
    return v2frame::framePending(v2Owned(), v1EnginePending(), v2_ && v2_->pending());
#else
    return v1EnginePending();
#endif
}

void snapshot(const ui::Nav& nav, const ui::State& s, const scanr::GnssFix& gps,
              scanr::Rec rec, bool hasCell, int batt, uint32_t now, bool pmuOk, bool charging) {
    sceneRec_ = rec;
    uiproj::Chrome c; c.gps = gps; c.rec = rec; c.hasCell = hasCell; c.batt = batt; c.now = now; c.pmuOk = pmuOk; c.charging = charging; c.poi = poi::status(now);
    switch (cur_) {
        case uinav::Screen::Scan:   uiproj::scan(eScan_.back(), s, c, alertShown(s)); eScan_.back().animate(sweepOn_); eScan_.back().fx(true);
            if (!pal::clip(s.set.theme)) { if (const scanr::RadarVideo* v = builtinVideo(s.set.theme)) eScan_.back().video(v); }   // a built-in with a compiled-in clip (muffin, CVLT) plays it unless an SD pack overrides it
            eScan_.back().sweep(s.set.sweep); eScan_.commit();
            break;
        case uinav::Screen::Domain:
#if defined(UMBRAVOX_V2)
            if (v2_ && (v2_->listRows() > 0 || v2_->mapRadius() > 0)) {   // the theme's rows and its map block's radius
                const auto lay = uieng::domain(W_, H_);
                const int rows = v2_->listRows() > 0 ? v2_->listRows() : std::max(0, uieng::domainRowBands(lay) - 1);
                const int radius = v2_->mapRadius() > 0 ? v2_->mapRadius() : domr::radarGeom(lay.map).r;
                v2proj::domain(eDomain_.back(), s, c, rows, radius); eDomain_.commit(); break;
            }
#endif
            uiproj::domain(eDomain_.back(), s, c, W_, H_); eDomain_.commit(); break;
        case uinav::Screen::Codex:
#if defined(UMBRAVOX_V2)
            if (v2_ && v2_->listRows() > 0) { v2proj::codex(eCodex_.back(), s, c, v2_->listRows()); eCodex_.commit(); break; }   // the theme's rows
#endif
            uiproj::codex(eCodex_.back(), s, c, W_, H_);   eCodex_.commit();  break;
        case uinav::Screen::Menu:
#if defined(UMBRAVOX_V2)
            if (v2_) { v2proj::menu(eMenu_.back(), s, c); eMenu_.commit(); break; }   // equal to uiproj::menu (stage 6a)
#endif
            uiproj::menu(eMenu_.back(), s, c);     eMenu_.commit();   break;
        case uinav::Screen::Mesh:
#if defined(UMBRAVOX_V2)
            if (v2_) { v2proj::mesh(eMesh_.back(), s, c); eMesh_.commit(); break; }   // equal to uiproj::mesh (stage 5)
#endif
            uiproj::mesh(eMesh_.back(), s, c);     eMesh_.commit();   break;
        case uinav::Screen::Omens:
#if defined(UMBRAVOX_V2)
            if (v2_ && v2_->listRows() > 0) v2proj::omens(eOmens_.back(), s, c, v2_->listRows()); else   // the theme's rows
#endif
            uiproj::omens(eOmens_.back(), s, c);
            if(alertDetailOpen_)eOmens_.back().detail(alertDetail_,alertDetailPage_); eOmens_.commit();  break;
        case uinav::Screen::Echoes:
#if defined(UMBRAVOX_V2)
            if (v2_ && v2_->listRows() > 0) { v2proj::echoes(eEchoes_.back(), s, c, v2_->listRows()); eEchoes_.commit(); break; }
#endif
            uiproj::echoes(eEchoes_.back(), s, c); eEchoes_.commit(); break;
        case uinav::Screen::Attune: {
            uiproj::attune(eAttune_.back(), s, c);
            settingsctl::Data d;d.view=settings_;d.settings=s.set;d.paused=s.discoveryPaused;d.netId=s.netId;
            const auto bs=blebridge::stats();d.connected=bs.connected;d.streaming=bs.streaming;d.pin=bs.pin;d.phones=bs.bonds;d.forgetArmed=forgetArm_.armed(millis());
            snprintf(d.name,sizeof d.name,"%s",blebridge::deviceName());
            snprintf(d.pcap,sizeof d.pcap,"%s",s.pcapStatus);
            eAttune_.back().controls(d);eAttune_.commit();break;
        }
        case uinav::Screen::Aspect:
            if(display_.editor!=6)display_.sensitivity=touch::sensitivity();
            if(display_.editor==4){const auto p=touch::observed();uieng::Rect pad=displayctl::layout(W_,H_).pad;
#if defined(UMBRAVOX_V2)
                if(v2_)v2_->padRect(pad);   // stage 6b (plan decision 8): the touchpad block's rect when the runner owns Aspect; else l.pad
#endif
                displayctl::sample(display_,pad,p.any,p.panelX,p.panelY);}
            uiproj::aspect(eAspect_.back(), s, c);eAspect_.back().controls(display_,s.set);eAspect_.commit();break;
        case uinav::Screen::Detail:
#if defined(UMBRAVOX_V2)
            if (v2_) { v2proj::detail(eDetail_.back(), s, c); eDetail_.commit(); break; }   // equal to uiproj::detail (stage 6a)
#endif
            uiproj::detail(eDetail_.back(), s, c); eDetail_.commit(); break;
        case uinav::Screen::Files:
#if defined(UMBRAVOX_V2)
            if (v2_ && v2_->listRows() > 0) { v2proj::files(eFiles_.back(), s, c, v2_->listRows()); eFiles_.commit(); break; }   // the theme's rows
#endif
            uiproj::files(eFiles_.back(), s, c);   eFiles_.commit();  break;
    }
#if defined(UMBRAVOX_V2)
    if (v2_) {
        // 2.0 alerts: an alert on a Scan screen with its own alert block is the blocks' (the scan.alert modes, from the
        // projected scene's alert = alertShown(s) and s.alertConf); with none, today's takeover (the fallback).
        const bool shown = cur_ == uinav::Screen::Scan && alertShown(s);   // the hook walks the blocks only while one shows
        const bool v1 = v2draw::v1ChromeFor(shown, shown && v2_->alertBlocks && v2_->alertBlocks(), uieng::activeLayout() != nullptr);
        if (v1 != v1Chrome_) { v1Chrome_ = v1; themeChanged(); }   // the blocks give way to today's chrome, or come back: repaint
        scanr::ChromeState cs;
        switch (cur_) {
            case uinav::Screen::Scan:   cs = v2draw::chromeOf(eScan_.scene()); break;
            case uinav::Screen::Domain: cs = v2draw::chromeOf(eDomain_.scene()); break;
            case uinav::Screen::Codex:  cs = v2draw::chromeOf(eCodex_.scene()); break;
            case uinav::Screen::Menu:   cs = v2draw::chromeOf(eMenu_.scene()); break;
            case uinav::Screen::Mesh:   cs = v2draw::chromeOf(eMesh_.scene()); break;
            case uinav::Screen::Omens:  cs = v2draw::chromeOf(eOmens_.scene()); break;
            case uinav::Screen::Echoes: cs = v2draw::chromeOf(eEchoes_.scene()); break;
            case uinav::Screen::Attune: cs = v2draw::chromeOf(eAttune_.scene()); break;
            case uinav::Screen::Aspect: cs = v2draw::chromeOf(eAspect_.scene()); break;
            case uinav::Screen::Detail: cs = v2draw::chromeOf(eDetail_.scene()); break;
            case uinav::Screen::Files:  cs = v2draw::chromeOf(eFiles_.scene()); break;
        }
        v2data::Scenes scenes;   // each engine scene on its own screen only
        if (cur_ == uinav::Screen::Scan) scenes.scan = &eScan_.scene();
        if (cur_ == uinav::Screen::Codex) scenes.codex = &eCodex_.scene();
        if (cur_ == uinav::Screen::Echoes) scenes.echoes = &eEchoes_.scene();
        if (cur_ == uinav::Screen::Omens) scenes.omens = &eOmens_.scene();
        if (cur_ == uinav::Screen::Files) scenes.files = &eFiles_.scene();
        if (cur_ == uinav::Screen::Mesh) scenes.mesh = &eMesh_.scene();       // stage 5: the gated mesh taps read it
        if (cur_ == uinav::Screen::Domain) scenes.domain = &eDomain_.scene();
        if (cur_ == uinav::Screen::Menu) scenes.menu = &eMenu_.scene();       // stage 6a: the gated menu/detail taps read them
        if (cur_ == uinav::Screen::Detail) scenes.detail = &eDetail_.scene();
        if (cur_ == uinav::Screen::Attune) scenes.attune = &eAttune_.scene();   // stage 6b: its control (settingsctl::Data) above
        if (cur_ == uinav::Screen::Aspect) scenes.aspect = &eAspect_.scene();   // stage 6b: its control (displayctl::State) above
        v2_->snapshot(cs, scenes, s.omenScroll, v1Chrome_);
        if (v2Owned()) drainV1();   // the runner draws this screen: today's schedule is served without drawing
    }
#endif
}

#if defined(UMBRAVOX_V2)
void setV2(const V2Hooks* h) { v2_ = h; v1Chrome_ = false; }

// Serve the current v1 engine's pending frame without composing it (plan decisions 2 and 15): its transition settles
// (touch is accepted) and nothing is drawn under the runner's screen.
void drainV1() {
    for (int guard = 0; guard < 64 && v1EnginePending(); ++guard) {
        switch (cur_) {
            case uinav::Screen::Scan:   eScan_.nextSlice(H_); break;
            case uinav::Screen::Domain: eDomain_.nextSlice(H_); break;
            case uinav::Screen::Codex:  eCodex_.nextSlice(H_); break;
            case uinav::Screen::Menu:   eMenu_.nextSlice(H_); break;
            case uinav::Screen::Mesh:   eMesh_.nextSlice(H_); break;
            case uinav::Screen::Omens:  eOmens_.nextSlice(H_); break;
            case uinav::Screen::Echoes: eEchoes_.nextSlice(H_); break;
            case uinav::Screen::Attune: eAttune_.nextSlice(H_); break;
            case uinav::Screen::Aspect: eAspect_.nextSlice(H_); break;
            case uinav::Screen::Detail: eDetail_.nextSlice(H_); break;
            case uinav::Screen::Files:  eFiles_.nextSlice(H_); break;
        }
    }
}

// The runner's rows on a screen it owns: its regions (or whole strips) through the shared v2 slice loop, staged into
// the PSRAM frame like v1's Scan (ui/v2/frame.h). Counted for FRAMELOG on Scan.
struct V2Stage {
    void full(int sy, const uint16_t* b, int sh) {
        if (buffered_) { const uint32_t t=micros(); frame_.stage(sy,b,sh); sliceCompareUs_ += micros()-t; }
        else sink_.strip(0, sy, W_, sh, b);
    }
    void region(int sy, const uint16_t* b, int sh, int lo, int w, int id) {
        if (buffered_) { const uint32_t t=micros(); frame_.stageRegion(sy,b,sh,lo,w,id); sliceCompareUs_ += micros()-t; }
        else sink_.strip(lo, sy, w, sh, b);
    }
};
void v2Compose(int y0, int y1) {
    if(y0<stagedY0_)stagedY0_=y0;
    if(y1>stagedY1_)stagedY1_=y1;
    uieng::Rect rg[12];
    const int nr = v2_->regions(rg, 12);
    V2Stage st;
    auto compose = [](scanr::S& s) { v2_->compose(s); };
    uimeter::Count n;
    v2frame::slice(rg, nr, W_, y0, y1, buf_, !buffered_ || frame_.valid(), st, compose, n);
    if (FrameLogState* fl = flogState(); fl && fl->on) fl->drawn += n.drawn;   // any v2-owned screen
}

// The runner's dirty rows: the current screen's v1 strips (the fallback only), with the blocks over them.
void v2Rows(int y0, int y1) {
    switch (cur_) {
        case uinav::Screen::Scan:   renderSliceT<scanr::ScanScene>(eScan_.scene(), y0, y1, &scanr::composeStrip); break;
        case uinav::Screen::Domain: renderSliceT<domr::DomainScene>(eDomain_.scene(), y0, y1, &domr::composeStrip); break;
        case uinav::Screen::Codex:  renderSliceT<codr::CodexScene>(eCodex_.scene(), y0, y1, &codr::composeStrip); break;
        case uinav::Screen::Menu:   renderSliceT<menr::MenuScene>(eMenu_.scene(), y0, y1, &menr::composeStrip); break;
        case uinav::Screen::Mesh:   renderSliceT<mshr::MeshScene>(eMesh_.scene(), y0, y1, &mshr::composeStrip); break;
        case uinav::Screen::Omens:  renderSliceT<omnr::OmenScene>(eOmens_.scene(), y0, y1, &omnr::composeStrip); break;
        case uinav::Screen::Echoes: renderSliceT<echr::EchoScene>(eEchoes_.scene(), y0, y1, &echr::composeStrip); break;
        case uinav::Screen::Attune: renderSliceT<atnr::AttuneScene>(eAttune_.scene(), y0, y1, &atnr::composeStrip); break;
        case uinav::Screen::Aspect: renderSliceT<aspr::AspectScene>(eAspect_.scene(), y0, y1, &aspr::composeStrip); break;
        case uinav::Screen::Detail: renderDetail(y0, y1); break;
        case uinav::Screen::Files:  renderSliceT<flsr::FilesScene>(eFiles_.scene(), y0, y1, &flsr::composeStrip); break;
    }
}
#endif

bool service(int budgetStrips) {
#if defined(UMBRAVOX_V2)
    const bool v1Pending = v1EnginePending(), v2Pending = v2_ && v2_->pending();
    if (!v1Pending && !v2Pending) return false;
    const bool logFrame = v1Pending || (v2Owned() && v2Pending);   // FRAMELOG: the frame on screen, v1's or the runner's
#else
    const bool v1Pending = true;
    if (!pending()) return false;
    const bool logFrame = v1Pending;
#endif
    // Compose in bounded slices without exposing an incomplete frame. Only
    // the completed frame is presented; the periodic touch task runs throughout.
    // SPI still updates visible GRAM progressively: this is NOT a page flip.
    if (burst_) budgetStrips = H_ / 32 + 2;    // ~half the panel per pass -> ~2 passes
    const uint32_t t0 = micros();
    sliceTransferUs_ = sliceCompareUs_ = 0;
    bool done = false;
#if defined(UMBRAVOX_V2)
    // The runner's rows (changed blocks, the ring) every pass they are pending: Scan's engine is busy with radar frames
    // nearly always, so waiting for it to go idle would starve the header. They are pushed with the next finished frame.
    const bool owned = v2Owned();
    if (v2Pending) { const auto sl = v2_->nextSlice(budgetStrips); if (sl.y1 > sl.y0) { if (owned) v2Compose(sl.y0, sl.y1); else v2Rows(sl.y0, sl.y1); } if (!v1Pending) done = sl.done; }
    if (v1Pending)
#endif
    switch (cur_) {
        case uinav::Screen::Scan:   { auto sl = eScan_.nextSlice(budgetStrips);
            if (sl.y1 > sl.y0) renderScan(sl.y0, sl.y1);
            done = sl.done; break; }
        case uinav::Screen::Domain: { auto sl = eDomain_.nextSlice(budgetStrips); if (sl.y1 > sl.y0) renderSliceT<domr::DomainScene>(eDomain_.scene(), sl.y0, sl.y1, &domr::composeStrip); done = sl.done; break; }
        case uinav::Screen::Codex:  { auto sl = eCodex_.nextSlice(budgetStrips);  if (sl.y1 > sl.y0) renderSliceT<codr::CodexScene>(eCodex_.scene(), sl.y0, sl.y1, &codr::composeStrip); done = sl.done; break; }
        case uinav::Screen::Menu:   { auto sl = eMenu_.nextSlice(budgetStrips);   if (sl.y1 > sl.y0) renderSliceT<menr::MenuScene>(eMenu_.scene(), sl.y0, sl.y1, &menr::composeStrip); done = sl.done; break; }
        case uinav::Screen::Mesh:   { auto sl = eMesh_.nextSlice(budgetStrips);   if (sl.y1 > sl.y0) renderSliceT<mshr::MeshScene>(eMesh_.scene(), sl.y0, sl.y1, &mshr::composeStrip); done = sl.done; break; }
        case uinav::Screen::Omens:  { auto sl = eOmens_.nextSlice(budgetStrips);  if (sl.y1 > sl.y0) renderSliceT<omnr::OmenScene>(eOmens_.scene(), sl.y0, sl.y1, &omnr::composeStrip); done = sl.done; break; }
        case uinav::Screen::Echoes: { auto sl = eEchoes_.nextSlice(budgetStrips); if (sl.y1 > sl.y0) renderSliceT<echr::EchoScene>(eEchoes_.scene(), sl.y0, sl.y1, &echr::composeStrip); done = sl.done; break; }
        case uinav::Screen::Attune: { auto sl = eAttune_.nextSlice(budgetStrips); if (sl.y1 > sl.y0) renderSliceT<atnr::AttuneScene>(eAttune_.scene(), sl.y0, sl.y1, &atnr::composeStrip); done = sl.done; break; }
        case uinav::Screen::Aspect: { auto sl = eAspect_.nextSlice(budgetStrips); if (sl.y1 > sl.y0) renderSliceT<aspr::AspectScene>(eAspect_.scene(), sl.y0, sl.y1, &aspr::composeStrip); done = sl.done; break; }
        case uinav::Screen::Detail: { auto sl = eDetail_.nextSlice(budgetStrips); if (sl.y1 > sl.y0) renderDetail(sl.y0, sl.y1); done = sl.done; break; }
        case uinav::Screen::Files:  { auto sl = eFiles_.nextSlice(budgetStrips);  if (sl.y1 > sl.y0) renderSliceT<flsr::FilesScene>(eFiles_.scene(), sl.y0, sl.y1, &flsr::composeStrip); done = sl.done; break; }
    }
    const uint32_t total = micros() - t0;
    const uint32_t other = sliceTransferUs_ + sliceCompareUs_;
    const uint32_t compose = total > other ? total - other : 0;
    const uint32_t presentationStart=micros();
    const uint32_t earlyTransfer=sliceTransferUs_;
    uint32_t pushedNow = 0;
    if (done && buffered_) {
        // The sink sends each rectangle and copies its rows into the front mirror (presentMirrored): each pushed
        // pixel is read from the PSRAM back frame once, into the internal strip buffer, then written to the mirror
        // and sent from there (alert speed, docs/superpowers/specs/2026-12-10-alert-speed-design.md). The mirror
        // write is counted as transfer time in [eng] (it was "diff" before).
        pushedNow = frame_.presentMirrored(cur_ == uinav::Screen::Menu, [](uieng::Rect r, const uint16_t* px, uint16_t* front, int stride) {
            const uint32_t t = micros();
            gfx_->startWrite();
#if defined(WS_C5_35) || defined(WS_C5_28) || defined(UMBRAVOX_SCAN_ENGINE)
            // The panel's bus is Arduino_HWSPI over the global SPI (device/main.cpp): send with SPI's own pixel
            // writer, which swaps bytes as it fills the 64-byte FIFO (no per-32-pixel software swap, the GFX path).
            // It reads 32-bit words, so the window is widened to even columns: the extra pixel is the back frame's,
            // which equals the mirror and the panel outside the changed rectangle.
            const int x0 = r.x & ~1, x1 = (r.x + r.w + 1) & ~1;   // W_ is even, so x1 <= W_
            const int n = x1 - x0;
            gfx_->writeAddrWindow(x0, r.y, n, r.h);
            // GDMA sends a block of rows from one half of buf_ while the CPU copies (and byte-swaps) the next block
            // into the other half and into the front mirror (panel_dma.h). The CPU loop is the fallback.
            auto res = paneldma::Push::NotSent;
            if (paneldma::ready()) res = paneldma::push(px, front, stride, x0, r.y, n, r.h, reinterpret_cast<uint8_t*>(buf_), sizeof buf_);
            if (res == paneldma::Push::Stalled) dmaStalled_ = true;   // repaint everything after this present
            if (res == paneldma::Push::NotSent) {
                for (int y=r.y; y<r.y+r.h; ++y) {
                    memcpy(buf_, px+y*stride+x0, n*sizeof(uint16_t));
                    memcpy(front+y*stride+x0, buf_, n*sizeof(uint16_t));
                    SPI.writePixels(buf_, (uint32_t)n*2);
                }
            }
#else
            gfx_->writeAddrWindow(r.x, r.y, r.w, r.h);
            // Fully composed rectangle, one window; no intervening loop/GPS.
            for (int y=r.y; y<r.y+r.h; ++y) {
                // GFX's C5 SPI writer reads pairs even for an odd pixel count.
                // Pad the internal bounce row; never over-read the PSRAM frame.
                memcpy(buf_, px+y*stride+r.x, r.w*sizeof(uint16_t));
                memcpy(front+y*stride+r.x, buf_, r.w*sizeof(uint16_t));
                buf_[r.w] = 0;
                gfx_->writePixels(buf_, r.w);
            }
#endif
            gfx_->endWrite();
            sliceTransferUs_ += micros()-t;
        },stagedY0_,stagedY1_);
        // After a DMA stall the mirror holds rows the panel never got: the next present resends whole regions.
        if (dmaStalled_) { dmaStalled_ = false; frame_.invalidate(); }
    }
    const uint32_t diff=sliceCompareUs_+micros()-presentationStart-(sliceTransferUs_-earlyTransfer);
    FrameLogState* const fl = flogState();
    if (fl && fl->on && !done && cur_ == uinav::Screen::Scan && logFrame) fl->us += micros() - t0;
#if defined(UMBRAVOX_V2)
    const bool v2Frame = logFrame && v2Owned();
    if (fl && fl->on && v2Frame) fl->cus += compose;   // this pass's compose (transfer and compare taken out)
#else
    const bool v2Frame = false;
#endif
    metrics_.work(compose,diff,sliceTransferUs_);
    if (done) {
        saveVisibleRows();
        stagedY0_=H_;stagedY1_=0;
        if(entryTiming_) {
            const uint32_t age=millis()-entryAt_;
            if(age>metrics_.entryMaxMs)metrics_.entryMaxMs=age;
            entryTiming_=false;
        }
        metrics_.frameDone(); burst_ = false;
        if (fl && fl->on && logFrame) {
            if (cur_ == uinav::Screen::Scan || v2Frame) {
                const uint32_t now = millis();
                const auto& a = eScan_.scene().alert;
                fl->rec = FrameRec{ fl->drawn, buffered_ ? pushedNow : fl->drawn, fl->us + (micros() - t0),
                                       fl->lastAt ? (uint32_t)(int32_t)(now - fl->lastAt) : 0,
                                       (int8_t)(a.active ? a.conf : -1), fl->cus, (int8_t)cur_, v2Frame };
                fl->have = true; fl->lastAt = now;
            }
            fl->drawn = fl->us = fl->cus = 0;
#if defined(UMBRAVOX_V2)
            if (fl->redraw && v2Frame && v2_) {   // bench: the next frame is a full (or band) repaint, one per main-loop pass
                if (fl->band1 > fl->band0 && v2_->invalidateRect) v2RedrawRect(*fl);
                else if (v2_->invalidate) v2_->invalidate();
            }
#endif
        }
    }   // interaction repaint delivered; back to steady slices
    return done;
}

void alertNewEpisode() { alert_.gate.dismissed = false; }
alertrepeat::Table* alertRepeatTable() { return buffered_ ? reinterpret_cast<alertrepeat::Table*>(flogState() + 1) : nullptr; }

bool dispatchTouch(ui::Nav& nav, ui::Settings& set, const ui::State& s) {
    router_.setScreen(toNav(nav.screen));
    cur_ = toNav(nav.screen);

    // build the current screen's hit set, with the ctx its rows/threat need
    uieng::HitCtx ctx;
    const char* rowKeys[ui::MAX_SIGHTS]{};
    int rowCount=visibleRows_;
    for(int i=0;i<rowCount;++i)rowKeys[i]=visibleKeys_[i];
    if(!acceptsTouch()) { // entry presses defer against the incoming scene
        rowCount=0;
        if(cur_==uinav::Screen::Codex){const auto& sc=eCodex_.scene();rowCount=sc.nRows;
            for(int i=0;i<rowCount;++i)rowKeys[i]=sc.rows[i].key;}
        if(cur_==uinav::Screen::Omens){const auto& sc=eOmens_.scene();rowCount=sc.nRows;
            for(int i=0;i<rowCount;++i)rowKeys[i]=sc.rows[i].key;}
        if(cur_==uinav::Screen::Domain){const auto& sc=eDomain_.scene();rowCount=sc.nRows;
            for(int i=0;i<rowCount;++i)rowKeys[i]=sc.rows[i].key;}
    }
    static const char* const kAlert = "alert";
    uieng::HitList h;
    switch (cur_) {
        case uinav::Screen::Scan:
            if (s.alertActive) ctx.matchKey = kAlert;
            {
                bool blocksAlert = false;   // 2.0 alerts: the runner draws Scan, so its alert blocks are the dismiss targets (hits)
#if defined(UMBRAVOX_V2)
                blocksAlert = v2Owned();
#endif
                ctx.alertTakeover = blocksAlert ? 0 : (uint8_t)alert_.takeover();   // the fallback: a tap clears it (the alert on screen)
            }
            if (ctx.alertTakeover == 1)                                    // a theme's LOW/MED card (plan 5a) is the dismiss target
                if (const uieng::AlertCard* c = scanr::alertCard(W_, alert_.conf)) if (c->r.w > 0) ctx.alertRect = c->r;
            h = uieng::scanHits(W_, H_, ctx);
            break;
        case uinav::Screen::Domain:
            ctx.hasFix = rowCount>0; // historic located rows remain usable without a current fix
            ctx.rowKeys=rowKeys;ctx.nRowKeys=rowCount;
            h=uieng::domainHits(W_,H_,ctx);break;
        case uinav::Screen::Codex:
            ctx.rowKeys=rowKeys;ctx.nRowKeys=rowCount;
            h=uieng::codexHits(W_,H_,ctx);break;
        case uinav::Screen::Menu:   h = uieng::menuHits(W_, H_); break;
        case uinav::Screen::Mesh:   h = uieng::meshHits(W_, H_, nav.meshPage, s.nNodes); break;
        case uinav::Screen::Omens: {
            const auto& sc=eOmens_.scene();
            h=uieng::omensHits(W_,H_,rowKeys,rowCount,sc.detail!=nullptr);break;
        }
        case uinav::Screen::Echoes: h = uieng::echoesHits(W_, H_); break;
        case uinav::Screen::Attune: h = settingsctl::hits(W_, H_, settings_); break;
        case uinav::Screen::Aspect: h = displayctl::hits(W_, H_, display_, s.set.theme == pal::TH_COSMICMUFFIN); break;
        case uinav::Screen::Detail: h = uieng::detailHits(W_, H_,nav.detailPage==2 && s.detail.band!=ui::BAND_BLE); break;
        case uinav::Screen::Files: {
            const bool deletable = (nav.fileSel >= 0 && nav.fileSel != nav.filesActive);
            h = uieng::filesHits(W_, H_, nav.fileConfirm, deletable, s.nFileRows, nav.filesN, nav.scroll);
            break;
        }
    }

    scanpres::recordingHits(h, sceneRec_);
#if defined(UMBRAVOX_V2)
    if (v2_) v2_->hits(h, v1Chrome_);   // blocks' taps; today's taps outside the runner's blocks are dropped
#endif
    if (!pendingHit_.pending()) {
        inputevents::Press p;
        if (touch::takePress(p) && p.epoch == inputEpoch_) {
            if (p.hold) holdToBridge_ = true;   // long press on the header chip
#if defined(UMBRAVOX_V2)
            else if (v2_ && v2_->listPress(p.x, p.y)) {}   // on the screen's list: the runner tracks it (tap on lift, drag)
#endif
            else pendingHit_.observe(h, p.x, p.y, p.epoch);
        }
    }
    const uint8_t before = nav.screen;
    uieng::Hit hit{};
    bool haveHit = false;
    if (holdToBridge_ && acceptsTouch()) {
        holdToBridge_ = false;
#if defined(UMBRAVOX_V2)
        if (v2_) haveHit = v2_->hold(v1Chrome_, hit);   // the screen's on_hold block (today's bridge chip in the fallback)
        else
#endif
        {
        hit.slot = "bridge-hold"; hit.action = uieng::Action::Nav; hit.payload = int(uieng::ScreenId::Attune);
        haveHit = true;
        }
    } else {
        haveHit = pendingHit_.take(acceptsTouch(), inputEpoch_, h, hit);
    }
#if defined(UMBRAVOX_V2)
    if (v2_) {
        if (!haveHit && acceptsTouch()) haveHit = v2_->takeListTap(hit);   // a list row tapped on lift (its key copied at touch-down)
        const int rows = v2_->takeScroll();                                // a list drag: the offset the next pass projects
        if (rows) nav.scroll = (int16_t)std::max(0, nav.scroll + rows);
    }
#endif
#if defined(UMBRAVOX_V2)
    if (haveHit && v2_ && hit.slot && !strcmp(hit.slot, "v2")) {   // a block's tap: its action, as today's hit (or nothing)
        uieng::Hit out{};
        bool moved = false;
        haveHit = v2_->tap(hit.payload, out, moved);
        if (haveHit && out.action == uieng::Action::OpenThreatDetail) {   // open:threat: today's threat band, only for a matched device
            if (uieng::validKey(ctx.matchKey)) out.key = ctx.matchKey; else haveHit = false;
        }
        if (haveHit) hit = out;
        // The runner changed screen (maybe with no v1 screen change): end the old screen's input now, so a press
        // queued on it cannot land on the new one before v2dev::tick re-enters.
        if (moved) { pendingHit_.cancel(); ++inputEpoch_; touch::newScreen(); }
    }
#endif
    if (haveHit) {
        const uinav::Requests rq = router_.dispatch(hit);

        // screen first (covers Nav, filter->Codex, located, detail open, Back, OpenMesh)
        nav.screen = fromNav(router_.screen());

        switch (hit.action) {
            case uieng::Action::Nav:
                display_.editor=-1;display_.count=0;settings_.editor=-1;
                if(nav.screen==ui::SCR_FILES)ui::filesEnter(nav);
                if(hit.slot && !strcmp(hit.slot,"node-tune"))settings_.tab=4;   // ATTUNE > NODES
                if(hit.slot && !strcmp(hit.slot,"bridge-hold"))settings_.tab=3;   // ATTUNE > BRIDGE (tab 3 since the ALERTS tab)
                break;
            case uieng::Action::MeshPage: nav.meshPage=uieng::meshNavigate(nav.meshPage,s.nNodes,hit.payload);break;
            case uieng::Action::DetailPage: nav.detailPage=(nav.detailPage+1)%(s.detail.band==ui::BAND_BLE?2:3); break;
            case uieng::Action::EchoPage: {
                int per=uieng::echoes(W_,H_).nRows;
#if defined(UMBRAVOX_V2)
                if (v2_ && v2_->listRows() > 0) per = v2_->listRows();   // "v2-page": the theme's rows
#endif
                nav.scroll=uiproj::pageOffset(s.echoTotal,s.scroll+(hit.payload<0?-per:per),per);break;
            }
            case uieng::Action::ClientPage: {
                const int per=uieng::detailClients(W_,H_).nRows;
                nav.clientOffset=uiproj::pageOffset(s.clients.total,s.clients.offset+(hit.payload<0?-per:per),per);break;
            }
            case uieng::Action::CodexFilter:       nav.filter = (uint8_t)hit.payload; nav.scroll = 0; break;
            case uieng::Action::OpenLocatedCodex:  nav.filter=ui::F_LOCATED; nav.scroll = 0; break;
            case uieng::Action::CodexPage: {
                int n=uieng::codex(W_,H_).nRows;
#if defined(UMBRAVOX_V2)
                if (v2_ && v2_->listRows() > 0) n = v2_->listRows();     // "v2-page": the theme's rows
#endif
                nav.scroll=uiproj::pageOffset(s.totalSights,nav.scroll+(hit.payload<0?-n:n),n);
                break;
            }
            case uieng::Action::OpenDeviceDetail:
            case uieng::Action::OpenThreatDetail: {
                nav.detailPage=0;nav.clientOffset=0;
                snprintf(nav.detailKey,sizeof nav.detailKey,"%s",hit.key?hit.key:"");
                break;   // DETAIL fill resolves the address, never a shifting list index
            }
            case uieng::Action::RangeStep: {
                nav.rangeIdx = (uint8_t)domr::rangeIndexStep(nav.rangeIdx,hit.payload);
                break;
            }
            case uieng::Action::SettingsControl:
                if(hit.payload==settingsctl::FORGET_PHONES){
                    if(forgetArm_.tap(millis()))blebridge::forgetPhones();   // second tap within ARM_MS confirms
                }else {
                    settingsctl::apply(settings_,set,hit.payload);
                    if(settings_.editor==7&&(hit.payload==30||hit.payload==31||hit.payload==32))sound::alertFor(set.theme,ui::CONF_MED,set.sound);   // hear the new volume
                }
                cancelInput();break;
            case uieng::Action::DisplayControl: {
                const int p=hit.payload;display_.error=false;
                if(p>=0&&p<3){display_.tab=p;display_.editor=-1;}
                else if(p>=10&&p<=21){
                    const int id=p-10;
                    if(id==11)set.labels=!set.labels;
                    else {display_.editor=id;display_.count=0;display_.down=false;display_.sensitivity=touch::sensitivity();}
                }else if(p==30||p==31){
                    const int dir=p==30?-1:1;
                    displayctl::step(display_,set,dir);
                    if(display_.editor>=8&&display_.editor<=10)ui::applyAspectStep(set,display_.editor-8,dir);
                }else if(p==32){
                    switch(display_.editor){
                        case 0:set.bright=80;break;case 1:set.idleIdx=2;break;case 2:set.idleMode=ui::IDLE_DIM;break;
                        case 4:display_.count=0;break;case 6:display_.sensitivity=12;break;
                        case 8:set.theme=0;break;case 9:set.sweep=0;break;case 10:set.alertStyle=0;break;
                    }
                    ui::clampSettings(set);
                }else if(p==33){
                    if(display_.editor==6)pendingSensitivity_=display_.sensitivity;
                    else display_.editor=-1;
                }
                // Do not let retained presses from the previous subpage activate its replacement.
                cancelInput();break;
            }
            case uieng::Action::ToggleLabels:      set.labels = set.labels ? 0 : 1; break;
            case uieng::Action::SettingPage:       nav.setPage = (uint8_t)hit.payload; break;
            case uieng::Action::AlertTest:
                alertlog::pushTest(millis());nav.scroll=0;
                alertlog::requestLiveTest();                       // raise the live test alert...
                router_.setScreen(uinav::Screen::Scan);nav.screen=ui::SCR_SCAN;   // ...and go where the takeover plays
                cancelInput();break;
            case uieng::Action::AlertOpen: {
                uint32_t id=0;if(hit.key)for(const char* p=hit.key;*p;p++){if(*p<'0'||*p>'9'){id=0;break;}id=id*10+uint32_t(*p-'0');}
                alertDetailOpen_=alertlog::find(id,millis(),alertDetail_);alertDetailPage_=0;cancelInput();break;
            }
            case uieng::Action::AlertClose:alertDetailOpen_=false;cancelInput();break;
            case uieng::Action::AlertDismiss:alert_.dismiss();if(auto* t=alertRepeatTable())t->dismissCurrent(millis());cancelInput();break;
            case uieng::Action::AlertPage: {if(alertDetailOpen_){
#if defined(UMBRAVOX_V2)
                if (v2_ && v2_->paraLines() > 0) {   // the theme's detail: its para block's pages (columns, lines)
                    alertDetailPage_ = v2run::alertDetailPage(alertDetailPage_, hit.payload, eOmens_.scene().detail, v2_->paraCols(), v2_->paraLines());
                    cancelInput(); break;
                }
#endif
                int pages=omnr::detailPageCount(W_,H_,eOmens_.scene().detail);
                alertDetailPage_+=hit.payload<0?-1:1;if(alertDetailPage_<0)alertDetailPage_=0;if(alertDetailPage_>=pages)alertDetailPage_=pages>0?pages-1:0;
                cancelInput();break;
            }
#if defined(UMBRAVOX_V2)
                int per=uieng::omens(W_,H_).nRows; if (v2_ && v2_->listRows() > 0) per = v2_->listRows();   // "v2-page": the theme's rows
#else
                const int per=uieng::omens(W_,H_).nRows;
#endif
                nav.scroll=uiproj::pageOffset(alertlog::count(),nav.scroll+(hit.payload<0?-per:per),per);cancelInput();break;}
            case uieng::Action::FileRefresh: nav.filesScanRequested=true;cancelInput();break;
            case uieng::Action::FilePage: {
#if defined(UMBRAVOX_V2)
                int per=uieng::files(W_,H_).nRows; if (v2_ && v2_->listRows() > 0) per = v2_->listRows();   // "v2-page": the theme's rows
#else
                const int per=uieng::files(W_,H_).nRows;
#endif
                nav.scroll=uiproj::pageOffset(nav.filesN,nav.scroll+(hit.payload<0?-per:per),per);
                nav.fileSel=-1;nav.fileConfirm=false;cancelInput();break;
            }
            case uieng::Action::FileSelect:
#if defined(UMBRAVOX_V2)
                if (hit.slot && !strcmp(hit.slot, "v2-row")) {   // a theme's row, keyed at touch-down (plan decision 3)
                    const int idx = v2run::fileSelectIndex(hit, nav.scroll, nav.filesN);
                    if (idx >= 0) nav.fileSel = (int8_t)idx;   // else the list moved or shrank under the finger: nothing
                    break;
                }
#endif
                nav.fileSel = (int8_t)(nav.scroll + hit.payload); break;
            case uieng::Action::FileDelete:        ui::filesConfirmOpen(nav); break;
            case uieng::Action::FileConfirmYes:    ui::filesConfirmAnswer(nav, true); break;
            case uieng::Action::FileConfirmNo:     ui::filesConfirmAnswer(nav, false); break;
            default: break;
        }
        // one-shot side effects + settings steps the router raised
        if (rq.markPoi) { const uint32_t now=millis(); poi::request(ui::Gnss::fix(),now,ui::Gnss::utcEpoch(now),logging::fileName()); }
        if (rq.logToggle)    nav.logToggleRequested = true;
        if (rq.meshEnroll)   nav.enrollRequested    = true;
        if (rq.meshReset)    nav.resetNetRequested  = true;
        if (rq.settingReset) nav.resetRequested     = true;
        if (rq.settingStep)  ui::applyKnobStep(set, (rq.settingStep < 0 ? -rq.settingStep : rq.settingStep) - 1, rq.settingStep < 0 ? -1 : 1);
        if (rq.themeStep)    ui::applyAspectStep(set, 0, rq.themeStep);
        if (rq.sweepStep)    ui::applyAspectStep(set, 1, rq.sweepStep);
        if (rq.alertStep)    ui::applyAspectStep(set, 2, rq.alertStep);

        burst_ = true;        // a hit was dispatched -> burst the resulting repaint (snappy touch)
        return nav.screen != before;
    }
    return false;
}

// Run outside dispatchTouch's hit-list/row-key stack frame.
void serviceSettings(){
    if(pendingSensitivity_<0)return;
    const int value=pendingSensitivity_;pendingSensitivity_=-1;
    if(touch::setSensitivity(value)){display_.error=false;display_.editor=-1;}
    else display_.error=true;
}

void sampleCapture(uint32_t frames, uint32_t uniques, uint32_t ble) { metrics_.capture(frames,uniques,ble); }
void frameLog(bool on) {
    if (FrameLogState* f = flogState()) { const bool rd = f->redraw; const FrameLogState was = *f; *f = FrameLogState{}; f->on = on; f->redraw = rd; f->band0 = was.band0; f->band1 = was.band1; f->bandx0 = was.bandx0; f->bandx1 = was.bandx1; f->bandparts = was.bandparts; }
}
void v2Redraw(bool on, int y0, int y1, int x0, int x1, int parts) {
    FrameLogState* f = flogState();
    if (!f) return;
    f->redraw = on;
    f->band0 = on && y1 > y0 ? (int16_t)y0 : 0;
    f->band1 = on && y1 > y0 ? (int16_t)y1 : 0;
    f->bandx0 = on && y1 > y0 && x1 > x0 ? (int16_t)x0 : 0;
    f->bandx1 = on && y1 > y0 && x1 > x0 ? (int16_t)x1 : (int16_t)W_;
    f->bandparts = on && y1 > y0 && x1 > x0 && parts > 1 ? (int16_t)parts : 1;
#if defined(UMBRAVOX_V2)
    if (on && v2_) {   // kick: a static screen never finishes a frame to start the loop
        if (f->band1 > f->band0 && v2_->invalidateRect) v2RedrawRect(*f);
        else if (v2_->invalidate) v2_->invalidate();
    }
#endif
}
void v2Sweep(bool animate) { sweepOn_ = animate; }
bool v2RedrawOn() { const FrameLogState* f = flogState(); return f && f->redraw; }
bool frameLogOn() { const FrameLogState* f = flogState(); return f && f->on; }
bool takeFrame(FrameRec& out) {
    FrameLogState* f = flogState();
    if (!f || !f->on || !f->have) return false;
    out = f->rec; f->have = false;
    return true;
}

const scanpres::PresentMetrics& metrics() { return metrics_; }
void clearMetrics() { metrics_.clear(); }

}  // namespace engineadapter

#endif  // UMBRAVOX_SCAN_ENGINE
