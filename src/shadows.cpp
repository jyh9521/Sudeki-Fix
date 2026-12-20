// Sharper shadows.
//
// The game draws shadows into three square depth textures: two of 512 texels
// and one of 1024 (0x6124a0), stretched over everything a light covers. Each
// map keeps its size in its own record and derives viewport, border and texel
// offset from it, so a map can be rebuilt at another size with the game's own
// functions. The set is freed and made again as areas change; this checks it
// every frame, which also applies a change in the settings at once.
#include "shadows.hpp"

#include <algorithm>

#include "game.hpp"

namespace sfx {
namespace {

struct ShadowMap {
    void* depth;               // unset when the colour texture is used for depth
    void* colour;
    IDirect3DSurface9* depth_surface;
    BYTE a[0x4C];
    int width, height;
    BYTE b[0x86];
    bool colour_only;
};
static_assert(offsetof(ShadowMap, width) == 0x58 && offsetof(ShadowMap, colour_only) == 0xe6, "ShadowMap must match the game's record");

int g_limit;       // largest size that works, 0: not known yet
int g_logged = -1;

// 0x62cda0: this in esi, height in edi, width on the stack (callee removes it).
void Construct(ShadowMap* map, int texels) {
    const uintptr_t fn = GameAddr(game::kShadowMapConstruct);
    __asm {
        push texels
        mov eax, fn
        mov esi, map
        mov edi, texels
        call eax
    }
}

// 0x62ceb0: this in esi.
void Destroy(ShadowMap* map) {
    const uintptr_t fn = GameAddr(game::kShadowMapDestroy);
    __asm {
        mov eax, fn
        mov esi, map
        call eax
    }
}

bool Complete(const ShadowMap* map) { return map->colour && (map->colour_only ? map->depth_surface != nullptr : map->depth != nullptr); }

bool Resize(ShadowMap* map, int size) {
    Destroy(map);
    Construct(map, size);
    return Complete(map);
}

}  // namespace

void UpdateShadows(IDirect3DDevice9* dev) {
    static const bool supported = CheckShadowCode();
    if (!supported || dev->TestCooperativeLevel() != D3D_OK || !*reinterpret_cast<int*>(GameAddr(game::kShadowPoolUsers))) return;
    if (!g_limit) {
        D3DCAPS9 caps{};
        dev->GetDeviceCaps(&caps);
        g_limit = static_cast<int>(std::min({caps.MaxTextureWidth, caps.MaxTextureHeight, DWORD{4096}}));
    }
    int wanted = 0;  // 0: the game's sizes
    if (g_cfg.shadow_size > 0) {
        for (wanted = 512; wanted * 2 <= std::min(g_cfg.shadow_size, g_limit); wanted *= 2) {}
    }
    auto pool = reinterpret_cast<ShadowMap**>(GameAddr(game::kShadowPool));  // the 1024 one, then the others
    const int others = std::min(*reinterpret_cast<int*>(GameAddr(game::kShadowPoolCount)), 6);
    for (int i = 0; i <= others; ++i) {
        ShadowMap* map = pool[i];
        const int original = i ? 512 : 1024;
        const int size = std::max(wanted, original);
        if (!map || map->width == size || !Complete(map)) continue;
        if (!Resize(map, size)) {
            Log("shadows: no %d map, staying with the game's size", size);
            g_limit = 512;
            wanted = 0;
            Resize(map, original);
        }
    }
    if (g_logged != wanted) {
        g_logged = wanted;
        Log("shadows: map size %d (0: the game's 512 and 1024)", wanted);
    }
}

}  // namespace sfx
