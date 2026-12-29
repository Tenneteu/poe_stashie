// Reads the bag, the stash tabs and item details on a plugin-owned thread and publishes snapshots.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
// The split into "ask the host" and "take the answer a little later" follows Quick Stash's scanner
// (Copyright (C) Omer Faruk ARPA and POEFixer contributors, GPL-3.0).
#pragma once
#include "Rules.h"
#include "StashUi.h"
#include <atomic>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

namespace stashie {
using namespace PluginSDK;

struct InventoryInfo { int id = 0, w = 0, h = 0, items = 0; bool open = false; std::string name; };
struct Reading {
    uint64_t seq = 0, askedAt = 0, at = 0, area = 0;    // GetTickCount64 times; askedAt: before the host was asked
    bool active = false;       // in game, game in front
    bool bagKnown = false, bagOpen = false;
    float gridX = 0, gridY = 0, cell = 0;
    std::vector<Item> bag;
    int stashStatus = -2;      // StashTabList::Status of the player's own stash: >= 0 open, -1 closed, -2 unsupported
    std::vector<Tab> tabs;
    Tab toggle;
    int activeTab = -1;        // tab index, -1 when the host cannot tell
    int cursorItems = 0;       // items held on the cursor
    std::vector<InventoryInfo> inventories;
    bool pricesLoaded = false;
    StashView stash;           // the open tab
    bool stashOpen() const { return stashStatus >= 0; }
};
using ReadingPtr = std::shared_ptr<const Reading>;

inline Tab toTab(const StashTab& t) { return {t.Index, t.IsActive, t.OnScreen, t.X, t.Y, t.W, t.H, t.Name}; }

class Reader {
public:
    explicit Reader(const Context* ctx) : m_ctx(ctx), m_ui(ctx) {}
    ~Reader() { stop(); }
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;
    void start() {
        if (m_thread.joinable()) return;
        m_stop = false;
        m_faults = 0;
        m_details.clear();
        m_thread = std::thread([this] { loop(); });
    }
    // After this returns the thread makes no host call.
    void stop() {
        { std::lock_guard lock(m_mutex); m_stop = true; }
        m_wake.notify_all();
        if (m_thread.joinable()) m_thread.join();
        std::lock_guard lock(m_mutex);
        m_latest.reset();
    }
    bool running() const { return m_thread.joinable(); }
    void setFast(bool on) { m_fast = on; if (on) m_wake.notify_all(); }
    void setCrafting(bool on) { m_crafting = on; }   // waystones change: read them anew every time
    void setJudging(bool on) { m_judging = on; }     // whether the game's highlighting is read
    ReadingPtr latest() const { std::lock_guard lock(m_mutex); return m_latest; }
    int faults() const { return m_faults; }

private:
    struct Details {
        ItemMods mods;
        int itemRarity = 0, effectiveness = 0;
        uint64_t at = 0, pricedAt = 0, priceRevision = 0;
        float price = -1;
    };
    // Rows of the game's stat table for a waystone's totals in PoE2 1.0.1 (map_item_drop_rarity_+%_final_from_map
    // and map_monster_potency_+%_final_from_map). A game patch can move them. They only break ties.
    static constexpr int kStatItemRarity = 8103, kStatEffectiveness = 8106;
    const Context* m_ctx;
    std::thread m_thread;
    mutable std::mutex m_mutex;     // never held during a host call
    std::condition_variable m_wake;
    bool m_stop = false;
    std::atomic<bool> m_fast{false}, m_judging{true}, m_crafting{false};
    std::atomic<int> m_faults{0};
    ReadingPtr m_latest;
    // Reader thread only.
    uint64_t m_seq = 0, m_asked = 0, m_area = 0;
    bool m_ready = false, m_openPanel = false;
    std::map<std::string, Details> m_details;
    StashUi m_ui;

