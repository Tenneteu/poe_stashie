// Settings and rules in config/settings.json.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "Take.h"
#include "../third_party/nlohmann/json.hpp"
#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace stashie {
using json = nlohmann::json;
inline constexpr size_t kSearchMax = 250;      // the game's own limit for the search box

// A button that types a search. Without a tab it shows in the tab for maps.
struct SearchButton {
    std::string label, text;
    TabPath tab;
    bool operator==(const SearchButton&) const = default;
};
// Six modifiers leave no revives. The search text is the one players use for it.
inline SearchButton sixMods() { return {"6 Mods", "\"Revives Available: 0\"", {}}; }

struct Options {
    std::vector<Rule> rules = starterRules();
    std::array<std::array<bool, kCols>, kRows> keepCells{};
    std::vector<std::string> knownTabs;     // last seen names, so rules can be edited with the stash closed
    bool previewOnly = false, showTargets = false, showButton = true;
    bool ignoreAffinity = true, returnToTab = true, rightClickStops = true, dumpRuns = true;
    int runKey = 0, stopKey = VK_END;
    int clickDelay = 75, afterClick = 50, cursorSettle = 20, tabSettle = 150;   // milliseconds
    int offsetX = 0, offsetY = 0, scalePct = 100;      // left edge of the bag, where Quick Stash has its button
    bool showTake = true, skipCurrencyTab = true, showSearches = true;
    bool showJuice = true;
    int juiceX = 0, juiceY = 0;                        // offset of "Juice Map" from its place under the bag
    int takeX = 0, takeY = 0;                          // offset of the button over the search box
    std::vector<TabPath> takeBlocked;                  // no items are taken from these tabs and folders
    std::vector<SearchButton> searches = {sixMods()};
    std::map<std::string, std::vector<std::string>> knownFolders;   // last seen tabs inside each folder
    Options() { for (auto& row : keepCells) row[0] = true; }
    bool operator==(const Options&) const = default;
    bool isProtected(int x, int y) const { return x < 0 || y < 0 || x >= kCols || y >= kRows || keepCells[y][x]; }
    void clamp() {
        clickDelay = std::clamp(clickDelay, 10, 500); afterClick = std::clamp(afterClick, 0, 500);
        cursorSettle = std::clamp(cursorSettle, 0, 200); tabSettle = std::clamp(tabSettle, 50, 1000);
        offsetX = std::clamp(offsetX, -600, 600); offsetY = std::clamp(offsetY, -400, 400); scalePct = std::clamp(scalePct, 70, 160);
        juiceX = std::clamp(juiceX, -600, 600); juiceY = std::clamp(juiceY, -400, 400);
        takeX = std::clamp(takeX, -600, 600); takeY = std::clamp(takeY, -400, 400);
        runKey = std::clamp(runKey, 0, 254); stopKey = std::clamp(stopKey, 0, 254);
        for (auto& r : rules) {
            r.rarities &= 15;
            for (auto* v : {&r.levelMin, &r.levelMax, &r.tierMin, &r.tierMax}) *v = std::clamp(*v, 0, 100);
            r.stackMin = std::clamp(r.stackMin, 0, 100000);
            r.priceMin = r.priceMin >= 0 ? std::min(r.priceMin, 1e7f) : 0;
            r.identified = std::clamp(r.identified, 0, 2); r.corrupted = std::clamp(r.corrupted, 0, 2);
        }
    }
};

