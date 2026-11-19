// loader.cpp -- format-2 theme loader. See theme.h and docs/v2/format.md.
//
// Order: the manifest is read and fully validated before any screen file is
// read; screen files are read in manifest order into the one scratch buffer;
// the whole-set rule (every classic screen wrapped) is checked last.
#include "theme.h"
#include "json.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace v2theme {

namespace {

static_assert(v2lim::MAX_ID == 15 && v2lim::MAX_NAME == 20 && v2lim::MAX_AUTHOR == 24, "the %.Ns precisions below");

const char* const kClassic[C_N] = {"scan", "domain", "codex", "menu", "mesh", "omens",
                                   "echoes", "attune", "aspect", "detail", "files"};

bool say(char* why, size_t cap, const char* fmt, ...) {
    if (why && cap) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(why, cap, fmt, ap);
        va_end(ap);
    }
    return false;
}

bool jsonFail(char* why, size_t cap, const char* file, const v2json::Reader& r) {
    return say(why, cap, "%s: %s at byte %u", file, r.error(), (unsigned)r.offset());
}

bool idOk(const char* s) {
    const size_t n = strlen(s);
    if (n < 1 || n > (size_t)v2lim::MAX_ID) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}

bool nameOk(const char* s) {                     // v1 rule: A-Z 0-9 space - .
    const size_t n = strlen(s);
    if (n < 1 || n > (size_t)v2lim::MAX_NAME) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = s[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '.')) return false;
    }
    return true;
}

bool authorOk(const char* s) {                   // printable ASCII
    const size_t n = strlen(s);
    if (n < 1 || n > (size_t)v2lim::MAX_AUTHOR) return false;
    for (size_t i = 0; i < n; ++i) if (s[i] < 0x20 || s[i] > 0x7e) return false;
    return true;
}

// Reads one file into scratch. On false, why is set.
bool readFile(const Source& src, const char* path, char* buf, size_t cap, long& n, char* why, size_t whyCap) {
    n = src.read(src.ctx, path, buf, cap);
    if (n == -1) return say(why, whyCap, "%s missing", path);
    if (n == -2) return say(why, whyCap, "%s over %u bytes", path, (unsigned)cap);
    if (n < 0 || (size_t)n > cap) return say(why, whyCap, "%s could not be read", path);
    return true;
}

