// limits.h -- fixed limits for UMBRAVOX 2.0 theme files (docs/v2/format.md).
//
// PROVISIONAL (stage 1): chosen to be comfortably inside PSRAM and the loader's
// one scratch buffer. They are replaced by measured numbers once real blocks
// exist (spec: "limits ... chosen from PSRAM and speed measurements"), and the
// submission pipeline will read the same values.
#pragma once

namespace v2lim {
constexpr int PANEL_W = 480;                 // Waveshare 3.5" landscape
constexpr int PANEL_H = 320;
constexpr unsigned MAX_MANIFEST = 8192;      // theme.json bytes
constexpr unsigned MAX_SCREEN_FILE = 16384;  // screens/<id>.json bytes (also the loader's scratch size)
constexpr int MAX_SCREENS = 32;
constexpr int MAX_BLOCKS_PER_SCREEN = 48;
constexpr int MAX_BLOCKS = 512;              // per theme
constexpr int MAX_ID = 15;                   // screen id chars: [a-z0-9_]
constexpr int MAX_NAME = 20;                 // as v1 (limits.json MAX_NAME)
constexpr int MAX_AUTHOR = 24;               // as v1 (limits.json MAX_AUTHOR)
}  // namespace v2lim
