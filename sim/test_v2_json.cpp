// Host test for ui/v2/json.h -- the format-2 theme files' pull reader. Untrusted
// SD input: every case here must fail cleanly, never read past n (built with
// ASan/UBSan by the Makefile rule).
#include "../ui/v2/json.h"
#include <cstdio>
#include <cstring>
#include <string>
using v2json::Reader;

static int fails = 0, checks = 0;
static void expect(bool c, const char* m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m); } else printf("  ok   %s\n", m); }
static Reader R(const char* s) { return Reader(s, strlen(s)); }

// Walks any document fully: objects (keys + values), arrays, scalars via skip.
static bool walk(Reader& r, int depth = 0);
static bool walkValue(Reader& r, int depth) {
    // Peek by trying containers on a copy first.
    Reader t = r;
    if (t.objectBegin()) { r = t; char k[32];
        while (r.nextKey(k, sizeof k)) if (!walkValue(r, depth + 1)) return false;
        return r.ok(); }
    t = r;
    if (t.arrayBegin()) { r = t;
        while (r.nextItem()) if (!walkValue(r, depth + 1)) return false;
        return r.ok(); }
    return r.skip();
}
static bool walk(Reader& r, int depth) { return walkValue(r, depth) && r.end(); }

static void object_walk() {
    Reader r = R("{\"a\":1,\"b\":\"x\",\"c\":[1,2]}");
    char k[8], s[8]; long v = 0;
    expect(r.objectBegin(), "object_walk: begin");
    expect(r.nextKey(k, sizeof k) && !strcmp(k, "a"), "object_walk: key a");
    expect(r.integer(v) && v == 1, "object_walk: a=1");
    expect(r.nextKey(k, sizeof k) && !strcmp(k, "b"), "object_walk: key b");
    expect(r.str(s, sizeof s) && !strcmp(s, "x"), "object_walk: b=x");
    expect(r.nextKey(k, sizeof k) && !strcmp(k, "c"), "object_walk: key c");
    expect(r.arrayBegin(), "object_walk: c is array");
    expect(r.nextItem() && r.integer(v) && v == 1, "object_walk: c[0]=1");
    expect(r.nextItem() && r.integer(v) && v == 2, "object_walk: c[1]=2");
    expect(!r.nextItem() && r.ok(), "object_walk: c ends");
    expect(!r.nextKey(k, sizeof k) && r.ok(), "object_walk: object ends");
    expect(r.end(), "object_walk: end");
}

static void empty_containers() {
    char k[4];
    { Reader r = R(" { } "); expect(r.objectBegin() && !r.nextKey(k, sizeof k) && r.ok() && r.end(), "empty_containers: {}"); }
    { Reader r = R("[]"); expect(r.arrayBegin() && !r.nextItem() && r.ok() && r.end(), "empty_containers: []"); }
}

static void int_range() {
    long v = 0;
    { Reader r = R("2147483647"); expect(r.integer(v) && v == 2147483647L, "int_range: max"); }
    { Reader r = R("-2147483648"); expect(r.integer(v) && v == -2147483648L, "int_range: min"); }
    { Reader r = R("2147483648"); expect(!r.integer(v) && !strcmp(r.error(), "number out of range"), "int_range: max+1 refused"); }
    { Reader r = R("-2147483649"); expect(!r.integer(v) && !strcmp(r.error(), "number out of range"), "int_range: min-1 refused"); }
    { Reader r = R("99999999999999999999999"); expect(!r.integer(v) && !strcmp(r.error(), "number out of range"), "int_range: huge refused"); }
    { Reader r = R("1.5"); expect(!r.integer(v) && !strcmp(r.error(), "expected integer"), "int_range: fraction refused by integer"); }
    { Reader r = R("1e3"); expect(!r.integer(v) && !strcmp(r.error(), "expected integer"), "int_range: exponent refused by integer"); }
    { Reader r = R("-"); expect(!r.integer(v) && !strcmp(r.error(), "expected integer"), "int_range: bare minus"); }
    { Reader r = R("1.5"); expect(r.skip() && r.end(), "int_range: fraction skipped"); }
    { Reader r = R("-0.25e+3"); expect(r.skip() && r.end(), "int_range: full number skipped"); }
}

