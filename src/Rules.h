// Item facts, item groups and the rules that send an item to a stash tab. Pure logic, no host calls.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "../third_party/quickstash/ItemClasses.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace stashie {

inline std::string lower(std::string_view s) {
    std::string out(s);
    for (auto& c : out) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return out;
}

enum class Group : int {
    Currency, Essences, Catalysts, Emotions, Omens, Runes, Augments, Jewels, Waystones, Tablets, Fragments, Logbooks,
    UncutGems, Gems, Relics, TrialKeys, Flasks, Charms, Rings, Amulets, Belts, Weapons, Armour, OffHands, Wombgifts,
    Quest, Other, Unknown, Count
};
inline constexpr int kGroupCount = static_cast<int>(Group::Count);
struct GroupInfo { const char* id; const char* label; };
inline constexpr std::array<GroupInfo, kGroupCount> kGroups{{
    {"currency", "Currency"}, {"essences", "Essences"}, {"catalysts", "Catalysts"}, {"emotions", "Distilled emotions"},
    {"omens", "Omens"}, {"runes", "Runes"}, {"augments", "Soul cores and other augments"}, {"jewels", "Jewels"},
    {"waystones", "Waystones"}, {"tablets", "Tablets"}, {"fragments", "Fragments and keys"}, {"logbooks", "Logbooks"},
    {"uncut_gems", "Uncut gems"}, {"gems", "Skill and support gems"}, {"relics", "Relics"}, {"trial_keys", "Trial coins and ultimatums"},
    {"flasks", "Flasks"}, {"charms", "Charms"}, {"rings", "Rings"}, {"amulets", "Amulets"}, {"belts", "Belts"},
    {"weapons", "Weapons"}, {"armour", "Armour"}, {"off_hands", "Shields, foci and quivers"}, {"wombgifts", "Wombgifts"},
    {"quest", "Quest items"}, {"other", "Other"}, {"unknown", "Unknown (newer than this plugin)"}}};
inline const char* groupLabel(Group g) { return kGroups[static_cast<size_t>(g)].label; }
inline uint64_t bit(Group g) { return 1ull << static_cast<int>(g); }

// `classId` is the game's ItemClasses Id ("" = not in the table), `leaf` the last part of the path.
inline Group groupOf(std::string_view classId, std::string_view path, std::string_view name) {
    const auto slash = path.rfind('/');
    const std::string leaf = lower(slash == std::string_view::npos ? path : path.substr(slash + 1));
    const std::string n = lower(name);
    auto has = [](const std::string& s, const char* part) { return s.find(part) != std::string::npos; };
    auto is = [&](std::initializer_list<const char*> ids) {
        return std::any_of(ids.begin(), ids.end(), [&](const char* id) { return classId == id; });
    };
    if (classId.empty()) return Group::Unknown;
    if (is({"StackableCurrency", "Currency", "SkillGemToken"})) {
        if (has(leaf, "essence")) return Group::Essences;
        if (has(leaf, "distilledemotion")) return Group::Emotions;
        // The table has no "catalyst" in its ids, so this one goes by the English name.
        if (has(leaf, "catalyst") || has(n, "catalyst")) return Group::Catalysts;
        return Group::Currency;
    }
    if (is({"SoulCore"})) return has(leaf, "rune") ? Group::Runes : Group::Augments;
    if (is({"Omen"})) return Group::Omens;
    if (is({"Jewel", "AbyssJewel"})) return Group::Jewels;
    if (is({"Map"})) return Group::Waystones;
    if (is({"TowerAugmentation"})) return Group::Tablets;
    if (is({"MapFragment", "AtlasCurrency", "MiscMapItem", "PinnacleKeyStackable", "VaultKey", "Breachstone"})) return Group::Fragments;
    if (is({"ExpeditionLogbook", "Expedition2Logbooks"})) return Group::Logbooks;
    if (is({"UncutSkillGemStackable", "UncutSupportGemStackable", "UncutReservationGemStackable"})) return Group::UncutGems;
    if (is({"Active Skill Gem", "Support Skill Gem"})) return Group::Gems;
    if (is({"Relic", "SanctumSpecialRelic", "SmallRelic", "MediumRelic", "LargeRelic"})) return Group::Relics;
    if (is({"UltimatumKey", "ItemisedSanctum"})) return Group::TrialKeys;
    if (is({"LifeFlask", "ManaFlask"})) return Group::Flasks;
    if (is({"UtilityFlask"})) return Group::Charms;
    if (is({"Ring"})) return Group::Rings;
    if (is({"Amulet"})) return Group::Amulets;
    if (is({"Belt"})) return Group::Belts;
    if (is({"Claw", "Dagger", "Wand", "One Hand Sword", "One Hand Axe", "One Hand Mace", "Bow", "Staff", "Two Hand Sword",
            "Two Hand Axe", "Two Hand Mace", "Sceptre", "Warstaff", "Spear", "Crossbow", "Flail", "Talisman", "TrapTool", "FishingRod"}))
        return Group::Weapons;
    if (is({"Helmet", "Body Armour", "Gloves", "Boots"})) return Group::Armour;
    if (is({"TowerShield", "Buckler", "Targe", "CrestShield", "Focus", "Quiver"})) return Group::OffHands;
    if (is({"BrequelFruit"})) return Group::Wombgifts;
    if (is({"QuestItem"})) return Group::Quest;
    return Group::Other;
}
// Currency and the like have no rarity of their own: the game reports 0 (Normal) for them.
inline bool groupHasRarity(Group g) {
    switch (g) {
        case Group::Jewels: case Group::Waystones: case Group::Tablets: case Group::Logbooks: case Group::Relics: case Group::Flasks:
        case Group::Charms: case Group::Rings: case Group::Amulets: case Group::Belts: case Group::Weapons: case Group::Armour:
        case Group::OffHands: case Group::Unknown: return true;
        default: return false;
    }
}

