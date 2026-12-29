// Host test for the logging state machine. sdlog is faked with an in-memory
// card, and the capture tables with fake row sources, so start/stop/timer/
// resume, append-only flushing, the rollover and RESET COUNTERS are pinned
// without hardware.
#include "../device/logging.h"
#include "../device/sdlog.h"
#include "../device/savehold.h"
#include "../device/wigle.h"
#include "../device/nofixrow.h"
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>
#include <set>

// --- fake card (sdlog) ----------------------------------------------------
namespace {
bool cardPresent = true;
uint32_t maxOnCard = 0;
int forcedMax = -1;
std::map<std::string, std::string> files;
std::set<std::string> dirs;bool failMkdir=false;
std::string openName;
bool isOpen = false, failWrites = false;
// A card whose last flush silently fails: the tail of each append never
// lands. `verifyClose` = sdlog's size check after the flush (the fix).
int  dropTail = 0; bool verifyClose = true;
uint32_t sizeAtOpen = 0, written = 0;
// The wall clock logging reads for its STOP bound; each batch "costs" cardMs.
uint32_t fakeClock = 0, cardMs = 10;
int opens = 0;
}
namespace sdlog {
bool begin() { return cardPresent; }
bool present() { return cardPresent; }
// FAT matches names case-insensitively, so the fake card does too: every
// lookup goes through find(), which returns the stored key whatever its case.
static bool ieq(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    return true;
}
static std::string find(const std::string& n) {
    for (auto& kv : files) if (ieq(kv.first, n)) return kv.first;
    return n;
}
// maxOnCard >= 0 forces the scan's answer (a scan that missed a file);
// -1 runs the real matcher over the card's files.
uint32_t maxIndex(const char* prefix, const char* suffix) {
    if (forcedMax >= 0) return (uint32_t)forcedMax;
    uint32_t hi = 0, v;
    for (auto& kv : files) if (matchIndex(kv.first.c_str(), prefix, suffix, v) && v > hi) hi = v;
    for(const auto& d:dirs)if(matchIndex(d.c_str(),prefix,suffix,v)&&v>hi)hi=v;
    return hi;
}
bool isDir(const char* name){for(const auto& d:dirs)if(ieq(d,name))return true;return false;}
bool exists(const char* name) { return cardPresent && (files.count(find(name))||isDir(name)); }
bool makeDir(const char* p){if(!cardPresent||failMkdir||exists(p))return false;dirs.insert(p);return true;}
bool openAppend(const char* name, uint32_t& size) {
    if (!cardPresent) return false;
    opens++;
    fakeClock += cardMs;
    openName = find(name); isOpen = true;
    size = (uint32_t)files[openName].size();
    sizeAtOpen = size; written = 0;
    return true;
}
bool writeAppend(const char* d, uint32_t len) {
    if (!isOpen || failWrites) return false;
    files[openName].append(d, len);
    written += len;
    return true;
}
bool closeAppend() {
    const bool was = isOpen; isOpen = false;
    std::string& f = files[openName];
    if (dropTail) f.resize(f.size() > (size_t)dropTail ? f.size() - dropTail : 0);
    const bool ok = was && !failWrites;
    return verifyClose ? applog::closeVerified(ok, sizeAtOpen, written, (uint32_t)f.size()) : ok;
}
bool truncateTo(const char* nm, uint32_t len) {
    const std::string name = find(nm);
    if (!cardPresent || !files.count(name)) return false;
    if (files[name].size() > len) files[name].resize(len);
    return true;
}
}

// --- fake capture tables ----------------------------------------------------
struct FakeSrc : applog::Source {
    const char* tag;
    std::vector<applog::Verdict> v;
    std::vector<uint8_t> bits = std::vector<uint8_t>(32768 / 8);
    explicit FakeSrc(const char* t) : tag(t) {}
    uint32_t count() override { return (uint32_t)v.size(); }
    uint32_t capacity() override { return 32768; }
    uint8_t* doneBits() override { return bits.data(); }
    // held = rows that follow capture's hold rule (located, still heard).
    std::vector<bool> heldRow;
    applog::Verdict verdict(uint32_t i, uint32_t now, bool final) override {
        if (i < heldRow.size() && heldRow[i])
            return applog::holdVerdict(true, 7, now, now, now, final);  // heard just now
        return v[i];
    }
    int format(uint32_t i, char* buf, int n) override {
        return snprintf(buf, (size_t)n, "%s%05u\n", tag, (unsigned)i);
    }
    void add(int n, applog::Verdict x = applog::WRITE) { while (n--) v.push_back(x); }
};
FakeSrc wifi("W"), ble("B");
uint32_t wifiU() { return (uint32_t)wifi.v.size(); }
uint32_t bleU()  { return (uint32_t)ble.v.size(); }
int clears = 0;
void clearTables() { clears++; wifi.v.clear(); ble.v.clear(); }
int rolls = 0; bool lastForced = false, lastReset = false;
uint32_t rollAps = 0, lastLost = 0, totalLost = 0; std::string rollName;
void onRoll(const logging::RollInfo& r) {
    rolls++; rollAps = r.wifiAps; rollName = r.newName; lastForced = r.forced;
    lastReset = r.reset; lastLost = r.lost; totalLost += r.lost;
}

uint32_t clockMs() { return fakeClock; }
int stopReports = 0; uint32_t stopLost = 0; bool stopReset = false;
void onStop(uint32_t lost, bool reset) { stopReports++; stopLost = lost; stopReset = reset; }

