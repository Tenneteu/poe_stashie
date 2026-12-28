// Stashie: sorts the bag into stash tabs by rules.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
// Uses code from Quick Stash, Copyright (C) Omer Faruk ARPA and POEFixer contributors (GPL-3.0).
#include "imgui/imgui.h"
#include "plugin_sdk/PluginSDK.h"
#include "src/Dump.h"
#include "src/Input.h"
#include "src/Ui.h"
#include "third_party/quickstash/ItemClasses.cpp"
#include "third_party/quickstash/GameHighlight.cpp"
#pragma comment(lib, "user32.lib")

// Fills Dear ImGui's word-wrap classes in this DLL's own copy, else wrapped text breaks inside words.
IMGUI_API void ImTextInitClassifiers();

namespace {
using namespace stashie;

struct Stashie final : Plugin {
    Settings settings;
    Options saved;
    Reader reader{ctx()};
    Runner<Win32Input> runner;
    Taker<Win32Input> taker;
    Searcher<Win32Input> searcher;
    SettingsUi ui;
    HardwareClick hardware, takeClick;
    std::vector<HardwareClick> searchClicks;
    EventsService::Token frameToken{};
    bool enabled = false, loaded = false, overButton = false, applied = false, drew = false, runWas = false, stopWas = false;
    uint64_t previewUntil = 0, messageUntil = 0;
    std::string message, dumpNote;
    bool messageAtStash = false;

    bool busy() const { return runner.running() || taker.running() || searcher.running(); }
    void resetClicks() { hardware.reset(); takeClick.reset(); for (auto& c : searchClicks) c.reset(); }

    const char* GetName() const override { return "poe_stashie"; }
    bool WantsOverlay() const override { return enabled; }
    EventsService& events() { return const_cast<EventsService&>(ctx()->Events); }

