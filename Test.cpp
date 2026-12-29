// Simulated data only. Nothing here reads the game or sends input.
#include "poe_stashie.cpp"
#include "imgui/imgui_internal.h"
#include <iostream>
#include <optional>
#include <set>
#define CHECK_VOID(x) if (!(x)) { std::cerr << "FAILED line " << __LINE__ << ": " << #x << std::endl; exit(1); }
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
    // The open stash tab and its search box.
    static inline int perClick = 0;                        // most pieces one click takes, 0 = the whole stack
    static inline bool boxFocused = false, allSelected = false, clearWorks = true, typeWorks = true;
    static inline std::string clip = "mine";
    static inline int swaps = 0;
    static void type(const std::wstring& t) {
        if (front != Front::Game) ++strayInput;
        if (boxFocused && typeWorks) for (wchar_t c : t) state.stash.text += static_cast<char>(c);
    }
    // Orbs: a right-click takes one in hand, a left-click on a waystone uses it.
    static inline std::string inHand;
    static inline int orbDelay = 0, rightClicks = 0;
    static inline bool rightWorks = true, orbWorks = true;
    static inline std::vector<std::string> usedOrbs;
    static inline std::optional<Item> onCursor;
    static inline std::vector<std::pair<uint64_t, Item>> later;      // the bag shows a change only after a moment
    static void rightClick(POINT p) {
        mouse = p;
        if (front != Front::Game) ++strayInput;
        ++rightClicks;
        if (rightWorks) for (auto& i : state.stash.items) if (i.box.has(static_cast<float>(p.x), static_cast<float>(p.y))) { inHand = i.item.path; state.cursorItems = 1; }
    }
    static void juice(Item& i) {
        for (auto it = state.stash.items.begin(); it != state.stash.items.end(); ++it) if (it->item.path == inHand) { usedOrbs.push_back(it->item.name); if (--it->item.stack < 1) state.stash.items.erase(it); break; }
        inHand.clear(); state.cursorItems = 0;
        if (!orbWorks) return;
        Item half = i, whole = i;
        whole.rarity = usedOrbs.back() == "T" ? 1 : usedOrbs.back() == "R" ? 2 : i.rarity;
        ++whole.affixes; whole.mods += "mod" + std::to_string(whole.affixes) + "\n";
        half.rarity = whole.rarity;                                  // first the rarity, a little later the modifier
        later.push_back({clock + orbDelay, half}); later.push_back({clock + orbDelay + 50, whole});
    }
    static void settleOrbs() {
        while (!later.empty() && later.front().first <= clock) { for (auto& i : state.bag) if (i.x == later.front().second.x && i.y == later.front().second.y) i = later.front().second; later.erase(later.begin()); }
    }
    static bool swapClipboard(std::wstring& t) { ++swaps; std::string n; for (wchar_t c : t) n += static_cast<char>(c); t.assign(clip.begin(), clip.end()); clip = n; return true; }
    static void stashItem(const std::string& path, const char* name, int x, int y, int w = 1, int h = 1, int stack = 1, bool matched = false) {
        StashItem i; i.item = item(path.c_str(), name, x, y, stack); i.item.w = w; i.item.h = h; i.matched = matched;
        i.box = {100.f + x * 50, 200.f + y * 50, w * 50.f, h * 50.f};
        state.stash.items.push_back(i);
    }
    static void openStash() {
        auto& v = state.stash;
        v.id = 171; v.w = v.h = 12; v.path = {"Dump"};
        v.label = {200, 900, 150, 30}; v.search = {380, 900, 300, 40}; v.field = {380, 900, 260, 40}; v.clear = {650, 905, 24, 24};
    }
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
        if (press && boxFocused) {
            if (vk == 'A' && down(VK_CONTROL)) allSelected = true;
            if (vk == VK_BACK && allSelected) { state.stash.text.clear(); allSelected = false; }
            if (vk == 'V' && down(VK_CONTROL)) state.stash.text += clip;
        }
        if (press && (vk == VK_LEFT || vk == VK_RIGHT)) {
            ++arrows;
            if (!tabsFrozen) state.activeTab = std::clamp(state.activeTab + (vk == VK_LEFT ? -1 : 1), 0, static_cast<int>(state.tabs.size()) - 1);
        }
    }
    static void click(POINT p) {
        mouse = p;
        if (front != Front::Game) ++strayInput;
        for (auto& t : state.tabs) if (t.onScreen && p.x >= t.x && p.x < t.x + t.w && p.y >= t.y && p.y < t.y + t.h) {
            ++tabClicks;
            if (!tabsFrozen) state.activeTab = t.index;
            return;
        }
        auto& v = state.stash;
        const float px = static_cast<float>(p.x), py = static_cast<float>(p.y);
        boxFocused = v.search.has(px, py) && !v.clear.has(px, py);
        if (v.clear.has(px, py) && clearWorks) v.text.clear();
        if (v.search.has(px, py)) return;
        if (!down(VK_CONTROL)) {
            const int cx = static_cast<int>((px - state.gridX) / state.cell), cy = static_cast<int>((py - state.gridY) / state.cell);
            if (onCursor) { onCursor->x = cx; onCursor->y = cy; state.bag.push_back(*onCursor); onCursor.reset(); state.cursorItems = 0; return; }
            for (auto it = state.bag.begin(); it != state.bag.end(); ++it) if (it->x == cx && it->y == cy) {
                if (!inHand.empty()) { juice(*it); return; }
                onCursor = *it; state.bag.erase(it); state.cursorItems = 1; break;
            }
            ++plainClicks; return;
        }
        for (auto it = v.items.begin(); it != v.items.end(); ++it) if (it->box.has(px, py)) {
            if (dropClicks > 0) { --dropClicks; return; }
            BagGrid grid(state.bag);
            for (int x = 0; x < kCols; ++x) for (int y = 0; y < kRows; ++y) if (grid.freeAt(x, y, it->item.w, it->item.h)) {
                auto got = it->item; got.x = x; got.y = y;
                if (perClick && got.stack > perClick) { got.stack = perClick; it->item.stack -= perClick; } else v.items.erase(it);
                state.bag.push_back(got);
                moved.push_back({got.name, -2});
                return;
            }
            return;
        }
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
        inHand.clear(); orbDelay = 120; rightClicks = 0; rightWorks = orbWorks = true; usedOrbs.clear(); onCursor.reset(); later.clear();
        perClick = swaps = 0; boxFocused = allSelected = false; clearWorks = typeWorks = true; clip = "mine";
        front = Front::Game; gameAt = 0; activations = strayInput = 0; activateWorks = true;
        state.active = state.bagKnown = state.bagOpen = state.pricesLoaded = true;
        state.gridX = 1000; state.gridY = 500; state.cell = 50; state.stashStatus = 4; state.activeTab = 0; state.area = 1;
        const char* names[] = {"Dump", "Currency", "S3", "S4"};
        for (int i = 0; i < 4; ++i) { Tab t; t.index = i; t.name = names[i]; t.onScreen = i < 3; t.x = 100.f * i; t.y = 10; t.w = 80; t.h = 20; state.tabs.push_back(t); }
    }
    // Runs to the end. Readings lag behind the game like the real reader's.
    template <class R, class F> static void run(R& r, F each) {
        Around a; a.area = 1;
        ReadingPtr seen;
        uint64_t seq = 0, next = 0;
        for (int i = 0; i < 60000 && r.running(); ++i) {
            clock += 8;
            settleOrbs();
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
    template <class R> static void run(R& r) { run(r, [](Around&) {}); }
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

// The player's hand on the mouse, the same for every run that moves something.
template <class R, class Fill, class Done> static int mouseTests(Fill fill, const Options& o, Done done, int all) {
    // Pixels per push and milliseconds between two pushes. Slight touches go on, real movement stops, slow movement too.
    struct { int push, every; bool stops; } hands[] = {{1, 500, false}, {3, 500, false}, {-3, 500, false}, {12, 500, false}, {40, 500, true}, {-40, 500, true}, {5, 24, true}, {2, 16, true}};
    for (auto& h : hands) {
        fill(); R r; CHECK(r.start(Sim::state, o, nullptr).empty()); uint64_t next = Sim::clock + 40; POINT before = Sim::mouse; bool jumped = false;
        Sim::run(r, [&](Around&) { jumped = jumped || Sim::mouse.x != before.x || Sim::mouse.y != before.y; if (jumped && Sim::clock >= next) { Sim::mouse.x += h.push; next = Sim::clock + h.every; } });
        CHECK(!r.running() && Sim::keys.empty() && Sim::strayInput == 0);
        CHECK(h.stops ? r.result().stopped == "you moved the mouse" && done() < all : r.result().stopped.empty() && done() == all);
    }
    // A push or a click at any moment: it stops within that frame or the next few, the mouse stays with the player.
    int ended = 0;
    for (int kind = 0; kind < 3; ++kind) for (int at = 2; at < 160; ++at) {
        fill(); R r; CHECK(r.start(Sim::state, o, nullptr).empty()); int n = 0, was = 0; bool late = false; const POINT home = Sim::mouse;
        Sim::run(r, [&](Around&) {
            if (++n == at) was = done();
            if (n >= at && n < at + 12) { if (kind == 0) Sim::mouse.y += 20; else Sim::keys.insert(kind == 1 ? VK_LBUTTON : VK_RBUTTON); }
            if (n == at + 12) late = true;
        });
        Sim::keys.erase(VK_LBUTTON); Sim::keys.erase(VK_RBUTTON);
        CHECK(!r.running() && Sim::keys.empty() && Sim::strayInput == 0);
        if (n < at) continue;                                           // it was over before
        if (r.result().stopped.empty()) { CHECK(kind == 0 && at < 20 || !late); continue; }   // before the first jump the hand may move
        CHECK((!late || kind == 0 && at < 20) && r.result().stopped == (kind ? "you clicked" : "you moved the mouse") && done() <= was + 1);
        CHECK(kind == 0 || Sim::mouse.x != home.x || Sim::mouse.y != home.y || !was);
        ++ended;
    }
    CHECK(ended > 200);
    // The button is still down from the click that started the run.
    fill(); Sim::keys.insert(VK_LBUTTON); R r; int n = 0; CHECK(r.start(Sim::state, o, nullptr).empty());
    Sim::run(r, [&](Around&) { if (++n == 5) Sim::keys.erase(VK_LBUTTON); }); CHECK(r.result().stopped.empty() && done() == all);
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
    if (mouseTests<Runner<Sim>>(fill, o, [] { return static_cast<int>(Sim::moved.size()); }, 4)) return 1;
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

static int takeTests() {
    const auto jewel = pathOf("jeweldex"), way = pathOf("mapkeytier15"), currency = pathOf("currencyritualsplinter");
    {   // Which tabs are left alone.
        StashView v; v.w = v.h = 12; v.path = {"Currencies", "$"};
        CHECK(takeAllowed(v, {}, true) && !takeAllowed(v, {{"Currencies"}}, true) && !takeAllowed(v, {{"Currencies", "$"}}, true));
        CHECK(takeAllowed(v, {{"Currencies", "Aug"}}, true) && takeAllowed(v, {{"$"}}, true) && takeAllowed(v, {{"Maps"}}, true));
        v.path = {"Currencies"}; CHECK(!takeAllowed(v, {{"Currencies", "$"}}, true));      // the inner tab could not be read
        v.path = {}; CHECK(takeAllowed(v, {}, true) && !takeAllowed(v, {{"Maps"}}, true));
        v.path = {"X"}; v.w = 53; v.h = 4; CHECK(!takeAllowed(v, {}, true) && takeAllowed(v, {}, false));
        v = {}; CHECK(!isMapTab(v)); v.path = {"Maps", "15"}; CHECK(isMapTab(v)); v.path = {"Waystones"}; CHECK(isMapTab(v));
        v.path = {"S1"}; CHECK(!isMapTab(v)); StashItem i; i.item = item(way.c_str(), "Waystone", 0); v.items = {i}; CHECK(isMapTab(v));
    }
    {   // What fits: free cells, big items, and the order down each column.
        Sim::reset(); Sim::openStash();
        for (int x = 0; x < 12; ++x) for (int y = 0; y < 5; ++y) if (!(x == 3 && y >= 3) && !(x == 7 && y == 0)) Sim::state.bag.push_back(item(jewel.c_str(), "B", x, y));
        Sim::stashItem(jewel, "c", 1, 0); Sim::stashItem(jewel, "b", 0, 5); Sim::stashItem(jewel, "big", 0, 0, 1, 2); Sim::stashItem(jewel, "huge", 0, 2, 2, 3);
        auto p = takePlan(Sim::state.stash, Sim::state.bag);
        CHECK(p.wanted == 4 && p.items.size() == 2 && p.items[0].item.name == "big" && p.items[1].item.name == "b");
        CHECK(takeLabel(Sim::state.stash) == "Transfer" && takeCount(p, Sim::state.stash) == "2" && !takeHint(p, Sim::state.stash).empty());
        auto& v = Sim::state.stash; v.text = "x"; v.highlight = Highlight::Pending;
        CHECK(!takePlan(v, {}).ready && takeCount(takePlan(v, {}), v) == "...");
        v.highlight = Highlight::Unreadable; CHECK(takeCount(takePlan(v, {}), v) == "?" && takePlan(v, {}).items.empty());
        v.highlight = Highlight::Ready; v.items[0].matched = true;
        p = takePlan(v, {}); CHECK(p.items.size() == 1 && p.items[0].item.name == "c" && takeLabel(v) == "Transfer Filtered" && takeCount(p, v) == "1");
    }
    Options o;
    auto fill = [&](int n = 6, bool filter = false) {
        Sim::reset(); Sim::openStash();
        for (int i = 0; i < n; ++i) Sim::stashItem(jewel, std::to_string(i).c_str(), i / 3, i % 3, 1, 1, 1, i % 2 == 0);
        if (filter) { Sim::state.stash.text = "x"; Sim::state.stash.highlight = Highlight::Ready; }
    };
    auto order = [] { std::string s; for (auto& m : Sim::moved) s += m.first; return s; };
    {
        fill(); Taker<Sim> r; CHECK(r.start(Sim::state, o, nullptr).empty() && r.total() == 6); Sim::run(r);
        CHECK(r.done() == 6 && r.result().stopped.empty() && r.result().notes.empty() && order() == "012345" && Sim::keys.empty());
        CHECK(Sim::plainClicks == 0 && Sim::tabClicks == 0 && Sim::state.stash.items.empty() && Sim::mouse.x == 7 && !Sim::shiftSeen);
    }
    {   // Only what the game highlights.
        fill(6, true); Taker<Sim> r; CHECK(r.start(Sim::state, o, nullptr).empty() && r.total() == 3); Sim::run(r);
        CHECK(r.done() == 3 && order() == "024" && Sim::state.stash.items.size() == 3);
    }
    {   // Room for two only, lost clicks, and the click coming from POEFixer's overlay.
        fill(); for (int x = 0; x < 12; ++x) for (int y = 0; y < 5; ++y) if (x != 4 || y > 1) Sim::state.bag.push_back(item(jewel.c_str(), "B", x, y));
        Sim::dropClicks = 1; Sim::front = Front::Poefixer; Taker<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr).empty() && r.total() == 2); Sim::run(r);
        CHECK(r.done() == 2 && Sim::state.bag.size() == 60 && Sim::strayInput == 0 && Sim::activations == 1);
    }
    {   // A pile bigger than one stack goes on until the bag is full.
        fill(0); Sim::stashItem(currency, "pile", 0, 0, 1, 1, 100); Sim::perClick = 10; Taker<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr).empty() && r.total() == 1); Sim::run(r);
        CHECK(r.done() == 1 && Sim::state.stash.items.empty() && Sim::state.bag.size() == 10 && r.result().stopped.empty());
        fill(0); Sim::stashItem(currency, "pile", 0, 0, 1, 1, 1000); Sim::perClick = 10; Taker<Sim> f;
        CHECK(f.start(Sim::state, o, nullptr).empty()); Sim::run(f);
        CHECK(f.done() == 1 && Sim::state.bag.size() == 60 && f.result().notes.size() == 1 && f.result().stopped.empty());
    }
    {   // The bag fills up on the way: the run ends and says so.
        fill(); Taker<Sim> r; CHECK(r.start(Sim::state, o, nullptr).empty()); bool once = false;
        Sim::run(r, [&](Around&) { if (!once && Sim::moved.size() == 2) { once = true; BagGrid g(Sim::state.bag); for (int x = 0; x < 12; ++x) for (int y = 0; y < 5; ++y) if (!g.used[y][x]) Sim::state.bag.push_back(item(jewel.c_str(), "B", x, y)); } });
        CHECK(!r.running() && r.done() == 2 && r.result().notes == std::vector<std::string>{"your bag is full"} && Sim::keys.empty());
    }
    if (mouseTests<Taker<Sim>>([&] { fill(); }, o, [] { return static_cast<int>(Sim::moved.size()); }, 6)) return 1;
    // Every stop, and a change of tab, page or search, ends the run and releases the keys.
    for (int kind = 0; kind < 13; ++kind) {
        fill(); Taker<Sim> r; CHECK(r.start(Sim::state, o, nullptr).empty()); size_t at = 0;
        Sim::run(r, [&](Around& a) {
            if (Sim::moved.empty() || !r.running()) return;
            if (!at) at = Sim::moved.size();
            switch (kind) {
                case 0: Sim::front = Front::Other; break;     case 1: a.menuOpen = true; break;
                case 2: a.hostAutomation = true; break;  case 3: a.stopPressed = true; break;
                case 4: a.area = 2; break;               case 5: Sim::keys.insert(VK_RBUTTON); break;
                case 6: Sim::state.bagOpen = false; break; case 7: Sim::state.stashStatus = -1; break;
                case 8: Sim::state.cursorItems = 1; break; case 9: Sim::state.activeTab = 1; break;
                case 10: Sim::state.stash.path = {"Dump", "2"}; break; case 11: Sim::state.stash.id = 172; break;
                case 12: Sim::state.stash.text = "y"; break;
            }
        });
        Sim::keys.erase(VK_RBUTTON);
        CHECK(!r.running() && !r.result().stopped.empty() && Sim::keys.empty() && Sim::moved.size() <= at + 1);
    }
    {   // Another tab was opened just before the click: nothing is clicked.
        fill(); const auto old = Sim::state; Sim::state.stash.id = 200; Sim::state.stash.path = {"Other"}; Taker<Sim> r;
        CHECK(r.start(old, o, nullptr).empty()); Sim::run(r); CHECK(Sim::moved.empty() && !r.result().stopped.empty());
    }
    {   // A tab on the list is refused, even if something asks for it. So are the other hopeless starts.
        Taker<Sim> r;
        fill(); auto p = o; p.takeBlocked = {{"Dump"}}; CHECK(!r.start(Sim::state, p, nullptr).empty());
        fill(); Sim::state.stash.w = 53; Sim::state.stash.h = 4; CHECK(!r.start(Sim::state, o, nullptr).empty());
        fill(6, true); Sim::state.stash.highlight = Highlight::Unreadable; CHECK(!r.start(Sim::state, o, nullptr).empty());
        fill(0); CHECK(!r.start(Sim::state, o, nullptr).empty() && !r.running());
        fill(); Sim::state.stash.search = {}; CHECK(!r.start(Sim::state, o, nullptr).empty());
    }
    // The search box: empty, filled, already right, emptied; a clear button or typing that does not work.
    const std::string want = sixMods().text;
    for (int kind = 0; kind < 7; ++kind) {
        fill(); auto& v = Sim::state.stash;
        if (kind) v.text = kind == 2 ? want : "old text";
        if (kind == 4) Sim::clearWorks = false;
        if (kind == 5) Sim::typeWorks = false;
        if (kind == 6) Sim::front = Front::Poefixer;
        Searcher<Sim> r; CHECK(r.start(Sim::state, o, nullptr, kind == 3 ? "" : want).empty()); Sim::run(r);
        CHECK(!r.running() && r.result().stopped.empty() && v.text == (kind == 3 ? "" : want) && Sim::keys.empty() && Sim::moved.empty() && Sim::plainClicks == 0);
        CHECK(Sim::clip == "mine" && Sim::swaps == (kind == 5 ? 2 : 0) && Sim::strayInput == 0 && Sim::mouse.x == 7);
    }
    {   // Nothing works: it gives up, with the clipboard as it was.
        fill(); Sim::state.stash.text = "old"; Sim::clearWorks = false; Searcher<Sim> r;
        CHECK(r.start(Sim::state, o, nullptr, want).empty()); Sim::run(r, [&](Around&) { Sim::boxFocused = false; });
        CHECK(!r.running() && !r.result().stopped.empty() && Sim::keys.empty() && Sim::clip == "mine");
    }
    // A break at any moment never leaves half a key combination behind.
    for (int at = 1; at < 120; ++at) for (int mode = 0; mode < 2; ++mode) {
        fill(); Sim::state.stash.text = "old"; Sim::clearWorks = !mode; Sim::typeWorks = !mode; Searcher<Sim> r; int n = 0;
        CHECK(r.start(Sim::state, o, nullptr, want).empty());
        Sim::run(r, [&](Around&) { if (++n == at) { Sim::front = Front::Nobody; Sim::gameAt = Sim::clock + 200; } });
        CHECK(!r.running() && Sim::keys.empty() && Sim::strayInput == 0 && Sim::clip == "mine");
        CHECK(!r.result().stopped.empty() || Sim::state.stash.text == want);
    }
    {   // Settings: new entries survive, and an older file gets the built-in button without losing anything.
        Options a; a.takeBlocked = {{"Currencies", "$"}, {"Gems"}}; a.searches.push_back({"Mine", "a|b", {"Maps", "15"}}); a.knownFolders["Currencies"] = {"$", "Aug"}; a.skipCurrencyTab = false; a.takeX = 12;
        Options b; CHECK(fromJson(toJson(a).dump(), b) && b == a);
        a.searches.clear(); CHECK(fromJson(toJson(a).dump(), b) && b.searches.empty());      // a deleted button stays deleted
        auto j = toJson(a); for (auto key : {"never_take_from", "search_buttons", "known_folders", "skip_currency_tab", "show_take_button", "show_search_buttons", "take_offset_x", "take_offset_y"}) j.erase(key);
        Options c; CHECK(fromJson(j.dump(), c) && c.searches == std::vector<SearchButton>{sixMods()} && c.skipCurrencyTab && c.showTake && c.rules == a.rules && c.takeBlocked.empty());
    }
    std::cout << "PASS - taking items, tabs left alone, search box and every stop\n";
    return 0;
}

