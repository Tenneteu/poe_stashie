// Local dump files: what the plugin read, what it decided and what a run did.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "Juice.h"
#include "TakeRun.h"

namespace stashie {
inline json tabJson(const Tab& t) {
    return {{"index", t.index}, {"name", t.name}, {"active", t.active}, {"on_screen", t.onScreen}, {"rect", {t.x, t.y, t.w, t.h}}};
}
inline json buildDump(const Reading* s, const Options& o, const Result* run, const char* reason, const char* version, int faults) {
    json j{{"plugin", "poe_stashie"}, {"version", version}, {"reason", reason}, {"read_failures", faults}};
    auto options = toJson(o);
    options.erase("known_tabs");
    options.erase("known_folders");
    j["settings"] = options;
    if (s) {
        auto& r = j["reading"];
        r = {{"active", s->active}, {"bag_known", s->bagKnown}, {"bag_open", s->bagOpen}, {"grid", {s->gridX, s->gridY, s->cell}},
             {"stash_status", s->stashStatus}, {"active_tab", s->activeTab}, {"prices_loaded", s->pricesLoaded},
             {"cursor_items", s->cursorItems}, {"tab_list_toggle", tabJson(s->toggle)}};
        r["tabs"] = json::array();
        for (auto& t : s->tabs) r["tabs"].push_back(tabJson(t));
        r["inventories"] = json::array();
        for (auto& i : s->inventories)
            r["inventories"].push_back({{"id", i.id}, {"name", i.name}, {"size", {i.w, i.h}}, {"items", i.items}, {"on_screen", i.open}});
        const auto& v = s->stash;
        const auto rect = [](const Box& b) { return json{b.x, b.y, b.w, b.h}; };
        const auto take = takePlan(v, s->bag);
        constexpr const char* highlights[] = {"no search", "unreadable", "pending", "ready"};
        r["stash"] = {{"inventory", v.id}, {"size", {v.w, v.h}}, {"open_tab", v.path}, {"tabs_in_folder", v.inFolder}, {"items_off_screen", v.hidden},
            {"map_tab", isMapTab(v)}, {"currency_tab", isCurrencyTab(v)}, {"take_allowed", takeAllowed(v, o.takeBlocked, o.skipCurrencyTab)},
            {"search", v.text}, {"highlight", highlights[static_cast<int>(v.highlight)]}, {"why", v.why},
            {"panel", rect(v.panel)}, {"label", rect(v.label)}, {"search_box", rect(v.search)}, {"field", rect(v.field)}, {"clear_button", rect(v.clear)},
            {"would_take", take.items.size()}, {"wanted", take.wanted}};
        r["stash"]["items"] = json::array();
        for (auto& i : v.items) r["stash"]["items"].push_back({{"slot", {i.item.x, i.item.y}}, {"size", {i.item.w, i.item.h}}, {"stack", i.item.stack},
            {"name", i.item.name}, {"path", i.item.path}, {"rect", rect(i.box)}, {"highlighted", i.matched}});
        const auto juice = juicePlan(*s);
        r["juice"] = {{"shown", juice.map != nullptr}, {"orbs", juice.orbs}, {"missing", juice.missing}};
        if (juice.map) r["juice"]["slot"] = {juice.map->x, juice.map->y};
        r["bag"] = json::array();
        const auto verdicts = judge(s->bag, o.rules, s->tabs, [&](int x, int y) { return o.isProtected(x, y); });
        constexpr const char* fates[] = {"moves", "no rule", "kept", "best waystone", "protected cell", "tab not found"};
        for (size_t n = 0; n < s->bag.size(); ++n) {
            const auto& i = s->bag[n];
            const int rule = verdicts[n].rule;
            r["bag"].push_back({{"slot", {i.x, i.y}}, {"size", {i.w, i.h}}, {"stack", i.stack}, {"name", i.name}, {"unique_or_rare_name", i.unique},
                {"path", i.path}, {"class", i.classId}, {"group", kGroups[static_cast<size_t>(i.group)].id}, {"rarity", i.rarity}, {"level", i.level},
                {"tier", i.tier}, {"identified", i.identified}, {"corrupted", i.corrupted}, {"mirrored", i.mirrored}, {"details_read", i.detailsRead}, {"mods", i.mods},
                {"price_chaos", i.price}, {"affixes", i.affixes}, {"item_rarity", i.itemRarity}, {"effectiveness", i.effectiveness},
                {"result", fates[static_cast<int>(verdicts[n].fate)]}, {"rule", rule < 0 ? "" : o.rules[rule].name}});
        }
    }
    if (run) {
        auto& r = j["run"];
        r = {{"planned", run->planned}, {"moved", run->moved}, {"stopped", run->stopped}, {"notes", run->notes}};
        r["events"] = json::array();
        for (auto& e : run->events) r["events"].push_back({{"ms", e.ms}, {"text", e.text}});
    }
    return j;
}
// Returns the file name, or "" when it could not be written. Keeps the newest 40 of its own files.
inline std::string writeDump(const std::filesystem::path& plugin, const json& j) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    char name[64];
    snprintf(name, sizeof(name), "dump-%04d%02d%02d-%02d%02d%02d-%03d.json", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    const auto dir = plugin / "dumps";
    if (!writeFile(dir / name, j.dump(1, ' ', false, json::error_handler_t::replace))) return {};
    std::error_code ec;
    std::vector<std::filesystem::path> old;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const auto n = it->path().filename().wstring();
        if (n.starts_with(L"dump-") && n.ends_with(L".json")) old.push_back(it->path());
    }
    std::sort(old.begin(), old.end());
    for (size_t i = 0; i + 40 < old.size(); ++i) std::filesystem::remove(old[i], ec);
    return name;
}
}
