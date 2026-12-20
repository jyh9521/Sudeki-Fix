// Quick save and quick load.
//
// The game already stores everything a save needs wherever the player is:
// 0x4ff030 writes the party, quests, script variables and the state of every
// area to a new SAVESLOT folder, together with the position set by the last
// save point. Quick save puts the player's own position there for the call.
// Quick load runs the routine behind "Load Game" (0x484650) on that slot.
//
// Both run from the message pump at the top of the main loop, between two
// frames. The quick slot is a save like any other, also in the game's list.
// Which one it is stands in SudekiFix\quicksave.ini with the time and size of
// its file: a slot that changed since is the player's and is never replaced.
#include "quicksave.hpp"

#include <intrin.h>

#include <algorithm>
#include <cmath>
#include <set>

#include "camera.hpp"
#include "game.hpp"
#include "screentext.hpp"

namespace sfx {
namespace {

template <typename T>
T& At(void* object, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(object) + offset); }
template <typename T>
T& Global(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }

// ------------------------------------------------------------------- message
std::wstring g_message;
ULONGLONG g_message_until;

void Show(const wchar_t* id) {
    g_message = MenuTextFor(id);
    g_message_until = GetTickCount64() + 2500;
}

// ----------------------------------------------------------------- the player
struct Vec3 {
    float x, y, z;
};

void* Leader() {
    void* group = Global<void*>(game::kPlayers);
    return group && At<int>(group, 0xcc) > 0 ? At<void*>(group, 0x90) : nullptr;
}

Vec3* Position() {
    void* leader = Leader();
    void* body = leader ? At<void*>(leader, 0x44) : nullptr;
    return body ? &At<Vec3>(body, 0x18) : nullptr;
}

// In control of the character: no menu, conversation, cutscene or loading.
// The same conditions the game puts on opening its main menu (0x49cac9) and
// its quit screen.
bool Playing() {
    void* ui = Global<void*>(game::kUi);
    void* hud = Global<void*>(game::kIngameMenus);
    void* quit = Global<void*>(game::kQuitScreen);
    void* speed = Global<void*>(game::kGameSpeed);
    void* world = Global<void*>(game::kWorld);
    if (!ui || !hud || !quit || !speed || !world || !At<void*>(world, 0xc) || !Position()) return false;
    if (At<bool>(speed, 0x28)) return false;                                       // paused
    if (At<bool>(quit, 0x1c2) || At<int>(quit, 0x1cc) <= 0) return false;          // quit screen open, or disabled by a script
    if (At<bool>(ui, 0x60) || At<int>(ui, 0x1ac) > 0) return false;
    if (At<int>(hud, 0xb8) != 1 || At<int>(hud, 0x44) <= 0) return false;          // a menu open, or disabled by a script
    return reinterpret_cast<bool(__cdecl*)()>(GameAddr(game::kQuitScreenAllowed))();
}

bool InCombat() { return At<bool>(Global<void*>(game::kPlayers), 0xd4); }

// ---------------------------------------------------------------- save slots
struct Slot {
    std::wstring name;
    unsigned long long time = 0, size = 0;
};

std::wstring RecordPath() { return g_fix_dir + L"quicksave.ini"; }

// The folder the saves are in, with a trailing backslash.
std::wstring SaveDir() {
    const int id = At<int>(Global<void*>(game::kPaths), 0x18);
    if (id == -1) return {};
    void* strings = Global<void*>(game::kPathStrings);
    const char* dir = reinterpret_cast<const char*(__thiscall*)(void*, int)>((*static_cast<void***>(strings))[4])(strings, id);
    wchar_t wide[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, dir, -1, wide, MAX_PATH);
    return wide;
}

bool ReadSlot(const std::wstring& dir, Slot* slot) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (slot->name.empty() || !GetFileAttributesExW((dir + slot->name + L"\\sudeki.fish").c_str(), GetFileExInfoStandard, &d)) return false;
    slot->time = (static_cast<unsigned long long>(d.ftLastWriteTime.dwHighDateTime) << 32) | d.ftLastWriteTime.dwLowDateTime;
    slot->size = (static_cast<unsigned long long>(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
    return true;
}

std::set<std::wstring> SlotNames(const std::wstring& dir) {
    std::set<std::wstring> names;
    WIN32_FIND_DATAW d;
    HANDLE find = FindFirstFileW((dir + L"SAVESLOT*").c_str(), &d);
    if (find == INVALID_HANDLE_VALUE) return names;
    do {
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) names.insert(d.cFileName);
    } while (FindNextFileW(find, &d));
    FindClose(find);
    return names;
}

// The quick slot, empty when there is none or its files are not the ones
// written by the last quick save.
std::wstring QuickSlot(const std::wstring& dir) {
    wchar_t name[64], stamp[64];
    GetPrivateProfileStringW(L"QuickSave", L"Slot", L"", name, 64, RecordPath().c_str());
    GetPrivateProfileStringW(L"QuickSave", L"File", L"", stamp, 64, RecordPath().c_str());
    Slot slot;
    slot.name = name;
    if (_wcsnicmp(name, L"SAVESLOT", 8) != 0 || slot.name.find_first_of(L"\\/.") != std::wstring::npos || !ReadSlot(dir, &slot)) return {};
    return std::to_wstring(slot.time) + L"," + std::to_wstring(slot.size) == stamp ? slot.name : std::wstring();
}

bool Remember(const Slot& slot) {
    return WritePrivateProfileStringW(L"QuickSave", L"Slot", slot.name.c_str(), RecordPath().c_str()) &&
           WritePrivateProfileStringW(L"QuickSave", L"File", (std::to_wstring(slot.time) + L"," + std::to_wstring(slot.size)).c_str(), RecordPath().c_str());
}

void RemoveSlot(const std::wstring& dir, const std::wstring& name) {
    const std::wstring path = dir + name;
    DeleteFileW((path + L"\\sudeki.fish").c_str());
    DeleteFileW((path + L"\\fluffy.bunny").c_str());
    RemoveDirectoryW(path.c_str());
}

// The game's list of saves, read again from disk.
bool RefreshList() {
    reinterpret_cast<void(__cdecl*)()>(GameAddr(game::kSaveListClear))();
    if (Global<int>(game::kSaveList) != 0) return false;                             // still being read by the save menu
    Global<int>(game::kSaveList + 8) = -1;                                           // the save "continue" uses; found again
    reinterpret_cast<void(__cdecl*)(int)>(GameAddr(game::kLoadGameSave))(INT_MAX);  // reads the list; there is no such save to load
    return Global<int>(game::kSaveList) == 5;
}

int IndexOf(const std::wstring& name) {
    const BYTE* entries = Global<BYTE*>(game::kSaveList + 4);
    const int count = Global<WORD>(game::kSaveList + 12);
    const std::string folder = Narrow(name);
    for (int i = 0; entries && i < count; ++i) {
        const BYTE* entry = entries + i * game::kSaveEntrySize;
        const char* path = reinterpret_cast<const char*>(entry);
        if (!_strnicmp(path, folder.c_str(), folder.size()) && path[folder.size()] == '\\') return entry[0x2c4] ? -1 : i;  // set: damaged
    }
    return -1;
}

// ------------------------------------------------------------------- actions
bool Save() {
    const std::wstring dir = SaveDir();
    if (dir.empty() || !RefreshList()) return false;
    const std::wstring previous = QuickSlot(dir);
    const std::set<std::wstring> before = SlotNames(dir);

    Vec3& spawn = Global<Vec3>(game::kSpawnPosition);
    const Vec3 save_point = spawn;
    spawn = *Position();
    const int error = reinterpret_cast<int(__stdcall*)(const wchar_t*)>(GameAddr(game::kSaveGame))(L"Sudeki-Fix quick save");
    spawn = save_point;

    Slot slot;
    for (const std::wstring& name : SlotNames(dir)) {
        if (!before.count(name)) slot.name = name;
    }
    bool ok = false;
    if (!slot.name.empty()) {
        ok = !error && ReadSlot(dir, &slot) && Remember(slot);
        if (!ok) RemoveSlot(dir, slot.name);
        else if (!previous.empty()) RemoveSlot(dir, previous);
    }
    RefreshList();
    Log("quick save: %s, error %d", ok ? Narrow(slot.name).c_str() : "failed", error);
    return ok;
}

const wchar_t* Load() {
    const std::wstring dir = SaveDir();
    const std::wstring name = dir.empty() ? std::wstring() : QuickSlot(dir);
    if (name.empty()) return L"Quick.NoSave";
    const int index = RefreshList() ? IndexOf(name) : -1;
    if (index < 0) return L"Quick.NoSave";
    Log("quick load: %s", Narrow(name).c_str());
    // Stands in for the "Load Game" page: not opened from the title screen
    // (+0x460), not shown (+0x29), this save selected (+0xb8).
    alignas(8) static BYTE page[0x468];
    memset(page, 0, sizeof(page));
    At<int>(page, 0xb8) = index;
    reinterpret_cast<void(__stdcall*)(void*)>(GameAddr(game::kLoadSelected))(page);
    Log("quick load: done");
    return nullptr;
}

// --------------------------------------------------------------- main thread
Quick g_wanted;
ULONGLONG g_wanted_until, g_next_request;
float g_height;
int g_steady;      // frames without moving up or down
bool g_running;

// Saving in the middle of a jump or fall would put the player in the air.
void TrackHeight() {
    const Vec3* at = Position();
    g_steady = at && std::fabs(at->y - g_height) < 0.001f ? g_steady + 1 : 0;
    if (at) g_height = at->y;
}

void Step() {
    TrackHeight();
    if (g_wanted == Quick::None) return;
    if (!Playing()) {
        if (Position()) Show(g_wanted == Quick::Save ? L"Quick.NotNow" : L"Quick.NoLoadNow");
        g_wanted = Quick::None;
        return;
    }
    if (g_wanted == Quick::Load) {
        g_wanted = Quick::None;
        if (const wchar_t* problem = Load()) Show(problem);
    } else if (InCombat()) {
        g_wanted = Quick::None;
        Show(L"Quick.Combat");
    } else if (g_steady >= 5) {
        g_wanted = Quick::None;
        Show(Save() ? L"Quick.Saved" : L"Quick.Failed");
    } else if (GetTickCount64() > g_wanted_until) {
        g_wanted = Quick::None;
        Show(L"Quick.Moving");
    }
}

using PeekMessageA_t = BOOL(WINAPI*)(LPMSG, HWND, UINT, UINT, UINT);
PeekMessageA_t o_PeekMessageA;

BOOL WINAPI My_PeekMessageA(LPMSG message, HWND wnd, UINT first, UINT last, UINT remove) {
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) == GameAddr(game::kMainLoopPeek) && !g_running) {
        g_running = true;
        UpdateCamera();
        Step();
        g_running = false;
    }
    return o_PeekMessageA(message, wnd, first, last, remove);
}

ScreenText g_text;

}  // namespace

bool PlayerInControl() { return o_PeekMessageA && Playing(); }

// Called by the input hooks, possibly twice for one key press.
void RequestQuick(Quick what) {
    const ULONGLONG now = GetTickCount64();
    if (!o_PeekMessageA || g_running || now < g_next_request) return;
    g_next_request = now + 1000;
    g_wanted = what;
    g_wanted_until = now + 2000;
}

void DrawQuickMessage(IDirect3DDevice9* dev) {
    const ULONGLONG now = GetTickCount64();
    if (now >= g_message_until) g_message.clear();
    ScreenText::Style style;
    style.alpha = g_message.empty() ? 0 : static_cast<int>(std::min<ULONGLONG>(255, (g_message_until - now) / 2));
    g_text.Draw(dev, g_message, style);
}

void InstallQuickSave(HMODULE game) {
    if (!CheckQuickSaveCode()) return;
    o_PeekMessageA = reinterpret_cast<PeekMessageA_t>(HookImport(game, "USER32.dll", "PeekMessageA", reinterpret_cast<void*>(&My_PeekMessageA)));
    Log("quick save: F5 saves, F9 loads");
}

}  // namespace sfx
