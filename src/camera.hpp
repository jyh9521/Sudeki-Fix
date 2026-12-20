// Field of view and camera distance (implemented in camera.cpp).
#pragma once
#include "core.hpp"

namespace sfx {

void InstallCamera();
void UpdateCamera();  // at the start of a frame, before the game runs it

}  // namespace sfx
