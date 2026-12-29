// assets.cpp -- see assets.h.
#include "assets.h"
#include "seance.h"
#include "../themepack.h"   // themepack::parseVideo (2.0 alerts, layer 2)
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace v2assets {
namespace {

static_assert(ANIM_AREA_MAX == 25600 && artpack::MAX_ART_TOTAL == 393216, "the numbers in the reasons below");
static_assert(v2lim::MAX_VIDEO_TOTAL == 393216, "the number in the tests' reasons");

bool say(char* why, size_t cap, const char* fmt, ...) {
    if (why && cap) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(why, cap, fmt, ap);
        va_end(ap);
    }
    return false;
}

// Measure, allocate exactly, read: one file's bytes into *slot. n = its size.
bool readOne(const v2theme::Source& src, const char* path, size_t max, AllocFn alloc, void*& slot, long& n, char* why, size_t cap) {
    n = src.size ? src.size(src.ctx, path) : -1;
    if (n < 0) return say(why, cap, "%s missing", path);
    if ((size_t)n > max) return say(why, cap, "%s over %u bytes", path, (unsigned)max);
    slot = alloc(n ? (size_t)n : 1);
    if (!slot) return say(why, cap, "no memory for %s", path);
    const long got = src.read(src.ctx, path, static_cast<char*>(slot), (size_t)n);
    if (got != n) return say(why, cap, "%s could not be read", path);
    return true;
}

bool loadAll(const v2theme::Source& src, const v2theme::Theme& t, Loaded& out, AllocFn alloc, char* why, size_t cap) {
    size_t total = 0;
    for (int i = 0; i < t.nArt; ++i) {
        char path[40];
        snprintf(path, sizeof path, "art/%.23s", t.art[i]);
        const long n = src.size ? src.size(src.ctx, path) : -1;
        if (n >= 0 && (size_t)n <= artpack::MAX_ART && total + (size_t)n > artpack::MAX_ART_TOTAL)
            return say(why, cap, "art over %u bytes", (unsigned)artpack::MAX_ART_TOTAL);
        long got = 0;
        if (!readOne(src, path, artpack::MAX_ART, alloc, out.bytes[i], got, why, cap)) return false;
        total += (size_t)got;
        const char* r = nullptr;
        if (!artpack::parse(static_cast<const uint8_t*>(out.bytes[i]), (size_t)got, out.art[i], &r)) return say(why, cap, "%s: %s", path, r ? r : "bad art");
        out.view.art[i] = &out.art[i];
    }
    for (int i = 0; i < t.nFonts; ++i) {
        char path[40];
        snprintf(path, sizeof path, "fonts/%.23s", t.fonts[i]);
        long got = 0;
        void*& slot = out.bytes[v2lim::MAX_ART_FILES + i];
        if (!readOne(src, path, fontpack::MAX_FONT, alloc, slot, got, why, cap)) return false;
        const char* r = nullptr;
        if (!fontpack::parse(static_cast<const uint8_t*>(slot), (size_t)got, out.font[i], &r)) return say(why, cap, "%s: %s", path, r ? r : "bad font");
        out.view.font[i] = &out.font[i];
    }
    // Videos (2.0 alerts, layer 2; plan decisions 1, 2): every listed video is measured before anything is read, a missing one
    // refused, and all of them together (named or not: what the theme ships) at most MAX_VIDEO_TOTAL bytes. Only one an alert
    // block names is read and parsed: at the size of the first such block (its rect halved), every other block naming it the
    // same. Not held to the animated budget below (the meter charges them).
    size_t vtotal = 0;
    for (int i = 0; i < t.nVideos; ++i) {
        const v2theme::Block* first = nullptr;
        for (int k = 0; k < t.nBlocks && !first; ++k) {
            const v2theme::Block& b = t.blocks[k];
            if (b.type == v2theme::B_ALERT && b.alertX < t.nAlertX && t.alertX[b.alertX].video == i) first = &b;
        }
        char path[40];
        snprintf(path, sizeof path, "video/%.23s", t.videos[i]);
        const long n = src.size ? src.size(src.ctx, path) : -1;
        if (n >= 0 && (size_t)n > v2lim::MAX_VIDEO_TOTAL - vtotal) return say(why, cap, "video: over %u bytes in all", (unsigned)v2lim::MAX_VIDEO_TOTAL);
        if (!first) {   // listed, named by no block: charged, never read
            if (n < 0) return say(why, cap, "%s missing", path);   // readOne's
            vtotal += (size_t)n;
            continue;
        }
        long got = 0;
        void*& slot = out.bytes[v2lim::MAX_ART_FILES + v2lim::MAX_FONT_FILES + i];
        if (!readOne(src, path, v2lim::MAX_VIDEO_TOTAL - vtotal, alloc, slot, got, why, cap)) return false;
        vtotal += (size_t)got;
        themepack::Clip c{};
        char r[64];
        if (!themepack::parseVideo(static_cast<const uint8_t*>(slot), (size_t)got, c, first->r.w / 2, first->r.h / 2, r, sizeof r))
            return say(why, cap, "%s: %s", path, r);
        for (int k = 0; k < t.nBlocks; ++k) {
            const v2theme::Block& b = t.blocks[k];
            if (b.type != v2theme::B_ALERT || b.alertX >= t.nAlertX || t.alertX[b.alertX].video != i) continue;
            if (b.r.w / 2 != c.w || b.r.h / 2 != c.h) return say(why, cap, "%s: video is %dx%d, the block needs %dx%d", path, c.w, c.h, b.r.w / 2, b.r.h / 2);
        }
        out.video[i] = scanr::RadarVideo{c.w, c.h, c.frames, c.fps, c.px, c.pal};
        out.view.video[i] = &out.video[i];
    }
    // Pictures: exactly their art's size; an alert block's clip (2.0 alerts) inside its rect, never scaled; a screen's
    // animated ones within the v1 budget. An alert block's placed words in a theme font (layer 2) big enough for it.
    for (int s = 0; s < t.nScreens; ++s) {
        const v2theme::Screen& sc = t.screens[s];
        long anim = 0;
        for (int k = 0; k < sc.n; ++k) {
            const v2theme::Block& b = t.blocks[sc.first + k];
            if (b.type == v2theme::B_ALERT && b.font < t.nFonts && out.font[b.font].h > v2seance::MAX_FONT_H)   // GRIMOIRE: its words must fit the ring
                return say(why, cap, "screen \"%s\": block %d: alert: %s is too tall for the seance (max %d)", sc.id, k, t.fonts[b.font], v2seance::MAX_FONT_H);
            // 2.0 alerts, layer 2: a placed line in a theme font is measured with it (the loader measured the 5x7 ones).
            if (b.type == v2theme::B_ALERT && b.alertX < t.nAlertX && t.alertX[b.alertX].words)
                for (int i = 0; i < v2theme::AW_N; ++i) {
                    const v2theme::AlertLine& l = t.alertX[b.alertX].line[i];
                    if (i == v2theme::AW_EYE || l.font >= t.nFonts) continue;
                    int w = 0, h = 0;
                    scanr::alertLineMin(i, &out.font[l.font], w, h);
                    if (l.r.w < w || l.r.h < h)
                        return say(why, cap, "screen \"%s\": block %d: alert: words %s too small for %s (min %dx%d)", sc.id, k, v2theme::kAlertLineName[i], t.fonts[l.font], w, h);
                }
            const bool clip = b.type == v2theme::B_ALERT;
            if ((b.type != v2theme::B_PICTURE && !clip) || b.art >= t.nArt) continue;
            const artpack::Art& a = out.art[b.art];
            if (clip && (a.w > b.r.w || a.h > b.r.h)) return say(why, cap, "screen \"%s\": block %d: alert: clip does not fit the rect", sc.id, k);
            if (!clip && (b.r.w != a.w || b.r.h != a.h)) return say(why, cap, "screen \"%s\": block %d: picture must be %dx%d", sc.id, k, (int)a.w, (int)a.h);
            if (artpack::animated(a)) anim += (long)a.w * a.h;
        }
        if (anim > ANIM_AREA_MAX) return say(why, cap, "screen \"%s\": animated pictures over %d px", sc.id, ANIM_AREA_MAX);
    }
    return true;
}

}  // namespace

bool load(const v2theme::Source& src, const v2theme::Theme& t, Loaded& out, AllocFn alloc, FreeFn free, char* why, size_t cap) {
    out = Loaded{};
    if (why && cap) why[0] = 0;
    if (loadAll(src, t, out, alloc, why, cap)) return true;
    release(out, free);
    return false;
}

void release(Loaded& l, FreeFn free) {
    for (void*& p : l.bytes) { if (p) free(p); p = nullptr; }
    l = Loaded{};
}

}  // namespace v2assets
