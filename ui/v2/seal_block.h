// seal_block.h -- the Grimoire seal (the T-Display coordinator's seal) drawn into any square rect of the Scan screen.
//
// The seal's state machine is ui/seal_present.h (seal::State, seal::step); feed() turns the Scan scene's node list and
// contacts into its input, draw() renders a state into the rect through the scan strip surface. Every T-Display
// measurement (seal radius 80) scales by R/80 with R = (side - 4) / 2, in integer maths (the C5 has no FPU). The ground
// is flat with a blood glow of 3 concentric discs (no per-pixel haze table). Nothing lands outside the rect, and any
// strip draws alone, so strips equal the whole frame.
#pragma once
#include "theme.h"
#include "../scan_render.h"
#include "../coord_view.h"
#include "../seal_present.h"
#include <cstdint>

namespace v2seal {

constexpr int MIN_SIDE = 120, MAX_SIDE = 300;

struct Inks { uint16_t ground, bone, ember, blood, ash, violet; };
// The active palette's: ground void, bone bone, ember liveHi, blood sweep, ash dim, violet witch.
Inks defaultInks();

// Contacts heard in the last 10 s (blips with age < 10000 ms), on a sqrt curve: 0 at none, 255 at 40 or more.
uint8_t activity(const scanr::ScanScene& sc);

// Owned by the caller, one per runner (no statics). slots keeps each node in its sigil; the rest notices fresh reports
// (a node's age dropping back) and releases a slot whose node left the list.
struct Feed {
    cview::SlotMap slots;
    uint8_t mac[cview::MAX_NODES][6] = {};
    bool held[cview::MAX_NODES] = {};
    uint32_t ageS[cview::MAX_NODES] = {}, reports[cview::MAX_NODES] = {};
};
// Builds a cview::CoordView from sc.sealNodes (assigned = linked = nSealNodes > 0; a node with no free slot is
// skipped) and steps the seal: seal::step(st, view, activity(sc), nowMs).
void feed(Feed& f, seal::State& st, const scanr::ScanScene& sc, uint32_t nowMs);

// Draws the seal in the largest centred square of r (side clamped to MIN_SIDE..MAX_SIDE), only rows of s inside r.
// hollow: without the heptagram and everything inside it (the alert covers them, v2seance), only the ground's glow.
void draw(scanr::S& s, const v2theme::Rect16& r, const seal::State& st, const Inks& k, bool hollow = false);

// Sigil k's centre and outline radius in r (the tests read the sigils' ink here).
void sigilAt(const v2theme::Rect16& r, int k, int& x, int& y, int& rs);
// All 12 at once (one geometry).
struct Sigils { int x[cview::MAX_NODES], y[cview::MAX_NODES], rs; };
Sigils sigils(const v2theme::Rect16& r);

}  // namespace v2seal
