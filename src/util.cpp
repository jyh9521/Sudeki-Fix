#include <cstdarg>
#include <cstdio>
#include <mutex>

#include "core.hpp"
#include "game.hpp"

namespace sfx {

Config g_cfg;
std::wstring g_game_dir;
std::wstring g_fix_dir;

std::wstring Widen(const char* s) {
    if (!s) return {};
    int n = MultiByteToWideChar(CP_ACP, 0, s, -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_ACP, 0, s, -1, w.data(), n);
    return w;
}

std::string Narrow(const std::wstring& s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring Lower(std::wstring s) {
    if (!s.empty()) CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
    return s;
}

// ------------------------------------------------------------------ logging
static std::mutex g_log_mutex;
static FILE* g_log = nullptr;

static void OpenLog() {
    std::wstring path = g_fix_dir + L"SudekiFix.log";
    g_log = _wfsopen(path.c_str(), L"w", _SH_DENYWR);
    if (!g_log) {
        wchar_t local[MAX_PATH];
        if (GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH)) {
            std::wstring dir = std::wstring(local) + L"\\SudekiFix";
            CreateDirectoryW(dir.c_str(), nullptr);
            g_log = _wfsopen((dir + L"\\SudekiFix.log").c_str(), L"w", _SH_DENYWR);
        }
    }
}

void Log(const char* fmt, ...) {
    if (!g_cfg.log) return;
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (!g_log) OpenLog();
    if (!g_log) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(g_log, "[%02u:%02u:%02u.%03u] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

// ------------------------------------------------------------------- config
static int ReadInt(const std::wstring& ini, const wchar_t* section, const wchar_t* key, int fallback) {
    return static_cast<int>(GetPrivateProfileIntW(section, key, fallback, ini.c_str()));
}

std::wstring IniPath() { return g_fix_dir + L"SudekiFix.ini"; }

Config ReadConfig(const std::wstring& ini) {
    const Config d;
    Config c;
    std::wstring mode(32, L'\0');
    mode.resize(GetPrivateProfileStringW(L"Display", L"Mode", L"borderless", mode.data(), 32, ini.c_str()));
    mode = Lower(mode);
    c.mode = mode == L"fullscreen" ? 0 : mode == L"windowed" ? 2 : 1;
    c.width = ReadInt(ini, L"Display", L"Width", d.width);
    c.height = ReadInt(ini, L"Display", L"Height", d.height);
    c.vsync = ReadInt(ini, L"Display", L"VSync", d.vsync);
    c.fps_limit = ReadInt(ini, L"Display", L"FPSLimit", d.fps_limit);
    c.anti_aliasing = ReadInt(ini, L"Graphics", L"AntiAliasing", d.anti_aliasing);
    c.super_sampling = ReadInt(ini, L"Graphics", L"SuperSampling", d.super_sampling);
    c.anisotropy = ReadInt(ini, L"Graphics", L"Anisotropy", d.anisotropy);
    c.shadow_size = ReadInt(ini, L"Graphics", L"ShadowResolution", d.shadow_size);
    c.brightness = ReadInt(ini, L"Graphics", L"Brightness", d.brightness);
    c.fov = ReadInt(ini, L"Camera", L"FOV", d.fov);
    c.camera_distance = ReadInt(ini, L"Camera", L"Distance", d.camera_distance);
    c.camera_collision = ReadInt(ini, L"Camera", L"Collision", d.camera_collision);
    c.vertical_look = ReadInt(ini, L"Camera", L"VerticalLook", d.vertical_look);
    c.vertical_invert = ReadInt(ini, L"Camera", L"VerticalInvert", d.vertical_invert);
    c.vertical_speed = ReadInt(ini, L"Camera", L"VerticalSpeed", d.vertical_speed);
    c.horizontal_speed = ReadInt(ini, L"Camera", L"HorizontalSpeed", d.horizontal_speed);
    c.aim_horizontal = ReadInt(ini, L"Camera", L"AimHorizontalSpeed", d.aim_horizontal);
    c.aim_vertical = ReadInt(ini, L"Camera", L"AimVerticalSpeed", d.aim_vertical);
    c.aim_smooth = ReadInt(ini, L"Camera", L"AimSmooth", d.aim_smooth);
    c.ui_proportions = ReadInt(ini, L"Interface", L"Proportions", d.ui_proportions);
    c.ui_size = ReadInt(ini, L"Interface", L"Size", d.ui_size);
    c.skip_intro = ReadInt(ini, L"Startup", L"SkipIntro", d.skip_intro);
    c.subtitles = ReadInt(ini, L"Subtitles", L"Size", d.subtitles);
    c.relax_audio_cap = ReadInt(ini, L"Audio", L"RelaxAudioCap", d.relax_audio_cap);
    c.fall_recovery = ReadInt(ini, L"Gameplay", L"FallRecovery", d.fall_recovery);
    c.mods = ReadInt(ini, L"Mods", L"Enable", d.mods);
    c.log = ReadInt(ini, L"Debug", L"Log", d.log);
    if (c.width < 0 || c.height < 0 || (c.width == 0) != (c.height == 0)) c.width = c.height = 0;
    return c;
}

// Writes only the values that differ from the file, so comments, layout and
// anything the user typed elsewhere stay as they are.
bool WriteConfig(const std::wstring& ini, const Config& c) {
    const Config old = ReadConfig(ini);
    bool ok = true;
    auto put = [&](const wchar_t* section, const wchar_t* key, const std::wstring& value) {
        ok = WritePrivateProfileStringW(section, key, value.c_str(), ini.c_str()) && ok;
    };
    auto put_int = [&](const wchar_t* section, const wchar_t* key, int before, int now) {
        if (before != now) put(section, key, std::to_wstring(now));
    };
    if (old.mode != c.mode) put(L"Display", L"Mode", c.mode == 0 ? L"fullscreen" : c.mode == 2 ? L"windowed" : L"borderless");
    put_int(L"Display", L"Width", old.width, c.width);
    put_int(L"Display", L"Height", old.height, c.height);
    put_int(L"Display", L"VSync", old.vsync, c.vsync);
    put_int(L"Display", L"FPSLimit", old.fps_limit, c.fps_limit);
    put_int(L"Graphics", L"AntiAliasing", old.anti_aliasing, c.anti_aliasing);
    put_int(L"Graphics", L"SuperSampling", old.super_sampling, c.super_sampling);
    put_int(L"Graphics", L"Anisotropy", old.anisotropy, c.anisotropy);
    put_int(L"Graphics", L"ShadowResolution", old.shadow_size, c.shadow_size);
    put_int(L"Graphics", L"Brightness", old.brightness, c.brightness);
    put_int(L"Camera", L"FOV", old.fov, c.fov);
    put_int(L"Camera", L"Distance", old.camera_distance, c.camera_distance);
    put_int(L"Camera", L"Collision", old.camera_collision, c.camera_collision);
    put_int(L"Camera", L"VerticalLook", old.vertical_look, c.vertical_look);
    put_int(L"Camera", L"VerticalInvert", old.vertical_invert, c.vertical_invert);
    put_int(L"Camera", L"VerticalSpeed", old.vertical_speed, c.vertical_speed);
    put_int(L"Camera", L"HorizontalSpeed", old.horizontal_speed, c.horizontal_speed);
    put_int(L"Camera", L"AimHorizontalSpeed", old.aim_horizontal, c.aim_horizontal);
    put_int(L"Camera", L"AimVerticalSpeed", old.aim_vertical, c.aim_vertical);
    put_int(L"Camera", L"AimSmooth", old.aim_smooth, c.aim_smooth);
    put_int(L"Interface", L"Proportions", old.ui_proportions, c.ui_proportions);
    put_int(L"Interface", L"Size", old.ui_size, c.ui_size);
    put_int(L"Startup", L"SkipIntro", old.skip_intro, c.skip_intro);
    put_int(L"Subtitles", L"Size", old.subtitles, c.subtitles);
    put_int(L"Audio", L"RelaxAudioCap", old.relax_audio_cap, c.relax_audio_cap);
    put_int(L"Gameplay", L"FallRecovery", old.fall_recovery, c.fall_recovery);
    put_int(L"Mods", L"Enable", old.mods, c.mods);
    return ok;
}

void LoadConfig() {
    const std::wstring ini = IniPath();
    g_cfg = ReadConfig(ini);
    Log("config: mode=%d size=%dx%d vsync=%d fps=%d aa=%d aniso=%d shadows=%d fov=%d distance=%d subtitles=%d relax_audio=%d mods=%d", g_cfg.mode,
        g_cfg.width, g_cfg.height, g_cfg.vsync, g_cfg.fps_limit, g_cfg.anti_aliasing, g_cfg.anisotropy, g_cfg.shadow_size,
        g_cfg.fov, g_cfg.camera_distance, g_cfg.subtitles, g_cfg.relax_audio_cap, g_cfg.mods);
    Log("config: supersampling=%d interface=%d/%d skip_intro=%d camera_collision=%d vertical_look=%d/%d/%d brightness=%d", g_cfg.super_sampling, g_cfg.ui_proportions, g_cfg.ui_size,
        g_cfg.skip_intro, g_cfg.camera_collision, g_cfg.vertical_look, g_cfg.vertical_invert, g_cfg.vertical_speed, g_cfg.brightness);
    Log("config: horizontal=%d aim=%d/%d smooth=%d fall_recovery=%d", g_cfg.horizontal_speed, g_cfg.aim_horizontal, g_cfg.aim_vertical, g_cfg.aim_smooth,
        g_cfg.fall_recovery);
    LoadKeyMap(ini);
}

// -------------------------------------------------------------------- hooks
bool BytesMatch(uintptr_t address, const void* bytes, size_t size) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return false;
    return memcmp(reinterpret_cast<void*>(address), bytes, size) == 0;
}

bool g_right_stick, g_mouse_look;

uintptr_t g_image_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));