// --- two lanes over one table (the nofix split) ------------------------------
// One row array, one done-bits array: the Wi-Fi lane takes placed rows (located
// with a date), the nofix lane the rest, both after the hold (splitVerdict).
struct LRow { bool located; uint32_t epoch, firstMs, lastMs; };
std::vector<LRow> lrows;
std::vector<uint8_t> lbits(32768 / 8);
struct Lane : applog::Source {
    bool nofix; const char* tag;
    Lane(bool n, const char* t) : nofix(n), tag(t) {}
    uint32_t count() override { return (uint32_t)lrows.size(); }
    uint32_t capacity() override { return 32768; }
    uint8_t* doneBits() override { return lbits.data(); }
    applog::Verdict verdict(uint32_t i, uint32_t now, bool final) override {
        const LRow& r = lrows[i];
        return applog::splitVerdict(nofix, r.located, r.epoch, r.firstMs, r.lastMs, now, final);
    }
    int format(uint32_t i, char* buf, int n) override {
        return snprintf(buf, (size_t)n, "%s%05u\n", tag, (unsigned)i);
    }
};
Lane lw(false, "W"), ln(true, "N");
constexpr uint32_t BOOT = 0xB007u;
uint32_t laneU() { return (uint32_t)lrows.size(); }
void clearLanes() { clears++; lrows.clear(); }
static logging::Hooks laneHooks() {
    logging::Hooks h;
    h.wifi = &lw; h.nofix = &ln; h.bootId = BOOT;
    h.wifiUniques = laneU; h.clearTables = clearLanes; h.onRollover = onRoll;
    h.clockMs = clockMs; h.onStopLoss = onStop;
    return h;
}
static void addUnplaced(uint32_t lastMs) { lrows.push_back({false, 0, lastMs, lastMs}); }
static void addPlaced(uint32_t lastMs, uint32_t epoch) { lrows.push_back({true, epoch, lastMs, lastMs}); }
static std::string nofixPath(const std::string& wifiCsv) {
    const size_t k = wifiCsv.rfind("/wifi.csv");
    return k == std::string::npos ? std::string() : wifiCsv.substr(0, k) + "/nofix.csv";
}
static std::string nofixHeader() {
    char b[256]; nofixrow::header(b, sizeof b, BOOT); return b;
}
static std::string anchorLine(uint32_t ms, uint32_t utc, nofixrow::From f) {
    char b[96]; nofixrow::anchor(b, sizeof b, BOOT, ms, utc, f); return b;
}

static logging::Hooks hooks() {
    logging::Hooks h;
    h.wifi = &wifi; h.ble = &ble;
    h.wifiUniques = wifiU; h.bleUniques = bleU;
    h.clearTables = clearTables; h.onRollover = onRoll;
    h.clockMs = clockMs; h.onStopLoss = onStop;
    return h;
}
static void fresh() {
    dirs.clear();failMkdir=false;files.clear(); wifi.v.clear(); ble.v.clear(); wifi.heldRow.clear(); ble.heldRow.clear();
    cardPresent = true; failWrites = false; maxOnCard = 0; forcedMax = -1; dropTail = 0; verifyClose = true;
    cardMs = 10; stopReports = 0; stopLost = 0; stopReset = false;
    clears = rolls = 0; opens = 0; totalLost = 0;
    lrows.clear(); std::fill(lbits.begin(), lbits.end(), 0);
}
static std::string header() {
    struct S : ui_wigle::Sink { std::string s; void put(const char* p) override { s += p; } } s;
    ui_wigle::header(s);
    return s.s;
}
static int occurrences(const std::string& hay, const std::string& needle) {
    int n = 0;
    for (size_t p = hay.find(needle); p != std::string::npos; p = hay.find(needle, p + 1)) n++;
    return n;
}
static std::string row(const char* tag, unsigned i) {
    char b[16]; snprintf(b, sizeof b, "%s%05u\n", tag, i); return b;
}

static int fails = 0;
static void check(const char* what, bool ok) {
    printf(ok ? "  ok   %s\n" : "  FAIL %s\n", what);
    if (!ok) fails++;
}

constexpr uint32_t T0 = 1792972800u;    // 2026-10-26, a known date

