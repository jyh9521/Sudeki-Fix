// SudekiFix entry point: a dinput8.dll proxy. SUDEKI.exe and the launcher
// both import dinput8.dll, so placing this DLL next to them loads it before
// the game starts. Game patches are only applied inside SUDEKI.exe.
#include <atomic>

#include "aim.hpp"
#include "camera.hpp"
#include "core.hpp"
#include "mainloop.hpp"
#include "padicons.hpp"
#include "quit.hpp"
#include "recovery.hpp"
#include "subtitles.hpp"

#include <unknwn.h>

namespace {

HMODULE g_real;
bool g_active;
std::atomic<bool> g_plugins_loaded{false};

FARPROC Real(const char* name) {
    if (!g_real) {
        wchar_t sys[MAX_PATH];
        GetSystemDirectoryW(sys, MAX_PATH);
        g_real = LoadLibraryW((std::wstring(sys) + L"\\dinput8.dll").c_str());
    }
    return g_real ? GetProcAddress(g_real, name) : nullptr;
}

std::wstring DirOf(const std::wstring& path) {
    size_t p = path.find_last_of(L"\\/");
    return p == std::wstring::npos ? std::wstring() : path.substr(0, p + 1);
}

void SetDpiAware() {
    using Fn = BOOL(WINAPI*)(HANDLE);
    if (auto fn = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext"))) {
        fn(reinterpret_cast<HANDLE>(-4));  // per-monitor v2
    } else {
        SetProcessDPIAware();
    }
}

void Start(HMODULE self) {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring exe = buf;
    if (sfx::Lower(exe.substr(exe.find_last_of(L"\\/") + 1)) != L"sudeki.exe") return;
    GetModuleFileNameW(self, buf, MAX_PATH);
    sfx::g_game_dir = DirOf(buf);
    sfx::g_fix_dir = sfx::g_game_dir + L"SudekiFix\\";
    sfx::LoadConfig();
    sfx::Log("SudekiFix %s, game %s", SUDEKIFIX_VERSION, sfx::Narrow(exe).c_str());
    if (!sfx::CheckGameVersion()) return;
    g_active = true;
    SetDpiAware();
    sfx::InstallDisplay();
    if (sfx::g_cfg.mods) sfx::InstallVfs();
    sfx::InstallPad(GetModuleHandleW(nullptr));
    sfx::InstallTextImages();
    sfx::InstallMenu();
    sfx::InstallQuit(GetModuleHandleW(nullptr));
    sfx::InstallMainLoop(GetModuleHandleW(nullptr));
    sfx::InstallCamera(GetModuleHandleW(nullptr));
    sfx::InstallAim();
    sfx::InstallRecovery();
    sfx::InstallSubtitles(GetModuleHandleW(nullptr));
}

}  // namespace

namespace sfx {
// Plugins are loaded outside DllMain, when the game creates its window.
void OnRenderWindow() {
    if (!g_active || !g_cfg.mods || g_plugins_loaded.exchange(true)) return;
    LoadModPlugins();
}
}  // namespace sfx

BOOL WINAPI DllMain(HMODULE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        Start(self);
    }
    return TRUE;
}

// ------------------------------------------------------------ proxy exports
extern "C" HRESULT WINAPI Proxy_DirectInput8Create(HINSTANCE inst, DWORD ver, REFIID iid, LPVOID* out, LPUNKNOWN outer) {
    using Fn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    auto fn = reinterpret_cast<Fn>(Real("DirectInput8Create"));
    HRESULT hr = fn ? fn(inst, ver, iid, out, outer) : E_FAIL;
    if (g_active && SUCCEEDED(hr) && out && !outer) sfx::HookDirectInput(*out);
    return hr;
}

extern "C" HRESULT WINAPI Proxy_DllCanUnloadNow() {
    using Fn = HRESULT(WINAPI*)();
    auto fn = reinterpret_cast<Fn>(Real("DllCanUnloadNow"));
    return fn ? fn() : S_FALSE;
}

extern "C" HRESULT WINAPI Proxy_DllGetClassObject(REFCLSID clsid, REFIID iid, LPVOID* out) {
    using Fn = HRESULT(WINAPI*)(REFCLSID, REFIID, LPVOID*);
    auto fn = reinterpret_cast<Fn>(Real("DllGetClassObject"));
    return fn ? fn(clsid, iid, out) : CLASS_E_CLASSNOTAVAILABLE;
}

extern "C" HRESULT WINAPI Proxy_DllRegisterServer() {
    using Fn = HRESULT(WINAPI*)();
    auto fn = reinterpret_cast<Fn>(Real("DllRegisterServer"));
    return fn ? fn() : E_FAIL;
}

extern "C" HRESULT WINAPI Proxy_DllUnregisterServer() {
    using Fn = HRESULT(WINAPI*)();
    auto fn = reinterpret_cast<Fn>(Real("DllUnregisterServer"));
    return fn ? fn() : E_FAIL;
}
