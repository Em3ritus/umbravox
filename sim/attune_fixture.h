// Caller-supplied ATTUNE scene fixtures for host rendering/tests: the chrome
// state plus the settings cards' default data (tab 0, no editor open), the live
// view the device draws.
#pragma once
#include "../ui/attune_render.h"

namespace atnfix {

inline atnr::AttuneScene demo(uint8_t theme, uint32_t now = 5000) {
    atnr::AttuneScene s;
    s.gps = { true, 3, 12, 500 };
    s.nodes = 3; s.hasCell = true; s.battPct = 78; s.rec = atnr::Rec::Off;
    s.theme = theme; s.now = now;
    return s;
}

}  // namespace atnfix
