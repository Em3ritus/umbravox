#include "sdlog.h"
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#if !defined(UMBRAVOX_CORE)
#include "board.h"
#endif
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include "applog.h"
#include "elog.h"
#include <errno.h>
#include <string.h>
#include <esp_heap_caps.h>

namespace sdlog {
namespace {
// The element count of an ARRAY; does not compile on a pointer (see
// themepack::capOf), so no buffer capacity here can become sizeof(char*).
template <class T, size_t N>
constexpr size_t capOf(const T (&)[N]) { return N; }
bool mounted = false;
uint32_t cardMb = 0;                           // CSD capacity, read once at mount
uint32_t stallMax = 0;                         // longest write since takeMaxStallMs()
inline void noteStall(uint32_t t0) {
    const uint32_t d = millis() - t0;
    if (d > stallMax) stallMax = d;
}

// SD chip-select, from board.h: CS 10 on the NM-CYD-C5 (its LCD is 23, touch
// 1), CS 9 on the Waveshare C5 3.5 (LCD 8). On both, SCK/MOSI/MISO (6/7/2)
// are the display's bus, and the card joins it.
#if defined(UMBRAVOX_CORE)
constexpr int SD_CS = -1;   // the screenless core has no card: begin() is never called, present() stays false
#else
constexpr int SD_CS = board::PIN_SD_CS;
#endif
}

bool begin() {
    // setup() has already brought up the shared SPI bus (SCK 6 / MISO 2 /
    // MOSI 7) on the global SPI instance, and the panel shares it under the
    // HAL lock. SD joins the same bus on its own CS; SD.begin reuses the
    // already-begun SPI and drives CS itself, holding it high between
    // transactions.
    mounted = (SD_CS >= 0) && SD.begin(SD_CS, SPI);
    if (mounted) {
        cardMb = (uint32_t)(SD.cardSize() >> 20);
        Serial.printf("sdlog: card mounted on CS %d, %lu MB\n", SD_CS, (unsigned long)cardMb);
    } else {
        Serial.printf("sdlog: no card / mount failed on CS %d\n", SD_CS);
    }
    return mounted;
}

bool present() { return mounted; }

// --- the session file: one append open at a time ---------------------------
namespace {
File     appF;
bool     appOk = false;
uint32_t appT0 = 0, appBytes = 0, appSize0 = 0;
char     appName[64] = "";
}

bool exists(const char* name) {
    return mounted && name && name[0] && SD.exists(name);
}

bool openAppend(const char* name, uint32_t& size) {
    if (!mounted || !name || !name[0]) return false;
    if (appF) appF.close();                 // never two at once
    appT0 = millis();
    appF = SD.open(name, FILE_APPEND);      // created if missing
    if (!appF) { noteStall(appT0); return false; }
    size = (uint32_t)appF.size();           // its length before this append
    appSize0 = size;
    snprintf(appName, sizeof appName, "%s", name);
    appOk = true;
    appBytes = 0;
    return true;
}

bool writeAppend(const char* data, uint32_t len) {
    if (!appF || !data) return false;
    const size_t w = appF.write((const uint8_t*)data, len);
    if (w != len) appOk = false;
    appBytes += (uint32_t)w;
    return w == len;
}

bool closeAppend() {
    if (!appF) return false;
    // flush() is fflush + fsync: the directory entry's size is committed here,
    // so a power cut before it leaves the file at its previous (whole-line)
    // length under FatFs semantics. But Arduino's VFSFileImpl::flush ignores
    // both results and getWriteError() stays 0, and the last buffered bytes
    // (up to the 4 KB stdio buffer) are only written by that flush -- so a
    // full card would look like success. Check the size on the card instead.
    appF.flush();
    appF.close();
    const uint32_t after = sizeOf(appName);
    const bool ok = applog::closeVerified(appOk, appSize0, appBytes, after);
    const uint32_t ms = millis() - appT0;
    noteStall(appT0);
    // Acceptance item #7: the per-save stall, now proportional to the batch.
    Serial.printf("sdlog: append %lu bytes in %lu ms%s\n", (unsigned long)appBytes,
                  (unsigned long)ms, ok ? "" : " -- FAILED");
    return ok;
}

bool truncateTo(const char* name, uint32_t len) {
    if (!mounted || !name || !name[0]) return false;
    // Arduino's File has no truncate; the VFS path does (FatFs f_truncate).
    char path[72];
    if (snprintf(path, sizeof path, "%s%s", SD.mountpoint(), name) >= (int)sizeof path)
        return false;
    const uint32_t t0 = millis();
    const bool ok = ::truncate(path, (off_t)len) == 0;
    noteStall(t0);
    return ok;
}

void list(Print& out) { list(out, "/"); }

void list(Print& out, const char* dir) {
    if (!mounted) { out.println("sdlog: no card"); return; }
    if (!dir || dir[0] != '/') { out.println("sdlog: path must start with /"); return; }
    File root = SD.open(dir);
    if (!root || !root.isDirectory()) {
        if (root) root.close();
        out.printf("sdlog: cannot open %s\n", dir);
        return;
    }
    for (File f = root.openNextFile(); f; f = root.openNextFile()) {
        if (f.isDirectory()) out.printf("     <dir>  %s/\n", f.name());
        else out.printf("%10lu  %s\n", (unsigned long)f.size(), f.name());   // 10 wide: any 32-bit size keeps a leading space
        f.close();
    }
    root.close();
}

bool dump(Print& out, const char* name) {
    if (!mounted || !name || !name[0]) return false;
    File f = SD.open(name, FILE_READ);
    if (!f) return false;
    uint8_t buf[256];
    while (f.available()) {
        const int k = f.read(buf, capOf(buf));
        if (k <= 0) break;
        out.write(buf, (size_t)k);
    }
    f.close();
    return true;
}

uint32_t maxIndex(const char* prefix, const char* suffix) {
    if (!mounted || !prefix || !suffix) return 0;
    // f.name() is the bare basename; matchIndex drops a leading '/' on either side.
    char dir[64]="/";const char* base=strrchr(prefix,'/');
    if(base && base!=prefix){const size_t n=base-prefix;if(n>=sizeof dir)return 0;memcpy(dir,prefix,n);dir[n]=0;}
    base=base?base+1:prefix;
    File root = SD.open(dir);
    if (!root) return 0;
    uint32_t hi = 0,visited=0;const uint32_t started=millis();
    for (File f = root.openNextFile(); f && visited<512 && millis()-started<1000; f = root.openNextFile(),++visited) {
        uint32_t v;
        // Case-insensitive (matchIndex): earlier firmware wrote ".CSV".
        if (matchIndex(f.name(), base, suffix, v) && v > hi) hi = v;
        f.close();
    }
    root.close();
    return hi;
}

bool listDir(const char* path, void (*cb)(const char* name, bool isDir, void* ctx), void* ctx) {
    if (!mounted || !path || path[0] != '/' || !cb) return false;
    File dir = SD.open(path, FILE_READ);
    if (!dir) return false;
    if (!dir.isDirectory()) { dir.close(); return false; }
    for (uint32_t seen = 0; seen < LIST_MAX; seen++) {
        File f = dir.openNextFile();
        if (!f) break;
        // name() is the bare basename on this core; strip any path anyway.
        const char* nm = f.name();
        if (!nm) nm = "";
        for (const char* p = nm; *p; p++) if (*p == '/') nm = p + 1;
        cb(nm, f.isDirectory(), ctx);
        f.close();
    }
    dir.close();
    return true;
}

bool listDirSized(const char* path, bool (*cb)(const char* name, bool isDir, uint32_t size, void* ctx),
                  void* ctx, uint32_t maxEntries) {
    if (!mounted || !path || path[0] != '/' || !cb) return false;
    const uint32_t t0 = millis();
    File dir = SD.open(path, FILE_READ);
    if (!dir) { noteStall(t0); return false; }
    if (!dir.isDirectory()) { dir.close(); noteStall(t0); return false; }
    for (uint32_t seen = 0; seen < maxEntries; seen++) {
        File f = dir.openNextFile();
        if (!f) break;
        const char* nm = f.name();
        if (!nm) nm = "";
        for (const char* p = nm; *p; p++) if (*p == '/') nm = p + 1;
        const bool d = f.isDirectory();
        const uint32_t sz = d ? 0 : (uint32_t)f.size();
        const bool more = cb(nm, d, sz, ctx);
        f.close();
        if (!more) break;
    }
    dir.close();
    noteStall(t0);
    return true;
}

// SD.begin's default VFS mount point: the POSIX path of a card path is "/sd" + path.
static bool vfsPath(char* out, size_t cap, const char* path) {
    const int n = snprintf(out, cap, "/sd%s", path);
    return n > 0 && size_t(n) < cap;
}

bool listNames(const char* path, bool (*cb)(const char* name, bool isDir, void* ctx), void* ctx, uint32_t maxEntries) {
    if (!mounted || !path || path[0] != '/' || !cb) return false;
    char full[96];
    if (!vfsPath(full, sizeof full, path)) return false;
    const uint32_t t0 = millis();
    DIR* d = opendir(full);
    if (!d) { noteStall(t0); return false; }
    for (uint32_t seen = 0; seen < maxEntries; seen++) {
        struct dirent* e = readdir(d);
        if (!e) break;
        if (!cb(e->d_name, e->d_type == DT_DIR, ctx)) break;
    }
    closedir(d);
    noteStall(t0);
    return true;
}

bool statFile(const char* path, uint32_t& size) {
    if (!mounted || !path || path[0] != '/') return false;
    char full[96];
    if (!vfsPath(full, sizeof full, path)) return false;
    struct stat st;
    if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) return false;
    size = uint32_t(st.st_size);
    return true;
}

