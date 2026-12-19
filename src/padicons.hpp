// Controller detection and button icons (implemented in padicons.cpp).
#pragma once
#include <d3d9.h>

#include <vector>

#include "core.hpp"

namespace sfx {

// One picture of controller.baf in a form Direct3D takes directly.
struct PadArt {
    uint32_t hash = 0;        // name hash of the texture in the archives
    UINT width = 0, height = 0;
    D3DFORMAT format = D3DFMT_UNKNOWN;
    std::vector<BYTE> pixels;
};

// The textures that differ between the keyboard and controller versions.
std::vector<PadArt> LoadPadArt(const std::wstring& game_dir);

void InstallPad(HMODULE game);
bool PadInUse();                            // the player's last input came from a controller
void NoteKeyboardInput();
void UpdatePadIcons(IDirect3DDevice9* dev);  // once per frame

}  // namespace sfx
