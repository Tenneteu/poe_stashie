// Simulated data only. Nothing here reads the game or sends input.
#include "poe_stashie.cpp"
#include "imgui/imgui_internal.h"
#include <iostream>
#include <set>
#define CHECK(x) if (!(x)) { std::cerr << "FAILED line " << __LINE__ << ": " << #x << std::endl; return 1; }

static Item item(const char* path, const char* name, int x, int y = 0, int stack = 1, int rarity = -1) {
    Item i;
    i.address = 1000 + x * 10 + y; i.path = path; i.name = name; i.x = x; i.y = y; i.stack = stack;
    classify(i);
    i.rarity = rarity; i.detailsRead = true; i.level = 80;
    return i;
}
// Paths of the generated class table, folder included.
static std::string pathOf(const char* leaf) {
    using namespace QuickStashGame::ItemClassData;
    for (auto& f : kFolders) for (size_t n = f.first; n < static_cast<size_t>(f.first) + f.count; ++n)
        if (std::string(kBases[n].leaf) == leaf) return std::string(f.path) + "/" + leaf;
    return {};
}

// A small stash: Ctrl+click moves an item from the bag into the open tab.
struct Sim {
    static inline uint64_t clock = 0;
    static inline std::set<int> keys;
    static inline POINT mouse{};
    static inline Reading state;
    static inline std::map<int, int> room;                 // free places per tab, missing = plenty
    static inline std::vector<std::pair<std::string, int>> moved;   // item, tab
    static inline int plainClicks = 0, tabClicks = 0, arrows = 0, dropClicks = 0;
    static inline bool tabsFrozen = false, shiftSeen = false;
    // The front window: `activate` takes effect after a moment without any window in front, as in Windows.
    static inline Front front = Front::Game;
    static inline uint64_t gameAt = 0;
    static inline int activations = 0, strayInput = 0;
    static inline bool activateWorks = true;
    static void activate(HWND) { ++activations; if (activateWorks) { front = Front::Nobody; gameAt = clock + 60; } }
    static uint64_t now() { return clock; }
    static bool down(int k) { return keys.count(k) != 0; }
    static bool alive(HWND) { return true; }
    static bool cursor(POINT& p) { p = mouse; return true; }
    static bool toScreen(HWND, POINT&) { return true; }
    static void move(POINT p) { mouse = p; }
    static void key(int vk, bool press) {
        if (press && front != Front::Game) ++strayInput;
        if (press) keys.insert(vk); else keys.erase(vk);
        if (press && (vk == VK_LEFT || vk == VK_RIGHT)) {
            ++arrows;
            if (!tabsFrozen) state.activeTab = std::clamp(state.activeTab + (vk == VK_LEFT ? -1 : 1), 0, static_cast<int>(state.tabs.size()) - 1);
        }
    }
    static void click(POINT p) {
        if (front != Front::Game) ++strayInput;
        for (auto& t : state.tabs) if (t.onScreen && p.x >= t.x && p.x < t.x + t.w && p.y >= t.y && p.y < t.y + t.h) {
            ++tabClicks;
            if (!tabsFrozen) state.activeTab = t.index;
            return;
        }
        if (!down(VK_CONTROL)) { ++plainClicks; return; }
        shiftSeen = shiftSeen || down(VK_SHIFT);
        if (dropClicks > 0) { --dropClicks; return; }
        const int x = static_cast<int>((p.x - state.gridX) / state.cell), y = static_cast<int>((p.y - state.gridY) / state.cell);
        for (auto it = state.bag.begin(); it != state.bag.end(); ++it) if (it->x == x && it->y == y) {
            if (room.count(state.activeTab) && room[state.activeTab]-- <= 0) return;
            moved.push_back({it->name, down(VK_SHIFT) ? state.activeTab : -1});
            state.bag.erase(it);
            return;
        }
    }
    static void reset() {
        clock = 5000; keys.clear(); mouse = {7, 9}; state = {}; room.clear(); moved.clear();
        plainClicks = tabClicks = arrows = dropClicks = 0; tabsFrozen = shiftSeen = false;
        front = Front::Game; gameAt = 0; activations = strayInput = 0; activateWorks = true;
        state.active = state.bagKnown = state.bagOpen = state.pricesLoaded = true;
        state.gridX = 1000; state.gridY = 500; state.cell = 50; state.stashStatus = 4; state.activeTab = 0; state.area = 1;
        const char* names[] = {"Dump", "Currency", "S3", "S4"};
        for (int i = 0; i < 4; ++i) { Tab t; t.index = i; t.name = names[i]; t.onScreen = i < 3; t.x = 100.f * i; t.y = 10; t.w = 80; t.h = 20; state.tabs.push_back(t); }
    }
    // Runs to the end. Readings lag behind the game like the real reader's.
    template <class F> static void run(Runner<Sim>& r, F each) {
        Around a; a.area = 1;
        ReadingPtr seen;
        uint64_t seq = 0, next = 0;
        for (int i = 0; i < 60000 && r.running(); ++i) {
            clock += 8;
            if (clock >= next) {
                // Like the real reader, which reads nothing while neither the game nor POEFixer is in front.
                auto s = front == Front::Game || front == Front::Poefixer ? std::make_shared<Reading>(state) : std::make_shared<Reading>();
                s->seq = ++seq; s->askedAt = clock - 45; s->at = clock;
                seen = s; next = clock + 64;
            }
            if (gameAt && clock >= gameAt) { front = Front::Game; gameAt = 0; }
            each(a);
            a.front = front;
            r.tick(seen, a);
        }
    }
    static void run(Runner<Sim>& r) { run(r, [](Around&) {}); }
};
static Rule to(Group g, const char* tab, int index, const char* overflow = nullptr, int overflowIndex = -1) {
    Rule r; r.name = groupLabel(g); r.groups = bit(g); r.action = Action::Tab; r.tab = {tab, index};
    if (overflow) r.overflow = {overflow, overflowIndex};
    return r;
}

