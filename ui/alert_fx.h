// alert_fx.h -- an alert video's transitions (2.0 alerts, layer 2; spec docs/superpowers/specs/2026-12-05-alert-video-transitions-design.md).
//
// The names are what an alert block's "in" and "out" keys accept (ui/v2/loader.cpp reads them through fxFrom); the values
// are what v2theme::AlertX::fxIn / fxOut hold. This header stays free of drawing code so the loader can include it.
// Integer only (the C5 has no FPU).
#pragma once
#include <stdint.h>
#include <string.h>

namespace alertfx {

// FX_CUT: no transition (the video simply appears or goes); its length is ignored. The order is the loader's name order.
enum Fx : uint8_t { FX_CUT, FX_BLEED, FX_RUNERAIN, FX_HEXDECODE, FX_CASCADE, FX_SIGIL, FX_TUBE, FX_POSSESSION, FX_BURN,
                    FX_INVOCATION, FX_GIBSON, FX_N };

inline constexpr const char* kFxNames[FX_N] = {"cut", "bleed", "runerain", "hexdecode", "cascade", "sigil", "tube",
                                               "possession", "burn", "invocation", "gibson"};

// The key's name for f; "" for FX_N or any value out of range.
inline const char* fxName(Fx f) { return (unsigned)f < (unsigned)FX_N ? kFxNames[f] : ""; }

// The transition a name stands for (exact, lower case). False, out unchanged, for any other text.
inline bool fxFrom(const char* name, Fx& out) {
    if (!name) return false;
    for (int i = 0; i < FX_N; ++i)
        if (!strcmp(name, kFxNames[i])) { out = (Fx)i; return true; }
    return false;
}

}  // namespace alertfx
