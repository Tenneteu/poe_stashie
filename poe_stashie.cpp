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
    SettingsUi ui;
    HardwareClick hardware;
    EventsService::Token frameToken{};
    bool enabled = false, loaded = false, overButton = false, applied = false, drew = false, runWas = false, stopWas = false;
    uint64_t previewUntil = 0, messageUntil = 0;
    std::string message, dumpNote;

    const char* GetName() const override { return "poe_stashie"; }
    bool WantsOverlay() const override { return enabled; }
    EventsService& events() { return const_cast<EventsService&>(ctx()->Events); }

    void OnEnable(bool) override {
        settings.load(DirectoryPath());
        saved = settings.opt;
        loaded = true;
        if (!HostCompatible() || enabled) return;
        runWas = stopWas = true;     // a key held while enabling does not count
        hardware.reset();
        reader.start();
        frameToken = events().OnFrame([this] { onFrame(); });
        enabled = true;
    }
    void OnDisable() override {
        runner.stop("the plugin was disabled", false);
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
    void say(const std::string& s) { message = s; messageUntil = GetTickCount64() + 7000; }
    void dump(const char* reason, const Result* run) {
        auto s = reader.latest();
        const auto name = writeDump(DirectoryPath(), buildDump(s.get(), settings.opt, run, reason, PluginSDK_GetInfo()->version, reader.faults()));
        dumpNote = name.empty() ? "The dump file could not be written." : "Written: dumps\\" + name;
    }
    void trigger() {
        if (runner.running()) return;
        const auto s = reader.latest();
        if (!s || GetTickCount64() - s->at > 1000) return;
        if (ctx()->Game.IsHostAutomationActive()) return say("POEFixer is using the mouse, try again later");
        if (settings.opt.previewOnly) {
            previewUntil = GetTickCount64() + 10000;
            say("Preview only: nothing is clicked");
            if (settings.opt.dumpRuns) dump("preview", nullptr);
            return;
        }
        reader.setFast(true);
        const auto problem = runner.start(*s, settings.opt, ctx()->Game.GetGameWindow());
        if (problem.empty()) { overButton = applied = false; ctx()->Overlay.SetWantsOverlayInput(false); ctx()->Log.Info("Stashie: run started"); return; }
        reader.setFast(false);
        say(problem);
    }
    void ended() {
        reader.setFast(false);
        const auto& r = runner.result();
        std::string text = std::to_string(r.moved) + " of " + std::to_string(r.planned) + " moved";
        if (!r.stopped.empty()) text += ", " + r.stopped;
        for (auto& n : r.notes) text += "; " + n;
        say(text);
        ctx()->Log.Info(("Stashie: " + text).c_str());
        if (settings.opt.dumpRuns) dump("run", &r);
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
    }
    // Every frame, also when the overlay is hidden: a run must never stall with Ctrl held.
    void onFrame() {
        if (!enabled) return;
        auto& g = ctx()->Game;
        auto pressed = [](int key, bool& was) { const bool now = key && Win32Input::down(key); const bool hit = now && !was; was = now; return hit; };
        const bool run = pressed(settings.opt.runKey, runWas), stop = pressed(settings.opt.stopKey, stopWas);
        if (runner.running()) {
            Around a;
            a.inGame = g.IsInGame(); a.front = frontWindow(g.GetGameWindow()); a.menuOpen = g.IsMenuVisible();
            a.hostAutomation = g.IsHostAutomationActive(); a.area = g.GetAreaChangeCounter();
            a.stopPressed = run || stop;
            runner.tick(reader.latest(), a);
            if (!runner.running()) ended();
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
        if (!g.IsInGame() || !g.IsForeground() || !s || !s->bagOpen || now - s->at > 1500) { hardware.reset(); return; }
        const auto& o = settings.opt;
        const auto m = metrics(s->cell, o.scalePct);
        const float unit = std::clamp(s->cell / 52.f, .6f, 3.f);
        const ImVec2 pos(std::floor(s->gridX + o.offsetX * unit), std::floor(s->gridY - m.height - std::round(16 * m.scale) + o.offsetY * unit));
        if (runner.running()) {
            hardware.reset();
            const std::string line = "Transferring " + std::to_string(runner.done()) + " / " + std::to_string(runner.total());
            drawPanel(pos, m, line, o.rightClickStops ? "right-click stops" : keyName(o.stopKey) + " stops", static_cast<float>(runner.done()) / std::max(1, runner.total()));
            return;
        }
        if (now < messageUntil) drawPanel({pos.x, pos.y - m.height - 4}, m, message, "", -1);
        if (!s->stashOpen()) { hardware.reset(); return; }
        const auto plan = makePlan(s->bag, o.rules, s->tabs, [&](int x, int y) { return o.isProtected(x, y); });
        ButtonState b;
        if (o.showButton) {
            const bool can = !g.IsMenuVisible() && !g.IsHostAutomationActive() && !plan.steps.empty();
            b = drawButton(pos, m, o.previewOnly ? "Preview" : "Transfer", buttonCount(plan), can);
            overButton = inside(ImGui::GetIO().MousePos, b.a, b.b);
            const bool raw = hardware.update(g.IsOverlayMode() && can && (b.windowHovered || !ImGui::GetIO().WantCaptureMouse), b.a, b.b);
            const auto hint = unpricedHint(plan);
            if ((b.hovered || overButton) && now >= messageUntil && !hint.empty()) drawPanel({pos.x, pos.y - m.height - 4}, m, hint, "", -1);
            if (b.clicked || raw) trigger();
        }
        if (o.showTargets || b.hovered || overButton || now < previewUntil) drawTargets(*s, plan, o, m, g.IsMenuVisible());
    }
    void DrawSettings() override {
        if (!bind()) return;
        if (!loaded) { settings.load(DirectoryPath()); saved = settings.opt; loaded = true; }
        const auto s = reader.latest();
        ImGui::TextWrapped("Sorts your bag into stash tabs by your rules. Moving items is automated input, which the game's terms forbid. Use it at your own risk.");
        if (!settings.error.empty()) ImGui::TextWrapped("%s", settings.error.c_str());
        ImGui::BeginDisabled(runner.running());
        ui.draw(settings.opt, s.get());
        ImGui::EndDisabled();
        ImGui::SeparatorText("Diagnostics");
        ImGui::Checkbox("Write a dump file after each run", &settings.opt.dumpRuns);
        if (ImGui::Button("Write a dump file now")) dump("button", nullptr);
        if (!dumpNote.empty()) { ImGui::SameLine(); ImGui::TextUnformatted(dumpNote.c_str()); }
        ImGui::TextWrapped("Dump files hold bag items, tab names, rules and what a run did. They stay in the plugin's dumps folder, the newest 40 are kept.");
        if (s && s->stashOpen()) ImGui::Text("Stash: %d tabs, open tab: %s", static_cast<int>(s->tabs.size()), s->activeTab < 0 ? "unknown" : std::to_string(s->activeTab + 1).c_str());
        else ImGui::TextUnformatted("Stash: closed");
        if (int n = reader.faults()) ImGui::Text("Read failures: %d", n);
        if (settings.opt != saved && !ImGui::IsAnyItemActive()) SaveSettings();
    }
};
}
extern "C" PLUGIN_API Plugin* CreatePlugin() { return new Stashie; }
extern "C" PLUGIN_API void DestroyPlugin(Plugin* p) { delete p; }
POEFIXER_PLUGIN_INFO("poe_stashie","Stashie","0.2.4","Tenneteu","Sorts your bag into stash tabs by your own rules, for example all jewels into one tab, with one click on Transfer.")