struct Item {
    uintptr_t address = 0;
    int x = 0, y = 0, w = 1, h = 1, stack = 0;
    std::string path, name, unique, classId, className, mods;   // mods: lower case, one per line
    Group group = Group::Unknown;
    int rarity = -1;       // 0 normal, 1 magic, 2 rare, 3 unique, -1 none or unknown
    int level = 0, tier = 0;
    bool identified = true, corrupted = false, mirrored = false, detailsRead = false;
    float price = -1;                                      // Chaos for one, -1 = no known price
    int affixes = 0, itemRarity = 0, effectiveness = 0;    // waystones: explicit modifiers and their totals in percent
    float value(bool wholeStack) const { return price < 0 ? -1.f : price * static_cast<float>(wholeStack ? std::max(1, stack) : 1); }
    bool sameAs(const Item& o) const { return address == o.address && x == o.x && y == o.y && path == o.path; }
};
// Fills class, group and waystone tier from path and name.
inline void classify(Item& i) {
    const auto* cls = QuickStashGame::FindItemClass(i.path);
    i.classId = cls ? QuickStashGame::ItemClassId(*cls) : "";
    i.className.clear();
    if (cls) {
        std::string line;
        QuickStashGame::AppendItemClass(line, *cls, 0);     // "\nItem Class: Jewels"
        if (auto at = line.find(": "); at != std::string::npos) i.className = line.substr(at + 2);
    }
    i.group = groupOf(i.classId, i.path, i.name);
    i.tier = 0;
    if (i.group == Group::Waystones) {
        const auto p = lower(i.path);
        if (auto at = p.rfind("tier"); at != std::string::npos) i.tier = std::clamp(atoi(p.c_str() + at + 4), 0, 99);
    }
}

enum class Action : int { NotSet, Tab, Keep, Affinity };
inline constexpr const char* kActions[] = {"not_set", "tab", "keep", "affinity"};

// The name decides. The position only tells tabs with the same name apart.
struct TabRef {
    std::string name;
    int index = -1;
    bool set() const { return !name.empty() || index >= 0; }
    bool operator==(const TabRef&) const = default;
};
struct Rule {
    std::string name = "New rule";
    bool enabled = true;
    uint64_t groups = 0;           // 0 = any
    std::string classHas, nameHas, modHas;   // "a|b" = either
    int rarities = 0;              // bit per rarity, 0 = any
    int levelMin = 0, levelMax = 0, tierMin = 0, tierMax = 0, stackMin = 0;   // 0 = no limit
    int identified = 0, corrupted = 0;       // 0 any, 1 yes, 2 no
    bool byPrice = false, wholeStack = true; // only items worth at least priceMin
    float priceMin = 3;                      // Chaos
    bool keepBest = false;                   // of the waystones this rule gets, the best one stays in the bag
    Action action = Action::NotSet;
    TabRef tab, overflow;
    bool operator==(const Rule&) const = default;
};

