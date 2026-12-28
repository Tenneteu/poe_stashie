// The two runs that work on the open stash tab: taking items into the bag, and typing a search.
// Both advance once per frame and never sleep.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
// That a run needs a reading younger than the click, and ends when another tab opens, follows Quick Stash's
// RunRules.h (Copyright (C) Omer Faruk ARPA and POEFixer contributors, GPL-3.0).
#pragma once
#include "Runner.h"

namespace stashie {
// Stash to bag, from the shown part of the open tab.
template <class In> class Taker : public Run<In> {
    using Base = Run<In>;
    using Base::m_opt; using Base::m_result; using Base::m_point; using Base::m_started; using Base::m_presses;
    using Base::event; using Base::finish; using Base::pointAt;
public:
    using Base::running; using Base::stop;
    static constexpr int kConfirmMax = 2500, kPasses = 70;
    bool confirmed() const { return running() && m_phase != Phase::Confirm; }

    std::string start(const Reading& s, const Options& o, HWND window) {
        if (auto why = this->refused(s, window); !why.empty()) return why;
        if (auto why = blocked(s, o); !why.empty()) return why;
        this->begin(s, o, window);
        m_tab = s.stash.id; m_active = s.activeTab; m_path = s.stash.path; m_text = s.stash.text;
        m_result.planned = static_cast<int>(takePlan(s.stash, s.bag).items.size());
        m_lastClick = m_tabSeq = 0;
        m_odd = 0;
        m_phase = Phase::Confirm;
        event("take: " + std::to_string(m_result.planned) + " items from " + pathText(m_path) + ", inventory " + std::to_string(m_tab) + (m_text.empty() ? ", no search" : ", search " + m_text));
        return {};
    }
    void tick(const ReadingPtr& s, const Around& a) {
        if (!running()) return;
        const auto now = In::now();
        if (!this->mayGoOn(s, a, now, 60000 + 1500ull * m_result.planned)) return;
        if (s->seq != m_tabSeq) {
            m_tabSeq = s->seq;
            // An emptied tab has no inventory on screen any more. Another number is another tab or page.
            const bool other = s->activeTab != m_active || s->stash.path != m_path || (s->stash.id >= 0 && s->stash.id != m_tab);
            m_odd = other || s->stash.text != m_text ? m_odd + 1 : 0;
            if (m_odd >= 3) return stop(other ? "another stash tab was opened" : "the search was changed");
        }
        if (m_odd) return;       // one odd reading may be a half drawn window, but nothing is clicked on it
        switch (m_phase) {
            case Phase::Confirm: return confirm(*s, now);
            case Phase::Space: return space(*s, now);
            case Phase::Settle:
                if (now - m_since < static_cast<uint64_t>(m_opt.cursorSettle) || !this->holdModifiers(now, false)) return;
                In::click(m_point);
                m_lastClick = m_since = now;
                m_phase = Phase::After;
                return;
            case Phase::After:
                if (now - m_since < static_cast<uint64_t>(m_opt.afterClick)) return;
                ++m_index;
                m_phase = Phase::Space;
                return;
            case Phase::Verify: return verify(*s, now);
            case Phase::Idle: return;
        }
    }

private:
    enum class Phase { Idle, Confirm, Space, Settle, After, Verify };
    struct Want { StashItem item; int left; bool moved; };
    Phase m_phase = Phase::Idle;
    std::vector<Want> m_items;
    size_t m_index = 0;
    int m_tab = -1, m_active = -1, m_passes = 0, m_stuck = 0, m_checks = 0, m_odd = 0;
    TabPath m_path;
    std::string m_text;
    uint64_t m_since = 0, m_lastClick = 0, m_checkSeq = 0, m_tabSeq = 0;

    void ended() override { m_items.clear(); m_phase = Phase::Idle; }
    static std::string blocked(const Reading& s, const Options& o) {
        const auto& v = s.stash;
        if (!v.search.set()) return "The search box of the stash was not found";
        if (!takeAllowed(v, o.takeBlocked, o.skipCurrencyTab)) return "This tab is on the list of tabs to leave alone";
        const auto plan = takePlan(v, s.bag);
        if (!plan.ready) return v.highlight == Highlight::Unreadable ? "POEFixer cannot read which items the game highlights" : "The game is still searching, try again";
        if (!plan.wanted) return plan.filtered ? "The search finds nothing here" : "There is nothing to take here";
        return plan.items.empty() ? "Your bag has no room" : "";
    }
    static const StashItem* find(const Reading& s, const StashItem& i) {
        for (auto& x : s.stash.items) if (x.item.x == i.item.x && x.item.y == i.item.y && x.item.path == i.item.path) return &x;
        return nullptr;
    }
    // The items as they are after the click on the button: the player may have been in another tab a moment ago.
    void confirm(const Reading& s, uint64_t now) {
        const auto why = blocked(s, m_opt);
        if (s.askedAt < m_started || !why.empty()) {
            if (now - m_started > kConfirmMax) stop(why.empty() ? "the stash could not be read" : why);
            return;
        }
        const auto plan = takePlan(s.stash, s.bag);
        m_items.clear();
        for (auto& i : plan.items) m_items.push_back({i, std::max(1, i.item.stack), false});
        m_result.planned = static_cast<int>(m_items.size());
        m_passes = m_stuck = 0;
        pass();
    }
    void pass() {
        ++m_passes;
        event("pass " + std::to_string(m_passes) + ": " + std::to_string(m_items.size()) + " items");
        m_index = 0;
        m_phase = Phase::Space;
    }
    void space(const Reading& s, uint64_t now) {
        if (m_lastClick && now - m_lastClick < static_cast<uint64_t>(m_opt.afterClick + m_opt.clickDelay)) return;
        const StashItem* i = nullptr;
        while (m_index < m_items.size() && !(i = find(s, m_items[m_index].item))) ++m_index;
        if (!i) { m_phase = Phase::Verify; m_since = now; m_checks = 0; m_checkSeq = s.seq; return; }
        // The middle of the item's first cell: a big item may be half covered by a tooltip or a window.
        const float w = i->box.w / std::max(1, i->item.w), h = i->box.h / std::max(1, i->item.h);
        if (!pointAt(i->box.x + w * .5f, i->box.y + h * .5f)) return;
        m_presses = 0;
        m_since = now;
        m_phase = Phase::Settle;
    }
    void verify(const Reading& s, uint64_t now) {
        // Three readings asked for after the last click: the host may still answer with an older one.
        if (s.seq != m_checkSeq && s.askedAt >= m_lastClick + 100) { m_checkSeq = s.seq; ++m_checks; }
        if (now - m_since > 4000) return stop("the stash could not be read");
        if (m_checks < 3) return;
        std::vector<Want> rest;
        bool progress = false;
        for (auto& w : m_items) {
            const auto* i = find(s, w.item);
            const int left = i ? std::max(1, i->item.stack) : 0;
            // One click takes at most one full stack, so a bigger pile in the tab only shrinks.
            if (left < w.left) { progress = true; if (!w.moved) { w.moved = true; ++m_result.moved; } }
            w.left = left;
            if (left) rest.push_back(w);
        }
        event(std::to_string(m_items.size() - rest.size()) + " left the tab, " + std::to_string(rest.size()) + " remain");
        m_items = std::move(rest);
        m_stuck = progress ? 0 : m_stuck + 1;
        BagGrid grid(s.bag);
        const bool room = std::any_of(m_items.begin(), m_items.end(), [&](const Want& w) { auto g = grid; return g.place(w.item.item.w, w.item.item.h); });
        if (!m_items.empty() && room && m_stuck < 3 && m_passes < kPasses) return pass();
        if (!m_items.empty()) m_result.notes.push_back(room ? std::to_string(m_items.size()) + " items stay: the game did not move them" : "your bag is full");
        finish(true);
    }
};

// Puts a text into the "Highlight Items" box, or empties it.
template <class In> class Searcher : public Run<In> {
    using Base = Run<In>;
    using Base::m_opt; using Base::m_result; using Base::m_point; using Base::m_started;
    using Base::event; using Base::finish; using Base::pointAt;
public:
    using Base::running; using Base::stop;
    static constexpr int kAnswer = 700, kKeyGap = 30;
    ~Searcher() override { restoreClipboard(); }

    std::string start(const Reading& s, const Options& o, HWND window, const std::string& text) {
        if (auto why = this->refused(s, window); !why.empty()) return why;
        if (!s.stash.search.set() || !s.stash.field.set()) return "The search box of the stash was not found";
        this->begin(s, o, window);
        m_want = trimmed(text);
        m_wide = wide(m_want);
        m_active = s.activeTab;
        m_clears = m_tries = 0;
        event("search: " + m_want + ", in the box: " + s.stash.text);
        m_phase = Phase::Look;
        m_since = 0;
        return {};
    }
    void tick(const ReadingPtr& s, const Around& a) {
        if (!running()) return;
        const auto now = In::now();
        // Half a key combination must not go on after a break: look at the box and start over.
        if (a.front != Front::Game && (m_phase == Phase::Aim || m_phase == Phase::Select || m_phase == Phase::Type)) { letGo(); m_since = now; m_phase = Phase::Look; }
        if (!this->mayGoOn(s, a, now, 12000)) return;
        if (s->activeTab != m_active) return stop("another stash tab was opened");
        const auto& v = s->stash;
        if (!v.search.set()) { if (now - m_started > 3000) stop("the search box of the stash was not found"); return; }
        const bool fresh = s->askedAt >= m_since;          // read after the last input
        switch (m_phase) {
            case Phase::Look:
                if (!fresh) return;
                if (v.text == m_want) return finish(true);
                if (!v.text.empty()) return clear(v, now);
                m_after = Phase::Type;
                return aim(v.field, now);
            case Phase::Aim:
                if (now - m_since < static_cast<uint64_t>(std::max(30, m_opt.cursorSettle)) || !plainKeys(now)) return;
                In::click(m_point);
                m_since = now;
                m_sent = 0;
                m_phase = m_after;
                return;
            case Phase::Select:                             // the clear button did not work: Ctrl+A, Delete
                if (now - m_since < 80) return;
                if (m_sent == 0) { In::key(VK_CONTROL, true); this->m_ctrlHeld = true; }
                if (m_sent == 1) press('A');
                if (m_sent == 2) letGo();
                if (m_sent == 3) press(VK_BACK);
                if (m_sent == 4) { letGo(); return answer(Phase::Cleared, now); }
                ++m_sent;
                m_since = now - 80 + kKeyGap;
                return;
            case Phase::Cleared:
                if (fresh && v.text.empty()) { m_after = Phase::Type; return aim(v.field, now); }
                if (now - m_since < kAnswer) return;
                if (m_clears >= 2) return stop("the search box could not be emptied");
                m_phase = Phase::Look;
                return;
            case Phase::Type:
                if (now - m_since < 80) return;
                if (m_tries >= 1) return paste(now);
                // A few characters per frame, so a slow game loses none.
                if (m_sent < m_wide.size()) {
                    const auto part = m_wide.substr(m_sent, 8);
                    In::type(part);
                    m_sent += part.size();
                    return;
                }
                return answer(Phase::Typed, now);
            case Phase::Typed:
                if (fresh && v.text == m_want) { event("the search is set"); return finish(true); }
                if (now - m_since < kAnswer) return;
                event("the box now reads: " + v.text);
                letGo();
                if (++m_tries >= 2) return stop("the search box did not take the text");
                m_clears = 0;
                m_phase = Phase::Look;
                return;
            case Phase::Idle: return;
        }
    }

private:
    enum class Phase { Idle, Look, Aim, Select, Cleared, Type, Typed };
    Phase m_phase = Phase::Idle, m_after = Phase::Idle;
    std::string m_want;
    std::wstring m_wide, m_clipboard;
    bool m_swapped = false;
    int m_key = 0;           // held right now
    size_t m_sent = 0;
    int m_clears = 0, m_tries = 0, m_active = -1;
    uint64_t m_since = 0;

    void ended() override { letGo(); m_phase = Phase::Idle; }
    void press(int vk) { In::key(vk, true); m_key = vk; }
    void letGo() {
        if (m_key) { In::key(m_key, false); m_key = 0; }
        this->release();
        if (m_phase != Phase::Type) restoreClipboard();
    }
    static std::wstring wide(const std::string& s) {
        std::wstring w(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
        return w;
    }
    // Ctrl or Shift held by the player would turn the click or the text into something else.
    bool plainKeys(uint64_t now) {
        if (In::down(VK_CONTROL) || In::down(VK_SHIFT) || In::down(VK_MENU)) { this->m_modAt = now; return false; }
        return now - this->m_modAt >= this->kModifierSettle;
    }
    void aim(const Box& b, uint64_t now) {
        // Left part of the field: the clear button is at its right end.
        if (!pointAt(b.x + std::min(b.w * .5f, b.h), b.y + b.h * .5f)) return;
        m_since = now;
        m_phase = Phase::Aim;
    }
    void answer(Phase next, uint64_t now) { m_since = now; m_phase = next; }
    void clear(const StashView& v, uint64_t now) {
        const bool button = v.clear.set() && !m_clears;
        ++m_clears;
        event(button ? "empty the box with its button" : "empty the box with Ctrl+A");
        m_after = button ? Phase::Cleared : Phase::Select;
        if (!button) return aim(v.field, now);
        if (!pointAt(v.clear.x + v.clear.w * .5f, v.clear.y + v.clear.h * .5f)) return;
        m_since = now;
        m_phase = Phase::Aim;
    }
    // Second try, in case the game ignores typed characters: Ctrl+V. The player's own text goes back afterwards.
    void paste(uint64_t now) {
        if (m_sent == 0) {
            m_clipboard = m_wide;
            if (!In::swapClipboard(m_clipboard)) return stop("the search box did not take the text");
            m_swapped = true;
            event("second try with Ctrl+V");
            In::key(VK_CONTROL, true); this->m_ctrlHeld = true;
        }
        if (m_sent == 1) press('V');
        if (m_sent == 2) { letGo(); return answer(Phase::Typed, now); }     // the clipboard waits for the answer
        ++m_sent;
        m_since = now - 80 + kKeyGap;
    }
    void restoreClipboard() { if (m_swapped) { m_swapped = false; In::swapClipboard(m_clipboard); } }
};
}
