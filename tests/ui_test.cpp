// Offline check of the interface's proportions and size (src/ui.cpp).
//   build\ui_test.exe <path to SUDEKI.exe>
// Draws on a real Direct3D device in a hidden window and looks at the pixels.
// The draw calls go through the game's own call instructions, because the
// patch tells the interface from other drawing by where a call comes from.
#include <cstdio>
#include <cstring>

#include "../src/game.hpp"
#include "../src/ui.hpp"

namespace sfx {
void LoadKeyMap(const std::wstring&) {}
}
using namespace sfx;

static int g_failed = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

template <typename T>
static T& Game(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }
static void Writable(uintptr_t va, size_t n) {
    DWORD old;
    VirtualProtect(reinterpret_cast<void*>(GameAddr(va)), n, PAGE_EXECUTE_READWRITE, &old);
}
static void Jump(uintptr_t va, const void* to) {
    Writable(va, 5);
    Game<BYTE>(va) = 0xE9;
    Game<int>(va + 1) = static_cast<int>(reinterpret_cast<uintptr_t>(to) - GameAddr(va) - 5);
}

static IDirect3DDevice9* g_dev;
constexpr int kW = 1280, kH = 720;

// Runs a device function through a "call eax" / "call edx" of the game.
#pragma warning(disable : 4740)
static void CallFrom(uintptr_t call, int size, int index, const DWORD* args, int count) {
    void* fn = (*reinterpret_cast<void***>(g_dev))[index];
    const uintptr_t at = GameAddr(call);
    void* self = g_dev;
    void* back;
    static void* s_frame;
    __asm mov back, offset done
    BYTE saved[5];
    Writable(call + size, 5);
    memcpy(saved, &Game<BYTE>(call + size), 5);
    Jump(call + size, back);
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    __asm {
        pushad
        mov s_frame, esp
        mov ecx, count
        mov esi, args
    next:
        dec ecx
        js ready
        push dword ptr [esi + ecx * 4]
        jmp next
    ready:
        push self
        mov eax, fn
        mov edx, fn
        mov ecx, at
        jmp ecx
    done:
        mov esp, s_frame
        popad
    }
    memcpy(&Game<BYTE>(call + size), saved, 5);
}

struct Vertex { float x, y, z; };
static IDirect3DVertexBuffer9* g_vb;
static void Fill(float left, float bottom, float right, float top) {
    Vertex* v;
    g_vb->Lock(0, 0, reinterpret_cast<void**>(&v), 0);
    const Vertex q[4] = {{left, bottom, 0}, {left, top, 0}, {right, bottom, 0}, {right, top, 0}};
    memcpy(v, q, sizeof(q));
    g_vb->Unlock();
}

static bool g_lit[kW * kH];
static void Read() {
    IDirect3DSurface9 *back, *copy;
    g_dev->GetRenderTarget(0, &back);
    g_dev->CreateOffscreenPlainSurface(kW, kH, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr);
    const bool read = SUCCEEDED(g_dev->GetRenderTargetData(back, copy));
    CHECK(read);
    D3DLOCKED_RECT r{};
    copy->LockRect(&r, nullptr, D3DLOCK_READONLY);
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) g_lit[y * kW + x] = (reinterpret_cast<DWORD*>(static_cast<BYTE*>(r.pBits) + y * r.Pitch)[x] & 0xffffff) != 0;
    copy->UnlockRect();
    copy->Release();
    back->Release();
}
static RECT Lit() {
    Read();
    RECT r{kW, kH, 0, 0};
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x)
            if (g_lit[y * kW + x]) {
                if (x < r.left) r.left = x;
                if (x >= r.right) r.right = x + 1;
                if (y < r.top) r.top = y;
                if (y >= r.bottom) r.bottom = y + 1;
            }
    return r;
}
static bool Near(const RECT& r, int left, int top, int right, int bottom) {
    const bool ok = abs(r.left - left) <= 1 && abs(r.top - top) <= 1 && abs(r.right - right) <= 1 && abs(r.bottom - bottom) <= 1;
    if (!ok) printf("  lit %ld,%ld - %ld,%ld, expected %d,%d - %d,%d\n", r.left, r.top, r.right, r.bottom, left, top, right, bottom);
    return ok;
}
static void Clear() {  // all of it, whatever the viewport
    IDirect3DSurface9* back;
    g_dev->GetRenderTarget(0, &back);
    g_dev->ColorFill(back, nullptr, 0);
    back->Release();
}

constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