static int ruleTests() {
    CHECK(!pathOf("jeweldex").empty());
    const auto jewel = item(pathOf("jeweldex").c_str(), "Emerald", 1, 0, 1, 2);
    CHECK(jewel.group == Group::Jewels && jewel.className == "Jewels");
    CHECK(item(pathOf("currencycorruptedessenceabyss").c_str(), "Essence of the Abyss", 1).group == Group::Essences);
    CHECK(item(pathOf("distilledemotion1").c_str(), "Diluted Liquid Ire", 1).group == Group::Emotions);
    CHECK(item(pathOf("currencyritualsplinter").c_str(), "Splinter", 1).group == Group::Currency);
    CHECK(item(pathOf("currencyritualsplinter").c_str(), "Esh's Catalyst", 1).group == Group::Catalysts);
    CHECK(item(pathOf("fourring1").c_str(), "Iron Ring", 1).group == Group::Rings);
    CHECK(item(pathOf("soulcorechaos").c_str(), "Soul Core", 1).group == Group::Augments);
    CHECK(item("Metadata/Items/New/NewThing", "New", 1).group == Group::Unknown);
    const auto way = item(pathOf("mapkeytier15").c_str(), "Waystone (Tier 15)", 1);
    CHECK(way.group == Group::Waystones && way.tier == 15);
    // Every class of the table has a group, and only real quest items are "Quest".
    for (auto& c : QuickStashGame::ItemClassData::kClasses) CHECK(groupOf(c.id, "a/b", "") != Group::Unknown);

    std::vector<Rule> rules{to(Group::Jewels, "Uniques", 5), to(Group::Jewels, "S3", 2)};
    rules[0].rarities = 1 << 3;
    CHECK(decide(rules, jewel) == 1);
    auto unique = jewel; unique.rarity = 3; CHECK(decide(rules, unique) == 0);
    auto unread = jewel; unread.rarity = -1; unread.detailsRead = false; CHECK(decide(rules, unread) == 1);
    rules[1].levelMin = 81; CHECK(decide(rules, jewel) == -1); rules[1].levelMin = 80; CHECK(decide(rules, jewel) == 1);
    CHECK(decide(rules, unread) == -1);
    rules[1].levelMin = 0; rules[1].nameHas = "ruby | EMERALD"; CHECK(decide(rules, jewel) == 1);
    rules[1].nameHas = "ruby"; CHECK(decide(rules, jewel) == -1); rules[1].nameHas = " | "; CHECK(decide(rules, jewel) == 1);
    rules[1].classHas = "Ring"; CHECK(decide(rules, jewel) == -1); rules[1].classHas = "jewel"; CHECK(decide(rules, jewel) == 1);
    rules[1].corrupted = 1; CHECK(decide(rules, jewel) == -1); rules[1].corrupted = 2; CHECK(decide(rules, jewel) == 1);
    rules[1].enabled = false; CHECK(decide(rules, jewel) == -1);
    Rule all; all.action = Action::Keep;
    CHECK(decide({all}, item("Metadata/Items/New/NewThing", "New", 1)) == 0);
    auto quest = jewel; quest.group = Group::Quest; CHECK(decide({all}, quest) == -1);
    CHECK(decide(starterRules(), jewel) == -1);            // nothing moves before a tab is chosen
    CHECK(decide(starterRules(), item(pathOf("currencyritualsplinter").c_str(), "Scroll of Wisdom", 1)) == 3);

    std::vector<Tab> tabs(4);
    const char* names[] = {"A", "S3", "S3", "B"};
    for (int i = 0; i < 4; ++i) { tabs[i].index = i; tabs[i].name = names[i]; }
    CHECK(resolve({"B", 0}, tabs) == 3);                   // moved tab: the name decides
    CHECK(resolve({"S3", 2}, tabs) == 2 && resolve({"S3", 3}, tabs) == -2 && resolve({"C", 1}, tabs) == -1 && resolve({}, tabs) == -1);
    // A missing tab keeps the item in the bag, it does not fall through to the next rule.
    auto catchAll = to(Group::Jewels, "A", 0);
    auto plan = makePlan({jewel}, {to(Group::Jewels, "Gone", 9), catchAll}, tabs, [](int, int) { return false; });
    CHECK(plan.steps.empty() && plan.missingTab == 1);
    auto big = jewel; big.w = 2;
    plan = makePlan({big}, {catchAll}, tabs, [](int x, int) { return x == 2; });
    CHECK(plan.steps.empty() && plan.protectedCells == 1);
    std::cout << "PASS - classes, groups, rules and tab names\n";
    return 0;
}