static int juiceTests() {
    const char* paths[] = {"Metadata/Items/Currency/CurrencyUpgradeToMagic", "Metadata/Items/Currency/CurrencyAddModToMagic", "Metadata/Items/Currency/CurrencyUpgradeMagicToRare", "Metadata/Items/Currency/CurrencyAddModToRare"};
    const char* names[] = {"T", "A", "R", "E"};
    auto way = [](int x, int rarity, int affixes, int tier = 15) {
        auto i = item(pathOf(("mapkeytier" + std::to_string(tier)).c_str()).c_str(), "Waystone", x, 0, 1, rarity); i.affixes = affixes; i.mods = "m\n"; return i;
    };
    // What may be juiced, and with what.
    CHECK(nextOrb(way(1, 0, 0)) == Orb::Transmutation && nextOrb(way(1, 1, 1)) == Orb::Augmentation && nextOrb(way(1, 1, 2)) == Orb::Regal);
    for (int n = 1; n < 6; ++n) CHECK(nextOrb(way(1, 2, n)) == Orb::Exalted);
    CHECK(nextOrb(way(1, 2, 6)) == Orb::None && nextOrb(way(1, 3, 2)) == Orb::None && nextOrb(way(1, -1, 0)) == Orb::None);
    CHECK(nextOrb(way(1, 2, 0)) == Orb::None && nextOrb(way(1, 1, 0)) == Orb::None);        // half read
    { auto i = way(1, 2, 4); i.corrupted = true; CHECK(nextOrb(i) == Orb::None); i.corrupted = false; i.identified = false; CHECK(nextOrb(i) == Orb::None);
      i.identified = true; i.mirrored = true; CHECK(nextOrb(i) == Orb::None); i.mirrored = false; i.detailsRead = false; CHECK(nextOrb(i) == Orb::None); }
    CHECK(nextOrb(item(pathOf("jeweldex").c_str(), "Emerald", 1, 0, 1, 0)) == Orb::None);
    { std::vector<Item> bag{way(5, 0, 0), way(4, 2, 4, 14), way(3, 2, 4), way(2, 2, 6), way(6, 2, 4)}; CHECK(juiceTarget(bag)->x == 3); }
    Options o;
    auto fill = [&](int rarity, int affixes, std::array<int, 4> stacks = {5, 5, 5, 5}) {
        Sim::reset(); Sim::openStash(); auto& v = Sim::state.stash; v.w = 53; v.h = 4; v.path = {"Currencies", "$"};
        // The dearer orbs come first, so a loose match would take them.
        for (int n = 0; n < 4; ++n) for (auto tail : {"3", "2", "Shard"}) Sim::stashItem(std::string(paths[n]) + tail, "dear", n * 3 + (*tail == '3' ? 0 : *tail == '2' ? 1 : 2), 1, 1, 1, 50);
        for (int n = 0; n < 4; ++n) if (stacks[n]) Sim::stashItem(paths[n], names[n], n, 0, 1, 1, stacks[n]);
        Sim::state.bag = {way(4, rarity, affixes), way(7, 2, 6)};
    };
    auto used = [] { std::string s; for (auto& n : Sim::usedOrbs) s += n; return s; };
    struct { int rarity, affixes; const char* orbs; } ways[] = {{0, 0, "TAREEE"}, {1, 1, "AREEE"}, {1, 2, "REEE"}, {2, 3, "EEE"}, {2, 5, "E"}};
    for (auto& w : ways) for (int delay : {0, 120, 900}) {
        fill(w.rarity, w.affixes); Sim::orbDelay = delay; Sim::front = Front::Poefixer; Juicer<Sim> r;
        CHECK(juicePlan(Sim::state).orbs == static_cast<int>(strlen(w.orbs)) && juicePlan(Sim::state).missing.empty());
        CHECK(r.start(Sim::state, o, nullptr).empty()); Sim::run(r);
        CHECK(!r.running() && r.result().stopped.empty() && used() == w.orbs && r.modifiers() == 6 && r.done() == r.total());
        CHECK(Sim::plainClicks == 0 && Sim::strayInput == 0 && Sim::keys.empty() && Sim::mouse.x == 7 && Sim::state.bag[0].affixes == 6 && !juicePlan(Sim::state).map);
    }
    {   // No button: another tab, no candidate, closed stash. Missing orbs are named and nothing starts.
        fill(0, 0); Sim::state.stash.w = 12; CHECK(!juicePlan(Sim::state).map);
        fill(2, 6); CHECK(!juicePlan(Sim::state).map); fill(0, 0); Sim::state.stashStatus = -1; CHECK(!juicePlan(Sim::state).map);
        fill(0, 0, {5, 5, 0, 2}); CHECK(juicePlan(Sim::state).missing == "Not enough in this tab: 1 Regal Orb, 1 Exalted Orb");
        Juicer<Sim> r; CHECK(!r.start(Sim::state, o, nullptr).empty() && !r.running());
    }
    {   // An orb that changes nothing is not repeated.
        fill(2, 3); Sim::orbWorks = false; Juicer<Sim> r; CHECK(r.start(Sim::state, o, nullptr).empty()); Sim::run(r);
        CHECK(Sim::usedOrbs.size() == 1 && r.result().stopped == "Exalted Orb changed nothing" && r.done() == 0);
    }
    {   // The right-click got lost: the waystone lands on the cursor and goes back to its cell.
        fill(2, 3); Sim::rightWorks = false; Juicer<Sim> r; CHECK(r.start(Sim::state, o, nullptr).empty()); Sim::run(r);
        CHECK(!r.running() && !r.result().stopped.empty() && Sim::usedOrbs.empty() && !Sim::onCursor && Sim::state.bag.size() == 2 && Sim::state.bag[1].x == 4 && Sim::rightClicks == 1);
    }
    {   // Another waystone in the cell since the click on the button: it is judged anew. A finished one costs nothing.
        fill(0, 0); const auto old = Sim::state; Sim::state.bag[0] = way(4, 2, 6); Juicer<Sim> r; CHECK(r.start(old, o, nullptr).empty()); Sim::run(r);
        CHECK(Sim::usedOrbs.empty() && Sim::rightClicks == 0 && r.result().stopped.empty());
    }
    // Every stop at any moment: at most the orb in hand is still used.
    for (int kind = 0; kind < 14; ++kind) for (int at = 2; at < 200; at += 3) {
        fill(0, 0); Juicer<Sim> r; int n = 0; size_t before = 0; CHECK(r.start(Sim::state, o, nullptr).empty());
        Sim::run(r, [&](Around& a) {
            if (++n < at || !r.running()) return;
            if (n == at) before = Sim::usedOrbs.size();
            switch (kind) {
                case 0: Sim::front = Front::Other; break;     case 1: a.menuOpen = true; break;
                case 2: a.hostAutomation = true; break;  case 3: a.stopPressed = true; break;
                case 4: a.area = 2; break;               case 5: Sim::keys.insert(VK_RBUTTON); break;
                case 6: Sim::state.bagOpen = false; break; case 7: Sim::state.stashStatus = -1; break;
                case 8: Sim::mouse = {5, 5}; break;      case 13: Sim::keys.insert(VK_LBUTTON); break;    case 9: Sim::state.activeTab = 1; break;
                case 10: Sim::state.stash.path = {"Currencies", "Aug"}; break; case 11: Sim::state.stash.id = 172; break;
                case 12: if (n == at) std::erase_if(Sim::state.bag, [](auto& i) { return i.x == 4; }); Sim::later.clear(); break;
            }
        });
        Sim::keys.erase(VK_RBUTTON); Sim::keys.erase(VK_LBUTTON);
        CHECK(!r.running() && !r.result().stopped.empty() && Sim::keys.empty() && Sim::usedOrbs.size() <= before + 1 && Sim::strayInput == 0);
    }
    {   // Slow: the orb stays in hand for many readings.
        auto p = o; p.afterClick = 400;
        fill(0, 0); Juicer<Sim> r; CHECK(r.start(Sim::state, p, nullptr).empty()); Sim::run(r); CHECK(r.result().stopped.empty() && used() == "TAREEE");
    }
    if (mouseTests<Juicer<Sim>>([&] { fill(0, 0); }, o, [] { return static_cast<int>(Sim::usedOrbs.size()); }, 6)) return 1;
    {   // Shift or Ctrl held by the player: it waits.
        fill(2, 3); Juicer<Sim> r; int n = 0; CHECK(r.start(Sim::state, o, nullptr).empty());
        Sim::run(r, [&](Around&) { ++n; if (n == 5) Sim::keys.insert(VK_SHIFT); if (n == 60) { CHECK_VOID(Sim::rightClicks == 0); Sim::keys.erase(VK_SHIFT); } });
        CHECK(r.result().stopped.empty() && used() == "EEE");
    }
    std::cout << "PASS - Juice Map: orb order, missing orbs, lost clicks and every stop\n";
    return 0;
}

