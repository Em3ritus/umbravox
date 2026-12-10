// assets.h -- a format-2 theme's pictures (art/*.art), fonts (fonts/*.fnt) and alert videos (video/*.vid), read once at boot
// (PSRAM on the device, through alloc/free) and validated with today's artpack/fontpack parsers.
//
// Untrusted SD input: every file is measured with Source::size before it is read and refused over
// its cap; the art a theme lists is capped in total (artpack::MAX_ART_TOTAL). The parsed views
// point into the bytes, which live until release(). Picture blocks must be exactly their art's
// size, an alert block's clip must fit inside its rect, and a screen's animated pictures (clips too) cover at most
// 25600 px (v1 animAreaMax at 480 wide). 2.0 alerts, layer 2: an alert block's video (video/<name>.vid) is exactly its
// rect halved (themepack::parseVideo), all videos together at most v2lim::MAX_VIDEO_TOTAL bytes, outside that 25600 px.
// Any failure frees everything and refuses the theme with a one-line reason.
#pragma once
#include <stddef.h>
#include "theme.h"
#include "draw.h"

namespace v2assets {

constexpr int ANIM_AREA_MAX = 25600;   // scanr::animAreaMax(480)

using AllocFn = void* (*)(size_t);
using FreeFn = void (*)(void*);

struct Loaded {
    v2draw::Assets view;                                    // what drawing reads: null where nothing loaded
    artpack::Art art[v2lim::MAX_ART_FILES];
    fontpack::Font font[v2lim::MAX_FONT_FILES];
    scanr::RadarVideo video[v2lim::MAX_VIDEO_FILES];
    void* bytes[v2lim::MAX_ART_FILES + v2lim::MAX_FONT_FILES + v2lim::MAX_VIDEO_FILES];
};

bool load(const v2theme::Source& src, const v2theme::Theme& t, Loaded& out, AllocFn alloc, FreeFn free, char* why, size_t cap);
void release(Loaded& l, FreeFn free);

}  // namespace v2assets
