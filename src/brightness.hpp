// Brightness of the picture (implemented in brightness.cpp).
#pragma once
#include "core.hpp"

#include <d3d9.h>

namespace sfx {

void InstallBrightness(IDirect3DDevice9* dev);  // once, with the first device
void DrawBrightness(IDirect3DDevice9* dev);     // on the finished picture, before Present
void ReleaseBrightness();                       // before the device is reset

}  // namespace sfx