// The game's stash window as the reader sees it. Addresses are real memory, so the highlight bytes can be read.
namespace ui {
struct Node { std::string name, text; Box box; bool shown = true; std::vector<Node*> kids; Node* parent = nullptr; alignas(8) unsigned char data[0x800]{}; };
std::vector<std::unique_ptr<Node>> all;
Node *root, *field, *fade, *inner;
Node* add(Node* parent, const char* name, const char* text, Box box) {
    all.push_back(std::make_unique<Node>());
    auto* n = all.back().get(); n->name = name; n->text = text; n->box = box; n->parent = parent;
    if (parent) parent->kids.push_back(n);
    return n;
}
Node* at(uintptr_t a) { for (auto& n : all) if (reinterpret_cast<uintptr_t>(n.get()) == a) return n.get(); return nullptr; }
Node* tab(Node* row, const char* name, float x) { auto* b = add(row, "", "", {x, 0, 80, 30}); return add(add(b, "content_layout", "", {x, 0, 60, 30}), "label", name, {x, 0, 60, 30}); }
void build() {
    root = add(nullptr, "root", "", {0, 0, 1920, 1080});
    auto* window = add(root, "", "", {0, 0, 590, 1080});
    auto* area = add(window, "client_area", "", {5, 80, 580, 690});
    auto* control = add(area, "stash_control", "", {5, 80, 580, 690});
    auto* top = add(add(control, "container_layout", "", {}), "top_level_tabs", "", {});
    auto* row = add(top, "buttons_container", "", {40, 80, 490, 30});
    tab(row, "S3", 200); add(row, "fade_bar", "", {}); tab(row, "Dump", 40);
    auto* pages = add(top, "pages_container", "", {});
    auto* folder = add(add(pages, "", "", {}), "", "", {});
    inner = add(folder, "buttons_container", "", {40, 110, 490, 30});
    tab(inner, "Aug", 300); fade = add(inner, "fade_bar", "", {}); tab(inner, "$", 40);
    add(folder, "pages_container", "", {});
    auto* bar = add(window, "", "", {165, 780, 417, 32});
    add(bar, "", "", {165, 780, 1, 1});
    add(bar, "", "Highlight Items", {243, 786, 118, 20});
    auto* search = add(bar, "", "", {365, 782, 212, 26});
    field = add(search, "", "", {365, 782, 186, 26}); add(search, "", "", {555, 788, 16, 16});
}
}

