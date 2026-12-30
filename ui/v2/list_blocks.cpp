// list_blocks.cpp -- see list_blocks.h. The cell kinds draw what v1's Codex and Echoes rows draw (codr::composeStrip,
// echr::composeStrip): text through scanr::txt (two lines split by domr::nameBreak, the second lineH + 2 below), boxes,
// 1 px frames, and the stepped signal meter (codr::codexBars: 4 bars 5 wide, gap 1, heights 4 + 4i on the cell's bottom).
#include "list_blocks.h"
#include "lists.h"
#include "../codex_render.h"
#include "../domain_render.h"
#include "../omens_render.h"
#include "../echoes_render.h"
#include <stdio.h>
#include <string.h>

namespace v2listdraw {

using namespace v2theme;
using scanr::S;

uint16_t colour(const Color& c, uint16_t fallback, uint8_t band) {
    if (c.kind == 4) return domr::bandColor(band);
    return v2draw::colour(c, fallback);
}

uint16_t colour(const Color& c, uint16_t fallback, v2data::Src src, uint8_t rc) {
    if (c.kind == 4 && src == v2data::S_OMEN_ROWS) return rc == 3 ? pal::ICE : omnr::confColor(rc);   // omnr::composeStrip's cc
    return colour(c, fallback, rc);
}

int shown(const Block& b, const v2data::Ctx& d) {
    const int n = v2list::rows((v2data::Src)b.source, d), fit = b.rowH ? b.r.h / b.rowH : 0;
    return n < fit ? n : fit;
}

namespace {

int alignedX(const Cell& c, int rowX, int tw) {
    return c.align == AL_LEFT ? rowX + c.r.x : c.align == AL_RIGHT ? rowX + c.r.x + c.r.w - tw : rowX + c.r.x + (c.r.w - tw) / 2;
}

void cell(S& s, const Cell& c, v2data::Src src, const v2data::Ctx& d, int row, int rx, int ry, uint8_t band) {
    char text[96];
    int num = 0;
    if (c.when != 0xFF) {
        v2list::field(src, d, row, c.when, text, sizeof text, num);
        const bool on = v2data::fieldIsFlag(src, c.when) ? num != 0 : text[0] != 0;
        if (on == c.whenNot) return;
    }
    const int x = rx + c.r.x, y = ry + c.r.y;
    uint16_t ink = colour(c.ink, pal::TEXT, src, band);
    if (c.fade && src == v2data::S_ECHO_ROWS && d.sc.echoes) {   // the older, the fainter
        const uint32_t ago = d.sc.echoes->rows[row].agoS;
        ink = scanr::third(0, ink, 3 - (ago >= 600) - (ago >= 3600));
    }
    switch (c.kind) {
    case CK_BOX: scanr::box(s, x, y, c.r.w, c.r.h, ink); return;
    case CK_FRAME: scanr::frame(s, x, y, c.r.w, c.r.h, ink); return;
    case CK_METER: {
        v2list::field(src, d, row, c.field, text, sizeof text, num);
        const int lit = codr::codexBars(num);
        const uint16_t off = colour(c.off, pal::EDGE, src, band);
        for (int i = 0; i < 4; ++i) {
            const int bh = 4 + i * 4;
            scanr::box(s, x + i * 6, y + c.r.h - bh, 5, bh, i < lit ? ink : off);
        }
        return;
    }
    case CK_TALLY: {   // bar, bar, dot, bar, bar, dot
        v2list::field(src, d, row, c.field, text, sizeof text, num);
        const int lit = num <= -96 || num >= 0 ? 0 : std::min(6, (num + 98) / 8);
        const uint16_t off = colour(c.off, pal::EDGE, src, band);
        for (int i = 0; i < 6; ++i) {
            const uint16_t k = i < lit ? ink : off;
            if (i % 3 == 2) scanr::box(s, x + i * 6, y + c.r.h / 2 - 1, 3, 3, k); else scanr::box(s, x + i * 6, y, 2, c.r.h, k);
        }
        return;
    }
    case CK_SIGIL: v2em3::drawSigil(s, x + c.r.w / 2, y + c.r.h / 2, band); return;
    default: break;
    }
    v2list::field(src, d, row, c.field, text, sizeof text, num);
    if (!text[0]) return;
    const int scale = c.fit ? scanr::fitScale(text, c.r.w, c.fit) : c.scale;
    if (c.before != 0xFF) {   // ends gap px left of where that field's right-aligned text starts in this rect (v1 Files' IN USE)
        char other[96];
        int on = 0;
        v2list::field(src, d, row, c.before, other, sizeof other, on);
        const int start = rx + c.r.x + c.r.w - scanr::textW(other, scale);
        scanr::txt(s, start - c.gap - scanr::textW(text, scale), y, text, scale, ink);
        return;
    }
    if (c.wrap < 2) { scanr::txt(s, alignedX(c, rx, scanr::textW(text, scale)), y, text, scale, ink); return; }
    const int cols = c.r.w / (6 * scale);
    const int split = domr::nameBreak(text, cols);
    char part[96];
    snprintf(part, sizeof part, "%.*s", split, text);
    scanr::txt(s, alignedX(c, rx, scanr::textW(part, scale)), y, part, scale, ink);
    if (!text[split]) return;
    snprintf(part, sizeof part, "%s", text + split + (text[split] == ' '));
    scanr::txt(s, alignedX(c, rx, scanr::textW(part, scale)), y + scanr::lineH(scale) + 2, part, scale, ink);
}

}  // namespace

void list(S& s0, const Theme& t, const Block& b, const v2data::Ctx& d, const artpack::Art* frame, const v2draw::Assets* a) {
    S s = v2draw::clipTo(s0, b.r);
    if (s.h <= 0 || s.hi <= s.lo) return;
    if (b.bg.kind) scanr::box(s, b.r.x, b.r.y, b.r.w, b.r.h, v2draw::colour(b.bg, pal::VOID));
    if (frame) scanr::nineInto(s, *frame, uieng::Rect{b.r.x, b.r.y, b.r.w, b.r.h}, b.frame.slice);
    const v2data::Src src = (v2data::Src)b.source;
    scanr::FontScope words(a && b.font < t.nFonts ? a->font[b.font] : nullptr, uieng::Rect{b.r.x, b.r.y, b.r.w, b.r.h});
    const char* empty = v2list::emptyText(src, d);
    if (empty[0]) {   // one line (v1 Codex/Files: the middle - 3) or two (v1 Omens: the middle - 6 and + 4)
        const char* empty2 = v2list::emptyText2(src, d);
        const int y = b.textY != 0xFF ? b.r.y + b.textY : b.r.y + b.r.h / 2 - (empty2[0] ? 6 : 3);
        const uint16_t ink = v2draw::colour(b.ink, pal::DIM);
        scanr::centered(s, b.r.x + b.r.w / 2, y, empty, 1, v2list::emptyTone(src, d) == T_ALERT ? pal::RED : ink);
        if (empty2[0]) {
            const int y2 = b.list.empty2Y != 0xFF ? b.r.y + b.list.empty2Y : y + 10;
            scanr::centered(s, b.r.x + b.r.w / 2, y2, empty2, 1, v2draw::colour(b.list.ink2, ink));
        }
    }
    const int n = shown(b, d);
    for (int i = 0; i < n; ++i) {
        const Rect16 row{b.r.x, (int16_t)(b.r.y + i * b.rowH), b.r.w, b.rowH};
        S rs = v2draw::clipTo(s, row);
        if (rs.h <= 0 || rs.hi <= rs.lo) continue;
        char text[16];
        int rc = 0;   // the row's colour (plan decision 4): Codex's band, Omens' confidence
        if (src == v2data::S_CODEX_ROWS) v2list::field(src, d, i, v2data::CF_BAND, text, sizeof text, rc);
        else if (src == v2data::S_OMEN_ROWS) v2list::field(src, d, i, v2data::OF_CONF, text, sizeof text, rc);
        else if (src == v2data::S_DOMAIN_ROWS) v2list::field(src, d, i, v2data::DOF_BAND, text, sizeof text, rc);
        for (int k = 0; k < b.nCells; ++k) {
            const Cell& c = t.cells[b.firstCell + k];
            if (c.skipFirst && i == 0) continue;
            const uint8_t fi = c.font != 0xFF ? c.font : b.font;
            const uieng::Rect cr{row.x + c.r.x, row.y + c.r.y, c.r.w, c.r.h};
            scanr::FontScope fs(a && fi < t.nFonts ? a->font[fi] : nullptr, cr);
            cell(rs, c, src, d, i, row.x, row.y, (uint8_t)rc);
        }
    }
    const int fit = b.rowH ? b.r.h / b.rowH : 0;
    int off = 0, rowsNow = 0, total = 0;
    v2list::page(src, d, off, rowsNow, total);
    if (b.list.bar.on && n > 0 && total > fit && fit > 0) {   // ui/files_render.h's scrollbar, its nRows = the rows the block fits
        const int tx = b.r.x + b.r.w + b.list.bar.x, th = b.r.h;
        scanr::box(s, tx, b.r.y, b.list.bar.w, th, v2draw::colour(b.list.bar.track, pal::EDGE));
        int hh = th * fit / total;
        if (hh < 6) hh = 6;
        const int span = total - fit;
        int fi = off;
        if (fi < 0) fi = 0;
        if (fi > span) fi = span;
        const int ty = b.r.y + (span > 0 ? (th - hh) * fi / span : 0);
        scanr::box(s, tx, ty, b.list.bar.w, hh, v2draw::colour(b.list.bar.thumb, pal::WITCH_HI));
    }
}

}  // namespace v2listdraw
