// seance.h -- GRIMOIRE's own alert (the "seance" rite of a 2.0 alert block): the Scan screen's seal answers the alert.
//
// The seal takes the alert's colour, its star opens like an iris on a ring of letters, a pointer spells the threat's name
// while runes catch fire, then the letters fade and candles light over the words. The level is counted, not only coloured:
// 4, 8 or 12 burning runes and 1, 2 or 3 candles. Integer maths only (the C5 has no FPU); any strip draws alone, so strips
// equal the whole frame, and nothing lands outside the rect. Words use the font in scope (FontScope), else the 5x7.
#pragma once
#include "../scan_render.h"

namespace v2seance {

constexpr int MIN_SIDE = 160;    // the smallest rect side the ring and its words fit
constexpr int MAX_FONT_H = 16;   // a taller theme font is refused (v2assets): three lines of it would leave the ring
constexpr int MAX_REGIONS = 11;  // regions() and moved() never need more

// One line of the settled card, as drawn: its text (cut to the ring with ".." when too long), place and scale.
struct Line { char text[24]; int x, y, w, h, scale; };
struct Card { int cx, cy, inner; Line line[3]; int flames, candles; };   // line: the threat, the why, the device
Card card(const uieng::Rect& area, const scanr::AlertScene& a);

int  letterAt(const scanr::AlertScene& a, int age);   // the letter the pointer rests on (0..25), -1 while it moves or is gone
int  settledAt(const scanr::AlertScene& a);           // the age (ms) after which only the flames move
void draw(scanr::S& s, const uieng::Rect& area, const scanr::AlertScene& a, uint16_t edge);
int  regions(const uieng::Rect& area, const scanr::AlertScene& a, uieng::Rect* out, int cap);   // what still moves once settled
// What changed between the frame at age `was` and this one (a.age), for any two ages; 0: nothing. Same alert only.
int  moved(const uieng::Rect& area, const scanr::AlertScene& a, int was, uieng::Rect* out, int cap);

}  // namespace v2seance