namespace mock {
std::atomic<int> foreground{1}, menu{0}, stash{1}, crash{0}, scans{0};
int wantsInput = 0;
std::atomic<int> priceState{1}, lookups{0}, stashW{12};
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
    h.ui.get_game_ui_root = [] { return reinterpret_cast<uintptr_t>(ui::root); };
    h.ui.read = [](uintptr_t a, UiElementAbi* e) -> int32_t { *e = {}; auto* n = ui::at(a); if (!n) return 0; e->parent_addr = reinterpret_cast<uintptr_t>(n->parent); e->valid = 1; return 1; };
    h.ui.is_visible = [](uintptr_t a) -> int32_t { auto* n = ui::at(a); return n && n->shown; };
    h.ui.enumerate_children = [](uintptr_t a, PsdkUiChildVisitorFn cb, void* u) { if (auto* n = ui::at(a)) for (size_t i = 0; i < n->kids.size(); ++i) cb(reinterpret_cast<uintptr_t>(n->kids[i]), static_cast<int32_t>(i), u); };
    h.ui.get_text = [](uintptr_t a, char* b, size_t s) -> size_t { auto* n = ui::at(a); if (!n) return 0; if (b && s > n->text.size()) strcpy_s(b, s, n->text.c_str()); return n->text.size() + 1; };
    h.ui.compute_screen_rect = [](uintptr_t a, float* x, float* y, float* w, float* hh) -> int32_t { auto* n = ui::at(a); if (!n) return 0; *x = n->box.x; *y = n->box.y; *w = n->box.w; *hh = n->box.h; return 1; };
    h.ui_get_control_name = [](uintptr_t a, char* b, size_t s) -> size_t { auto* n = ui::at(a); if (!n || n->name.empty() || s <= n->name.size()) return 0; strcpy_s(b, s, n->name.c_str()); return n->name.size(); };
    h.ui_find_elements = [](uintptr_t r, const char* text, int32_t, int32_t depth, int32_t, uintptr_t* out, int32_t max) -> int32_t {
        std::vector<ui::Node*> level{r ? ui::at(r) : ui::root}; int32_t found = 0;
        for (int d = 0; d <= depth && !level.empty(); ++d) { std::vector<ui::Node*> next; for (auto* n : level) { if (!n || !n->shown) continue; if (n->name == text && found < max) out[found++] = reinterpret_cast<uintptr_t>(n); next.insert(next.end(), n->kids.begin(), n->kids.end()); } level = next; }
        return found;
    };
    h.memory.read = [](uintptr_t p, void* b, size_t n) -> int32_t {
        for (auto& e : ui::all) { const auto base = reinterpret_cast<uintptr_t>(e.get()); if (p > base && p < base + 0x800) { memcpy(b, reinterpret_cast<unsigned char*>(&e->data) + (p - base), n); return 1; } }
        return 0;
    };
    h.memory.read_string = [](uintptr_t p, char* b, size_t n) -> size_t {
        auto s = reinterpret_cast<const char*>(p);
        if (b && n > strlen(s)) strcpy_s(b, n, s);
        return strlen(s) + 1;
    };
    h.events.subscribe = [](PsdkEventKind, PsdkEventCallbackFn cb, void* u) -> uint64_t { frame = cb; frameData = u; return 1; };
    h.events.unsubscribe = [](uint64_t) { frame = nullptr; };
    h.overlay.set_wants_overlay_input = [](void*, int32_t on) { wantsInput = on; };
    h.inventory.scan = [](int32_t) { ++scans; if (crash) *reinterpret_cast<volatile int*>(8) = 1; };
    h.inventory.get_name = [](int32_t id) { return id == 1 ? "MainInventory1" : id == 21 ? "IntMasterCrafting" : "Inventory_171"; };
    h.inventory.enumerate = [](PsdkInventoryVisitorFn cb, void* u) {
        InventoryAbi i{}; i.inventory_id = 1; i.total_boxes_x = 12; i.total_boxes_y = 5; i.grid_valid = 1;
        i.grid_screen_x = 600; i.grid_screen_y = 400; i.cell_size = 50;
        cb(&i, u);
        i.inventory_id = 171; i.total_boxes_x = stashW; i.total_boxes_y = stashW == 53 ? 4 : 12; i.grid_screen_x = 10; i.grid_screen_y = 150; cb(&i, u);
        i.inventory_id = 21; cb(&i, u);                      // a crafting window with more items than the tab
    };
    h.inventory.enumerate_items = [](int32_t id, PsdkInventoryItemVisitorFn cb, void* u) {
        if (id != 1) {
            for (int k = 0; k < (id == 21 ? 9 : 4); ++k) {
                InventoryItemAbi i{}; i.address = 500 + k; i.slot_x = k; i.width = i.height = 1; i.stack_count = 1;
                i.path_addr = reinterpret_cast<uintptr_t>(way.c_str()); i.base_type_name_addr = reinterpret_cast<uintptr_t>("Waystone");
                i.screen_valid = k != 3; i.screen_x = 20.f + 50 * k; i.screen_y = 200; i.screen_w = i.screen_h = 48;     // the last one is on another page
                cb(&i, u);
            }
            return;
        }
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
    ui::build();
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
        {   // The open tab inside a folder, the search box, and only the items on screen left of the bag.
            auto s = p.reader.latest(); const auto& v = s->stash;
            CHECK(v.path == (TabPath{"Dump", "$"}) && v.inFolder == (std::vector<std::string>{"$", "Aug"}));
            CHECK(v.search.x == 365 && v.label.x == 243 && v.clear.x == 555 && v.text.empty() && v.panel.x == 5);
            CHECK(v.id == 171 && v.items.size() == 3 && v.hidden == 1 && isMapTab(v) && v.highlight == Highlight::None);
            auto* w = ImGui::FindWindowByName("##poe_stashieTake");
            CHECK(w && w->Active && w->Pos.x == 365 && w->Pos.y + w->Size.y < 782 && w->Pos.y > 730);
            w = ImGui::FindWindowByName("##poe_stashieSearch0");
            CHECK(w && w->Active && w->Pos.x == 243 && w->Pos.y >= 808 && w->Pos.y < 825);
            CHECK(until([&] { return p.settings.opt.knownFolders["Dump"] == std::vector<std::string>{"$", "Aug"}; }));
            // The game's highlighting: read only when every item on screen has a verdict.
            auto shown = [&](const char* id) { draw(false); auto* b = ImGui::FindWindowByName(id); return b && b->Active; };
            std::vector<ui::Node*> cells;
            for (int k = 0; k < 3; ++k) {
                auto* n = ui::add(nullptr, "", "", {20.f + 50 * k, 200, 48, 48});
                auto put = [&](size_t offset, auto value) { memcpy(n->data + offset, &value, sizeof(value)); };
                put(0x4E0, static_cast<uint64_t>(500 + k)); put(0x624, static_cast<uint8_t>(k == 1 ? 1 : 2)); put(0x720, uint64_t{5}); put(0x728, uint64_t{7});
                cells.push_back(n);
            }
            auto* page = ui::add(nullptr, "", "", {}); page->kids = cells;
            p.reader.stop(); ui::root->kids.push_back(page); ui::field->text = "tier"; p.reader.start();
            CHECK(until([&] { auto r = p.reader.latest(); return r && r->stash.highlight == Highlight::Ready; }));
            s = p.reader.latest(); auto plan = takePlan(s->stash, s->bag);
            CHECK(s->stash.text == "tier" && plan.filtered && plan.items.size() == 2 && plan.items[1].item.address == 502);
            p.reader.stop(); cells[1]->data[0x624] = 9; p.reader.start();
            CHECK(until([&] { auto r = p.reader.latest(); return r && r->stash.highlight == Highlight::Unreadable; }) && takePlan(p.reader.latest()->stash, {}).items.empty());
            p.reader.stop(); ui::field->text = ""; p.reader.start();
            // Tabs that are left alone show no button.
            CHECK(until([&] { return p.reader.latest() && p.reader.latest()->stash.id == 171; }) && shown("##poe_stashieTake"));
            p.settings.opt.takeBlocked = {{"Dump", "$"}}; draw(false); CHECK(!shown("##poe_stashieTake") && shown("##poe_stashieSearch0"));
            p.settings.opt.takeBlocked = {{"Dump", "Aug"}}; CHECK(shown("##poe_stashieTake"));
            stashW = 53; CHECK(until([&] { return p.reader.latest()->stash.w == 53; })); draw(false); CHECK(!shown("##poe_stashieTake"));
            stashW = 12; CHECK(until([&] { return p.reader.latest()->stash.w == 12; }));
            p.settings.opt.searches[0].tab = {"S3"}; draw(false); CHECK(!shown("##poe_stashieSearch0"));
            p.settings.opt.searches[0].tab = {"Dump"}; CHECK(shown("##poe_stashieSearch0"));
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
        CHECK(j.is_object() && j["reading"]["bag"].size() == 6 && j["reading"]["bag"][5]["price_chaos"] == 120 && j["reading"]["tabs"][1]["name"] == "S3" && j["reading"]["stash"]["open_tab"][1] == "$" && j["reading"]["stash"]["items"].size() == 3 && j["reading"]["bag"][0]["rule"] == "Jewels");
        p.take(); p.search("x"); CHECK(!p.busy() && p.messageAt == Stashie::Place::Stash);
        p.juice(); CHECK(!p.busy() && p.messageAt == Stashie::Place::Juice);
        p.previewUntil = p.messageUntil = 0; draw(true); CHECK(shapes == 0);
        for (int page = 0; page < 4; ++page) draw(true);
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
    CHECK(std::string(info->id) == "poe_stashie" && std::string(info->version) == "0.4.1");
    auto made = reinterpret_cast<Plugin* (*)()>(GetProcAddress(dll, "CreatePlugin"))();
    CHECK(made && std::string(made->GetName()) == "poe_stashie");
    reinterpret_cast<void (*)(Plugin*)>(GetProcAddress(dll, "DestroyPlugin"))(made);
    FreeLibrary(dll);
    std::cout << "PASS - reading, drawing, preview, dump file, disable, older host and DLL exports\n";
    return 0;
}
int main() { return ruleTests() || specialRuleTests() || updateTests() || settingsTests() || runTests() || takeTests() || juiceTests() || pluginTests(); }
