// Controller detection and button icons (implemented in padicons.cpp).
#pragma once
#include <d3d9.h>

#include <vector>

#include "core.hpp"
#include "padmap.hpp"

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
void RightStick(float* x, float* y);        // -1 to 1, above 0: right and up; no dead zone
void UpdatePadIcons(IDirect3DDevice9* dev);  // once per frame

// Button remapping, [PadMap] in SudekiFix.ini. It applies while the player is
// in control of the character; menus keep the buttons their pictures show.
padmap::Map CurrentPadMap();
void UsePadMap(const padmap::Map& map);
void LoadPadMap(const std::wstring& ini);
bool WritePadMap(const std::wstring& ini, const padmap::Map& map);

// Wait for the player to press a controller button, like BeginCapture() for
// keys. There is no button to cancel with.
void BeginPadCapture();
void CancelPadCapture();
bool PadCaptureDone(int* button);

}  // namespace sfx
