// Offline check of the brightness (src/brightness.cpp).
//   build\brightness_test.exe
// Draws on a real Direct3D device whose window is never shown.
#include <cstdio>
#include <cstdlib>

#include "../src/brightness.hpp"

namespace sfx {
void LoadKeyMap(const std::wstring&) {}
}
using namespace sfx;

static int g_failed = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

static constexpr int kWidth = 640, kHeight = 360;
static DWORD g_left, g_right, g_corner;

// Clears to one colour with another in the right half, and reads the result.
static void Frame(IDirect3DDevice9* dev, DWORD left, DWORD right) {
    const D3DRECT half = {kWidth / 2, 0, kWidth, kHeight};
    dev->Clear(0, nullptr, D3DCLEAR_TARGET, left, 1, 0);
    dev->Clear(1, &half, D3DCLEAR_TARGET, right, 1, 0);
    DrawBrightness(dev);
    IDirect3DSurface9 *back = nullptr, *plain = nullptr, *copy = nullptr;
    dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
    D3DSURFACE_DESC d;
    back->GetDesc(&d);
    dev->CreateRenderTarget(kWidth, kHeight, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &plain, nullptr);
    dev->StretchRect(back, nullptr, plain, nullptr, D3DTEXF_NONE);
    dev->CreateOffscreenPlainSurface(kWidth, kHeight, d.Format, D3DPOOL_SYSTEMMEM, &copy, nullptr);
    dev->GetRenderTargetData(plain, copy);
    D3DLOCKED_RECT lock{};
    copy->LockRect(&lock, nullptr, D3DLOCK_READONLY);
    auto at = [&](int x, int y) { return reinterpret_cast<DWORD*>(static_cast<BYTE*>(lock.pBits) + y * lock.Pitch)[x] & 0xFFFFFF; };
    g_left = at(kWidth / 2 - 1, 5);
    g_right = at(kWidth / 2, 5);
    g_corner = at(kWidth - 1, kHeight - 1);
    copy->UnlockRect();
    copy->Release();
    plain->Release();
    back->Release();
}
static bool Near(DWORD a, DWORD b) {
    for (int s : {0, 8, 16}) if (abs(static_cast<int>(a >> s & 0xFF) - static_cast<int>(b >> s & 0xFF)) > 1) return false;
    return true;
}

static void Run(IDirect3D9* d3d, HWND wnd, D3DMULTISAMPLE_TYPE samples) {
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.BackBufferWidth = kWidth;
    pp.BackBufferHeight = kHeight;
    pp.MultiSampleType = samples;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    IDirect3DDevice9* dev = nullptr;
    // While another program has the screen in full screen mode, only the
    // extended interface gives a device.
    if (d3d->CreateDevice(0, D3DDEVTYPE_HAL, wnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev) == D3DERR_DEVICELOST) {
        IDirect3D9Ex* extended = nullptr;
        IDirect3DDevice9Ex* made = nullptr;
        printf("screen in use, extended device\n");
        if (SUCCEEDED(Direct3DCreate9Ex(D3D_SDK_VERSION, &extended))) extended->CreateDeviceEx(0, D3DDEVTYPE_HAL, wnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, nullptr, &made);
        dev = made;
    }
    CHECK(dev != nullptr);
    if (!dev) return;
    static bool installed;
    if (!installed) InstallBrightness(dev);
    installed = true;

    D3DGAMMARAMP ramp;
    auto set_ramp = [&](double scale) {
        for (int i = 0; i < 256; ++i) ramp.red[i] = ramp.green[i] = ramp.blue[i] = static_cast<WORD>(i * 257 * scale);
        dev->SetGammaRamp(0, D3DSGR_CALIBRATE, &ramp);
    };
    g_cfg.mode = 1;
    g_cfg.brightness = 100;
    set_ramp(1);
    Frame(dev, 0x102030, 0xFFFFFF);
    CHECK(g_left == 0x102030 && g_right == 0xFFFFFF);  // untouched by default

    // 255 * (v / 255) ^ (1 / 2)
    g_cfg.brightness = 200;
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 7);
    IDirect3DSurface9 *target = nullptr, *depth = nullptr, *now = nullptr;
    dev->GetRenderTarget(0, &target);
    dev->GetDepthStencilSurface(&depth);
    Frame(dev, 0x102030, 0xFFFFFF);
    CHECK(Near(g_left, 0x405A6F) && g_right == 0xFFFFFF && g_corner == 0xFFFFFF);
    Frame(dev, 0x000000, 0x408010);
    CHECK(g_left == 0 && Near(g_right, 0x80B540) && g_corner == g_right);
    DWORD v = 0;
    dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &v);
    CHECK(v == TRUE);
    dev->GetRenderState(D3DRS_COLORWRITEENABLE, &v);
    CHECK(v == 7);
    dev->GetRenderTarget(0, &now);
    CHECK(now == target);
    now->Release();
    dev->GetDepthStencilSurface(&now);
    CHECK(now && now == depth);
    if (now) now->Release();
    IDirect3DPixelShader9* shader = nullptr;
    dev->GetPixelShader(&shader);
    CHECK(!shader);
    target->Release();
    if (depth) depth->Release();

    g_cfg.brightness = 50;
    Frame(dev, 0x808080, 0x404040);
    CHECK(Near(g_left, 0x404040) && Near(g_right, 0x101010));

    // The ramp of the game works in a window, alone and with the setting.
    g_cfg.brightness = 100;
    set_ramp(0.5);
    Frame(dev, 0x808080, 0xFFFFFF);
    CHECK(Near(g_left, 0x404040) && Near(g_right, 0x808080));
    g_cfg.brightness = 200;
    Frame(dev, 0x404040, 0xFFFFFF);
    CHECK(Near(g_left, 0x404040) && Near(g_right, 0x808080));
    // In full screen mode the screen itself applies it, so it is not kept.
    set_ramp(1);
    g_cfg.mode = 0;
    set_ramp(0.5);
    Frame(dev, 0x404040, 0xFFFFFF);
    CHECK(Near(g_left, 0x808080) && g_right == 0xFFFFFF);

    // Reset fails while a texture of ours is left.
    ReleaseBrightness();
    CHECK(SUCCEEDED(dev->Reset(&pp)));
    Frame(dev, 0x404040, 0xFFFFFF);
    CHECK(Near(g_left, 0x808080));
    ReleaseBrightness();
}

int main() {
    g_cfg.log = 0;
    HWND wnd = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, kWidth, kHeight, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d || !d3d->GetAdapterCount()) {
        printf("SKIP brightness: no Direct3D device\n");
        return 2;
    }
    wchar_t mode[8] = L"0";
    GetEnvironmentVariableW(L"BRIGHTNESS_TEST_SAMPLES", mode, 8);
    Run(d3d, wnd, static_cast<D3DMULTISAMPLE_TYPE>(_wtoi(mode)));
    if (g_failed) {
        printf("%d of %d checks failed\n", g_failed, g_checks);
        return 1;
    }
    printf("PASS brightness, %ls samples (%d checks)\n", mode, g_checks);
    return 0;
}
