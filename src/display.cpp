// Window mode, resolution, anti-aliasing, anisotropic filtering, frame limit.
//
// The renderer picks the enumerated display mode closest to the requested
// size (0x5dba50) and then uses that mode's size everywhere. Injecting the
// configured size as an extra adapter mode therefore gives any resolution
// without touching the game's own size bookkeeping. In borderless mode the
// game runs windowed (option bit cleared) inside a monitor-sized popup.
#include "core.hpp"

#include <d3d9.h>

#include <algorithm>

#include "brightness.hpp"
#include "game.hpp"
#include "padicons.hpp"
#include "quit.hpp"
#include "shadows.hpp"
#include "subtitles.hpp"
#include "ui.hpp"

namespace sfx {
namespace {

template <typename T>
T& At(uintptr_t address) { return *reinterpret_cast<T*>(GameAddr(address)); }

struct Target {
    int width = 640, height = 480, refresh = 60;
    int window_width = 640, window_height = 480;  // before supersampling
    RECT monitor{0, 0, 640, 480};
};
Target g_target;
constexpr int kLargestPicture = 8192;  // texture size any card of the last decade has

using CreateWindowExA_t = HWND(WINAPI*)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
using Direct3DCreate9_t = IDirect3D9*(WINAPI*)(UINT);
using GetAdapterModeCount_t = UINT(STDMETHODCALLTYPE*)(IDirect3D9*, UINT, D3DFORMAT);
using EnumAdapterModes_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3D9*, UINT, D3DFORMAT, UINT, D3DDISPLAYMODE*);
using CreateDevice_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3D9*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS*, IDirect3DDevice9**);
using Reset_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
using Present_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
using SetSamplerState_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD, D3DSAMPLERSTATETYPE, DWORD);

using SetWindowPlacement_t = BOOL(WINAPI*)(HWND, const WINDOWPLACEMENT*);
SetWindowPlacement_t o_SetWindowPlacement;
HWND g_render_window;
CreateWindowExA_t o_CreateWindowExA;
Direct3DCreate9_t o_Direct3DCreate9;
GetAdapterModeCount_t o_GetAdapterModeCount;
EnumAdapterModes_t o_EnumAdapterModes;
CreateDevice_t o_CreateDevice;
Reset_t o_Reset;
Present_t o_Present;
SetSamplerState_t o_SetSamplerState;
int g_max_anisotropy = 1;

void ComputeTarget() {
    HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    g_target.monitor = mi.rcMonitor;
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1) {
        g_target.refresh = static_cast<int>(dm.dmDisplayFrequency);
    }
    int mw = mi.rcMonitor.right - mi.rcMonitor.left;
    int mh = mi.rcMonitor.bottom - mi.rcMonitor.top;
    g_target.width = g_cfg.width ? g_cfg.width : mw;
    g_target.height = g_cfg.height ? g_cfg.height : mh;
    g_target.window_width = g_target.width;
    g_target.window_height = g_target.height;
    // Supersampling: a larger picture, which Present scales down to the window.
    // Full screen modes have the size of the screen.
    if (g_cfg.mode != 0) {
        const int limit = std::max(kLargestPicture, std::max(g_target.width, g_target.height));
        const double scale = std::min(std::clamp(g_cfg.super_sampling, 100, 200) / 100.0,
                                      static_cast<double>(limit) / std::max(g_target.width, g_target.height));
        g_target.width = static_cast<int>(g_target.width * scale);
        g_target.height = static_cast<int>(g_target.height * scale);
    }
    Log("monitor %dx%d@%d, render %dx%d", mw, mh, g_target.refresh, g_target.width, g_target.height);
}

// Called when the game creates its render window: the options are loaded by
// now and the renderer has not read them yet.
void ApplyGameOptions() {
    uint32_t& flags = At<uint32_t>(game::kOptFlags);
    Log("game options: flags=%08X size=%dx%d refresh=%d aa=%d", flags, At<int>(game::kOptWidth),
        At<int>(game::kOptHeight), At<int>(game::kOptRefresh), At<int>(game::kOptAntiAlias));
    At<int>(game::kOptWidth) = g_target.width;
    At<int>(game::kOptHeight) = g_target.height;
    At<int>(game::kOptRefresh) = g_target.refresh;
    if (g_cfg.mode == 0) flags |= game::kFlagFullScreen;
    else flags &= ~game::kFlagFullScreen;
    if (g_cfg.anti_aliasing >= 0) At<int>(game::kOptAntiAlias) = g_cfg.anti_aliasing;
    if (g_cfg.relax_audio_cap) At<int>(game::kRelaxAudioCap) = 1;
}