inline json tabJson(const TabRef& t) { return {{"name", t.name}, {"position", t.index}}; }
inline json ruleJson(const Rule& r) {
    json groups = json::array();
    for (int g = 0; g < kGroupCount; ++g) if (r.groups >> g & 1) groups.push_back(kGroups[g].id);
    return {{"name", r.name}, {"enabled", r.enabled}, {"groups", groups}, {"class_contains", r.classHas}, {"name_contains", r.nameHas},
            {"mod_contains", r.modHas}, {"rarities", r.rarities}, {"level_min", r.levelMin}, {"level_max", r.levelMax},
            {"tier_min", r.tierMin}, {"tier_max", r.tierMax}, {"stack_min", r.stackMin}, {"identified", r.identified},
            {"by_price", r.byPrice}, {"price_min_chaos", r.priceMin}, {"price_whole_stack", r.wholeStack}, {"keep_best_waystone", r.keepBest},
            {"corrupted", r.corrupted}, {"action", kActions[static_cast<int>(r.action)]}, {"tab", tabJson(r.tab)}, {"overflow", tabJson(r.overflow)}};
}
// A missing or wrongly typed value keeps the default.
template <class T> void get(const json& j, const char* key, T& out) {
    auto it = j.find(key);
    if (it == j.end()) return;
    if constexpr (std::is_same_v<T, bool>) { if (it->is_boolean()) out = it->template get<bool>(); }
    else if constexpr (std::is_same_v<T, int>) {
        if (it->is_number()) out = static_cast<int>(std::clamp(it->template get<double>(), -1e9, 1e9));
    }
    else if constexpr (std::is_same_v<T, float>) { if (it->is_number()) out = static_cast<float>(std::clamp(it->template get<double>(), -1e9, 1e9)); }
    else if (it->is_string()) out = it->template get<std::string>();
}
inline void readTab(const json& j, const char* key, TabRef& t) {
    auto it = j.find(key);
    if (it != j.end() && it->is_object()) { get(*it, "name", t.name); get(*it, "position", t.index); }
}
inline Rule readRule(const json& j) {
    Rule r;
    get(j, "name", r.name); get(j, "enabled", r.enabled); get(j, "class_contains", r.classHas); get(j, "name_contains", r.nameHas);
    get(j, "mod_contains", r.modHas); get(j, "rarities", r.rarities); get(j, "level_min", r.levelMin); get(j, "level_max", r.levelMax);
    get(j, "tier_min", r.tierMin); get(j, "tier_max", r.tierMax); get(j, "stack_min", r.stackMin);
    get(j, "identified", r.identified); get(j, "corrupted", r.corrupted);
    get(j, "by_price", r.byPrice); get(j, "price_min_chaos", r.priceMin); get(j, "price_whole_stack", r.wholeStack);
    get(j, "keep_best_waystone", r.keepBest);
    readTab(j, "tab", r.tab); readTab(j, "overflow", r.overflow);
    std::string action;
    get(j, "action", action);
    for (int a = 0; a < 4; ++a) if (action == kActions[a]) r.action = static_cast<Action>(a);
    bool unknownGroup = false;
    if (auto it = j.find("groups"); it != j.end() && it->is_array())
        for (auto& g : *it) {
            bool found = false;
            for (int n = 0; n < kGroupCount && g.is_string(); ++n)
                if (g.get<std::string>() == kGroups[n].id) { r.groups |= 1ull << n; found = true; }
            unknownGroup = unknownGroup || !found;
        }
    // Dropping an unknown group could turn "only these" into "everything".
    if (unknownGroup && !r.groups) r.enabled = false;
    return r;
}
struct IntField { const char* key; int Options::* field; };
struct BoolField { const char* key; bool Options::* field; };
inline constexpr IntField kInts[] = {{"run_key", &Options::runKey}, {"stop_key", &Options::stopKey}, {"click_delay_ms", &Options::clickDelay},
    {"after_click_ms", &Options::afterClick}, {"cursor_settle_ms", &Options::cursorSettle}, {"tab_settle_ms", &Options::tabSettle},
    {"juice_offset_x", &Options::juiceX}, {"juice_offset_y", &Options::juiceY}, {"take_offset_x", &Options::takeX}, {"take_offset_y", &Options::takeY}, {"button_offset_x", &Options::offsetX}, {"button_offset_y", &Options::offsetY}, {"button_scale_pct", &Options::scalePct}};
inline constexpr BoolField kBools[] = {{"preview_only", &Options::previewOnly}, {"show_targets", &Options::showTargets},
    {"show_button", &Options::showButton}, {"ignore_affinity", &Options::ignoreAffinity}, {"return_to_tab", &Options::returnToTab},
    {"show_juice_button", &Options::showJuice}, {"show_take_button", &Options::showTake}, {"skip_currency_tab", &Options::skipCurrencyTab}, {"show_search_buttons", &Options::showSearches},
    {"right_click_stops", &Options::rightClickStops}, {"dump_runs", &Options::dumpRuns}};

