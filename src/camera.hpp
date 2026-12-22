// Field of view, camera distance, collision and tilt (implemented in camera.cpp).
#pragma once
#include "core.hpp"

namespace sfx {

void InstallCamera(HMODULE game);
void UpdateCamera();  // at the start of a frame, before the game runs it

}  // namespace sfx
