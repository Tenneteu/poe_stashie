// Mouse and keyboard calls of a run.
//
// Derived from Quick Stash's Win32Input.h, Copyright (C) Omer Faruk ARPA and POEFixer contributors.
// Changes (Shift and arrow keys, tick clock): Copyright (C) Tenneteu.
// Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include <Windows.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace stashie {
// Whose window is in front. POEFixer's own overlay takes the front when its button is clicked, and while
// the front changes hands Windows reports no window at all for a moment.
enum class Front { Game, Poefixer, Nobody, Other };
inline Front frontWindow(HWND game) {
    const HWND w = GetForegroundWindow();
    if (!w) return Front::Nobody;
    DWORD owner = 0, gameOwner = 0;
    GetWindowThreadProcessId(w, &owner);
    GetWindowThreadProcessId(game, &gameOwner);
    if (w == game || (owner && owner == gameOwner)) return Front::Game;
    return owner == GetCurrentProcessId() ? Front::Poefixer : Front::Other;
}

struct Win32Input {
    static void activate(HWND w) { SetForegroundWindow(w); }
    static uint64_t now() { return GetTickCount64(); }
    static bool down(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }
    static bool alive(HWND w) { return w && IsWindow(w); }
    static bool cursor(POINT& p) { return GetCursorPos(&p) != 0; }
    static bool toScreen(HWND w, POINT& p) { return alive(w) && ClientToScreen(w, &p); }
    static void move(POINT p) { auto in = mouse(p, 0); SendInput(1, &in, sizeof(in)); }
    // Both events carry the target, so a hand on the mouse cannot send the click to a neighbouring slot.
    static void click(POINT p) {
        INPUT in[2] = {mouse(p, MOUSEEVENTF_LEFTDOWN), mouse(p, MOUSEEVENTF_LEFTUP)};
        SendInput(2, in, sizeof(INPUT));
    }
    static void rightClick(POINT p) {
        INPUT in[2] = {mouse(p, MOUSEEVENTF_RIGHTDOWN), mouse(p, MOUSEEVENTF_RIGHTUP)};
        SendInput(2, in, sizeof(INPUT));
    }
    static void key(int vk, bool press) {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = static_cast<WORD>(vk);
        in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
        in.ki.dwFlags = KEYEVENTF_SCANCODE | (press ? 0 : KEYEVENTF_KEYUP) | (vk == VK_LEFT || vk == VK_RIGHT ? KEYEVENTF_EXTENDEDKEY : 0);
        SendInput(1, &in, sizeof(in));
    }
    // Characters, not keys: the same on every keyboard layout.
    static void type(const std::wstring& text) {
        std::vector<INPUT> in;
        for (wchar_t c : text) for (DWORD up : {0ul, static_cast<DWORD>(KEYEVENTF_KEYUP)}) {
            INPUT i{};
            i.type = INPUT_KEYBOARD;
            i.ki.wScan = c;
            i.ki.dwFlags = KEYEVENTF_UNICODE | up;
            in.push_back(i);
        }
        if (!in.empty()) SendInput(static_cast<UINT>(in.size()), in.data(), sizeof(INPUT));
    }
    // Exchanges the clipboard's text with `text`. False, and nothing changed, when it holds something other than text.
    static bool swapClipboard(std::wstring& text) {
        if (!OpenClipboard(nullptr)) return false;
        std::wstring old;
        bool ok = CountClipboardFormats() == 0;
        if (auto h = GetClipboardData(CF_UNICODETEXT)) if (auto p = static_cast<const wchar_t*>(GlobalLock(h))) { old = p; GlobalUnlock(h); ok = true; }
        auto memory = ok ? GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t)) : nullptr;
        if (memory) {
            memcpy(GlobalLock(memory), text.c_str(), (text.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(memory);
            EmptyClipboard();
            if (!text.empty() && !SetClipboardData(CF_UNICODETEXT, memory)) { GlobalFree(memory); ok = false; }
            if (text.empty()) GlobalFree(memory);
        } else ok = false;
        CloseClipboard();
        if (ok) text = old;
        return ok;
    }
private:
    static INPUT mouse(POINT p, DWORD button) {
        auto axis = [](int pixel, int origin, int size) {
            const int span = std::max(1, size - 1);
            return static_cast<LONG>((static_cast<long long>(pixel - origin) * 65535 + span / 2) / span);
        };
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dx = axis(p.x, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_CXVIRTUALSCREEN));
        in.mi.dy = axis(p.y, GetSystemMetrics(SM_YVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN));
        in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK | button;
        return in;
    }
};
}
