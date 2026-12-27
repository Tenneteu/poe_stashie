// Simulated data only. Nothing here reads the game or sends input.
#include "poe_stashie.cpp"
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
    static uint64_t now() { return clock; }
    static bool down(int k) { return keys.count(k) != 0; }
    static bool alive(HWND) { return true; }
    static bool cursor(POINT& p) { p = mouse; return true; }
    static bool toScreen(HWND, POINT&) { return true; }
    static void move(POINT p) { mouse = p; }
    static void key(int vk, bool press) {
        if (press) keys.insert(vk); else keys.erase(vk);
        if (press && (vk == VK_LEFT || vk == VK_RIGHT)) {
            ++arrows;
            if (!tabsFrozen) state.activeTab = std::clamp(state.activeTab + (vk == VK_LEFT ? -1 : 1), 0, static_cast<int>(state.tabs.size()) - 1);
        }
    }
    static void click(POINT p) {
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
        state.active = state.bagKnown = state.bagOpen = true;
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
                auto s = std::make_shared<Reading>(state);
                s->seq = ++seq; s->askedAt = clock - 45; s->at = clock;
                seen = s; next = clock + 64;
            }
            each(a);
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
    CHECK(decide(starterRules(), item(pathOf("currencyritualsplinter").c_str(), "Scroll of Wisdom", 1)) == 0);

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
    CHECK(fromJson(R"({"click_delay_ms":-5,"run_key":"x","rules":[{"groups":["future"],"action":"tab"},{"groups":["jewels"],"action":"nonsense"}]})", o));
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
                case 0: a.foreground = false; break;     case 1: a.menuOpen = true; break;
                case 2: a.hostAutomation = true; break;  case 3: a.stopPressed = true; break;
                case 4: a.area = 2; break;               case 5: Sim::keys.insert(VK_RBUTTON); break;
                case 6: Sim::state.bagOpen = false; break; case 7: Sim::state.stashStatus = -1; break;
                case 8: Sim::state.cursorItems = 1; break;
            }
        });
        Sim::keys.erase(VK_RBUTTON);
        CHECK(!r.running() && !r.result().stopped.empty() && Sim::keys.empty() && Sim::moved.size() < 4);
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
std::string jewel, ring;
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
        add(jewel, "Emerald", 1); add(jewel, "Sapphire", 2); add(ring, "Iron Ring", 3); add(jewel, "Protected", 0);
    };
    h.inventory.read_item_mods_summary = [](uintptr_t, ItemModsSummaryAbi* s) -> int32_t { *s = {}; s->rarity = 2; s->item_level = 82; s->is_identified = 1; s->valid = 1; return 1; };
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
    jewel = pathOf("jeweldex"); ring = pathOf("fourring1");
    auto dir = std::filesystem::current_path() / L"plugin-t\u00e4st";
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
        int shapes = 0;
        auto draw = [&](bool page) {
            ImGui::NewFrame();
            p.DrawUI();
            shapes = ImGui::GetBackgroundDrawList()->VtxBuffer.Size;
            if (page) { ImGui::SetNextWindowSize({900, 900}); ImGui::Begin("host"); p.DrawSettings(); ImGui::End(); }
            ImGui::Render();
            frame(frameData);
        };
        auto until = [&](auto done) { for (int i = 0; i < 300 && !done(); ++i) { draw(i % 2 == 0); Sleep(10); } return done(); };
        CHECK(until([&] { auto s = p.reader.latest(); return s && s->bagOpen && s->bag.size() == 4 && s->activeTab == 0; }));
        { auto s = p.reader.latest(); CHECK(s->bag[0].group == Group::Jewels && s->bag[0].rarity == 2 && s->bag[0].level == 82); }
        CHECK(until([&] { return p.settings.opt.knownTabs == std::vector<std::string>{"Dump", "S3"}; }));
        p.settings.opt.rules = {to(Group::Jewels, "S3", 1)};
        p.settings.opt.previewOnly = true;                 // the tests never send input
        p.trigger(); draw(false);
        CHECK(!p.runner.running() && shapes > 0 && p.dumpNote.starts_with("Written"));
        std::filesystem::path file;
        for (auto& e : std::filesystem::directory_iterator(dir / "dumps")) file = e.path();
        std::ifstream in(file, std::ios::binary);
        auto j = json::parse(in, nullptr, false);
        CHECK(j.is_object() && j["reading"]["bag"].size() == 4 && j["reading"]["tabs"][1]["name"] == "S3" && j["reading"]["bag"][0]["rule"] == "Jewels");
        p.previewUntil = p.messageUntil = 0; draw(true); CHECK(shapes == 0);
        p.settings.opt.showTargets = true; draw(false); CHECK(shapes > 0);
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
    CHECK(std::string(info->id) == "poe_stashie" && std::string(info->version) == "0.1.0");
    auto made = reinterpret_cast<Plugin* (*)()>(GetProcAddress(dll, "CreatePlugin"))();
    CHECK(made && std::string(made->GetName()) == "poe_stashie");
    reinterpret_cast<void (*)(Plugin*)>(GetProcAddress(dll, "DestroyPlugin"))(made);
    FreeLibrary(dll);
    std::cout << "PASS - reading, drawing, preview, dump file, disable, older host and DLL exports\n";
    return 0;
}
int main() { return ruleTests() || settingsTests() || runTests() || pluginTests(); }
