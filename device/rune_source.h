// The device's runesession::Source: what a Rune session streams, read from capture (APs), blescan (BLE
// addresses), meshcore (nodes), the GNSS fix and enrolment. One shared instance; each session keeps its
// own place in the tables (rune_cursor.h), so the BLE and USB sessions never disturb each other.
// Loop task only: runesession::command and pump, and so every call here, run there.
#pragma once
#include "rune_session.h"

namespace runesource {
runesession::Source& source();
}
