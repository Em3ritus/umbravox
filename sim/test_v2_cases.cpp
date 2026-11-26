// Host test: the shared loader case corpus (sim/v2_cases/, format in its README.md). Each case is the base/ theme with the
// case folder's files laid over it; the verdict is `ok` or the exact reason the loader (v2theme::load, then v2assets::load for
// the art and fonts it lists) refuses with. Task 5's node test runs the very same folders against the wasm build.
// Theme files are served only through v2theme::Source (read + size), as the device does.
#include "../ui/v2/theme.h"
#include "../ui/v2/assets.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <map>
#include <string>
#include <sys/stat.h>
#include <vector>

using Files = std::map<std::string, std::string>;
static int fails = 0, checks = 0;
static void expect(bool c, const std::string& m) { ++checks; if (!c) { ++fails; printf("  FAIL %s\n", m.c_str()); } else printf("  ok   %s\n", m.c_str()); }

static bool isDir(const std::string& p) { struct stat st; return !stat(p.c_str(), &st) && S_ISDIR(st.st_mode); }
static std::vector<std::string> list(const std::string& dir) {
    std::vector<std::string> v;
    if (DIR* d = opendir(dir.c_str())) {
        while (dirent* e = readdir(d)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) v.push_back(e->d_name);
        closedir(d);
    }
    std::sort(v.begin(), v.end());
    return v;
}
static bool slurp(const std::string& p, std::string& out) {
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return false;
    char b[4096];
    size_t n;
    out.clear();
    while ((n = fread(b, 1, sizeof b, f)) > 0) out.append(b, n);
    fclose(f);
    return true;
}
// Every file under dir, keyed by its path relative to dir.
static void tree(const std::string& dir, const std::string& rel, Files& out) {
    for (const std::string& n : list(rel.empty() ? dir : dir + "/" + rel)) {
        const std::string r = rel.empty() ? n : rel + "/" + n;
        if (isDir(dir + "/" + r)) tree(dir, r, out);
        else { std::string s; if (slurp(dir + "/" + r, s)) out[r] = s; }
    }
}
static std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) ++a;
    while (b > a && isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}
static std::vector<std::string> lines(const std::string& s) {
    std::vector<std::string> v;
    size_t i = 0;
    while (i <= s.size()) {
        size_t j = s.find('\n', i);
        if (j == std::string::npos) j = s.size();
        const std::string l = trim(s.substr(i, j - i));
        if (!l.empty()) v.push_back(l);
        i = j + 1;
    }
    return v;
}

struct Theme_ {
    Files f;
    std::map<std::string, long> size;   // io "size <path> <n>": what the size callback reports
    std::map<std::string, bool> fail;   // io "fail <path>": read returns an I/O error
};
static long readFn(void* ctx, const char* path, char* buf, size_t cap) {
    const Theme_& t = *static_cast<const Theme_*>(ctx);
    if (t.fail.count(path)) return -3;
    auto it = t.f.find(path);
    if (it == t.f.end() || it->second.empty()) return -1;   // a 0-byte file is missing, as on the device
    if (it->second.size() > cap) return -2;
    memcpy(buf, it->second.data(), it->second.size());
    return (long)it->second.size();
}
static long sizeFn(void* ctx, const char* path) {
    const Theme_& t = *static_cast<const Theme_*>(ctx);
    auto s = t.size.find(path);
    if (s != t.size.end()) return s->second;
    auto it = t.f.find(path);
    return it == t.f.end() || it->second.empty() ? -1 : (long)it->second.size();
}
static void* allocFn(size_t n) { return malloc(n); }
static void freeFn(void* p) { free(p); }

static v2theme::Theme T;                  // big: static
static std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);

// "ok", or the reason.
static std::string verdict(Theme_& th) {
    char why[256];
    why[0] = 0;
    v2theme::Source src{&readFn, &th, &sizeFn};
    if (!v2theme::load(src, T, scratch.data(), scratch.size(), why, sizeof why)) return why;
    static v2assets::Loaded L;   // always, as the device does
    if (!v2assets::load(src, T, L, allocFn, freeFn, why, sizeof why)) return why;
    v2assets::release(L, freeFn);
    return "ok";
}

// Draft parity with the theme step (v2theme::load only; the assets step is not draft mode's): no problem iff strict
// accepts; refused: the first problem is strict's reason (read into 160 bytes); accepted: the same Theme byte for byte.
static v2theme::Theme TD;
static v2theme::Draft D;
static void draftParity(const std::string& name, Theme_& th) {
    v2theme::Source src{&readFn, &th, &sizeFn};
    char wide[160] = "";
    const bool ok = v2theme::load(src, T, scratch.data(), scratch.size(), wide, sizeof wide);
    const bool drawable = v2theme::loadDraft(src, TD, scratch.data(), scratch.size(), D);
    const bool same = ok ? D.n == 0 && drawable && !memcmp(&T, &TD, sizeof T) : D.n > 0 && !strcmp(D.p[0].reason, wide);
    expect(same, name + ": draft parity (strict " + (ok ? std::string("accepts") : "\"" + std::string(wide) + "\"") + ", draft " +
                     std::to_string(D.n) + (D.n ? " \"" + std::string(D.p[0].reason) + "\"" : std::string("")) + ")");
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : "v2_cases";
    Files base;
    tree(root + "/base", "", base);
    expect(!base.empty(), "corpus: base/ holds the minimum theme");
    int cases = 0;
    for (const std::string& name : list(root)) {
        if (name == "base" || !isDir(root + "/" + name)) continue;
        Files over;
        tree(root + "/" + name, "", over);
        Theme_ th;
        th.f = base;
        std::string want;
        bool hasExpect = false;
        for (auto& e : over) {
            if (e.first == "expect") { want = trim(e.second); hasExpect = true; }
            else if (e.first == "remove") continue;   // applied once every override is in
            else if (e.first == "io") {
                for (const std::string& l : lines(e.second)) {
                    char kind[16], path[128];
                    long n = 0;
                    if (sscanf(l.c_str(), "%15s %127s %ld", kind, path, &n) >= 2 && !strcmp(kind, "size")) th.size[path] = n;
                    else if (sscanf(l.c_str(), "%15s %127s", kind, path) == 2 && !strcmp(kind, "fail")) th.fail[path] = true;
                    else expect(false, name + ": io line \"" + l + "\" not understood");
                }
            } else th.f[e.first] = e.second;
        }
        // remove is applied last
        if (over.count("remove")) for (const std::string& l : lines(over["remove"])) th.f.erase(l);
        if (!hasExpect) { expect(false, name + ": no expect file"); continue; }
        ++cases;
        draftParity(name, th);
        const std::string got = verdict(th);
        expect(got == want, name + ": \"" + want + "\"" + (got == want ? "" : " got \"" + got + "\""));
    }
    expect(cases >= 1, "corpus: at least one case");
    printf("%d cases, %d checks, %d failed\n", cases, checks, fails);
    return fails ? 1 : 0;
}
