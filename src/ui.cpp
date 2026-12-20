// Interface in its own proportions, centred, and optionally smaller.
//
// The game lays its interface out on 640x480 and stretches that over the whole
// picture. This scales it about the middle of the screen while it is drawn:
//   - flat pictures and text leave 0x5da9b0 as quads; they get a smaller
//     viewport for the duration of the draw call
//   - models (frames, bars, menus) get their matrix changed instead, because
//     glass parts look up the screen behind them by the resulting position
// What covers the whole screen in one direction (backgrounds, fades) keeps
// doing so. The world, and markers placed in it, are drawn as before.
#include "ui.hpp"

#include <intrin.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

#include "game.hpp"

namespace sfx {
namespace {

using SetRenderTarget_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD, IDirect3DSurface9*);
using SetViewport_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, const D3DVIEWPORT9*);
using DrawPrimitive_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);
using DrawIndexedPrimitive_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
using SetVertexDeclaration_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DVertexDeclaration9*);
using SetVertexShaderConstantF_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, UINT, const float*, UINT);
using SetStreamSource_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, UINT, IDirect3DVertexBuffer9*, UINT, UINT);
SetRenderTarget_t o_SetRenderTarget;
SetViewport_t o_SetViewport;
DrawPrimitive_t o_DrawPrimitive;
DrawIndexedPrimitive_t o_DrawIndexedPrimitive;
SetVertexDeclaration_t o_SetVertexDeclaration;
SetVertexShaderConstantF_t o_SetVertexShaderConstantF;
SetStreamSource_t o_SetStreamSource;

template <typename T>
T& At(uintptr_t address) { return *reinterpret_cast<T*>(GameAddr(address)); }
template <typename T>
T& Field(void* base, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(base) + offset); }

constexpr UINT kMatrixRegister = 3;
constexpr float kFull = 0.97f;        // part of the screen that counts as all of it
constexpr unsigned kRemeasure = 300;  // frames

struct Scale {
    float x = 1, y = 1;
    bool operator==(const Scale& o) const { return x == o.x && y == o.y; }
};

// What the device is set to.
D3DVIEWPORT9 g_viewport{};
bool g_screen = true;                 // drawing to a picture of the screen's size
IDirect3DVertexBuffer9* g_buffer;
UINT g_buffer_offset, g_buffer_stride;
IDirect3DVertexDeclaration9* g_declaration;
float g_matrix[16];                   // as the game set it
bool g_matrix_known;
Scale g_matrix_scale;                 // what the device's copy was scaled by
unsigned g_frame;

int ScreenWidth() { return At<int>(game::kScreenWidth); }
int ScreenHeight() { return At<int>(game::kScreenHeight); }

// The interface is being drawn on the screen. The world uses the part of the
// depth range behind a small margin, which is kept for the interface.
bool InInterface() {
    return g_screen && g_viewport.MinZ == 0.0f && !At<void*>(game::kMovie) && ScreenWidth() > 0 && ScreenHeight() > 0;
}

Scale Wanted(bool flat) {
    const float size = std::clamp(g_cfg.ui_size, 50, 100) / 100.0f;
    Scale s{size, size};
    if (flat && g_cfg.ui_proportions) {
        const float shape = 3.0f * ScreenWidth() / (4.0f * ScreenHeight());
        if (shape > 1) s.x /= shape;
        else s.y *= shape;
    }
    return s;
}

// -------------------------------------------------------------------- quads
struct Quad {
    void* texture;
    float uv[4];
    DWORD colour, flags;
    float x, y, width, height, depth;
};
static_assert(sizeof(Quad) == 0x30 && offsetof(Quad, x) == 0x1c, "Quad must match the game's record");
struct QuadBatch {
    const Quad* first;
    DWORD first_vertex;
    int vertices;
};

void KeepFullQuads(UINT start, UINT count, Scale* s) {
    auto batch = reinterpret_cast<const QuadBatch*>(GameAddr(game::kQuadBatches));
    const auto end = reinterpret_cast<const QuadBatch*>(GameAddr(game::kQuadBatchesEnd));
    while (batch < end && ((batch->first_vertex & 0xffffff) != start || batch->vertices != static_cast<int>(count + 2))) ++batch;
    if (batch == end || !batch->first) return;
    const float width = static_cast<float>(At<int>(game::kLayoutWidth)), height = static_cast<float>(At<int>(game::kLayoutHeight));
    for (int i = 0; i < (batch->vertices + 2) / 6; ++i) {
        const Quad& q = batch->first[i];
        if (q.x <= 1 && q.x + q.width >= width - 1) s->x = 1;
        if (q.y <= 1 && q.y + q.height >= height - 1) s->y = 1;
    }
}