uintptr_t GameAddr(uintptr_t preferred_va) { return preferred_va - game::kImageBase + g_image_base; }

static bool CheckSignature(const game::Signature& s) {
    unsigned char expect[sizeof(s.bytes)];
    memcpy(expect, s.bytes, sizeof(expect));
    if (s.reloc) {
        uint32_t imm;
        memcpy(&imm, expect + s.reloc, sizeof(imm));
        imm += static_cast<uint32_t>(g_image_base - game::kImageBase);
        memcpy(expect + s.reloc, &imm, sizeof(imm));
    }
    return BytesMatch(GameAddr(s.address), expect, s.size);
}

bool CheckGameVersion() {
    Log("SUDEKI.exe loaded at %08X (preferred %08X)", (unsigned)g_image_base, (unsigned)game::kImageBase);
    for (const auto& s : game::kSignatures) {
        if (CheckSignature(s)) continue;
        Log("unsupported SUDEKI.exe: signature mismatch at %08X; game patches disabled", (unsigned)s.address);
        return false;
    }
    return true;
}

template <size_t N>
static bool CheckFeature(const game::Signature (&signatures)[N], const char* consequence) {
    for (const auto& s : signatures) {
        if (CheckSignature(s)) continue;
        Log("signature mismatch at %08X; %s", (unsigned)s.address, consequence);
        return false;
    }
    return true;
}

