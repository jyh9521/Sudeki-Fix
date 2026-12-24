// Offline check of the main loop hook and of the conditions for "the player is
// in control" (src/mainloop.cpp).
//   build\mainloop_test.exe <path to SUDEKI.exe>
// Maps the game's image; the conditions end in the game's own check.
#include <cstdio>
#include <cstring>

#include "../src/camera.hpp"
#include "../src/game.hpp"
#include "../src/mainloop.hpp"

namespace sfx {
void LoadKeyMap(const std::wstring&) {}
static int g_camera_updates;
void UpdateCamera() { ++g_camera_updates; }
void UpdateRecovery() {}
}
using namespace sfx;

static int g_failed = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

template <typename T>
static T& Game(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }
template <typename T>
static T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }
static void Writable(uintptr_t va, size_t n) {
    DWORD old;
    VirtualProtect(reinterpret_cast<void*>(GameAddr(va)), n, PAGE_EXECUTE_READWRITE, &old);
}

#pragma warning(disable : 4740)
// The game's own call in the main loop.
static int MainLoopPeek() {
    void* peek = Game<void*>(0x69a1fc);
    const uintptr_t caller = GameAddr(0x68dbef);
    int result;
    __asm {
        push edi
        push after
        push 1
        push 0
        push 0
        push 0
        push 0
        mov edi, peek
        jmp call_it
    after:
        mov result, eax
        pop edi
        jmp done
    call_it:
        jmp caller
    done:
    }
    return result;
}

static BOOL WINAPI PeekStub(LPMSG, HWND, UINT, UINT, UINT) { return 0x55; }

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP mainloop: pass the path of SUDEKI.exe\n");
        return 2;
    }
    g_cfg.log = 0;
    g_image_base = reinterpret_cast<uintptr_t>(image);
    static BYTE dialog[0x700], ui[0x200];
    for (uintptr_t va : {uintptr_t{0x7c2f94}, game::kUi}) Writable(va, 4);
    Game<void*>(0x7c2f94) = dialog;
    Game<void*>(game::kUi) = ui;

    Writable(0x69a1fc, 4);
    Game<void*>(0x69a1fc) = reinterpret_cast<void*>(&PeekStub);
    CHECK(CheckMainLoopCode());
    InstallMainLoop(image);
    CHECK(Game<void*>(0x69a1fc) != reinterpret_cast<void*>(&PeekStub));
    CHECK(!PlayerInControl());  // title screen
    static BYTE hud[0x200], quit[0x200], speed[0x80], world[0x40], players[0x100], leader[0x100], body[0x40], list[0x200], state[0x100];
    for (uintptr_t va : {game::kIngameMenus, game::kQuitScreen, game::kGameSpeed, game::kWorld, game::kPlayers}) Writable(va, 4);
    Game<void*>(game::kIngameMenus) = hud;
    Game<void*>(game::kQuitScreen) = quit;
    Game<void*>(game::kGameSpeed) = speed;
    Game<void*>(game::kWorld) = world;
    Game<void*>(game::kPlayers) = players;
    At<void*>(world, 0xc) = world;
    At<int>(hud, 0xb8) = 1;
    At<int>(hud, 0x44) = 1;
    At<void*>(hud, 0x74) = list;
    At<int>(quit, 0x1cc) = 1;
    At<int>(players, 0xcc) = 1;
    At<void*>(players, 0x90) = leader;
    At<void*>(leader, 0x44) = body;
    At<void*>(leader, 0x90) = state;
    At<int>(dialog, 0x4c) = 0;
    CHECK(PlayerInControl());
    speed[0x28] = 1;
    CHECK(!PlayerInControl());
    speed[0x28] = 0;
    At<int>(dialog, 0x4c) = 7;  // a conversation, found by the game's own check
    CHECK(!PlayerInControl());
    At<int>(dialog, 0x4c) = 0;
    At<int>(hud, 0x44) = 0;
    CHECK(!PlayerInControl());
    At<int>(hud, 0x44) = 1;
    CHECK(PlayerInControl());
    MSG message;
    reinterpret_cast<decltype(&PeekMessageA)>(Game<void*>(0x69a1fc))(&message, nullptr, 0, 0, 0);
    CHECK(g_camera_updates == 0);  // only for the call in the main loop
    Writable(0x68dbf1, 1);
    Game<BYTE>(0x68dbf1) = 0xC3;
    CHECK(MainLoopPeek() == 0x55 && g_camera_updates == 1);

    if (g_failed) {
        printf("%d of %d checks failed\n", g_failed, g_checks);
        return 1;
    }
    printf("PASS mainloop (%d checks)\n", g_checks);
    return 0;
}