// A rectangle on the 640x480 layout, the way 0x5da9b0 draws it.
struct GameQuad { DWORD head[7]; float x, y, w, h, depth; };
static GameQuad g_quad[2];
static RECT Quad(float x, float y, float w, float h) {
    Clear();
    g_quad[0] = {};
    g_quad[0].x = x;
    g_quad[0].y = y;
    g_quad[0].w = w;
    g_quad[0].h = h;
    Fill(x / 320 - 1, 1 - (y + h) / 240, (x + w) / 320 - 1, 1 - y / 240);
    Game<void*>(game::kQuadBatches) = g_quad;
    Game<DWORD>(game::kQuadBatches + 4) = 0x01000000;  // buffer 1, vertex 0
    Game<int>(game::kQuadBatches + 8) = 4;
    g_dev->SetVertexShaderConstantF(3, kIdentity, 4);
    const DWORD args[] = {D3DPT_TRIANGLESTRIP, 0, 2};
    CallFrom(0x5db334, 2, 81, args, 3);
    return Lit();
}
// The same as a model of the interface. The scale in the matrix differs from
// 1 so that the model's own size must not be mistaken for the one on screen.
static RECT Model(float x, float y, float w, float h, bool indexed = true) {
    Clear();
    Fill((x - 320) * 2, (240 - y - h) * 2, (x + w - 320) * 2, (240 - y) * 2);
    float m[16];
    memcpy(m, kIdentity, sizeof(m));
    m[0] = 1 / 640.0f;
    m[5] = 1 / 480.0f;
    const DWORD upload[] = {3, reinterpret_cast<DWORD>(&m), 4};
    CallFrom(0x5e3fff, 2, 94, upload, 3);
    for (unsigned i = 0; i < 400; ++i) UpdateUi();  // forget the last measurement
    if (indexed) {
        g_dev->DrawIndexedPrimitive(D3DPT_TRIANGLESTRIP, 0, 0, 4, 0, 2);
    } else {
        g_dev->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);  // not from the game: left alone
    }
    DWORD scissor = 1;
    g_dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissor);
    CHECK(scissor == FALSE);
    return Lit();
}
static void Depth(float from, float to) {
    const D3DVIEWPORT9 v = {0, 0, kW, kH, from, to};
    g_dev->SetViewport(&v);
}