static int specialRuleTests() {
    const auto none = [](int, int) { return false; };
    const auto currency = [](const char* name, int x, float price, int stack = 1) {
        auto i = item(pathOf("currencyritualsplinter").c_str(), name, x, 0, stack); i.price = price; return i;
    };
    const auto waystone = [](int x, int affixes, int rarity, int effectiveness, int tier = 15) {
        auto i = item(pathOf(("mapkeytier" + std::to_string(tier)).c_str()).c_str(), "Waystone", x, 0, 1, 2);
        i.affixes = affixes; i.itemRarity = rarity; i.effectiveness = effectiveness; return i;
    };
    std::vector<Tab> tabs(1); tabs[0].index = 0; tabs[0].name = "S3";
    // The first fitting rule from the top decides, and "Keep in bag" ends the search.
    auto jewel = item(pathOf("jeweldex").c_str(), "Emerald", 1, 0, 1, 2);
    auto hidden = jewel; hidden.identified = false;
    std::vector<Rule> rules{unidentifiedRule(), to(Group::Jewels, "S3", 0)};
    CHECK(decide(rules, hidden) == 0 && makePlan({hidden}, rules, tabs, none).kept == 1);
    CHECK(decide(rules, jewel) == 1 && makePlan({jewel}, rules, tabs, none).steps.size() == 1);
    std::swap(rules[0], rules[1]);
    CHECK(decide(rules, hidden) == 0 && makePlan({hidden}, rules, tabs, none).steps.size() == 1);

    // For Sell: 3 Chaos by default, the whole stack counts, no known price never fits.
    rules = {sellRule(), to(Group::Currency, "S3", 0)};
    CHECK(decide(rules, currency("Omen", 1, 120)) == 0 && decide(rules, currency("Exactly", 1, 3)) == 0);
    CHECK(decide(rules, currency("Cheap", 1, 2.9f)) == 1 && decide(rules, currency("Unknown", 1, -1, 5000)) == 1);
    CHECK(decide(rules, currency("Stack", 1, .5f, 6)) == 0 && decide(rules, currency("Stack", 1, .5f, 5)) == 1);
    rules[0].wholeStack = false; CHECK(decide(rules, currency("Stack", 1, .5f, 6)) == 1);
    rules[0].priceMin = 0; CHECK(decide(rules, currency("Unknown", 1, -1)) == 1);

    // The button's total: only what moves, whole stacks even when the rule looks at one piece, "+" for unknown prices.
    rules[0].priceMin = 100;
    auto sum = makePlan({currency("A", 1, .5f, 6), currency("B", 2, 20), currency("Kept", 3, 120)}, rules, tabs, none);
    CHECK(sum.steps.size() == 2 && sum.value == 23 && buttonCount(sum) == "2   23c" && unpricedHint(sum).empty());
    sum = makePlan({currency("A", 1, .5f, 6), currency("?", 2, -1, 9)}, rules, tabs, none);
    CHECK(buttonCount(sum) == "2   3.0c+" && unpricedHint(sum) == "1 item has no known price");
    CHECK(buttonCount(makePlan({currency("?", 2, -1)}, rules, tabs, none)) == "1" && buttonCount(Plan{}) == "0");

    // Waystones: exactly the best one stays.
    auto stays = [&](const std::vector<Item>& bag, auto isProtected) {
        std::string out;
        for (auto& v : judge(bag, {mappingRule()}, tabs, isProtected)) out += v.fate == Fate::BestWaystone ? 'B' : v.fate == Fate::Moves ? '.' : v.fate == Fate::Kept ? 'K' : 'P';
        return out;
    };
    CHECK(stays({waystone(1, 4, 90, 90), waystone(2, 6, 0, 0, 1), waystone(3, 5, 99, 99)}, none) == ".B.");
    CHECK(stays({waystone(1, 6, 20, 90), waystone(2, 6, 30, 0), waystone(3, 6, 29, 99)}, none) == ".B.");
    CHECK(stays({waystone(1, 6, 30, 10), waystone(2, 6, 30, 11)}, none) == ".B");
    CHECK(stays({waystone(1, 6, 30, 10), waystone(2, 6, 30, 10)}, none) == "B.");
    CHECK(stays({waystone(1, 0, 0, 0)}, none) == "B");
    auto unread = waystone(3, 0, 0, 0); unread.detailsRead = false;
    CHECK(stays({waystone(1, 6, 0, 0), waystone(2, 5, 0, 0), unread}, none) == "B.K");
    CHECK(stays({waystone(0, 6, 0, 0), waystone(1, 5, 0, 0)}, [](int x, int) { return x == 0; }) == "P.");
    CHECK(stays({waystone(0, 5, 0, 0), waystone(1, 6, 0, 0), waystone(2, 4, 0, 0)}, [](int x, int) { return x == 0; }) == "PB.");
    // An unidentified waystone is kept by its own rule and does not compete. New installs start this way.
    auto closed = waystone(1, 6, 0, 0); closed.identified = false;
    const auto plan = makePlan({closed, waystone(2, 3, 0, 0), waystone(3, 2, 0, 0)}, starterRules(), tabs, none);
    CHECK(plan.kept == 2 && plan.steps.size() == 1 && plan.steps[0].item.x == 3 && plan.steps[0].tab == -1);
    std::cout << "PASS - rule order, Unidentified, For Sell and Waystones (Mapping)\n";
    return 0;
}

