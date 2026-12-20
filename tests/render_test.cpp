// Offline check of the shadow size (src/shadows.cpp) and of the pictures in
// text (src/textimages.cpp).
//   build\render_test.exe <path to SUDEKI.exe>
// Maps the game's image as data and runs the game's shadow map functions on a
// stand-in Direct3D device.
#include <cstdio>
#include <cstring>

#include "../src/game.hpp"
#include "../src/shadows.hpp"

namespace sfx {
void LoadKeyMap(const std::wstring&) {}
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
static void Jump(uintptr_t va, void* to) {
    Writable(va, 5);
    Game<BYTE>(va) = 0xE9;
    Game<int>(va + 1) = static_cast<int>(reinterpret_cast<uintptr_t>(to) - GameAddr(va) - 5);
}

// ------------------------------------------------------------ stand-in Direct3D
struct FakeTexture {
    void** vtable;
    UINT width, height;
    DWORD usage;
    D3DFORMAT format;
    int refs;
};
static void* g_texture_vt[32];
static void* g_device_vt[128];
static void** g_device = g_device_vt;
static UINT g_max = 16384, g_largest = 16384;
static int g_alive;
static ULONG STDMETHODCALLTYPE AddRef(FakeTexture* t) { return ++t->refs; }
static ULONG STDMETHODCALLTYPE Release(FakeTexture* t) {
    if (--t->refs) return t->refs;
    --g_alive;
    delete t;
    return 0;
}
static DWORD STDMETHODCALLTYPE Levels(FakeTexture*) { return 1; }
static D3DRESOURCETYPE STDMETHODCALLTYPE Type(FakeTexture*) { return D3DRTYPE_TEXTURE; }
static HRESULT STDMETHODCALLTYPE Describe(FakeTexture* t, UINT, D3DSURFACE_DESC* d) {
    *d = {t->format, D3DRTYPE_TEXTURE, t->usage, D3DPOOL_DEFAULT, D3DMULTISAMPLE_NONE, 0, t->width, t->height};
    return D3D_OK;
}
static HRESULT STDMETHODCALLTYPE Create(void*, UINT w, UINT h, UINT, DWORD usage, D3DFORMAT f, D3DPOOL, FakeTexture** out, HANDLE*) {
    if (w > g_largest) return D3DERR_OUTOFVIDEOMEMORY;
    *out = new FakeTexture{g_texture_vt, w, h, usage, f, 1};
    ++g_alive;
    return D3D_OK;
}
static HRESULT STDMETHODCALLTYPE Caps(void*, D3DCAPS9* c) {
    *c = {};
    c->MaxTextureWidth = c->MaxTextureHeight = g_max;
    return D3D_OK;
}
static HRESULT STDMETHODCALLTYPE Unexpected() {
    printf("FAIL unexpected Direct3D call\n");
    ExitProcess(1);
}

static HRESULT STDMETHODCALLTYPE Ready(void*) { return D3D_OK; }
static bool __cdecl Yes() { return true; }
static void __cdecl Nothing() {}
static void* __cdecl Camera() { return calloc(1, 0x260); }

static LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    printf("FAIL crash %08lX at game address %08X, access %08lX, after %d checks\n", e->ExceptionRecord->ExceptionCode,
           (unsigned)(e->ContextRecord->Eip - g_image_base + game::kImageBase),
           static_cast<unsigned long>(e->ExceptionRecord->ExceptionInformation[1]), g_checks);
    const DWORD* sp = reinterpret_cast<const DWORD*>(e->ContextRecord->Esp);
    for (int i = 0; i < 24; ++i) printf(" %08X", (unsigned)(sp[i] - g_image_base + game::kImageBase));
    printf("\n");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 1);
    return 0;
}

