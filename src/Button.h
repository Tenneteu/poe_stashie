// The Transfer button, the progress panel and the item labels over the bag.
//
// Derived from Quick Stash's Overlay.h, Copyright (C) Omer Faruk ARPA and POEFixer contributors.
// Changes (item labels, message line): Copyright (C) Tenneteu.
// Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "Reader.h"
#include "Settings.h"
#include "imgui/imgui.h"
#include <cfloat>
#include <cmath>

namespace stashie {
struct Metrics { float scale, text, padX, padY, rounding, height; };
inline Metrics metrics(float cell, int percent) {
    Metrics m{};
    m.scale = std::clamp(cell / 52.f, .6f, 3.f) * percent / 100.f;     // 52 px: the bag cell at 1920x1080
    m.text = std::round(std::clamp(14 * m.scale, 10.f, 40.f));
    m.padX = std::round(9 * m.scale); m.padY = std::round(4 * m.scale); m.rounding = std::round(3 * m.scale);
    m.height = m.text + m.padY * 2;
    return m;
}
inline constexpr ImU32 kPanel = IM_COL32(20, 16, 11, 228), kPanelHover = IM_COL32(36, 29, 19, 238), kPanelActive = IM_COL32(12, 10, 7, 245),
    kFrame = IM_COL32(122, 99, 52, 255), kFrameHover = IM_COL32(186, 152, 86, 255), kText = IM_COL32(214, 190, 120, 255),
    kCount = IM_COL32(150, 210, 255, 255), kDim = IM_COL32(170, 160, 140, 255);

inline ImVec2 textSize(float px, const std::string& s) { return ImGui::GetFont()->CalcTextSizeA(px, FLT_MAX, 0, s.c_str()); }
inline void text(ImDrawList* dl, float px, ImVec2 p, ImU32 color, const std::string& s) {
    const ImU32 shadow = IM_COL32(0, 0, 0, color >> IM_COL32_A_SHIFT);
    dl->AddText(ImGui::GetFont(), px, {p.x + 1, p.y + 1}, shadow, s.c_str());
    dl->AddText(ImGui::GetFont(), px, p, color, s.c_str());
}
inline ImU32 fade(ImU32 c, float f) { return (c & ~IM_COL32_A_MASK) | static_cast<ImU32>((c >> IM_COL32_A_SHIFT) * f) << IM_COL32_A_SHIFT; }
inline bool inside(ImVec2 p, ImVec2 a, ImVec2 b) { return p.x >= a.x && p.y >= a.y && p.x < b.x && p.y < b.y; }

inline std::string chaosText(float v) {
    char b[32];
    snprintf(b, sizeof(b), v < 1 ? "%.2f" : v < 10 ? "%.1f" : "%.0f", v);
    return b;
}
// "14   23c", with "+" when some items have no known price. Without any known price only the number of items.
inline std::string buttonCount(const Plan& p) {
    const auto n = p.steps.size();
    if (n == static_cast<size_t>(p.unpriced)) return std::to_string(n);
    return std::to_string(n) + "   " + chaosText(p.value) + (p.unpriced ? "c+" : "c");
}
inline std::string unpricedHint(const Plan& p) {
    if (!p.unpriced) return {};
    return std::to_string(p.unpriced) + (p.unpriced == 1 ? " item has" : " items have") + " no known price";
}
inline std::string takeLabel(const StashView& v) { return v.text.empty() ? "Transfer" : "Transfer Filtered"; }
inline std::string takeCount(const TakePlan& p, const StashView& v) {
    return p.ready ? std::to_string(p.items.size()) : v.highlight == Highlight::Unreadable ? "?" : "...";
}
inline std::string takeHint(const TakePlan& p, const StashView& v) {
    if (v.highlight == Highlight::Unreadable) return "POEFixer cannot read which items the game highlights";
    const int rest = p.wanted - static_cast<int>(p.items.size());
    return p.ready && rest > 0 ? "No room in the bag for " + std::to_string(rest) + " more" : "";
}
struct ButtonState { bool clicked = false, hovered = false, windowHovered = false; ImVec2 a, b; };
inline float buttonWidth(const Metrics& m, const std::string& label, const std::string& count) {
    const float inner = textSize(m.text, label).x + (count.empty() ? 0 : m.padX * .8f) + textSize(m.text, count).x;
    return std::round(std::max(inner + m.padX * 2, 64 * m.scale));
}
// `id`: one window per button. `lit`: its search is the one in the box.
inline ButtonState drawButton(const char* id, ImVec2 pos, const Metrics& m, const std::string& label, const std::string& count, bool enabled, bool lit = false) {
    ButtonState r;
    const auto ls = textSize(m.text, label), cs = textSize(m.text, count);
    const float gap = count.empty() ? 0 : m.padX * .8f, inner = ls.x + gap + cs.x;
    const ImVec2 size(buttonWidth(m, label, count), m.height);
    r.a = {std::floor(pos.x), std::floor(pos.y)};
    r.b = {r.a.x + size.x, r.a.y + size.y};
    ImGui::SetNextWindowPos(r.a, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
    if (ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse)) {
        r.windowHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        ImGui::BeginDisabled(!enabled);
        r.clicked = ImGui::InvisibleButton("##transfer", size) && enabled;
        r.hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
        const bool held = ImGui::IsItemActive(), hot = enabled && r.hovered;
        ImGui::EndDisabled();
        auto* dl = ImGui::GetWindowDrawList();
        const float alpha = enabled ? 1.f : .5f;
        dl->AddRectFilled(r.a, r.b, fade(held ? kPanelActive : hot ? kPanelHover : kPanel, alpha), m.rounding);
        dl->AddRect(r.a, r.b, fade(lit ? kCount : hot ? kFrameHover : kFrame, alpha), m.rounding, std::max(1.f, std::round(m.scale)));
        const ImVec2 at(r.a.x + (size.x - inner) * .5f, r.a.y + (size.y - ls.y) * .5f);
        text(dl, m.text, at, fade(enabled ? kText : kDim, alpha), label);
        if (!count.empty()) text(dl, m.text, {at.x + ls.x + gap, at.y}, fade(kCount, alpha), count);
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
    return r;
}
// In click-through overlay mode ImGui does not get the press, so the button is watched directly.
struct HardwareClick {
    bool was = false, onButton = false;
    void reset() { was = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0; onButton = false; }
    bool update(bool allowed, ImVec2 a, ImVec2 b) {
        const bool now = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        const bool over = allowed && ImGui::IsMousePosValid() && inside(ImGui::GetIO().MousePos, a, b);
        if (now && !was) onButton = over;
        const bool clicked = !now && was && onButton && over;
        if (!now) onButton = false;
        was = now;
        return clicked;
    }
};
inline void drawPanel(ImVec2 pos, const Metrics& m, const std::string& line, const std::string& hint, float part) {
    auto* dl = ImGui::GetBackgroundDrawList();
    const auto ls = textSize(m.text, line), hs = textSize(m.text, hint);
    const float bar = part < 0 ? 0 : std::max(3.f, std::round(4 * m.scale));
    const float w = std::round(ls.x + (hint.empty() ? 0 : m.padX * 2 + hs.x) + m.padX * 2);
    const ImVec2 b(pos.x + w, pos.y + m.padY * (bar > 0 ? 3 : 2) + ls.y + bar);
    dl->AddRectFilled(pos, b, kPanel, m.rounding);
    dl->AddRect(pos, b, kFrame, m.rounding, std::max(1.f, std::round(m.scale)));
    text(dl, m.text, {pos.x + m.padX, pos.y + m.padY}, kText, line);
    if (!hint.empty()) text(dl, m.text, {b.x - m.padX - hs.x, pos.y + m.padY}, kDim, hint);
    if (bar <= 0) return;
    const float y = pos.y + m.padY * 2 + ls.y, x0 = pos.x + m.padX, x1 = b.x - m.padX;
    dl->AddRectFilled({x0, y}, {x1, y + bar}, IM_COL32(0, 0, 0, 160), bar * .5f);
    if (part > 0) dl->AddRectFilled({x0, y}, {x0 + (x1 - x0) * std::min(part, 1.f), y + bar}, kFrameHover, bar * .5f);
}
// A frame around every item in the stash that would be taken.
inline void drawTaken(const TakePlan& plan, const Metrics& m, bool menuOpen) {
    auto* dl = menuOpen ? ImGui::GetBackgroundDrawList() : ImGui::GetForegroundDrawList();
    for (auto& i : plan.items) dl->AddRect({i.box.x + 1, i.box.y + 1}, {i.box.x + i.box.w - 1, i.box.y + i.box.h - 1}, kCount, m.rounding, std::max(1.f, std::round(1.5f * m.scale)));
}
// The destination over every item that a run would move. In the front layer, where the price plugin draws too:
// which plugin comes last there is up to POEFixer, so the label also keeps to the middle of the item, between
// the stack size at the top and the price at the bottom. Behind the windows while the POEFixer menu is open.
inline void drawTargets(const Reading& s, const Plan& plan, const Options& o, const Metrics& m, bool menuOpen) {
    auto* dl = menuOpen ? ImGui::GetBackgroundDrawList() : ImGui::GetForegroundDrawList();
    const float px = std::max(10.f, std::round(m.text * .8f));
    for (auto& st : plan.steps) {
        const ImVec2 a(s.gridX + st.item.x * s.cell + 1, s.gridY + st.item.y * s.cell + 1);
        const ImVec2 b(a.x + st.item.w * s.cell - 2, a.y + st.item.h * s.cell - 2);
        dl->AddRect(a, b, kCount, m.rounding, std::max(1.f, std::round(1.5f * m.scale)));
        std::string label = st.tab < 0 ? "affinity" : o.rules[st.rule].tab.name;
        dl->PushClipRect(a, b, true);
        const auto size = textSize(px, label);
        const float y = std::floor((a.y + b.y - size.y) * .5f);
        dl->AddRectFilled({a.x + 1, y - 1}, {std::min(b.x - 1, a.x + size.x + 6), y + size.y + 1}, kPanel);
        text(dl, px, {a.x + 3, y}, kText, label);
        dl->PopClipRect();
    }
}
}
