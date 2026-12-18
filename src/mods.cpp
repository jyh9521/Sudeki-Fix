// Mod folders: SudekiFix\mods\<name>\ mirror the game folder. Files found
// there replace the game's own files when the game opens them for reading
// (the game's static CRT opens every file through CreateFileA), so a mod
// never has to overwrite an original file. A mod may also carry a plugin
// DLL that receives the SudekiFix API.
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <mutex>

#include "core.hpp"

namespace sfx {
namespace {

struct Mod {
    std::wstring name;
    std::wstring dir;  // trailing backslash
    std::wstring ini;
    int priority = 0;
    std::wstring plugin;
};

std::vector<Mod> g_mods;
std::map<std::wstring, std::wstring> g_files;  // lower relative path -> full path
std::wstring g_game_lower;

using CreateFileA_t = HANDLE(WINAPI*)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using GetFileAttributesExA_t = BOOL(WINAPI*)(LPCSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
CreateFileA_t o_CreateFileA;
GetFileAttributesExA_t o_GetFileAttributesExA;

void IndexDir(const std::wstring& root, const std::wstring& rel, const Mod& mod) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((root + rel + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        std::wstring r = rel + n;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            IndexDir(root, r + L"\\", mod);
        } else if (!rel.empty() || (Lower(n) != L"mod.ini" && Lower(n) != Lower(mod.plugin))) {
            g_files[Lower(r)] = root + r;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

void DiscoverMods() {
    std::wstring base = g_fix_dir + L"mods\\";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((base + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        Mod m;
        m.name = fd.cFileName;
        m.dir = base + m.name + L"\\";
        m.ini = m.dir + L"mod.ini";
        if (!GetPrivateProfileIntW(L"Mod", L"Enabled", 1, m.ini.c_str())) {
            Log("mod %s: disabled", Narrow(m.name).c_str());
            continue;
        }
        m.priority = static_cast<int>(GetPrivateProfileIntW(L"Mod", L"Priority", 0, m.ini.c_str()));
        wchar_t plugin[MAX_PATH] = {};
        GetPrivateProfileStringW(L"Mod", L"Plugin", L"", plugin, MAX_PATH, m.ini.c_str());
        m.plugin = plugin;
        g_mods.push_back(m);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    // lower priority first, so higher priority overwrites the index
    std::sort(g_mods.begin(), g_mods.end(), [](const Mod& a, const Mod& b) {
        return a.priority != b.priority ? a.priority < b.priority : Lower(a.name) < Lower(b.name);
    });
    for (const Mod& m : g_mods) {
        size_t before = g_files.size();
        IndexDir(m.dir, L"", m);
        Log("mod %s (priority %d): %u new paths", Narrow(m.name).c_str(), m.priority, (unsigned)(g_files.size() - before));
    }
}

// Map a path the game opens to a mod file, or return empty.
std::wstring Resolve(LPCSTR path) {
    if (!path || g_files.empty()) return {};
    char full[MAX_PATH * 2];
    DWORD n = GetFullPathNameA(path, sizeof(full), full, nullptr);
    if (!n || n >= sizeof(full)) return {};
    std::wstring w = Lower(Widen(full));
    std::replace(w.begin(), w.end(), L'/', L'\\');
    if (w.compare(0, g_game_lower.size(), g_game_lower) != 0) return {};
    auto it = g_files.find(w.substr(g_game_lower.size()));
    return it == g_files.end() ? std::wstring() : it->second;
}

HANDLE WINAPI My_CreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl) {
    if (!(access & (GENERIC_WRITE | FILE_WRITE_DATA | FILE_APPEND_DATA)) && disp == OPEN_EXISTING) {
        std::wstring alt = Resolve(path);
        if (!alt.empty()) {
            HANDLE h = CreateFileW(alt.c_str(), access, share, sa, disp, flags, tmpl);
            Log("open %s -> %s (%s)", path, Narrow(alt).c_str(), h == INVALID_HANDLE_VALUE ? "failed" : "ok");
            if (h != INVALID_HANDLE_VALUE) return h;
        }
    }
    return o_CreateFileA(path, access, share, sa, disp, flags, tmpl);
}

BOOL WINAPI My_GetFileAttributesExA(LPCSTR path, GET_FILEEX_INFO_LEVELS level, LPVOID info) {
    std::wstring alt = Resolve(path);
    if (!alt.empty()) return GetFileAttributesExW(alt.c_str(), level, info);
    return o_GetFileAttributesExA(path, level, info);
}

// ------------------------------------------------------------- plugin API
struct FrameCallback {
    SudekiFixFrameCallback fn;
    void* user;
};
std::vector<FrameCallback> g_frame_callbacks;
std::map<std::wstring, SudekiFixApi> g_apis;

void __cdecl ApiLog(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    Log("[plugin] %s", buf);
}

std::wstring IniFor(const SudekiFixApi* api) {
    return std::wstring(api->mod_dir) + L"mod.ini";
}

int __cdecl ApiGetInt(const SudekiFixApi* self, const char* key, int fallback) {
    if (!self || !key) return fallback;
    return static_cast<int>(GetPrivateProfileIntW(L"Settings", Widen(key).c_str(), fallback, IniFor(self).c_str()));
}

unsigned int __cdecl ApiGetString(const SudekiFixApi* self, const char* key, const char* fallback, char* out, unsigned int size) {
    if (!out || !size) return 0;
    std::string s = fallback ? fallback : "";
    if (self && key) {
        std::wstring w(1024, L'\0');
        w.resize(GetPrivateProfileStringW(L"Settings", Widen(key).c_str(), Widen(fallback).c_str(), w.data(), 1024, IniFor(self).c_str()));
        s = Narrow(w);
    }
    unsigned int len = static_cast<unsigned int>(std::min<size_t>(s.size(), size - 1));
    memcpy(out, s.data(), len);
    out[len] = 0;
    return len;
}

void __cdecl ApiAddFrameCallback(SudekiFixFrameCallback cb, void* user) { AddFrameCallback(cb, user); }

void* __cdecl ApiHookImport(const char* dll, const char* fn, void* replacement) {
    return HookImport(GetModuleHandleW(nullptr), dll, fn, replacement);
}

}  // namespace

std::vector<std::wstring> ModDirs() {
    std::vector<std::wstring> dirs;
    for (const Mod& m : g_mods) dirs.push_back(m.dir);
    return dirs;
}

void AddFrameCallback(SudekiFixFrameCallback cb, void* user) {
    if (cb) g_frame_callbacks.push_back({cb, user});
}

void RunFrameCallbacks(IDirect3DDevice9* device) {
    for (auto& c : g_frame_callbacks) c.fn(device, c.user);
}

void InstallVfs() {
    g_game_lower = Lower(g_game_dir);
    DiscoverMods();
    if (g_files.empty()) {
        Log("no mod files; file redirection off");
        return;
    }
    HMODULE exe = GetModuleHandleW(nullptr);
    o_CreateFileA = reinterpret_cast<CreateFileA_t>(HookImport(exe, "KERNEL32.dll", "CreateFileA", reinterpret_cast<void*>(&My_CreateFileA)));
    o_GetFileAttributesExA = reinterpret_cast<GetFileAttributesExA_t>(HookImport(exe, "KERNEL32.dll", "GetFileAttributesExA", reinterpret_cast<void*>(&My_GetFileAttributesExA)));
    if (!o_CreateFileA) o_CreateFileA = &CreateFileA;
    if (!o_GetFileAttributesExA) o_GetFileAttributesExA = &GetFileAttributesExA;
    Log("file redirection: %u files", (unsigned)g_files.size());
}

void LoadModPlugins() {
    for (const Mod& m : g_mods) {
        if (m.plugin.empty()) continue;
        std::wstring path = m.dir + m.plugin;
        HMODULE h = LoadLibraryW(path.c_str());
        if (!h) {
            Log("mod %s: cannot load %s (%lu)", Narrow(m.name).c_str(), Narrow(path).c_str(), GetLastError());
            continue;
        }
        auto init = reinterpret_cast<SudekiFixModInitFn>(GetProcAddress(h, "SudekiFixModInit"));
        if (!init) {
            Log("mod %s: plugin has no SudekiFixModInit", Narrow(m.name).c_str());
            FreeLibrary(h);
            continue;
        }
        SudekiFixApi& api = g_apis[m.dir];
        api.api_version = SUDEKIFIX_API_VERSION;
        api.struct_size = sizeof(SudekiFixApi);
        api.game_dir = g_game_dir.c_str();
        api.mod_dir = m.dir.c_str();
        api.log = &ApiLog;
        api.get_int = &ApiGetInt;
        api.get_string = &ApiGetString;
        api.add_frame_callback = &ApiAddFrameCallback;
        api.hook_import = &ApiHookImport;
        BOOL ok = init(&api);
        Log("mod %s: plugin %s", Narrow(m.name).c_str(), ok ? "initialised" : "declined");
        if (!ok) FreeLibrary(h);
    }
}

}  // namespace sfx
