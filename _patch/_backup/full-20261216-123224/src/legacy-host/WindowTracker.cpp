#include "src/legacy-host/WindowTracker.hpp"
#include <string>
#include <cwctype>
bool TitleMatches(const std::wstring& title) {
    std::wstring lower;
    lower.reserve(title.size());
    for (wchar_t ch : title) lower.push_back(static_cast<wchar_t>(std::towlower(ch)));
    return lower.find(L"counter-strike 2") != std::wstring::npos;
}

BOOL CALLBACK FindGameWindow(HWND window, LPARAM data) {
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER)) return TRUE;
    DWORD pid=0;
    GetWindowThreadProcessId(window,&pid);
    if(pid!=GetCurrentProcessId()) return TRUE;
    wchar_t title[512]{};
    GetWindowTextW(window, title, static_cast<int>(sizeof(title) / sizeof(title[0])));
    wchar_t cls[128]{};
    GetClassNameW(window, cls, 128);
    if (TitleMatches(title) && std::wstring(cls) == L"SDL_app") {
        *reinterpret_cast<HWND*>(data) = window;
        return FALSE;
    }
    return TRUE;
}

HWND LocateGame() {
    HWND found = nullptr;
    EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&found));
    return found;
}

bool GetGameClientBounds(HWND gGame, RECT& bounds) {
    if (!IsWindow(gGame) || IsIconic(gGame) || !IsWindowVisible(gGame)) return false;
    RECT client{};
    if (!GetClientRect(gGame, &client)) return false;
    POINT pos{0, 0};
    if (!ClientToScreen(gGame, &pos)) return false;
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width <= 0 || height <= 0) return false;
    bounds = {pos.x, pos.y, pos.x + width, pos.y + height};
    return true;
}

