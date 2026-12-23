// 锁定准星 / the lock-on marker
//
// 样式取自游戏自带的锁定标记（SUI_TARGET_LOCK）：四个红色箭头指向目标中心，越往外越淡。
// 贴图由这里算出来，不使用游戏的文件。
// Modelled on the game's own SUI_TARGET_LOCK: four red arrows that point at the
// target and get darker towards the outside. The picture is worked out here,
// no file of the game is used.
#pragma once
#include <d3d9.h>

#include <cmath>
#include <cstddef>

namespace marker {

struct Vertex {
    float x, y, z, w;
    DWORD colour;
    float u, v;
};
struct Shape {
    Vertex v[24];
    int count = 0;
};

// 箭头的形状，在 0..1 的方格里，尖朝左；到边缘的距离，里面为负
// The arrow in a square of 0..1, tip to the left: the distance to its edge, negative inside.
constexpr float kTip = 0.14f, kBack = 0.84f, kNotch = 0.64f, kHalf = 0.33f;
inline float Distance(float x, float y) {
    const float p[4][2] = {{kTip, 0.5f}, {kBack, 0.5f - kHalf}, {kNotch, 0.5f}, {kBack, 0.5f + kHalf}};
    float nearest = 9;
    bool inside = false;
    for (int i = 0, j = 3; i < 4; j = i++) {
        const float ex = p[j][0] - p[i][0], ey = p[j][1] - p[i][1], wx = x - p[i][0], wy = y - p[i][1];
        const float along = std::fmin(std::fmax((wx * ex + wy * ey) / (ex * ex + ey * ey), 0.0f), 1.0f);
        const float dx = wx - ex * along, dy = wy - ey * along;
        nearest = std::fmin(nearest, dx * dx + dy * dy);
        if ((p[i][1] > y) != (p[j][1] > y) && x < ex * (y - p[i][1]) / ey + p[i][0]) inside = !inside;
    }
    return inside ? -std::sqrt(nearest) : std::sqrt(nearest);
}
inline float Step(float from, float to, float x) {
    const float t = std::fmin(std::fmax((x - from) / (to - from), 0.0f), 1.0f);
    return t * t * (3 - 2 * t);
}
// 一个像素：红色渐变，深色描边，外面一圈淡淡的红光 / one pixel: red gradient, dark outline, a faint red glow around it
inline DWORD Pixel(float x, float y, float pixel) {
    const float d = Distance(x, y);
    const float fill = 1 - Step(-0.5f * pixel, 0.5f * pixel, d + 0.012f);
    const float line = 1 - Step(-0.5f * pixel, 0.5f * pixel, d - 0.03f);
    const float glow = std::fmin(std::fmax(1 - d / 0.13f, 0.0f), 1.0f);
    const float back = std::fmin(std::fmax((x - kTip) / (kBack - kTip), 0.0f), 1.0f);  // 0 在箭头尖 / at the tip
    const float shade = (y < 0.5f ? 1.0f : 0.8f) * (1 - 0.35f * back);
    const float red[3] = {255 * shade, (70 - 62 * back) * shade, (42 - 36 * back) * shade};
    const float dark[3] = {28, 0, 0}, light[3] = {200, 16, 8};
    float colour[3], alpha = 0.45f * glow * glow;
    for (int i = 0; i < 3; ++i) colour[i] = light[i];
    const float over = 0.88f * line, both = over + alpha * (1 - over);
    if (both > 0) for (int i = 0; i < 3; ++i) colour[i] = (dark[i] * over + colour[i] * alpha * (1 - over)) / both;
    alpha = both;
    const float top = fill * (1 - 0.15f * back), all = top + alpha * (1 - top);
    if (all > 0) for (int i = 0; i < 3; ++i) colour[i] = (red[i] * top + colour[i] * alpha * (1 - top)) / all;
    return static_cast<DWORD>(all * 255 + 0.5f) << 24 | static_cast<DWORD>(colour[0] + 0.5f) << 16 | static_cast<DWORD>(colour[1] + 0.5f) << 8 | static_cast<DWORD>(colour[2] + 0.5f);
}
// 每一级都单独计算，缩小后仍然清楚 / every level is worked out by itself, so it stays crisp when small
inline IDirect3DTexture9* Make(IDirect3DDevice9* dev) {
    IDirect3DTexture9* texture = nullptr;
    if (FAILED(dev->CreateTexture(128, 128, 5, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, nullptr)) &&
        FAILED(dev->CreateTexture(128, 128, 5, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &texture, nullptr))) return nullptr;  // Direct3D 9Ex
    for (int level = 0, size = 128; level < 5; ++level, size /= 2) {
        D3DLOCKED_RECT lock;
        if (FAILED(texture->LockRect(level, &lock, nullptr, 0))) return texture->Release(), nullptr;
        for (int y = 0; y < size; ++y) {
            DWORD* row = reinterpret_cast<DWORD*>(static_cast<BYTE*>(lock.pBits) + y * lock.Pitch);
            for (int x = 0; x < size; ++x) row[x] = Pixel((x + 0.5f) / size, (y + 0.5f) / size, 1.4f / size);
        }
        texture->UnlockRect(level);
    }
    return texture;
}

// radius：箭头尖到中心的距离；size：箭头长度；angle：弧度
// radius: from the centre to the tips; size: length of an arrow; angle in radians
inline void Build(Shape& s, float x, float y, float radius, float size, float angle, float alpha) {
    const DWORD colour = static_cast<DWORD>(alpha * 255 + 0.5f) << 24 | 0xFFFFFF;
    const float edge = size / (kBack - kTip), from = radius - kTip * edge;
    for (int i = 0; i < 4; ++i) {
        const float a = angle + i * 1.5707963f, c = std::cos(a), n = std::sin(a);
        const float corner[6][2] = {{0, 0}, {1, 0}, {0, 1}, {0, 1}, {1, 0}, {1, 1}};
        for (const float* k : corner) {
            const float out = from + k[0] * edge, side = (k[1] - 0.5f) * edge;
            s.v[s.count++] = {x + out * c - side * n - 0.5f, y + out * n + side * c - 0.5f, 0, 1, colour, k[0], k[1]};
        }
    }
}

// 画到后备缓冲，之后恢复所有状态 / onto the back buffer; every state is put back
inline bool Draw(IDirect3DDevice9* dev, IDirect3DTexture9* texture, const Shape& s) {
    if (s.count < 3 || !texture || dev->TestCooperativeLevel() != D3D_OK) return false;
    IDirect3DSurface9 *back = nullptr, *target = nullptr, *depth = nullptr;
    IDirect3DStateBlock9* state = nullptr;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) return false;
    bool drawn = false;
    if (SUCCEEDED(dev->CreateStateBlock(D3DSBT_ALL, &state))) {
        dev->GetRenderTarget(0, &target);
        dev->GetDepthStencilSurface(&depth);
        if (SUCCEEDED(dev->SetRenderTarget(0, back))) {
            dev->SetDepthStencilSurface(nullptr);
            if (SUCCEEDED(dev->BeginScene())) {
                const D3DRENDERSTATETYPE off[] = {D3DRS_ZENABLE, D3DRS_LIGHTING, D3DRS_FOGENABLE, D3DRS_STENCILENABLE, D3DRS_ALPHATESTENABLE, D3DRS_SCISSORTESTENABLE, D3DRS_SRGBWRITEENABLE, D3DRS_CLIPPLANEENABLE, D3DRS_SEPARATEALPHABLENDENABLE};
                for (D3DRENDERSTATETYPE r : off) dev->SetRenderState(r, FALSE);
                dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
                dev->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
                dev->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
                dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
                dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
                dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
                dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
                dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
                dev->SetVertexShader(nullptr);
                dev->SetPixelShader(nullptr);
                dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
                dev->SetTexture(0, texture);
                dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
                dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
                dev->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
                dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
                dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
                dev->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
                dev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
                dev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
                dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
                dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
                for (D3DSAMPLERSTATETYPE f : {D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER}) dev->SetSamplerState(0, f, D3DTEXF_LINEAR);
                for (D3DSAMPLERSTATETYPE f : {D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV}) dev->SetSamplerState(0, f, D3DTADDRESS_CLAMP);
                for (D3DSAMPLERSTATETYPE f : {D3DSAMP_SRGBTEXTURE, D3DSAMP_MIPMAPLODBIAS, D3DSAMP_MAXMIPLEVEL}) dev->SetSamplerState(0, f, 0);
                drawn = SUCCEEDED(dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, s.count / 3, s.v, sizeof(Vertex)));
                dev->EndScene();
            }
        }
        if (target) dev->SetRenderTarget(0, target);
        dev->SetDepthStencilSurface(depth);
        state->Apply();
        state->Release();
        if (target) target->Release();
        if (depth) depth->Release();
    }
    back->Release();
    return drawn;
}

}  // namespace marker