// The range of pixels an edge of the viewport moves to.
void Squeeze(DWORD* at, DWORD* length, float scale, int screen) {
    const float middle = screen / 2.0f;
    const long from = std::lround(middle + (*at - middle) * scale);
    const long to = std::lround(middle + (*at + *length - middle) * scale);
    *at = static_cast<DWORD>(from);
    *length = static_cast<DWORD>(std::max(1L, to - from));
}

// ------------------------------------------------------------------- models
struct Bounds {
    bool known = false;
    float low[3], high[3];
    unsigned frame = 0;
};
std::map<std::tuple<IDirect3DVertexBuffer9*, UINT, UINT>, Bounds> g_bounds;

// Where positions are in a vertex, or -1 (also for models moved by bones).
int PositionOffset() {
    D3DVERTEXELEMENT9 elements[MAXD3DDECLLENGTH + 1];
    UINT n = 0;
    if (!g_declaration || FAILED(g_declaration->GetDeclaration(nullptr, &n)) || n > std::size(elements)) return -1;
    if (FAILED(g_declaration->GetDeclaration(elements, &n))) return -1;
    int offset = -1;
    for (UINT i = 0; i < n && elements[i].Stream != 0xFF; ++i) {
        const D3DVERTEXELEMENT9& e = elements[i];
        if (e.Usage == D3DDECLUSAGE_BLENDWEIGHT || e.Usage == D3DDECLUSAGE_BLENDINDICES) return -1;
        if (e.Stream == 0 && e.Usage == D3DDECLUSAGE_POSITION && e.UsageIndex == 0 && e.Type == D3DDECLTYPE_FLOAT3) offset = e.Offset;
    }
    return offset;
}

Bounds Measure(UINT at, UINT vertices) {
    Bounds b;
    D3DVERTEXBUFFER_DESC desc{};
    const int position = PositionOffset();
    if (position < 0 || !g_buffer || !g_buffer_stride || !vertices || FAILED(g_buffer->GetDesc(&desc))) return b;
    const UINT size = vertices * g_buffer_stride;
    if (desc.Pool != D3DPOOL_MANAGED || (desc.Usage & D3DUSAGE_WRITEONLY) || at > desc.Size || size > desc.Size - at) return b;
    BYTE* data = nullptr;
    if (FAILED(g_buffer->Lock(at, size, reinterpret_cast<void**>(&data), D3DLOCK_READONLY)) || !data) return b;
    for (UINT i = 0; i < vertices; ++i) {
        const float* p = reinterpret_cast<const float*>(data + i * g_buffer_stride + position);
        for (int k = 0; k < 3; ++k) {
            b.low[k] = i ? std::min(b.low[k], p[k]) : p[k];
            b.high[k] = i ? std::max(b.high[k], p[k]) : p[k];
        }
    }
    g_buffer->Unlock();
    b.known = true;
    return b;
}

void KeepFullModels(INT first, UINT vertices, Scale* s) {
    if (first < 0 || vertices > 20000) return;
    const UINT at = g_buffer_offset + static_cast<UINT>(first) * g_buffer_stride;
    Bounds& b = g_bounds[{g_buffer, at, vertices}];
    if (!b.frame || g_frame - b.frame > kRemeasure) {
        b = Measure(at, vertices);
        b.frame = g_frame;
    }
    if (!b.known) return;
    float low[2] = {1e9f, 1e9f}, high[2] = {-1e9f, -1e9f};
    for (int corner = 0; corner < 8; ++corner) {
        float p[4] = {0, 0, 0, 1}, out[4];
        for (int k = 0; k < 3; ++k) p[k] = corner >> k & 1 ? b.high[k] : b.low[k];
        for (int r = 0; r < 4; ++r) out[r] = g_matrix[r * 4] * p[0] + g_matrix[r * 4 + 1] * p[1] + g_matrix[r * 4 + 2] * p[2] + g_matrix[r * 4 + 3] * p[3];
        if (out[3] <= 0) return;
        for (int k = 0; k < 2; ++k) {
            low[k] = std::min(low[k], out[k] / out[3]);
            high[k] = std::max(high[k], out[k] / out[3]);
        }
    }
    if (low[0] <= -kFull && high[0] >= kFull) s->x = 1;
    if (low[1] <= -kFull && high[1] >= kFull) s->y = 1;
}

