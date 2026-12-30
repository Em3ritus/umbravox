// list_blocks.h -- drawing a list block (stage 4, plan decisions 10, 12): the visible rows of its list source through
// its row template. Each row i sits at r.y + i * rowH; its cells are drawn in file order, placed relative to the row,
// and clipped to the row and the block (a cell never draws outside its row). No rows: the source's empty-list words
// centred in the block's ink at empty_y (default: the middle, as v1's Codex). Integer maths only.
// Stage 4b: a second line of empty words (empty_y2, ink2; plan decision 5), the first line red when its tone is alert
// (Files' NO CARD); a cell's when may be negated (whenNot); a text cell may end gap px before another field's text
// (before, decision 6); and a scrollbar (decision 7, v1 ui/files_render.h's maths) when the list has rows and its total
// is more than the rows the block fits.
#pragma once
#include "draw.h"

namespace artpack { struct Art; }

namespace v2listdraw {

// bg over the block, its frame art (if any), then the rows (or the empty words).
void list(scanr::S& s, const v2theme::Theme& t, const v2theme::Block& b, const v2data::Ctx& d, const artpack::Art* frame = nullptr,
          const v2draw::Assets* a = nullptr);

// A colour as draw.h's v2draw::colour, plus kind 4: the row's band colour (domr::bandColor(band)).
uint16_t colour(const v2theme::Color& c, uint16_t fallback, uint8_t band);
// Kind 4 by the list source's row colour (plan decision 4): Codex "band" (domr::bandColor), Omens "conf" (v1's cc: ICE
// for a test row, rc 3; else omnr::confColor). rc: the source's row-colour field as a number (CF_BAND, OF_CONF).
uint16_t colour(const v2theme::Color& c, uint16_t fallback, v2data::Src src, uint8_t rc);

// Rows the block shows now: the source's rows, at most h / rowH.
int shown(const v2theme::Block& b, const v2data::Ctx& d);

}  // namespace v2listdraw