inline bool containsAny(const std::string& text, const std::string& wanted) {
    if (wanted.empty()) return true;
    const auto t = lower(text), w = lower(wanted);
    bool any = false;
    for (size_t from = 0; from <= w.size();) {
        auto to = w.find('|', from);
        if (to == std::string::npos) to = w.size();
        auto part = std::string_view(w).substr(from, to - from);
        while (!part.empty() && part.front() == ' ') part.remove_prefix(1);
        while (!part.empty() && part.back() == ' ') part.remove_suffix(1);
        if (!part.empty()) { any = true; if (t.find(part) != std::string::npos) return true; }
        from = to + 1;
    }
    return !any;
}
// A condition on something that could not be read never matches.
inline bool matches(const Rule& r, const Item& i) {
    if (r.groups && !(r.groups & bit(i.group))) return false;
    if (!containsAny(i.className + "\n" + i.classId, r.classHas)) return false;
    if (!containsAny(i.name + "\n" + i.unique, r.nameHas)) return false;
    if (r.rarities && (i.rarity < 0 || !(r.rarities & (1 << i.rarity)))) return false;
    if (!r.modHas.empty() && (!i.detailsRead || !containsAny(i.mods, r.modHas))) return false;
    if ((r.levelMin || r.levelMax) && (!i.detailsRead || i.level <= 0)) return false;
    if (r.levelMin && i.level < r.levelMin) return false;
    if (r.levelMax && i.level > r.levelMax) return false;
    if ((r.tierMin || r.tierMax) && i.tier <= 0) return false;
    if (r.tierMin && i.tier < r.tierMin) return false;
    if (r.tierMax && i.tier > r.tierMax) return false;
    if (r.stackMin && i.stack < r.stackMin) return false;
    if (r.byPrice && (i.price < 0 || i.value(r.wholeStack) < r.priceMin)) return false;
    if (r.identified && (!i.detailsRead || i.identified != (r.identified == 1))) return false;
    if (r.corrupted && (!i.detailsRead || i.corrupted != (r.corrupted == 1))) return false;
    return true;
}
// First enabled rule that matches and has a destination; -1 when there is none.
inline int decide(const std::vector<Rule>& rules, const Item& i) {
    if (i.group == Group::Quest) return -1;
    for (size_t n = 0; n < rules.size(); ++n)
        if (rules[n].enabled && rules[n].action != Action::NotSet && matches(rules[n], i)) return static_cast<int>(n);
    return -1;
}

struct Tab {
    int index = -1, active = -1;   // active: 1 selected, 0 not, -1 unknown
    bool onScreen = false;
    float x = 0, y = 0, w = 0, h = 0;
    std::string name;
};
// The tab a reference means now: -1 = no such tab, -2 = several with that name and none at the saved place.
inline int resolve(const TabRef& ref, const std::vector<Tab>& tabs) {
    int found = -1, count = 0;
    if (!ref.set()) return -1;
    for (auto& t : tabs) {
        if (t.name != ref.name) continue;
        if (t.index == ref.index) return t.index;
        found = t.index;
        ++count;
    }
    return count > 1 ? -2 : found;
}