// A settings file as 0.1.0 wrote it.
static std::string oldFile(const std::vector<Rule>& rules, int offsetX) {
    Options o; o.rules = rules; o.offsetX = offsetX;
    auto j = toJson(o);
    j.erase("settings_version");
    for (auto& r : j["rules"]) for (auto key : {"by_price", "price_min_chaos", "price_whole_stack", "keep_best_waystone"}) r.erase(key);
    return j.dump();
}
static int updateTests() {
    auto names = [](const Options& o) { std::string s; for (auto& r : o.rules) s += r.name + ","; return s; };
    Rule scroll; scroll.name = "Scrolls"; scroll.nameHas = "Scroll"; scroll.action = Action::Keep;
    const auto jewels = to(Group::Jewels, "S3", 2, "S4", 3);
    auto maps = to(Group::Waystones, "Maps", 1);
    {
        Options o; CHECK(fromJson(oldFile({scroll, jewels, maps}, 130), o));
        CHECK(names(o) == "Unidentified,Waystones (Mapping),For Sell,Scrolls,Jewels,Waystones," && o.offsetX == 0);
        CHECK(o.rules[3] == scroll && o.rules[4] == jewels && o.rules[5] == maps);
        CHECK(o.rules[1].keepBest && o.rules[1].action == Action::Tab && o.rules[1].tab == maps.tab);   // the chosen tab survives
        Options again; CHECK(fromJson(toJson(o).dump(), again) && again == o);                         // only once
        o.rules.erase(o.rules.begin()); CHECK(fromJson(toJson(o).dump(), again) && again == o);         // a deleted rule stays deleted
    }
    {   // A more specific waystone rule stays in front, and a moved button stays where it is.
        auto high = to(Group::Waystones, "High", 4); high.name = "High"; high.tierMin = 15;
        Options o; CHECK(fromJson(oldFile({high, jewels}, 90), o));
        CHECK(names(o) == "Unidentified,For Sell,High,Waystones (Mapping),Jewels," && o.offsetX == 90);
        CHECK(o.rules[3].action == Action::Affinity);
    }
    std::cout << "PASS - update from 0.1.0 keeps rules, tabs and a moved button\n";
    return 0;
}

static int settingsTests() {
    auto dir = std::filesystem::current_path() / L"settings-t\u00e4st";
    Settings a;
    a.opt.rules = {to(Group::Jewels, "S3 \xC3\xA4", 2, "S4", 3)};
    a.opt.rules[0].rarities = 12; a.opt.rules[0].modHas = "life"; a.opt.rules[0].levelMin = 70;
    a.opt.runKey = VK_F3; a.opt.knownTabs = {"Dump", "S3 \xC3\xA4"}; a.opt.keepCells[4][11] = true;
    CHECK(a.save(dir));
    Settings b; b.load(dir);
    CHECK(b.error.empty() && b.opt == a.opt);
    { std::ofstream(Settings::file(dir)) << "{ broken"; }
    b.load(dir); CHECK(!b.error.empty() && !b.save(dir));  // rules are never overwritten by defaults
    Options o;
    CHECK(fromJson(R"({"settings_version":2,"click_delay_ms":-5,"run_key":"x","rules":[{"groups":["future"],"action":"tab"},{"groups":["jewels"],"action":"nonsense"}]})", o));
    CHECK(o.clickDelay == 10 && o.runKey == 0 && !o.rules[0].enabled && o.rules[1].action == Action::NotSet);
    CHECK(fromJson("{}", o) && !fromJson("[]", o));
    std::cout << "PASS - settings and damaged files\n";
    return 0;
}

