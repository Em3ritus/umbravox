// See logging.h. Pure: the card is reached only through sdlog.h, so this
// compiles and tests on the host with no Arduino.
#include "logging.h"
#include "storage_paths.h"
#include "sdlog.h"
#include "savehold.h"
#include "csv.h"
#include "wigle.h"
#include <stdio.h>
#include <string.h>

namespace logging {
namespace {

State    st = IDLE;
Hooks    hk;
bool     want = false;
bool     saving_ = false;
uint32_t stopAt = 0, stopLoss = 0;
uint32_t startedMs = 0;
uint32_t nextFlushMs = 0;
uint32_t rows = 0, skipped = 0;
uint32_t nRolls = 0;
// Names sessions when no date is known yet. The in-memory counter restarts at
// 0 each boot, so begin() seeds it from the card (sdlog::maxIndex scans for
// existing WD-NNNN.CSV/.csv, any case) to advance PAST them -- so a reboot before a GPS fix
// cannot overwrite an earlier dateless session (spec s7).
uint32_t counter = 0;
char     name[64] = "";
// Latched when a flush fails with the card STILL present (full / I/O error, as
// opposed to a card that was simply removed). main reads+clears it and writes
// one diagnostic line, so this file keeps no dependency on elog.
bool     writeErr = false;
// Latched when the session file came up shorter than committed and logging
// moved to a new file (main logs it).
bool     fileRestart = false;

// The append machinery: one cursor per source, the session file's state, and
// the batch scratch (static: the loop task's stack is only 8 KB).
applog::Source*   srcs[2];
applog::Cursor    curs[2];
int               nSrc = 0;
applog::FileState fst;
applog::Pending   pend[applog::BATCH_ROWS];
char              header[320] = "";

// The nofix lane (Hooks::nofix): its own file in the session folder, created
// only when its first row is written, with its own state and cursor. The
// source shares the Wi-Fi source's done-bits, so a row lands in one file.
applog::Source*   nsrc = nullptr;
applog::Cursor    ncur;
applog::FileState nfst;
char              nofixName[72] = "";
char              nofixHead[320] = "";   // header + anchors known when it starts
char              anchorBuf[96] = "";

// The latest anchor per nofixrow::From, for the rest of the power-on. `owed`:
// noted since the current nofix file started, so not in its header yet.
struct Anchor { uint32_t ms = 0, utc = 0; bool known = false, owed = false; };
Anchor anchors[2];

// A rollover that is due but waiting for pending rows to reach the card.
// rollDueAt is set once, when it first becomes due, and never refreshed.
bool     rollWaiting = false;
uint32_t rollDueAt = 0, nextRollTry = 0;
// A RESET COUNTERS waiting on the same path: its clear replaces clearTables.
void   (*resetClear)() = nullptr;

// Anything earlier than this is the RTC's power-on default, not a real date.
constexpr uint32_t EPOCH_KNOWN = 1577836800u;   // 2020-01-01 00:00:00 UTC

// The last real date any caller handed in, and when, so a path that has no
// epoch of its own (STOP) can still name a file it has to start.
// The first real date of the power-on is also nofix.csv's GNSS anchor.
uint32_t knownEpoch = 0, knownEpochMs = 0;
void noteEpoch(uint32_t nowMs, uint32_t nowEpoch) {
    if (nowEpoch < EPOCH_KNOWN) return;
    const bool first = knownEpoch == 0;
    knownEpoch = nowEpoch; knownEpochMs = nowMs;
    if (first) noteAnchor(knownEpochMs, knownEpoch, nofixrow::GNSS);
}
uint32_t epochAt(uint32_t nowMs) {
    return knownEpoch ? knownEpoch + (nowMs - knownEpochMs) / 1000 : 0;
}

// sdlog's append calls as an applog::Sink.
struct SdSink : applog::Sink {
    bool open(const char* n, uint32_t& size) override { return sdlog::openAppend(n, size); }
    bool write(const char* d, uint32_t len) override { return sdlog::writeAppend(d, len); }
    bool close() override { return sdlog::closeAppend(); }
    bool truncate(const char* n, uint32_t len) override { return sdlog::truncateTo(n, len); }
} sink;

struct HeaderSink : ui_wigle::Sink {
    void put(const char* s) override {
        strncat(header, s, sizeof header - strlen(header) - 1);
    }
};

// Absolute path -- SD.open requires the leading '/'. A name already on the
// card is never used: appending to it would mix two sessions (and applog
// refuses it anyway), so fall through to the next free dateless number.
int reserveName(const char* legacy){
    char path[64],dir[64];
    if(sdlog::exists(legacy))return false;
    if(!storagepaths::session(path,sizeof path,legacy))return -1;
    snprintf(dir,sizeof dir,"%s",path);*strrchr(dir,'/')=0;
    if(sdlog::exists(dir))return false; // an existing session is never reused
    if(!sdlog::makeDir(dir))return -1;
    snprintf(name,sizeof name,"%s",path);return 1;
}
void makeName(uint32_t nowEpoch) {
    name[0]=0;
    if(!(sdlog::isDir(storagepaths::ROOT)||sdlog::makeDir(storagepaths::ROOT)) ||
       !(sdlog::isDir(storagepaths::SESSIONS)||sdlog::makeDir(storagepaths::SESSIONS))){writeErr=true;return;}
    char legacy[32];
    if(nowEpoch>=EPOCH_KNOWN){char ts[24];csv::stampUtc(ts,nowEpoch);
        snprintf(legacy,sizeof legacy,"/WD-%.4s%.2s%.2s-%.2s%.2s%.2s.csv",ts,ts+5,ts+8,ts+11,ts+14,ts+17);
        const int result=reserveName(legacy);if(result){if(result<0)writeErr=true;return;}
    }
    for(int i=0;i<100;i++){snprintf(legacy,sizeof legacy,"/WD-%04u.csv",unsigned(++counter%10000));const int result=reserveName(legacy);if(result){if(result<0)writeErr=true;return;}}
    writeErr=true; // no safe name: the append fails rather than reusing an old session
}

// The nofix source shares the Wi-Fi done-bits: clearing them twice is harmless.
void resetCursors() {
    for (int s = 0; s < nSrc; s++) applog::resetCursor(curs[s], *srcs[s]);
    if (nsrc) applog::resetCursor(ncur, *nsrc);
}

// Rows that could be written now (`final`: held ones too), both lanes.
uint32_t pending(uint32_t nowMs) {
    uint32_t n = applog::pendingRows(srcs, curs, nSrc, nowMs, true);
    if (nsrc) n += applog::pendingRows(&nsrc, &ncur, 1, nowMs, true);
    return n;
}

// nofix.csv's header: the format lines, then every anchor known now (so those
// are not owed to this file).
const char* buildNofixHeader() {
    int n = nofixrow::header(nofixHead, sizeof nofixHead, hk.bootId);
    if (knownEpoch)
        n += nofixrow::anchor(nofixHead + n, (int)sizeof nofixHead - n, hk.bootId,
                              knownEpochMs, knownEpoch, nofixrow::GNSS);
    const Anchor& r = anchors[nofixrow::RUNE];
    if (r.known)
        n += nofixrow::anchor(nofixHead + n, (int)sizeof nofixHead - n, hk.bootId,
                              r.ms, r.utc, nofixrow::RUNE);
    return nofixHead;
}

// The nofix batch, then the anchors owed to a started file. Same `limit` and
// `final` as the Wi-Fi batch. Its result counts only rows, not anchor lines.
applog::Result flushNofix(uint32_t nowMs, bool final, uint32_t limit) {
    applog::Result r{};
    r.ok = true;
    if (!storagepaths::companion(nofixName, sizeof nofixName, name, "nofix.csv")) return r;
    const bool wasStarted = nfst.started;
    r = applog::appendBatch(nofixName, nfst, sink, wasStarted ? nullptr : buildNofixHeader(),
                            &nsrc, &ncur, 1, limit, pend, nowMs, final, false);
    if (!r.ok) return r;
    if (!wasStarted && nfst.started)        // its header carried every anchor
        for (Anchor& a : anchors) a.owed = false;
    if (!nfst.started) return r;
    for (int k = 0; k < 2; k++) {
        Anchor& a = anchors[k];
        if (!a.owed) continue;
        if (!nofixrow::anchor(anchorBuf, sizeof anchorBuf, hk.bootId, a.ms, a.utc,
                              (nofixrow::From)k)) { a.owed = false; continue; }
        const applog::Result l = applog::appendLine(nofixName, nfst, sink, nullptr, anchorBuf);
        if (!l.ok) { r.ok = false; r.clash = l.clash; r.shrunk = l.shrunk; return r; }
        a.owed = false;
    }
    return r;
}

// A fresh file: nothing of it is on the card yet, every row is owed to it.
void newFile(uint32_t nowEpoch) {
    makeName(nowEpoch);
    resetCursors();
    fst = applog::FileState{};
    nfst = applog::FileState{};
    for (Anchor& a : anchors) a.owed = false;  // a new nofix file gets them in its header
    rows = skipped = 0;
}

// One capped batch. A failure with the card gone drops to NO_CARD; a failure
// with the card still there is retried at the next interval.
// `final` releases rows held for a better position (applog::holdVerdict):
// STOP, RESET and a due rollover pass it, so nothing held is cleared unwritten.
applog::Result flushOnce(uint32_t nowMs, uint32_t nowEpoch, bool final = false, uint32_t limit = applog::BATCH_ROWS) {
    if(!name[0])makeName(nowEpoch);
    if(!name[0]){applog::Result r{};r.ok=false;nextFlushMs=nowMs+FLUSH_MS;writeErr=sdlog::present();if(!sdlog::present())st=NO_CARD;return r;}
    applog::Result r = applog::appendBatch(name, fst, sink, header, srcs, curs, nSrc,
                                           limit, pend, nowMs, final || rollWaiting);
    if (r.ok && nsrc) {
        // The Wi-Fi lane counted the nofix lane's rows as waiting.
        const applog::Result n = flushNofix(nowMs, final || rollWaiting, limit);
        r.waiting = r.waiting > n.rows ? r.waiting - n.rows : 0;
        r.rows += n.rows;
        r.bytes += n.bytes;
        r.more = r.more || n.more;
        if (!n.ok) { rows += r.rows; r.ok = false; r.clash = n.clash; r.shrunk = n.shrunk; }
    }
    if (r.ok) {
        rows += r.rows;
        skipped = r.waiting;
        nextFlushMs = nowMs + (r.more ? CATCHUP_MS : FLUSH_MS);
        return r;
    }
    nextFlushMs = nowMs + FLUSH_MS;
    if (r.clash || r.shrunk) {
        // Someone else's file, or ours lost rows we had counted: a new file,
        // with the cursors reset so the whole table is logged into it.
        newFile(nowEpoch);
        nextFlushMs = nowMs + CATCHUP_MS;
        if (r.shrunk) fileRestart = true;
    }
    if (!sdlog::present()) st = NO_CARD;
    else if (!r.clash && !r.shrunk) writeErr = true;   // card there but the write failed
    return r;
}

// Up to FINAL_BATCHES, stopping early once drained or failing.
void drain(uint32_t nowMs, uint32_t nowEpoch) {
    for (int k = 0; k < FINAL_BATCHES && st == ACTIVE; k++) {
        const applog::Result r = flushOnce(nowMs, nowEpoch, true);
        if (!r.ok || !r.more) break;
    }
}

// Begin waiting for a roll (threshold or RESET), if not already.
void armRoll(uint32_t nowMs) {
    if (rollWaiting) return;
    rollWaiting = true;
    rollDueAt = nextRollTry = nowMs;
}

void doRoll(uint32_t nowMs, uint32_t nowEpoch, bool forced, uint32_t lost) {
    RollInfo info;
    info.wifiAps  = hk.wifiUniques ? hk.wifiUniques() : 0;
    info.bleAddrs = hk.bleUniques  ? hk.bleUniques()  : 0;
    info.forced = forced;
    info.lost = lost;
    info.reset = resetClear != nullptr;
    if (resetClear) resetClear();
    else if (hk.clearTables) hk.clearTables();
    resetClear = nullptr;
    nRolls++;
    rollWaiting = false;
    if (st == ACTIVE) {
        newFile(nowEpoch);
        info.newName = name;
        if (hk.onRollover) hk.onRollover(info);
        flushOnce(nowMs, nowEpoch);       // the new file, header first
    } else if (st == NO_CARD) {
        // Logging, but the card is out: the new table belongs in a new file
        // when the card returns, never appended to the old one.
        newFile(nowEpoch);
        info.newName = name;
        if (hk.onRollover) hk.onRollover(info);
    } else {
        resetCursors();                   // nothing logged; the table restarts
        if (hk.onRollover) hk.onRollover(info);
    }
}

// Forced: up to FINAL_BATCHES more (~800 rows, ~0.4 s), then count the rest.
void forceRoll(uint32_t nowMs, uint32_t nowEpoch) {
    drain(nowMs, nowEpoch);
    const uint32_t lost = pending(nowMs);
    doRoll(nowMs, nowEpoch, lost > 0, lost);
}

// What a flush this tick did, if any.
enum Flushed { NONE, FAILED, PARTIAL, DRAINED };
Flushed outcome(const applog::Result& r) {
    return !r.ok ? FAILED : r.more ? PARTIAL : DRAINED;
}

bool thresholdDue() {
    return applog::rolloverDue(hk.wifiUniques ? hk.wifiUniques() : 0,
                               hk.bleUniques ? hk.bleUniques() : 0);
}

// Runs every tick, so a due rollover is noticed within one loop, not one
// flush interval. It completes when a (final) flush drains everything, or is
// forced by the bounds in logging.h.
void checkRoll(uint32_t nowMs, uint32_t nowEpoch, Flushed f) {
    if (!thresholdDue() && !resetClear) { rollWaiting = false; return; }
    if (st != ACTIVE) { doRoll(nowMs, nowEpoch, false, 0); return; }
    armRoll(nowMs);
    if (f == NONE && (int32_t)(nowMs - nextRollTry) >= 0) {
        nextRollTry = nowMs + CATCHUP_MS;
        f = outcome(flushOnce(nowMs, nowEpoch));
    }
    if (f == DRAINED) { doRoll(nowMs, nowEpoch, false, 0); return; }
    const bool hard = applog::rolloverHard(hk.wifiUniques ? hk.wifiUniques() : 0,
                                           hk.bleUniques ? hk.bleUniques() : 0);
    if (hard || nowMs - rollDueAt >= ROLL_MAX_WAIT_MS)
        forceRoll(nowMs, nowEpoch);
}

void finishStop(bool wasActive, uint32_t lost) {
    if (wasActive) stopLoss = lost;
    const bool hadReset = resetClear != nullptr;
    want = false;
    saving_ = false;
    st = IDLE;
    name[0] = 0;
    rollWaiting = false;
    if (resetClear) {                     // a RESET was still draining: apply it
        resetClear();
        resetClear = nullptr;
        resetCursors();
    }
    if (wasActive && lost && hk.onStopLoss) hk.onStopLoss(lost, hadReset);
}

} // namespace

void start(uint32_t nowMs, uint32_t nowEpoch) {
    noteEpoch(nowMs, nowEpoch);
    if (st != IDLE) return;
    want = true;
    stopLoss = 0;
    newFile(nowEpoch);
    startedMs = nowMs;
    nextFlushMs = nowMs + FLUSH_MS;
    st = ACTIVE;
    if (sdlog::present()) flushOnce(nowMs, nowEpoch);   // creates the file; may demote
    else st = NO_CARD;
}

void requestStop(uint32_t nowMs) {
    if (saving_) return;
    want = false;
    if (st != ACTIVE) { finishStop(false, 0); return; }
    saving_ = true;
    stopAt = nowMs;
}
bool saving() { return saving_; }
uint32_t lastStopLoss() { return stopLoss; }

void stop(uint32_t nowMs) {
    uint32_t lost = 0;
    const bool wasActive = st == ACTIVE;
    if (wasActive) {
        // Drain everything (final: held rows too), bounded by the wall clock
        // and stopping at the first failed batch; then count what is left.
        const uint32_t t0 = hk.clockMs ? hk.clockMs() : 0;
        for (int k = 0; st == ACTIVE; k++) {
            if (hk.clockMs ? hk.clockMs() - t0 >= STOP_DRAIN_MAX_MS : k >= FINAL_BATCHES) break;
            // A clash/shrink starts a new file (dated from the session's
            // clock, not WD-NNNN) and owes it every row: keep draining.
            const applog::Result r = flushOnce(nowMs, epochAt(nowMs), true);
            if (!r.ok && !(r.clash || r.shrunk)) break;
            if (r.ok && !r.more) break;
        }
        lost = pending(nowMs);
    }
    finishStop(wasActive, lost);
}

void toggle(uint32_t nowMs, uint32_t nowEpoch) {
    if (saving_) return;
    if (st == IDLE) start(nowMs, nowEpoch);
    else stop(nowMs);
}

void begin(bool wasActive, const Hooks& h, uint32_t nowMs, uint32_t nowEpoch) {
    hk = h;
    nSrc = 0;
    if (hk.wifi) srcs[nSrc++] = hk.wifi;
    if (hk.ble)  srcs[nSrc++] = hk.ble;
    nsrc = hk.nofix;
    nfst = applog::FileState{};
    nofixName[0] = 0;
    for (Anchor& a : anchors) a = Anchor{};   // a new power-on: no anchors yet
    header[0] = 0;
    HeaderSink hs;
    ui_wigle::header(hs);
    st = IDLE;
    saving_ = false;
    stopLoss = 0;
    want = false;
    name[0] = 0;
    rollWaiting = false;
    resetClear = nullptr;
    knownEpoch = knownEpochMs = 0;
    noteEpoch(nowMs, nowEpoch);
    resetCursors();
    // Advance the dateless counter past any WD-NNNN.csv (or .CSV from older firmware) already on the card, so
    // a reboot before a GPS fix cannot overwrite an earlier dateless session.
    counter = sdlog::maxIndex("/umbravox/sessions/WD-", "");
    const auto legacyMax=sdlog::maxIndex("/WD-", ".csv");if(legacyMax>counter)counter=legacyMax;
    if (wasActive) start(nowMs, nowEpoch);   // a fresh file, never the old one
}

void tick(uint32_t nowMs, uint32_t nowEpoch) {
    noteEpoch(nowMs, nowEpoch);
    if (saving_) {
        // Keep the acknowledgement visible briefly before the first SD batch.
        const uint32_t age = nowMs - stopAt;
        if (age < 250) return;
        if (age >= STOP_DRAIN_MAX_MS) {
            finishStop(true, pending(nowMs));
            return;
        }
        const auto r = flushOnce(nowMs, nowEpoch, true, STOP_BATCH_ROWS);
        if ((r.ok && !r.more) || (!r.ok && !r.clash && !r.shrunk) || st != ACTIVE)
            finishStop(true, pending(nowMs));
        return; // no rollover/second batch in the same pass
    }
    // Notice a due roll before this tick's flush, so that flush is already
    // final (releases held rows) and can count as the drain.
    if (st == ACTIVE && thresholdDue()) armRoll(nowMs);
    Flushed f = NONE;
    if (st == NO_CARD) {
        if (sdlog::present()) {
            st = ACTIVE;
            f = outcome(flushOnce(nowMs, nowEpoch));   // may demote again
        }
    } else if (st == ACTIVE && (int32_t)(nowMs - nextFlushMs) >= 0 && (rollWaiting || !savehold::held(nowMs))) {
        f = outcome(flushOnce(nowMs, nowEpoch));
    }
    checkRoll(nowMs, nowEpoch, f);
}

void resetTables(void (*clear)(), uint32_t nowMs, uint32_t nowEpoch) {
    noteEpoch(nowMs, nowEpoch);
    if (saving_) { resetClear = clear; return; }
    if (st != ACTIVE) {
        if (clear) clear();
        resetCursors();
        return;
    }
    resetClear = clear;
    armRoll(nowMs);
    drain(nowMs, nowEpoch);               // usually everything, in one batch
    if (st == ACTIVE && pending(nowMs) == 0)
        doRoll(nowMs, nowEpoch, false, 0);
    // else: checkRoll finishes it on the next ticks, within the roll bounds.
}

void noteAnchor(uint32_t ms, uint32_t utc, nofixrow::From from) {
    if (from > nofixrow::RUNE) return;
    Anchor& a = anchors[from];
    a.ms = ms; a.utc = utc; a.known = true; a.owed = true;
}
uint32_t    bootId()                { return hk.bootId; }
State       state()                 { return st; }
bool        wantsActive()           { return want; }
bool        transitioning()         { return saving_ || rollWaiting || resetClear != nullptr; }
const char* fileName()              { return name; }
const char* nofixFileName()         {
    static char buf[sizeof nofixName];
    if (!name[0] || !storagepaths::companion(buf, sizeof buf, name, "nofix.csv")) buf[0] = 0;
    return buf;
}
uint32_t    lastRows()              { return rows; }
uint32_t    lastSkipped()           { return skipped; }
uint32_t    rollovers()             { return nRolls; }
uint32_t    sessionSecs(uint32_t nowMs) {
    return st == IDLE ? 0 : (nowMs - startedMs) / 1000;
}
bool        takeWriteError()        { bool e = writeErr; writeErr = false; return e; }
bool        takeFileRestart()       { bool e = fileRestart; fileRestart = false; return e; }

} // namespace logging
