// Brings a character back that has fallen out of the level (recovery.cpp).
#pragma once
#include "core.hpp"

namespace sfx {

void InstallRecovery();
void UpdateRecovery();  // at the start of a frame, before the game runs it

}  // namespace sfx