struct Step { Item item; int rule = -1; int tab = -1; int overflow = -1; };   // tab -1: the game's affinity decides
enum class Fate { Moves, NoRule, Kept, BestWaystone, ProtectedCell, MissingTab };
struct Verdict { int rule = -1; Fate fate = Fate::NoRule; int tab = -1, overflow = -1; };
// Most modifiers, then item rarity, monster effectiveness and tier. Equal ones: the first in the bag.
// The game has no item quantity on waystones.
inline bool betterWaystone(const Item& a, const Item& b) {
    return std::tie(a.affixes, a.itemRarity, a.effectiveness, a.tier) > std::tie(b.affixes, b.itemRarity, b.effectiveness, b.tier);
}
// What happens to each item of the bag, in the order of the bag.
template <class Protected>
std::vector<Verdict> judge(const std::vector<Item>& bag, const std::vector<Rule>& rules, const std::vector<Tab>& tabs, Protected isProtected) {
    std::vector<Verdict> out(bag.size());
    std::vector<int> best(rules.size(), -1);
    for (size_t k = 0; k < bag.size(); ++k) {
        const auto& i = bag[k];
        auto& v = out[k];
        v.rule = decide(rules, i);
        if (v.rule >= 0) {
            const auto& r = rules[static_cast<size_t>(v.rule)];
            v.fate = r.action == Action::Keep ? Fate::Kept : Fate::Moves;
            if (r.action == Action::Tab) {
                v.tab = resolve(r.tab, tabs);
                v.overflow = resolve(r.overflow, tabs);
                if (v.tab < 0) v.fate = Fate::MissingTab;    // never guessed, never handed to a later rule
            }
            if (r.keepBest && i.group == Group::Waystones) {
                auto& b = best[static_cast<size_t>(v.rule)];
                if (!i.detailsRead) v.fate = Fate::Kept;     // it could be the best one
                else if (b < 0 || betterWaystone(i, bag[static_cast<size_t>(b)])) b = static_cast<int>(k);
            }
        }
        for (int dy = 0; dy < std::clamp(i.h, 1, 5); ++dy)
            for (int dx = 0; dx < std::clamp(i.w, 1, 12); ++dx) if (isProtected(i.x + dx, i.y + dy)) v.fate = Fate::ProtectedCell;
    }
    // A waystone in a protected cell takes part: when it is the best one, no second one stays.
    for (int b : best) if (b >= 0 && out[static_cast<size_t>(b)].fate != Fate::ProtectedCell) out[static_cast<size_t>(b)].fate = Fate::BestWaystone;
    return out;
}
struct Plan {
    std::vector<Step> steps;
    int noRule = 0, kept = 0, protectedCells = 0, missingTab = 0;
    float value = 0;        // Chaos, whole stacks of the items that move and have a known price
    int unpriced = 0;       // items that move and have none
};
template <class Protected>
Plan makePlan(const std::vector<Item>& bag, const std::vector<Rule>& rules, const std::vector<Tab>& tabs, Protected isProtected) {
    Plan p;
    const auto verdicts = judge(bag, rules, tabs, isProtected);
    for (size_t k = 0; k < bag.size(); ++k) switch (const auto& v = verdicts[k]; v.fate) {
        case Fate::Moves:
            p.steps.push_back({bag[k], v.rule, v.tab, v.overflow});
            if (bag[k].price < 0) ++p.unpriced; else p.value += bag[k].value(true);
            break;
        case Fate::NoRule: ++p.noRule; break;
        case Fate::Kept: case Fate::BestWaystone: ++p.kept; break;
        case Fate::ProtectedCell: ++p.protectedCells; break;
        case Fate::MissingTab: ++p.missingTab; break;
    }
    return p;
}

inline Rule unidentifiedRule() { Rule r; r.name = "Unidentified"; r.identified = 2; r.action = Action::Keep; return r; }
inline Rule sellRule() { Rule r; r.name = "For Sell"; r.byPrice = true; r.action = Action::Keep; return r; }
inline Rule mappingRule() {
    Rule r;
    r.name = "Waystones (Mapping)"; r.groups = bit(Group::Waystones); r.keepBest = true; r.action = Action::Affinity;
    return r;
}
// Rules of version 0.1.0 get the three special rules above them. Every rule and its tab stays as it was.
inline void addSpecialRules(std::vector<Rule>& rules) {
    auto mapping = mappingRule();
    size_t at = 0;
    for (size_t n = 0; n < rules.size(); ++n) {
        const auto& r = rules[n];
        if (!r.enabled || r.action == Action::NotSet || !(r.groups & bit(Group::Waystones))) continue;
        Rule plain;
        plain.name = r.name; plain.groups = bit(Group::Waystones); plain.action = r.action; plain.tab = r.tab; plain.overflow = r.overflow;
        if (r == plain) { mapping.action = r.action; mapping.tab = r.tab; mapping.overflow = r.overflow; break; }   // keeps going where they went
        at = n + 1;                                                    // a more specific waystone rule still comes first
    }
    rules.insert(rules.begin() + static_cast<std::ptrdiff_t>(at), mapping);
    rules.insert(rules.begin() + (at ? 0 : 1), sellRule());
    rules.insert(rules.begin(), unidentifiedRule());
}

// The special rules, then one rule per group without destination: choosing a tab switches a rule on.
inline std::vector<Rule> starterRules() {
    std::vector<Rule> out{unidentifiedRule(), mappingRule(), sellRule()};
    Rule keep;
    keep.name = "Scrolls of Wisdom"; keep.nameHas = "Scroll of Wisdom"; keep.action = Action::Keep;
    out.push_back(keep);
    for (int g = 0; g < kGroupCount; ++g) {
        const auto group = static_cast<Group>(g);
        if (group == Group::Quest || group == Group::Other || group == Group::Unknown || group == Group::Waystones) continue;
        Rule r;
        r.name = groupLabel(group);
        r.groups = bit(group);
        out.push_back(r);
    }
    Rule rest;
    rest.name = "Everything else";
    out.push_back(rest);
    return out;
}
}
