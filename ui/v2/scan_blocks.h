// scan_blocks.h -- Scan's parts as 2.0 blocks: count tile, badge, channel, radar, spectrum (stage 3).
//
// Each is the matching part of v1's scanr::composeStripScene (ui/scan_render.h) with v1's layout rect
// replaced by the block's rect, at the wide panel's settings (the Waveshare is the only 2.0 board). They
// call v1's own inline primitives (sweep, rings, art, markers, spectrum) unchanged, so v1 is not touched
// (plan decision 1): a later v1 fix to that glue must be copied here by hand; sim/test_v2_scan_draw checks
// the built-in rects against composeStripScene pixel for pixel. Everything draws through
// v2draw::clipTo(strip, rect): nothing lands outside the block. Integer maths only (no FPU on the C5):
// the heptagram uses v1's star tables, else scanr::isin/icos; a ring with no table and no cache is not drawn.
// v1 layout packs' piece looks (PieceScope, pieceArt) are not applied: those packs show only in the fallback.
#pragma once
#include "theme.h"
#include "data.h"
#include "../scan_render.h"

namespace v2scan {

// The fx sparkline row a count source draws (wifi 0, wifi5 1, ble 2), or -1.
int sparkIndex(v2data::Src s);

// v1's tile: panel, 3 px accent bar (b.accent), edge, the label at +12,+9 dim, the value at +12,+28 (scale up to 3
// when h >= 60, else +22 up to 2) and, with fx, its texture and sparkline. b.source picks the count.
void count(scanr::S& s, const v2theme::Block& b, const scanr::ScanScene& sc, const char* label);
// The palette's heading emblem, where v1 draws one (radar-emblem palettes).
void badge(scanr::S& s, const v2theme::Rect16& r, const scanr::ScanScene& sc);
// scan.channel right-aligned at x+w-4, y+4, scale 2, bright.
void channel(scanr::S& s, const v2theme::Rect16& r, const scanr::ScanScene& sc);
// The radar in a square rect of side 2*fr+5 (fr 24..102): art, rings, sweep, runes or stars, contacts.
void radar(scanr::S& s, const v2theme::Rect16& r, const scanr::ScanScene& sc);
// The 21 bars, the band divider, the labels and, with fx, the grid, peaks and running baseline.
void spectrum(scanr::S& s, const v2theme::Rect16& r, const scanr::ScanScene& sc);

}  // namespace v2scan
