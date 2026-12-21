// Mod folders: SudekiFix\mods\<name>\ mirror the game folder. Files found
// there replace the game's own files when the game opens them for reading
// (the game's static CRT opens every file through CreateFileA), so a mod
// never has to overwrite an original file. A mod may also carry a plugin
// DLL that receives the SudekiFix API.
//
// A folder named like an archive (mods\<name>\Fonts.baf\Strings.1.dat)
// holds single entries instead: when the game first opens the archive, the
// entries of all mods are put into a copy of it in SudekiFix\cache\ (only
// rebuilt when an input changes), and the game reads that copy. So several
// mods can change different entries of one archive.
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <mutex>

#include <memory>

#include "baf.hpp"
#include "core.hpp"
#include "modapi.hpp"
#include "pattern.hpp"
#include "screentext.hpp"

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

// ---------------------------------------------------------- entry overrides
struct EntryFile {
    std::wstring path, mod, name;
};
struct ArchivePlan {
    std::wstring rel;                                   // as found, e.g. Fonts.baf
    std::map<uint32_t, std::vector<EntryFile>> entries;  // providers, lowest priority first
    int state = 0;                                      // 0 not built, 1 built, -1 failed
    std::wstring cache;
};
std::map<std::wstring, ArchivePlan> g_archives;  // lower relative path of the archive
std::recursive_mutex g_archive_mutex;

// The game looks for a file in its mounts newest first: controller.baf (with
// a controller), Fonts.baf, SOLData.baf, then the loose folders (0x5ba330,
// 0x520860 inserts at the front). An entry put into Fonts.baf therefore
// hides the one in SOLData.baf, and copying the 800 MB SOLData.baf is not
// needed: its entries go into Fonts.baf.
std::wstring ArchiveFor(const std::wstring& lower_rel) {
    return lower_rel == L"soldata.baf" ? L"fonts.baf" : lower_rel;
}

bool IsArchiveName(const std::wstring& name) {
    const std::wstring n = Lower(name);
    return n.size() > 4 && n.compare(n.size() - 4, 4, L".baf") == 0;
}

void IndexArchiveDir(const std::wstring& dir, const std::wstring& rel, const Mod& mod) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    const std::wstring target = ArchiveFor(Lower(rel));
    ArchivePlan& plan = g_archives[target];
    if (plan.rel.empty()) plan.rel = target == Lower(rel) ? rel : L"Fonts.baf";
    unsigned n = 0;
    do {
        std::wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            Log("mod %s: folder %s\\%s ignored; entries are files directly in the archive folder", Narrow(mod.name).c_str(),
                Narrow(rel).c_str(), Narrow(name).c_str());
            continue;
        }
        uint32_t hash;
        if (!baf::EntryHash(name, &hash)) {
            Log("mod %s: %s\\%s ignored; entry names must be ASCII or #hash", Narrow(mod.name).c_str(), Narrow(rel).c_str(), Narrow(name).c_str());
            continue;
        }
        plan.entries[hash].push_back({dir + name, mod.name, name});
        ++n;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    Log("mod %s: %u entries for %s%s", Narrow(mod.name).c_str(), n, Narrow(rel).c_str(),
        target != Lower(rel) ? " (put into Fonts.baf, which the game searches first)" : "");
}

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
            if (IsArchiveName(n)) IndexArchiveDir(root + r + L"\\", r, mod);
            else IndexDir(root, r + L"\\", mod);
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

void ReportConflicts() {
    for (const auto& [key, plan] : g_archives) {
        for (const auto& [hash, files] : plan.entries) {
            if (files.size() < 2) continue;
            std::string list;
            for (const EntryFile& f : files) list += (list.empty() ? "" : ", ") + Narrow(f.mod) + "\\" + Narrow(f.name);
            Log("WARNING: entry %08X of %s comes from several mods (%s); using %s, the one with the highest priority",
                hash, Narrow(plan.rel).c_str(), list.c_str(), Narrow(files.back().mod).c_str());
        }
        auto whole = g_files.find(key);
        if (whole != g_files.end()) {
            Log("%s is replaced as a whole by %s; the entries of mods are put into that one", Narrow(plan.rel).c_str(),
                Narrow(whole->second).c_str());
        }
    }
}