inline constexpr int kSettingsVersion = 2;   // files of 0.1.0 have no version
inline json toJson(const Options& o) {
    json j{{"settings_version", kSettingsVersion}};
    for (auto& f : kInts) j[f.key] = o.*f.field;
    for (auto& f : kBools) j[f.key] = o.*f.field;
    j["keep_cells"] = o.keepCells;
    j["known_tabs"] = o.knownTabs;
    j["known_folders"] = o.knownFolders;
    j["never_take_from"] = o.takeBlocked;
    j["search_buttons"] = json::array();
    for (auto& b : o.searches) j["search_buttons"].push_back({{"label", b.label}, {"search", b.text}, {"tab", b.tab}});
    j["rules"] = json::array();
    for (auto& r : o.rules) j["rules"].push_back(ruleJson(r));
    return j;
}
inline std::vector<std::string> strings(const json& j) {
    std::vector<std::string> out;
    if (j.is_array()) for (auto& s : j) out.push_back(s.is_string() ? s.get<std::string>() : "");
    return out;
}
inline bool fromJson(const std::string& text, Options& o) {
    auto j = json::parse(text, nullptr, false);
    if (!j.is_object()) return false;
    for (auto& f : kInts) get(j, f.key, o.*f.field);
    for (auto& f : kBools) get(j, f.key, o.*f.field);
    if (auto it = j.find("keep_cells"); it != j.end() && it->is_array())
        for (size_t y = 0; y < kRows && y < it->size(); ++y)
            for (size_t x = 0; (*it)[y].is_array() && x < kCols && x < (*it)[y].size(); ++x)
                if ((*it)[y][x].is_boolean()) o.keepCells[y][x] = (*it)[y][x].get<bool>();
    if (auto it = j.find("known_tabs"); it != j.end() && it->is_array()) {
        o.knownTabs = strings(*it);
    }
    if (auto it = j.find("known_folders"); it != j.end() && it->is_object()) {
        o.knownFolders.clear();
        for (auto& [name, tabs] : it->items()) o.knownFolders[name] = strings(tabs);
    }
    if (auto it = j.find("never_take_from"); it != j.end() && it->is_array()) {
        o.takeBlocked.clear();
        for (auto& p : *it) if (auto path = strings(p); !path.empty()) o.takeBlocked.push_back(path);
    }
    // Files of older versions have no such list and get the built-in button.
    if (auto it = j.find("search_buttons"); it != j.end() && it->is_array()) {
        o.searches.clear();
        for (auto& b : *it) if (b.is_object()) {
            SearchButton s;
            get(b, "label", s.label); get(b, "search", s.text);
            if (auto t = b.find("tab"); t != b.end()) s.tab = strings(*t);
            o.searches.push_back(s);
        }
    }
    if (auto it = j.find("rules"); it != j.end() && it->is_array()) {
        o.rules.clear();
        for (auto& r : *it) if (r.is_object()) o.rules.push_back(readRule(r));
    }
    int version = 1;
    get(j, "settings_version", version);
    if (version < 2) {
        if (j.contains("rules") && j["rules"].is_array()) addSpecialRules(o.rules);
        if (o.offsetX == 130) o.offsetX = 0;     // the old default; a place the player chose stays
    }
    o.clamp();
    return true;
}

inline bool writeFile(const std::filesystem::path& file, const std::string& text) {
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    auto temp = file;
    temp += L".tmp";
    bool ok = false;
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (out) { out.write(text.data(), static_cast<std::streamsize>(text.size())); out.flush(); ok = out.good(); }
    }
    ok = ok && MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) std::filesystem::remove(temp, ec);
    return ok;
}
struct Settings {
    Options opt;
    std::string error;
    static std::filesystem::path file(const std::filesystem::path& dir) { return dir / "config" / "settings.json"; }
    void load(const std::filesystem::path& dir) {
        opt = {};
        error.clear();
        m_blocked = false;
        if (dir.empty()) return;
        std::error_code ec;
        if (!std::filesystem::exists(file(dir), ec) && !ec) return;
        std::ifstream in(file(dir), std::ios::binary);
        std::string text;
        if (in) text.assign(std::istreambuf_iterator<char>(in), {});
        if (in && !in.bad() && fromJson(text, opt)) return;
        // Never replace a file that holds rules this version could not read.
        opt = {};
        m_blocked = true;
        error = "config/settings.json could not be read. Defaults are used and changes are not saved. Repair or delete the file, then reload the plugin.";
    }
    bool save(const std::filesystem::path& dir) {
        if (dir.empty() || m_blocked) return false;
        bool ok = writeFile(file(dir), toJson(opt).dump(2, ' ', false, json::error_handler_t::replace));
        error = ok ? "" : "Settings could not be saved.";
        return ok;
    }
private:
    bool m_blocked = false;
};
}
