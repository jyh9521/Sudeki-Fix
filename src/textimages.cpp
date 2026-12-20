// Pictures inside text at the size the text asks for.
//
// <img filename="..." width="..." height="..."> reserves the given width when
// a line is laid out (0x52154d), but the drawing code asks the texture for its
// size (0x522b6f) and draws it at that, so the 64x64 controller buttons come
// out twice as large and push the text away. The answer to that one question
// is scaled down here to the width in the tag, keeping the proportions (the
// 32x32 buttons are tagged 32x24). Pictures are never enlarged.
#include <cstdint>

#include "core.hpp"
#include "game.hpp"

namespace sfx {
namespace {

struct Size {
    int width, height;
};
using GetSize_t = void(__thiscall*)(void* texture, Size* out);
GetSize_t o_GetSize;
uintptr_t g_from_text;

void __stdcall SizeInText(void* texture, const BYTE* node, Size* out) {
    o_GetSize(texture, out);
    static bool told = false;
    if (!told) Log("text: first picture is %dx%d, its tag asks for a width of %.0f", out->width, out->height, *reinterpret_cast<const float*>(node + 0x28));
    told = true;
    const float width = *reinterpret_cast<const float*>(node + 0x28);
    if (!(width > 0) || out->width <= 0 || width >= static_cast<float>(out->width)) return;
    const float scale = width / static_cast<float>(out->width);
    out->width = static_cast<int>(width + 0.5f);
    out->height = static_cast<int>(static_cast<float>(out->height) * scale + 0.5f);
}

// The text code keeps the <img> node in edi across the call.
__declspec(naked) void My_GetSize() {
    __asm {
        mov eax, [esp]
        cmp eax, g_from_text
        jne other
        push [esp + 4]
        push edi
        push ecx
        call SizeInText
        ret 4
    other:
        jmp o_GetSize
    }
}

}  // namespace

void InstallTextImages() {
    if (!CheckTextImageCode()) return;
    g_from_text = GameAddr(game::kTextImageSizeReturn);
    o_GetSize = reinterpret_cast<GetSize_t>(GameAddr(game::kTextureSize));
    for (const uintptr_t address : game::kTextureVtables) {
        void* vtable = reinterpret_cast<void*>(GameAddr(address));
        HookVtable(&vtable, 1, reinterpret_cast<void*>(&My_GetSize));
    }
    Log("text: pictures drawn at the size of their tag");
}

}  // namespace sfx
