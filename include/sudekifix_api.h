// SudekiFix plugin API, version 1.
//
// A mod folder (SudekiFix\mods\<name>\) may name a plugin DLL in its
// mod.ini ("Plugin=xxx.dll"). SudekiFix loads it after the game module is
// patched and calls its exported SudekiFixModInit. Plain C ABI so plugins can
// be built with any compiler.
#pragma once
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUDEKIFIX_API_VERSION 1

struct IDirect3DDevice9;

typedef void(__cdecl* SudekiFixFrameCallback)(struct IDirect3DDevice9* device, void* user);

typedef struct SudekiFixApi {
    unsigned int api_version;   // SUDEKIFIX_API_VERSION
    unsigned int struct_size;   // sizeof(SudekiFixApi)
    const wchar_t* game_dir;    // game folder, with trailing backslash
    const wchar_t* mod_dir;     // this mod's folder, with trailing backslash
    void(__cdecl* log)(const char* fmt, ...);
    // Read an integer / string from this mod's mod.ini [Settings] section;
    // pass the api pointer the plugin received.
    int(__cdecl* get_int)(const struct SudekiFixApi* self, const char* key, int fallback);
    // Copies at most size-1 bytes (UTF-8); returns the length copied.
    unsigned int(__cdecl* get_string)(const struct SudekiFixApi* self, const char* key, const char* fallback,
                                      char* out, unsigned int size);
    // Called once per frame right before Present.
    void(__cdecl* add_frame_callback)(SudekiFixFrameCallback cb, void* user);
    // Replace the import `function` of `dll` in the game executable;
    // returns the previous pointer or NULL when the import is absent.
    void*(__cdecl* hook_import)(const char* dll, const char* function, void* replacement);
} SudekiFixApi;

// Exported by a plugin. Return FALSE to be unloaded again.
typedef BOOL(__cdecl* SudekiFixModInitFn)(const SudekiFixApi* api);

#ifdef __cplusplus
}
#endif
