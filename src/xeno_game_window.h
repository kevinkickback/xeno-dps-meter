// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
#include <cwchar>

namespace xeno_game_window {
// Both supported runtimes use SDL for the render surface. Other top-level
// windows can belong to this process, so neither PID nor size identifies it.
inline bool IsRenderWindow(HWND window) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(window) || GetWindow(window, GW_OWNER)) return false;
    wchar_t name[64]{};
    if (!GetClassNameW(window, name, 64) || std::wcscmp(name, L"SDL_app")) return false;
    RECT area{};
    return GetClientRect(window, &area) && area.right >= 320 && area.bottom >= 240;
}

inline BOOL CALLBACK Find(HWND window, LPARAM result) {
    if (!IsRenderWindow(window)) return TRUE;
    *reinterpret_cast<HWND*>(result) = window;
    return FALSE;
}
}