HWND WINAPI My_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h,
                               HWND parent, HMENU menu, HINSTANCE inst, LPVOID param) {
    bool render = !IS_INTRESOURCE(cls) && cls && strcmp(cls, game::kRenderWindowClass) == 0;
    if (render) {
        OnRenderWindow();
        ApplyGameOptions();
        const RECT& m = g_target.monitor;
        if (g_cfg.mode == 1) {
            style = WS_POPUP | WS_VISIBLE;
            ex &= ~(WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_DLGMODALFRAME);
            x = m.left;
            y = m.top;
            w = m.right - m.left;
            h = m.bottom - m.top;
        } else if (g_cfg.mode == 2) {
            style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
            RECT r{0, 0, g_target.window_width, g_target.window_height};
            AdjustWindowRectEx(&r, style, FALSE, ex);
            w = r.right - r.left;
            h = r.bottom - r.top;
            x = m.left + std::max(0L, ((m.right - m.left) - w) / 2);
            y = m.top + std::max(0L, ((m.bottom - m.top) - h) / 2);
        }
        Log("render window: style=%08X at %d,%d size %dx%d", style, x, y, w, h);
    }
    HWND wnd = o_CreateWindowExA(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
    if (render) g_render_window = wnd;
    return wnd;
}

// The renderer saves and restores the window placement around mode changes;
// keep the borderless window where it is.
BOOL WINAPI My_SetWindowPlacement(HWND wnd, const WINDOWPLACEMENT* wp) {
    if (wnd && wnd == g_render_window && g_cfg.mode != 0) return TRUE;
    return o_SetWindowPlacement(wnd, wp);
}

// --------------------------------------------------------------- IDirect3D9
bool IsInjected(D3DFORMAT fmt) { return fmt == D3DFMT_X8R8G8B8 || fmt == D3DFMT_R5G6B5; }

UINT STDMETHODCALLTYPE My_GetAdapterModeCount(IDirect3D9* self, UINT adapter, D3DFORMAT fmt) {
    UINT n = o_GetAdapterModeCount(self, adapter, fmt);
    return IsInjected(fmt) && adapter == 0 ? n + 1 : n;
}

HRESULT STDMETHODCALLTYPE My_EnumAdapterModes(IDirect3D9* self, UINT adapter, D3DFORMAT fmt, UINT index, D3DDISPLAYMODE* mode) {
    if (IsInjected(fmt) && adapter == 0 && mode && index == o_GetAdapterModeCount(self, adapter, fmt)) {
        mode->Width = g_target.width;
        mode->Height = g_target.height;
        mode->RefreshRate = g_target.refresh;
        mode->Format = fmt;
        return D3D_OK;
    }
    return o_EnumAdapterModes(self, adapter, fmt, index, mode);
}

void AdjustPresent(D3DPRESENT_PARAMETERS* pp) {
    if (!pp) return;
    if (g_cfg.mode != 0) {
        pp->Windowed = TRUE;
        pp->FullScreen_RefreshRateInHz = 0;
    }
    pp->PresentationInterval = g_cfg.vsync ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
    Log("present: %ux%u windowed=%d msaa=%d/%u interval=%08X", pp->BackBufferWidth, pp->BackBufferHeight,
        pp->Windowed, pp->MultiSampleType, pp->MultiSampleQuality, pp->PresentationInterval);
}

void HookDevice(IDirect3DDevice9* dev);

HRESULT STDMETHODCALLTYPE My_CreateDevice(IDirect3D9* self, UINT adapter, D3DDEVTYPE type, HWND wnd, DWORD flags,
                                          D3DPRESENT_PARAMETERS* pp, IDirect3DDevice9** out) {
    AdjustPresent(pp);
    HRESULT hr = o_CreateDevice(self, adapter, type, wnd, flags, pp, out);
    if (FAILED(hr) && pp && pp->MultiSampleType != D3DMULTISAMPLE_NONE) {
        Log("CreateDevice failed (%08X) with MSAA; retrying without", hr);
        pp->MultiSampleType = D3DMULTISAMPLE_NONE;
        pp->MultiSampleQuality = 0;
        hr = o_CreateDevice(self, adapter, type, wnd, flags, pp, out);
    }
    Log("CreateDevice -> %08X", hr);
    if (SUCCEEDED(hr) && out && *out) HookDevice(*out);
    return hr;
}

IDirect3D9* WINAPI My_Direct3DCreate9(UINT sdk) {
    IDirect3D9* d3d = o_Direct3DCreate9(sdk);
    if (d3d && !o_CreateDevice) {
        o_GetAdapterModeCount = reinterpret_cast<GetAdapterModeCount_t>(HookVtable(d3d, 6, reinterpret_cast<void*>(&My_GetAdapterModeCount)));
        o_EnumAdapterModes = reinterpret_cast<EnumAdapterModes_t>(HookVtable(d3d, 7, reinterpret_cast<void*>(&My_EnumAdapterModes)));
        o_CreateDevice = reinterpret_cast<CreateDevice_t>(HookVtable(d3d, 16, reinterpret_cast<void*>(&My_CreateDevice)));
        Log("Direct3D9 hooked");
    }
    return d3d;
}

// --------------------------------------------------------- IDirect3DDevice9
LARGE_INTEGER g_freq, g_next;

void LimitFrame() {
    if (g_cfg.fps_limit <= 0) return;
    if (!g_freq.QuadPart) QueryPerformanceFrequency(&g_freq);
    const LONGLONG period = g_freq.QuadPart / g_cfg.fps_limit;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (g_next.QuadPart == 0 || now.QuadPart - g_next.QuadPart > period * 4) g_next = now;
    while (now.QuadPart < g_next.QuadPart) {
        LONGLONG left_ms = (g_next.QuadPart - now.QuadPart) * 1000 / g_freq.QuadPart;
        if (left_ms > 2) Sleep(static_cast<DWORD>(left_ms - 1));
        else YieldProcessor();
        QueryPerformanceCounter(&now);
    }
    g_next.QuadPart += period;
}

HRESULT STDMETHODCALLTYPE My_Present(IDirect3DDevice9* dev, const RECT* src, const RECT* dst, HWND wnd, const RGNDATA* dirty) {
    RunFrameCallbacks(dev);
    UpdatePadIcons(dev);
    UpdateQuit();
    UpdateShadows(dev);
    UpdateUi();
    DrawSubtitles(dev);
    DrawBrightness(dev);
    LimitFrame();
    return o_Present(dev, src, dst, wnd, dirty);
}

HRESULT STDMETHODCALLTYPE My_Reset(IDirect3DDevice9* dev, D3DPRESENT_PARAMETERS* pp) {
    AdjustPresent(pp);
    ReleaseBrightness();
    HRESULT hr = o_Reset(dev, pp);
    Log("Reset -> %08X", hr);
    ResetUi();
    return hr;
}

HRESULT STDMETHODCALLTYPE My_SetSamplerState(IDirect3DDevice9* dev, DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value) {
    const int level = std::min(g_cfg.anisotropy, g_max_anisotropy);  // the options menu may change it
    if (level > 1 && type == D3DSAMP_MINFILTER && value == D3DTEXF_LINEAR) {
        o_SetSamplerState(dev, sampler, D3DSAMP_MAXANISOTROPY, static_cast<DWORD>(level));
        value = D3DTEXF_ANISOTROPIC;
    }
    return o_SetSamplerState(dev, sampler, type, value);
}

void HookDevice(IDirect3DDevice9* dev) {
    if (o_Present) return;  // the vtable is shared; hook it once
    o_Reset = reinterpret_cast<Reset_t>(HookVtable(dev, 16, reinterpret_cast<void*>(&My_Reset)));
    o_Present = reinterpret_cast<Present_t>(HookVtable(dev, 17, reinterpret_cast<void*>(&My_Present)));
    D3DCAPS9 caps{};
    dev->GetDeviceCaps(&caps);
    if (caps.MaxAnisotropy > 1 && (caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC)) {
        g_max_anisotropy = static_cast<int>(caps.MaxAnisotropy);
        o_SetSamplerState = reinterpret_cast<SetSamplerState_t>(HookVtable(dev, 69, reinterpret_cast<void*>(&My_SetSamplerState)));
        Log("anisotropic filtering x%d (card supports x%d)", g_cfg.anisotropy, g_max_anisotropy);
    }
    InstallUi(dev);
    InstallBrightness(dev);
    Log("device hooked");
}

}  // namespace

void InstallDisplay() {
    ComputeTarget();
    HMODULE exe = GetModuleHandleW(nullptr);
    o_CreateWindowExA = reinterpret_cast<CreateWindowExA_t>(HookImport(exe, "USER32.dll", "CreateWindowExA", reinterpret_cast<void*>(&My_CreateWindowExA)));
    o_Direct3DCreate9 = reinterpret_cast<Direct3DCreate9_t>(HookImport(exe, "d3d9.dll", "Direct3DCreate9", reinterpret_cast<void*>(&My_Direct3DCreate9)));
    o_SetWindowPlacement = reinterpret_cast<SetWindowPlacement_t>(HookImport(exe, "USER32.dll", "SetWindowPlacement", reinterpret_cast<void*>(&My_SetWindowPlacement)));
    Log("display hooks: CreateWindowExA=%p Direct3DCreate9=%p", o_CreateWindowExA, o_Direct3DCreate9);
}

}  // namespace sfx
