// Proportions and size of the game's interface (implemented in ui.cpp).
#pragma once
#include "core.hpp"

#include <d3d9.h>

namespace sfx {

void InstallUi(IDirect3DDevice9* dev);  // once, with the first device
void UpdateUi();                        // once per frame
void ResetUi();                         // the device was reset

}  // namespace sfx
