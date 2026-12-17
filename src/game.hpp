// Addresses in the GOG SUDEKI.exe (English, sha256 8ceb1d3c...bb94).
// Every address used here is listed in docs/TECHNICAL.md with its evidence.
#pragma once
#include <cstdint>

namespace sfx::game {

// Preferred image base. SUDEKI.exe is linked with /DYNAMICBASE and keeps its
// .reloc section, so ASLR loads it at a random base. Every address in this
// file is a preferred-base VA: pass it through sfx::GameAddr() before use.
constexpr uintptr_t kImageBase = 0x400000;

// Video options block filled from PlayerOptions.xml / command line (0x68c5d0)
// and copied to 0x74ec98 by the renderer init (0x5dc9d0).
constexpr uintptr_t kOptFlags = 0x74e670;    // bit 0x100000: full screen
constexpr uintptr_t kOptWidth = 0x74e674;
constexpr uintptr_t kOptHeight = 0x74e678;
constexpr uintptr_t kOptRefresh = 0x74e688;
constexpr uintptr_t kOptAntiAlias = 0x74e68c; // MSAA sample count
constexpr uint32_t kFlagFullScreen = 0x100000;

// Set by the "-relax_audio_cap" command-line switch (0x68bce6).
constexpr uintptr_t kRelaxAudioCap = 0x7c37e0;

// Window class the renderer creates (0x68d970).
constexpr const char* kRenderWindowClass = "Render Window";

// Code bytes that must match before anything is patched.
struct Signature {
    uintptr_t address;
    unsigned char bytes[8];
    size_t size;
    size_t reloc;  // offset of an absolute imm32 the loader relocates; 0: none
};
constexpr Signature kSignatures[] = {
    {0x68c7dd, {0x68, 0x8c, 0x23, 0x6c, 0x00}, 5, 1},     // push "Resolution"
    {0x68da62, {0xff, 0x15, 0x20, 0xa2, 0x69, 0x00}, 6, 2},  // call CreateWindowExA
    {0x5dca2f, {0xff, 0x15, 0xa0, 0xa2, 0x69, 0x00}, 6, 2},  // call Direct3DCreate9
    {0x68bcd4, {0x68, 0x1c, 0x22, 0x6c, 0x00}, 5, 1},     // push "relax_audio_cap"
};

}  // namespace sfx::game