bool ReadWholeFile(const std::wstring& path, std::vector<uint8_t>* out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(h, &size) && size.QuadPart < 0x40000000;
    if (ok) {
        out->resize(static_cast<size_t>(size.QuadPart));
        DWORD got = 0;
        ok = out->empty() || (ReadFile(h, out->data(), static_cast<DWORD>(out->size()), &got, nullptr) && got == out->size());
    }
    CloseHandle(h);
    return ok;
}

bool ReadAt(HANDLE h, uint64_t at, void* buf, DWORD size) {
    LARGE_INTEGER pos;
    pos.QuadPart = static_cast<LONGLONG>(at);
    DWORD got = 0;
    return SetFilePointerEx(h, pos, nullptr, FILE_BEGIN) && ReadFile(h, buf, size, &got, nullptr) && got == size;
}

// Size and time of a file, to tell whether the cache is still right.
std::wstring Stamp(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) return L"missing";
    wchar_t buf[64];
    swprintf_s(buf, L"%lu:%lu:%lu:%lu", a.nFileSizeHigh, a.nFileSizeLow, a.ftLastWriteTime.dwHighDateTime, a.ftLastWriteTime.dwLowDateTime);
    return buf;
}

std::wstring ReadSmallText(const std::wstring& path) {
    std::vector<uint8_t> b;
    if (!ReadWholeFile(path, &b) || b.size() % 2) return {};
    return std::wstring(reinterpret_cast<const wchar_t*>(b.data()), b.size() / 2);
}

bool WriteAll(HANDLE h, const void* data, size_t size) {
    DWORD put = 0;
    return WriteFile(h, data, static_cast<DWORD>(size), &put, nullptr) && put == size;
}

void MakeDirs(const std::wstring& path) {  // every folder above path
    for (size_t p = path.find(L'\\', 3); p != std::wstring::npos; p = path.find(L'\\', p + 1)) {
        CreateDirectoryW(path.substr(0, p).c_str(), nullptr);
    }
}

// SudekiFix\cache\, or %LOCALAPPDATA%\SudekiFix\cache\ when the game folder
// cannot be written (as the log does).
std::wstring CacheDir() {
    static std::wstring dir;
    if (!dir.empty()) return dir;
    dir = g_fix_dir + L"cache\\";
    MakeDirs(dir);
    const std::wstring probe = dir + L"write.test";
    HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        CloseHandle(h);
        return dir;
    }
    wchar_t local[MAX_PATH];
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH)) {
        dir = std::wstring(local) + L"\\SudekiFix\\cache\\";
        MakeDirs(dir);
        Log("cache: game folder not writable, using %s", Narrow(dir).c_str());
    }
    return dir;
}