    bool wait(int ms, bool wakeForRun) {
        std::unique_lock lock(m_mutex);
        const bool wasFast = m_fast;
        m_wake.wait_for(lock, std::chrono::milliseconds(ms), [&] { return m_stop || (wakeForRun && !wasFast && m_fast); });
        return !m_stop;
    }
    void loop() {
        for (;;) {
            m_ready = false;
            bool ok = guarded(this, &Reader::ask);
            if (ok && m_ready) {
                if (!wait(40, false)) return;       // the host answers a scan request within about this time
                ok = guarded(this, &Reader::take);
            }
            if (!ok) { ++m_faults; m_details.clear(); m_ui.reset(); }
            if (!ok || !m_ready) publish(std::make_shared<Reading>());
            if (!wait(!ok ? 2000 : m_fast ? 20 : m_openPanel ? 110 : 250, true)) return;
        }
    }
    // The host guards only its own calls into the plugin, not this thread.
    static bool guarded(Reader* self, void (Reader::*step)()) {
        __try { return self->caught(step); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    bool caught(void (Reader::*step)()) { try { (this->*step)(); return true; } catch (...) { return false; } }

    void ask() {
        m_openPanel = m_openPanel && m_ctx->Game.IsInGame();
        if (!m_ctx->Game.IsInGame() || !m_ctx->Game.IsForeground()) return;
        m_asked = GetTickCount64();
        m_ctx->Inventory.Scan(-1);
        m_ready = true;
    }
    static bool begins(const char* name, const char* with) { return name && !strncmp(name, with, strlen(with)); }
    void take() {
        auto s = std::make_shared<Reading>();
        s->active = true;
        s->askedAt = m_asked;
        s->area = m_ctx->Game.GetAreaChangeCounter();
        if (s->area != m_area) { m_area = s->area; m_details.clear(); }
        auto all = m_ctx->Inventory.GetAll();
        const Inventory* bag = nullptr;
        for (auto& i : all) {
            const char* name = m_ctx->Inventory.GetName(i.InventoryId);
            const std::string n = name ? name : "";
            s->inventories.push_back({i.InventoryId, i.TotalBoxesX, i.TotalBoxesY, static_cast<int>(i.Items.size()), i.Grid.Valid, n});
            if (begins(n.c_str(), "Cursor")) s->cursorItems += static_cast<int>(i.Items.size());
            if (!bag && (n == "MainInventory1" || n == "Main Inventory" || n == "Backpack" || n == "Player Inventory")) bag = &i;
        }
        if (bag) {
            s->bagKnown = true;
            s->bagOpen = bag->Grid.Valid && bag->Grid.CellSize > 0;
            s->gridX = bag->Grid.GridScreenX; s->gridY = bag->Grid.GridScreenY; s->cell = bag->Grid.CellSize;
        }
        s->pricesLoaded = m_ctx->Prices.GetStatus().loaded;
        const auto revision = m_ctx->Prices.GetRevision();
        if (s->bagOpen) for (auto& i : bag->Items) s->bag.push_back(read(i, s->pricesLoaded, revision));
        auto tabs = m_ctx->Game.EnumerateStashTabs(StashDomain::Own);
        s->stashStatus = tabs.Status;
        s->toggle = toTab(tabs.Toggle);
        for (auto& t : tabs.Tabs) {
            s->tabs.push_back(toTab(t));
            if (t.IsActive == 1) s->activeTab = t.Index;
        }
        if (s->bagOpen && s->stashOpen()) {
            const Tab* open = nullptr;
            for (auto& t : s->tabs) if (t.index == s->activeTab) open = &t;
            s->stash = m_ui.read(all, open ? open->name : "", open != nullptr, s->gridX, m_judging);
        } else m_ui.reset();
        m_openPanel = s->bagOpen;
        if (!s->bagOpen) m_details.clear();
        publish(std::move(s));
    }
    // The price of one piece in Chaos, looked up by what the item is and not by its name on screen.
    float priceOf(const Item& o, const ItemMods& mods) const {
        std::string english;
        auto p = m_ctx->Prices.LookupPriceByItem(o.address, &english);
        if (english.empty() && !m_ctx->Prices.CanLookupByItem()) p = m_ctx->Prices.LookupPrice(o.unique.empty() ? o.name : o.unique);
        if (!p.found || !(p.chaos > 0)) return -1;
        // These categories hold unique items. A rare on the same base must not get the unique's price.
        const auto category = lower(p.category);
        for (auto only : {"accessory", "armour", "flask", "jewel", "map", "weapon", "sanctum"})
            if (category == only && !(mods.Valid && mods.Rarity == 3)) return -1;
        return p.chaos;
    }
    Item read(const InventoryItem& i, bool pricesLoaded, uint64_t priceRevision) {
        Item o;
        o.address = i.Address; o.x = i.SlotX; o.y = i.SlotY; o.w = i.Width; o.h = i.Height; o.stack = i.StackCount;
        o.path = i.Path; o.name = i.BaseTypeName; o.unique = i.UniqueName;
        classify(o);
        // Details are read again every second: crafting changes an item in place. Not during a run.
        auto& d = m_details[std::to_string(i.Address) + "/" + std::to_string(i.SlotX) + "/" + std::to_string(i.SlotY) + i.Path];
        const auto now = GetTickCount64();
        if (i.Address && (!d.at || (now - d.at >= 1000 && !m_fast) || (m_crafting && o.group == Group::Waystones))) {
            d.mods = m_ctx->Inventory.ReadItemMods(i.Address);
            d.at = now;
            d.itemRarity = d.effectiveness = 0;
            if (o.group == Group::Waystones) for (auto& [stat, value] : m_ctx->Inventory.ReadItemAggregatedStats(i.Address)) {
                if (stat == kStatItemRarity) d.itemRarity = value;
                if (stat == kStatEffectiveness) d.effectiveness = value;
            }
        }
        if (!pricesLoaded) { d.price = -1; d.pricedAt = 0; }
        else if (i.Address && (!d.pricedAt || d.priceRevision != priceRevision || (now - d.pricedAt >= 10000 && !m_fast))) {
            d.price = priceOf(o, d.mods);
            d.pricedAt = now;
            d.priceRevision = priceRevision;
        }
        o.price = d.price;
        o.detailsRead = d.mods.Valid;
        if (d.mods.Valid) {
            o.level = d.mods.ItemLevel;
            // Only magic, rare and unique items can be unidentified. Currency and the like must never count as such.
            o.identified = d.mods.IsIdentified || !groupHasRarity(o.group) || d.mods.Rarity < 1;
            o.affixes = static_cast<int>(d.mods.ExplicitMods.size());
            o.itemRarity = d.itemRarity; o.effectiveness = d.effectiveness;
            o.corrupted = d.mods.IsCorrupted; o.mirrored = d.mods.IsMirrored;
            if (groupHasRarity(o.group) && d.mods.Rarity >= 0 && d.mods.Rarity <= 3) o.rarity = d.mods.Rarity;
            for (auto* list : {&d.mods.ImplicitMods, &d.mods.ExplicitMods, &d.mods.EnchantMods})
                for (auto& m : *list) o.mods += lower(m.AffixName + " " + m.Id + " " + m.StatKey) + "\n";
        }
        return o;
    }
    void publish(std::shared_ptr<Reading> s) {
        s->seq = ++m_seq;
        s->at = GetTickCount64();
        std::lock_guard lock(m_mutex);
        m_latest = std::move(s);
    }
};
}
