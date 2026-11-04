#pragma once
#include <windows.h>
HWND LocateGame();
bool GetGameClientBounds(HWND game, RECT& bounds);