// Builds SudekiFix\cache\<archive>: a copy of the archive the game would use,
// with the entries of the mods added at the end and a new index. Returns
// the copy, or empty when it cannot be made.
std::wstring BuildArchive(const std::wstring& key, ArchivePlan& plan) {
    auto whole = g_files.find(key);
    const std::wstring base = whole != g_files.end() ? whole->second : g_game_dir + plan.rel;
    const std::wstring cache = CacheDir() + plan.rel;
    std::wstring stamp = L"SudekiFix archive cache 1\n" + base + L"\n" + Stamp(base) + L"\n";
    for (const auto& [hash, files] : plan.entries) {
        wchar_t h[16];
        swprintf_s(h, L"%08X ", hash);
        stamp += h + files.back().path + L" " + Stamp(files.back().path) + L"\n";
    }
    if (ReadSmallText(cache + L".stamp") == stamp && GetFileAttributesW(cache.c_str()) != INVALID_FILE_ATTRIBUTES) {
        Log("%s: cached copy is up to date", Narrow(plan.rel).c_str());
        return cache;
    }
    const ULONGLONG t0 = GetTickCount64();
    std::vector<baf::Entry> entries;
    for (const auto& [hash, files] : plan.entries) {
        baf::Entry e{hash, {}};
        if (!ReadWholeFile(files.back().path, &e.data)) {
            Log("%s: cannot read %s; entry left out", Narrow(plan.rel).c_str(), Narrow(files.back().path).c_str());
            continue;
        }
        entries.push_back(std::move(e));
    }
    HANDLE in = CreateFileW(base.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (in == INVALID_HANDLE_VALUE) {
        Log("%s: cannot open %s (%lu)", Narrow(plan.rel).c_str(), Narrow(base).c_str(), GetLastError());
        return {};
    }
    LARGE_INTEGER size{};
    GetFileSizeEx(in, &size);
    baf::Archive archive;
    std::vector<uint8_t> tail(baf::kTail), index;
    uint32_t index_size = 0, count = 0;
    bool ok = static_cast<uint64_t>(size.QuadPart) >= baf::kTail && ReadAt(in, size.QuadPart - baf::kTail, tail.data(), baf::kTail) &&
              baf::ReadHeader(tail.data(), size.QuadPart, &archive, &index_size, &count);
    if (ok) {
        index.resize(index_size);
        ok = ReadAt(in, archive.index_start, index.data(), index_size) && baf::ReadIndex(index.data(), index_size, count, &archive);
    }
    CloseHandle(in);
    if (!ok) {
        Log("%s: %s is not an archive SudekiFix can read; entries of mods not used", Narrow(plan.rel).c_str(), Narrow(base).c_str());
        return {};
    }
    unsigned replaced = 0;
    std::vector<const baf::Entry*> list;
    for (const baf::Entry& e : entries) {
        list.push_back(&e);
        for (const baf::Record& r : archive.records) replaced += r.hash == e.hash;
    }
    uint32_t start = 0;
    std::vector<uint8_t> rest;
    if (!baf::Overlay(&archive, list, &start, &rest)) {
        Log("%s: archive would exceed 4 GB; entries of mods not used", Narrow(plan.rel).c_str());
        return {};
    }
    ULARGE_INTEGER free_bytes{};
    MakeDirs(cache);
    if (GetDiskFreeSpaceExW(CacheDir().c_str(), &free_bytes, nullptr, nullptr) &&
        free_bytes.QuadPart < static_cast<ULONGLONG>(start) + rest.size() + (64u << 20)) {
        Log("%s: not enough free disk space for the cached copy (%llu MB needed)", Narrow(plan.rel).c_str(),
            (static_cast<ULONGLONG>(start) + rest.size()) >> 20);
        return {};
    }
    const std::wstring temp = cache + L".tmp";
    DeleteFileW((cache + L".stamp").c_str());
    if (!CopyFileW(base.c_str(), temp.c_str(), FALSE)) {
        Log("%s: cannot copy %s to %s (%lu)", Narrow(plan.rel).c_str(), Narrow(base).c_str(), Narrow(temp).c_str(), GetLastError());
        return {};
    }
    SetFileAttributesW(temp.c_str(), FILE_ATTRIBUTE_NORMAL);
    HANDLE out = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    LARGE_INTEGER pos;
    pos.QuadPart = start;
    ok = out != INVALID_HANDLE_VALUE && SetFilePointerEx(out, pos, nullptr, FILE_BEGIN) && WriteAll(out, rest.data(), rest.size()) &&
         SetEndOfFile(out);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    ok = ok && MoveFileExW(temp.c_str(), cache.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!ok) {
        Log("%s: cannot write %s (%lu)", Narrow(plan.rel).c_str(), Narrow(cache).c_str(), GetLastError());
        DeleteFileW(temp.c_str());
        return {};
    }
    HANDLE s = CreateFileW((cache + L".stamp").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (s != INVALID_HANDLE_VALUE) {
        WriteAll(s, stamp.data(), stamp.size() * sizeof(wchar_t));
        CloseHandle(s);
    }
    Log("%s: cached copy built from %s with %u entries (%u replaced, %u new) in %llu ms", Narrow(plan.rel).c_str(), Narrow(base).c_str(),
        (unsigned)entries.size(), replaced, (unsigned)entries.size() - replaced, GetTickCount64() - t0);
    return cache;
}

// Map a path the game opens to a mod file, or return empty.
std::wstring Resolve(LPCSTR path) {
    if (!path || (g_files.empty() && g_archives.empty())) return {};
    char full[MAX_PATH * 2];
    DWORD n = GetFullPathNameA(path, sizeof(full), full, nullptr);
    if (!n || n >= sizeof(full)) return {};
    std::wstring w = Lower(Widen(full));
    std::replace(w.begin(), w.end(), L'/', L'\\');
    if (w.compare(0, g_game_lower.size(), g_game_lower) != 0) return {};
    const std::wstring rel = w.substr(g_game_lower.size());
    auto plan = g_archives.find(rel);
    if (plan != g_archives.end()) {
        // built once, when the game first asks; other threads wait for it
        std::lock_guard<std::recursive_mutex> lock(g_archive_mutex);
        if (plan->second.state == 0) {
            plan->second.cache = BuildArchive(rel, plan->second);
            plan->second.state = plan->second.cache.empty() ? -1 : 1;
        }
        if (plan->second.state == 1) return plan->second.cache;
    }
    auto it = g_files.find(rel);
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

// ----------------------------------------------------------------- version 2
void* __cdecl ApiGameAddress(unsigned int rva) { return reinterpret_cast<void*>(g_image_base + rva); }

void* __cdecl ApiFindPattern(const char* text, const void* after) {
    Pattern p;
    if (!ParsePattern(text, &p)) {
        Log("[plugin] find_pattern: cannot read the pattern \"%s\"", text ? text : "(null)");
        return nullptr;
    }
    auto base = reinterpret_cast<const uint8_t*>(g_image_base);
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    const uint8_t* from = after ? static_cast<const uint8_t*>(after) + 1 : base;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_READ)) continue;
        const uint8_t* begin = base + sec->VirtualAddress;
        const uint8_t* end = begin + std::max<DWORD>(sec->Misc.VirtualSize, sec->SizeOfRawData);
        if (from >= end) continue;
        if (const uint8_t* hit = FindPattern(p, std::max(begin, from), end)) return const_cast<uint8_t*>(hit);
    }
    return nullptr;
}