static int Finish() {
    if (g_failed) {
        printf("%d of %d checks failed\n", g_failed, g_checks);
        return 1;
    }
    printf("PASS ui (%d checks)\n", g_checks);
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP ui: pass the path of SUDEKI.exe\n");
        return 2;
    }
    g_cfg.log = 0;
    g_image_base = reinterpret_cast<uintptr_t>(image);
    CHECK(CheckUiCode());

    HWND wnd = CreateWindowExW(0, L"STATIC", L"ui_test", WS_POPUP, 0, 0, kW, kH, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS pp{};
    pp.BackBufferWidth = kW;
    pp.BackBufferHeight = kH;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.Windowed = TRUE;
    pp.hDeviceWindow = wnd;
    if (!d3d || FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, wnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &g_dev))) {
        printf("SKIP ui: no Direct3D device\n");
        return 2;
    }
    using Compile_t = HRESULT(WINAPI*)(const void*, SIZE_T, const char*, const void*, void*, const char*, const char*, UINT, UINT, void**, void**);
    auto compile = reinterpret_cast<Compile_t>(GetProcAddress(LoadLibraryW(L"d3dcompiler_47.dll"), "D3DCompile"));
    const char shader[] = "float4 m[4] : register(c3); void main(float4 p : POSITION, out float4 o : POSITION, out float4 c : COLOR) {"
                          " o = float4(dot(p, m[0]), dot(p, m[1]), dot(p, m[2]), dot(p, m[3])); c = 1; }";
    void* blob = nullptr;
    if (!compile || FAILED(compile(shader, sizeof(shader) - 1, nullptr, nullptr, nullptr, "main", "vs_2_0", 0, 0, &blob, nullptr))) {
        printf("SKIP ui: no shader compiler\n");
        return 2;
    }
    IDirect3DVertexShader9* vs = nullptr;
    void** blob_vt = *static_cast<void***>(blob);
    g_dev->CreateVertexShader(static_cast<const DWORD*>(reinterpret_cast<void*(__stdcall*)(void*)>(blob_vt[3])(blob)), &vs);

    Writable(0x74e000, 0x1000);
    Writable(0x7c3000, 0x1000);
    Writable(0x808000, 0x1000);
    Writable(game::kQuadBatches, 0x1000);
    Game<int>(game::kScreenWidth) = kW;
    Game<int>(game::kScreenHeight) = kH;
    Game<int>(game::kLayoutWidth) = 640;
    Game<int>(game::kLayoutHeight) = 480;
    static BYTE ui[0x100], markers[0x100], camera[0x260], world[0x260];
    *reinterpret_cast<void**>(ui + 0x78) = markers;
    *reinterpret_cast<void**>(markers + 0x7c) = world;
    camera[0xe4] = 1;
    Game<void*>(game::kUi) = ui;
    Game<void*>(game::kCameraInUse) = camera;

    InstallUi(g_dev);
    const D3DVERTEXELEMENT9 layout[] = {{0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0}, D3DDECL_END()};
    IDirect3DVertexDeclaration9* declaration;
    g_dev->CreateVertexDeclaration(layout, &declaration);
    g_dev->CreateVertexBuffer(sizeof(Vertex) * 4, 0, 0, D3DPOOL_MANAGED, &g_vb, nullptr);
    IDirect3DIndexBuffer9* ib;
    g_dev->CreateIndexBuffer(8, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &ib, nullptr);
    WORD* indices;
    ib->Lock(0, 0, reinterpret_cast<void**>(&indices), 0);
    for (WORD i = 0; i < 4; ++i) indices[i] = i;
    ib->Unlock();
    g_dev->SetVertexShader(vs);
    g_dev->SetVertexDeclaration(declaration);
    g_dev->SetStreamSource(0, g_vb, 0, sizeof(Vertex));
    g_dev->SetIndices(ib);
    g_dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    g_dev->SetRenderState(D3DRS_ZENABLE, FALSE);
    g_dev->SetRenderState(D3DRS_LIGHTING, FALSE);
    g_dev->BeginScene();
    Depth(0, 0.000004f);

    // 16:9: the layout takes the middle 960 of 1280 pixels.
    CHECK(Near(Quad(0, 0, 64, 48), 160, 0, 256, 72));
    CHECK(Near(Quad(576, 432, 64, 48), 1024, 648, 1120, 720));
    CHECK(Near(Quad(0, 0, 640, 480), 0, 0, kW, kH));           // fades, backgrounds
    CHECK(Near(Quad(0, 380, 640, 48), 0, 570, kW, 642));       // a band across the screen
    CHECK(Near(Model(0, 0, 64, 48), 160, 0, 256, 72));
    CHECK(Near(Model(576, 432, 64, 48), 1024, 648, 1120, 720));
    CHECK(Near(Model(-10, -10, 660, 500), 0, 0, kW, kH));
    CHECK(Near(Model(-32, 0, 64, 48), 160, 0, 208, 72));       // half outside
    CHECK(Near(Model(-100, 0, 64, 48), kW, kH, 0, 0));         // waiting outside
    CHECK(Near(Model(0, 0, 64, 48, false), 0, 0, 128, 72));    // not drawn by the game's model code

    // World, markers in it, cameras with perspective, movies.
    Depth(0.000004f, 1);
    CHECK(Near(Quad(0, 0, 64, 48), 0, 0, 128, 72));
    CHECK(Near(Model(0, 0, 64, 48), 0, 0, 128, 72));
    Depth(0, 1);                                               // menus without a world
    CHECK(Near(Model(0, 0, 64, 48), 160, 0, 256, 72));
    Game<void*>(game::kCameraInUse) = world;
    CHECK(Near(Model(0, 0, 64, 48), 0, 0, 128, 72));
    Game<void*>(game::kCameraInUse) = camera;
    camera[0xe4] = 0;
    CHECK(Near(Model(0, 0, 64, 48), 0, 0, 128, 72));
    camera[0xe4] = 1;
    Game<int>(game::kMovie) = 1;
    CHECK(Near(Quad(0, 0, 64, 48), 0, 0, 128, 72));
    Game<int>(game::kMovie) = 0;

    // Drawing to a texture of another size.
    IDirect3DSurface9 *back, *small_target;
    g_dev->GetRenderTarget(0, &back);
    g_dev->CreateRenderTarget(256, 256, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &small_target, nullptr);
    g_dev->SetRenderTarget(0, small_target);
    Fill(-1, -1, 0, 1);
    Game<int>(game::kQuadBatches + 8) = 4;
    const DWORD args[] = {D3DPT_TRIANGLESTRIP, 0, 2};
    CallFrom(0x5db334, 2, 81, args, 3);
    D3DVIEWPORT9 v;
    g_dev->GetViewport(&v);
    CHECK(v.Width == 256);
    g_dev->SetRenderTarget(0, back);
    CHECK(Near(Quad(0, 0, 64, 48), 160, 0, 256, 72));
    g_dev->GetViewport(&v);
    CHECK(v.X == 0 && v.Width == kW && v.Height == kH);

    // A model in a part of the screen: that part moves along with the rest.
    const D3DVIEWPORT9 part = {320, 180, 640, 360, 0, 1};
    g_dev->SetViewport(&part);
    CHECK(Near(Model(0, 0, 64, 48), 400, 180, 448, 216));
    Depth(0, 1);

    // The settings.
    g_cfg.ui_proportions = 0;
    CHECK(Near(Quad(0, 0, 64, 48), 0, 0, 128, 72));
    CHECK(Near(Model(0, 0, 64, 48), 0, 0, 128, 72));
    g_cfg.ui_size = 50;
    CHECK(Near(Quad(0, 0, 64, 48), 320, 180, 384, 216));
    CHECK(Near(Model(0, 0, 64, 48), 320, 180, 384, 216));
    g_cfg.ui_proportions = 1;
    CHECK(Near(Model(0, 0, 64, 48), 400, 180, 448, 216));
    CHECK(Near(Quad(0, 0, 640, 480), 0, 0, kW, kH));
    camera[0xe4] = 0;
    CHECK(Near(Model(0, 0, 64, 48), 320, 180, 384, 216));
    camera[0xe4] = 1;
    g_cfg.ui_size = 100;
    ResetUi();
    CHECK(Near(Model(0, 0, 64, 48), 160, 0, 256, 72));
    return Finish();
}
