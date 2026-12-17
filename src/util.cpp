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

void LoadConfig() {
    std::wstring ini = g_fix_dir + L"SudekiFix.ini";
    Config d;
    std::wstring mode(32, L'\0');
    mode.resize(GetPrivateProfileStringW(L"Display", L"Mode", L"borderless", mode.data(), 32, ini.c_str()));
    mode = Lower(mode);
    g_cfg.mode = mode == L"fullscreen" ? 0 : mode == L"windowed" ? 2 : 1;
    g_cfg.width = ReadInt(ini, L"Display", L"Width", d.width);
    g_cfg.height = ReadInt(ini, L"Display", L"Height", d.height);
    g_cfg.vsync = ReadInt(ini, L"Display", L"VSync", d.vsync);
    g_cfg.fps_limit = ReadInt(ini, L"Display", L"FPSLimit", d.fps_limit);
    g_cfg.anti_aliasing = ReadInt(ini, L"Graphics", L"AntiAliasing", d.anti_aliasing);
    g_cfg.anisotropy = ReadInt(ini, L"Graphics", L"Anisotropy", d.anisotropy);
    g_cfg.relax_audio_cap = ReadInt(ini, L"Audio", L"RelaxAudioCap", d.relax_audio_cap);
    g_cfg.mods = ReadInt(ini, L"Mods", L"Enable", d.mods);
    g_cfg.log = ReadInt(ini, L"Debug", L"Log", d.log);
    if (g_cfg.width < 0 || g_cfg.height < 0 || (g_cfg.width == 0) != (g_cfg.height == 0)) {
        g_cfg.width = g_cfg.height = 0;
    }
    Log("config: mode=%d size=%dx%d vsync=%d fps=%d aa=%d aniso=%d relax_audio=%d mods=%d", g_cfg.mode,
        g_cfg.width, g_cfg.height, g_cfg.vsync, g_cfg.fps_limit, g_cfg.anti_aliasing, g_cfg.anisotropy,
        g_cfg.relax_audio_cap, g_cfg.mods);
    LoadKeyMap(ini);
}

// -------------------------------------------------------------------- hooks
bool BytesMatch(uintptr_t address, const void* bytes, size_t size) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return false;
    return memcmp(reinterpret_cast<void*>(address), bytes, size) == 0;
}

uintptr_t GameAddr(uintptr_t preferred_va) {
    static const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    return preferred_va - game::kImageBase + base;
}

bool CheckGameVersion() {
    const uintptr_t delta = GameAddr(game::kImageBase) - game::kImageBase;
    Log("SUDEKI.exe loaded at %08X (preferred %08X)", (unsigned)GameAddr(game::kImageBase),
        (unsigned)game::kImageBase);
    for (const auto& s : game::kSignatures) {
        unsigned char expect[sizeof(s.bytes)];
        memcpy(expect, s.bytes, sizeof(expect));
        if (s.reloc) {
            uint32_t imm;
            memcpy(&imm, expect + s.reloc, sizeof(imm));
            imm += static_cast<uint32_t>(delta);
            memcpy(expect + s.reloc, &imm, sizeof(imm));
        }
        if (!BytesMatch(GameAddr(s.address), expect, s.size)) {
            Log("unsupported SUDEKI.exe: signature mismatch at %08X; game patches disabled", (unsigned)s.address);
            return false;
        }
    }
    return true;
}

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