static void string_rules() {
    char s[32];
    { Reader r = R("\"a\\\"b\""); expect(r.str(s, sizeof s) && !strcmp(s, "a\"b"), "string_rules: escaped quote"); }
    { Reader r = R("\"a\\\\b\\/c\\n\\t\""); expect(r.str(s, sizeof s) && !strcmp(s, "a\\b/c\n\t"), "string_rules: escapes"); }
    { Reader r = R("\"\\u0041\""); expect(!r.str(s, sizeof s) && !strcmp(r.error(), "bad escape"), "string_rules: \\u refused"); }
    { Reader r = R("\"a\x01" "b\""); expect(!r.str(s, sizeof s) && !strcmp(r.error(), "bad escape"), "string_rules: control byte refused"); }
    { Reader r = R("\"0123456789abcdef\""); expect(!r.str(s, 16) && !strcmp(r.error(), "string too long"), "string_rules: 16 chars into cap 16"); }
    { Reader r = R("\"0123456789abcdef\""); expect(r.str(s, 17) && strlen(s) == 16, "string_rules: 16 chars into cap 17"); }
    { Reader r = R("7"); expect(!r.str(s, sizeof s) && !strcmp(r.error(), "expected string"), "string_rules: not a string"); }
    { Reader r = R("\"\\u0041\""); expect(!r.skip() && !strcmp(r.error(), "bad escape"), "string_rules: skip checks escapes too"); }
}

static void depth_limit() {
    { Reader r = R("[[[[[[[[]]]]]]]]"); expect(r.skip() && r.end(), "depth_limit: 8 deep ok"); }
    { Reader r = R("[[[[[[[[[]]]]]]]]]"); expect(!r.skip() && !strcmp(r.error(), "nested too deep"), "depth_limit: 9 deep refused"); }
    { std::string d(100000, '['); Reader r(d.data(), d.size()); expect(!r.skip(), "depth_limit: 100k '[' refused, no stack blowup"); }
    { Reader r = R("[true,false,null,{\"a\":[1]}]"); expect(r.skip() && r.end(), "depth_limit: literals and mixed skip"); }
    { Reader r = R("tru"); expect(!r.skip(), "depth_limit: truncated literal"); }
}

static void trailing() {
    Reader r = R("{} x");
    expect(r.skip() && !r.end() && !strcmp(r.error(), "trailing data"), "trailing: refused");
}

static void sticky_error() {
    Reader r = R("x");
    char k[4];
    expect(!r.objectBegin() && !strcmp(r.error(), "expected '{'"), "sticky_error: first error");
    const char* e = r.error();
    expect(!r.arrayBegin() && !r.nextKey(k, sizeof k) && r.error() == e && !r.ok(), "sticky_error: stays");
    Reader a = R("{\"a\" 1}");
    expect(a.objectBegin() && !a.nextKey(k, sizeof k) && !strcmp(a.error(), "expected ':'"), "sticky_error: missing colon");
    Reader b = R("[1 2]");
    long v;
    expect(b.arrayBegin() && b.nextItem() && b.integer(v) && !b.nextItem() && !strcmp(b.error(), "expected ',' or end"), "sticky_error: missing comma");
    Reader c = R("{\"a\":1,}");
    expect(c.objectBegin() && c.nextKey(k, sizeof k) && c.integer(v) && !c.nextKey(k, sizeof k) && !c.ok(), "sticky_error: trailing comma refused");
    Reader d = R("{\"a\":1}");
    expect(d.objectBegin() && d.nextKey(k, sizeof k) && d.offset() > 0, "sticky_error: offset advances");
}

static void every_prefix_refused() {
    const char* doc = "{\"format\":2,\"screens\":[\"scan\",\"menu\"],\"x\":{\"y\":[true,null,-3]}}";
    const size_t len = strlen(doc);
    { Reader r(doc, len); expect(walk(r), "every_prefix_refused: whole doc walks"); }
    bool all = true;
    for (size_t n = 0; n < len; ++n) {
        // Copy into an exact-size heap buffer so ASan flags any read past n.
        char* b = new char[n ? n : 1];
        memcpy(b, doc, n);
        Reader r(b, n);
        const bool ok = walk(r);
        if (ok || r.ok()) { all = false; printf("    prefix %zu accepted\n", n); }
        delete[] b;
    }
    expect(all, "every_prefix_refused: each shorter prefix refused");
}

static void booleans() {
    bool v = false;
    { Reader r = R("true"); expect(r.boolean(v) && v && r.end(), "booleans: true"); }
    { Reader r = R("false"); v = true; expect(r.boolean(v) && !v && r.end(), "booleans: false"); }
    { Reader r = R("tru"); expect(!r.boolean(v) && !r.ok(), "booleans: tru refused"); }
    { Reader r = R("1"); expect(!r.boolean(v), "booleans: 1 refused"); }
    { Reader r = R("[true,false]"); bool a = false, b = true;
      expect(r.arrayBegin() && r.nextItem() && r.boolean(a) && r.nextItem() && r.boolean(b) && !r.nextItem() && r.ok() && a && !b, "booleans: in an array"); }
}

int main() {
    booleans();
    object_walk(); empty_containers(); int_range(); string_rules(); depth_limit();
    trailing(); sticky_error(); every_prefix_refused();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
