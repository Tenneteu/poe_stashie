// The open stash tab: what it shows, whether items may be taken from it, and what fits into the bag.
// Pure logic, no host calls.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
// Which on-screen inventory is the stash, and where its items are, follows Quick Stash's
// PanelDetector.h and WithdrawPlanner.cpp (Copyright (C) Omer Faruk ARPA and POEFixer contributors, GPL-3.0).
#pragma once
#include "Rules.h"
#include <cmath>
#include <map>

namespace stashie {
inline constexpr int kCols = 12, kRows = 5;
struct Box {
    float x = 0, y = 0, w = 0, h = 0;
    bool set() const { return w > 0 && h > 0; }
    bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};
struct StashItem { Item item; Box box; bool matched = false; };
enum class Highlight { None, Unreadable, Pending, Ready };   // None: no search text
// Names from the outside in: {"Currencies", "$"} is the tab "$" in the folder "Currencies".
using TabPath = std::vector<std::string>;

struct StashView {
    int id = -1, w = 0, h = 0;            // the inventory on screen, -1 = none with items
    std::vector<StashItem> items;         // only those on screen
    int hidden = 0;                       // items of the inventory that are not on screen
    TabPath path;                         // the open tab, empty = unknown
    std::vector<std::string> inFolder;    // tabs of the open folder, from left to right
    Box panel, label, search, field, clear;   // the stash window and its "Highlight Items" row
    std::string text;                     // what is typed there
    Highlight highlight = Highlight::None;
    std::string why;                      // for dump files: why the highlighting is not ready
};

inline std::string pathText(const TabPath& p) {
    std::string s;
    for (auto& n : p) s += (s.empty() ? "" : " > ") + (n.empty() ? std::string("(no name)") : n);
    return s;
}
// One is the start of the other. An open folder whose inner tab could not be read counts as each of its tabs.
inline bool samePath(const TabPath& a, const TabPath& b) {
    return !a.empty() && !b.empty() && std::equal(a.begin(), a.begin() + std::min(a.size(), b.size()), b.begin());
}
// The game's special currency tab: one row list of 53 x 4 places (seen in 1.0.1), whatever its name is.
inline bool isCurrencyTab(const StashView& v) { return v.w == 53 && v.h == 4; }
inline bool isMapTab(const StashView& v) {
    if (!v.path.empty()) {
        const auto name = lower(v.path.front());
        if (name.find("map") != std::string::npos || name.find("waystone") != std::string::npos) return true;
    }
    const auto maps = std::count_if(v.items.begin(), v.items.end(), [](const StashItem& i) { return i.item.group == Group::Waystones; });
    return maps > 0 && maps * 2 > static_cast<long long>(v.items.size());
}
inline bool takeAllowed(const StashView& v, const std::vector<TabPath>& blocked, bool skipCurrency) {
    if (skipCurrency && isCurrencyTab(v)) return false;
    if (v.path.empty()) return blocked.empty();
    return std::none_of(blocked.begin(), blocked.end(), [&](const TabPath& b) { return samePath(b, v.path); });
}

struct TakePlan {
    std::vector<StashItem> items;   // in click order
    int wanted = 0;                 // before looking at the room in the bag
    bool filtered = false, ready = true;
};
struct BagGrid {
    bool used[kRows][kCols]{};
    explicit BagGrid(const std::vector<Item>& bag) { for (auto& i : bag) mark(i.x, i.y, i.w, i.h); }
    void mark(int x, int y, int w, int h) {
        for (int r = std::max(0, y); r < std::min(kRows, y + std::max(1, h)); ++r)
            for (int c = std::max(0, x); c < std::min(kCols, x + std::max(1, w)); ++c) used[r][c] = true;
    }
    bool freeAt(int x, int y, int w, int h) const {
        if (x + w > kCols || y + h > kRows) return false;
        for (int r = y; r < y + h; ++r) for (int c = x; c < x + w; ++c) if (used[r][c]) return false;
        return true;
    }
    // Down each column from the left, as the game fills the bag.
    bool place(int w, int h) {
        w = std::max(1, w); h = std::max(1, h);
        for (int x = 0; x < kCols; ++x) for (int y = 0; y < kRows; ++y) if (freeAt(x, y, w, h)) { mark(x, y, w, h); return true; }
        return false;
    }
};
// What a click on the button takes: everything on screen, or with a search only what the game highlights,
// as far as it fits. A stack counts as needing its own cell even if it could join one in the bag.
inline TakePlan takePlan(const StashView& v, const std::vector<Item>& bag) {
    TakePlan p;
    p.filtered = !v.text.empty();
    p.ready = !p.filtered || v.highlight == Highlight::Ready;
    if (!p.ready) return p;
    auto items = v.items;
    // Cell by cell, down each column.
    std::stable_sort(items.begin(), items.end(), [](const StashItem& a, const StashItem& b) {
        return std::make_pair(std::lround(a.box.x), std::lround(a.box.y)) < std::make_pair(std::lround(b.box.x), std::lround(b.box.y));
    });
    BagGrid grid(bag);
    for (auto& i : items) {
        if (p.filtered && !i.matched) continue;
        ++p.wanted;
        if (grid.place(i.item.w, i.item.h)) p.items.push_back(i);
    }
    return p;
}
}
