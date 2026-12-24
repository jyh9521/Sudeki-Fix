// The message pump at the top of the game's main loop runs between two
// frames, on the game's own thread: the place to change game data.
#include "mainloop.hpp"

#include <intrin.h>

#include "camera.hpp"
#include "game.hpp"
#include "recovery.hpp"

namespace sfx {
namespace {

template <typename T>
T& At(void* object, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(object) + offset); }
template <typename T>
T& Global(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }

bool LeaderInWorld() {
    void* group = Global<void*>(game::kPlayers);
    void* leader = group && At<int>(group, 0xcc) > 0 ? At<void*>(group, 0x90) : nullptr;
    return leader && At<void*>(leader, 0x44);
}

// The same conditions the game puts on opening its main menu (0x49cac9) and
// its quit screen.
bool Playing() {
    void* ui = Global<void*>(game::kUi);
    void* hud = Global<void*>(game::kIngameMenus);
    void* quit = Global<void*>(game::kQuitScreen);
    void* speed = Global<void*>(game::kGameSpeed);
    void* world = Global<void*>(game::kWorld);
    if (!ui || !hud || !quit || !speed || !world || !At<void*>(world, 0xc) || !LeaderInWorld()) return false;
    if (At<bool>(speed, 0x28)) return false;                                       // paused
    if (At<bool>(quit, 0x1c2) || At<int>(quit, 0x1cc) <= 0) return false;          // quit screen open, or disabled by a script
    if (At<bool>(ui, 0x60) || At<int>(ui, 0x1ac) > 0) return false;
    if (At<int>(hud, 0xb8) != 1 || At<int>(hud, 0x44) <= 0) return false;          // a menu open, or disabled by a script
    return reinterpret_cast<bool(__cdecl*)()>(GameAddr(game::kQuitScreenAllowed))();
}

using PeekMessageA_t = BOOL(WINAPI*)(LPMSG, HWND, UINT, UINT, UINT);
PeekMessageA_t o_PeekMessageA;
bool g_running;

BOOL WINAPI My_PeekMessageA(LPMSG message, HWND wnd, UINT first, UINT last, UINT remove) {
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) == GameAddr(game::kMainLoopPeek) && !g_running) {
        g_running = true;
        UpdateCamera();
        UpdateRecovery();
        g_running = false;
    }
    return o_PeekMessageA(message, wnd, first, last, remove);
}

}  // namespace

bool PlayerInControl() { return o_PeekMessageA && Playing(); }

void InstallMainLoop(HMODULE game) {
    if (!CheckMainLoopCode()) return;
    o_PeekMessageA = reinterpret_cast<PeekMessageA_t>(HookImport(game, "USER32.dll", "PeekMessageA", reinterpret_cast<void*>(&My_PeekMessageA)));
}

}  // namespace sfx
