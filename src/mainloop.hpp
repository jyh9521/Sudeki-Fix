// Work done once per frame, and whether the player controls the character
// (implemented in mainloop.cpp).
#pragma once
#include "core.hpp"

namespace sfx {

void InstallMainLoop(HMODULE game);
bool PlayerInControl();  // no menu, conversation, cutscene or loading

}  // namespace sfx
