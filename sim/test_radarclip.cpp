// Host test: radar.vid, the optional third file of a theme pack (a looping clip for the wide radar).
//   format:  'U','V','R','V', version 1, w 102, h 102, fps 1..30, frames (u16 LE) 1..150, 0, 0, then frames x 5202 bytes of
//            4-bit grey (two pixels per byte, high nibble first).
// A pack is untrusted data, so this is built under the address and UB sanitizers and ends with a mutation fuzz whose
// assertion is an invariant, not mere survival.
// Build: make -C sim test_radarclip
#include "../ui/themepack.h"
#include "../ui/palette.h"
#include "../ui/radar_clip.h"
#include "packload.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>
using namespace themepack;

static int fails = 0;
static void check(const char* what, bool ok) { printf(ok ? "  ok   %s\n" : "  FAIL %s\n", what); if (!ok) fails++; }

static std::vector<uint8_t> makeClip(int frames, int fps = 12, int w = 102, int h = 102) {
    std::vector<uint8_t> v(CLIP_HDR + (size_t)frames * clipFrameBytes(w), 0);
    v[0] = 'U'; v[1] = 'V'; v[2] = 'R'; v[3] = 'V'; v[4] = 1; v[5] = (uint8_t)w; v[6] = (uint8_t)h; v[7] = (uint8_t)fps;
    v[8] = (uint8_t)(frames & 255); v[9] = (uint8_t)(frames >> 8);
    for (size_t i = CLIP_HDR; i < v.size(); i++) v[i] = (uint8_t)(i * 7);
    return v;
}
static bool parse_(const std::vector<uint8_t>& v, Clip& c, char* why = nullptr, size_t cap = 0) { return parseClip(v.data(), v.size(), c, why, cap); }

