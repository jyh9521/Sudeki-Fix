// Brightness of the picture.
//
// The original changes its brightness with the gamma ramp of the screen
// (SetGammaRamp), set from the launcher's Gamma slider and by the functions
// 0x503d30 to 0x503df0. Direct3D uses that ramp in exclusive full screen mode
// only, so in a window the slider did nothing. This looks every pixel of the
// finished picture up in a table instead: the setting of SudekiFix, followed
// in a window by the ramp the game asked for.
#include "brightness.hpp"

#include <algorithm>
#include <cmath>

#include "brightness_shader.hpp"

namespace sfx {
namespace {

using SetGammaRamp_t = void(STDMETHODCALLTYPE*)(IDirect3DDevice9*, UINT, DWORD, const D3DGAMMARAMP*);
SetGammaRamp_t o_SetGammaRamp;

D3DGAMMARAMP g_ramp;
bool g_has_ramp;             // the game set one, and the screen does not use it
DWORD g_curve[256];
bool g_neutral = true;       // the curve changes nothing
int g_made_for;              // brightness the curve is made for, 0: make it
bool g_failed;

IDirect3DTexture9* g_picture;        // copy of the finished picture
IDirect3DTexture9* g_curve_texture;
IDirect3DPixelShader9* g_shader;
UINT g_width, g_height;
D3DFORMAT g_format;

template <typename T>
void Drop(T*& object) {
    if (object) object->Release();
    object = nullptr;
}

void STDMETHODCALLTYPE My_SetGammaRamp(IDirect3DDevice9* dev, UINT chain, DWORD flags, const D3DGAMMARAMP* ramp) {
    if (ramp && g_cfg.mode != 0) {
        g_ramp = *ramp;
        g_has_ramp = true;
        g_made_for = 0;
    }
    o_SetGammaRamp(dev, chain, flags, ramp);
}

DWORD Look(const WORD* ramp, double level) {
    if (g_has_ramp) {
        const double at = level * 255;
        const int i = std::min(static_cast<int>(at), 254);
        level = (ramp[i] + (ramp[i + 1] - ramp[i]) * (at - i)) / 65535;
    }
    return static_cast<DWORD>(std::clamp(level, 0.0, 1.0) * 255 + 0.5);
}

// Black and white stay what they are; what is between them moves.
void MakeCurve(int brightness) {
    g_neutral = true;
    for (DWORD i = 0; i < 256; ++i) {
        const double level = std::pow(i / 255.0, 100.0 / brightness);
        g_curve[i] = 0xFF000000 | Look(g_ramp.red, level) << 16 | Look(g_ramp.green, level) << 8 | Look(g_ramp.blue, level);
        // The game's ramp for "unchanged" may be off by a rounding step.
        for (int shift : {0, 8, 16}) {
            if (std::abs(static_cast<int>(g_curve[i] >> shift & 0xFF) - static_cast<int>(i)) > 1) g_neutral = false;
        }
    }
    g_made_for = brightness;
    Drop(g_curve_texture);
    Log("brightness: %d%%, %s, %s", brightness, g_has_ramp ? "with the game's gamma" : "without the game's gamma",
        g_neutral ? "picture unchanged" : "picture adjusted");
}

bool Prepare(IDirect3DDevice9* dev, const D3DSURFACE_DESC& screen) {
    if (g_picture && (g_width != screen.Width || g_height != screen.Height || g_format != screen.Format)) Drop(g_picture);
    if (!g_picture) {
        if (FAILED(dev->CreateTexture(screen.Width, screen.Height, 1, D3DUSAGE_RENDERTARGET, screen.Format, D3DPOOL_DEFAULT, &g_picture, nullptr))) return false;
        g_width = screen.Width;
        g_height = screen.Height;
        g_format = screen.Format;
    }
    if (!g_curve_texture) {
        D3DLOCKED_RECT lock;
        if (FAILED(dev->CreateTexture(256, 1, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_curve_texture, nullptr))) return false;
        if (FAILED(g_curve_texture->LockRect(0, &lock, nullptr, D3DLOCK_DISCARD))) {
            Drop(g_curve_texture);
            return false;
        }
        memcpy(lock.pBits, g_curve, sizeof(g_curve));
        g_curve_texture->UnlockRect(0);
    }
    return g_shader || SUCCEEDED(dev->CreatePixelShader(reinterpret_cast<const DWORD*>(kBrightnessShader), &g_shader));
}

void DrawPicture(IDirect3DDevice9* dev) {
    struct Vertex {
        float x, y, z, w, u, v;
    };
    const float right = g_width - 0.5f, bottom = g_height - 0.5f;
    const Vertex quad[4] = {{-0.5f, -0.5f, 0, 1, 0, 0}, {right, -0.5f, 0, 1, 1, 0}, {-0.5f, bottom, 0, 1, 0, 1}, {right, bottom, 0, 1, 1, 1}};
    for (D3DRENDERSTATETYPE s : {D3DRS_ZENABLE, D3DRS_LIGHTING, D3DRS_FOGENABLE, D3DRS_STENCILENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHABLENDENABLE,
                                 D3DRS_SCISSORTESTENABLE, D3DRS_SRGBWRITEENABLE, D3DRS_CLIPPLANEENABLE}) {
        dev->SetRenderState(s, FALSE);
    }
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    dev->SetRenderState(D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF);
    dev->SetVertexShader(nullptr);
    dev->SetPixelShader(g_shader);
    dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
    dev->SetTexture(0, g_picture);
    dev->SetTexture(1, g_curve_texture);
    for (DWORD i = 0; i < 2; ++i) {
        dev->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        dev->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        dev->SetSamplerState(i, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        dev->SetSamplerState(i, D3DSAMP_SRGBTEXTURE, FALSE);
        dev->SetSamplerState(i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        dev->SetSamplerState(i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    }
    dev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    dev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
}

}  // namespace

void DrawBrightness(IDirect3DDevice9* dev) {
    const int brightness = std::clamp(g_cfg.brightness, 50, 250);
    if (g_made_for != brightness) MakeCurve(brightness);
    if (g_neutral || g_failed || dev->TestCooperativeLevel() != D3D_OK) return;
    IDirect3DSurface9 *back = nullptr, *copy = nullptr, *target = nullptr, *depth = nullptr;
    IDirect3DStateBlock9* state = nullptr;
    D3DSURFACE_DESC screen{};
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) return;
    back->GetDesc(&screen);
    bool ok = Prepare(dev, screen) && SUCCEEDED(g_picture->GetSurfaceLevel(0, &copy));
    // This also turns the samples of anti-aliasing into one picture.
    ok = ok && SUCCEEDED(dev->StretchRect(back, nullptr, copy, nullptr, D3DTEXF_NONE));
    if (ok && SUCCEEDED(dev->CreateStateBlock(D3DSBT_ALL, &state))) {
        dev->GetRenderTarget(0, &target);
        dev->GetDepthStencilSurface(&depth);
        if (SUCCEEDED(dev->SetRenderTarget(0, back))) {
            dev->SetDepthStencilSurface(nullptr);
            if (SUCCEEDED(dev->BeginScene())) {
                DrawPicture(dev);
                dev->EndScene();
            }
        }
        if (target) dev->SetRenderTarget(0, target);
        dev->SetDepthStencilSurface(depth);
        state->Apply();
        state->Release();
        Drop(target);
        Drop(depth);
    }
    if (!ok) {
        g_failed = true;  // until the next reset
        Log("brightness: not possible at %ux%u, format %d", screen.Width, screen.Height, screen.Format);
    }
    Drop(copy);
    back->Release();
}

void ReleaseBrightness() {
    Drop(g_picture);
    Drop(g_curve_texture);
    g_failed = false;
}

void InstallBrightness(IDirect3DDevice9* dev) {
    o_SetGammaRamp = reinterpret_cast<SetGammaRamp_t>(HookVtable(dev, 21, reinterpret_cast<void*>(&My_SetGammaRamp)));
}

}  // namespace sfx
