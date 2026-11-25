// v2_min_fixture.h -- the smallest valid format-2 set, with no classic block: eleven engine screens (one per C_* id).
// Scan holds nine 44x44 go: buttons (every other screen is one tap away), Codex and Domain each hold one list whose
// rows open Detail (its only edges). Tests overlay what they are about with files(manifest, {{"x", blocksJson}}).
#pragma once
#include <cstring>
#include <map>
#include <string>

namespace v2min {

using Files = std::map<std::string, std::string>;
inline long readMem(void* ctx, const char* path, char* buf, size_t cap) {
    const Files& f = *static_cast<const Files*>(ctx);
    auto it = f.find(path);
    if (it == f.end()) return -1;
    if (it->second.size() > cap) return -2;
    memcpy(buf, it->second.data(), it->second.size());
    return (long)it->second.size();
}

// In v2theme::C_* order.
inline const char* const kIds[11] = {"scan", "domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "detail", "files"};
inline std::string ids() {
    std::string s;
    for (const char* id : kIds) { if (!s.empty()) s += ","; s += std::string("\"") + id + "\""; }
    return s;
}

// Nine buttons, one per screen scan can reach (detail is reached by a list open).
inline std::string scanGo() {
    static const char* const to[9] = {"domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "files"};
    std::string s;
    for (int k = 0; k < 9; ++k) {
        if (k) s += ",";
        s += "{\"type\":\"button\",\"rect\":[" + std::to_string(8 + 52 * k) + ",52,44,44],\"label\":\"B\",\"on_tap\":\"go:" + to[k] + "\"}";
    }
    return s;
}
inline std::string codexOpen() {
    return "{\"type\":\"list\",\"rect\":[8,104,380,176],\"source\":\"codex.filtered\",\"row_h\":44,\"on_tap\":\"open\","
           "\"rows\":[{\"kind\":\"text\",\"rect\":[10,6,300,30],\"field\":\"name\"}]}";
}
inline std::string domainOpen() {
    return "{\"type\":\"list\",\"rect\":[8,104,312,132],\"source\":\"domain.rows\",\"row_h\":44,\"on_tap\":\"open\","
           "\"rows\":[{\"kind\":\"text\",\"rect\":[10,6,200,30],\"field\":\"label\"}]}";
}
// Every otherwise-empty engine screen holds this one inert block (an engine screen needs at least one block).
inline std::string filler() { return "{\"type\":\"text\",\"rect\":[8,8,40,12],\"text\":\"-\"}"; }
inline std::string engineFile(const std::string& id, const std::string& blocks) {
    return "{\"engine\":\"" + id + "\",\"blocks\":[" + blocks + "]}";
}

// theme.json = manifestJson plus the eleven engine screens. An entry in `blocks` replaces that screen's blocks (the engine
// key is kept); an id not in kIds becomes a plain screen {"blocks":[...]}.
inline Files files(const std::string& manifestJson, const std::map<std::string, std::string>& blocks = {}) {
    Files f;
    f["theme.json"] = manifestJson;
    for (const char* id : kIds) {
        std::string b;
        if (!strcmp(id, "scan")) b = scanGo();
        else if (!strcmp(id, "codex")) b = codexOpen();
        else if (!strcmp(id, "domain")) b = domainOpen();
        auto it = blocks.find(id);
        if (it != blocks.end()) b = it->second;
        if (b.empty()) b = filler();
        f[std::string("screens/") + id + ".json"] = engineFile(id, b);
    }
    for (const auto& e : blocks) {
        bool known = false;
        for (const char* id : kIds) known |= e.first == id;
        if (!known) f["screens/" + e.first + ".json"] = "{\"blocks\":[" + e.second + "]}";
    }
    return f;
}

}  // namespace v2min
