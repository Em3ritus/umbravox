// A node in Sigil mode (`mesh sigil`): it joins a sigil-sense core's cluster instead of our
// own mesh. node_main.cpp hands the radio over to this at boot when the saved mode is Sigil;
// the logic lives in sigil_node.h (state machine) and sigil_cluster.h (wire format).
#pragma once
#include <stdint.h>

namespace sigilrun {
void setup(const uint8_t selfMac[6]);   // after Wi-Fi is in STA mode; sets up ESP-NOW and capture
void loop();                            // call every loop(); returns quickly
}