static int runTests() {
    const auto jewelPath = pathOf("jeweldex"), currencyPath = pathOf("currencyritualsplinter"), ringPath = pathOf("fourring1");
    Options o;
    o.rules = {to(Group::Jewels, "S3", 2, "S4", 3), to(Group::Currency, "Currency", 1)};
    auto fill = [&] {
        Sim::reset();
        for (int x = 1; x <= 3; ++x) Sim::state.bag.push_back(item(jewelPath.c_str(), "Emerald", x));
        Sim::state.bag.push_back(item(currencyPath.c_str(), "Splinter", 4, 0, 10));
        Sim::state.bag.push_back(item(ringPath.c_str(), "Ring", 5));
        Sim::state.bag.push_back(item(jewelPath.c_str(), "Protected", 0));
    };
    auto count = [](int tab) { return std::count_if(Sim::moved.begin(), Sim::moved.end(), [&](auto& m) { return m.second == tab; }); };
    {
        fill(); Runner<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr).empty() && r.total() == 4);
        Sim::run(r);
        CHECK(!r.running() && r.result().stopped.empty() && r.done() == 4 && r.result().notes.empty());
        CHECK(count(2) == 3 && count(1) == 1 && Sim::state.bag.size() == 2);      // ring and protected item stay
        CHECK(Sim::state.activeTab == 0 && Sim::keys.empty() && Sim::plainClicks == 0 && Sim::mouse.x == 7);
        CHECK(Sim::arrows == 0 && Sim::tabClicks == 3);
    }
    {   // A tab out of view is reached with the arrow keys.
        fill(); auto p = o; p.rules[0].tab = {"S4", 3}; p.rules[0].overflow = {}; p.returnToTab = false; Runner<Sim> r;
        CHECK(r.start(Sim::state, p, nullptr).empty()); Sim::run(r);
        CHECK(r.done() == 4 && count(3) == 3 && Sim::arrows > 0 && Sim::state.activeTab == 3 && Sim::keys.empty());
    }
    {   // Full tab: one fits, the rest goes to the overflow tab.
        fill(); Sim::room[2] = 1; Runner<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr).empty()); Sim::run(r);
        CHECK(r.done() == 4 && count(2) == 1 && count(3) == 2);
    }
    {   // Both full: the items stay and the run says so.
        fill(); Sim::room[2] = 0; Sim::room[3] = 0; Runner<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr).empty()); Sim::run(r);
        CHECK(r.done() == 1 && r.result().notes.size() == 1 && r.result().stopped.empty() && Sim::keys.empty());
    }
    {   // Lost clicks are repeated.
        fill(); Sim::dropClicks = 2; Runner<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr).empty()); Sim::run(r);
        CHECK(r.done() == 4 && count(2) == 3);
    }
    {   // Tabs that do not react: nothing is clicked into the wrong tab.
        fill(); Sim::tabsFrozen = true; Runner<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr).empty()); Sim::run(r);
        CHECK(!r.running() && r.done() == 0 && Sim::moved.empty() && r.result().notes.size() == 2 && Sim::keys.empty());
    }
    {   // Unknown open tab: stop before the first item.
        fill(); Sim::state.activeTab = -1; Runner<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr).empty()); Sim::run(r);
        CHECK(Sim::moved.empty() && !r.result().stopped.empty() && Sim::keys.empty());
    }
    {   // Cell by cell, whatever order the bag is listed in, and one tab after the other. A lost click comes last.
        for (int lost = 0; lost < 2; ++lost) {
            fill(); Sim::state.bag.clear(); Sim::dropClicks = lost;
            const int cells[][2] = {{9, 4}, {1, 2}, {5, 0}, {1, 0}, {9, 1}, {5, 3}, {1, 4}};
            for (auto& c : cells) Sim::state.bag.push_back(item(jewelPath.c_str(), (std::to_string(c[0]) + std::to_string(c[1]) + " ").c_str(), c[0], c[1]));
            for (int y : {3, 1}) Sim::state.bag.push_back(item(currencyPath.c_str(), ("c" + std::to_string(y) + " ").c_str(), 3, y));
            Runner<Sim> r; CHECK(r.start(Sim::state, o, nullptr).empty()); Sim::run(r);
            std::string order; for (auto& m : Sim::moved) order += m.first;
            CHECK(order == (lost ? "c3 c1 10 12 14 50 53 91 94 " : "c1 c3 10 12 14 50 53 91 94 "));
        }
    }
    {   // Affinity: plain Ctrl+click, no tab switch.
        fill(); auto p = o; for (auto& x : p.rules) x.action = Action::Affinity; Runner<Sim> r;
        CHECK(r.start(Sim::state, p, nullptr).empty()); Sim::run(r);
        CHECK(r.done() == 4 && !Sim::shiftSeen && Sim::tabClicks == 0 && count(-1) == 4);
    }
    // Every stop releases the keys at once.
    for (int kind = 0; kind < 9; ++kind) {
        fill(); Runner<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr).empty());
        Sim::run(r, [&](Around& a) {
            if (Sim::moved.empty() || !r.running()) return;
            switch (kind) {
                case 0: Sim::front = Front::Other; break;     case 1: a.menuOpen = true; break;
                case 2: a.hostAutomation = true; break;  case 3: a.stopPressed = true; break;
                case 4: a.area = 2; break;               case 5: Sim::keys.insert(VK_RBUTTON); break;
                case 6: Sim::state.bagOpen = false; break; case 7: Sim::state.stashStatus = -1; break;
                case 8: Sim::state.cursorItems = 1; break;
            }
        });
        Sim::keys.erase(VK_RBUTTON);
        CHECK(!r.running() && !r.result().stopped.empty() && Sim::keys.empty() && Sim::moved.size() < 4);
    }
    {   // The click on Transfer left POEFixer's overlay in front: the game comes first, then the input.
        fill(); Sim::front = Front::Poefixer; Runner<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr).empty()); Sim::run(r);
        CHECK(r.done() == 4 && r.result().stopped.empty() && Sim::activations == 1 && Sim::strayInput == 0 && Sim::plainClicks == 0);
    }
    {   // The game cannot be brought to the front: nothing is clicked.
        fill(); Sim::front = Front::Poefixer; Sim::activateWorks = false; Runner<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr).empty()); Sim::run(r);
        CHECK(!r.running() && !r.result().stopped.empty() && Sim::moved.empty() && Sim::strayInput == 0 && Sim::keys.empty());
    }
    // A short change of the front window at any moment only pauses the run. A program that stays in front ends it.
    for (auto who : {Front::Nobody, Front::Poefixer, Front::Other}) for (int at = 1; at < 140; at += 3) {
        fill(); Runner<Sim> r; int n = 0;
        CHECK(r.start(Sim::state, o, nullptr).empty());
        Sim::run(r, [&](Around&) { if (++n == at) { Sim::front = who; Sim::gameAt = Sim::clock + 200; } });
        CHECK(r.done() == 4 && r.result().stopped.empty() && Sim::strayInput == 0 && Sim::plainClicks == 0 && Sim::keys.empty());
    }
    {
        fill(); Sim::front = Front::Other; Runner<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr).empty()); Sim::run(r);
        CHECK(!r.running() && Sim::activations == 0 && Sim::moved.empty() && Sim::strayInput == 0 && r.result().stopped == "another program is in front");
    }
    {   // The player lets go of Ctrl in between: never a plain click.
        fill(); Runner<Sim> r; int n = 0;
        CHECK(r.start(Sim::state, o, nullptr).empty());
        Sim::run(r, [&](Around&) { if (++n % 40 == 0) Sim::keys.erase(VK_CONTROL); });
        CHECK(Sim::plainClicks == 0 && r.done() == 4);
    }
    {   // Refused starts.
        Runner<Sim> r;
        fill(); Sim::state.stashStatus = -1; CHECK(!r.start(Sim::state, o, nullptr).empty());
        fill(); Sim::state.bagOpen = false; CHECK(!r.start(Sim::state, o, nullptr).empty());
        fill(); Sim::state.cursorItems = 1; CHECK(!r.start(Sim::state, o, nullptr).empty());
        fill(); CHECK(!r.start(Sim::state, Options{}, nullptr).empty() && !r.running());
        auto p = o; for (auto& x : p.rules) x.tab = {"Gone", 8};
        fill(); CHECK(r.start(Sim::state, p, nullptr).find("not found") != std::string::npos);
    }
    std::cout << "PASS - tab switching, full tabs, overflow, lost clicks and every stop\n";
    return 0;
}

