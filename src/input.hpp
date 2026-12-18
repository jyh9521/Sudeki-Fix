// Key map access for the options menu (implemented in input.cpp).
#pragma once
#include "core.hpp"
#include "keymap.hpp"

namespace sfx {

keymap::Map CurrentKeyMap();
void UseKeyMap(const keymap::Map& map, bool enabled);
bool WriteKeyMap(const std::wstring& ini, const keymap::Map& map);

// Wait for the user to press a key or mouse button. CaptureDone() turns true
// once it is released again; the code is kNone when Esc cancelled.
void BeginCapture();
void CancelCapture();
bool CaptureDone(int* code);

}  // namespace sfx
