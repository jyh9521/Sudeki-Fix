// Resolution of the game's shadow maps.
#pragma once
#include "core.hpp"

#include <d3d9.h>

namespace sfx {

void UpdateShadows(IDirect3DDevice9* dev);  // once per frame

}  // namespace sfx