int main() {
    puts("== constants");
    check("a frame is 5202 bytes", CLIP_FRAME_BYTES == 5202);
    check("the biggest file is 12 + 150 frames", MAX_CLIP == 12 + 150 * 5202u);
    check("two clips fit the PSRAM budget with room to spare", MAX_CLIPS == 2 && MAX_CLIPS * MAX_CLIP < 1700000);

    puts("== parseClip: a good clip");
    {
        auto v = makeClip(3, 12); Clip c; char why[48] = "x";
        check("accepted", parse_(v, c, why, sizeof why) && !why[0]);
        check("shape", c.w == 102 && c.h == 102 && c.fps == 12 && c.frames == 3);
        check("pixels point just past the header", c.px == v.data() + CLIP_HDR);
        auto one = makeClip(1, 1); auto big = makeClip(MAX_CLIP_FRAMES, 30);
        check("one frame at 1 fps and the maximum at 30 fps are fine", parse_(one, c) && parse_(big, c) && c.frames == 150 && big.size() == MAX_CLIP);
    }

    puts("== parseClip: refusals, each with a reason");
    {
        Clip c; char why[48];
        auto bad = [&](const char* label, std::vector<uint8_t> v, const char* word) {
            c.px = (const uint8_t*)1; why[0] = 0;
            const bool ok = parse_(v, c, why, sizeof why);
            char m[96]; snprintf(m, sizeof m, "%s -> refused, px cleared, reason mentions \"%s\" (%s)", label, word, why);
            check(m, !ok && c.px == nullptr && strstr(why, word));
        };
        auto v = makeClip(2);
        { auto x = v; x[0] = 'X'; bad("wrong magic", x, "UVRV"); }
        { auto x = v; x[4] = 3; bad("a newer version", x, "version"); }
        { auto x = v; x[4] = 0; bad("version 0", x, "version"); }
        { auto x = v; x[5] = 64; bad("width 64 with height 102 (not square)", x, "square"); }
        { auto x = v; x[6] = 101; bad("height 101 (not square)", x, "square"); }
        { auto x = makeClip(2, 12, 64, 64); Clip c; char w2[64];
          check("64x64 clip accepted (any square 24..102)", parseClip(x.data(), x.size(), c, w2, sizeof w2) && c.w == 64 && c.h == 64 && c.frames == 2); }
        { auto x = makeClip(1, 12, 24, 24); Clip c; check("24x24 accepted", parseClip(x.data(), x.size(), c, nullptr, 0)); }
        { auto x = makeClip(1, 12, 23, 23); bad("23x23", x, "24"); }
        { auto x = makeClip(1, 12, 103, 103); bad("103x103", x, "102"); }
        { auto x = makeClip(2, 12, 64, 64); x.pop_back(); bad("64x64 with a short frame", x, "length"); }
        { auto x = v; x[7] = 0; bad("fps 0", x, "fps"); }
        { auto x = v; x[7] = 31; bad("fps 31", x, "fps"); }
        { auto x = v; x[8] = 0; x[9] = 0; bad("zero frames", x, "frames"); }
        { auto x = makeClip(1); x[8] = 151 & 255; x[9] = 0; x.resize(CLIP_HDR + 151 * CLIP_FRAME_BYTES); bad("151 frames", x, "frames"); }
        { auto x = v; x[10] = 1; bad("reserved byte set", x, "reserved"); }
        { auto x = v; x.pop_back(); bad("one byte short", x, "length"); }
        { auto x = v; x.push_back(0); bad("one byte long", x, "length"); }
        { std::vector<uint8_t> x(5, 0); bad("shorter than the header", x, "short"); }
        { std::vector<uint8_t> x; c.px = (const uint8_t*)1; check("empty input, null data", !parseClip(nullptr, 0, c, why, sizeof why) && c.px == nullptr); }
        check("a null why buffer is fine", !parseClip(v.data(), 3, c, nullptr, 0));
    }

    puts("== parseClip: version 2, a clip with its own 16-colour palette");
    {
        auto c2 = [](int frames) { auto v = makeClip(frames); v[4] = 2; v.insert(v.begin() + CLIP_HDR, CLIP_PAL_BYTES, 0); for (int i = 0; i < 16; i++) { v[CLIP_HDR + 2 * i] = (uint8_t)(i * 16 + 1); v[CLIP_HDR + 2 * i + 1] = (uint8_t)(0xF0 - i); } return v; };
        check("the palette is 32 bytes", CLIP_PAL_BYTES == 32);
        Clip c; char why[56] = "x";
        auto v = c2(3);
        check("a colour clip is accepted", parse_(v, c, why, sizeof why) && !why[0]);
        check("shape and frames are as in version 1", c.w == 102 && c.h == 102 && c.fps == 12 && c.frames == 3);
        check("pal points at the 32 palette bytes, px just past them", c.pal == v.data() + CLIP_HDR && c.px == v.data() + CLIP_HDR + CLIP_PAL_BYTES);
        auto g = makeClip(3); Clip cg; parse_(g, cg);
        check("a version 1 clip has no palette", cg.pal == nullptr && cg.px == g.data() + CLIP_HDR);
        auto top = c2(MAX_CLIP_FRAMES - 1);
        check("149 frames (the most that fits the size limit) is fine", parse_(top, c) && c.frames == 149 && top.size() <= MAX_CLIP);
        auto bad2 = [&](const char* label, std::vector<uint8_t> x, const char* word) {
            c.px = (const uint8_t*)1; c.pal = (const uint8_t*)1; why[0] = 0;
            const bool ok = parse_(x, c, why, sizeof why);
            char m[120]; snprintf(m, sizeof m, "%s -> refused, pointers cleared, reason mentions \"%s\" (%s)", label, word, why);
            check(m, !ok && c.px == nullptr && c.pal == nullptr && strstr(why, word));
        };
        { auto x = c2(MAX_CLIP_FRAMES); bad2("150 colour frames do not fit the size limit", x, "149"); }
        { auto x = c2(2); x.pop_back(); bad2("one byte short", x, "length"); }
        { auto x = c2(2); x.push_back(0); bad2("one byte long", x, "length"); }
        { auto x = c2(2); x.resize(CLIP_HDR + 10); bad2("cut inside the palette", x, "short"); }
        { auto x = c2(2); x[10] = 1; bad2("reserved byte set", x, "reserved"); }
        { auto x = c2(2); x[8] = 0; x[9] = 0; bad2("zero frames", x, "frames"); }
    }

    puts("== palette: a pack\'s clip is kept by pointer, cleared with the pack");
    {
        pal::clearPacks();
        auto v = makeClip(2); Clip c; parse_(v, c);
        Pack p{}; strcpy(p.name, "CLIP TEST"); strcpy(p.header, "CLIP TEST"); p.centre = CENTRE_RADAR; p.sweeps = 1; p.sweep = 0; p.artOpacity = 100; p.artScale = 82;
        for (int i = 0; i < N_COLORS; i++) p.color[i] = (uint16_t)(0x1111 * (i % 13) + 0x0842);
        const int id = pal::addPack(p, nullptr, &c);
        check("registered", id >= pal::TH_COUNT);
        check("pal::clip returns it", pal::clip((uint8_t)id) == &c);
        check("built-ins have none", pal::clip(pal::TH_UMBRAVOX) == nullptr && pal::clip(pal::TH_BAPH0MAU5) == nullptr);
        check("an unknown id has none", pal::clip(250) == nullptr);
        const radarclip::Video* rv = radarclip::videoFor((uint8_t)id);
        check("videoFor mirrors it for the renderer", rv && rv->w == 102 && rv->h == 102 && rv->frames == 2 && rv->fps == 12 && rv->px == c.px);
        check("videoFor is null for a theme without a clip", radarclip::videoFor(pal::TH_UMBRAVOX) == nullptr);
        check("the table is small (internal RAM is scarce): one entry per possible theme, not per byte value",
              radarclip::kSlots == pal::TH_COUNT + themepack::MAX_PACKS && sizeof(radarclip::Video) * radarclip::kSlots < 900);   // 32 bytes each (it carries the palette pointer): 864 in all with 12 pack slots
        check("an id past the table has no clip, and does not read outside it", radarclip::videoFor((uint8_t)radarclip::kSlots) == nullptr && radarclip::videoFor(255) == nullptr);
        pal::addPack(p, nullptr);                                         // the same name again, no clip: it replaces the slot
        check("re-adding the pack without a clip drops it", pal::clip((uint8_t)id) == nullptr && radarclip::videoFor((uint8_t)id) == nullptr);
        pal::addPack(p, nullptr, &c);
        pal::clearPacks();
        check("clearPacks forgets the clip", pal::clip((uint8_t)id) == nullptr);
    }

    puts("== host loader: radar.vid in a pack folder");
    {
        char dir[] = "/tmp/uvx-clip-XXXXXX"; if (!mkdtemp(dir)) return 2;
        auto w = [&](const char* sub, const char* file, const void* d, size_t n) {
            std::string pth = std::string(dir) + "/" + sub; mkdir(pth.c_str(), 0755);
            FILE* f = fopen((pth + "/" + file).c_str(), "wb"); fwrite(d, 1, n, f); fclose(f);
        };
        const std::string json = "{\"format\":1,\"name\":\"CLIP PACK\",\"header\":\"CLIP PACK\",\"dial\":\"large\",\"centrepiece\":\"radar\","
            "\"sweeps\":[\"radar\"],\"sweep\":\"radar\",\"alert\":\"ward\",\"colors\":{"
            "\"void\":\"#09071C\",\"panel\":\"#16103A\",\"grid\":\"#1E1646\",\"edge\":\"#3A2A6E\",\"edgeLit\":\"#A84DFF\",\"dim\":\"#8A7BD0\","
            "\"text\":\"#E8DEFF\",\"bright\":\"#FFFFFF\",\"witch\":\"#A84DFF\",\"witchHi\":\"#FF1FCC\",\"bone\":\"#FFD04A\",\"sweep\":\"#1EF5EE\","
            "\"sweepHi\":\"#FF1FCC\",\"live\":\"#FF58B0\",\"liveHi\":\"#FFF0D0\",\"magenta\":\"#FF1FCC\",\"ice\":\"#1EF5EE\",\"green\":\"#3BFF9E\","
            "\"amber\":\"#FFC24A\",\"red\":\"#FF4D6A\"}}";
        char why[96];
        auto good = makeClip(4);
        w("clippack", "theme.json", json.data(), json.size()); w("clippack", "radar.vid", good.data(), good.size());
        pal::clearPacks();
        const int id = packload::load((std::string(dir) + "/clippack").c_str(), why, sizeof why);
        char m[160]; snprintf(m, sizeof m, "a pack with radar.vid loads (%s)", why); check(m, id >= pal::TH_COUNT);
        const Clip* c = id >= 0 ? pal::clip((uint8_t)id) : nullptr;
        check("its clip is registered, 4 frames, bytes intact", c && c->frames == 4 && c->px && !memcmp(c->px, good.data() + CLIP_HDR, 4 * CLIP_FRAME_BYTES));

        pal::clearPacks();
        w("nopack", "theme.json", json.data(), json.size());
        const int id2 = packload::load((std::string(dir) + "/nopack").c_str(), why, sizeof why);
        check("a pack without a clip loads and has none", id2 >= pal::TH_COUNT && pal::clip((uint8_t)id2) == nullptr);

        pal::clearPacks();
        auto broken = good; broken[5] = 50;
        w("badpack", "theme.json", json.data(), json.size()); w("badpack", "radar.vid", broken.data(), broken.size());
        const int id3 = packload::load((std::string(dir) + "/badpack").c_str(), why, sizeof why);
        snprintf(m, sizeof m, "a broken radar.vid skips the whole pack, with the file named (%s)", why);
        check(m, id3 < 0 && strstr(why, "radar.vid") && pal::themeCount() == pal::TH_COUNT);

        pal::clearPacks();
        auto huge = std::vector<uint8_t>(MAX_CLIP + 1, 0);
        w("hugepack", "theme.json", json.data(), json.size()); w("hugepack", "radar.vid", huge.data(), huge.size());
        const int id4 = packload::load((std::string(dir) + "/hugepack").c_str(), why, sizeof why);
        snprintf(m, sizeof m, "an over-size radar.vid is refused before it is read (%s)", why);
        check(m, id4 < 0 && strstr(why, "radar.vid") && strstr(why, "780312"));

        pal::clearPacks();
        packload::detail::clipsUsed() = 0;                              // clearPacks forgot the earlier packs; so does their budget
        int loaded = 0;
        for (int k = 0; k < 3; k++) {
            char nm[16]; snprintf(nm, sizeof nm, "p%d", k); const std::string title = std::string("CLIP ") + char('A' + k);
            std::string js = json; js.replace(js.find("CLIP PACK"), 9, title); js.replace(js.find("CLIP PACK"), 9, title);
            w(nm, "theme.json", js.data(), js.size()); w(nm, "radar.vid", good.data(), good.size());
            const int idk = packload::load((std::string(dir) + "/" + nm).c_str(), why, sizeof why);
            if (idk >= 0) loaded++;
            if (k == 2) { snprintf(m, sizeof m, "the third clip is refused: only %d fit (%s)", MAX_CLIPS, why); check(m, idk < 0 && strstr(why, "clip")); }
        }
        check("two clips loaded before that", loaded == MAX_CLIPS);
        pal::clearPacks();
    }

    puts("== parseVideo: an alert video (alerts layer 2), any aspect, exactly the size the block asks");
    {
        // UVRV, version, w, h, fps, frames (u16 LE), 0, 0, [32-byte palette when version 2], frames x ceil(w*h/2) bytes.
        auto vid = [](int w, int h, int frames, int version = 2, int fps = 12) {
            const size_t fb = ((size_t)w * h + 1) / 2, pal = version == 2 ? CLIP_PAL_BYTES : 0;
            std::vector<uint8_t> v(CLIP_HDR + pal + (size_t)frames * fb, 0);
            v[0] = 'U'; v[1] = 'V'; v[2] = 'R'; v[3] = 'V'; v[4] = (uint8_t)version; v[5] = (uint8_t)w; v[6] = (uint8_t)h; v[7] = (uint8_t)fps;
            v[8] = (uint8_t)(frames & 255); v[9] = (uint8_t)(frames >> 8);
            for (size_t i = CLIP_HDR; i < v.size(); i++) v[i] = (uint8_t)(i * 13);
            return v;
        };
        Clip c; char why[64] = "x";
        auto v = vid(144, 114, 3);
        check("video_parse_sizes: a v2 144x114 file parses at 144x114",
              parseVideo(v.data(), v.size(), c, 144, 114, why, sizeof why) && !why[0] && c.w == 144 && c.h == 114 && c.frames == 3 && c.fps == 12 &&
              c.pal == v.data() + CLIP_HDR && c.px == v.data() + CLIP_HDR + CLIP_PAL_BYTES);
        auto v1 = vid(144, 114, 2, 1);
        check("video_parse_sizes: version 1 (grey) parses, no palette", parseVideo(v1.data(), v1.size(), c, 144, 114, why, sizeof why) && c.pal == nullptr && c.px == v1.data() + CLIP_HDR);
        auto odd = vid(25, 13, 2);   // an odd pixel count: frames are ceil(w*h/2) bytes
        check("video_parse_sizes: 25x13 (odd pixel count) parses", parseVideo(odd.data(), odd.size(), c, 25, 13, why, sizeof why) && c.w == 25 && c.h == 13);
        auto bad = [&](const char* label, const std::vector<uint8_t>& x, int w, int h, const char* want) {
            c.px = (const uint8_t*)1; c.pal = (const uint8_t*)1; why[0] = 0;
            const bool ok = parseVideo(x.data(), x.size(), c, w, h, why, sizeof why);
            char m[200]; snprintf(m, sizeof m, "video_parse_sizes: %s -> \"%s\" (got \"%s\")", label, want, why);
            check(m, !ok && c.px == nullptr && c.pal == nullptr && !strcmp(why, want));
        };
        bad("144x114 asked as 102x102", v, 102, 102, "video is 144x114, the block needs 102x102");
        bad("144x114 asked as 144x116", v, 144, 116, "video is 144x114, the block needs 144x116");
        { auto x = vid(241, 10, 1); bad("241 wide", x, 241, 10, "video must be at most 240x160"); }
        { auto x = vid(240, 161, 1); bad("161 tall", x, 240, 161, "video must be at most 240x160"); }
        { auto x = vid(240, 160, 1); check("video_parse_sizes: 240x160 (a 480x320 block) parses", parseVideo(x.data(), x.size(), c, 240, 160, why, sizeof why)); }
        { auto x = vid(0, 0, 1); bad("0x0 asked as 0x0", x, 0, 0, "video size must be at least 1x1"); }
        bad("empty", std::vector<uint8_t>(), 144, 114, "video is too short");
        { auto x = v; x[0] = 'X'; bad("magic", x, 144, 114, "video is not a UVRV file"); }
        { auto x = v; x[4] = 3; bad("version 3", x, 144, 114, "video version is not 1 or 2"); }
        { auto x = vid(144, 114, 3, 2, 0); bad("fps 0", x, 144, 114, "video fps must be 1 to 30"); }
        { auto x = vid(144, 114, 3, 2, 31); bad("fps 31", x, 144, 114, "video fps must be 1 to 30"); }
        { auto x = vid(144, 114, 0); bad("no frames", x, 144, 114, "video frames must be 1 to 150"); }
        { auto x = vid(20, 20, 151); bad("151 frames", x, 20, 20, "video frames must be 1 to 150"); }
        { auto x = vid(20, 20, 150); check("video_parse_sizes: 150 frames parses (no radar.vid size cap)", parseVideo(x.data(), x.size(), c, 20, 20, why, sizeof why) && c.frames == 150); }
        { auto x = vid(240, 160, 150); check("video_parse_sizes: 150 frames of 240x160 parse (the theme's total is v2assets')", parseVideo(x.data(), x.size(), c, 240, 160, why, sizeof why)); }
        { auto x = v; x[11] = 1; bad("reserved", x, 144, 114, "video reserved bytes are not zero"); }
        { auto x = v; x.pop_back(); bad("one byte short", x, 144, 114, "video length does not match its frames"); }
        { auto x = v; x.push_back(0); bad("one byte long", x, 144, 114, "video length does not match its frames"); }
        { auto x = v; x.resize(CLIP_HDR + 10); bad("cut in the palette", x, 144, 114, "video is too short"); }
        check("video_parse_sizes: a null why buffer is fine", !parseVideo(v.data(), v.size(), c, 102, 102, nullptr, 0));
        check("video_parse_sizes: null data", !parseVideo(nullptr, 0, c, 144, 114, why, sizeof why) && c.px == nullptr);
        // parseClip is unchanged: still square 24..102 and its own messages.
        Clip r; char rw[64];
        check("video_parse_sizes: parseClip still refuses a non-square file", !parseClip(v.data(), v.size(), r, rw, sizeof rw) && !strcmp(rw, "radar.vid must be square"));
        // Every prefix of a good file is refused, and every one-byte mutation never yields a clip reading past the buffer.
        bool prefixes = true, mut = true;
        for (size_t n = 0; n < v.size(); n += (n < 64 ? 1 : 97)) if (parseVideo(v.data(), n, c, 144, 114, nullptr, 0)) prefixes = false;
        check("video_parse_sizes: every prefix refused", prefixes);
        srand(7);
        for (int i = 0; i < 4000; ++i) {
            auto x = vid(20, 20, 3);
            x[(size_t)rand() % 16] = (uint8_t)rand();
            if (parseVideo(x.data(), x.size(), c, 20, 20, nullptr, 0)) {
                const size_t fb = ((size_t)c.w * c.h + 1) / 2;
                if (c.px < x.data() || c.px + (size_t)c.frames * fb > x.data() + x.size() || c.w != 20 || c.h != 20) mut = false;
            }
        }
        check("video_parse_sizes: header mutations never yield frames outside the buffer", mut);
    }

    puts("== fuzz: mutations never yield a clip that reads outside its buffer");
    {
        srand(12345);
        auto base = makeClip(5);
        int accepted = 0, refused = 0; bool inv = true;
        for (int it = 0; it < 4000 && inv; it++) {
            auto v = base;
            const int flips = 1 + rand() % 4;
            for (int k = 0; k < flips; k++) v[rand() % CLIP_HDR] ^= (uint8_t)(1 << (rand() % 8));
            if (rand() % 5 == 0) v.resize(rand() % (v.size() + 8));
            Clip c; c.px = (const uint8_t*)1;
            if (parseClip(v.data(), v.size(), c, nullptr, 0)) {
                accepted++;
                inv = c.px == v.data() + CLIP_HDR && c.frames >= 1 && c.frames <= MAX_CLIP_FRAMES && c.w == c.h && c.w >= CLIP_MIN && c.w <= CLIP_W
                      && c.fps >= 1 && c.fps <= 30 && CLIP_HDR + (size_t)c.frames * clipFrameBytes(c.w) == v.size();
            } else { refused++; inv = c.px == nullptr; }
        }
        char m[96]; snprintf(m, sizeof m, "invariant held over 4000 mutations (%d accepted, %d refused)", accepted, refused);
        check(m, inv && refused > 100);
    }

    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
