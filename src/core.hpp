#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <string>
#include <vector>

#include "../include/sudekifix_api.h"

#define SUDEKIFIX_VERSION "0.15.1"

namespace sfx {

// ------------------------------------------------------------------ config
struct Config {
    // [Display]
    int mode = 1;          // 0 fullscreen, 1 borderless, 2 windowed
    int width = 0;         // 0: desktop size
    int height = 0;
    int vsync = 1;
    int fps_limit = 60;    // 0: off. The game misbehaves above 60.
    // [Graphics]
    int anti_aliasing = 4; // MSAA samples, 0/2/4/8; the game checks support
    int super_sampling = 100;  // percent of the resolution, 100 to 200
    int anisotropy = 16;   // 0: leave the game's filtering alone
    int shadow_size = 4096; // shadow map size, 0: the game's 512 and 1024
    int brightness = 100;   // percent, 50 to 250
    // [Camera]
    int fov = 0;            // view angle of the normal camera, 0: the game's 60
    int camera_distance = 100;  // percent
    int camera_collision = 1;   // 1: the camera stops in front of walls and floors
    int vertical_look = 1;      // 1: right stick and mouse tilt the camera, 0: they zoom
    int vertical_invert = 0;    // 1: stick up looks down
    int vertical_speed = 100;   // percent, 10 to 500
    int horizontal_speed = 100; // the same for left and right
    int aim_horizontal = 100;   // first person with a controller, percent, 10 to 300
    int aim_vertical = 100;
    int aim_smooth = 0;         // 1: even response, 0: the game's
    // [Interface]
    int ui_proportions = 1;     // 0: stretched to the screen like the original
    int ui_size = 100;          // percent, 50 to 100
    // [Startup]
    int skip_intro = 1;         // logo and the opening movie
    // [Subtitles]
    int subtitles = 2;      // 0: off, 1-3: size
    // [Audio]
    int relax_audio_cap = 1;
    // [Gameplay]
    int fall_recovery = 1;  // 1: characters that fall out of the level come back
    // [Mods]
    int mods = 1;
    // [Debug]
    int log = 1;
};

extern Config g_cfg;              // what this run uses
extern std::wstring g_game_dir;   // trailing backslash
extern std::wstring g_fix_dir;    // <game>\SudekiFix\ (trailing backslash)

void LoadConfig();
Config ReadConfig(const std::wstring& ini);
bool WriteConfig(const std::wstring& ini, const Config& c);
std::wstring IniPath();
void Log(const char* fmt, ...);

// What turned the view last; the speeds for aiming are for controllers.
extern bool g_right_stick;        // the right stick is pushed now
extern bool g_mouse_look;         // it was the mouse

// ------------------------------------------------------------------- hooks
void* HookImport(HMODULE module, const char* dll, const char* function, void* replacement);
void* HookVtable(void* object, int index, void* replacement);
bool BytesMatch(uintptr_t address, const void* bytes, size_t size);
uintptr_t GameAddr(uintptr_t preferred_va);  // rebase a game.hpp address (ASLR)
extern uintptr_t g_image_base;               // actual base of SUDEKI.exe

// ---------------------------------------------------------------- features
bool CheckGameVersion();
bool CheckMenuCode();
bool CheckPadCode();
bool CheckQuitCode();
bool CheckShadowCode();
bool CheckTextImageCode();
bool CheckMainLoopCode();
bool CheckRecoveryCode();
bool CheckCameraCode();
bool CheckCameraSpringCode();
bool CheckCameraCollisionCode();
bool CheckCameraTiltCode();
bool CheckCameraTurnCode();
bool CheckAimCode();
bool CheckVoiceCode();
bool CheckUiCode();
void InstallDisplay();
void InstallVfs();
void LoadModPlugins();
void RunFrameCallbacks(struct IDirect3DDevice9* device);
void AddFrameCallback(SudekiFixFrameCallback cb, void* user);
void OnRenderWindow();
void LoadKeyMap(const std::wstring& ini);
void HookDirectInput(void* direct_input);
void InstallMenu();
void InstallTextImages();
std::wstring MenuTextFor(const std::wstring& id);  // translated text, see menu_text.hpp
std::vector<std::wstring> ModDirs();         // enabled mods, lowest priority first

// ------------------------------------------------------------------ util
std::wstring Widen(const char* s);
std::string Narrow(const std::wstring& s);
std::wstring Lower(std::wstring s);

}  // namespace sfx
