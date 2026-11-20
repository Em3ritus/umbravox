// json.h -- a small pull reader for UMBRAVOX 2.0 theme files (docs/v2/format.md).
//
// Theme files are untrusted SD input. The reader never allocates, never reads
// past n, limits nesting to MAX_DEPTH, and accepts only what a theme needs:
// objects, arrays, strings without \u escapes, 32-bit integers, true and false
// (fractional numbers and null can only be skipped). The first error sticks:
// every later call returns false and error()/offset() keep describing it.
//
// Walking an object:
//   if (!r.objectBegin()) ...;
//   char key[16];
//   while (r.nextKey(key, sizeof key)) { ...read or skip the value... }
//   if (!r.ok()) ...;        // nextKey returned false on an error, not on '}'
#pragma once
#include <stddef.h>

namespace v2json {

constexpr int MAX_DEPTH = 8;

class Reader {
public:
    Reader(const char* s, size_t n) : s_(s), n_(n) {}

    bool objectBegin();                       // consumes '{'
    bool nextKey(char* key, size_t cap);      // the next member's key and its ':'; false at '}' (consumed) or on error
    bool arrayBegin();                        // consumes '['
    bool nextItem();                          // positions at the next element; false at ']' (consumed) or on error
    bool str(char* out, size_t cap);          // a string value; longer than cap-1 is an error
    bool integer(long& v);                    // -?[0-9]+ within [-2^31, 2^31-1]
    bool boolean(bool& v);                    // true or false (stage 4: a cell's skip_first)
    char peek();                              // the next value's first character, 0 at the end or after an error (stage 5:
                                              // a key whose value may be true/false or an integer, e.g. "fit")
    bool skip();                              // any one value
    bool end();                               // only whitespace remains

    bool ok() const { return err_ == nullptr; }
    const char* error() const { return err_ ? err_ : ""; }
    size_t offset() const { return i_; }

private:
    bool fail(const char* why) { if (!err_) err_ = why; return false; }
    void ws();
    bool open(char c, const char* why);
    bool after(char close);                   // the comma or the closing bracket after a member/element
    bool lit(const char* word);
    bool number();                            // skip any JSON number
    bool skipAt(int depth);

    const char* s_;
    size_t n_, i_ = 0;
    const char* err_ = nullptr;
    int depth_ = 0;                           // open containers walked by objectBegin/arrayBegin
    // Per open container: has its first member/element been taken yet?
    bool started_[MAX_DEPTH + 1] = {};
};

}  // namespace v2json
