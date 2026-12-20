// Offline check of the Alt+F4 question (src/quit.cpp).
//   build\quit_test.exe <path to SUDEKI.exe>
// Maps the game's image as data and runs its quit screen code on stand-ins.
#include <cstdio>
#include <cstring>

#include "../src/core.hpp"
#include "../src/game.hpp"
#include "../src/quit.hpp"

namespace sfx {
void LoadKeyMap(const std::wstring&) {}
std::wstring MenuTextFor(const std::wstring& id) { return id; }
}
using namespace sfx;

static int g_failed = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

alignas(16) static BYTE g_screen[0x400], g_ui[0x400], g_list[0x400], g_scene[0x1000], g_world[0x1000], g_zelda[0x100];
template <typename T>
static T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }
static void Global(uintptr_t va, void* value) { *reinterpret_cast<void**>(GameAddr(va)) = value; }

static WNDPROC g_proc;
static ATOM WINAPI FakeRegister(const WNDCLASSEXA* wc) { g_proc = wc->lpfnWndProc; return 1; }
static int g_passed;
static LRESULT CALLBACK GameProc(HWND, UINT, WPARAM, LPARAM) { return ++g_passed; }

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP quit: pass the path of SUDEKI.exe\n");
        return 2;
    }
    g_cfg.log = 0;
    g_image_base = reinterpret_cast<uintptr_t>(image);
    CHECK(CheckQuitCode());

    HookImport(image, "USER32.dll", "RegisterClassExA", reinterpret_cast<void*>(&FakeRegister));
    InstallQuit(image);
    auto reg = *reinterpret_cast<ATOM(WINAPI**)(const WNDCLASSEXA*)>(GameAddr(0x69a208));
    WNDCLASSEXA wc{};
    wc.lpfnWndProc = &GameProc;
    wc.lpszClassName = "Other";
    reg(&wc);
    CHECK(g_proc == &GameProc);
    wc.lpszClassName = "Render Window";
    reg(&wc);
    CHECK(g_proc != &GameProc && wc.lpfnWndProc == &GameProc);
    CHECK(g_proc(nullptr, WM_SYSCOMMAND, SC_MINIMIZE, 0) == 1 && g_proc(nullptr, WM_CLOSE, 0, 0) == 2);

    CHECK(!AskInGame());                               // before the game made its screen
    Global(game::kQuitScreen, g_screen);
    Global(0x808d1c, g_scene);
    Global(0x808dd0, g_world);
    DWORD old;                                         // nothing to pause here: 0x4fd610 returns at once
    VirtualProtect(reinterpret_cast<void*>(GameAddr(0x4fd610)), 1, PAGE_EXECUTE_READWRITE, &old);
    *reinterpret_cast<BYTE*>(GameAddr(0x4fd610)) = 0xC3;
    Global(0x7c2f88, g_ui);
    Global(0x7c2f94, g_zelda);
    At<void*>(g_ui, 0x74) = g_list;
    CHECK(!AskInGame());                               // scripts have not enabled it
    At<int>(g_screen, 0x1cc) = 1;

    int& state = At<int>(g_screen, 0x10);
    const bool& shown = At<bool>(g_screen, 0x1c2);
    const int& frozen = At<int>(g_scene, 0x4b4);
    At<bool>(g_screen, 0x1c8) = true;
    CHECK(g_proc(nullptr, WM_SYSCOMMAND, SC_CLOSE, 0) == 0);
    CHECK(shown && state == 3 && frozen == 1 && !At<bool>(g_screen, 0x1c8));
    UpdateQuit();
    CHECK(shown && state == 3);                        // waits for an answer
    g_proc(nullptr, WM_SYSCOMMAND, SC_CLOSE | 3, 0);   // again, with the low bits Windows uses itself
    CHECK(shown && state == 3 && frozen == 1);

    void* accept = reinterpret_cast<void*>(GameAddr(0x41d780));
    __asm {
        pushad
        mov eax, accept
        lea esi, g_screen
        call eax
        popad
    }
    CHECK(shown && state == 1);                        // "No": the game goes to its list
    UpdateQuit();
    CHECK(!shown && state == 0 && frozen == 0);        // and from there back to play
    UpdateQuit();
    CHECK(!shown && frozen == 0);

    // Opened from the list the player already had up: "No" leads back there.
    reinterpret_cast<void(__cdecl*)(bool)>(GameAddr(game::kQuitScreenShow))(true);
    CHECK(shown && state == 1 && frozen == 1);
    CHECK(AskInGame() && state == 3 && frozen == 1);
    state = 1;
    UpdateQuit();
    CHECK(shown && state == 1);
    reinterpret_cast<void(__cdecl*)(bool)>(GameAddr(game::kQuitScreenShow))(false);

    At<int>(g_zelda, 0x4c) = 1;                        // a menu is open
    CHECK(!AskInGame() && !shown);

    if (g_failed) {
        printf("%d of %d checks failed\n", g_failed, g_checks);
        return 1;
    }
    printf("PASS quit (%d checks)\n", g_checks);
    return 0;
}
