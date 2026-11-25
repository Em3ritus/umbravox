// attune_present.h -- the ATTUNE device adapter's pure core. Shared machinery
// from scanpres::; ATTUNE adds the AttuneStore (the chrome state and the
// settings cards' data), the status/body scene diff, and the AttuneEngine sequencer.
#pragma once
#include "attune_render.h"
#include "scan_present.h"
#include <cstdint>

namespace atnpres {

using atnr::AttuneScene;
using scanpres::StripScheduler;
using scanpres::Transition;
using scanpres::PresentMetrics;

class AttuneStore {
public:
    void begin(uint8_t theme, uint32_t now) {
        sc_ = AttuneScene{}; sc_.theme = theme; sc_.now = now;
    }
    void gps(const atnr::GnssFix& f) { sc_.gps = f; }
    void storage(ui::StorageState sd){sc_.sd=sd;}
    void header(bool bridge, bool pmu, bool charging) { sc_.bridgeOn=bridge; sc_.pmuOk=pmu; sc_.charging=charging; }
    void poi(ui::PoiStatus value) { sc_.poi=value; }
    void status(int nodes, bool hasCell, int batt, atnr::Rec rec) {
        sc_.nodes = nodes; sc_.hasCell = hasCell; sc_.battPct = batt; sc_.rec = rec;
    }
    void controls(const settingsctl::Data& d){sc_.control=d;}
    const AttuneScene& scene() const { return sc_; }

private:
    AttuneScene sc_;
};

inline void sceneDirty(const AttuneScene& a, const AttuneScene& b, bool& status, bool& body) {
    char la[16], lb[16];
    const bool gpsSame = scanr::gpsLabel(a.gps, la, 16) == scanr::gpsLabel(b.gps, lb, 16) && !__builtin_strcmp(la, lb);
    char ra[16], rb[16];
    scanr::ScanScene sa; sa.rec = a.rec; scanr::ScanScene sb; sb.rec = b.rec;
    const bool recSame = scanr::recLabel(sa, ra, 16) == scanr::recLabel(sb, rb, 16) && !__builtin_strcmp(ra, rb);
    status = !gpsSame || !recSame || a.nodes != b.nodes || a.hasCell != b.hasCell || a.battPct != b.battPct || a.bridgeOn != b.bridgeOn || a.pmuOk != b.pmuOk || a.charging != b.charging || a.sd != b.sd;

    body = !settingsctl::same(a.control, b.control);
}

class AttuneEngine {
public:
    void reset(int W, int H) {
        W_ = W; H_ = H; sched_.reset(H); trans_.leave(); metrics_.clear();
        store_[0].begin(0,0); store_[1].begin(0,0); cur_ = 0; haveFront_ = false; forceFull_ = true;
    }
    void enter() { trans_.enter(); forceFull_ = true; sched_.reset(H_); }
    void leave() { trans_.leave(); sched_.reset(H_); }
    bool acceptsTouch() const { return trans_.acceptsTouch(); }
    bool pending()      const { return sched_.pending(); }
    AttuneStore&       back()  { return store_[cur_ ^ 1]; }
    const AttuneScene& scene() const { return store_[cur_].scene(); }
    void commit() {
        const AttuneScene& nw = store_[cur_ ^ 1].scene();
        if (forceFull_ || !haveFront_) sched_.invalidateAll();
        else { bool st=false,bd=false; sceneDirty(store_[cur_].scene(), nw, st, bd);
            const uieng::Bands B = uieng::bands(W_, H_);
            if (st) sched_.invalidate(B.statusTop, B.statusBottom);
            if (bd) sched_.invalidate(B.bodyTop, B.bodyBottom);
            { scanr::ScanScene za; za.rec = store_[cur_].scene().rec; scanr::ScanScene zb; zb.rec = nw.rec;  // design #1: STOP/REC lives on the nav bar now
              char ra[16], rb[16]; scanr::recLabel(za, ra, 16); scanr::recLabel(zb, rb, 16);
              if (__builtin_strcmp(ra, rb) || store_[cur_].scene().poi != nw.poi) sched_.invalidate(B.navTop, B.navBottom); } }
        cur_ ^= 1; haveFront_ = true; forceFull_ = false;
    }
    StripScheduler::Slice nextSlice(int budget) {
        const bool was = sched_.pending(); const StripScheduler::Slice s = sched_.step(budget);
        if (was && s.done) { trans_.settled(); metrics_.frameDone(); }
        return s;
    }
    const PresentMetrics& metrics() const { return metrics_; }
private:
    AttuneStore store_[2]; StripScheduler sched_; Transition trans_; PresentMetrics metrics_;
    int W_ = 0, H_ = 0, cur_ = 0; bool haveFront_ = false, forceFull_ = true;
};

}  // namespace atnpres
