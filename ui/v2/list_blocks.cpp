// list_blocks.cpp -- see list_blocks.h. The cell kinds draw what v1's Codex and Echoes rows draw (codr::composeStrip,
// echr::composeStrip): text through scanr::txt (two lines split by domr::nameBreak, the second lineH + 2 below), boxes,
// 1 px frames, and the stepped signal meter (codr::codexBars: 4 bars 5 wide, gap 1, heights 4 + 4i on the cell's bottom).
#include "list_blocks.h"
#include "lists.h"
#include "../codex_render.h"
#include "../domain_render.h"
#include <stdio.h>
#include <string.h>

namespace v2listdraw {

using namespace v2theme;
using scanr::S;

uint16_t colour(const Color& c, uint16_t fallback, uint8_t band) {
    if (c.kind == 4) return domr::bandColor(band);
    return v2draw::colour(c, fallback);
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
        if (v2data::fieldIsFlag(src, c.when) ? num == 0 : !text[0]) return;
    }
    const int x = rx + c.r.x, y = ry + c.r.y;
    const uint16_t ink = colour(c.ink, pal::TEXT, band);
    switch (c.kind) {
    case CK_BOX: scanr::box(s, x, y, c.r.w, c.r.h, ink); return;
    case CK_FRAME: scanr::frame(s, x, y, c.r.w, c.r.h, ink); return;
    case CK_METER: {
        v2list::field(src, d, row, c.field, text, sizeof text, num);
        const int lit = codr::codexBars(num);
        const uint16_t off = colour(c.off, pal::EDGE, band);
        for (int i = 0; i < 4; ++i) {
            const int bh = 4 + i * 4;
            scanr::box(s, x + i * 6, y + c.r.h - bh, 5, bh, i < lit ? ink : off);
        }
        return;
    }
    default: break;
    }
    v2list::field(src, d, row, c.field, text, sizeof text, num);
    if (!text[0]) return;
    const int scale = c.fit ? scanr::fitScale(text, c.r.w, c.fit) : c.scale;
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

void list(S& s0, const Theme& t, const Block& b, const v2data::Ctx& d, const artpack::Art* frame) {
    S s = v2draw::clipTo(s0, b.r);
    if (s.h <= 0 || s.hi <= s.lo) return;
    if (b.bg.kind) scanr::box(s, b.r.x, b.r.y, b.r.w, b.r.h, v2draw::colour(b.bg, pal::VOID));
    if (frame) scanr::nineInto(s, *frame, uieng::Rect{b.r.x, b.r.y, b.r.w, b.r.h}, b.frame.slice);
    const v2data::Src src = (v2data::Src)b.source;
    const char* empty = v2list::emptyText(src, d);
    if (empty[0]) {
        const int y = b.textY != 0xFF ? b.r.y + b.textY : b.r.y + b.r.h / 2 - 3;
        scanr::centered(s, b.r.x + b.r.w / 2, y, empty, 1, v2draw::colour(b.ink, pal::DIM));
    }
    const int n = shown(b, d);
    for (int i = 0; i < n; ++i) {
        const Rect16 row{b.r.x, (int16_t)(b.r.y + i * b.rowH), b.r.w, b.rowH};
        S rs = v2draw::clipTo(s, row);
        if (rs.h <= 0 || rs.hi <= rs.lo) continue;
        char text[8];
        int band = 0;
        if (src == v2data::S_CODEX_ROWS) v2list::field(src, d, i, v2data::CF_BAND, text, sizeof text, band);
        for (int k = 0; k < b.nCells; ++k) {
            const Cell& c = t.cells[b.firstCell + k];
            if (c.skipFirst && i == 0) continue;
            cell(rs, c, src, d, i, row.x, row.y, (uint8_t)band);
        }
    }
}

}  // namespace v2listdraw
