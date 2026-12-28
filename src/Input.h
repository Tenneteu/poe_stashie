// Mouse and keyboard calls of a run.
//
// Derived from Quick Stash's Win32Input.h, Copyright (C) Omer Faruk ARPA and POEFixer contributors.
// Changes (Shift and arrow keys, tick clock): Copyright (C) Tenneteu.
// Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include <Windows.h>
#include <algorithm>
#include <cstdint>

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
    static void key(int vk, bool press) {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = static_cast<WORD>(vk);
        in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
        in.ki.dwFlags = KEYEVENTF_SCANCODE | (press ? 0 : KEYEVENTF_KEYUP) | (vk == VK_LEFT || vk == VK_RIGHT ? KEYEVENTF_EXTENDEDKEY : 0);
        SendInput(1, &in, sizeof(in));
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
