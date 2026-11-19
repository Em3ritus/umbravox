// picker.h -- choosing a format-2 theme on the device (MENU > THEMES; plan decisions 6-8). Pure: no I/O.
//
// The device fills it when a screen that reads a themes.* source is entered: reset() with the choice configured at
// boot (/themes/v2.txt as read then; "" = the built-in theme) and whether a card is in, then add() each folder under
// /themes whose theme.json is format 2, then sort(). Entry 0 is BUILT-IN; folders follow, sorted by the bytes of their
// upper-cased names and shown upper-cased. The cursor starts on the configured choice. use() says what USE should do;
// the device writes /themes/v2.txt (or deletes it for BUILT-IN) and restarts, or sets ST_WRITE_FAILED.
#pragma once
#include <stdint.h>
#include <string.h>

namespace v2pick {

constexpr int MAX = 16;                       // BUILT-IN and up to 15 folders
constexpr int NAME = 32;                      // a folder name and its NUL (v1 folder rule: ^[A-Za-z0-9_-]{1,31}$)
enum Status : uint8_t { ST_NONE, ST_NO_CARD, ST_IN_USE, ST_WRITE_FAILED, ST_RESTARTING };
struct Use { bool builtin; char folder[NAME]; };

inline bool folderOk(const char* s) {
    if (!s) return false;
    const size_t n = strnlen(s, NAME);
    if (n < 1 || n >= (size_t)NAME) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = s[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    }
    return true;
}

class Picker {
public:
    void reset(const char* configured, bool card) {
        n_ = 0; cur_ = 0; status_ = ST_NONE; card_ = card;
        conf_[0] = 0;
        if (configured && folderOk(configured)) strcpy(conf_, configured);
    }
    // false: a bad name, or the list is full.
    bool add(const char* folder) {
        if (!folderOk(folder) || n_ >= MAX - 1) return false;
        strcpy(f_[n_], folder);
        upper(f_[n_], up_[n_]);
        if (conf_[0] && !strcmp(folder, conf_)) cur_ = n_ + 1;
        ++n_;
        return true;
    }
    void sort() {
        for (int i = 1; i < n_; ++i)                  // insertion sort: at most 15 names
            for (int j = i; j > 0 && strcmp(up_[j - 1], up_[j]) > 0; --j) { swap(f_[j - 1], f_[j]); swap(up_[j - 1], up_[j]); }
        cur_ = 0;
        for (int i = 0; i < n_; ++i) if (conf_[0] && !strcmp(f_[i], conf_)) cur_ = i + 1;
    }
    int count() const { return n_; }                  // folders listed (BUILT-IN not counted)
    void step(int d) {                                // wraps; clears the status
        const int m = n_ + 1;
        cur_ = ((cur_ + d) % m + m) % m;
        status_ = ST_NONE;
    }
    const char* shown() const { return cur_ ? up_[cur_ - 1] : "BUILT-IN"; }
    const char* configured() const { return conf_; }  // "" = the built-in theme
    bool shownIsConfigured() const { return cur_ ? !strcmp(f_[cur_ - 1], conf_) : !conf_[0]; }
    // What USE does: false (and the status set) when there is nothing to do.
    bool use(Use& out) {
        if (shownIsConfigured()) { status_ = ST_IN_USE; return false; }
        if (!card_) { status_ = ST_NO_CARD; return false; }
        out.builtin = cur_ == 0;
        out.folder[0] = 0;
        if (cur_) strcpy(out.folder, f_[cur_ - 1]);
        return true;
    }
    void setStatus(Status s) { status_ = s; }
    Status status() const { return status_; }

private:
    static void upper(const char* s, char* o) { for (; *s; ++s) *o++ = (*s >= 'a' && *s <= 'z') ? (char)(*s - 32) : *s; *o = 0; }
    static void swap(char* a, char* b) { char t[NAME]; memcpy(t, a, NAME); memcpy(a, b, NAME); memcpy(b, t, NAME); }
    char f_[MAX - 1][NAME] = {}, up_[MAX - 1][NAME] = {}, conf_[NAME] = {};
    int n_ = 0, cur_ = 0;
    bool card_ = false;
    Status status_ = ST_NONE;
};

constexpr const char* V2TXT = "/themes/v2.txt";
constexpr const char* V2TMP = "/themes/v2.tmp";

// What USE writes, through the card io (present(), size(path) -> bytes or 0, write(path, data, n) -> bool,
// remove(path) -> bool, rename(from, to) -> bool; FAT's rename refuses an existing target). /themes/v2.txt changes only
// once the whole new name is on the card (written to v2.tmp and checked first). Returns ST_RESTARTING when the device
// should restart, else the status to show (NO CARD, WRITE FAILED); nothing is restarted then.
template <class Io> Status apply(const Use& u, Io& io) {
    if (!io.present()) return ST_NO_CARD;
    if (u.builtin) return !io.size(V2TXT) || io.remove(V2TXT) ? ST_RESTARTING : ST_WRITE_FAILED;
    const uint32_t n = (uint32_t)strnlen(u.folder, NAME);
    if (io.size(V2TMP)) io.remove(V2TMP);
    if (!io.write(V2TMP, u.folder, n) || io.size(V2TMP) != n) { io.remove(V2TMP); return ST_WRITE_FAILED; }
    if (io.size(V2TXT) && !io.remove(V2TXT)) { io.remove(V2TMP); return ST_WRITE_FAILED; }
    return io.rename(V2TMP, V2TXT) ? ST_RESTARTING : ST_WRITE_FAILED;
}

}  // namespace v2pick