namespace mock {
std::atomic<int> foreground{1}, menu{0}, stash{1}, crash{0}, scans{0};
int wantsInput = 0;
std::atomic<int> priceState{1}, lookups{0};
std::string jewel, ring, way, currency;
void (*frame)(void*) = nullptr;
void* frameData = nullptr;
HostAbi host(void* imgui) {
    HostAbi h{};
    h.size_bytes = sizeof(h); h.version = PLUGIN_SDK_VERSION; h.imgui_context = imgui;
    h.game.is_in_game = [] { return 1; };
    h.game.is_foreground = [] { return foreground.load(); };
    h.game.is_menu_visible = [] { return menu.load(); };
    h.log.log = [](const char*, const char*) {};
    h.memory.read_string = [](uintptr_t p, char* b, size_t n) -> size_t {
        auto s = reinterpret_cast<const char*>(p);
        if (b && n > strlen(s)) strcpy_s(b, n, s);
        return strlen(s) + 1;
    };
    h.events.subscribe = [](PsdkEventKind, PsdkEventCallbackFn cb, void* u) -> uint64_t { frame = cb; frameData = u; return 1; };
    h.events.unsubscribe = [](uint64_t) { frame = nullptr; };
    h.overlay.set_wants_overlay_input = [](void*, int32_t on) { wantsInput = on; };
    h.inventory.scan = [](int32_t) { ++scans; if (crash) *reinterpret_cast<volatile int*>(8) = 1; };
    h.inventory.get_name = [](int32_t) { return "MainInventory1"; };
    h.inventory.enumerate = [](PsdkInventoryVisitorFn cb, void* u) {
        InventoryAbi i{}; i.inventory_id = 1; i.total_boxes_x = 12; i.total_boxes_y = 5; i.grid_valid = 1;
        i.grid_screen_x = 600; i.grid_screen_y = 400; i.cell_size = 50;
        cb(&i, u);
    };
    h.inventory.enumerate_items = [](int32_t, PsdkInventoryItemVisitorFn cb, void* u) {
        auto add = [&](const std::string& path, const char* name, int x) {
            InventoryItemAbi i{}; i.address = 100 + x; i.slot_x = x; i.width = i.height = 1; i.stack_count = 1;
            i.path_addr = reinterpret_cast<uintptr_t>(path.c_str()); i.base_type_name_addr = reinterpret_cast<uintptr_t>(name);
            cb(&i, u);
        };
        add(jewel, "Emerald", 1); add(jewel, "Sapphire", 2); add(ring, "Iron Ring", 3); add(jewel, "Protected", 0); add(way, "Waystone", 4);
        add(currency, "Splinter", 5);
    };
    // Currency answers "not identified" here, and must still not count as unidentified.
    h.inventory.read_item_mods_summary = [](uintptr_t a, ItemModsSummaryAbi* s) -> int32_t {
        *s = {}; s->rarity = a == 105 ? 0 : 2; s->item_level = 82; s->is_identified = a != 102 && a != 105; s->valid = 1; return 1;
    };
    h.inventory.enumerate_item_mods_by_entity = [](uintptr_t a, auto cb, void* u) {
        ModAbi m{}; if (a == 104) for (int i = 0; i < 6; ++i) cb(&m, PSDK_MOD_KIND_EXPLICIT, u);
    };
    h.read_item_aggregated_stats = [](uintptr_t, int32_t* out, int32_t) -> int32_t { const int v[] = {8103, 45, 8106, 12, 5, 1}; std::copy(v, v + 6, out); return 3; };
    h.prices.get_status = [](PriceStatusAbi* s) { *s = {}; s->loaded = priceState; };
    // The ring is a rare whose base carries a unique's price, the splinter is worth 120 Chaos.
    h.lookup_price_by_item = [](uintptr_t a, PriceResultAbi* r, char* name, int32_t n) -> int32_t {
        ++lookups; *r = {}; strcpy_s(name, n, "x");
        if (a != 103 && a != 105) return 0;
        r->found = 1; r->chaos = 120; strcpy_s(r->category, a == 103 ? "accessory" : "ritual"); return 1;
    };
    h.enumerate_stash_tabs = [](int32_t domain, PsdkStashTabVisitorFn cb, void* u, StashTabAbi* toggle) -> int32_t {
        *toggle = {}; toggle->name = "";
        if (domain != PSDK_STASH_DOMAIN_OWN || !stash) return -1;
        const char* names[] = {"Dump", "S3"};
        for (int i = 0; i < 2; ++i) { StashTabAbi t{}; t.index = i; t.is_active = i == 0; t.on_screen = 1; t.x = 100.f * i; t.w = 80; t.h = 20; t.name = names[i]; cb(&t, u); }
        return 2;
    };
    return h;
}
}