    void OnEnable(bool) override {
        settings.load(DirectoryPath());
        saved = settings.opt;
        loaded = true;
        if (!HostCompatible() || enabled) return;
        runWas = stopWas = true;     // a key held while enabling does not count
        resetClicks();
        reader.setJudging(true);
        reader.start();
        frameToken = events().OnFrame([this] { onFrame(); });
        enabled = true;
    }
    void OnDisable() override {
        for (Run<Win32Input>* r : std::initializer_list<Run<Win32Input>*>{&runner, &taker, &searcher}) r->stop("the plugin was disabled", false);
        if (frameToken.Valid()) { events().Unsubscribe(frameToken); frameToken = {}; }
        reader.stop();
        if (enabled) ctx()->Overlay.SetWantsOverlayInput(false);
        enabled = overButton = applied = false;
        ui.capture.target = nullptr;
        messageUntil = previewUntil = 0;
        SaveSettings();
    }
    void SaveSettings() override {
        if (!loaded || settings.opt == saved) return;
        settings.opt.clamp();
        settings.save(DirectoryPath());
        saved = settings.opt;
    }
    void say(const std::string& s, bool atStash = false) { message = s; messageAtStash = atStash; messageUntil = GetTickCount64() + 7000; }
    void dump(const char* reason, const Result* run) {
        auto s = reader.latest();
        const auto name = writeDump(DirectoryPath(), buildDump(s.get(), settings.opt, run, reason, PluginSDK_GetInfo()->version, reader.faults()));
        dumpNote = name.empty() ? "The dump file could not be written." : "Written: dumps\\" + name;
    }
    void trigger() {
        const auto s = fresh();
        if (!s) return;
        if (ctx()->Game.IsHostAutomationActive()) return say("POEFixer is using the mouse, try again later");
        if (settings.opt.previewOnly) {
            previewUntil = GetTickCount64() + 10000;
            say("Preview only: nothing is clicked");
            if (settings.opt.dumpRuns) dump("preview", nullptr);
            return;
        }
        reader.setFast(true);
        started(runner.start(*s, settings.opt, ctx()->Game.GetGameWindow()), false);
    }
    // The reading a new run may start from, nullptr when none may start now.
    ReadingPtr fresh() const {
        const auto s = reader.latest();
        return busy() || !s || GetTickCount64() - s->at > 1000 ? nullptr : s;
    }
    void started(const std::string& problem, bool atStash) {
        if (problem.empty()) { overButton = applied = false; ctx()->Overlay.SetWantsOverlayInput(false); ctx()->Log.Info("Stashie: run started"); return; }
        reader.setFast(false);
        say(problem, atStash);
    }
    void take() {
        const auto s = fresh();
        if (!s) return;
        if (ctx()->Game.IsHostAutomationActive()) return say("POEFixer is using the mouse, try again later", true);
        if (settings.opt.previewOnly) { say("Preview only: nothing is clicked", true); if (settings.opt.dumpRuns) dump("preview", nullptr); return; }
        reader.setFast(true);
        started(taker.start(*s, settings.opt, ctx()->Game.GetGameWindow()), true);
    }
    void search(const std::string& text) {
        const auto s = fresh();
        if (!s) return;
        if (ctx()->Game.IsHostAutomationActive()) return say("POEFixer is using the mouse, try again later", true);
        if (settings.opt.previewOnly) return say("Preview only: nothing is typed", true);
        if (wideLength(text) > kSearchMax) return say("The search text is longer than 250 characters", true);
        reader.setFast(true);
        started(searcher.start(*s, settings.opt, ctx()->Game.GetGameWindow(), text), true);
    }
    void searchEnded() {
        reader.setFast(false);
        const auto& r = searcher.result();
        if (!r.stopped.empty()) say("Search: " + r.stopped, true);
        ctx()->Log.Info(("Stashie: search " + (r.stopped.empty() ? std::string("set") : r.stopped)).c_str());
        if (settings.opt.dumpRuns && !r.stopped.empty()) dump("search", &r);
    }
    void ended(const Result& r, bool atStash) {
        reader.setFast(false);
        reader.setJudging(true);
        std::string text = std::to_string(r.moved) + " of " + std::to_string(r.planned) + " moved";
        if (!r.stopped.empty()) text += ", " + r.stopped;
        for (auto& n : r.notes) text += "; " + n;
        say(text, atStash);
        ctx()->Log.Info(("Stashie: " + text).c_str());
        if (settings.opt.dumpRuns) dump(atStash ? "take" : "run", &r);
    }
    void rememberTabs() {
        const auto s = reader.latest();
        if (!s || !s->stashOpen() || s->tabs.empty()) return;
        std::vector<std::string> names;
        for (auto& t : s->tabs) {
            if (t.index < 0 || t.index > 2000) continue;
            if (names.size() <= static_cast<size_t>(t.index)) names.resize(t.index + 1);
            names[t.index] = t.name;
        }
        if (names != settings.opt.knownTabs) settings.opt.knownTabs = std::move(names);
        const auto& v = s->stash;
        if (!v.inFolder.empty() && settings.opt.knownFolders[v.path.front()] != v.inFolder) settings.opt.knownFolders[v.path.front()] = v.inFolder;
    }
    // Every frame, also when the overlay is hidden: a run must never stall with Ctrl held.
    void onFrame() {
        if (!enabled) return;
        auto& g = ctx()->Game;
        auto pressed = [](int key, bool& was) { const bool now = key && Win32Input::down(key); const bool hit = now && !was; was = now; return hit; };
        const bool run = pressed(settings.opt.runKey, runWas), stop = pressed(settings.opt.stopKey, stopWas);
        if (busy()) {
            Around a;
            a.inGame = g.IsInGame(); a.front = frontWindow(g.GetGameWindow()); a.menuOpen = g.IsMenuVisible();
            a.hostAutomation = g.IsHostAutomationActive(); a.area = g.GetAreaChangeCounter();
            a.stopPressed = run || stop;
            const auto s = reader.latest();
            if (runner.running()) { reader.setJudging(false); runner.tick(s, a); if (!runner.running()) ended(runner.result(), false); }
            else if (taker.running()) { taker.tick(s, a); reader.setJudging(!taker.confirmed()); if (!taker.running()) ended(taker.result(), true); }
            else { searcher.tick(s, a); if (!searcher.running()) searchEnded(); }
            return;
        }
        rememberTabs();
        const bool usable = g.IsInGame() && g.IsForeground();
        // The mouse is asked for one frame after it reached the button, and dropped when nothing is drawn.
        applied = usable && overButton && drew;
        drew = false;
        ctx()->Overlay.SetWantsOverlayInput(applied);
        if (run && usable && !g.IsMenuVisible() && !ui.capture.target) trigger();
        if (settings.opt != saved && !g.IsMenuVisible()) SaveSettings();
    }
    bool bind() {
        if (!HostCompatible() || !ctx()->ImGuiContext) return false;
        ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        ImTextInitClassifiers();
        return true;
    }
    void DrawUI() override {
        if (!enabled || !bind()) return;
        drew = true;
        overButton = false;
        auto& g = ctx()->Game;
        const auto s = reader.latest();
        const auto now = GetTickCount64();
        if (!g.IsInGame() || !g.IsForeground() || !s || !s->bagOpen || now - s->at > 1500) { resetClicks(); return; }
        const auto& o = settings.opt;
        const auto m = metrics(s->cell, o.scalePct);
        const float unit = std::clamp(s->cell / 52.f, .6f, 3.f);
        const ImVec2 pos(std::floor(s->gridX + o.offsetX * unit), std::floor(s->gridY - m.height - std::round(16 * m.scale) + o.offsetY * unit));
        const auto& v = s->stash;
        const ImVec2 takePos(std::floor(v.search.x + o.takeX * unit), std::floor(v.search.y - m.height - std::round(8 * m.scale) + o.takeY * unit));
        if (busy()) {
            resetClicks();
            if (searcher.running()) return;
            const bool taking = taker.running();
            const int done = taking ? taker.done() : runner.done(), total = taking ? taker.total() : runner.total();
            drawPanel(taking && v.search.set() ? takePos : pos, m, "Transferring " + std::to_string(done) + " / " + std::to_string(total),
                      o.rightClickStops ? "right-click stops" : keyName(o.stopKey) + " stops", static_cast<float>(done) / std::max(1, total));
            return;
        }
        const bool atStash = messageAtStash && v.search.set();
        if (now < messageUntil) { const auto at = atStash ? takePos : pos; drawPanel({at.x, at.y - m.height - 4}, m, message, "", -1); }
        if (!s->stashOpen()) { resetClicks(); return; }
        if (v.search.set()) stashButtons(*s, m, takePos); else { takeClick.reset(); searchClicks.clear(); }
        const auto plan = makePlan(s->bag, o.rules, s->tabs, [&](int x, int y) { return o.isProtected(x, y); });
        ButtonState b;
        if (o.showButton) {
            const bool can = !g.IsMenuVisible() && !g.IsHostAutomationActive() && !plan.steps.empty();
            b = drawButton("##poe_stashieButton", pos, m, o.previewOnly ? "Preview" : "Transfer", buttonCount(plan), can);
            const bool click = pressed(b, hardware, can);
            const auto hint = unpricedHint(plan);
            if (b.hovered && now >= messageUntil && !hint.empty()) drawPanel({pos.x, pos.y - m.height - 4}, m, hint, "", -1);
            if (click) trigger();
        }
        if (o.showTargets || b.hovered || now < previewUntil) drawTargets(*s, plan, o, m, g.IsMenuVisible());
    }
    // Whether the button was clicked, by ImGui or, in click-through mode, by the mouse button itself.
    bool pressed(ButtonState& b, HardwareClick& direct, bool can) {
        const bool over = inside(ImGui::GetIO().MousePos, b.a, b.b);
        overButton = overButton || over;
        b.hovered = b.hovered || over;
        const bool raw = direct.update(ctx()->Game.IsOverlayMode() && can && (b.windowHovered || !ImGui::GetIO().WantCaptureMouse), b.a, b.b);
        return b.clicked || raw;
    }
    // Around the stash's search box: Transfer above it, the search buttons below it.
    void stashButtons(const Reading& s, const Metrics& m, ImVec2 takePos) {
        const auto& o = settings.opt;
        const auto& v = s.stash;
        const bool idle = !ctx()->Game.IsMenuVisible() && !ctx()->Game.IsHostAutomationActive();
        if (o.showTake && takeAllowed(v, o.takeBlocked, o.skipCurrencyTab)) {
            const auto plan = takePlan(v, s.bag);
            const bool can = idle && !plan.items.empty();
            auto b = drawButton("##poe_stashieTake", takePos, m, takeLabel(v), takeCount(plan, v), can);
            const bool click = pressed(b, takeClick, can);
            const auto hint = takeHint(plan, v);
            if (b.hovered) {
                drawTaken(plan, m, ctx()->Game.IsMenuVisible());
                if (GetTickCount64() >= messageUntil && !hint.empty()) drawPanel({takePos.x, takePos.y - m.height - 4}, m, hint, "", -1);
            }
            if (click) take();
        } else takeClick.reset();
        searchClicks.resize(o.searches.size());
        const float gap = std::round(5 * m.scale), left = std::floor(v.label.x), right = v.search.x + v.search.w;
        float x = left, y = std::floor(std::max(v.search.y + v.search.h, v.label.y + v.label.h) + gap);
        for (size_t n = 0; n < o.searches.size(); ++n) {
            const auto& q = o.searches[n];
            if (!o.showSearches || q.label.empty() || trimmed(q.text).empty() || !(q.tab.empty() ? isMapTab(v) : samePath(q.tab, v.path))) { searchClicks[n].reset(); continue; }
            const float w = buttonWidth(m, q.label, "");
            if (x > left && x + w > right) { x = left; y += m.height + gap; }
            const bool lit = v.text == trimmed(q.text);
            auto b = drawButton(("##poe_stashieSearch" + std::to_string(n)).c_str(), {x, y}, m, q.label, "", idle, lit);
            if (pressed(b, searchClicks[n], idle)) { search(lit ? "" : q.text); return; }
            x += w + gap;
        }
    }
    void DrawSettings() override {
        if (!bind()) return;
        if (!loaded) { settings.load(DirectoryPath()); saved = settings.opt; loaded = true; }
        const auto s = reader.latest();
        ImGui::TextWrapped("Sorts your bag into stash tabs by your rules, and takes items from the stash. Moving items is automated input, which the game's terms forbid. Use it at your own risk.");
        if (!settings.error.empty()) ImGui::TextWrapped("%s", settings.error.c_str());
        ImGui::BeginDisabled(busy());
        ui.draw(settings.opt, s.get());
        ImGui::EndDisabled();
        ImGui::SeparatorText("Diagnostics");
        ImGui::Checkbox("Write a dump file after each run", &settings.opt.dumpRuns);
        if (ImGui::Button("Write a dump file now")) dump("button", nullptr);
        if (!dumpNote.empty()) { ImGui::SameLine(); ImGui::TextUnformatted(dumpNote.c_str()); }
        ImGui::TextWrapped("Dump files hold the items in your bag and in the open stash tab, tab names, the search text, rules and what a run did. They stay in the plugin's dumps folder, the newest 40 are kept.");
        if (s && s->stashOpen()) ImGui::Text("Stash: %d tabs, open tab: %s", static_cast<int>(s->tabs.size()), s->activeTab < 0 ? "unknown" : std::to_string(s->activeTab + 1).c_str());
        else ImGui::TextUnformatted("Stash: closed");
        if (int n = reader.faults()) ImGui::Text("Read failures: %d", n);
        if (settings.opt != saved && !ImGui::IsAnyItemActive()) SaveSettings();
    }
};
}
extern "C" PLUGIN_API Plugin* CreatePlugin() { return new Stashie; }
extern "C" PLUGIN_API void DestroyPlugin(Plugin* p) { delete p; }
POEFIXER_PLUGIN_INFO("poe_stashie","Stashie","0.3.0","Tenneteu","Sorts your bag into stash tabs by your own rules, for example all jewels into one tab, with one click on Transfer.")
