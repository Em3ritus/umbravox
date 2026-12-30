// runner.cpp -- the runner's list members (stage 4, plan decisions 1-5, 14): see runner.h.
#include "runner.h"
#include "lists.h"
#include "list_blocks.h"
#include "../omens_render.h"
#include "../files_render.h"
#include "../codex_render.h"
#include "../echoes_render.h"
#include <stdio.h>

namespace v2run {

namespace {
int firstShown(const v2theme::Theme& t, int screen, v2theme::BlockType type, uint64_t modes) {
    const v2theme::Screen& sc = t.screens[screen];
    for (int i = 0; i < sc.n; ++i)
        if (t.blocks[sc.first + i].type == type && v2draw::shownUnder(t, sc.first + i, modes)) return i;
    return -1;
}
}  // namespace

int Runner::listBlock() const { return firstShown(*theme_, screen_, v2theme::B_LIST, modeBits_); }
int Runner::paraBlock() const { return firstShown(*theme_, screen_, v2theme::B_PARA, modeBits_); }

int Runner::paraLines() const {
    const int i = paraBlock();
    return i < 0 ? 0 : theme_->blocks[theme_->screens[screen_].first + i].para.lines;
}

int Runner::paraCols() const {
    const int i = paraBlock();
    return i < 0 ? 0 : v2draw::paraCols(theme_->blocks[theme_->screens[screen_].first + i]);
}

v2data::Ctx Runner::withPick(const v2data::Ctx& d) const {
    v2data::Ctx o = d;
    if (!o.pick) o.pick = &pick_;
    if (!o.ctx) o.ctx = &ctx_;
    if (!o.listRows) o.listRows = listRows();
    if (!o.mpage && o.sc.mesh && meshOk_) o.mpage = &meshText_;   // the last present's (compose and taps follow a present)
    if (!o.dtext && o.sc.detail && detailOk_) o.dtext = &detailText_;   // stage 6a, likewise
    if (!o.stext && o.sc.attune && settingsOk_) o.stext = &settingsText_;   // stage 6b, likewise
    if (!o.atext && o.sc.aspect && aspectOk_) o.atext = &aspectText_;
    const int p = paraBlock();
    if (p >= 0) {
        const v2theme::Block& b = theme_->blocks[theme_->screens[screen_].first + p];
        o.paraLines = b.para.lines;
        o.paraCols = v2draw::paraCols(b);
    }
    return o;
}

int Runner::listRows() const {
    const int i = listBlock();
    if (i < 0) return 0;
    const v2theme::Block& b = theme_->blocks[theme_->screens[screen_].first + i];
    return b.rowH ? b.r.h / b.rowH : 0;
}

int Runner::windowRows() const {
    const int shown = listRows();
    if (shown) return shown;
    const v2theme::Screen& sc = theme_->screens[screen_];
    for (int i = 0; i < sc.n; ++i) {
        const v2theme::Block& b = theme_->blocks[sc.first + i];
        if (b.type == v2theme::B_LIST) return b.rowH ? b.r.h / b.rowH : 0;
    }
    return 0;
}

void Runner::syncContext(const v2data::Ctx& d) {
    if (d.sc.codex) ctx_.filter = d.sc.codex->filter;
}

void Runner::listEnded(v2touch::ListGesture::Ev ev) {
    if (ev != v2touch::ListGesture::EV_TAP) return;
    const int i = listBlock();
    if (i < 0) return;
    const v2theme::Block& b = theme_->blocks[theme_->screens[screen_].first + i];
    const v2list::Spec* sp = v2list::spec((v2data::Src)b.source);
    if (!sp || b.tap.kind == v2nav::ACT_NONE || b.tap.kind != sp->rowAction) return;
    if (gesture_.row() < 0 || !gesture_.key()[0]) return;
    tapPending_ = true;
    tapRow_ = gesture_.row();
    snprintf(tapKey_, sizeof tapKey_, "%s", gesture_.key());
    snprintf(tapName_, sizeof tapName_, "%s", pressName_);
    tapBand_ = pressBand_;
}

bool Runner::listPress(int x, int y, const v2data::Ctx& d0) {
    const int i = listBlock();
    if (i < 0 || lastV1_ || em3_.menu) return false;   // (the open halo menu takes every touch)
    const v2theme::Block& b = theme_->blocks[theme_->screens[screen_].first + i];
    if (x < b.r.x || x >= b.r.x + b.r.w || y < b.r.y || y >= b.r.y + b.r.h) return false;
    if (gesture_.active()) listEnded(gesture_.sample(false, x, y, 0));   // the previous press ended between samples
    const v2data::Ctx d = withPick(d0);
    const v2data::Src src = (v2data::Src)b.source;
    int row = (y - b.r.y) / b.rowH;
    if (row >= v2listdraw::shown(b, d)) row = -1;
    pressName_[0] = 0; pressBand_ = 0;
    // The row's key at touch-down (Codex, Omens: its id; Files: its absolute index, plan decision 3); a row with none taps nothing.
    char key[sizeof tapKey_] = "";
    if (row >= 0 && !v2list::keyText(src, d, row, key, sizeof key)) row = -1;
    // Codex, Domain (stage 5): the name and band the screen context's selection shows (selected.name / selected.band)
    // after the open.
    if (row >= 0 && (src == v2data::S_CODEX_ROWS || src == v2data::S_DOMAIN_ROWS)) {
        const bool cx = src == v2data::S_CODEX_ROWS;
        int band = 0, n = 0;
        char t[8];
        v2list::field(src, d, row, cx ? (uint8_t)v2data::CF_NAME : (uint8_t)v2data::DOF_LABEL, pressName_, sizeof pressName_, n);
        v2list::field(src, d, row, cx ? (uint8_t)v2data::CF_BAND : (uint8_t)v2data::DOF_BAND, t, sizeof t, band);
        pressBand_ = (uint8_t)band;
    }
    gesture_.press(x, y, row, row >= 0 ? key : nullptr);
    return true;
}

void Runner::listSample(const v2data::Ctx& d, bool down, int x, int y, uint32_t touchDowns, v2esc::Detector& esc) {
    const int i = listBlock();
    if (i >= 0) {   // the last presented page: what takeScroll clamps against
        int shown = 0;
        v2list::page((v2data::Src)theme_->blocks[theme_->screens[screen_].first + i].source, d, listRaw_, shown, listTotal_);
        // An offset past the end (Omens: alerts expired under the list; review focus 5) counts as the last page, so the
        // next takeScroll moves the device's offset back into the list. A short last page (offset < total) is kept.
        const int most = listTotal_ - listRows() > 0 ? listTotal_ - listRows() : 0;
        listOff_ = listRaw_ > 0 && listRaw_ >= listTotal_ ? most : listRaw_;
    } else {
        listOff_ = listRaw_;   // no list shown (or hidden by its mode): nothing to correct
    }
    if (!gesture_.active() || i < 0) return;
    const v2theme::Block& b = theme_->blocks[theme_->screens[screen_].first + i];
    const v2touch::ListGesture::Ev ev = gesture_.sample(down, x, y, touchDowns);
    if (ev == v2touch::ListGesture::EV_DRAG) esc.reset();   // a drag never fires the way out (plan decision 5)
    scrollRows_ += gesture_.takeRows(b.rowH);
    if (ev == v2touch::ListGesture::EV_TAP || ev == v2touch::ListGesture::EV_GONE) listEnded(ev);
}

int Runner::takeScroll() {
    const int rows = scrollRows_;
    scrollRows_ = 0;
    if (!rows && listOff_ == listRaw_) return 0;
    const int to = rows ? v2touch::clampScroll(listTotal_, listRows(), listOff_, listOff_ + rows) : listOff_;
    const int delta = to - listRaw_;   // from the device's offset (past the end: back to the clamped one)
    listOff_ = listRaw_ = to;   // until the next present reads the re-projected page
    return delta;
}

bool Runner::takeListTap(const v2data::Ctx& d, uieng::Hit& out) {
    (void)d;
    if (!tapPending_) return false;
    tapPending_ = false;
    const int i = listBlock();
    if (i < 0) return false;
    const v2theme::Block& b = theme_->blocks[theme_->screens[screen_].first + i];
    const v2list::Spec* sp = v2list::spec((v2data::Src)b.source);
    if (!sp) return false;
    const uieng::Rect r{b.r.x, b.r.y + tapRow_ * b.rowH, b.r.w, b.rowH};
    if (sp->indexKey) {   // Files: payload = the visible row, key = its absolute index at touch-down (plan decision 3)
        out = uieng::Hit{"v2-row", r, uieng::Action::FileSelect, tapRow_, tapKey_, "v2 list row"};
        return true;
    }
    if (sp->engine == v2theme::C_OMENS) {   // v1 AlertOpen: the detail on Omens itself, key = the alert id
        out = uieng::Hit{"v2-row", r, uieng::Action::AlertOpen, tapRow_, tapKey_, "v2 list row"};
        return true;
    }
    // Codex, Domain (stage 5, plan decision 8; survey risk 13): OpenDeviceDetail by the key copied at touch-down, so a list
    // that reorders or shrinks before the lift opens the row the finger went down on (Detail resolves the key, or shows
    // nothing), never the row now under it. Detail shows the opened row (the screen context, plan decision 14).
    if (!uieng::validKey(tapKey_)) return false;
    ctx_.hasSel = true;
    ctx_.selKind = b.source;
    ctx_.selBand = tapBand_;
    snprintf(ctx_.selKey, sizeof ctx_.selKey, "%s", tapKey_);
    snprintf(ctx_.selName, sizeof ctx_.selName, "%s", tapName_);
    out = uieng::Hit{"v2-row", r, uieng::Action::OpenDeviceDetail, tapRow_, ctx_.selKey, "v2 list row"};
    return true;
}

namespace {
struct Fnv {
    uint32_t h = 2166136261u;
    void mix(uint32_t v) { for (int k = 0; k < 4; ++k) { h = (h ^ (v & 0xFF)) * 16777619u; v >>= 8; } }
    void str(const char* p) { for (; *p; ++p) mix((uint8_t)*p); mix(0); }
};

// The palette the list's engine scene was projected with (0xFF: no scene).
uint32_t paletteOf(v2data::Src src, const v2data::Ctx& d) {
    const v2list::Spec* sp = v2list::spec(src);
    if (!sp) return 0xFF;
    if (sp->engine == v2theme::C_CODEX) return d.sc.codex ? d.sc.codex->theme : 0xFF;
    if (sp->engine == v2theme::C_ECHOES) return d.sc.echoes ? d.sc.echoes->theme : 0xFF;
    if (sp->engine == v2theme::C_OMENS) return d.sc.omens ? d.sc.omens->theme : 0xFF;
    if (sp->engine == v2theme::C_FILES) return d.sc.files ? d.sc.files->theme : 0xFF;
    return 0xFF;
}
}  // namespace

// What the whole list shows besides its rows: the page, the empty words, the palette, the rows it fits.
uint32_t Runner::listMeta(const v2theme::Block& b, const v2data::Ctx& d) const {
    const v2data::Src src = (v2data::Src)b.source;
    Fnv f;
    int off = 0, shown = 0, total = 0;
    v2list::page(src, d, off, shown, total);
    f.mix((uint32_t)off); f.mix((uint32_t)shown); f.mix((uint32_t)total); f.mix((uint32_t)v2listdraw::shown(b, d));
    f.str(v2list::emptyText(src, d));
    f.str(v2list::emptyText2(src, d));
    f.mix(v2list::emptyTone(src, d));
    f.mix(paletteOf(src, d));
    return f.h | 1u;
}

// One signature per visible row over every field of the source; whole: (re)sign only, the list is marked by the caller.
void Runner::signRows(const v2theme::Block& b, const v2data::Ctx& d, bool whole) {
    const v2data::Src src = (v2data::Src)b.source;
    const int n = v2listdraw::shown(b, d), fields = v2list::spec(src) ? v2list::spec(src)->nFields : 0;
    for (int i = 0; i < n && i < v2lim::MAX_LIST_ROWS; ++i) {
        Fnv f;
        for (int k = 0; k < fields; ++k) {
            char text[96];
            int num = 0;
            v2list::field(src, d, i, (uint8_t)k, text, sizeof text, num);
            f.str(text); f.mix((uint32_t)num);
        }
        const uint32_t sig = f.h | 1u;
        if (!whole && sig != rowSig_[i]) mark(v2theme::Rect16{b.r.x, (int16_t)(b.r.y + i * b.rowH), b.r.w, b.rowH});
        rowSig_[i] = sig;
    }
}

// A para block's look: its signed look (bg, ink, frame) with the text of every line of the page it shows.
uint32_t Runner::paraSig(const v2theme::Block& b, const v2data::Ctx& d0, uint32_t look) const {
    v2data::Ctx d = d0;
    d.paraLines = b.para.lines;
    const int cols = v2draw::paraCols(b);
    Fnv f;
    f.mix(look);
    char line[96];
    const int n = v2data::paraLine((v2data::Src)b.source, d, cols, 0, line, sizeof line);
    f.mix((uint32_t)n);
    for (int k = 0; k < b.para.lines && n > 0; ++k) {
        v2data::paraLine((v2data::Src)b.source, d, cols, k, line, sizeof line);
        f.str(line);
    }
    return f.h | 1u;
}

// Stage 6a: the Detail scene's band (a band-ink block, the chart's bars) and, for a chart, validity and the whole history.
uint32_t Runner::detailSig(const v2theme::Block& b, const v2data::Ctx& d, uint32_t look) {
    Fnv f;
    f.mix(look);
    const detr::DetailScene* s = d.sc.detail;
    if (!s) return f.h | 1u;
    f.mix(s->band);   // the band ink, and the chart's bars
    if (b.type == v2theme::B_CHART) {   // its whole history: at the cap a new sample shifts every bar, the last may repeat
        f.mix(s->valid);
        f.mix((uint32_t)s->histN);
        for (int i = 0; s->hist && i < s->histN && i < ui::HIST_N; ++i) f.mix((uint8_t)s->hist[i]);
    }
    return f.h | 1u;
}

// The touch-test trail: its count and every dot (at 32 a new dot shifts the ring, so the count alone can repeat).
uint32_t Runner::padSig(const v2data::Ctx& d, uint32_t look) {
    Fnv f;
    f.mix(look);
    const aspr::AspectScene* s = d.sc.aspect;
    if (!s) return f.h | 1u;
    const displayctl::State& v = s->control;
    f.mix((uint32_t)v.count);
    for (int i = 0; i < v.count && i < (int)(sizeof v.trail / sizeof v.trail[0]); ++i) { f.mix((uint32_t)(uint16_t)v.trail[i].x); f.mix((uint32_t)(uint16_t)v.trail[i].y); f.mix(v.trail[i].start); }
    return f.h | 1u;
}

// The map's dots, track, range, counts and fix state (ui/screen_domain.cpp's test, dompres::sceneDirty's mapSame and gpsState).
uint32_t Runner::mapSig(const v2data::Ctx& d, uint32_t look) {
    Fnv f;
    f.mix(look);
    const domr::DomainScene* s = d.sc.domain;
    if (!s) return f.h | 1u;
    f.mix((uint32_t)s->rangeM); f.mix((uint32_t)s->plotShown); f.mix((uint32_t)s->plotTotal); f.mix((uint32_t)s->plotBeyond);
    f.mix((uint32_t)s->nDots); f.mix((uint32_t)s->nTrack);
    f.mix((uint32_t)scanr::gpsState(s->gps));
    for (int i = 0; s->dots && i < s->nDots; ++i) { f.mix((uint32_t)(int32_t)s->dots[i].dx); f.mix((uint32_t)(int32_t)s->dots[i].dy); f.mix((uint32_t)s->dots[i].band); f.mix(s->dots[i].threat); }
    for (int i = 0; s->track && i < s->nTrack; ++i) { f.mix((uint32_t)(int32_t)s->track[i].dx); f.mix((uint32_t)(int32_t)s->track[i].dy); }
    return f.h | 1u;
}

}  // namespace v2run