Scale ScaleForModel(INT first, UINT vertices) {
    Scale s;
    if (!InInterface()) return s;
    BYTE* camera = At<BYTE*>(game::kCameraInUse);
    BYTE* ui = At<BYTE*>(game::kUi);
    if (!camera || !ui) return s;
    // Markers that belong to places in the world use the world's camera.
    BYTE* markers = Field<BYTE*>(ui, 0x78);
    if (markers && Field<BYTE*>(markers, 0x7c) == camera) return s;
    // Cameras with perspective take the shape of the screen into account.
    s = Wanted(Field<BYTE>(camera, 0xe4) != 0);
    if (!(s == Scale{})) KeepFullModels(first, vertices, &s);
    return s;
}

void UploadMatrix(IDirect3DDevice9* dev, const Scale& s) {
    if (s == g_matrix_scale) return;
    const D3DVIEWPORT9& v = g_viewport;
    const float middle_x = ScreenWidth() / 2.0f, middle_y = ScreenHeight() / 2.0f;
    const float move_x = s.x - 1 + 2 * (1 - s.x) * (middle_x - v.X) / std::max<DWORD>(v.Width, 1);
    const float move_y = 1 - s.y - 2 * (1 - s.y) * (middle_y - v.Y) / std::max<DWORD>(v.Height, 1);
    float m[16];
    memcpy(m, g_matrix, sizeof(m));
    for (int k = 0; k < 4; ++k) {
        m[k] = s.x * g_matrix[k] + move_x * g_matrix[12 + k];
        m[4 + k] = s.y * g_matrix[4 + k] + move_y * g_matrix[12 + k];
    }
    o_SetVertexShaderConstantF(dev, kMatrixRegister, m, 4);
    g_matrix_scale = s;
}

// Draws a model at its place. Parts waiting outside of the 4:3 picture stay
// out of sight; the game itself never uses the scissor rectangle.
template <typename Draw>
HRESULT DrawModel(IDirect3DDevice9* dev, INT first, UINT vertices, Draw draw) {
    if (!g_matrix_known) return draw();
    const Scale s = ScaleForModel(first, vertices);
    UploadMatrix(dev, s);
    if (s == Scale{}) return draw();
    D3DVIEWPORT9 v = g_viewport;
    Squeeze(&v.X, &v.Width, s.x, ScreenWidth());
    Squeeze(&v.Y, &v.Height, s.y, ScreenHeight());
    const RECT visible = {static_cast<LONG>(v.X), static_cast<LONG>(v.Y), static_cast<LONG>(v.X + v.Width), static_cast<LONG>(v.Y + v.Height)};
    dev->SetScissorRect(&visible);
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
    const HRESULT hr = draw();
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    return hr;
}