uint32_t cardMB() { return cardMb; }

uint32_t readFile(const char* path, uint8_t* buf, uint32_t cap) {
    if (!mounted || !path || path[0] != '/' || !buf || cap == 0) return 0;
    File f = SD.open(path, FILE_READ);
    if (!f) return 0;
    if (f.isDirectory()) { f.close(); return 0; }
    uint32_t got = 0;
    while (got < cap) {                 // each pass makes progress or stops
        const size_t k = f.read(buf + got, cap - got);
        if (k == 0 || k > cap - got) break;
        got += (uint32_t)k;
    }
    f.close();
    return got;
}

uint32_t readAt(const char* path, uint32_t off, uint8_t* buf, uint32_t len) {
    if (!mounted || !path || path[0] != '/' || !buf || len == 0) return 0;
    File f = SD.open(path, FILE_READ);
    if (!f) return 0;
    if (f.isDirectory() || !f.seek(off)) { f.close(); return 0; }
    uint32_t got = 0;
    while (got < len) {
        const size_t k = f.read(buf + got, len - got);
        if (k == 0 || k > len - got) break;
        got += (uint32_t)k;
    }
    f.close();
    return got;
}

uint32_t sizeOf(const char* name) {
    if (!mounted || !name || !name[0]) return 0;
    File f = SD.open(name, FILE_READ);
    if (!f) return 0;
    const uint32_t n = (uint32_t)f.size();
    f.close();
    return n;
}

