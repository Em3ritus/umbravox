// test_fontpack: the .fnt pixel font parser (ui/fontpack.h) on good and hostile input.
#include "../ui/fontpack.h"
#include "fontfix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

static int fails = 0;
static void check(const char* what, bool ok) {
    if (!ok) { ++fails; printf("FAIL %s\n", what); }
}

static bool parses(const std::vector<uint8_t>& d, fontpack::Font& f, const char** why) {
    *why = "";
    return fontpack::parse(d.data(), d.size(), f, why);
}

static void refused(const char* what, const std::vector<uint8_t>& d) {
    fontpack::Font f; const char* why = "";
    const bool ok = parses(d, f, &why);
    check(what, !ok && why && why[0]);
}

int main() {
    const std::vector<uint8_t> good = fontfix::make();
    fontpack::Font f; const char* why = "";
    check("valid font parses", parses(good, f, &why));
    check("height", f.h == 8 && f.ascent == 7);

    // 'A' pixels match the fixture rows.
    bool aOk = true;
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 5; ++x)
            if (fontpack::pixel(f, 'A', x, y) != (((fontfix::ROWS_A[y] << x) & 0x80) != 0)) aOk = false;
    check("'A' bitmap", aOk);
    check("'A' outside its width is blank", !fontpack::pixel(f, 'A', 5, 1) && !fontpack::pixel(f, 'A', -1, 1));
    check("'A' outside its height is blank", !fontpack::pixel(f, 'A', 0, 8) && !fontpack::pixel(f, 'A', 1, -1));
    bool differs = false;
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 5; ++x)
            if (fontpack::pixel(f, 'A', x, y) != fontpack::pixel(f, 'a', x, y)) differs = true;
    check("lowercase kept ('a' differs from 'A')", differs);
    check("'a' row 2", fontpack::pixel(f, 'a', 1, 2) && fontpack::pixel(f, 'a', 2, 2) && !fontpack::pixel(f, 'a', 0, 2));

    check("advance '~'", fontpack::advance(f, '~') == 4);
    check("advance DEL is 0", fontpack::advance(f, '\x7f') == 0);
    check("advance control char is 0", fontpack::advance(f, '\n') == 0);
    check("advance 'A'", fontpack::advance(f, 'A') == 6);
    // "Aa" at scale 2: advances 6+5 = 11, minus the last glyph's trailing gap (5-4 = 1) = 10, x2 = 20.
    check("width(\"Aa\",2)", fontpack::width(f, "Aa", 2) == 20);
    check("width(\"\")", fontpack::width(f, "", 3) == 0);
    check("width(\" \",1) has no negative gap", fontpack::width(f, " ", 1) == 0);

    // Refusals.
    { auto d = good; d[0] = 'X'; refused("bad magic", d); }
    { auto d = good; d[4] = 3; refused("version 3", d); }
    { auto d = good; d[5] = 5; refused("h 5", d); }
    { auto d = good; d[5] = 33; refused("h 33", d); }
    { auto d = good; d[8] = 94; refused("count 94", d); }
    { auto d = good; d[7] = 33; refused("first 33", d); }
    { auto d = good; d[12 + 33 * 4 + 1] = 33; refused("glyph w 33", d); }               // 'A' w
    { auto d = good; d[12 + 33 * 4 + 2] = 0xFF; d[12 + 33 * 4 + 3] = 0x0F; refused("offset past end", d); }
    { auto d = good; d.pop_back(); refused("last glyph runs past end", d); }
    { auto d = good; d.resize(fontpack::MAX_FONT + 1, 0); refused("over MAX_FONT", d); }
    { auto d = good; d.resize(11); refused("truncated header", d); }
    { auto d = good; d.resize(12 + 95 * 4 - 1); refused("truncated glyph table", d); }
    { std::vector<uint8_t> d; refused("empty", d); }

    // Random mutations: never a sanitizer error; a file that parses has every glyph in bounds (pixel() reads it all).
    srand(1234);
    int parsedMutants = 0;
    for (int i = 0; i < 2000; ++i) {
        auto d = good;
        const int n = 1 + rand() % 4;
        for (int k = 0; k < n; ++k) d[rand() % d.size()] = (uint8_t)rand();
        if (rand() % 5 == 0) d.resize(rand() % (d.size() + 1));
        fontpack::Font m; const char* w = "";
        if (fontpack::parse(d.data(), d.size(), m, &w)) {
            ++parsedMutants;
            for (int c = 32; c < 127; ++c)
                for (int y = 0; y < m.h; ++y)
                    for (int x = 0; x < fontpack::FONT_MAX_GLYPH_W; ++x) (void)fontpack::pixel(m, (char)c, x, y);
            (void)fontpack::width(m, "Hello, world ~", 2);
        } else {
            check("mutant refusal has a reason", w && w[0]);
        }
    }
    printf("mutants parsed: %d of 2000\n", parsedMutants);

    // Version 2: two bits a pixel (four levels), so a serif keeps its thin strokes on the panel.
    {
        std::vector<uint8_t> v(12 + 95 * 4, 0);
        const uint8_t head[12] = {'U', 'V', 'F', 'N', 2, 8, 7, 32, 95, 0, 0, 0};
        std::copy(head, head + 12, v.begin());
        for (int i = 0; i < 95; ++i) { v[12 + i * 4] = 6; v[12 + i * 4 + 1] = 5; }   // every glyph: the same 5 px bitmap at 0, 2 bytes a row
        for (int y = 0; y < 8; ++y) { v.push_back(0x1B); v.push_back(0xC0); }        // levels 0 1 2 3 3
        fontpack::Font g; const char* w2 = "";
        check("v2: parses", parses(v, g, &w2));
        check("v2: levels", fontpack::level(g, 'A', 0, 0) == 0 && fontpack::level(g, 'A', 1, 0) == 1 && fontpack::level(g, 'A', 2, 7) == 2 && fontpack::level(g, 'A', 4, 7) == 3);
        check("v2: outside is 0", fontpack::level(g, 'A', 5, 0) == 0 && fontpack::level(g, 'A', 0, 8) == 0);
        check("v2: pixel is the upper half", !fontpack::pixel(g, 'A', 1, 0) && fontpack::pixel(g, 'A', 2, 0));
        check("v1: a set pixel is level 3", fontpack::level(f, 'A', 0, 6) == (fontpack::pixel(f, 'A', 0, 6) ? 3 : 0));
        std::vector<uint8_t> cut(v.begin(), v.end() - 1);
        check("v2: a bitmap cut short is refused", !parses(cut, g, &w2));
        std::vector<uint8_t> v3 = v; v3[4] = 3;
        check("v3 is refused", !parses(v3, g, &w2));
    }
    printf(fails ? "test_fontpack: %d FAILED\n" : "test_fontpack: all passed\n", fails);
    return fails ? 1 : 0;
}
