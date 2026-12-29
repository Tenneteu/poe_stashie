// "Juice Map": uses orbs from the open currency tab on one waystone in the bag until it has six modifiers.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "Runner.h"

namespace stashie {
inline constexpr int kFullMap = 6;       // modifiers of a finished waystone
enum class Orb : int { Transmutation, Augmentation, Regal, Exalted, None };
struct OrbInfo { const char* name; const char* path; };
// The whole path has to match: the Greater and Perfect orbs end in 2 and 3, and the shards in "Shard".
inline constexpr OrbInfo kOrbs[] = {{"Orb of Transmutation", "metadata/items/currency/currencyupgradetomagic"},
    {"Orb of Augmentation", "metadata/items/currency/currencyaddmodtomagic"}, {"Regal Orb", "metadata/items/currency/currencyupgrademagictorare"},
    {"Exalted Orb", "metadata/items/currency/currencyaddmodtorare"}};

// The orb for a waystone as it is now. None: finished, or nothing these orbs can work on.
inline Orb nextOrb(const Item& i) {
    if (i.group != Group::Waystones || !i.detailsRead || !i.identified || i.corrupted || i.mirrored || i.affixes >= kFullMap) return Orb::None;
    if (i.rarity == 0) return i.affixes ? Orb::None : Orb::Transmutation;
    // Magic and rare without any modifier is a half finished reading.
    if (i.rarity == 1 && i.affixes > 0) return i.affixes < 2 ? Orb::Augmentation : Orb::Regal;
    if (i.rarity == 2 && i.affixes > 0) return Orb::Exalted;
    return Orb::None;
}
// The one closest to being finished, then the higher tier, then the first cell down the columns.
inline const Item* juiceTarget(const std::vector<Item>& bag) {
    const Item* best = nullptr;
    const auto rank = [](const Item& i) { return std::make_tuple(-i.affixes, -i.tier, i.x, i.y); };
    for (auto& i : bag) if (nextOrb(i) != Orb::None && (!best || rank(i) < rank(*best))) best = &i;
    return best;
}
// How many of each orb it takes from here, each adding one modifier.
inline std::array<int, 4> orbsNeeded(const Item& i) {
    switch (nextOrb(i)) {
        case Orb::Transmutation: return {1, 1, 1, kFullMap - 3};
        case Orb::Augmentation: return {0, 1, 1, kFullMap - 3};
        case Orb::Regal: return {0, 0, 1, kFullMap - 3};
        case Orb::Exalted: return {0, 0, 0, kFullMap - i.affixes};
        default: return {};
    }
}
inline const StashItem* findOrb(const StashView& v, Orb orb) {
    if (!isCurrencyTab(v) || orb == Orb::None) return nullptr;
    for (auto& i : v.items) if (lower(i.item.path) == kOrbs[static_cast<int>(orb)].path) return &i;
    return nullptr;
}
struct JuicePlan {
    const Item* map = nullptr;        // nullptr: no button
    int orbs = 0;
    std::string missing;              // "" = every orb is there
};
inline JuicePlan juicePlan(const Reading& s) {
    JuicePlan p;
    if (!s.bagOpen || !s.stashOpen() || !isCurrencyTab(s.stash)) return p;
    p.map = juiceTarget(s.bag);
    if (!p.map) return p;
    const auto need = orbsNeeded(*p.map);
    for (int n = 0; n < 4; ++n) {
        p.orbs += need[n];
        const auto* orb = findOrb(s.stash, static_cast<Orb>(n));
        const int have = orb ? std::max(1, orb->item.stack) : 0;
        if (have < need[n]) p.missing += (p.missing.empty() ? "Not enough in this tab: " : ", ") + std::to_string(need[n] - have) + " " + kOrbs[n].name;
    }
    return p;
}

template <class In> class Juicer : public Run<In> {
    using Base = Run<In>;
    using Base::m_opt; using Base::m_result; using Base::m_point; using Base::m_started;
    using Base::event; using Base::finish; using Base::pointAt;
public:
    using Base::running; using Base::stop;
    static constexpr int kArm = 80, kAnswer = 2500, kMaxOrbs = 8;
    static constexpr int kMouseSlack = 15;            // pixels: a slight touch does not count as moving the mouse
    static constexpr int kOwnInput = 60;              // ms in which a pressed button is the run's own click
    int modifiers() const { return m_now.affixes; }
    bool orbInHand() const { return m_inHand; }       // it stopped between taking an orb and using it

    std::string start(const Reading& s, const Options& o, HWND window) {
        if (auto why = this->refused(s, window); !why.empty()) return why;
        const auto plan = juicePlan(s);
        if (!plan.map) return isCurrencyTab(s.stash) ? "No waystone in your bag can be juiced" : "Open the currency tab first";
        if (!plan.missing.empty()) return plan.missing;
        this->begin(s, o, window);
        m_now = *plan.map;
        m_tab = s.stash.id; m_active = s.activeTab; m_path = s.stash.path;
        m_result.planned = plan.orbs;
        m_odd = m_same = m_gone = 0;
        m_seq = m_used = 0;
        m_seen.clear(); m_before.clear();
        m_inHand = m_leftUp = m_pointed = false;
        m_ownClick = m_ownMove = 0;
        m_since = m_started;
        m_phase = Phase::Look;
        event("juice: " + state(m_now) + " at " + std::to_string(m_now.x) + "/" + std::to_string(m_now.y));
        return {};
    }
    void tick(const ReadingPtr& s, const Around& a) {
        if (!running()) return;
        const auto now = In::now();
        if (const char* why = playerActs(now)) return stop(why, false);
        // The orb in hand may be lost with the front window: do not click on with it.
        if (a.front != Front::Game && (m_phase == Phase::Armed || m_phase == Phase::OnMap)) return stop("the game left the front while an orb was in use", false);
        // The game may count the orb in hand as an item on the cursor.
        if (m_inHand || m_phase == Phase::PutBack) this->m_cursorSeen = 0;
        if (!this->mayGoOn(s, a, now, 60000)) return;
        if (s->seq != m_seq) { m_seq = s->seq; if (!newReading(*s, now)) return; }
        if (m_odd) return;
        const auto settle = static_cast<uint64_t>(std::max(30, m_opt.cursorSettle));
        switch (m_phase) {
            case Phase::Look: return look(*s, now);
            case Phase::OnOrb:
                if (now - m_since < settle || !this->plainKeys(now)) return;
                // The very last look before the orb is spent.
                if (const auto* i = find(*s); !i || signature(*i) != m_before || !findOrb(s->stash, m_orb)) return stop("the waystone or the orb is no longer in its place");
                this->m_ownRight = now;
                In::rightClick(m_point);
                m_inHand = true;
                m_since = now;
                m_phase = Phase::Armed;
                return;
            case Phase::Armed: {
                if (now - m_since < static_cast<uint64_t>(std::max(kArm, m_opt.afterClick))) return;
                if (!pointAt(s->gridX + (m_now.x + .5f) * s->cell, s->gridY + (m_now.y + .5f) * s->cell)) return;
                m_since = m_ownMove = now;
                m_phase = Phase::OnMap;
                return;
            }
            case Phase::OnMap:
                if (now - m_since < settle || !this->plainKeys(now)) return;
                In::click(m_point);
                m_ownClick = now;
                m_inHand = false;
                ++m_used;
                m_since = now;
                m_seen.clear(); m_same = m_gone = 0;
                m_phase = Phase::Answer;
                return;
            case Phase::Answer:
                if (now - m_since >= kAnswer) stop(std::string(kOrbs[static_cast<int>(m_orb)].name) + " changed nothing");
                return;
            case Phase::PutBack:
                if (now - m_since >= kAnswer || (s->askedAt > m_since && !s->cursorItems && find(*s))) stop("the game did not take the orb, the waystone was picked up instead");
                return;
            case Phase::Idle: return;
        }
    }

private:
    enum class Phase { Idle, Look, OnOrb, Armed, OnMap, Answer, PutBack };
    Phase m_phase = Phase::Idle;
    Item m_now;
    Orb m_orb = Orb::None;
    std::string m_seen, m_before;          // the last reading of the waystone, and how it was before the orb
    TabPath m_path;
    int m_tab = -1, m_active = -1, m_odd = 0, m_same = 0, m_gone = 0, m_used = 0;
    uint64_t m_since = 0, m_seq = 0, m_ownClick = 0, m_ownMove = 0;
    bool m_inHand = false, m_leftUp = false, m_pointed = false;

    void ended() override { m_phase = Phase::Idle; }
    static std::string state(const Item& i) {
        constexpr const char* names[] = {"normal", "magic", "rare", "unique"};
        return std::string(i.rarity >= 0 && i.rarity < 4 ? names[i.rarity] : "unknown") + ", " + std::to_string(i.affixes) + " modifiers";
    }
    static std::string signature(const Item& i) { return i.detailsRead ? state(i) + "\n" + i.mods : ""; }
    const Item* find(const Reading& s) const {
        for (auto& i : s.bag) if (i.x == m_now.x && i.y == m_now.y && i.path == m_now.path) return &i;
        return nullptr;
    }
    // Any click or real mouse movement of the player ends the run, in every phase. nullptr: nothing happened.
    const char* playerActs(uint64_t now) {
        const auto own = [&](uint64_t at) { return at && now - at <= kOwnInput; };
        if (In::down(VK_RBUTTON) && !own(this->m_ownRight)) return "you clicked";
        // The click on the button itself has to end first.
        if (!In::down(VK_LBUTTON)) m_leftUp = true;
        else if (m_leftUp && !own(m_ownClick)) return "you clicked";
        // Until the run has moved the mouse for the first time, the hand may still come from the button.
        POINT p{};
        if (!m_pointed || now - m_ownMove < 30 || !In::cursor(p)) return nullptr;
        return std::abs(p.x - m_point.x) > kMouseSlack || std::abs(p.y - m_point.y) > kMouseSlack ? "you moved the mouse" : nullptr;
    }
    // False: the run has stopped.
    bool newReading(const Reading& s, uint64_t now) {
        m_odd = s.activeTab != m_active || s.stash.path != m_path || s.stash.id != m_tab ? m_odd + 1 : 0;
        if (m_odd >= 3) { stop("another stash tab was opened"); return false; }
        if (m_odd || s.askedAt <= m_since || (m_phase != Phase::Look && m_phase != Phase::Answer)) return true;
        const auto* i = find(s);
        // Without an orb in hand the click picks the waystone up. A second click puts it back.
        if (!i) {
            if (++m_gone < 2) return true;
            if (m_phase != Phase::Answer || !s.cursorItems) { stop("the waystone is no longer in its place"); return false; }
            event("the waystone is on the cursor, putting it back");
            In::click(m_point);
            m_since = m_ownClick = now;
            m_phase = Phase::PutBack;
            return true;
        }
        m_gone = 0;
        // The same twice in a row: the game changes rarity and modifiers one after the other.
        const auto is = signature(*i);
        m_same = !is.empty() && is == m_seen ? m_same + 1 : 0;
        m_seen = is;
        if (m_same < 1) return true;
        if (m_phase == Phase::Answer) {
            if (is == m_before) return true;                      // not yet
            ++m_result.moved;
            event("now " + state(*i));
            m_since = now - 1;
            m_phase = Phase::Look;
        }
        m_now = *i;
        return true;
    }
    void look(const Reading& s, uint64_t now) {
        if (m_same < 1) { if (now - m_since > kAnswer) stop("the waystone could not be read"); return; }
        if (m_now.affixes >= kFullMap) return finish(true);
        if (m_used && now - m_since < static_cast<uint64_t>(m_opt.clickDelay)) return;
        m_orb = nextOrb(m_now);
        if (m_orb == Orb::None) { if (now - m_since > kAnswer) stop("no orb fits this waystone"); return; }
        if (m_used >= kMaxOrbs) return stop("it took more orbs than it should");
        const auto* orb = findOrb(s.stash, m_orb);
        if (!orb) return stop(std::string("no ") + kOrbs[static_cast<int>(m_orb)].name + " in this tab");
        m_before = signature(m_now);
        event(std::string("use ") + kOrbs[static_cast<int>(m_orb)].name);
        if (!pointAt(orb->box.x + orb->box.w * .5f, orb->box.y + orb->box.h * .5f)) return;
        m_since = m_ownMove = now;
        m_pointed = true;
        m_phase = Phase::OnOrb;
    }
};
}