bool append(const char* name, const uint8_t* data, uint32_t len) {
    if (!mounted || !name || !name[0] || !data) return false;
    const uint32_t t0 = millis();
    File f = SD.open(name, FILE_APPEND);
    if (!f) { noteStall(t0); return false; }
    const size_t w = f.write(data, len);
    f.close();
    noteStall(t0);
    return w == len;
}

uint32_t takeMaxStallMs() {
    const uint32_t v = stallMax;
    stallMax = 0;
    return v;
}

// --- the serial install commands ---------------------------------------------
bool isDir(const char* path) {
    if (!mounted || !path || path[0] != '/') return false;
    File f = SD.open(path, FILE_READ);
    if (!f) return false;
    const bool d = f.isDirectory();
    f.close();
    return d;
}

bool makeDir(const char* path) {
    if (!mounted || !path || path[0] != '/' || SD.exists(path)) return false;
    const uint32_t t0 = millis();
    const bool ok = SD.mkdir(path);
    noteStall(t0);
    return ok;
}

bool removeFile(const char* path) {
    if (!mounted || !path || path[0] != '/') return false;
    const uint32_t t0 = millis();
    const bool ok = SD.remove(path);
    noteStall(t0);
    return ok;
}

bool removeDir(const char* path) {
    if (!mounted || !path || path[0] != '/') return false;
    const uint32_t t0 = millis();
    const bool ok = SD.rmdir(path);
    noteStall(t0);
    return ok;
}

