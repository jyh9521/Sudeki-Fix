// Subtitles for speech the game shows no text for (implemented in
// subtitles.cpp).
#pragma once
#include "core.hpp"

#include <d3d9.h>

namespace sfx {

void InstallSubtitles(HMODULE game);
void DrawSubtitles(IDirect3DDevice9* dev);  // once per frame

}  // namespace sfx
