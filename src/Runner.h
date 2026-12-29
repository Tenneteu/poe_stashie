// One run: opens each target tab, Ctrl+clicks its items and checks that they left the bag.
// Advances once per frame and never sleeps. `In` is Win32Input; the tests pass a simulated game.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
// The paced click with a held Ctrl key follows Quick Stash's TransferState.h
// (Copyright (C) Omer Faruk ARPA and POEFixer contributors, GPL-3.0).
#pragma once
#include "Input.h"
#include "Reader.h"
#include "Settings.h"

namespace stashie {
// What happens around the game, read once per frame.
struct Around {
    Front front = Front::Game;
    bool inGame = true, menuOpen = false, hostAutomation = false, stopPressed = false;
    uint64_t area = 0;
};
struct Event { uint64_t ms; std::string text; };
struct Result {
    int moved = 0, planned = 0;
    std::string stopped;                 // empty: ran to the end
    std::vector<std::string> notes;
    std::vector<Event> events;
};

// What every run shares: the stop rules, the front window, the held keys and the report.
template <class In> class Run {
public:
    static constexpr int kModifierSettle = 50, kFrontWait = 1500, kOtherWait = 500;
    static constexpr int kMouseSlack = 15;            // pixels: a slight touch does not count as moving the mouse
    static constexpr int kOwnInput = 30;              // ms until a click or a move of the run itself is through
    static constexpr int kTouchEnds = 300;            // ms of rest after which a touch is forgotten
    virtual ~Run() { release(); }
    bool running() const { return m_running; }
    int done() const { return m_result.moved; }
    int total() const { return m_result.planned; }
    const Result& result() const { return m_result; }
    void stop(const std::string& why, bool restoreCursor = true) {
        if (!running()) return;
        m_result.stopped = why;
        finish(restoreCursor);
    }

protected:
    Options m_opt;
    Result m_result;
    HWND m_window = nullptr;
    POINT m_point{}, m_cursor{};
    bool m_running = false, m_haveCursor = false, m_ctrlHeld = false, m_shiftHeld = false;
    int m_presses = 0, m_cursorSeen = 0;
    uint64_t m_area = 0, m_started = 0, m_modAt = 0, m_cursorSeq = 0;
    uint64_t m_ownLeft = 0, m_ownRight = 0, m_ownMove = 0, m_touchAt = 0;
    POINT m_home{}, m_seenAt{};            // where the mouse rested last, and where it was a frame ago
    long m_driftX = 0, m_driftY = 0;       // how far the hand has pushed the mouse, over all the run's own jumps
    bool m_leftUp = false, m_pointed = false;
    Front m_front = Front::Game;
    uint64_t m_awaySince = 0, m_otherSince = 0, m_activatedAt = 0;

    virtual void ended() {}          // the run is over: forget its work
    virtual bool moveStops() const { return true; }
    // Why no run can start now, "" when one can.
    std::string refused(const Reading& s, HWND window) const {
        if (running()) return "Already running";
        if (!s.active || !s.bagOpen) return "Open your inventory first";
        if (!s.stashOpen()) return s.stashStatus == -2 ? "This POEFixer version cannot list stash tabs" : "Open your stash first";
        if (s.cursorItems) return "Put down the item on your cursor first";
        if (!In::alive(window)) return "The game window was not found";
        return {};
    }
    void begin(const Reading& s, const Options& o, HWND window) {
        m_result = {};
        m_opt = o;
        m_window = window;
        m_area = s.area;
        m_started = In::now();
        m_haveCursor = In::cursor(m_cursor);
        m_shiftHeld = m_ctrlHeld = false;
        m_modAt = m_cursorSeq = 0;
        m_ownLeft = m_ownRight = m_ownMove = m_touchAt = 0;
        m_driftX = m_driftY = 0;
        m_leftUp = m_pointed = false;
        m_cursorSeen = m_presses = 0;
        m_front = Front::Game;
        m_awaySince = m_otherSince = m_activatedAt = 0;
        m_running = true;
    }
    // Checked before anything else in every frame. False: do nothing in this frame.
    bool mayGoOn(const ReadingPtr& s, const Around& a, uint64_t now, uint64_t limit) {
        const auto no = [&](const char* why, bool restoreCursor = true) { stop(why, restoreCursor); return false; };
        if (a.hostAutomation) return no("POEFixer's own automation started", false);
        if (a.menuOpen) return no("the POEFixer menu was opened");
        if (!a.inGame || a.area != m_area) return no("you left the area");
        if (a.stopPressed) return no("stopped by you");
        if (const char* why = playerActs(now)) return no(why, false);
        if (now - m_started > limit) return no("it took too long");
        if (!gameInFront(a.front, now)) return false;
        if (!s || now - s->at > 1500) return no("the bag could not be read");
        if (s->active && !s->bagOpen) return no("the inventory was closed");
        if (s->active && !s->stashOpen()) return no("the stash was closed");
        if (!s->active) return false;
        // Two readings in a row, so one taken in the middle of a move does not count.
        if (s->seq != m_cursorSeq) { m_cursorSeq = s->seq; m_cursorSeen = s->cursorItems ? m_cursorSeen + 1 : 0; }
        if (m_cursorSeen >= 4) return no("an item is on the cursor");
        return true;
    }
    // How far the mouse is from where the run put it, or from where it has rested since. A pixel is rounding.
    POINT pushed(uint64_t now) {
        POINT p{};
        if (!m_pointed || now - m_ownMove < kOwnInput || !In::cursor(p)) return {};
        if (std::abs(p.x - m_seenAt.x) > 1 || std::abs(p.y - m_seenAt.y) > 1) { m_touchAt = now; m_seenAt = p; }
        p.x -= m_home.x; p.y -= m_home.y;
        return std::abs(p.x) > 1 || std::abs(p.y) > 1 ? p : POINT{};
    }
    void placed() { m_home = m_seenAt = m_point; m_ownMove = In::now(); }
    // Any click of the player and any real mouse movement ends the run. nullptr: nothing happened.
    const char* playerActs(uint64_t now) {
        const auto own = [&](uint64_t at) { return at && now - at <= kOwnInput; };
        if (In::down(VK_RBUTTON) && !own(m_ownRight)) return "you clicked";
        // The click on the button that started the run has to end first.
        if (!In::down(VK_LBUTTON)) m_leftUp = true;
        else if (m_leftUp && !own(m_ownLeft)) return "you clicked";
        if (!moveStops()) return nullptr;
        // Until the run has moved the mouse for the first time, the hand may still come from the button.
        const auto p = pushed(now);
        if (std::abs(m_driftX + p.x) > kMouseSlack || std::abs(m_driftY + p.y) > kMouseSlack) return "you moved the mouse";
        if (now - m_touchAt > kTouchEnds) { m_driftX = m_driftY = 0; m_home.x += p.x; m_home.y += p.y; }
        return nullptr;
    }
    // The run's own clicks and jumps put the mouse back in place, so what the hand did before is added up.
    void keepDrift() { const auto p = pushed(In::now()); m_driftX += p.x; m_driftY += p.y; }
    void click() { keepDrift(); In::click(m_point); placed(); m_ownLeft = m_ownMove; }
    void rightClick() { keepDrift(); In::rightClick(m_point); placed(); m_ownRight = m_ownMove; }
    // Input goes to the window in front, so nothing is pressed or clicked unless that is the game. Coming from
    // POEFixer's own overlay the game is brought to the front. Another program is never pushed aside.
    bool gameInFront(Front front, uint64_t now) {
        if (front != m_front) {
            constexpr const char* names[] = {"the game", "POEFixer", "no window", "another program"};
            event(std::string("in front: ") + names[static_cast<int>(front)]);
            m_front = front;
        }
        if (front == Front::Game) { m_awaySince = m_otherSince = 0; return true; }
        release();
        if (!m_awaySince) m_awaySince = now;
        if (front != Front::Other) m_otherSince = 0;
        else if (!m_otherSince) m_otherSince = now;
        if (m_otherSince && now - m_otherSince >= kOtherWait) { stop("another program is in front", false); return false; }
        if (now - m_awaySince >= kFrontWait) { stop("the game did not come to the front, click into it and try again", false); return false; }
        if (front == Front::Poefixer && (!m_activatedAt || now - m_activatedAt >= 200)) { In::activate(m_window); m_activatedAt = now; }
        return false;
    }
    void event(std::string text) { if (m_result.events.size() < 2000) m_result.events.push_back({In::now() - m_started, std::move(text)}); }
    void release() {
        if (m_shiftHeld) In::key(VK_SHIFT, false);
        if (m_ctrlHeld) In::key(VK_CONTROL, false);
        if (m_shiftHeld || m_ctrlHeld) m_modAt = In::now();
        m_shiftHeld = m_ctrlHeld = false;
    }
    // Ctrl, and Shift for "ignore affinity", are down and have been for a moment. A plain click would
    // pick the item up, so a key the player let go of is pressed again and waited for.
    bool holdModifiers(uint64_t now, bool shift) {
        bool changed = false;
        if (!In::down(VK_CONTROL)) { In::key(VK_CONTROL, true); m_ctrlHeld = changed = true; }
        if (shift && !In::down(VK_SHIFT)) { In::key(VK_SHIFT, true); m_shiftHeld = changed = true; }
        if (!shift && In::down(VK_SHIFT)) { In::key(VK_SHIFT, false); m_shiftHeld = false; changed = true; }
        if (changed) {
            m_modAt = now;
            if (++m_presses > 5) stop("something keeps changing the Ctrl or Shift key");
            return false;
        }
        return now - m_modAt >= kModifierSettle;
    }
    // Ctrl, Shift or Alt held by the player would turn a click or a text into something else.
    bool plainKeys(uint64_t now) {
        if (In::down(VK_CONTROL) || In::down(VK_SHIFT) || In::down(VK_MENU)) { m_modAt = now; return false; }
        return now - m_modAt >= kModifierSettle;
    }
    // Moves the mouse to a place in the game window. False: the window is gone and the run has stopped.
    bool pointAt(float x, float y) {
        keepDrift();
        m_point = {static_cast<LONG>(x), static_cast<LONG>(y)};
        if (!In::toScreen(m_window, m_point)) { stop("the game window was lost", false); return false; }
        In::move(m_point);
        placed();
        m_pointed = true;
        return true;
    }
    void finish(bool restoreCursor) {
        release();
        if (restoreCursor && m_haveCursor) In::move(m_cursor);
        event("end: " + std::to_string(m_result.moved) + " moved" + (m_result.stopped.empty() ? "" : ", " + m_result.stopped));
        m_running = false;
        ended();
    }
};

// Bag to stash.
template <class In> class Runner : public Run<In> {
    using Base = Run<In>;
    using Base::m_opt; using Base::m_result; using Base::m_window; using Base::m_point; using Base::m_started; using Base::m_modAt;
    using Base::m_presses; using Base::event; using Base::finish; using Base::holdModifiers; using Base::pointAt; using Base::kModifierSettle;
public:
    using Base::running; using Base::stop;
    static constexpr int kSwitchTimeout = 1500, kPasses = 5, kSwitchTries = 4;
    ~Runner() override { release(); }

    // Returns an empty string when the run started, else why not.
    std::string start(const Reading& s, const Options& o, HWND window) {
        if (auto why = this->refused(s, window); !why.empty()) return why;
        auto plan = makePlan(s.bag, o.rules, s.tabs, [&](int x, int y) { return o.isProtected(x, y); });
        if (plan.steps.empty()) return plan.missingTab ? "No item can be moved: a rule's tab was not found" : "No item matches a rule";
        this->begin(s, o, window);
        m_batches.clear();
        std::map<int, Batch> byTab;
        for (auto& step : plan.steps) { auto& b = byTab[step.tab]; b.tab = step.tab; b.steps.push_back(step); }
        // The game's own affinity needs no tab switch, then the open tab, then the rest in list order.
        auto take = [&](int tab) { if (auto it = byTab.find(tab); it != byTab.end()) { m_batches.push_back(std::move(it->second)); byTab.erase(it); } };
        take(-1);
        if (s.activeTab >= 0) take(s.activeTab);
        for (auto& [tab, b] : byTab) m_batches.push_back(std::move(b));
        m_result.planned = static_cast<int>(plan.steps.size());
        if (plan.missingTab) m_result.notes.push_back(std::to_string(plan.missingTab) + " items stay: their tab was not found");
        if (!s.pricesLoaded && std::any_of(o.rules.begin(), o.rules.end(), [](const Rule& r) { return r.enabled && r.byPrice && r.action != Action::NotSet; }))
            m_result.notes.push_back("no prices yet, rules with a price fitted nothing");
        m_origin = s.activeTab;
        m_returning = false;
        m_lastClick = 0;
        m_keyDown = 0;
        event("start: " + std::to_string(m_result.planned) + " items, " + std::to_string(m_batches.size()) + " targets, open tab " + std::to_string(m_origin));
        nextBatch(s);
        return {};
    }
    void tick(const ReadingPtr& s, const Around& a) {
        if (!running()) return;
        const auto now = In::now();
        if (a.front != Front::Game) releaseKey();
        if (!this->mayGoOn(s, a, now, 20000 + 1500ull * m_result.planned)) return;
        switch (m_phase) {
            case Phase::Switch: return beginSwitch(*s, now);
            case Phase::TabMove:
                if (now - m_since < static_cast<uint64_t>(std::max(30, m_opt.cursorSettle))) return;
                this->click();
                return awaitTab(now);
            case Phase::TabKeys: return pressKeys(now);
            case Phase::TabWait: return waitTab(*s, now);
            case Phase::TabSettle:
                if (now - m_since < static_cast<uint64_t>(m_opt.tabSettle)) return;
                if (m_returning) return finish(true);
                return beginPass(*s);
            case Phase::Space: return space(*s, now);
            case Phase::Settle:
                if (now - m_since < static_cast<uint64_t>(m_opt.cursorSettle) || !holdModifiers(now, batch().tab >= 0 && m_opt.ignoreAffinity)) return;
                this->click();
                m_lastClick = m_since = now;
                m_phase = Phase::After;
                return;
            case Phase::After:
                if (now - m_since < static_cast<uint64_t>(m_opt.afterClick)) return;
                if (++m_index < m_queue.size()) { m_phase = Phase::Space; return; }
                m_phase = Phase::Verify;
                m_since = now;
                m_checks = 0;
                m_checkSeq = s->seq;
                return;
            case Phase::Verify: return verify(*s, now);
            case Phase::Idle: return;
        }
    }

private:
    enum class Phase { Idle, Switch, TabMove, TabKeys, TabWait, TabSettle, Space, Settle, After, Verify };
    struct Batch { int tab = -1; std::vector<Step> steps; int switches = 0, passes = 0, stuck = 0; };
    Phase m_phase = Phase::Idle;
    std::vector<Batch> m_batches;       // the first one is worked on
    std::vector<Step> m_queue;          // clicks of the current pass
    size_t m_index = 0;
    bool m_returning = false;
    int m_origin = -1, m_keysLeft = 0, m_key = 0, m_keyDown = 0, m_checks = 0;
    long long m_before = 0;
    uint64_t m_since = 0, m_lastClick = 0, m_checkSeq = 0;

    Batch& batch() { return m_batches.front(); }
    static const Item* find(const Reading& s, const Item& i) {
        for (auto& b : s.bag) if (b.x == i.x && b.y == i.y && b.path == i.path) return &b;
        return nullptr;
    }
    static std::string tabName(const Reading& s, int index) {
        for (auto& t : s.tabs) if (t.index == index) return "\"" + t.name + "\"";
        return "tab " + std::to_string(index);
    }
    static long long amount(const Reading& s, const std::vector<Step>& steps) {
        long long n = 0;
        for (auto& st : steps) if (auto i = find(s, st.item)) n += std::max(1, i->stack);
        return n;
    }
    void releaseKey() { if (m_keyDown) { In::key(m_keyDown, false); m_keyDown = 0; } }
    void release() { releaseKey(); Base::release(); }
    void ended() override { releaseKey(); m_batches.clear(); m_queue.clear(); m_phase = Phase::Idle; }
    void nextBatch(const Reading&) {
        if (!m_batches.empty()) { m_phase = Phase::Switch; return; }
        if (m_opt.returnToTab && !m_returning && m_origin >= 0) {
            m_returning = true;
            Batch back;
            back.tab = m_origin;
            m_batches.push_back(back);
            m_phase = Phase::Switch;
            return;
        }
        finish(true);
    }
    void beginSwitch(const Reading& s, uint64_t now) {
        auto& b = batch();
        if (b.tab < 0 || s.activeTab == b.tab) {
            if (m_returning) return finish(true);
            if (b.switches) { m_since = now; m_phase = Phase::TabSettle; return; }
            return beginPass(s);
        }
        // Without knowing which tab is open, items could land anywhere.
        if (s.activeTab < 0) return m_returning ? finish(true) : stop("POEFixer cannot tell which stash tab is open");
        if (b.switches >= kSwitchTries) {
            if (m_returning) return finish(true);
            m_result.notes.push_back(std::to_string(b.steps.size()) + " items stay: " + tabName(s, b.tab) + " could not be opened");
            event("gave up opening " + tabName(s, b.tab));
            m_batches.erase(m_batches.begin());
            return nextBatch(s);
        }
        release();
        if (now - m_modAt < kModifierSettle || (m_lastClick && now - m_lastClick < 100)) return;
        const Tab* t = nullptr;
        for (auto& x : s.tabs) if (x.index == b.tab) t = &x;
        // A visible tab is clicked, with the arrow keys as second try; a hidden one is reached by keys.
        const bool click = t && t->onScreen && t->w > 0 && t->h > 0 && b.switches % 2 == 0;
        ++b.switches;
        event("open " + tabName(s, b.tab) + " (" + std::to_string(b.tab) + ") from " + std::to_string(s.activeTab) + (click ? " by click" : " by arrow keys"));
        if (click) {
            if (!pointAt(t->x + t->w * .5f, t->y + t->h * .5f)) return;
            m_since = now;
            m_phase = Phase::TabMove;
            return;
        }
        m_key = b.tab > s.activeTab ? VK_RIGHT : VK_LEFT;
        m_keysLeft = std::abs(b.tab - s.activeTab);
        m_since = 0;
        m_phase = Phase::TabKeys;
    }
    void pressKeys(uint64_t now) {
        if (m_since && now - m_since < 15) return;
        m_since = now;
        if (m_keyDown) { releaseKey(); if (!m_keysLeft) awaitTab(now); return; }
        In::key(m_key, true);
        m_keyDown = m_key;
        --m_keysLeft;
    }
    void awaitTab(uint64_t now) { m_since = now; m_phase = Phase::TabWait; }
    void waitTab(const Reading& s, uint64_t now) {
        if (s.askedAt >= m_since && s.activeTab == batch().tab) {
            event("tab is open");
            m_since = now;
            m_phase = Phase::TabSettle;
        } else if (now - m_since > kSwitchTimeout) {
            event("tab did not open, selected is " + std::to_string(s.activeTab));
            m_phase = Phase::Switch;
        }
    }
    void beginPass(const Reading& s) {
        auto& b = batch();
        m_queue.clear();
        for (auto& st : b.steps) if (find(s, st.item)) m_queue.push_back(st);
        // Cell by cell: down each column, columns from the left. The host lists the bag in no such order.
        std::sort(m_queue.begin(), m_queue.end(), [](const Step& a, const Step& c) { return std::tie(a.item.x, a.item.y) < std::tie(c.item.x, c.item.y); });
        m_before = amount(s, b.steps);
        m_index = 0;
        ++b.passes;
        event("pass " + std::to_string(b.passes) + ": " + std::to_string(m_queue.size()) + " items to " + (b.tab < 0 ? "affinity" : tabName(s, b.tab)));
        m_presses = 0;
        m_phase = m_queue.empty() ? Phase::Verify : Phase::Space;
        if (m_queue.empty()) { m_since = In::now(); m_checks = 0; m_checkSeq = s.seq; }
    }
    void space(const Reading& s, uint64_t now) {
        if (m_lastClick && now - m_lastClick < static_cast<uint64_t>(m_opt.afterClick + m_opt.clickDelay)) return;
        auto& b = batch();
        if (b.tab >= 0 && s.activeTab != b.tab) { event("the open tab changed"); --b.passes; m_phase = Phase::Switch; return; }
        const auto& i = m_queue[m_index].item;
        // The middle of the item's first cell, from the latest grid: the panel may have moved.
        if (!pointAt(s.gridX + (i.x + .5f) * s.cell, s.gridY + (i.y + .5f) * s.cell)) return;
        m_presses = 0;
        m_since = now;
        m_phase = Phase::Settle;
    }
    void verify(const Reading& s, uint64_t now) {
        // Three readings asked for after the last click: the host may still answer with an older one.
        if (s.seq != m_checkSeq && s.askedAt >= m_lastClick + 100) { m_checkSeq = s.seq; ++m_checks; }
        if (now - m_since > 4000) return stop("the bag could not be read");
        auto& b = batch();
        std::vector<Step> left;
        for (auto& st : b.steps) if (find(s, st.item)) left.push_back(st);
        if (m_checks < 3) return;
        m_result.moved += static_cast<int>(b.steps.size() - left.size());
        const bool progress = amount(s, b.steps) < m_before;
        event(std::to_string(b.steps.size() - left.size()) + " left the bag, " + std::to_string(left.size()) + " remain");
        b.steps = std::move(left);
        b.stuck = progress ? 0 : b.stuck + 1;
        if (!b.steps.empty() && b.stuck < 3 && b.passes < kPasses) return beginPass(s);
        auto rest = std::move(b.steps);
        const int tab = b.tab;
        m_batches.erase(m_batches.begin());
        int stay = 0;
        for (auto& st : rest) {
            if (st.overflow < 0 || st.overflow == tab) { ++stay; continue; }
            st.tab = st.overflow;
            st.overflow = -1;
            auto it = std::find_if(m_batches.begin(), m_batches.end(), [&](const Batch& x) { return x.tab == st.tab; });
            if (it == m_batches.end()) { Batch more; more.tab = st.tab; it = m_batches.insert(m_batches.end(), more); }
            it->steps.push_back(st);
            event("overflow to " + tabName(s, st.tab));
        }
        if (stay) m_result.notes.push_back(std::to_string(stay) + " items stay: " + (tab < 0 ? "the game did not take them" : tabName(s, tab) + " is full or does not take them"));
        nextBatch(s);
    }
};
}
