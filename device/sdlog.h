// The SD card: mount, append to files, and diagnostics. Knows nothing of
// WiGLE. logging owns the session name and the bookkeeping.
#pragma once
#include <stdint.h>
class Print;

namespace sdlog {

bool begin();     // mount on the shared SPI bus; false and stays false if none
bool present();   // a card is mounted

// The WiGLE session file is APPENDED to, one batch per flush (logging.cpp /
// applog.h own the bookkeeping): openAppend, writeAppend..., closeAppend. One
// append is open at a time. closeAppend flushes (fsync) and returns false if
// any write since openAppend failed or came up short. The whole-file rewrite
// (writeAtomic) is gone: its cost grew with the file and froze the UI.
// `name` must be an absolute path (a leading '/'), as SD.open requires.
bool exists(const char* name);
bool openAppend(const char* name, uint32_t& size);   // created if missing
bool writeAppend(const char* data, uint32_t len);
bool closeAppend();
// Cut `name` back to `len` bytes: removes the residue of a failed append.
bool truncateTo(const char* name, uint32_t len);

// Bring-up diagnostics (serial console). list() prints each root file as
// "<size>  <name>"; dump() streams one file's bytes to `out` and returns
// false if the card is absent or the file does not exist.
void list(Print& out);
// SDLS <dir>: the same listing for one directory ('/' first), "/" = root.
void list(Print& out, const char* dir);
bool dump(Print& out, const char* name);

// Highest N among entries named "<prefix>NNNN<suffix>", or 0 if none.
// A directory in prefix selects that parent; the walk is bounded.
// `logging` uses it to advance the dateless session counter past files
// already on the card, so a reboot before a GPS fix can't overwrite one.
uint32_t maxIndex(const char* prefix, const char* suffix);

// Case-insensitive on the prefix and the suffix. Does `name` (a bare or '/'-led basename) look like "<prefix>NNNN<suffix>"?
// Sets `v` to N. Pure, so the host test runs the very matcher the card scan uses.
inline char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
inline bool matchIndex(const char* name, const char* prefix, const char* suffix, uint32_t& v) {
    if (name[0] == '/') name++;
    if (prefix[0] == '/') prefix++;
    // ASCII case-insensitive, like FAT: files from older firmware end ".CSV".
    for (; *prefix; prefix++, name++) if (lower(*prefix) != lower(*name)) return false;
    uint32_t n = 0; bool any = false;
    while (*name >= '0' && *name <= '9') { n = n * 10 + (uint32_t)(*name - '0'); name++; any = true; }
    for (; *suffix; suffix++, name++) if (lower(*suffix) != lower(*name)) return false;
    if (!any || *name) return false;
    v = n;
    return true;
}

// Append-mode helpers for the diagnostic log (elog). These grow a file in
// place; the caller (elog) owns rotation so it never fills the
// card. All are best-effort and no-ops when no card is mounted.
uint32_t sizeOf(const char* name);                                  // bytes, or 0
bool     append(const char* name, const uint8_t* data, uint32_t len);
bool     rotate(const char* name, const char* to);                  // to <- name

// Read-side helpers for theme packs. Both take absolute paths ('/' first),
// allocate nothing, and are no-ops (false / 0) with no card.
//
// listDir() calls cb once per entry of the directory `path` with its bare
// name and whether it is a directory; false if `path` is missing or is not a
// directory. It visits at most LIST_MAX entries, so a directory with
// thousands of entries cannot stall boot.
// readFile() reads at most `cap` bytes of a regular file into buf and returns
// how many it read: 0 on any failure (absent, a directory, unreadable), never
// more than cap. A short count is the caller's to treat as an error.
constexpr uint32_t LIST_MAX = 256;
bool     listDir(const char* path, void (*cb)(const char* name, bool isDir, void* ctx), void* ctx);
uint32_t readFile(const char* path, uint8_t* buf, uint32_t cap);
// readAt() is readFile for a slice: up to `len` bytes starting at byte `off`, into buf. Returns how many it read (0 on any
// failure). Opens and closes the file each call, so nothing stays open between slices of a long load.
uint32_t readAt(const char* path, uint32_t off, uint8_t* buf, uint32_t len);

// The FILES screen's walk (device/filescan.h): like listDir, but cb also gets
// the size from the entry already open (no second open per file, which on
// FAT re-searches the directory) and returns false to stop; at most
// `maxEntries`. Recorded as a stall. false with no card or no `path`.
bool listDirSized(const char* path, bool (*cb)(const char* name, bool isDir, uint32_t size, void* ctx),
                  void* ctx, uint32_t maxEntries);
// Rune's file listing (rune_source.cpp): names and types straight from readdir, with no open per entry
// (listDir/listDirSized open each one: ~13 ms per entry, a 69-folder walk held the loop for 1 s). At most
// maxEntries; false if `path` is missing. statFile: one stat; true only for a regular file, with its size.
bool listNames(const char* path, bool (*cb)(const char* name, bool isDir, void* ctx), void* ctx, uint32_t maxEntries);
bool statFile(const char* path, uint32_t& size);
// The card's capacity in MB, from its CSD register as read at mount (no FAT
// scan); 0 with no card. There is deliberately no free-space query: FatFs's
// free count can scan the whole FAT (8.4 s on a 28.9 GB card).
uint32_t cardMB();

// The longest a write held up the loop (ms) since this was last called, across
// the session appends (openAppend..closeAppend) and append. Reading it clears it; perflog logs it so the cost of
// the SD card itself is visible next to the frame times it competes with.
uint32_t takeMaxStallMs();

// --- the serial install commands (device/sdcmd.h's Io) -----------------------
// Plain file operations on absolute paths; all false with no card. They are
// reached only from the wired console, and only for paths sdcmd's policy has
// already allowed. Each records its stall like the appends do.
bool isDir(const char* path);
bool makeDir(const char* path);                     // false if it exists
bool removeFile(const char* path);
bool removeDir(const char* path);                   // FAT refuses a non-empty one
bool renameFile(const char* from, const char* to);  // FAT refuses an existing `to`
// The one upload temp file, held open between console lines ("w+": read back
// to check a repeated chunk). Separate from the session append; elog's
// open/append/close is unaffected. upWrite is false on a short write.
bool upOpen(const char* path);
bool upWrite(const uint8_t* data, uint32_t len);
long upRead(uint32_t off, uint8_t* buf, uint32_t len);   // bytes, -1 on error
bool upClose();                                          // flush + close; false on error
// Stream a closed file through cb in 256-byte reads; false if absent/unreadable.
bool readEach(const char* path, void (*cb)(const uint8_t* d, uint32_t n, void* ctx), void* ctx,
              uint32_t& size);

} // namespace sdlog