// ------------------------------------------------------------ pictures in text
static int g_picture_width = 64, g_picture_height = 64;
static void __fastcall PictureSize(void*, void*, int* out) {
    out[0] = g_picture_width;
    out[1] = g_picture_height;
}
#pragma warning(disable : 4740)  // jumps out of inline assembly
static void Measure(float tag_width, int* result, bool from_text) {
    BYTE node[0x34] = {};
    At<float>(node, 0x28) = tag_width;
    void** vtable = reinterpret_cast<void**>(GameAddr(game::kTextureVtable));
    void* texture[2] = {vtable, nullptr};
    void* fn = vtable[1];
    const uintptr_t caller = GameAddr(game::kTextImageSizeReturn) - 2;  // the game's own "call edx"
    void* self = texture;
    void* where = node;
    if (!from_text) {
        reinterpret_cast<void(__thiscall*)(void*, int*)>(fn)(self, result);
        return;
    }
    __asm {
        pushad
        push done
        push result
        mov ecx, self
        mov edi, where
        mov edx, fn
        jmp caller
    done:
        popad
    }
}
int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP render: pass the path of SUDEKI.exe\n");
        return 2;
    }
    SetUnhandledExceptionFilter(&OnCrash);
    g_cfg.log = 0;
    g_image_base = reinterpret_cast<uintptr_t>(image);

    // ---------------------------------------------------------------- shadows
    CHECK(CheckShadowCode());
    Jump(0x6484fa, reinterpret_cast<void*>(&malloc));
    Jump(0x64844f, reinterpret_cast<void*>(&free));
    Jump(0x5db560, reinterpret_cast<void*>(&Yes));      // format support
    Jump(0x4a2900, reinterpret_cast<void*>(&Nothing));  // error report
    Jump(0x5d1370, reinterpret_cast<void*>(&Camera));
    Writable(0x69a000, 0x400);
    Game<void*>(0x69a064) = reinterpret_cast<void*>(&LeaveCriticalSection);
    Game<void*>(0x69a068) = reinterpret_cast<void*>(&EnterCriticalSection);
    InitializeCriticalSection(&Game<CRITICAL_SECTION>(game::kTextureLock));
    Game<int>(0x7643c8) = Game<int>(0x7643cc) = 16384;  // the card's limit, as the game keeps it
    for (void*& f : g_texture_vt) f = reinterpret_cast<void*>(&Unexpected);
    for (void*& f : g_device_vt) f = reinterpret_cast<void*>(&Unexpected);
    g_texture_vt[1] = reinterpret_cast<void*>(&AddRef);
    g_texture_vt[2] = reinterpret_cast<void*>(&Release);
    g_texture_vt[10] = reinterpret_cast<void*>(&Type);
    g_texture_vt[13] = reinterpret_cast<void*>(&Levels);
    g_texture_vt[17] = reinterpret_cast<void*>(&Describe);
    g_device_vt[3] = reinterpret_cast<void*>(&Ready);
    g_device_vt[7] = reinterpret_cast<void*>(&Caps);
    g_device_vt[23] = reinterpret_cast<void*>(&Create);
    Game<void*>(0x7c31dc) = &g_device;
    auto dev = reinterpret_cast<IDirect3DDevice9*>(&g_device);

    UpdateShadows(dev);                                  // no maps yet
    CHECK(g_alive == 0);
    reinterpret_cast<void(__cdecl*)()>(GameAddr(0x6124a0))();  // the game makes its set
    void** pool = &Game<void*>(game::kShadowPool);
    void* before[3] = {pool[0], pool[1], pool[2]};
    auto size = [&](int i) { return At<int>(pool[i], 0x58) == At<int>(pool[i], 0x5c) ? At<int>(pool[i], 0x58) : -1; };
    auto texture = [&](int i, int which) { return At<FakeTexture*>(At<void*>(At<void*>(pool[i], which * 4), 4), 4); };
    CHECK(Game<int>(game::kShadowPoolCount) == 2 && size(0) == 1024 && size(1) == 512 && size(2) == 512 && g_alive == 6);
    CHECK(texture(1, 0)->width == 512 && texture(1, 0)->format == D3DFMT_D24S8 && texture(1, 1)->format == D3DFMT_A8R8G8B8);

    g_cfg.shadow_size = 4096;
    UpdateShadows(dev);
    for (int i = 0; i < 3; ++i) {
        CHECK(pool[i] == before[i] && size(i) == 4096);
        CHECK(texture(i, 0)->width == 4096 && texture(i, 0)->height == 4096 && texture(i, 1)->width == 4096);
        CHECK(texture(i, 0)->format == D3DFMT_D24S8 && texture(i, 0)->usage == D3DUSAGE_DEPTHSTENCIL);
    }
    CHECK(g_alive == 6);                                 // the old ones are gone
    g_cfg.shadow_size = 1024;                            // changed in the menu
    UpdateShadows(dev);
    CHECK(size(0) == 1024 && size(1) == 1024 && size(2) == 1024 && g_alive == 6);
    g_cfg.shadow_size = 0;
    UpdateShadows(dev);
    CHECK(size(0) == 1024 && size(1) == 512 && texture(2, 0)->width == 512 && g_alive == 6);

    // Leaving an area frees the set, the next one makes it again.
    g_cfg.shadow_size = 3000;                            // typed into the ini
    UpdateShadows(dev);
    CHECK(size(1) == 2048);
    reinterpret_cast<void(__cdecl*)()>(GameAddr(0x612650))();
    CHECK(g_alive == 0 && Game<int>(game::kShadowPoolUsers) == 0);
    UpdateShadows(dev);
    CHECK(g_alive == 0);
    reinterpret_cast<void(__cdecl*)()>(GameAddr(0x6124a0))();
    UpdateShadows(dev);
    CHECK(size(0) == 2048 && size(2) == 2048 && g_alive == 6);

    // Not enough video memory: back to the game's sizes, for good.
    g_largest = 2048;
    g_cfg.shadow_size = 4096;
    UpdateShadows(dev);
    CHECK(size(0) == 1024 && size(1) == 512 && size(2) == 512 && g_alive == 6);
    UpdateShadows(dev);
    CHECK(size(0) == 1024 && size(1) == 512 && g_alive == 6);

    // ------------------------------------------------------- pictures in text
    Writable(game::kTextImageSizeReturn, 1);
    Game<BYTE>(game::kTextImageSizeReturn) = 0xC3;       // come back after the call
    Writable(game::kTextureVtable, 8);
    Game<void*>(game::kTextureVtable + 4) = reinterpret_cast<void*>(&PictureSize);
    // the check wants the game's bytes; they are only patched after it
    Game<BYTE>(game::kTextImageSizeReturn) = 0xD9;
    InstallTextImages();
    Game<BYTE>(game::kTextImageSizeReturn) = 0xC3;
    CHECK(Game<void*>(game::kTextureVtable + 4) != reinterpret_cast<void*>(&PictureSize));
    int s[2];
    Measure(32, s, true);
    CHECK(s[0] == 32 && s[1] == 32);                     // a 64x64 trigger tagged 32x24
    Measure(32, s, false);
    CHECK(s[0] == 64 && s[1] == 64);                     // anyone else asking
    Measure(0, s, true);
    CHECK(s[0] == 64 && s[1] == 64);                     // no width in the tag
    Measure(100, s, true);
    CHECK(s[0] == 64 && s[1] == 64);                     // never enlarged
    g_picture_width = g_picture_height = 32;
    Measure(32, s, true);
    CHECK(s[0] == 32 && s[1] == 32);                     // a 32x32 button tagged 32x24
    g_picture_width = 128;
    g_picture_height = 64;
    Measure(48, s, true);
    CHECK(s[0] == 48 && s[1] == 24);

    if (g_failed) {
        printf("%d of %d checks failed\n", g_failed, g_checks);
        return 1;
    }
    printf("PASS render (%d checks)\n", g_checks);
    return 0;
}