// rect: exactly four integers, inside the panel, at least 1x1.
bool rect(v2json::Reader& r, Rect16& out) {
    if (!r.arrayBegin()) return false;
    long v[4];
    int k = 0;
    while (r.nextItem()) {
        if (k == 4 || !r.integer(v[k])) return false;
        ++k;
    }
    if (!r.ok() || k != 4) return false;
    const long x = v[0], y = v[1], w = v[2], h = v[3];
    if (x < 0 || x >= v2lim::PANEL_W || y < 0 || y >= v2lim::PANEL_H) return false;
    if (w < 1 || w > v2lim::PANEL_W - x || h < 1 || h > v2lim::PANEL_H - y) return false;
    out = Rect16{(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h};
    return true;
}

// One screen file into out.blocks[out.nBlocks ...]; sets sc.first/n.
bool screenFile(const char* text, size_t n, const char* path, Screen& sc, Theme& out, bool (&used)[C_N],
                char* why, size_t whyCap) {
    v2json::Reader r(text, n);
    char key[32];
    bool sawBlocks = false;
    sc.first = out.nBlocks;
    sc.n = 0;
    if (!r.objectBegin()) return jsonFail(why, whyCap, path, r);
    while (r.nextKey(key, sizeof key)) {
        if (strcmp(key, "blocks")) return say(why, whyCap, "%s: unknown key \"%s\"", path, key);
        if (sawBlocks) return say(why, whyCap, "%s: key \"%s\" twice", path, key);
        sawBlocks = true;
        if (!r.arrayBegin()) return jsonFail(why, whyCap, path, r);
        while (r.nextItem()) {
            if (sc.n >= v2lim::MAX_BLOCKS_PER_SCREEN) return say(why, whyCap, "screen \"%s\": too many blocks", sc.id);
            if (out.nBlocks >= v2lim::MAX_BLOCKS) return say(why, whyCap, "too many blocks");
            const int bi = sc.n;
            char type[32] = "", cls[32] = "";
            bool sawType = false, sawRect = false, sawScreen = false;
            Rect16 rc{0, 0, 0, 0};
            if (!r.objectBegin()) return jsonFail(why, whyCap, path, r);
            while (r.nextKey(key, sizeof key)) {
                if (!strcmp(key, "type")) {
                    if (sawType) return say(why, whyCap, "%s: key \"%s\" twice", path, key);
                    sawType = true;
                    if (!r.str(type, sizeof type)) return jsonFail(why, whyCap, path, r);
                } else if (!strcmp(key, "rect")) {
                    if (sawRect) return say(why, whyCap, "%s: key \"%s\" twice", path, key);
                    sawRect = true;
                    if (!rect(r, rc)) return say(why, whyCap, "screen \"%s\": block %d: bad rect", sc.id, bi);
                } else if (!strcmp(key, "screen")) {
                    if (sawScreen) return say(why, whyCap, "%s: key \"%s\" twice", path, key);
                    sawScreen = true;
                    if (!r.str(cls, sizeof cls)) return jsonFail(why, whyCap, path, r);
                } else {
                    return say(why, whyCap, "%s: unknown key \"%s\"", path, key);
                }
            }
            if (!r.ok()) return jsonFail(why, whyCap, path, r);
            if (!sawType) return say(why, whyCap, "screen \"%s\": missing \"type\"", sc.id);
            if (strcmp(type, "classic")) return say(why, whyCap, "screen \"%s\": unknown block type \"%s\"", sc.id, type);
            if (!sawRect) return say(why, whyCap, "screen \"%s\": block %d: bad rect", sc.id, bi);
            if (!sawScreen) return say(why, whyCap, "screen \"%s\": missing \"screen\"", sc.id);
            Classic c;
            if (!classicFrom(cls, c)) return say(why, whyCap, "screen \"%s\": unknown classic screen \"%s\"", sc.id, cls);
            if (rc.x != 0 || rc.y != 0 || rc.w != v2lim::PANEL_W || rc.h != v2lim::PANEL_H)
                return say(why, whyCap, "screen \"%s\": a classic block must fill the screen", sc.id);
            out.blocks[out.nBlocks++] = Block{B_CLASSIC, c, rc};
            ++sc.n;
        }
        if (!r.ok()) return jsonFail(why, whyCap, path, r);
    }
    if (!r.ok() || !r.end()) return jsonFail(why, whyCap, path, r);
    if (!sawBlocks || sc.n == 0) return say(why, whyCap, "screen \"%s\": no blocks", sc.id);
    // Stage 1: today's screens draw at one fixed size, so a classic block owns its screen.
    for (int i = 0; i < sc.n; ++i) {
        const Block& b = out.blocks[sc.first + i];
        if (b.type != B_CLASSIC) continue;
        if (sc.n > 1) return say(why, whyCap, "screen \"%s\": a classic block must be the only block", sc.id);
        if (used[b.classic]) return say(why, whyCap, "classic screen \"%s\" used twice", kClassic[b.classic]);
        used[b.classic] = true;
    }
    return true;
}

}  // namespace

const char* classicName(Classic c) { return c < C_N ? kClassic[c] : ""; }

bool classicFrom(const char* name, Classic& out) {
    for (int i = 0; i < C_N; ++i) if (!strcmp(name, kClassic[i])) { out = (Classic)i; return true; }
    return false;
}

int Theme::screenFor(Classic c) const {
    for (int i = 0; i < nScreens; ++i) {
        const Screen& s = screens[i];
        for (int k = 0; k < s.n; ++k) {
            const Block& b = blocks[s.first + k];
            if (b.type == B_CLASSIC && b.classic == c) return i;
        }
    }
    return -1;
}

