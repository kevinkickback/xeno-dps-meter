// SPDX-License-Identifier: GPL-3.0-or-later
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../src/xeno_game_window.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

int main() {
    auto instance = GetModuleHandleW(nullptr);
    for (auto name : {L"SDL_app", L"OtherPluginWindow"}) {
        WNDCLASSW cls{};
        cls.hInstance = instance; cls.lpfnWndProc = DefWindowProcW; cls.lpszClassName = name;
        assert(RegisterClassW(&cls));
    }
    auto create = [&](const wchar_t* name, int width, int height, HWND owner = nullptr) {
        auto result = CreateWindowW(name, L"Window selection fixture", WS_POPUP | WS_VISIBLE,
            -20000, -20000, width, height, owner, nullptr, instance, nullptr);
        assert(result); return result;
    };
    auto find = [] { HWND window = nullptr; EnumWindows(xeno_game_window::Find, reinterpret_cast<LPARAM>(&window)); return window; };
    auto other = create(L"OtherPluginWindow", 1200, 900);
    assert(!find()); // A large plugin window can exist before the game.
    auto game = create(L"SDL_app", 1280, 720);
    auto small = create(L"SDL_app", 100, 100);
    auto owned = create(L"SDL_app", 900, 700, other);
    assert(find() == game);
    SetWindowPos(other, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    assert(find() == game); // Never follow another window's z-order.
    ShowWindow(game, SW_HIDE); assert(!find());
    ShowWindow(game, SW_SHOWNOACTIVATE); assert(find() == game);
    DestroyWindow(game); assert(!find());
    for (auto window : {other, small, owned}) DestroyWindow(window);
    puts("PASS: render-window selection ignores other plugin windows before startup and after focus changes");
}
