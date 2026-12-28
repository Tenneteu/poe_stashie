// Reads the open stash window: the open tab inside a folder, the "Highlight Items" row and the items on screen.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
// The choice of the stash inventory and the item positions follow Quick Stash (Copyright (C) Omer Faruk ARPA
// and POEFixer contributors, GPL-3.0).
#pragma once
#include "Take.h"
#include "../third_party/quickstash/GameHighlight.h"
#include "plugin_sdk/PluginSDK.h"
#include <Windows.h>
#include <chrono>

namespace stashie {
using namespace PluginSDK;

inline std::string trimmed(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// Reader thread only.
class StashUi {
public:
    explicit StashUi(const Context* ctx) : m_ctx(ctx) {}
    void reset() { m_control = 0; m_judge.Reset(); }

    // `active`: name of the open tab in the main row. `bagX`: left edge of the bag, everything right of it is no stash.
    StashView read(const std::vector<Inventory>& all, const std::string& active, bool activeKnown, float bagX, bool judge) {
        StashView v;
        findControl();
        if (m_control) { readPath(v, active, activeKnown); readSearch(v); }
        if (v.path.empty() && activeKnown) v.path = {active};
        RECT client{};
        const HWND window = m_ctx->Game.GetGameWindow();
        if (!window || !GetClientRect(window, &client)) client = {0, 0, 0, 0};
        const auto onScreen = [&](const Box& b) {
            const float x = b.x + b.w * .5f, y = b.y + b.h * .5f;
            return b.set() && x >= 0 && y >= 0 && x < bagX && (client.right <= 0 || (x < client.right && y < client.bottom)) && (!v.panel.set() || v.panel.has(x, y));
        };
        for (auto& inv : all) {
            const char* raw = m_ctx->Inventory.GetName(inv.InventoryId);
            const std::string name = raw ? raw : "";
            // The host names the player's slots and the game's other windows; stash tabs only have a number.
            if (!inv.Grid.Valid || inv.Items.empty() || IsGuildStashInventory(inv)) continue;
            if (!name.starts_with("Inventory_") && name.find("Stash") == std::string::npos) continue;
            std::vector<StashItem> items;
            const bool ownRects = std::any_of(inv.Items.begin(), inv.Items.end(), [](const InventoryItem& i) { return i.ScreenValid; });
            const bool grid = !ownRects && inv.TotalBoxesY >= 6 && inv.Grid.CellSize > 0;
            for (auto& i : inv.Items) {
                StashItem o;
                if (ownRects && i.ScreenValid) o.box = {i.ScreenX, i.ScreenY, i.ScreenW, i.ScreenH};
                else if (grid) {
                    const float cell = inv.Grid.CellSize;
                    o.box = {inv.Grid.GridScreenX + i.SlotX * cell, inv.Grid.GridScreenY + i.SlotY * cell, std::max(1, i.Width) * cell, std::max(1, i.Height) * cell};
                }
                if (!onScreen(o.box)) continue;
                auto& t = o.item;
                t.address = i.Address; t.x = i.SlotX; t.y = i.SlotY; t.w = i.Width; t.h = i.Height; t.stack = i.StackCount;
                t.path = i.Path; t.name = i.BaseTypeName; t.unique = i.UniqueName;
                items.push_back(std::move(o));
            }
            if (items.size() <= v.items.size()) continue;
            v.id = inv.InventoryId; v.w = inv.TotalBoxesX; v.h = inv.TotalBoxesY;
            v.hidden = static_cast<int>(inv.Items.size() - items.size());
            v.items = std::move(items);
        }
        for (auto& i : v.items) classify(i.item);
        if (v.text.empty() || !judge) { m_judge.Reset(); v.highlight = v.text.empty() ? Highlight::None : Highlight::Pending; return v; }
        std::vector<uintptr_t> addresses;
        for (auto& i : v.items) addresses.push_back(i.item.address);
        const auto r = m_judge.Read(m_ctx, addresses, v.text, std::chrono::steady_clock::now());
        v.why = r.why;
        v.highlight = r.verdict == QuickStashGame::GameVerdict::Ready ? Highlight::Ready
                    : r.verdict == QuickStashGame::GameVerdict::Pending || v.items.empty() ? Highlight::Pending : Highlight::Unreadable;
        for (auto& i : v.items) i.matched = r.matched.contains(i.item.address);
        return v;
    }

private:
    const Context* m_ctx;
    uintptr_t m_control = 0;                  // the element "stash_control"
    QuickStashGame::GameHighlightReader m_judge;

    Box box(uintptr_t a) const { Box b; return m_ctx->Ui.ComputeScreenRect(a, b.x, b.y, b.w, b.h) ? b : Box{}; }
    uintptr_t named(uintptr_t root, const char* name, int depth) const {
        auto found = m_ctx->Ui.FindElements(root, name, UiMatchKind::ControlName, depth, true, 1);
        return found.empty() ? 0 : found.front();
    }
    void findControl() {
        if (m_control && m_ctx->Ui.IsVisible(m_control) && m_ctx->Ui.GetControlName(m_control) == "stash_control") return;
        m_control = named(0, "stash_control", 6);
    }
    // Every row of tabs is a "buttons_container". The game draws the selected tab last, over the "fade_bar".
    void readPath(StashView& v, const std::string& active, bool activeKnown) const {
        uintptr_t at = m_control;
        for (int level = 0; level < 4; ++level) {
            const auto row = named(at, "buttons_container", 6);
            if (!row) return;
            std::string selected;
            std::vector<std::pair<float, std::string>> names;
            bool passed = false, found = false;
            for (auto child : m_ctx->Ui.GetChildren(row)) {
                if (!m_ctx->Ui.IsVisible(child)) continue;
                if (m_ctx->Ui.GetControlName(child) == "fade_bar") { passed = true; continue; }
                const auto label = named(child, "label", 3);
                if (!label) continue;
                const auto text = m_ctx->Ui.GetText(label);
                names.push_back({box(child).x, text});
                if (passed) { selected = text; found = true; }
            }
            // The host's own answer about the main row has the last word.
            if (!found || (!level && activeKnown && selected != active)) return;
            v.path.push_back(selected);
            if (level == 1) {
                std::sort(names.begin(), names.end());
                for (auto& n : names) v.inFolder.push_back(n.second);
            }
            at = 0;
            for (auto child : m_ctx->Ui.GetChildren(m_ctx->Ui.Read(row).ParentAddress))
                if (m_ctx->Ui.GetControlName(child) == "pages_container") at = child;
            if (!at) return;
        }
    }
    // Two levels above stash_control is the stash window. One of its rows holds a text and, to the right of it, the box.
    void readSearch(StashView& v) const {
        const auto area = m_ctx->Ui.Read(m_control).ParentAddress;
        const auto window = area ? m_ctx->Ui.Read(area).ParentAddress : 0;
        if (!window) return;
        v.panel = box(area);
        for (auto row : m_ctx->Ui.GetChildren(window)) {
            if (row == area || !m_ctx->Ui.IsVisible(row)) continue;
            Box label;
            for (auto child : m_ctx->Ui.GetChildren(row)) {
                if (!m_ctx->Ui.IsVisible(child)) continue;
                const auto b = box(child);
                if (!label.set()) { if (b.w > 20 && !trimmed(m_ctx->Ui.GetText(child)).empty()) label = b; continue; }
                const auto parts = m_ctx->Ui.GetChildren(child);
                if (parts.empty() || b.x < label.x + label.w * .5f || std::abs(b.y + b.h * .5f - label.y - label.h * .5f) > label.h) continue;
                v.label = label; v.search = b; v.field = box(parts[0]);
                if (parts.size() > 1 && m_ctx->Ui.IsVisible(parts[1])) v.clear = box(parts[1]);
                v.text = trimmed(textIn(child, 0));
                if (v.text.starts_with("Type keywords")) v.text.clear();   // the hint of an empty box
                return;
            }
        }
    }
    std::string textIn(uintptr_t at, int depth) const {
        if (auto t = m_ctx->Ui.GetText(at); !t.empty()) return t;
        if (depth < 3) for (auto child : m_ctx->Ui.GetChildren(at))
            if (m_ctx->Ui.IsVisible(child)) if (auto t = textIn(child, depth + 1); !t.empty()) return t;
        return {};
    }
};
}
