// The settings page: rules, bag, running, diagnostics.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "Button.h"

namespace stashie {

inline void chaosInput(const char* label, float& v) {
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    if (ImGui::InputFloat(label, &v, 1, 10, "%.1f")) v = v >= 0 ? std::min(v, 1e7f) : 0;
}
inline std::string keyName(int key) {
    if (!key) return "not set";
    char name[64]{};
    const auto scan = MapVirtualKeyA(key, MAPVK_VK_TO_VSC_EX);
    LONG code = static_cast<LONG>((scan & 0xFF) << 16) | (scan & 0xFF00 ? 1L << 24 : 0);
    if (key == VK_END || key == VK_HOME || key == VK_INSERT || key == VK_DELETE || key == VK_PRIOR || key == VK_NEXT) code |= 1L << 24;
    return GetKeyNameTextA(code, name, sizeof(name)) > 0 ? name : "key " + std::to_string(key);
}
// Reads one key press for a setting. Escape cancels.
struct KeyCapture {
    int* target = nullptr;
    bool armed = false;
    void begin(int* t) { target = t; armed = false; }
    bool update() {
        if (!target) return false;
        bool any = false;
        for (int key = 8; key < 255; ++key) {
            if (key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU || (key >= VK_LSHIFT && key <= VK_RMENU) || !(GetAsyncKeyState(key) & 0x8000)) continue;
            any = true;
            if (!armed) break;
            if (key != VK_ESCAPE) *target = key;
            target = nullptr;
            return true;
        }
        if (!any) armed = true;
        return false;
    }
};
inline size_t wideLength(const std::string& s) { return static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)); }
inline bool input(const char* label, std::string& s, const char* hint = "") {
    char buf[1024];
    snprintf(buf, sizeof(buf), "%s", s.c_str());
    if (!ImGui::InputTextWithHint(label, hint, buf, sizeof(buf))) return false;
    s = buf;
    return true;
}

class SettingsUi {
public:
    KeyCapture capture;
    // Tab names come from the open stash, else from the last time it was open.
    void draw(Options& o, const Reading* s) {
        m_tabs.clear();
        m_live = s && s->active && s->stashOpen();
        if (m_live) m_tabs = s->tabs;
        else for (size_t i = 0; i < o.knownTabs.size(); ++i) { Tab t; t.index = static_cast<int>(i); t.name = o.knownTabs[i]; m_tabs.push_back(t); }
        if (!ImGui::BeginTabBar("##poe_stashieTabs")) return;
        if (ImGui::BeginTabItem("Rules")) { rules(o, s); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Bag")) { bag(o, s); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Stash")) { stash(o, s); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Maps")) { maps(o); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Running")) { running(o); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }

private:
    std::vector<Tab> m_tabs;
    bool m_live = false;
    int m_selected = -1, m_paint = -1;

    std::string label(const Tab& t) const {
        const auto same = std::count_if(m_tabs.begin(), m_tabs.end(), [&](const Tab& x) { return x.name == t.name; });
        return (t.name.empty() ? std::string("(no name)") : t.name) + (same > 1 ? "  (no. " + std::to_string(t.index + 1) + ")" : "");
    }
    bool tabList(TabRef& ref) {
        bool picked = false;
        for (auto& t : m_tabs) {
            ImGui::PushID(t.index);
            if (ImGui::Selectable(label(t).c_str(), ref.name == t.name && ref.index == t.index)) { ref = {t.name, t.index}; picked = true; }
            ImGui::PopID();
        }
        if (m_tabs.empty()) ImGui::TextDisabled("Open your stash once to list its tabs");
        return picked;
    }
    std::string missing(const TabRef& t) const {
        const int found = resolve(t, m_tabs);
        return m_tabs.empty() || found >= 0 ? "" : found == -2 ? "  (several tabs, choose again)" : "  (not found)";
    }
    void destination(Rule& r) {
        const std::string now = r.action == Action::NotSet ? "Not set" : r.action == Action::Keep ? "Keep in bag"
                              : r.action == Action::Affinity ? "Game affinity" : r.tab.set() ? r.tab.name + missing(r.tab) : "Choose a tab";
        if (!ImGui::BeginCombo("##goes", now.c_str(), ImGuiComboFlags_HeightLarge)) return;
        if (ImGui::Selectable("Not set", r.action == Action::NotSet)) r.action = Action::NotSet;
        if (ImGui::Selectable("Keep in bag", r.action == Action::Keep)) r.action = Action::Keep;
        if (ImGui::Selectable("Game affinity", r.action == Action::Affinity)) r.action = Action::Affinity;
        ImGui::Separator();
        if (tabList(r.tab)) r.action = Action::Tab;
        ImGui::EndCombo();
    }
    void rules(Options& o, const Reading* s) {
        ImGui::TextWrapped("The first rule from the top that fits an item decides. Choose where each rule sends its items. Rules that are \"Not set\" are skipped. Items without a rule stay in the bag.");
        std::vector<int> hits(o.rules.size());
        if (s) for (auto& i : s->bag) if (int n = decide(o.rules, i); n >= 0) ++hits[n];
        int remove = -1, up = -1, copy = -1;
        if (ImGui::BeginTable("##rules", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("On", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("Rule", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            ImGui::TableSetupColumn("In bag", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("Goes to", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            ImGui::TableSetupColumn("##tools", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableHeadersRow();
            for (int n = 0; n < static_cast<int>(o.rules.size()); ++n) {
                auto& r = o.rules[n];
                ImGui::PushID(n);
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::Checkbox("##on", &r.enabled);
                ImGui::TableNextColumn();
                if (ImGui::Selectable((r.name + "##name").c_str(), m_selected == n)) m_selected = m_selected == n ? -1 : n;
                if (r.byPrice) {
                    chaosInput("Chaos or more", r.priceMin);
                    if (s && s->active && !s->pricesLoaded) ImGui::TextWrapped("POEFixer has no prices yet, so this rule fits nothing.");
                }
                if (r.keepBest) ImGui::TextDisabled("the best one stays in the bag");
                ImGui::TableNextColumn(); if (hits[n]) ImGui::Text("%d", hits[n]); else ImGui::TextDisabled("0");
                ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-FLT_MIN); destination(r);
                ImGui::TableNextColumn();
                if (ImGui::SmallButton("Up")) up = n;
                ImGui::SameLine(); if (ImGui::SmallButton("Down")) up = n + 1;
                ImGui::SameLine(); if (ImGui::SmallButton("Copy")) copy = n;
                ImGui::SameLine(); if (ImGui::SmallButton("Delete")) remove = n;
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        const int count = static_cast<int>(o.rules.size());
        if (up > 0 && up < count) {
            std::swap(o.rules[up], o.rules[up - 1]);
            if (m_selected == up) --m_selected; else if (m_selected == up - 1) ++m_selected;
        }
        if (copy >= 0) { auto r = o.rules[copy]; r.name += " copy"; o.rules.insert(o.rules.begin() + copy + 1, r); m_selected = copy + 1; }
        if (remove >= 0) { o.rules.erase(o.rules.begin() + remove); m_selected = -1; }
        // At the top: a new rule is usually more specific than the ones that exist.
        if (ImGui::Button("Add rule at the top")) { o.rules.insert(o.rules.begin(), Rule{}); m_selected = 0; }
        ImGui::SameLine();
        if (ImGui::Button("Add the standard rules")) { auto more = starterRules(); o.rules.insert(o.rules.end(), more.begin(), more.end()); }
        if (m_selected >= 0 && m_selected < static_cast<int>(o.rules.size())) editor(o.rules[m_selected]);
        else ImGui::TextDisabled("Click a rule's name to edit it.");
    }
    static void tri(const char* name, int& v) {
        const char* names[] = {"Any", "Yes", "No"};
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        ImGui::Combo(name, &v, names, 3);
    }
    static void range(const char* from, const char* to, int& a, int& b) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8); ImGui::InputInt(from, &a); ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8); ImGui::InputInt(to, &b);
        a = std::clamp(a, 0, 100); b = std::clamp(b, 0, 100);
    }
    void editor(Rule& r) {
        ImGui::PushID("editor");
        ImGui::SeparatorText("Edit rule");
        input("Name", r.name);
        std::string groups;
        for (int g = 0; g < kGroupCount; ++g) if (r.groups >> g & 1) groups += (groups.empty() ? "" : ", ") + std::string(kGroups[g].label);
        if (ImGui::BeginCombo("Item groups", groups.empty() ? "Any" : groups.c_str(), ImGuiComboFlags_HeightLarge)) {
            for (int g = 0; g < kGroupCount; ++g) {
                bool on = r.groups >> g & 1;
                if (static_cast<Group>(g) != Group::Quest && ImGui::Checkbox(kGroups[g].label, &on)) r.groups ^= 1ull << g;
            }
            ImGui::EndCombo();
        }
        input("Name contains", r.nameHas, "for example: Sapphire | Ruby");
        input("Class contains", r.classHas, "for example: Wands | Sceptres");
        input("Modifier contains", r.modHas, "internal names, see a dump file");
        ImGui::TextUnformatted("Rarity (none ticked = any):");
        const char* rarities[] = {"Normal", "Magic", "Rare", "Unique"};
        for (int i = 0; i < 4; ++i) { ImGui::SameLine(); ImGui::CheckboxFlags(rarities[i], &r.rarities, 1 << i); }
        range("Item level from", "to##level", r.levelMin, r.levelMax);
        range("Waystone tier from", "to##tier", r.tierMin, r.tierMax);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        if (ImGui::InputInt("Stack of at least", &r.stackMin)) r.stackMin = std::clamp(r.stackMin, 0, 100000);
        ImGui::TextDisabled("0 = no limit");
        ImGui::Checkbox("Only items with a known price of at least", &r.byPrice);
        if (r.byPrice) {
            ImGui::SameLine(); chaosInput("Chaos", r.priceMin);
            ImGui::Checkbox("Count the value of the whole stack", &r.wholeStack);
        }
        if (r.groups & bit(Group::Waystones)) {
            ImGui::Checkbox("Keep the best waystone in the bag", &r.keepBest);
            if (r.keepBest) ImGui::TextWrapped("The best one has the most modifiers. If several have the same number, item rarity decides, then monster effectiveness, then tier.");
        }
        tri("Identified", r.identified); ImGui::SameLine(); tri("Corrupted", r.corrupted);
        if (r.action == Action::Tab) {
            const auto now = r.overflow.set() ? r.overflow.name + missing(r.overflow) : std::string("None");
            if (ImGui::BeginCombo("When the tab is full, use", now.c_str(), ImGuiComboFlags_HeightLarge)) {
                if (ImGui::Selectable("None", !r.overflow.set())) r.overflow = {};
                tabList(r.overflow);
                ImGui::EndCombo();
            }
        }
        ImGui::PopID();
    }
    void bag(Options& o, const Reading* s) {
        ImGui::TextWrapped("Items that touch a red cell always stay in the bag. Click or drag to change cells.");
        const float gap = 2, cell = std::max(8.f, std::min(ImGui::GetFrameHeight() * 1.2f, std::floor((ImGui::GetContentRegionAvail().x - gap * kCols) / kCols)));
        const auto origin = ImGui::GetCursorScreenPos(), mouse = ImGui::GetIO().MousePos;
        ImGui::InvisibleButton("##cells", {kCols * (cell + gap), kRows * (cell + gap)});
        const int cx = static_cast<int>(std::floor((mouse.x - origin.x) / (cell + gap))), cy = static_cast<int>(std::floor((mouse.y - origin.y) / (cell + gap)));
        const bool valid = cx >= 0 && cy >= 0 && cx < kCols && cy < kRows;
        if (ImGui::IsItemActivated() && valid) m_paint = !o.keepCells[cy][cx];
        if (!ImGui::IsItemActive()) m_paint = -1;
        if (m_paint >= 0 && valid) o.keepCells[cy][cx] = m_paint == 1;
        auto* dl = ImGui::GetWindowDrawList();
        for (int y = 0; y < kRows; ++y)
            for (int x = 0; x < kCols; ++x) {
                const ImVec2 a(origin.x + x * (cell + gap), origin.y + y * (cell + gap));
                dl->AddRectFilled(a, {a.x + cell, a.y + cell}, o.keepCells[y][x] ? IM_COL32(178, 64, 56, 230) : IM_COL32(64, 132, 76, 200), 2);
            }
        ImGui::SeparatorText("Items in your bag");
        if (!s || !s->bagOpen) { ImGui::TextDisabled("Open your inventory in game to see how each item is sorted."); return; }
        if (!ImGui::BeginTable("##items", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) return;
        for (auto title : {"Item", "Group", "Chaos", "Rule", "Goes to"}) ImGui::TableSetupColumn(title);
        ImGui::TableHeadersRow();
        const auto verdicts = judge(s->bag, o.rules, m_tabs, [&](int x, int y) { return o.isProtected(x, y); });
        for (size_t k = 0; k < s->bag.size(); ++k) {
            const auto& i = s->bag[k];
            const auto& v = verdicts[k];
            const int n = v.rule;
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted((i.unique.empty() ? i.name : i.unique + ", " + i.name).c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(groupLabel(i.group));
            ImGui::TableNextColumn(); ImGui::TextUnformatted(i.price < 0 ? "-" : chaosText(i.value(true)).c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(n < 0 ? "none" : o.rules[n].name.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(v.fate == Fate::ProtectedCell ? "stays, protected cell" : v.fate == Fate::MissingTab ? "stays, tab not found"
                : v.fate == Fate::BestWaystone ? "stays, best waystone" : v.fate != Fate::Moves ? "stays" : v.tab < 0 ? "game affinity" : o.rules[n].tab.name.c_str());
        }
        ImGui::EndTable();
    }
    std::vector<std::string> inside(const Options& o, const std::string& folder) const {
        auto it = o.knownFolders.find(folder);
        return it == o.knownFolders.end() ? std::vector<std::string>{} : it->second;
    }
    // Every known tab and folder once, folders with their tabs below them. `each(path, depth)`.
    template <class F> void tree(const Options& o, F each) const {
        std::vector<std::string> done;
        for (auto& t : m_tabs) {
            if (std::find(done.begin(), done.end(), t.name) != done.end()) continue;
            done.push_back(t.name);
            each(TabPath{t.name}, 0);
            for (auto& n : inside(o, t.name)) each(TabPath{t.name, n}, 1);
        }
    }
    void stash(Options& o, const Reading* s) {
        ImGui::SeparatorText("Take items from the stash");
        ImGui::Checkbox("Show a Transfer button above the search box of the stash", &o.showTake);
        ImGui::TextWrapped("It takes what the open tab shows into your bag, as far as it fits. With a search it takes only the items the game highlights.");
        ImGui::TextUnformatted("Leave these tabs alone (no button, nothing is taken):");
        ImGui::Checkbox("The game's currency tab, whatever its name is", &o.skipCurrencyTab);
        if (ImGui::BeginChild("##blocked", {0, ImGui::GetFrameHeightWithSpacing() * 8}, ImGuiChildFlags_Borders)) {
            if (m_tabs.empty()) ImGui::TextDisabled("Open your stash once to list its tabs");
            int id = 0;
            tree(o, [&](const TabPath& p, int depth) {
                ImGui::PushID(id++);
                if (depth) ImGui::Indent();
                auto it = std::find(o.takeBlocked.begin(), o.takeBlocked.end(), p);
                const bool whole = depth && std::find(o.takeBlocked.begin(), o.takeBlocked.end(), TabPath{p.front()}) != o.takeBlocked.end();
                bool on = whole || it != o.takeBlocked.end();
                ImGui::BeginDisabled(whole);
                if (ImGui::Checkbox((p.back().empty() ? "(no name)" : p.back() + (!depth && !inside(o, p.front()).empty() ? "  (whole folder)" : "")).c_str(), &on)) {
                    if (on) o.takeBlocked.push_back(p); else o.takeBlocked.erase(it);
                }
                ImGui::EndDisabled();
                if (depth) ImGui::Unindent();
                ImGui::PopID();
            });
            // A renamed or deleted tab must stay visible, or its entry could never be removed.
            for (size_t n = 0; n < o.takeBlocked.size(); ++n) {
                bool known = false, on = true;
                tree(o, [&](const TabPath& p, int) { known = known || p == o.takeBlocked[n]; });
                ImGui::PushID(1000 + static_cast<int>(n));
                if (!known && !m_tabs.empty() && ImGui::Checkbox((pathText(o.takeBlocked[n]) + "  (not found)").c_str(), &on)) o.takeBlocked.erase(o.takeBlocked.begin() + n--);
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        ImGui::TextDisabled("Tabs inside a folder appear here after you have opened the folder once.");
        if (s && s->stashOpen() && !s->stash.path.empty()) ImGui::Text("Open now: %s", pathText(s->stash.path).c_str());
        ImGui::SliderInt("Move left or right##take", &o.takeX, -600, 600, "%d px", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderInt("Move up or down##take", &o.takeY, -400, 400, "%d px", ImGuiSliderFlags_AlwaysClamp);

        ImGui::SeparatorText("Search buttons");
        ImGui::Checkbox("Show search buttons below \"Highlight Items\"", &o.showSearches);
        ImGui::TextWrapped("A click types the text into the search box, a second click empties the box. The text can use everything the game's search knows, regular expressions included, up to 250 characters.");
        int remove = -1, up = -1;
        if (ImGui::BeginTable("##searches", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Button", ImGuiTableColumnFlags_WidthStretch, .7f);
            ImGui::TableSetupColumn("Search text", ImGuiTableColumnFlags_WidthStretch, 1.6f);
            ImGui::TableSetupColumn("Shows in", ImGuiTableColumnFlags_WidthStretch, .9f);
            ImGui::TableSetupColumn("##tools", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableHeadersRow();
            for (int n = 0; n < static_cast<int>(o.searches.size()); ++n) {
                auto& b = o.searches[n];
                ImGui::PushID(n);
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-FLT_MIN); input("##label", b.label, "Name");
                ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-FLT_MIN); input("##text", b.text, "Search text");
                if (wideLength(b.text) > kSearchMax) ImGui::TextWrapped("Too long, the game takes 250 characters.");
                ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::BeginCombo("##tab", b.tab.empty() ? "Maps tab" : pathText(b.tab).c_str(), ImGuiComboFlags_HeightLarge)) {
                    if (ImGui::Selectable("Maps tab", b.tab.empty())) b.tab.clear();
                    int id = 0;
                    tree(o, [&](const TabPath& p, int) { ImGui::PushID(id++); if (ImGui::Selectable(pathText(p).c_str(), b.tab == p)) b.tab = p; ImGui::PopID(); });
                    ImGui::EndCombo();
                }
                ImGui::TableNextColumn();
                if (ImGui::SmallButton("Up")) up = n;
                ImGui::SameLine(); if (ImGui::SmallButton("Down")) up = n + 1;
                ImGui::SameLine(); if (ImGui::SmallButton("Delete")) remove = n;
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (up > 0 && up < static_cast<int>(o.searches.size())) std::swap(o.searches[up], o.searches[up - 1]);
        if (remove >= 0) o.searches.erase(o.searches.begin() + remove);
        if (ImGui::Button("Add a button")) o.searches.push_back({"New", "", {}});
        ImGui::SameLine(); if (ImGui::Button("Add \"6 Mods\"")) o.searches.push_back(sixMods());
        ImGui::TextWrapped("\"Maps tab\" is a tab with \"map\" or \"waystone\" in its name, or one that mostly holds waystones. \"6 Mods\" finds waystones without revives, which are those with six or more modifiers. It needs the game in English.");
    }
    void maps(Options& o) {
        ImGui::Checkbox("Show the \"Juice Map\" button under the bag", &o.showJuice);
        ImGui::TextWrapped("It shows while the game's currency tab is open and a waystone in your bag has fewer than six modifiers. A click uses orbs from that tab until the waystone has six. One click finishes one waystone. Move the mouse or click to stop it.");
        ImGui::BulletText("Normal: Orb of Transmutation");
        ImGui::BulletText("Magic with one modifier: Orb of Augmentation");
        ImGui::BulletText("Magic with two modifiers: Regal Orb");
        ImGui::BulletText("Rare: Exalted Orb, until it has six");
        ImGui::TextWrapped("Greater and Perfect orbs are never used. Unique, corrupted, mirrored and unidentified waystones are left alone. With several waystones the one with the most modifiers comes first, point at the button to see which.");
        ImGui::SliderInt("Move left or right##juice", &o.juiceX, -600, 600, "%d px", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderInt("Move up or down##juice", &o.juiceY, -400, 400, "%d px", ImGuiSliderFlags_AlwaysClamp);
    }
    void key(const char* name, int& value) {
        ImGui::PushID(name);
        ImGui::Text("%s: %s", name, capture.target == &value ? "press a key, Escape cancels" : keyName(value).c_str());
        ImGui::SameLine(); if (ImGui::SmallButton("Set")) capture.begin(&value);
        ImGui::SameLine(); if (ImGui::SmallButton("Clear")) value = 0;
        ImGui::PopID();
    }
    void running(Options& o) {
        ImGui::Checkbox("Preview only: Transfer shows where items would go and clicks nothing", &o.previewOnly);
        ImGui::Checkbox("Always show the target tab on items while the stash is open", &o.showTargets);
        ImGui::SeparatorText("Start and stop");
        ImGui::Checkbox("Show the Transfer button", &o.showButton);
        key("Transfer key", o.runKey);
        key("Stop key", o.stopKey);
        capture.update();
        ImGui::TextWrapped("The Transfer key also stops a run.");
        ImGui::TextWrapped("Any click of yours stops a run, and so does moving the mouse by more than 15 pixels. A slight touch does not count.");
        ImGui::SeparatorText("Tabs");
        ImGui::Checkbox("Ignore the game's tab affinities (Ctrl+Shift+click)", &o.ignoreAffinity);
        ImGui::Checkbox("Go back to the tab that was open before", &o.returnToTab);
        ImGui::SeparatorText("Timing: raise these if items are skipped");
        ImGui::SliderInt("Between items", &o.clickDelay, 10, 500, "%d ms", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderInt("After each click", &o.afterClick, 0, 500, "%d ms", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderInt("Cursor settle", &o.cursorSettle, 0, 200, "%d ms", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderInt("After a tab opens", &o.tabSettle, 50, 1000, "%d ms", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::Button("Reset timing")) { const Options d; o.clickDelay = d.clickDelay; o.afterClick = d.afterClick; o.cursorSettle = d.cursorSettle; o.tabSettle = d.tabSettle; }
        ImGui::SeparatorText("Button");
        ImGui::SliderInt("Size", &o.scalePct, 70, 160, "%d%%", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderInt("Move left or right", &o.offsetX, -600, 600, "%d px", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderInt("Move up or down", &o.offsetY, -400, 400, "%d px", ImGuiSliderFlags_AlwaysClamp);
    }
};
}