int main() {
    using namespace logging;

    printf("start opens a session file with the WiGLE header:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    check("begins idle", state() == IDLE);
    wifi.add(3); ble.add(1);
    start(1000, T0);
    check("now active", state() == ACTIVE);
    const std::string f1 = fileName();
    check("nofix name is the session folder's nofix.csv", f1.size() > 9 && nofixFileName() == f1.substr(0, f1.size() - 8) + "nofix.csv");
    check("file created", files.count(f1) == 1);
    check("file = header + the rows already in the table",
          files[f1] == header() + row("W", 0) + row("W", 1) + row("W", 2) + row("B", 0));

    printf("the timer appends only new rows, at FLUSH_MS and not before:\n");
    wifi.add(2);
    const std::string before = files[f1];
    tick(1000 + FLUSH_MS - 1, T0);
    check("no flush before the interval", files[f1] == before);
    tick(1000 + FLUSH_MS, T0);
    check("appended exactly the two new rows",
          files[f1] == before + row("W", 3) + row("W", 4));
    check("header once", occurrences(files[f1], header()) == 1);
    check("lastRows counts the session's rows", lastRows() == 6);

    printf("rows waiting for a fix are retried and counted:\n");
    wifi.add(1, applog::WAIT);
    tick(1000 + 2 * FLUSH_MS, T0);
    check("waiting row not written", occurrences(files[f1], row("W", 5)) == 0);
    check("lastSkipped reports it", lastSkipped() == 1);
    wifi.v[5] = applog::WRITE;
    tick(1000 + 3 * FLUSH_MS, T0);
    check("written once it can be", occurrences(files[f1], row("W", 5)) == 1);

    printf("stop forces a final append and closes:\n");
    wifi.add(1);
    stop(1000 + 3 * FLUSH_MS + 5);
    check("final row on the card", occurrences(files[f1], row("W", 6)) == 1);
    check("now idle", state() == IDLE);
    check("file name cleared", fileName()[0] == 0);
    check("nofix name cleared when idle", nofixFileName()[0] == 0);

    printf("a backlog drains in capped batches, catching up quickly:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    wifi.add(450);
    start(0, T0);
    const std::string fb = fileName();
    check("first flush capped at BATCH_ROWS",
          occurrences(files[fb], "\nW") == (int)applog::BATCH_ROWS);
    tick(CATCHUP_MS - 1, T0);
    check("not before CATCHUP_MS", occurrences(files[fb], "\nW") == (int)applog::BATCH_ROWS);
    tick(CATCHUP_MS, T0);
    check("catch-up after CATCHUP_MS", occurrences(files[fb], "\nW") == 2 * (int)applog::BATCH_ROWS);
    tick(2 * CATCHUP_MS, T0);
    check("all 450 rows, each once", occurrences(files[fb], "\nW") == 450);
    stop(3 * CATCHUP_MS);

    printf("toggle alternates:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    toggle(10, T0); check("toggle -> active", state() == ACTIVE);
    toggle(20, 0);  check("toggle -> idle", state() == IDLE);

    printf("auto-resume:\n");
    begin(true, hooks(), 0, T0);
    check("begin(wasActive) resumes active", state() == ACTIVE);
    begin(false, hooks(), 0, T0);
    check("begin(idle) stays idle", state() == IDLE);

    printf("NO_CARD is entered and left:\n");
    fresh();
    cardPresent = false;
    begin(false, hooks(), 0, T0);
    start(0, T0);
    check("start with no card -> NO_CARD", state() == NO_CARD);
    check("wantsActive is true despite no card", wantsActive());
    cardPresent = true;
    tick(100, T0);
    check("card appears -> ACTIVE", state() == ACTIVE);

    printf("a later session starts a new file and logs the table again:\n");
    fresh();
    wifi.add(2);
    begin(true, hooks(), 0, T0);
    const std::string a = fileName();
    const std::string aBody = files[a];
    stop(50);
    begin(true, hooks(), 60, T0 + 60);
    check("a different file", a != fileName());
    check("the new file has the rows again", files[fileName()] == header() + row("W", 0) + row("W", 1));
    check("the earlier file untouched", files[a] == aBody);

    printf("new files are generated with a lowercase extension:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    start(0, T0);
    check("dated name is lowercase .csv", strcmp(fileName(), "/umbravox/sessions/WD-20261026-000000/wifi.csv") == 0);
    check("dated name format is exact", !strncmp(fileName(), "/umbravox/sessions/WD-2026", 24) && strstr(fileName(),"/wifi.csv"));
    fresh();
    begin(false, hooks(), 0, 0);
    start(0, 0);
    check("dateless name is exactly /WD-0001.csv", strcmp(fileName(), "/umbravox/sessions/WD-0001/wifi.csv") == 0);

    printf("dateless counter advances past files already on the card (any case):\n");
    fresh();
    files["/WD-0007.CSV"] = "OLD FIRMWARE\n";          // uppercase, earlier firmware
    begin(false, hooks(), 0, 0);
    start(0, 0);
    check("old WD-0007.CSV -> WD-0008.csv", strcmp(fileName(), "/umbravox/sessions/WD-0008/wifi.csv") == 0);
    check("old file untouched", files["/WD-0007.CSV"] == "OLD FIRMWARE\n");
    fresh();
    files["/WD-0012.Csv"] = "MIXED\n";
    files["/wd-0003.csv"] = "LOWER PREFIX\n";
    begin(false, hooks(), 0, 0);
    start(0, 0);
    check("mixed-case .Csv counts -> WD-0013.csv", strcmp(fileName(), "/umbravox/sessions/WD-0013/wifi.csv") == 0);
    fresh();
    maxOnCard = 7; forcedMax = 7;
    begin(false, hooks(), 0, 0);
    start(0, 0);
    check("names past WD-0007 -> WD-0008", strcmp(fileName(), "/umbravox/sessions/WD-0008/wifi.csv") == 0);

    printf("a name that already exists is never reused, in any case:\n");
    const char* const exts[] = {".CSV", ".Csv", ".csv"};
    for (const char* ext : exts) {
        fresh();
        forcedMax = 0;                                      // the scan missed them
        const std::string dated = std::string("/WD-20261026-000000") + ext;
        const std::string dl = std::string("/WD-0001") + ext;
        files[dated] = "EARLIER SESSION\n";
        files[dl] = "EARLIER DATELESS\n";
        begin(false, hooks(), 0, T0);
        wifi.add(1);
        start(0, T0);
        printf("  existing %s\n", ext);
        check("not the dated name", strcasecmp(fileName(), dated.c_str()) != 0);
        check("not the existing dateless name", strcasecmp(fileName(), dl.c_str()) != 0);
        check("earlier dated file untouched", files[dated] == "EARLIER SESSION\n");
        check("earlier dateless file untouched", files[dl] == "EARLIER DATELESS\n");
        check("no case-variant duplicate created", files.size() == 3);
        check("the session landed in its own file", files[fileName()] == header() + row("W", 0));
    }

    printf("a failed write latches the error and loses nothing:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    start(0, T0);
    const std::string fe = fileName();
    wifi.add(2);
    failWrites = true;
    tick(FLUSH_MS, T0);
    check("error latched", takeWriteError());
    check("latch clears on read", !takeWriteError());
    check("still active", state() == ACTIVE);
    failWrites = false;
    tick(2 * FLUSH_MS, T0);
    check("rows land on the retry, once each",
          files[fe] == header() + row("W", 0) + row("W", 1));
    stop(2 * FLUSH_MS + 1);

    printf("rollover at ROLLOVER_APS: drain, new file, cleared table:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    start(0, T0);
    const std::string r1 = fileName();
    wifi.add((int)applog::ROLLOVER_APS - 1);
    // Drain the backlog so the old file is complete before the roll.
    for (uint32_t t = CATCHUP_MS; t < 200 * CATCHUP_MS && occurrences(files[r1], "\nW") < (int)applog::ROLLOVER_APS - 1; t += CATCHUP_MS)
        tick(t, T0);
    check("no roll below the threshold", rolls == 0 && clears == 0);
    wifi.add(1);                                   // the ROLLOVER_APS-th AP
    uint32_t t = 300 * CATCHUP_MS;
    tick(t, T0 + 300);
    check("rolled once", rolls == 1 && clears == 1);
    check("reported the AP count", rollAps == applog::ROLLOVER_APS);
    check("not forced", !lastForced);
    check("a new file", rollName == fileName() && rollName != r1);
    check("old file holds every row exactly once, header once",
          occurrences(files[r1], "\nW") == (int)applog::ROLLOVER_APS &&
          occurrences(files[r1], header()) == 1 &&
          occurrences(files[r1], row("W", applog::ROLLOVER_APS - 1)) == 1);
    check("new file starts with the header", files[fileName()] == header());
    check("still active", state() == ACTIVE);
    const std::string oldBody = files[r1];
    wifi.add(2);                                   // capture continues
    tick(t + FLUSH_MS, T0 + 400);
    check("new rows go to the new file, from position 0",
          files[fileName()] == header() + row("W", 0) + row("W", 1));
    check("old file not touched after the roll", files[r1] == oldBody);
    check("rollovers() counts", rollovers() == 1);
    stop(t + FLUSH_MS + 1);

    printf("rollover waits for the backlog to drain:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    start(0, T0);
    const std::string r2 = fileName();
    wifi.add((int)applog::ROLLOVER_APS - 4000);
    uint32_t tw = 0;
    while (occurrences(files[r2], "\nW") < (int)applog::ROLLOVER_APS - 4000) { tw += CATCHUP_MS; tick(tw, T0); }
    wifi.add(4000);                                // a 4000-row burst crosses the line
    tw += CATCHUP_MS; tick(tw, T0);
    check("not rolled while rows are pending", rolls == 0);
    for (int k = 0; k < 40 && rolls == 0; k++) { tw += CATCHUP_MS; tick(tw, T0); }
    check("rolled after the drain, not forced", rolls == 1 && !lastForced && lastLost == 0);
    check("every row reached the old file first", occurrences(files[r2], "\nW") == (int)applog::ROLLOVER_APS);
    stop(tw + 1);

    printf("rollover with a failing card is forced after ROLL_MAX_WAIT_MS:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    start(0, T0);
    failWrites = true;
    wifi.add((int)applog::ROLLOVER_APS);
    check("not transitioning before a roll is due", !transitioning());
    tick(CATCHUP_MS, T0);
    check("not rolled at once", rolls == 0);
    check("a roll waiting on the card reads as transitioning", transitioning());
    tick(CATCHUP_MS + ROLL_MAX_WAIT_MS - 1, T0);
    check("not before ROLL_MAX_WAIT_MS", rolls == 0);
    tick(CATCHUP_MS + ROLL_MAX_WAIT_MS, T0);
    check("forced roll keeps capture going", rolls == 1 && clears == 1 && lastForced);
    check("the roll done: no longer transitioning", !transitioning());
    check("every unwritten row counted", lastLost == applog::ROLLOVER_APS);
    failWrites = false;
    stop(CATCHUP_MS + ROLL_MAX_WAIT_MS + 1);

    printf("BLE reaching its threshold rolls too:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    start(0, T0);
    ble.add((int)applog::ROLLOVER_BLE);
    for (uint32_t k = 1; k < 100 && rolls == 0; k++) tick(k * CATCHUP_MS, T0);
    check("rolled on BLE", rolls == 1 && clears == 1);
    stop(200 * CATCHUP_MS);

    printf("rollover while not logging just clears the table:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    wifi.add((int)applog::ROLLOVER_APS);
    tick(10, T0);
    check("cleared", clears == 1 && rolls == 1);
    check("no file written", files.empty());
    check("still idle", state() == IDLE);

    printf("RESET COUNTERS while logging is a rollover, never a lost cursor:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    wifi.add(3);
    start(0, T0);
    const std::string s1 = fileName();
    wifi.add(2);                                   // pending, not flushed yet
    int userClears = 0;
    struct UC { static void clear() { wifi.v.clear(); ble.v.clear(); } };
    resetTables(UC::clear, 500, T0 + 5);
    userClears = (int)wifi.v.size();
    check("pending rows reached the old file first",
          files[s1] == header() + row("W", 0) + row("W", 1) + row("W", 2) + row("W", 3) + row("W", 4));
    check("a new session file", strcmp(fileName(), s1.c_str()) != 0);
    check("the new file has the header", files[fileName()] == header());
    check("table cleared", userClears == 0);
    const std::string s1Body = files[s1];
    wifi.add(2);                                   // post-reset sightings
    tick(500 + FLUSH_MS, T0 + 20);
    check("post-reset rows logged in the new file from position 0",
          files[fileName()] == header() + row("W", 0) + row("W", 1));
    check("the old file kept every pre-reset row", files[s1] == s1Body);
    stop(500 + FLUSH_MS + 1);

    printf("RESET COUNTERS while idle just clears:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    wifi.add(3);
    resetTables(UC::clear, 10, T0);
    check("no file", files.empty() && state() == IDLE);
    wifi.add(1);
    start(20, T0);
    check("the next session logs from position 0", files[fileName()] == header() + row("W", 0));

    printf("a sustained flood above the drain rate still rolls, by the timer:\n");
    {
        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        const std::string old = fileName();
        const uint32_t R = 400;                    // new APs per second, > 200/s drain
        uint32_t t = 0, maxSeen = 0, dueAt = 0, rolledAt = 0, atRoll = 0;
        bool due = false;
        while (t < 200000 && rolls == 0) {
            t += 100;
            wifi.add((int)(R / 10));
            if (!due && wifi.v.size() >= applog::ROLLOVER_APS) { due = true; dueAt = t; }
            if (wifi.v.size() > maxSeen) maxSeen = (uint32_t)wifi.v.size();
            atRoll = (uint32_t)wifi.v.size();
            tick(t, T0);
            if (rolls) rolledAt = t;
        }
        printf("     (due at %u ms, rolled at %u ms, peak %u APs, lost %u)\n",
               (unsigned)dueAt, (unsigned)rolledAt, (unsigned)maxSeen, (unsigned)lastLost);
        check("rolled", rolls == 1 && clears == 1);
        check("within ROLL_MAX_WAIT_MS of becoming due", rolledAt - dueAt <= ROLL_MAX_WAIT_MS);
        check("ROLL_MAX_WAIT_MS is 30 s", ROLL_MAX_WAIT_MS == 30000);
        check("table never past the hard ceiling + one flush interval of arrivals",
              maxSeen <= applog::ROLL_HARD_APS + R * FLUSH_MS / 1000);
        check("forced, with a counted loss", lastForced && lastLost > 0);
        check("every row is on the card or counted lost (never silent)",
              (uint32_t)occurrences(files[old], "\nW") + lastLost == atRoll);
        stop(t + 1);
    }

    printf("a faster flood rolls at the hard ceiling, before the timer:\n");
    {
        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        uint32_t t = 0, maxSeen = 0;
        while (t < 200000 && rolls == 0) {
            t += 100;
            wifi.add(500);                          // 5000 APs/s
            if (wifi.v.size() > maxSeen) maxSeen = (uint32_t)wifi.v.size();
            tick(t, T0);
        }
        check("ROLL_HARD_APS is 27000", applog::ROLL_HARD_APS == 27000);
        check("rolled by the ceiling (well inside 30 s)", rolls == 1 && t < 10000);
        check("never past the ceiling + one tick of arrivals", maxSeen <= applog::ROLL_HARD_APS + 500);
        check("BLE has its own ceiling under its 4096 table",
              applog::ROLL_HARD_BLE > applog::ROLLOVER_BLE && applog::ROLL_HARD_BLE < 4096);
        stop(t + 1);
    }

    printf("the forced roll writes at most FINAL_BATCHES first:\n");
    {
        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        const std::string old = fileName();
        failWrites = true;
        wifi.add((int)applog::ROLLOVER_APS);
        tick(100, T0);
        failWrites = false;                          // the card recovers...
        wifi.add((int)(applog::ROLL_HARD_APS - applog::ROLLOVER_APS));   // ...a burst hits the ceiling
        tick(200, T0);
        check("rolled, forced", rolls == 1 && lastForced);
        check("old file got at most FINAL_BATCHES * BATCH_ROWS rows",
              occurrences(files[old], "\nW") <= FINAL_BATCHES * (int)applog::BATCH_ROWS);
        check("the rest is counted",
              (uint32_t)occurrences(files[old], "\nW") + lastLost == applog::ROLL_HARD_APS);
        stop(300);
    }

    printf("RESET with a 5000-row backlog: every row on the card or counted:\n");
    {
        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        const std::string old = fileName();
        tick(FLUSH_MS, T0);
        wifi.add(5000);
        resetTables(UC::clear, FLUSH_MS + 1, T0 + 1);
        check("not cleared while rows are still going to the card", rolls == 0 || clears == 0);
        uint32_t t = FLUSH_MS + 1;
        for (int k = 0; k < 100 && rolls == 0; k++) { t += CATCHUP_MS; tick(t, T0 + 1); }
        check("the reset completed", rolls == 1 && lastReset);
        check("table cleared by the user's clear", wifi.v.empty());
        check("old file has all 5000 rows (drained in time, nothing lost)",
              occurrences(files[old], "\nW") == 5000 && totalLost == 0);
        check("a new file", fileName() != old);
        stop(t + 1);

        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        const std::string old2 = fileName();
        wifi.add(5000);
        failWrites = true;                           // the card is failing
        resetTables(UC::clear, 10, T0 + 1);
        t = 10;
        for (int k = 0; k < 100 && rolls == 0; k++) { t += CATCHUP_MS; tick(t, T0 + 1); }
        check("forced after ROLL_MAX_WAIT_MS", rolls == 1 && lastForced && lastReset && t <= 10 + ROLL_MAX_WAIT_MS + CATCHUP_MS);
        check("the loss is counted, not silent",
              (uint32_t)occurrences(files[old2], "\nW") + lastLost == 5000);
        failWrites = false;
        stop(t + 1);
    }

    printf("a silently failed fsync is caught by the size check and retried:\n");
    {
        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        const std::string f = fileName();
        wifi.add(3);
        dropTail = 4;                              // the final flush loses 4 bytes
        tick(FLUSH_MS, T0);
        check("reported as a write error", takeWriteError());
        check("nothing committed: the fragment is cut back", files[f] == header());
        dropTail = 0;
        tick(2 * FLUSH_MS, T0);
        check("retried into the same file, each row once",
              files[f] == header() + row("W", 0) + row("W", 1) + row("W", 2));
        stop(2 * FLUSH_MS + 1);
    }

    printf("a file shorter than committed (undetected loss) moves to a new file:\n");
    {
        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        const std::string f = fileName();
        wifi.add(3);
        verifyClose = false; dropTail = 4;         // a sink that cannot tell
        tick(FLUSH_MS, T0);
        verifyClose = true; dropTail = 0;
        wifi.add(1);
        tick(2 * FLUSH_MS, T0);
        check("the short file is left alone", files[f].size() + 4 == header().size() + 3 * row("W", 0).size());
        check("the restart is reported once", takeFileRestart() && !takeFileRestart());
        check("a new session file", fileName() != f);
        tick(3 * FLUSH_MS, T0);
        check("the new file has the whole table, each row once",
              files[fileName()] == header() + row("W", 0) + row("W", 1) + row("W", 2) + row("W", 3));
        stop(3 * FLUSH_MS + 1);
    }

    printf("STOP drains the whole held backlog, within a wall-clock bound:\n");
    {
        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        const std::string f = fileName();
        wifi.add(2000); wifi.heldRow.assign(2000, true);   // a dense area, all in range
        tick(FLUSH_MS, T0);
        check("held through the routine flush", occurrences(files[f], "\nW") == 0);
        stop(FLUSH_MS + 1);
        check("STOP wrote all 2000 (10 batches, more than FINAL_BATCHES)",
              occurrences(files[f], "\nW") == 2000);
        check("nothing to report", stopReports == 0);

        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        const std::string g = fileName();
        wifi.add(2000); wifi.heldRow.assign(2000, true);
        cardMs = 1000;                                      // a slow card
        stop(1);
        check("STOP_DRAIN_MAX_MS is 3 s", STOP_DRAIN_MAX_MS == 3000);
        check("the bound stops the drain", occurrences(files[g], "\nW") < 2000);
        check("the remainder is reported exactly",
              stopReports == 1 && (uint32_t)occurrences(files[g], "\nW") + stopLost == 2000);

        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        wifi.add(2000); wifi.heldRow.assign(2000, true);
        failWrites = true;                                  // a failing card
        stop(1);
        check("failing card: every row reported", stopReports == 1 && stopLost == 2000);
        failWrites = false;
    }

    printf("STOP with a RESET still pending: drain, report, then clear:\n");
    {
        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        const std::string f = fileName();
        wifi.add(5000);
        failWrites = true;
        resetTables(UC::clear, 10, T0 + 1);                 // cannot drain: pending
        check("reset pending", rolls == 0);
        check("a pending reset reads as transitioning", transitioning());
        failWrites = false;
        cardMs = 500;                                       // slowish card
        stop(20);
        check("STOP applied it: no longer transitioning", !transitioning());
        check("rows on the card + reported == 5000",
              stopReports == 1 && stopReset &&
              (uint32_t)occurrences(files[f], "\nW") + stopLost == 5000);
        check("the reset's clear was applied", wifi.v.empty());
        check("idle", state() == IDLE);
    }

    printf("STOP when logging is already IDLE or NO_CARD:\n");
    {
        fresh();
        begin(false, hooks(), 0, T0);
        wifi.add(40);
        const int opensBefore = opens;
        stop(10);
        check("IDLE: stays idle, no report, no file, nothing drained",
              state() == IDLE && stopReports == 0 && files.empty() && opens == opensBefore &&
              !wantsActive());

        fresh();
        cardPresent = false;
        begin(false, hooks(), 0, T0);
        start(0, T0);
        wifi.add(40);
        check("NO_CARD precondition", state() == NO_CARD);
        stop(10);
        check("NO_CARD: idle, no report, no file, rows untouched",
              state() == IDLE && stopReports == 0 && files.empty() && !wantsActive() &&
              wifi.v.size() == 40);

        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        wifi.add(5000);
        failWrites = true;
        resetTables(UC::clear, 10, T0 + 1);                 // cannot drain: pending
        cardPresent = false;
        failWrites = false;
        tick(FLUSH_MS, T0 + 2);
        check("card out with a reset pending -> NO_CARD", state() == NO_CARD);
        stop(FLUSH_MS + 1);
        check("NO_CARD + pending reset: applied by STOP, no drain, no report",
              state() == IDLE && stopReports == 0 && wifi.v.empty() && files.size() <= 1);
    }

    printf("held rows (AP still in range) are released by STOP, rollover and RESET:\n");
    fresh();
    begin(false, hooks(), 0, T0);
    start(0, T0);
    const std::string h1 = fileName();
    wifi.add(1); wifi.heldRow = {true};
    tick(FLUSH_MS, T0);
    check("a routine flush keeps it held", occurrences(files[h1], "\nW") == 0);
    stop(FLUSH_MS + 1);
    check("STOP writes it", occurrences(files[h1], row("W", 0)) == 1);

    fresh();
    begin(false, hooks(), 0, T0);
    start(0, T0);
    const std::string h2 = fileName();
    wifi.add(1); wifi.heldRow = {true};
    resetTables(UC::clear, 100, T0 + 1);
    check("RESET writes it to the old file first", occurrences(files[h2], row("W", 0)) == 1);
    stop(200);

    fresh();
    begin(false, hooks(), 0, T0);
    start(0, T0);
    const std::string h3 = fileName();
    wifi.add((int)applog::ROLLOVER_APS - 1);
    uint32_t th = 0;
    while (occurrences(files[h3], "\nW") < (int)applog::ROLLOVER_APS - 1) { th += CATCHUP_MS; tick(th, T0); }
    wifi.add(1);
    wifi.heldRow.assign(applog::ROLLOVER_APS, false);
    wifi.heldRow[applog::ROLLOVER_APS - 1] = true;      // the last AP is still in range
    for (uint32_t k = 1; k < 300 && rolls == 0; k++) tick(th + k * CATCHUP_MS, T0);
    check("rollover writes it to the old file before the clear",
          rolls == 1 && occurrences(files[h3], row("W", applog::ROLLOVER_APS - 1)) == 1);
    stop(400 * CATCHUP_MS);

    printf("a file restart during the STOP drain keeps a dated name:\n");
    {
        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        wifi.add(2);
        tick(FLUSH_MS, T0 + 10);
        const std::string s1 = fileName();
        check("dated session file", s1.rfind("/umbravox/sessions/WD-2026", 0) == 0);
        files[s1].resize(5);                       // the card lost the tail
        wifi.add(3);                               // rows still owed at STOP
        stop(FLUSH_MS + 5000);
        bool dated = false, dateless = false;
        for (auto& kv : files) {
            if (kv.first == s1) continue;
            if (kv.first.rfind("/umbravox/sessions/WD-2026", 0) == 0) dated = true;
            if (kv.first.rfind("/umbravox/sessions/WD-0", 0) == 0) dateless = true;
        }
        check("the restart file is dated, from the session's clock", dated);
        check("no dateless WD-NNNN file was made", !dateless);
    }

    printf("a rollover while the card is out starts a fresh file:\n");
    {
        fresh();
        begin(false, hooks(), 0, T0);
        start(0, T0);
        wifi.add(2);
        tick(FLUSH_MS, T0 + 10);
        const std::string s1 = fileName();
        const std::string body = files[s1];
        cardPresent = false;
        wifi.add(1);
        tick(2 * FLUSH_MS, T0 + 20);
        check("card out -> NO_CARD", state() == NO_CARD);
        wifi.add((int)applog::ROLLOVER_APS);
        tick(2 * FLUSH_MS + 100, T0 + 21);
        check("the rollover cleared the table", wifi.v.empty() && clears == 1);
        wifi.add(2);
        cardPresent = true;
        tick(2 * FLUSH_MS + 200, T0 + 22);
        tick(3 * FLUSH_MS + 300, T0 + 32);
        check("the old session file is untouched", files[s1] == body);
        check("logging continues in a new file", state() == ACTIVE && fileName() != s1 &&
              files.count(fileName()) && occurrences(files[fileName()], "\nW") == 2);
    }

    printf("UI stop drains incrementally without blocking the request:\n");
    fresh(); begin(false, hooks(), 0, T0); start(0,T0);
    wifi.add(300);
    const std::string asyncFile=fileName(); const int beforeStop=opens;
    requestStop(100);
    check("request has no card I/O and disables auto-start", opens==beforeStop && saving() && !wantsActive() && transitioning());
    tick(349,T0);
    check("acknowledgement interval has no I/O", opens==beforeStop);
    tick(350,T0);
    check("one small batch per tick", opens==beforeStop+1 && lastRows()==STOP_BATCH_ROWS && saving());
    toggle(351,T0); requestStop(351);
    check("repeated stop does not restart or cancel", saving() && !wantsActive());
    for(uint32_t t=400;saving() && t<1000;t+=50) tick(t,T0);
    check("all rows saved once and then idle", !saving() && state()==IDLE && occurrences(files[asyncFile],"\nW")==300 && !transitioning());

    fresh(); begin(false,hooks(),0,T0); start(0,T0); wifi.add(300);
    requestStop(0xfffffff0u); tick(0x20u,T0);
    check("ack interval handles clock wrap", saving());
    tick(0xfffffff0u+STOP_DRAIN_MAX_MS,T0);
    check("deadline reports every unwritten row", !saving() && state()==IDLE && stopLost==300 && lastStopLoss()==300 && stopReports==1);

    fresh(); begin(false,hooks(),0,T0); start(0,T0); wifi.add(300);
    requestStop(10); failWrites=true; tick(260,T0);
    check("write failure ends saving and reports loss", !saving() && state()==IDLE && stopLost==300 && lastStopLoss()==300 && stopReports==1);

    fresh(); begin(false,hooks(),0,T0); start(0,T0); wifi.add(300);
    requestStop(10); cardPresent=false; tick(260,T0);
    check("card removal ends saving without auto resume", !saving() && state()==IDLE && !wantsActive() && stopLost==300);

    fresh(); begin(false,hooks(),0,T0); start(0,T0); wifi.add(300);
    requestStop(10); resetTables(clearTables,20,T0);
    check("reset waits for the saving session", !wifi.v.empty() && transitioning());
    for(uint32_t t=260;saving() && t<1000;t+=50) tick(t,T0);
    check("reset applies after drain", wifi.v.empty() && !saving() && !transitioning());

    fresh(); begin(false,hooks(),0,T0); start(0,T0); wifi.add(300);
    requestStop(10); stop(20);
    check("reboot can synchronously finish a pending stop", !saving() && state()==IDLE && lastRows()==300);

    fresh();begin(false,hooks(),0,T0);failMkdir=true;wifi.add(1);start(0,T0);
    check("directory failure refuses empty or old paths",files.empty()&&!fileName()[0]&&takeWriteError());
    failMkdir=false;tick(FLUSH_MS,T0);check("directory creation retries without losing rows",lastRows()==1&&strstr(fileName(),"/wifi.csv"));stop(FLUSH_MS+1);
    fresh();forcedMax=0;
    for(int i=1;i<=200;i++){char dir[64];snprintf(dir,sizeof dir,"/umbravox/sessions/WD-%04d",i);dirs.insert(dir);}
    begin(false,hooks(),0,0);wifi.add(1);start(0,0);
    check("exhausted collision budget never appends an existing session",files.empty()&&!fileName()[0]&&takeWriteError());stop(10);
    fresh();begin(false,hooks(),0,T0);start(0,T0);const std::string protectedName=fileName();wifi.add(300);requestStop(10);
    check("WiGLE path remains protected during stop drain",saving()&&protectedName==fileName());
    for(uint32_t t=260;saving()&&t<1000;t+=50)tick(t,T0);
    check("WiGLE releases path after drain",!saving()&&!fileName()[0]);

    printf("nofix lane: unplaced rows go to nofix.csv, placed rows to wifi.csv:\n");
    {
        fresh();
        begin(false, laneHooks(), 0, 0);        // no date this power-on yet
        start(0, 0);
        const std::string w = fileName(), n = nofixPath(w);
        check("bootId() is the hook's", bootId() == BOOT);
        addUnplaced(1000);                      // row 0: no position, no date
        addPlaced(1000, T0);                    // row 1: placed
        tick(FLUSH_MS, 0);
        tick(2 * FLUSH_MS, 0);                  // 19 s after last heard: still held
        check("held: no nofix.csv yet", files.count(n) == 0);
        tick(3 * FLUSH_MS, 0);                  // past HOLD_QUIET_MS
        check("the unplaced row is in nofix.csv, after its header",
              files.count(n) && files[n] == nofixHeader() + "N00000\n");
        check("the placed row is in wifi.csv only",
              occurrences(files[w], "W00001\n") == 1 && occurrences(files[n], "00001") == 0);
        check("the unplaced row never reaches wifi.csv", occurrences(files[w], "W00000") == 0);

        printf("located after nofix release stays out of wifi.csv:\n");
        lrows[0].located = true; lrows[0].epoch = T0;
        tick(4 * FLUSH_MS, 0);
        tick(5 * FLUSH_MS, 0);
        stop(5 * FLUSH_MS + 1);
        check("located after nofix release stays out of wifi.csv",
              occurrences(files[w], "W00000") == 0 && occurrences(files[n], "N00000") == 1);
    }

    printf("a session with only placed rows has no nofix.csv:\n");
    {
        fresh();
        begin(false, laneHooks(), 0, T0);
        start(0, T0);
        const std::string w = fileName();
        addPlaced(0, T0); addPlaced(0, T0);
        tick(3 * FLUSH_MS, T0);
        noteAnchor(5000, 1766000000u, nofixrow::RUNE);   // owed only to a started file
        stop(3 * FLUSH_MS + 1);
        check("both rows in wifi.csv", occurrences(files[w], "\nW") == 2);
        check("no nofix.csv on the card", files.count(nofixPath(w)) == 0);
    }

    printf("STOP (final) releases a held unplaced row into nofix.csv:\n");
    {
        fresh();
        begin(false, laneHooks(), 0, 0);
        start(0, 0);
        const std::string w = fileName(), n = nofixPath(w);
        addUnplaced(FLUSH_MS);                   // heard just now
        tick(FLUSH_MS, 0);
        check("held through the routine flush", files.count(n) == 0);
        stop(FLUSH_MS + 1);
        check("STOP wrote it to nofix.csv", files.count(n) && occurrences(files[n], "N00000\n") == 1);
        check("nothing lost", stopReports == 0);
    }

    printf("anchors: in the header when the file starts, appended once after:\n");
    {
        fresh();
        begin(false, laneHooks(), 0, 0);
        start(0, 0);
        const std::string w = fileName(), n = nofixPath(w);
        noteAnchor(5000, 1766000000u, nofixrow::RUNE);
        addUnplaced(0);
        tick(3 * FLUSH_MS, 0);
        const std::string rune1 = anchorLine(5000, 1766000000u, nofixrow::RUNE);
        check("the header carries #anchor,<boot>,5000,1766000000,rune",
              files[n] == nofixHeader() + rune1 + "N00000\n");
        check("the anchor line is exactly that", rune1 == "#anchor,45063,5000,1766000000,rune\n");
        noteAnchor(31000, 1766000026u, nofixrow::RUNE);
        const std::string rune2 = anchorLine(31000, 1766000026u, nofixrow::RUNE);
        check("not written before the next flush", occurrences(files[n], rune2) == 0);
        tick(4 * FLUSH_MS, 0);
        check("appended at the next flush", occurrences(files[n], rune2) == 1 &&
              files[n].size() >= rune2.size() &&
              files[n].compare(files[n].size() - rune2.size(), rune2.size(), rune2) == 0);
        tick(5 * FLUSH_MS, 0);
        stop(5 * FLUSH_MS + 1);
        check("once", occurrences(files[n], rune2) == 1 && occurrences(files[n], rune1) == 1);

        printf("an anchor noted in session 1 is in session 2's nofix header:\n");
        lrows.clear();
        start(6 * FLUSH_MS, 0);
        const std::string w2 = fileName(), n2 = nofixPath(w2);
        check("a new session folder", w2 != w);
        addUnplaced(6 * FLUSH_MS);
        tick(9 * FLUSH_MS, 0);
        check("session 2's header carries the latest rune anchor",
              files.count(n2) && files[n2] == nofixHeader() + rune2 + "N00000\n");
        stop(9 * FLUSH_MS + 1);
    }

    printf("the first real date through tick is a gnss anchor:\n");
    {
        fresh();
        begin(false, laneHooks(), 0, 0);
        start(0, 0);
        const std::string n = nofixPath(fileName());
        addUnplaced(0);
        tick(3 * FLUSH_MS, 0);
        check("nofix.csv started, no anchor yet", files[n] == nofixHeader() + "N00000\n");
        tick(4 * FLUSH_MS, T0);                  // the GNSS date arrives
        const std::string g = anchorLine(4 * FLUSH_MS, T0, nofixrow::GNSS);
        check("a gnss anchor line at (ms, utc) of the first date",
              occurrences(files[n], g) == 1 && g == "#anchor,45063,40000,1792972800,gnss\n");
        tick(5 * FLUSH_MS, T0 + 10);
        stop(5 * FLUSH_MS + 1);
        check("only the first date is an anchor", occurrences(files[n], "#anchor") == 1);

        printf("a nofix file started with a known date has a gnss header line:\n");
        lrows.clear();
        start(6 * FLUSH_MS, T0 + 20);
        const std::string n2 = nofixPath(fileName());
        addUnplaced(6 * FLUSH_MS);
        tick(9 * FLUSH_MS, T0 + 50);
        check("header + gnss anchor + the row",
              files.count(n2) && files[n2] == nofixHeader() +
              anchorLine(9 * FLUSH_MS, T0 + 50, nofixrow::GNSS) + "N00000\n");
        stop(9 * FLUSH_MS + 1);
    }

    printf("restart moves nofix to the new folder:\n");
    {
        fresh();
        begin(false, laneHooks(), 0, T0);
        start(0, T0);
        const std::string w = fileName(), n = nofixPath(w);
        addUnplaced(0); addPlaced(0, T0);
        tick(3 * FLUSH_MS, T0);
        check("first folder has both files", files.count(n) && occurrences(files[w], "W00001") == 1);
        files[w].resize(files[w].size() - 4);    // the card lost committed bytes
        addUnplaced(3 * FLUSH_MS);
        addPlaced(0, T0);                        // a Wi-Fi append finds the loss
        tick(4 * FLUSH_MS, T0);
        check("the restart is reported", takeFileRestart());
        const std::string w2 = fileName(), n2 = nofixPath(w2);
        check("a new folder", w2 != w && n2 != n);
        tick(5 * FLUSH_MS, T0);
        tick(6 * FLUSH_MS, T0);
        check("new nofix.csv starts with its header and has the unplaced rows",
              files.count(n2) && files[n2].rfind(nofixHeader(), 0) == 0 &&
              occurrences(files[n2], "N00000\n") == 1 && occurrences(files[n2], "N00002\n") == 1);
        check("old nofix.csv untouched by the new rows", occurrences(files[n], "N00002") == 0);
        stop(6 * FLUSH_MS + 1);
    }

    printf("lastStopLoss counts an unwritten nofix row:\n");
    {
        fresh();
        begin(false, laneHooks(), 0, T0);
        start(0, T0);
        addUnplaced(0);
        failWrites = true;                       // the drain is cut short
        stop(1);
        failWrites = false;
        check("the nofix row is counted lost", lastStopLoss() == 1 && stopReports == 1 && stopLost == 1);
    }

    printf("nofix rows do not move without the hook (old callers):\n");
    {
        fresh();
        logging::Hooks h = laneHooks(); h.nofix = nullptr;
        begin(false, h, 0, T0);
        start(0, T0);
        const std::string w = fileName();
        addUnplaced(0);
        tick(3 * FLUSH_MS, T0);
        check("no nofix.csv, nothing in wifi.csv", files.count(nofixPath(w)) == 0 &&
              occurrences(files[w], "W00000") == 0);
        stop(3 * FLUSH_MS + 1);
    }

    printf("a HIGH alert holds the timed save, not a stop:\n");
    {
        fresh(); begin(false, hooks(), 0, T0); start(0, T0);
        const std::string f = fileName(); const uint32_t due = FLUSH_MS;
        wifi.add(2); const std::string was = files[f];
        savehold::gate = {}; savehold::gate.update(due - 100, true, 0);
        tick(due, T0); check("due during the hold: it waits", files[f] == was);
        tick(due - 100 + savehold::HOLD_MS, T0); check("the hold over: the rows are written, none lost", files[f] == was + row("W", 0) + row("W", 1));
        wifi.add(1); savehold::gate = {}; savehold::gate.update(20000, true, 0);
        stop(20000); tick(20300, T0); check("a stop during a hold writes at once", occurrences(files[f], row("W", 2)) == 1);
        savehold::gate = {};
    }

    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