// -------------------------------------------------------------------- hooks
HRESULT STDMETHODCALLTYPE My_SetRenderTarget(IDirect3DDevice9* dev, DWORD index, IDirect3DSurface9* surface) {
    const HRESULT hr = o_SetRenderTarget(dev, index, surface);
    D3DSURFACE_DESC desc{};
    if (SUCCEEDED(hr) && index == 0 && surface && SUCCEEDED(surface->GetDesc(&desc))) {
        g_screen = desc.Width == static_cast<UINT>(ScreenWidth()) && desc.Height == static_cast<UINT>(ScreenHeight());
        g_viewport = {0, 0, desc.Width, desc.Height, 0, 1};  // Direct3D does the same
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE My_SetViewport(IDirect3DDevice9* dev, const D3DVIEWPORT9* viewport) {
    const HRESULT hr = o_SetViewport(dev, viewport);
    if (SUCCEEDED(hr) && viewport) g_viewport = *viewport;
    return hr;
}

HRESULT STDMETHODCALLTYPE My_SetVertexDeclaration(IDirect3DDevice9* dev, IDirect3DVertexDeclaration9* declaration) {
    g_declaration = declaration;
    return o_SetVertexDeclaration(dev, declaration);
}

HRESULT STDMETHODCALLTYPE My_SetStreamSource(IDirect3DDevice9* dev, UINT stream, IDirect3DVertexBuffer9* buffer, UINT offset, UINT stride) {
    if (stream == 0) {
        g_buffer = buffer;
        g_buffer_offset = offset;
        g_buffer_stride = stride;
    }
    return o_SetStreamSource(dev, stream, buffer, offset, stride);
}

HRESULT STDMETHODCALLTYPE My_SetVertexShaderConstantF(IDirect3DDevice9* dev, UINT start, const float* data, UINT count) {
    if (start < kMatrixRegister + 4 && start + count > kMatrixRegister) {
        g_matrix_known = start == kMatrixRegister && count == 4 && data &&
                         reinterpret_cast<uintptr_t>(_ReturnAddress()) == GameAddr(game::kMatrixReturn);
        if (g_matrix_known) memcpy(g_matrix, data, sizeof(g_matrix));
        g_matrix_scale = {};
    }
    return o_SetVertexShaderConstantF(dev, start, data, count);
}

HRESULT STDMETHODCALLTYPE My_DrawPrimitive(IDirect3DDevice9* dev, D3DPRIMITIVETYPE type, UINT start, UINT count) {
    const uintptr_t from = reinterpret_cast<uintptr_t>(_ReturnAddress());
    if (from == GameAddr(game::kQuadDrawReturn)) {
        if (!InInterface()) return o_DrawPrimitive(dev, type, start, count);
        Scale s = Wanted(true);
        if (!(s == Scale{})) KeepFullQuads(start, count, &s);
        if (s == Scale{}) return o_DrawPrimitive(dev, type, start, count);
        D3DVIEWPORT9 v = g_viewport;
        Squeeze(&v.X, &v.Width, s.x, ScreenWidth());
        Squeeze(&v.Y, &v.Height, s.y, ScreenHeight());
        o_SetViewport(dev, &v);
        const HRESULT hr = o_DrawPrimitive(dev, type, start, count);
        o_SetViewport(dev, &g_viewport);
        return hr;
    }
    if (from < GameAddr(game::kModelDraw) || from >= GameAddr(game::kModelDrawEnd)) return o_DrawPrimitive(dev, type, start, count);
    const UINT vertices = type == D3DPT_TRIANGLELIST ? count * 3 : count + 2;
    return DrawModel(dev, static_cast<INT>(start), vertices, [&] { return o_DrawPrimitive(dev, type, start, count); });
}

HRESULT STDMETHODCALLTYPE My_DrawIndexedPrimitive(IDirect3DDevice9* dev, D3DPRIMITIVETYPE type, INT base, UINT lowest, UINT vertices, UINT start, UINT count) {
    return DrawModel(dev, base + static_cast<INT>(lowest), vertices,
                     [&] { return o_DrawIndexedPrimitive(dev, type, base, lowest, vertices, start, count); });
}

}  // namespace

void InstallUi(IDirect3DDevice9* dev) {
    if (o_DrawPrimitive || !CheckUiCode()) return;
    dev->GetViewport(&g_viewport);
    o_SetRenderTarget = reinterpret_cast<SetRenderTarget_t>(HookVtable(dev, 37, reinterpret_cast<void*>(&My_SetRenderTarget)));
    o_SetViewport = reinterpret_cast<SetViewport_t>(HookVtable(dev, 47, reinterpret_cast<void*>(&My_SetViewport)));
    o_DrawPrimitive = reinterpret_cast<DrawPrimitive_t>(HookVtable(dev, 81, reinterpret_cast<void*>(&My_DrawPrimitive)));
    o_DrawIndexedPrimitive = reinterpret_cast<DrawIndexedPrimitive_t>(HookVtable(dev, 82, reinterpret_cast<void*>(&My_DrawIndexedPrimitive)));
    o_SetVertexDeclaration = reinterpret_cast<SetVertexDeclaration_t>(HookVtable(dev, 87, reinterpret_cast<void*>(&My_SetVertexDeclaration)));
    o_SetVertexShaderConstantF = reinterpret_cast<SetVertexShaderConstantF_t>(HookVtable(dev, 94, reinterpret_cast<void*>(&My_SetVertexShaderConstantF)));
    o_SetStreamSource = reinterpret_cast<SetStreamSource_t>(HookVtable(dev, 100, reinterpret_cast<void*>(&My_SetStreamSource)));
    Log("interface: %s, size %d%%", g_cfg.ui_proportions ? "4:3 proportions" : "stretched", g_cfg.ui_size);
}

void UpdateUi() {
    ++g_frame;
    if (g_frame % 3600 == 0) g_bounds.clear();  // buffers of areas left behind
}

void ResetUi() {
    g_screen = true;
    g_viewport = {0, 0, static_cast<DWORD>(std::max(ScreenWidth(), 0)), static_cast<DWORD>(std::max(ScreenHeight(), 0)), 0, 1};
    g_matrix_known = false;
    g_bounds.clear();
}

}  // namespace sfx
