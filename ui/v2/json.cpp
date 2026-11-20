// json.cpp -- see json.h.
#include "json.h"

namespace v2json {

namespace {
bool isDigit(char c) { return c >= '0' && c <= '9'; }
}

void Reader::ws() {
    while (i_ < n_ && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) ++i_;
}

bool Reader::open(char c, const char* why) {
    if (err_) return false;
    ws();
    if (i_ >= n_) return fail("unexpected end");
    if (s_[i_] != c) return fail(why);
    if (depth_ >= MAX_DEPTH) return fail("nested too deep");
    ++i_;
    started_[++depth_] = false;
    return true;
}

bool Reader::objectBegin() { return open('{', "expected '{'"); }
bool Reader::arrayBegin()  { return open('[', "expected '['"); }

// Before a member/element: on the first one, an immediate close ends the
// container; after that, a comma must separate them.
bool Reader::after(char close) {
    if (err_) return false;
    if (depth_ < 1) return fail("expected ',' or end");
    ws();
    if (i_ >= n_) return fail("unexpected end");
    if (s_[i_] == close) { ++i_; --depth_; return false; }
    if (started_[depth_]) {
        if (s_[i_] != ',') return fail("expected ',' or end");
        ++i_;
        ws();
        if (i_ >= n_) return fail("unexpected end");
    }
    started_[depth_] = true;
    return true;
}

bool Reader::nextKey(char* key, size_t cap) {
    if (!after('}')) return false;
    if (!str(key, cap)) return false;
    ws();
    if (i_ >= n_) return fail("unexpected end");
    if (s_[i_] != ':') return fail("expected ':'");
    ++i_;
    return true;
}

bool Reader::nextItem() { return after(']'); }

bool Reader::str(char* out, size_t cap) {
    if (err_) return false;
    ws();
    if (i_ >= n_) return fail("unexpected end");
    if (s_[i_] != '"') return fail("expected string");
    ++i_;
    size_t len = 0;
    for (;;) {
        if (i_ >= n_) return fail("unexpected end");
        char c = s_[i_++];
        if (c == '"') break;
        if ((unsigned char)c < 0x20) return fail("bad escape");
        if (c == '\\') {
            if (i_ >= n_) return fail("unexpected end");
            const char e = s_[i_++];
            switch (e) {
                case '"': case '\\': case '/': c = e; break;
                case 'n': c = '\n'; break;
                case 't': c = '\t'; break;
                default: return fail("bad escape");
            }
        }
        if (out) {
            if (len + 1 >= cap) return fail("string too long");
            out[len] = c;
        }
        ++len;
    }
    if (out) out[len] = 0;
    return true;
}

bool Reader::integer(long& v) {
    if (err_) return false;
    ws();
    if (i_ >= n_) return fail("unexpected end");
    size_t j = i_;
    const bool neg = s_[j] == '-';
    if (neg) ++j;
    if (j >= n_ || !isDigit(s_[j])) return fail("expected integer");
    const long long limit = neg ? 2147483648LL : 2147483647LL;
    long long acc = 0;
    while (j < n_ && isDigit(s_[j])) {
        const int d = s_[j] - '0';
        if (acc > (limit - d) / 10) { i_ = j; return fail("number out of range"); }
        acc = acc * 10 + d;
        ++j;
    }
    if (j < n_ && (s_[j] == '.' || s_[j] == 'e' || s_[j] == 'E')) { i_ = j; return fail("expected integer"); }
    i_ = j;
    v = (long)(neg ? -acc : acc);
    return true;
}

bool Reader::boolean(bool& v) {
    if (err_) return false;
    ws();
    if (i_ >= n_) return fail("unexpected end");
    if (s_[i_] == 't') { if (!lit("true")) return false; v = true; return true; }
    if (s_[i_] == 'f') { if (!lit("false")) return false; v = false; return true; }
    return fail("expected true or false");
}

bool Reader::lit(const char* word) {
    for (const char* w = word; *w; ++w, ++i_) {
        if (i_ >= n_) return fail("unexpected end");
        if (s_[i_] != *w) return fail("bad value");
    }
    return true;
}

bool Reader::number() {
    if (i_ < n_ && s_[i_] == '-') ++i_;
    if (i_ >= n_) return fail("unexpected end");
    if (!isDigit(s_[i_])) return fail("bad value");
    while (i_ < n_ && isDigit(s_[i_])) ++i_;
    if (i_ < n_ && s_[i_] == '.') {
        ++i_;
        if (i_ >= n_) return fail("unexpected end");
        if (!isDigit(s_[i_])) return fail("bad value");
        while (i_ < n_ && isDigit(s_[i_])) ++i_;
    }
    if (i_ < n_ && (s_[i_] == 'e' || s_[i_] == 'E')) {
        ++i_;
        if (i_ < n_ && (s_[i_] == '+' || s_[i_] == '-')) ++i_;
        if (i_ >= n_) return fail("unexpected end");
        if (!isDigit(s_[i_])) return fail("bad value");
        while (i_ < n_ && isDigit(s_[i_])) ++i_;
    }
    return true;
}

bool Reader::skipAt(int depth) {
    if (err_) return false;
    ws();
    if (i_ >= n_) return fail("unexpected end");
    const char c = s_[i_];
    if (c == '{' || c == '[') {
        const char close = c == '{' ? '}' : ']';
        if (depth >= MAX_DEPTH) return fail("nested too deep");
        ++i_;
        ws();
        if (i_ >= n_) return fail("unexpected end");
        if (s_[i_] == close) { ++i_; return true; }
        for (;;) {
            if (c == '{') {
                if (!str(nullptr, 0)) return false;
                ws();
                if (i_ >= n_) return fail("unexpected end");
                if (s_[i_] != ':') return fail("expected ':'");
                ++i_;
            }
            if (!skipAt(depth + 1)) return false;
            ws();
            if (i_ >= n_) return fail("unexpected end");
            if (s_[i_] == close) { ++i_; return true; }
            if (s_[i_] != ',') return fail("expected ',' or end");
            ++i_;
        }
    }
    if (c == '"') return str(nullptr, 0);
    if (c == 't') return lit("true");
    if (c == 'f') return lit("false");
    if (c == 'n') return lit("null");
    if (c == '-' || isDigit(c)) return number();
    return fail("bad value");
}

bool Reader::skip() { return skipAt(depth_); }

char Reader::peek() {
    if (err_) return 0;
    ws();
    return i_ < n_ ? s_[i_] : 0;
}

bool Reader::end() {
    if (err_) return false;
    ws();
    if (i_ < n_) return fail("trailing data");
    return true;
}

}  // namespace v2json
