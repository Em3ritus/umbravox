// v2_list_fixture.h -- host tests' list themes: the built-in Codex and Echoes row templates (as in
// ui/v2/builtin/screens/codex.json and echoes.json) on a minimal theme, and a theme loader over in-memory files.
#pragma once
#include "../ui/v2/theme.h"
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace v2lfix {

using Files = std::map<std::string, std::string>;
inline long readMem(void* ctx, const char* path, char* buf, size_t cap) {
    const Files& f = *static_cast<const Files*>(ctx);
    auto it = f.find(path);
    if (it == f.end()) return -1;
    if (it->second.size() > cap) return -2;
    memcpy(buf, it->second.data(), it->second.size());
    return (long)it->second.size();
}

// The built-in Codex row (380 wide, 44 high) and Echoes row (464 wide, 70 high).
inline std::string codexCells(int w = 380) {
    const auto n = [](int v) { return std::to_string(v); };
    return "[{\"kind\":\"box\",\"rect\":[4,0," + n(w - 8) + ",1],\"ink\":\"edge\",\"skip_first\":true},"
           "{\"kind\":\"box\",\"rect\":[0,2,3,40],\"ink\":\"band\"},"
           "{\"kind\":\"text\",\"rect\":[10,6," + n(w - 60) + ",30],\"field\":\"name\",\"scale\":2,\"wrap\":2,\"ink\":\"text\"},"
           "{\"kind\":\"text\",\"rect\":[10,6,60,7],\"field\":\"hidden\",\"ink\":\"dim\"},"
           "{\"kind\":\"meter\",\"rect\":[" + n(w - 44) + ",22,23,16],\"field\":\"rssi\",\"ink\":\"band\",\"off\":\"edge\"},"
           "{\"kind\":\"text\",\"rect\":[" + n(w - 80) + ",6,76,7],\"field\":\"chan\",\"ink\":\"dim\",\"align\":\"right\"},"
           "{\"kind\":\"frame\",\"rect\":[1,1," + n(w - 2) + ",42],\"ink\":\"red\",\"when\":\"threat\"}]";
}
inline std::string echoCells(int w = 464) {
    const auto n = [](int v) { return std::to_string(v); };
    return "[{\"kind\":\"box\",\"rect\":[0,0," + n(w) + ",1],\"ink\":\"edge\",\"skip_first\":true},"
           "{\"kind\":\"text\",\"rect\":[3,3," + n(w - 6) + ",14],\"field\":\"seeking\",\"fit\":2,\"ink\":\"bright\"},"
           "{\"kind\":\"text\",\"rect\":[3,18," + n(w - 6) + ",7],\"field\":\"who\",\"ink\":\"ice\"},"
           "{\"kind\":\"text\",\"rect\":[3,33," + n(w - 6) + ",7],\"field\":\"stats\",\"ink\":\"text\"},"
           "{\"kind\":\"text\",\"rect\":[3,48," + n(w - 6) + ",7],\"field\":\"link\",\"ink\":\"dim\"}]";
}
inline std::string codexList(const std::string& rect = "[8,96,380,172]", int rowH = 44, const std::string& cells = codexCells(), bool open = true) {
    return "{\"type\":\"list\",\"rect\":" + rect + ",\"source\":\"codex.filtered\",\"row_h\":" + std::to_string(rowH) +
           ",\"bg\":\"mix:void,panel,1/3\",\"ink\":\"dim\"" + (open ? ",\"on_tap\":\"open\"" : "") + ",\"rows\":" + cells + "}";
}
inline std::string echoList(const std::string& rect = "[8,84,464,140]", int rowH = 70) {
    return "{\"type\":\"list\",\"rect\":" + rect + ",\"source\":\"echoes.rows\",\"row_h\":" + std::to_string(rowH) +
           ",\"bg\":\"mix:void,panel,1/3\",\"ink\":\"dim\",\"empty_y\":10,\"rows\":" + echoCells() + "}";
}

// Eleven full-panel classics, with each named screen replaced by an engine screen of that name holding its blocks.
inline bool loadEngines(v2theme::Theme& t, const std::map<std::string, std::string>& engines, char* why = nullptr) {
    static const char* const ids[] = {"scan", "domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "detail", "files"};
    Files f;
    std::string list;
    for (const char* id : ids) {
        list += std::string(list.empty() ? "" : ",") + "\"" + id + "\"";
        f[std::string("screens/") + id + ".json"] = std::string("{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,320],\"screen\":\"") + id + "\"}]}";
    }
    f["theme.json"] = "{\"format\":2,\"board\":\"waveshare35\",\"name\":\"LISTS\",\"start\":\"scan\",\"screens\":[" + list + "]}";
    for (const auto& e : engines) f["screens/" + e.first + ".json"] = "{\"engine\":\"" + e.first + "\",\"blocks\":[" + e.second + "]}";
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    char w[96] = "";
    const bool ok = v2theme::load(v2theme::Source{&readMem, &f}, t, scratch.data(), scratch.size(), w, sizeof w);
    if (why) strcpy(why, w);
    return ok;
}

// Eleven full-panel classics, with codex and echoes replaced by engine screens holding these blocks.
inline bool load(v2theme::Theme& t, const std::string& codexBlocks, const std::string& echoBlocks, char* why = nullptr) {
    static const char* const ids[] = {"scan", "domain", "codex", "menu", "mesh", "omens", "echoes", "attune", "aspect", "detail", "files"};
    Files f;
    std::string list;
    for (const char* id : ids) {
        list += std::string(list.empty() ? "" : ",") + "\"" + id + "\"";
        f[std::string("screens/") + id + ".json"] = std::string("{\"blocks\":[{\"type\":\"classic\",\"rect\":[0,0,480,320],\"screen\":\"") + id + "\"}]}";
    }
    f["theme.json"] = "{\"format\":2,\"board\":\"waveshare35\",\"name\":\"LISTS\",\"start\":\"scan\",\"screens\":[" + list + "]}";
    f["screens/codex.json"] = "{\"engine\":\"codex\",\"blocks\":[" + codexBlocks + "]}";
    f["screens/echoes.json"] = "{\"engine\":\"echoes\",\"blocks\":[" + echoBlocks + "]}";
    std::vector<char> scratch(v2lim::MAX_SCREEN_FILE);
    char w[96] = "";
    const bool ok = v2theme::load(v2theme::Source{&readMem, &f}, t, scratch.data(), scratch.size(), w, sizeof w);
    if (why) strcpy(why, w);
    return ok;
}

}  // namespace v2lfix
