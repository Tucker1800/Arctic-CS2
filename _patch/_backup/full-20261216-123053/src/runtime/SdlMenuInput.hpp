#pragma once
#include <windows.h>
namespace menu_input {
bool Install();
void Request(HWND window, bool open);
bool HandleMessage(UINT message);
bool Released();
bool Disable();
const char* Status();
}
