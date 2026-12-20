// Alt+F4 and the window's close command.
#pragma once
#include <windows.h>

namespace sfx {

void InstallQuit(HMODULE game);
void UpdateQuit();  // once per frame

// Opens the game's own "quit to Windows?" question. False where the game does
// not allow its quit screen: menus, cutscenes, loading.
bool AskInGame();

}  // namespace sfx