BOOL __cdecl ApiWriteMemory(void* address, const void* bytes, unsigned int size) {
    if (!address || !bytes || !size) return FALSE;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(address, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return FALSE;
    DWORD old;
    if (!VirtualProtect(address, size, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    memcpy(address, bytes, size);
    VirtualProtect(address, size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), address, size);
    return TRUE;
}

struct KeyCallback {
    SudekiFixKeyCallback fn;
    void* user;
};
std::vector<KeyCallback> g_key_callbacks;
bool g_keys_down[256];

void __cdecl ApiAddKeyCallback(SudekiFixKeyCallback cb, void* user) {
    if (cb) g_key_callbacks.push_back({cb, user});
}

// Polled once a frame; keys count only while the game window is in front.
void RunKeyCallbacks() {
    if (g_key_callbacks.empty()) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    const bool front = pid == GetCurrentProcessId();
    for (int key = 1; key < 255; ++key) {
        const bool down = front && GetAsyncKeyState(key) < 0;
        if (down == g_keys_down[key]) continue;
        g_keys_down[key] = down;
        for (auto& c : g_key_callbacks) c.fn(key, down ? 1 : 0, c.user);
    }
}

std::map<std::pair<std::wstring, int>, std::unique_ptr<ScreenText>> g_plugin_texts;

void __cdecl ApiDrawText(const SudekiFixApi* self, int slot, IDirect3DDevice9* device, const wchar_t* text, const SudekiFixTextStyle* style) {
    if (!self || !device) return;
    auto& t = g_plugin_texts[{self->mod_dir, slot}];
    if (!t) t = std::make_unique<ScreenText>();
    ScreenText::Style st;
    if (style && style->struct_size >= sizeof(SudekiFixTextStyle)) {
        st.size = style->size > 0 ? style->size : st.size;
        st.top = style->top;
        st.bottom = style->bottom;
        st.width = style->width > 0 ? style->width : st.width;
        st.alpha = std::clamp(style->alpha, 0, 255);
    }
    t->Draw(device, text ? text : L"", st);
}

BOOL __cdecl ApiAddOption(const SudekiFixApi* self, const SudekiFixOption* o) {
    if (!self || !o || o->struct_size < sizeof(SudekiFixOption) || !o->key || !*o->key || !o->name || o->step <= 0 || o->max < o->min) {
        Log("[plugin] add_option: option refused (missing key or name, or bad range)");
        return FALSE;
    }
    PluginOption p;
    p.ini = IniFor(self);
    p.key = Widen(o->key);
    p.name = o->name;
    p.info = o->info ? o->info : L"";
    p.min = o->min;
    p.max = o->max;
    p.step = o->step;
    p.default_value = std::clamp(o->default_value, o->min, o->max);
    if (o->labels) {
        for (int v = o->min; v <= o->max; v += o->step) p.labels.push_back(o->labels[(v - o->min) / o->step] ? o->labels[(v - o->min) / o->step] : L"");
    }
    p.changed = o->changed;
    p.user = o->user;
    PluginOptions().push_back(std::move(p));
    return TRUE;
}

BOOL __cdecl ApiSetInt(const SudekiFixApi* self, const char* key, int value) {
    if (!self || !key) return FALSE;
    return WritePrivateProfileStringW(L"Settings", Widen(key).c_str(), std::to_wstring(value).c_str(), IniFor(self).c_str());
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
    RunKeyCallbacks();
    for (auto& c : g_frame_callbacks) c.fn(device, c.user);
}

void InstallVfs() {
    g_game_lower = Lower(g_game_dir);
    DiscoverMods();
    ReportConflicts();
    if (g_files.empty() && g_archives.empty()) {
        Log("no mod files; file redirection off");
        return;
    }
    HMODULE exe = GetModuleHandleW(nullptr);
    o_CreateFileA = reinterpret_cast<CreateFileA_t>(HookImport(exe, "KERNEL32.dll", "CreateFileA", reinterpret_cast<void*>(&My_CreateFileA)));
    o_GetFileAttributesExA = reinterpret_cast<GetFileAttributesExA_t>(HookImport(exe, "KERNEL32.dll", "GetFileAttributesExA", reinterpret_cast<void*>(&My_GetFileAttributesExA)));
    if (!o_CreateFileA) o_CreateFileA = &CreateFileA;
    if (!o_GetFileAttributesExA) o_GetFileAttributesExA = &GetFileAttributesExA;
    Log("file redirection: %u files, entries for %u archives", (unsigned)g_files.size(), (unsigned)g_archives.size());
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
        api.game_base = g_image_base;
        api.game_address = &ApiGameAddress;
        api.find_pattern = &ApiFindPattern;
        api.write_memory = &ApiWriteMemory;
        api.add_key_callback = &ApiAddKeyCallback;
        api.draw_text = &ApiDrawText;
        api.add_option = &ApiAddOption;
        api.set_int = &ApiSetInt;
        const size_t options = PluginOptions().size(), frames = g_frame_callbacks.size(), keys = g_key_callbacks.size();
        BOOL ok = init(&api);
        Log("mod %s: plugin %s (API %d, revision %d)", Narrow(m.name).c_str(), ok ? "initialised" : "declined", SUDEKIFIX_API_VERSION,
            SUDEKIFIX_API_REVISION);
        if (!ok) {  // nothing may point into the unloaded DLL
            PluginOptions().resize(options);
            g_frame_callbacks.resize(frames);
            g_key_callbacks.resize(keys);
            FreeLibrary(h);
        }
    }
}

}  // namespace sfx