static int pluginTests() {
    using namespace mock;
    jewel = pathOf("jeweldex"); ring = pathOf("fourring1"); way = pathOf("mapkeytier15"); currency = pathOf("currencyritualsplinter");
    auto dir = std::filesystem::current_path() / L"plugin-t\u00e4st";
    std::filesystem::remove_all(dir);          // nothing left from an earlier run
    std::filesystem::create_directories(dir);
    auto* imgui = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.DisplaySize = {1920, 1080}; io.IniFilename = nullptr; io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    static HostAbi h = host(imgui);
    {
        Stashie p;
        PluginSDK_AttachHost(&p, &h, reinterpret_cast<const char*>(dir.u8string().c_str()));
        p.OnEnable(true);
        CHECK(p.enabled && frame);
        int shapes = 0, front = 0;
        auto draw = [&](bool page) {
            ImGui::NewFrame();
            p.DrawUI();
            front = ImGui::GetForegroundDrawList()->VtxBuffer.Size;
            shapes = front + ImGui::GetBackgroundDrawList()->VtxBuffer.Size;
            if (page) { ImGui::SetNextWindowSize({900, 900}); ImGui::Begin("host"); p.DrawSettings(); ImGui::End(); }
            ImGui::Render();
            frame(frameData);
        };
        auto until = [&](auto done) { for (int i = 0; i < 300 && !done(); ++i) { draw(i % 2 == 0); Sleep(10); } return done(); };
        CHECK(until([&] { auto s = p.reader.latest(); return s && s->bagOpen && s->bag.size() == 6 && s->activeTab == 0; }));
        { auto s = p.reader.latest(); CHECK(s->bag[0].group == Group::Jewels && s->bag[0].rarity == 2 && s->bag[0].level == 82);
          CHECK(s->bag[0].identified && !s->bag[1].identified && s->bag[5].identified);
          CHECK(s->bag[2].price < 0 && s->bag[0].price < 0 && s->bag[5].price == 120 && s->pricesLoaded);
          CHECK(s->bag[4].affixes == 6 && s->bag[4].itemRarity == 45 && s->bag[4].effectiveness == 12); }
        draw(false);
        {   // By default the button starts at the left edge of the bag, above it.
            auto* w = ImGui::FindWindowByName("##poe_stashieButton");
            CHECK(w && w->Pos.x == 600 && w->Pos.y + w->Size.y < 400 && w->Pos.y > 340);
        }
        priceState = 0; CHECK(until([&] { return p.reader.latest()->bag[5].price < 0; }));
        priceState = 1; CHECK(until([&] { auto s = p.reader.latest(); return s && s->bag.size() == 6 && s->bag[5].price == 120; }));
        { const int n = lookups; Sleep(500); CHECK(lookups == n); }      // prices are not asked for on every reading
        CHECK(until([&] { return p.settings.opt.knownTabs == std::vector<std::string>{"Dump", "S3"}; }));
        p.settings.opt.rules = {to(Group::Jewels, "S3", 1)};
        p.settings.opt.previewOnly = true;                 // the tests never send input
        p.trigger(); draw(false);
        CHECK(!p.runner.running() && shapes > 0 && p.dumpNote.starts_with("Written"));
        std::filesystem::path file;
        for (auto& e : std::filesystem::directory_iterator(dir / "dumps")) file = e.path();
        std::ifstream in(file, std::ios::binary);
        auto j = json::parse(in, nullptr, false);
        CHECK(j.is_object() && j["reading"]["bag"].size() == 6 && j["reading"]["bag"][5]["price_chaos"] == 120 && j["reading"]["tabs"][1]["name"] == "S3" && j["reading"]["bag"][0]["rule"] == "Jewels");
        p.previewUntil = p.messageUntil = 0; draw(true); CHECK(shapes == 0);
        p.settings.opt.showTargets = true; draw(false); CHECK(front > 0);
        menu = 1; draw(false); CHECK(shapes > 0 && front == 0); menu = 0;    // never over the menu
        foreground = 0; draw(false); CHECK(shapes == 0); foreground = 1;
        stash = 0; CHECK(until([&] { return !p.reader.latest()->stashOpen() && shapes == 0; })); stash = 1;
        crash = 1; CHECK(until([&] { return p.reader.faults() > 0; })); crash = 0;
        CHECK(std::filesystem::exists(Settings::file(dir)));
        p.OnDisable();
        CHECK(!p.reader.running() && !frame && wantsInput == 0);
        const int before = scans; Sleep(150); CHECK(scans == before);
        p.OnEnable(true); CHECK(p.settings.opt.previewOnly && p.settings.opt.rules.size() == 1);
    }   // unloading while enabled must stop the thread
    ImGui::DestroyContext(imgui);

    Stashie old; HostAbi oldHost = h; oldHost.size_bytes = 16;
    PluginSDK_AttachHost(&old, &oldHost, ""); old.OnEnable(true); old.DrawUI(); old.DrawSettings(); old.OnDisable();
    CHECK(!old.reader.running());

    auto dll = LoadLibraryW(L"poe_stashie.dll");
    CHECK(dll);
    for (auto name : {"CreatePlugin", "DestroyPlugin", "PluginSDK_AttachHost", "PluginSDK_BindImGui", "PluginSDK_GetInfo"}) CHECK(GetProcAddress(dll, name));
    auto info = reinterpret_cast<const PluginInfoAbi* (*)()>(GetProcAddress(dll, "PluginSDK_GetInfo"))();
    CHECK(std::string(info->id) == "poe_stashie" && std::string(info->version) == "0.2.4");
    auto made = reinterpret_cast<Plugin* (*)()>(GetProcAddress(dll, "CreatePlugin"))();
    CHECK(made && std::string(made->GetName()) == "poe_stashie");
    reinterpret_cast<void (*)(Plugin*)>(GetProcAddress(dll, "DestroyPlugin"))(made);
    FreeLibrary(dll);
    std::cout << "PASS - reading, drawing, preview, dump file, disable, older host and DLL exports\n";
    return 0;
}
int main() { return ruleTests() || specialRuleTests() || updateTests() || settingsTests() || runTests() || pluginTests(); }
