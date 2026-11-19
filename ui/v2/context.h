// context.h -- the 2.0 screen context (stage 4, plan decision 14): the Codex filter and the selected row, owned by the
// runner (PSRAM on the device). filter:k sets the filter and the Codex scene's filter overwrites it at each snapshot
// (v1 changes it too: Domain's all-contacts, Scan's fallback tiles); a list row's open sets the selection from the key
// copied at touch-down. Sources: codex.filter, selected.name, selected.band (v2data::read), readable on any screen.
#pragma once
#include <stdint.h>

namespace v2ctx {

struct Context {
    uint8_t filter;          // codr::Filter: 0 WIFI, 1 5 GHZ, 2 BLE, 3 LOCATED
    bool hasSel;             // a row was opened
    uint8_t selKind, selBand;   // the list source (v2data::Src) it came from; its band (0 2.4, 1 5, 2 BLE)
    char selKey[20];         // its stable key (uiproj::contactKey)
    char selName[33];        // its name as the row showed it ("" for a hidden network)
};

}  // namespace v2ctx