bool load(const Source& src, Theme& out, char* scratch, size_t scratchCap, char* why, size_t whyCap) {
    memset(&out, 0, sizeof out);
    if (why && whyCap) why[0] = 0;
    if (!scratch || scratchCap < v2lim::MAX_SCREEN_FILE) return say(why, whyCap, "loader scratch too small");

    // --- manifest ---
    long n = 0;
    if (!readFile(src, "theme.json", scratch, v2lim::MAX_MANIFEST, n, why, whyCap)) return false;
    v2json::Reader r(scratch, (size_t)n);
    char key[32], start[32] = "", board[32] = "", name[32] = "", author[32] = "";
    long format = 0;
    bool sawFormat = false, sawBoard = false, sawName = false, sawAuthor = false, sawStart = false, sawScreens = false;
    if (!r.objectBegin()) return jsonFail(why, whyCap, "theme.json", r);
    while (r.nextKey(key, sizeof key)) {
        bool* seen = !strcmp(key, "format") ? &sawFormat : !strcmp(key, "board") ? &sawBoard
                   : !strcmp(key, "name") ? &sawName : !strcmp(key, "author") ? &sawAuthor
                   : !strcmp(key, "start") ? &sawStart : !strcmp(key, "screens") ? &sawScreens : nullptr;
        if (!seen) return say(why, whyCap, "unknown key \"%s\"", key);
        if (*seen) return say(why, whyCap, "key \"%s\" twice", key);
        *seen = true;
        bool ok = true;
        if (seen == &sawFormat) {
            ok = r.integer(format);
        } else if (seen == &sawBoard) {
            ok = r.str(board, sizeof board);
        } else if (seen == &sawName) {
            ok = r.str(name, sizeof name);
        } else if (seen == &sawAuthor) {
            ok = r.str(author, sizeof author);
        } else if (seen == &sawStart) {
            ok = r.str(start, sizeof start);
        } else {
            if (!r.arrayBegin()) return jsonFail(why, whyCap, "theme.json", r);
            while (r.nextItem()) {
                char id[32];
                if (!r.str(id, sizeof id)) return jsonFail(why, whyCap, "theme.json", r);
                if (!idOk(id)) return say(why, whyCap, "bad screen id \"%s\"", id);
                for (int i = 0; i < out.nScreens; ++i)
                    if (!strcmp(out.screens[i].id, id)) return say(why, whyCap, "screen \"%s\" listed twice", id);
                if (out.nScreens >= v2lim::MAX_SCREENS) return say(why, whyCap, "too many screens");
                snprintf(out.screens[out.nScreens++].id, sizeof out.screens[0].id, "%.15s", id);   // idOk: <= MAX_ID
            }
            ok = r.ok();
        }
        if (!ok) return jsonFail(why, whyCap, "theme.json", r);
    }
    if (!r.ok() || !r.end()) return jsonFail(why, whyCap, "theme.json", r);
    if (!sawFormat || format != 2) return say(why, whyCap, "format must be 2");
    if (!sawBoard || strcmp(board, "waveshare35")) return say(why, whyCap, "board must be waveshare35");
    if (!sawName) return say(why, whyCap, "missing \"name\"");
    if (!sawStart) return say(why, whyCap, "missing \"start\"");
    if (!sawScreens) return say(why, whyCap, "missing \"screens\"");
    if (!nameOk(name)) return say(why, whyCap, "bad name");
    if (sawAuthor && !authorOk(author)) return say(why, whyCap, "bad author");
    int st = -1;
    for (int i = 0; i < out.nScreens; ++i) if (!strcmp(out.screens[i].id, start)) st = i;
    if (st < 0) return say(why, whyCap, "start screen \"%s\" not listed", start);
    snprintf(out.name, sizeof out.name, "%.20s", name);          // nameOk: <= MAX_NAME
    snprintf(out.author, sizeof out.author, "%.24s", author);    // authorOk: <= MAX_AUTHOR
    out.start = (uint8_t)st;

    // --- screen files ---
    bool used[C_N] = {};
    for (int i = 0; i < out.nScreens; ++i) {
        Screen& sc = out.screens[i];
        char path[48];
        snprintf(path, sizeof path, "screens/%s.json", sc.id);
        if (!readFile(src, path, scratch, v2lim::MAX_SCREEN_FILE, n, why, whyCap)) return false;
        if (!screenFile(scratch, (size_t)n, path, sc, out, used, why, whyCap)) return false;
    }
    for (int c = 0; c < C_N; ++c)
        if (!used[c]) return say(why, whyCap, "classic screen \"%s\" missing", kClassic[c]);
    return true;
}

int formatOf(const char* json, size_t n) {
    v2json::Reader r(json, n);
    char key[32];
    if (!r.objectBegin()) return 0;
    while (r.nextKey(key, sizeof key)) {
        if (!strcmp(key, "format")) {
            long v = 0;
            return r.integer(v) ? (int)v : 0;
        }
        if (!r.skip()) return 0;
    }
    return 0;
}

}  // namespace v2theme
