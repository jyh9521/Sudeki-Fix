// Quick save and quick load (implemented in quicksave.cpp).
#pragma once
#include "core.hpp"

#include <d3d9.h>

namespace sfx {

enum class Quick { None, Save, Load };

void InstallQuickSave(HMODULE game);
void RequestQuick(Quick what);               // from the input hooks; done at the start of a frame
bool PlayerInControl();                      // no menu, conversation, cutscene or loading
void DrawQuickMessage(IDirect3DDevice9* dev);  // once per frame

}  // namespace sfx
