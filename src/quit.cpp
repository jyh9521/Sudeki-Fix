// Alt+F4 asks whether to quit to Windows.
//
// The game's window procedure swallows SC_CLOSE (0x68d818), so Alt+F4 does
// nothing. Its quit screen (class CPCQuitScreen) already has the question
// shown after "Exit to Windows"; this opens it directly. Where that screen is
// not available a message box asks the same.
#include "quit.hpp"

#include <cstdint>

#include "core.hpp"
#include "game.hpp"

namespace sfx {
namespace {

template <typename T>
T& At(void* object, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(object) + offset); }

// Fields of CPCQuitScreen.
constexpr size_t kState = 0x10;      // 0 closed, 1 list, 2 back to the title?, 3 quit to Windows?
constexpr size_t kShown = 0x1c2;
constexpr size_t kSelected = 0x1c4;
constexpr size_t kYes = 0x1c8;       // the answer under the cursor
constexpr size_t kEnabled = 0x1cc;   // the screen may open while this is above 0

WNDPROC o_WndProc;
bool g_asked;       // the question was opened from here
bool g_in_message;  // the message box is up

void* Screen() { return *reinterpret_cast<void**>(GameAddr(game::kQuitScreen)); }
void Show(bool on) { reinterpret_cast<void(__cdecl*)(bool)>(GameAddr(game::kQuitScreenShow))(on); }

void AskInWindow(HWND wnd) {
    if (g_in_message) return;
    g_in_message = true;
    int shown = ShowCursor(TRUE);
    while (shown < 0) shown = ShowCursor(TRUE);
    const bool quit = MessageBoxW(wnd, MenuTextFor(L"Quit.Question").c_str(), L"Sudeki", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
    ShowCursor(FALSE);
    g_in_message = false;
    Log("quit: message box, %s", quit ? "yes" : "no");
    if (quit) PostQuitMessage(0);  // as "Quit" on the title screen does
}

LRESULT CALLBACK QuitWndProc(HWND wnd, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_CLOSE) {
        if (!AskInGame()) AskInWindow(wnd);
        return 0;
    }
    return CallWindowProcA(o_WndProc, wnd, message, wp, lp);
}

using RegisterClassExA_t = ATOM(WINAPI*)(const WNDCLASSEXA*);
RegisterClassExA_t o_RegisterClassExA;

ATOM WINAPI My_RegisterClassExA(const WNDCLASSEXA* wc) {
    if (!wc || IS_INTRESOURCE(wc->lpszClassName) || strcmp(wc->lpszClassName, game::kRenderWindowClass) || o_WndProc) return o_RegisterClassExA(wc);
    WNDCLASSEXA mine = *wc;
    o_WndProc = mine.lpfnWndProc;
    mine.lpfnWndProc = &QuitWndProc;
    return o_RegisterClassExA(&mine);
}

}  // namespace

bool AskInGame() {
    void* screen = Screen();
    if (!screen) return false;
    if (!At<bool>(screen, kShown)) {
        if (At<int>(screen, kEnabled) <= 0 || !reinterpret_cast<bool(__cdecl*)()>(GameAddr(game::kQuitScreenAllowed))()) return false;
        Show(true);
        g_asked = true;
    }
    At<int>(screen, kState) = 3;
    At<int>(screen, kSelected) = 0;
    At<bool>(screen, kYes) = false;
    return true;
}

// "No" leads back to the list the question normally comes from. When Alt+F4
// opened it, go straight back to the game.
void UpdateQuit() {
    if (!g_asked) return;
    void* screen = Screen();
    if (screen && At<bool>(screen, kShown)) {
        if (At<int>(screen, kState) == 3) return;
        Show(false);
    }
    g_asked = false;
}

void InstallQuit(HMODULE game) {
    if (!CheckQuitCode()) return;
    o_RegisterClassExA = reinterpret_cast<RegisterClassExA_t>(HookImport(game, "USER32.dll", "RegisterClassExA", reinterpret_cast<void*>(&My_RegisterClassExA)));
    Log("quit: Alt+F4 asks before quitting");
}

}  // namespace sfx
