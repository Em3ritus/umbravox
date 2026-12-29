// Device side of perflog: sample the metrics once per interval, hold three rows
// in RAM, and append them to /perf.csv in one write -- one SD stall per 30 s
// rather than one per row. All card access goes through sdlog, and rotation
// reuses the diag log's rule so neither file can fill the card.
#include "perflog.h"
#include "elog.h"        // shouldRotate()
#include "sdlog.h"
#include "savehold.h"
#include "capture.h"
#include "blescan.h"
#include "meshcore.h"
#include "model.h"
#include <Arduino.h>
#include <esp_heap_caps.h>

namespace perflog {
namespace {

Acc      acc;
char     rows[BATCH][200];
int      nrows = 0;
uint32_t lastRow = 0, prevLoop = 0;
uint32_t lastWifi = 0, lastAdv = 0, lastReps = 0;     // totals at the last row
uint32_t lostRows = 0;                                // rows that never reached the card this boot
elog::Gate lostGate;

// Rows used to vanish without a trace when the card refused a write (a field run lost 1.2 h of rows while
// diag.log kept going). Count them and say so in the diag log, at most once a minute.
void lose(int rows, const char* why) {
    lostRows += (uint32_t)rows;
    if (lostGate.allow(millis(), 60000))
        elog::event(elog::WARN, "perf", "%s: %lu perf rows lost so far this boot", why, (unsigned long)lostRows);
}

// Write the buffered rows, with the header first when the file is new (a
// fresh card, or just after a rotation).
void writeRows() {
    if (nrows == 0) return;
    if (!sdlog::present()) { lose(nrows, "no card"); nrows = 0; return; }     // no card: rows are dropped, not queued

    size_t total = 0;
    for (int i = 0; i < nrows; i++) total += strlen(rows[i]);
    if (elog::shouldRotate(sdlog::sizeOf(PATH), (uint32_t)total, CAP))
        sdlog::rotate(PATH, OLD);
    if (sdlog::sizeOf(PATH) == 0 &&
        !sdlog::append(PATH, (const uint8_t*)header(), (uint32_t)strlen(header()))) {
        lose(nrows, "write of the /perf.csv header failed"); nrows = 0; return;
    }

    // One buffer, one append: the open/close is the expensive part.
    static char blob[BATCH * 200];
    size_t n = 0;
    for (int i = 0; i < nrows; i++) {
        const size_t l = strlen(rows[i]);
        memcpy(blob + n, rows[i], l);
        n += l;
    }
    if (!sdlog::append(PATH, (const uint8_t*)blob, (uint32_t)n)) lose(nrows, "write to /perf.csv failed");
    nrows = 0;
}

} // namespace

void loopStart(uint32_t now) {
    if (prevLoop) acc.gap(now - prevLoop);
    prevLoop = now;
}

void frame(uint32_t drawMs, uint32_t blitMs) { acc.frame(drawMs, blitMs); }

void tick(uint32_t now, const ui::State& s, bool dark) {
    if (nrows >= BATCH && !savehold::held(now)) writeRows();      // a full batch a HIGH alert held back
    if (now - lastRow < INTERVAL_MS) return;
    if (nrows >= BATCH) writeRows();                              // (a hold is shorter than an interval: never needs this)
    const uint32_t dt = lastRow ? now - lastRow : now;
    lastRow = now;

    Snap sn;
    sn.upS       = now / 1000;
    sn.dark      = dark;
    sn.heapFree  = ESP.getFreeHeap();
    sn.heapMin   = ESP.getMinFreeHeap();
    sn.heapBlock = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    sn.psramFree = ESP.getFreePsram();
    sn.stackFree = (uint32_t)uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t);

    const uint32_t wifi = cap::frames(), adv = blescan::adverts(), reps = meshcore::reportsRx();
    sn.wifiFrames = delta(wifi, lastWifi);     // reset-safe (perflog.h)
    sn.bleAdverts = delta(adv,  lastAdv);
    sn.reports    = delta(reps, lastReps);
    sn.wifiUniq = cap::uniques();
    sn.bleUniq  = blescan::uniques();
    sn.tableCap = cap::tableCap();
    sn.nodes    = s.nNodes;
    sn.lossPct  = s.meshLossPct;
    sn.camped   = s.coreCamping;
    sn.fix      = s.gpsFix;
    sn.theme    = s.set.theme;
    sn.sweep    = s.set.sweep;
    sn.rec      = s.logState;                      // 0 idle, 1 recording, 2 no card: so a log can say when recording stopped
    sn.coords     = s.meshCoords;                  // nodes is the handheld's own table only: a coordinator's cluster is here
    sn.coordNodes = s.meshCoordNodes;

    acc.sd(sdlog::takeMaxStallMs());               // what the card cost this interval
    row(rows[nrows], sizeof rows[nrows], acc, sn, dt);
    acc.clear();
    if (++nrows >= BATCH && !savehold::held(now)) writeRows();
}

void flush() { writeRows(); }

void dump(Print& out) {
    flush();                                       // include the rows still in RAM
    if (!sdlog::present()) { out.println("(no card)"); return; }
    if (!sdlog::dump(out, PATH)) out.println("(no perf.csv yet -- first rows land after 30 s)");
}

} // namespace perflog