bool CheckMenuCode() { return CheckFeature(game::kMenuSignatures, "settings pages disabled"); }
bool CheckPadCode() { return CheckFeature(game::kPadSignatures, "controller left to the game"); }
bool CheckQuitCode() { return CheckFeature(game::kQuitSignatures, "Alt+F4 left to the game"); }
bool CheckShadowCode() { return CheckFeature(game::kShadowSignatures, "shadows left to the game"); }
bool CheckTextImageCode() { return CheckFeature(game::kTextImageSignatures, "pictures in text left to the game"); }
bool CheckMainLoopCode() { return CheckFeature(game::kMainLoopSignatures, "camera and button settings without effect"); }
bool CheckRecoveryCode() { return CheckFeature(game::kRecoverySignatures, "falls out of the level left to the game"); }
bool CheckVoiceCode() { return CheckFeature(game::kVoiceSignatures, "no subtitles for voices"); }
bool CheckCameraSpringCode() { return CheckFeature(game::kCameraSpringSignatures, "camera springs left to the game"); }
bool CheckCameraCollisionCode() { return CheckFeature(game::kCameraCollisionSignatures, "camera may go into walls as in the original"); }
bool CheckCameraTiltCode() { return CheckFeature(game::kCameraTiltSignatures, "right stick and mouse zoom as in the original"); }
bool CheckCameraTurnCode() { return CheckFeature(game::kCameraTurnSignatures, "left and right speed left to the game"); }
bool CheckAimCode() { return CheckFeature(game::kAimSignatures, "aiming left to the game"); }
bool CheckUiCode() { return CheckFeature(game::kUiSignatures, "interface left to the game"); }
bool CheckCameraCode() { return CheckFeature(game::kCameraSignatures, "cameras left to the game"); }

static void WritePointer(void** slot, void* value) {
    DWORD old;
    VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old);
    *slot = value;
    VirtualProtect(slot, sizeof(void*), old, &old);
}

void* HookImport(HMODULE module, const char* dll, const char* function, void* replacement) {
    auto base = reinterpret_cast<BYTE*>(module);
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (auto imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name; ++imp) {
        if (_stricmp(reinterpret_cast<char*>(base + imp->Name), dll) != 0) continue;
        auto names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        auto slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            auto byname = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            if (strcmp(reinterpret_cast<char*>(byname->Name), function) != 0) continue;
            void** slot = reinterpret_cast<void**>(&slots->u1.Function);
            void* previous = *slot;
            WritePointer(slot, replacement);
            return previous;
        }
    }
    return nullptr;
}

void* HookVtable(void* object, int index, void* replacement) {
    void** vtable = *reinterpret_cast<void***>(object);
    void* previous = vtable[index];
    if (previous != replacement) WritePointer(&vtable[index], replacement);
    return previous;
}

}  // namespace sfx
