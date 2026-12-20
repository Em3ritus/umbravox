// WiFi capture: promiscuous sniffing across both bands, deduplicated.
//
// Hardware-side by nature, so it lives here rather than in ui/. It owns the
// radio and publishes into a ui::State, which is the only thing the screen
// ever sees.
#pragma once
#include <stdint.h>
#include "model.h"
#include "signatures.h"
class Print;
namespace applog { struct Source; }

namespace bridgewire { struct Ap; }

namespace cap {
// Bounded bridge iterator: at most 32 records examined per call; no table sorting.
// Returns 1 record, 0 more work, -1 end. Cursor generation resets on rollover.
void bridgePlan(char* out, unsigned cap);
int bridgeNext(uint32_t& cursor, uint32_t& generation, bridgewire::Ap& out, uint32_t now, uint32_t& staleVisits);

// Main-loop bounded CSV snapshot source; slot 0..767.
size_t evidenceCsvRow(unsigned slot,char* out,size_t capacity,uint32_t now,uint32_t epoch);

void begin();

// Advance the channel hop. Call every loop; it decides when to move.
void tick(uint32_t nowMs);

// Publish counts, per-channel load and the contact field into `s`.
void fill(ui::State& s, uint32_t nowMs);

// Fill codex rows starting `offset` rows down. WS native uses a cached global
// strongest-RSSI-first order; legacy retains newest-first/index-based detail.
// `only5` restricts to the 5GHz band, which is what the 5 GHZ tile opens.
void fillSights(ui::State& s, int offset, bool only5, bool locatedOnly=false);
void fillDetailByAddress(ui::State& s, const uint8_t* mac, uint32_t nowMs);
// Local station observations for the selected AP; native engine only.
void fillClients(ui::State& s,int offset,int limit,uint32_t nowMs);
uint16_t sightCount(bool only5);

// Everything known about the device at `index` in that filtered list.
void fillDetail(ui::State& s, int index, bool only5, uint32_t nowMs);

// The strongest recent signature hit. False if nothing has ever matched.
bool lastAlert(ui::AlertRec& out);

// Fold in a sighting that a node heard, through the same dedup and counting
// path as our own.
// `ageMs` is how long ago the node heard it, so the Core can date the fix.
// `src` is 0 for this radio, or a node's slot + 1 -- whoever gets credit for
// first discovering the device.
void ingest(const uint8_t* bssid, int8_t rssi, uint8_t chan, uint8_t band,
            const char* ssid, uint32_t ageMs, uint8_t src, uint16_t auth);

// Devices first discovered by that source. A node camped on a busy channel
// relays a great deal while discovering very little; this is the number that
// says whether it is earning its place.
uint16_t foundBy(uint8_t src);

// Deauthentication/disassociation frames: total, and the rate in the last
// window. A flood is the one finding here that is measured rather than
// matched.
// Project located devices onto the territory map at the given scale.
void fillPlots(ui::State& s, int rangeM, int32_t myLat7, int32_t myLon7, bool haveFix, int mapRadius=42);

// Probe requests: observed requests, not proof of prior network membership.
void fillEchoes(ui::State& s, int offset, uint32_t nowMs,int limit=ui::MAX_ECHO_ROWS);
uint16_t echoCount();
uint32_t probeFrames();

uint32_t deauths();
uint32_t deauthPerS();

// Emit WiFi rows of a WigleWifi-1.6 CSV. The caller writes the markers and
// the column header; `skipped` accumulates rows dropped for want of a
// position or a clock.
// The WIGLE console dump uses this; the SD log appends through logSource().
uint32_t exportRows(Print& out, uint32_t& skipped);

// The table's rows, first-seen order, for the append-only logger (applog.h).
applog::Source& logSource();

// Rows without a position or date, for nofix.csv. `boot` is stamped on each row.
applog::Source& nofixSource(uint32_t boot);

// Clear the dedup table and its counts for a log rollover, keeping the dial,
// alerts and probes. Main loop only (between cap::tick and the draw).
void rollover();

// How many known APs carry a position. The gap between this and uniques()
// is what will not upload to WiGLE.
uint16_t locatedCount();

bool setRawCapture(bool on);
void setDwell(uint16_t ms);
void setActive(bool on);
// Hold one channel instead of sweeping. 0 resumes the sweep.
void setCamp(int chan);
bool camping();
void setBands(uint8_t mode);   // 0 both, 1 = 2.4 only, 2 = 5 only
void reset();

// Diagnostics for the console.
uint32_t frames();      // every sighting in the table, local or relayed
uint32_t localFrames(); // only what this radio heard
uint32_t uniques();     // distinct BSSIDs
uint16_t tableUse();    // dedup slots used
uint16_t tableCap();
// Frames from new APs dropped because the table was past its insert limit
// (dedup.h): the backstop behind the rollover, zero in normal running.
uint32_t tableDrops();
// Inserts that needed a probe chain past dedup::PROBE_LIMIT while the table
// was not crowded: under the keyed hash, the sign of a collision flood.
uint32_t longProbes();
// Evil-twin checks deferred because the visit budget was spent (a beacon
// flood), checks lost from the full deferral queue, and checks dropped by a
// rollover before they ran (twinbudget.h).
void twinStats(uint32_t& deferred, uint32_t& lost, uint32_t& stale);

} // namespace cap