bool renameFile(const char* from, const char* to) {
    if (!mounted || !from || !to || from[0] != '/' || to[0] != '/' || SD.exists(to)) return false;
    const uint32_t t0 = millis();
    const bool ok = SD.rename(from, to);
    noteStall(t0);
    return ok;
}

namespace {
File upF;
bool upReadSince = false;     // a read moved the position: seek to the end before writing
bool upOk = false;
}

bool upOpen(const char* path) {
    if (!mounted || !path || path[0] != '/') return false;
    if (upF) upF.close();
    const uint32_t t0 = millis();
    upF = SD.open(path, "w+");            // created / truncated, readable
    noteStall(t0);
    upReadSince = false;
    upOk = (bool)upF;
    return upOk;
}

bool upWrite(const uint8_t* data, uint32_t len) {
    if (!mounted || !upF || !data) return false;
    const uint32_t t0 = millis();
    if (upReadSince) { upF.seek(0, SeekEnd); upReadSince = false; }
    // Into the 4 KB stdio buffer: a card write only when it fills (about
    // every 43 chunks of 96 bytes), so most chunks cost a memcpy.
    const size_t w = upF.write(data, len);
    noteStall(t0);
    if (w != len) {
        upOk = false;
        // The console only says "write failed"; record why, so a one-off card error can be told from memory pressure
        // (this file shares the display's SPI bus, and a 4 KB stdio flush is when it fails).
        const int e = errno;
        elog::event(elog::WARN, "sd", "upload write short: %u of %u, errno %d (%s), internal free %u largest %u min %u, took %u ms",
                    (unsigned)w, (unsigned)len, e, strerror(e),
                    (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                    (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                    (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                    (unsigned)(millis() - t0));
    }
    return w == len;
}

long upRead(uint32_t off, uint8_t* buf, uint32_t len) {
    if (!mounted || !upF || !buf) return -1;
    const uint32_t t0 = millis();
    upReadSince = true;
    if (!upF.seek(off, SeekSet)) { noteStall(t0); return -1; }
    uint32_t got = 0;
    while (got < len) {
        const size_t k = upF.read(buf + got, len - got);
        if (k == 0 || k > len - got) break;
        got += (uint32_t)k;
    }
    noteStall(t0);
    return (long)got;
}

bool upClose() {
    if (!upF) return false;
    const uint32_t t0 = millis();
    upF.flush();                          // fflush + fsync; results unreported (see closeAppend)
    upF.close();
    noteStall(t0);
    const bool ok = upOk && mounted;
    upOk = false;
    return ok;                            // sdcmd re-reads the file to verify it anyway
}

bool readEach(const char* path, void (*cb)(const uint8_t* d, uint32_t n, void* ctx), void* ctx,
              uint32_t& size) {
    if (!mounted || !path || path[0] != '/' || !cb) return false;
    const uint32_t t0 = millis();
    File f = SD.open(path, FILE_READ);
    if (!f || f.isDirectory()) { if (f) f.close(); noteStall(t0); return false; }
    uint8_t buf[256];
    size = 0;
    for (;;) {
        const int k = f.read(buf, capOf(buf));
        if (k <= 0) break;
        cb(buf, (uint32_t)k, ctx);
        size += (uint32_t)k;
    }
    f.close();
    noteStall(t0);
    return true;
}

bool rotate(const char* name, const char* to) {
    if (!mounted || !name || !to) return false;
    if (!SD.exists(name)) return false;     // nothing to move yet
    SD.remove(to);                          // clear a stale previous generation
    return SD.rename(name, to);
}

} // namespace sdlog
