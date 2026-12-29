// NMEA 0183 parser. No hardware in it, on purpose.
//
// Nothing here touches a UART, so the simulator and the host can feed it
// canned sentences and the device feeds it bytes off GPIO 4. That split is the
// same one `State` draws: the parser is logic, the wiring lives in device/.
#pragma once
#include <stdint.h>

namespace ui {
namespace Gnss {

struct Fix {
    bool     valid = false;   // a GGA with quality > 0 has been seen; fresh() is the test
    int32_t  lat7  = 0;       // degrees x 10^7, north positive
    int32_t  lon7  = 0;       // degrees x 10^7, east positive
    uint8_t  used  = 0;       // satellites in the solution
    uint32_t atMs  = 0;       // millis() the fix landed, for staleness
    int32_t  altDm = 0;       // metres above sea level x 10 (0 when the GGA gave none)
    uint16_t spdCms = 0;      // ground speed, cm/s, from the last RMC (0 when it had no solution)
};

// UTC seconds since the epoch, or 0 before the receiver has reported a date.
//
// GGA carries the time but not the date; only RMC carries the date. A log
// timestamped from GGA alone is right about the hour and wrong about the
// year, which is worse than having no timestamp -- so this stays 0 until an
// RMC has been seen.
uint32_t utcEpoch(uint32_t nowMs);

// Days-from-civil. Exposed for the tests; nothing about it is GNSS-specific.
uint32_t toEpoch(int y, int mo, int d, int h, int mi, int s);

// One character off the wire. Lines are assembled internally; a complete,
// checksum-valid sentence updates state.
void feed(char c, uint32_t nowMs);

// A whole sentence, with or without its line ending. For tests.
bool sentence(const char* s, uint32_t nowMs);

const Fix& fix();

// Satellites in view, summed across constellations.
//
// GSV is emitted per talker (GP, GL, GA, GB...), each reporting only its own
// total, so reading "the last GSV" undercounts and can report fewer in view
// than GGA reports in use. Totals are kept per talker and added.
uint8_t inView();

// A fix older than this is not a position any more.
constexpr uint32_t FRESH_MS = 5000;
bool fresh(uint32_t nowMs);

// What the receiver said last, fix or not: the GPS console command and the
// bring-up checklist read this, nothing gates on it.
struct Status {
    uint8_t  quality = 0;   // last GGA fix quality (0 = no solution)
    uint8_t  sats    = 0;   // satellites in that GGA, even at quality 0
    uint8_t  mode    = 0;   // last GSA fix mode: 1 none, 2 2D, 3 3D (0 = no GSA yet)
    uint16_t hdop100 = 0;   // last GGA HDOP x100 (99.99 = no solution; 0 = empty)
};
const Status& status();

// A receiver is there and talking, fix or not: any byte in the last HEARD_MS.
constexpr uint32_t HEARD_MS = 10000;
bool heard(uint32_t nowMs);

// Bring-up counters. `bytes` counts every byte fed, good or not, so "bytes
// but nothing good" (a baud mismatch) is told apart from "no bytes" (wiring).
struct Counts {
    uint32_t bytes = 0, lastByteMs = 0;
    uint32_t rmc = 0, gga = 0, gsa = 0, gsv = 0, txt = 0, other = 0;   // accepted, by type
};
const Counts& counts();

uint32_t good();   // sentences accepted
// Lines rejected: bad or missing checksum, overlong, control bytes, no '$',
// or cut off by the next '$'. Every NEO-6M sentence carries a checksum, and
// jumper wires drop bytes, so a line without one is noise, not a sentence.
uint32_t bad();
uint32_t qualZero(); // GGAs with quality 0 (no solution): counted, not acted on
void reset();

} // namespace Gnss
} // namespace ui
