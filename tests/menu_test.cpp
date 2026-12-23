// Offline check of the options menu pages (src/menu.cpp).
//   build\menu_test.exe <path to SUDEKI.exe>
// Maps the game's image as data (its entry point never runs and no window is
// created), builds a stand-in menu object and drives the hooked input handler
// together with the game's real list, text and refresh routines.
#define _CRT_SECURE_NO_WARNINGS
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>

#include "../src/game.hpp"
#include "../src/input.hpp"

// Parts of the DLL the test does not link.
#include "../src/modapi.hpp"
#include "../src/padicons.hpp"

namespace sfx {
bool g_active = true;
HMODULE g_self = nullptr;
std::vector<std::wstring> ModDirs() { return {}; }
static int g_keyboard_notes;
void NoteKeyboardInput() { ++g_keyboard_notes; }
static padmap::Map g_pad_map;
static int g_pad_press = -1;  // what the stand-in controller is pressing
static bool g_pad_capture;
padmap::Map CurrentPadMap() { return g_pad_map; }
void UsePadMap(const padmap::Map& map) { g_pad_map = map; }
bool WritePadMap(const std::wstring&, const padmap::Map&) { return true; }
void BeginPadCapture() { g_pad_capture = true; g_pad_press = -1; }
void CancelPadCapture() { g_pad_capture = false; }
bool PadCaptureDone(int* button) { return g_pad_press >= 0 && (*button = g_pad_press, g_pad_capture = false, true); }
}  // namespace sfx

using namespace sfx;

static int g_failed = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

template <typename T>
static T& At(void* base, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(base) + offset); }
template <typename T>
static T& Global(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }

// ------------------------------------------------------------- game image
static void Jump(uintptr_t va, void* to) {
    BYTE* p = reinterpret_cast<BYTE*>(GameAddr(va));
    DWORD old;
    VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
    p[0] = 0xE9;
    At<int32_t>(p, 1) = static_cast<int32_t>(reinterpret_cast<BYTE*>(to) - (p + 5));
    VirtualProtect(p, 5, old, &old);
}

static bool MapGame(const wchar_t* path) {
    HMODULE m = LoadLibraryExW(path, nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!m) return false;
    BYTE* base = reinterpret_cast<BYTE*>(m);
    g_image_base = reinterpret_cast<uintptr_t>(m);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; imp->Name; ++imp) {
        if (_stricmp(reinterpret_cast<char*>(base + imp->Name), "kernel32.dll")) continue;
        auto names = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        auto slots = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL32(names->u1.Ordinal)) continue;
            auto by_name = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            DWORD old;
            VirtualProtect(slots, 4, PAGE_READWRITE, &old);
            slots->u1.Function = reinterpret_cast<DWORD>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), reinterpret_cast<char*>(by_name->Name)));
            VirtualProtect(slots, 4, old, &old);
        }
    }
    return true;
}

// ---------------------------------------------------------------- stand-ins
static int g_applied;        // calls of the routine that applies the game's own values
static int g_played_up, g_played_down;
static __declspec(naked) void ApplyStub() { __asm { inc g_applied } __asm { ret } }
static void __cdecl SeeHelp();
static __declspec(naked) void StateStub() {
    __asm {
        mov [esi + 0x4c], edi
        cmp edi, 4
        jne done
        pushad
        call SeeHelp
        popad
    done:
        ret
    }
}
static void __fastcall Nothing(void*, void*) {}
static void __fastcall PlayAnim(void*, void*, int, DWORD anim) {
    if (anim == 10 || anim == 11) g_played_up = static_cast<int>(anim) - 10;
    if (anim == 20 || anim == 21) g_played_down = static_cast<int>(anim) - 20;
}
static void __fastcall UpdateStub(void*, void*, float) {}
static void __fastcall ActivateStub(void*, void*, int) {}
static void* __fastcall DestroyStub(void* self, void*, int) { return self; }

static void* g_element_vt[32];
static void* g_player_vt[32];
static void** g_player = g_player_vt;

static void InitElement(void* e) {
    At<void**>(e, 0) = g_element_vt;
    At<void*>(e, 0x34) = &g_player;
}

static std::wstring GameString(const void* s) {
    const bool inplace = (*static_cast<const uint32_t*>(s) & 0x80000000u) != 0;
    const BYTE* p = static_cast<const BYTE*>(s) + 4;
    return inplace ? reinterpret_cast<const wchar_t*>(p) : *reinterpret_cast<const wchar_t* const*>(p);
}

static std::vector<BYTE> g_menu(0x400), g_data(0x2000), g_idle(0x100), g_visible(64 * 16), g_marks(64 * 16), g_labels(64 * 16);
static BYTE g_up[0x40], g_down[0x40], g_sliders[9][0x80], g_slider_head[9][4];
static std::vector<BYTE> g_widgets(9 * 0x100);
static void* g_widget_ptrs[9];
static DWORD g_text_manager[5];

static const wchar_t* kNative[18] = {
    L"Music Volume", L"SFX Volume", L"Speech Volume", L"Text Speed", L"Damage Numbers", L"Nav Map", L"First-Person View",
    L"First-Person Y-Axis Auto-Targeting", L"Mouse sensitivity", L"i0", L"i1", L"i2", L"i3", L"i4", L"i5", L"i6",
    L"i7", L"A help text that is longer than twenty-eight characters"};

static void Assign(void* s, const wchar_t* text) {
    uintptr_t fn = GameAddr(game::kWideAssign);
    __asm {
        mov edi, s
        push text
        call fn
    }
}

static void BuildMenu() {
    void* menu = g_menu.data();
    BYTE* data = g_data.data();
    for (auto& f : g_element_vt) f = reinterpret_cast<void*>(&Nothing);
    for (auto& f : g_player_vt) f = reinterpret_cast<void*>(&PlayAnim);
    At<uintptr_t>(menu, 0) = GameAddr(game::kOptionsVtable);
    At<BYTE>(menu, 0x48) = 1;
    At<BYTE>(menu, 0x51) = 1;  // opened from the title screen: no game world needed
    At<int>(menu, 0x4c) = 3;
    At<void*>(menu, 0x58) = menu;
    At<void*>(menu, 0xa4) = data;
    for (int i = 0; i < 60; ++i) At<DWORD>(data, i * 0x64) = 0;  // filled below where used
    for (int i = 0; i < 18; ++i) {
        At<DWORD>(data, (10 + i) * 0x64) = 0x80000000;
        Assign(data + (10 + i) * 0x64, kNative[i]);
    }
    const wchar_t* values[] = {L"Off", L"On", L"Normal", L"Inverted", L"Slow", L"Fast"};
    for (int i = 0; i < 6; ++i) {
        At<DWORD>(data, (0x1d + i) * 0x64) = 0x80000000;
        Assign(data + (0x1d + i) * 0x64, values[i]);
    }
    const int types[9][2] = {{0, 0}, {0, 0}, {0, 0}, {1, 4}, {1, 0}, {1, 0}, {1, 2}, {1, 0}, {0, 0}};
    for (int i = 0; i < 9; ++i) {
        At<int>(menu, 0xcc + i * 8) = types[i][0];
        At<int>(menu, 0xd0 + i * 8) = types[i][1];
        if (types[i][0]) At<BYTE>(menu, 0x114 + i * 4) = i & 1;
        else At<float>(menu, 0x114 + i * 4) = 0.5f;
        InitElement(g_sliders[i]);
        At<void*>(menu, 0xa8 + i * 4) = g_sliders[i];
        InitElement(data + i * 0x40);
        InitElement(data + 0xf78 + i * 0x40);
        At<int>(data, 0xf78 + i * 0x40 + 0x28) = 100 + i;
        BYTE* w = &g_widgets[i * 0x100];
        At<short>(w, 4) = static_cast<short>(100 + i);
        At<DWORD>(w, 0x38) = 0x80000000;
        g_widget_ptrs[i] = w;
    }
    BYTE* list = data + 0x13f8;
    At<int>(list, 0x88) = -1;
    At<int>(list, 0xac) = -1;
    for (int i = 0; i < 9; ++i) {
        InitElement(&g_visible[i * 64]);
        InitElement(&g_labels[i * 64]);
        InitElement(&g_marks[i * 64]);
    }
    At<void*>(list, 0x8c) = g_visible.data();
    At<void*>(list, 0x90) = g_labels.data();
    At<void*>(list, 0x94) = g_marks.data();
    At<int>(list, 0x98) = 9;
    At<int>(list, 0x24) = 0;
    InitElement(g_up);
    InitElement(g_down);
    At<void*>(list, 0xc0) = g_up;
    At<void*>(list, 0xc4) = g_down;
    At<DWORD>(list, 0xec) = 10;
    At<DWORD>(list, 0xf0) = 11;
    At<DWORD>(list, 0xf4) = 20;
    At<DWORD>(list, 0xf8) = 21;
    g_text_manager[2] = 9;
    g_text_manager[4] = reinterpret_cast<DWORD>(g_widget_ptrs);
    Global<void*>(0x7c3034) = g_text_manager;
    Global<void*>(0x7c2f8c) = g_idle.data();
    Global<int>(game::kSoundMute) = 1;
    At<BYTE>(menu, 0x48) = 0;
    reinterpret_cast<void(__fastcall*)(void*, void*)>(reinterpret_cast<void**>(GameAddr(game::kOptionsVtable))[4])(menu, nullptr);
    reinterpret_cast<void(__stdcall*)(void*)>(GameAddr(game::kOptionsRefresh))(menu);
}
// What the game's build routine does with the list (0x51d90e).
static void __fastcall BuildStub(void* menu, void*) {
    At<BYTE>(menu, 0x48) = 1;
    reinterpret_cast<void(__stdcall*)(void*)>(GameAddr(game::kOptionsFillList))(menu);
    reinterpret_cast<void(__fastcall*)(void*, void*, int)>(GameAddr(game::kListSelect))(g_data.data() + 0x13f8, nullptr, 0);
}

static void** MenuVtable() { return reinterpret_cast<void**>(GameAddr(game::kOptionsVtable)); }
static void Press(int button) {
    reinterpret_cast<int(__fastcall*)(void*, void*, int, int, int)>(MenuVtable()[11])(g_menu.data(), nullptr, 5, button, 0);
}
static void Press(int button, int times) { while (times-- > 0) Press(button); }
static void Update() { reinterpret_cast<void(__fastcall*)(void*, void*, float)>(MenuVtable()[2])(g_menu.data(), nullptr, 0.016f); }
static int SelectedRow() { return At<int>(g_data.data(), 0x1480); }
static int FirstRow() { return At<int>(g_data.data(), 0x13f8 + 0x7c); }
static int Entries() { return At<int>(g_data.data(), 0x13f8 + 0xb4); }
static std::wstring RowName(int row) {
    void** items = At<void**>(g_data.data(), 0x13f8 + 0xbc);
    return GameString(static_cast<BYTE*>(items[row]) + 8);
}
// What the screen shows at this position, counted from the top.
static std::wstring Value(int slot) { return GameString(&g_widgets[slot * 0x100] + 0x38); }
static bool SliderShown(int slot) { return At<int>(g_sliders[slot], 0x1c) == 0; }
static bool TextShown(int slot) { return At<int>(g_data.data(), 0xf78 + slot * 0x40 + 0x1c) == 0; }
static int Highlight() {
    int found = -1;
    for (int i = 0; i < 9; ++i) if (At<int>(g_data.data(), i * 0x40 + 0x1c) == 0) found = found < 0 ? i : 99;
    return found;
}
static std::wstring g_help_name, g_help_info;
// The help window reads its texts by the selected row (0x51dea4).
static void __cdecl SeeHelp() {
    g_help_name = GameString(g_data.data() + (10 + SelectedRow()) * 0x64);
    g_help_info = GameString(g_data.data() + (19 + SelectedRow()) * 0x64);
}

// The game's ten entries, drawn correctly for the current scroll position,
// and its own stored texts, types and values unchanged.
static bool NativePageIntact() {
    static const int types[9] = {0, 0, 0, 1, 1, 1, 1, 1, 0};
    static const wchar_t* values[9] = {L"", L"", L"", L"Fast", L"Off", L"On", L"Normal", L"On", L""};
    for (int i = 0; i < 18; ++i) if (GameString(g_data.data() + (10 + i) * 0x64) != kNative[i]) return false;
    if (Entries() != 10 || RowName(9) != L"Sudeki-Fix Options") return false;
    const int first = FirstRow();
    if (first < 0 || first > 1 || Highlight() != SelectedRow() - first) return false;
    for (int i = 0; i < 9; ++i) {
        if (RowName(i) != kNative[i] || At<int>(g_menu.data(), 0xcc + i * 8) != types[i]) return false;
        if (types[i] ? At<BYTE>(g_menu.data(), 0x114 + i * 4) != (i & 1) : At<float>(g_menu.data(), 0x114 + i * 4) != 0.5f) return false;
        const int slot = i - first;
        if (slot < 0) continue;
        if (SliderShown(slot) != (types[i] == 0) || TextShown(slot) != (types[i] == 1)) return false;
        if (types[i] && Value(slot) != values[i]) return false;
    }
    return first == 0 || (Value(8) == L"Open" && !SliderShown(8) && TextShown(8));
}

// ------------------------------------------------------ stand-in DirectInput
static const GUID kKeyboard = {0x6F1D2B61, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
static BYTE g_held_keys[256];
static std::vector<DIDEVICEOBJECTDATA> g_events;
static void* g_device_vt[32];
static void* g_input_vt[32];
static void** g_device = g_device_vt;
static void** g_input = g_input_vt;
static HRESULT STDMETHODCALLTYPE FakeCreate(void*, REFGUID, void** out, void*) { *out = &g_device; return S_OK; }
static HRESULT STDMETHODCALLTYPE FakeState(void*, DWORD size, void* out) { memcpy(out, g_held_keys, size); return S_OK; }
static HRESULT STDMETHODCALLTYPE FakeData(void*, DWORD size, DIDEVICEOBJECTDATA* out, DWORD* n, DWORD) {
    DWORD count = 0;
    for (; count < *n && count < g_events.size(); ++count) memcpy(reinterpret_cast<BYTE*>(out) + count * size, &g_events[count], size);
    g_events.erase(g_events.begin(), g_events.begin() + count);
    *n = count;
    return S_OK;
}
static void ConnectInput() {
    g_input_vt[3] = reinterpret_cast<void*>(&FakeCreate);
    g_device_vt[9] = reinterpret_cast<void*>(&FakeState);
    g_device_vt[10] = reinterpret_cast<void*>(&FakeData);
    HookDirectInput(&g_input);
    void* device = nullptr;
    reinterpret_cast<HRESULT(STDMETHODCALLTYPE*)(void*, REFGUID, void**, void*)>(g_input_vt[3])(&g_input, kKeyboard, &device, nullptr);
}
// The view was turned with the mouse: only when it moves, and not while the
// right stick is pushed.
static void* g_mouse_vt[32];
static void** g_mouse_device = g_mouse_vt;
static LONG g_mouse[4];
static HRESULT STDMETHODCALLTYPE FakeMouse(void*, DWORD size, void* out) { memcpy(out, g_mouse, size); return S_OK; }
static HRESULT STDMETHODCALLTYPE FakeCreateMouse(void*, REFGUID, void** out, void*) { *out = &g_mouse_device; return S_OK; }
static void CheckMouseLook() {
    static const GUID mouse = {0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
    void* const keep = g_input_vt[3];
    g_input_vt[3] = reinterpret_cast<void*>(&FakeCreateMouse);
    g_mouse_vt[9] = reinterpret_cast<void*>(&FakeMouse);
    g_mouse_vt[10] = reinterpret_cast<void*>(&FakeData);
    HookDirectInput(&g_input);
    void* device = nullptr;
    reinterpret_cast<HRESULT(STDMETHODCALLTYPE*)(void*, REFGUID, void**, void*)>(g_input_vt[3])(&g_input, mouse, &device, nullptr);
    auto moved = [&](LONG x, LONG y, LONG wheel, bool stick) {
        g_mouse[0] = x, g_mouse[1] = y, g_mouse[2] = wheel;
        g_mouse_look = false;
        g_right_stick = stick;
        LONG seen[4];
        reinterpret_cast<HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*)>(g_mouse_vt[9])(&g_mouse_device, 16, seen);
        g_right_stick = false;
        return g_mouse_look && seen[0] == x && seen[1] == y;
    };
    CHECK(moved(1, 0, 0, false) && moved(0, -5, 0, false));
    CHECK(!moved(0, 0, 120, false) && !moved(0, 0, 0, false) && !moved(9, 9, 0, true));
    g_input_vt[3] = keep;
}
// What the game sees of the keyboard while these keys are held; one frame.
static std::vector<BYTE> Frame(std::vector<int> held) {
    memset(g_held_keys, 0, sizeof(g_held_keys));
    for (int k : held) g_held_keys[k] = 0x80;
    std::vector<BYTE> seen(256);
    reinterpret_cast<HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*)>(g_device_vt[9])(&g_device, 256, seen.data());
    Update();
    return seen;
}
static bool NoneDown(const std::vector<BYTE>& seen) {
    for (BYTE b : seen) if (b) return false;
    return true;
}
static std::vector<DWORD> Events(std::vector<std::pair<int, int>> in) {
    for (auto& e : in) { DIDEVICEOBJECTDATA d{}; d.dwOfs = e.first; d.dwData = e.second; g_events.push_back(d); }
    DIDEVICEOBJECTDATA out[16];
    DWORD n = 16;
    reinterpret_cast<HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*, DWORD*, DWORD)>(g_device_vt[10])(&g_device, sizeof(out[0]), out, &n, 0);
    std::vector<DWORD> seen;
    for (DWORD i = 0; i < n; ++i) seen.push_back(out[i].dwOfs);
    return seen;
}

static void Reopen() {
    At<int>(g_menu.data(), 0x4c) = 3;
    reinterpret_cast<void(__fastcall*)(void*, void*, int)>(GameAddr(game::kListSelect))(g_data.data() + 0x13f8, nullptr, 0);
    reinterpret_cast<void(__stdcall*)(void*)>(GameAddr(game::kOptionsRefresh))(g_menu.data());
}

enum { kAccept = 0, kBack = 1, kAccept2 = 2, kBack2 = 3, kUp = 6, kDown = 7, kLeft = 8, kRight = 9, kInfo = 10, kRestore = 11 };

static LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    printf("FAIL crash %08lX at game address %08X (eip %08lX, access %08lX)\n", e->ExceptionRecord->ExceptionCode,
           (unsigned)(e->ContextRecord->Eip - g_image_base + game::kImageBase), e->ContextRecord->Eip,
           static_cast<unsigned long>(e->ExceptionRecord->ExceptionInformation[1]));
    const DWORD* sp = reinterpret_cast<const DWORD*>(e->ContextRecord->Esp);
    for (int i = 0; i < 24; ++i) printf(" %08X", (unsigned)(sp[i] - g_image_base + game::kImageBase));
    printf("\nafter %d checks\n", g_checks);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 1);
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2 || !MapGame(argv[1])) {
        printf("SKIP menu: pass the path of SUDEKI.exe (error %lu)\n", GetLastError());
        return 2;
    }
    SetUnhandledExceptionFilter(&OnCrash);
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    g_fix_dir = std::wstring(temp) + L"sudekifix_menu_test\\";
    CreateDirectoryW(g_fix_dir.c_str(), nullptr);
    const std::wstring ini = IniPath();
    if (FILE* f = _wfopen(ini.c_str(), L"wb")) {
        fputs("; first comment\r\n[Display]\r\n; mode comment\r\nMode=borderless\r\nFPSLimit=60\r\n\r\n[KeyMap]\r\n; keys comment\r\nG=H\r\n", f);
        fclose(f);
    }
    g_cfg.log = 0;
    LoadConfig();
    ConnectInput();

    Jump(0x648e17, reinterpret_cast<void*>(&malloc));
    Jump(0x648ddd, reinterpret_cast<void*>(&free));
    Jump(0x64e600, reinterpret_cast<void*>(static_cast<void*(__cdecl*)(void*, const void*, size_t)>(&memcpy)));
    Jump(0x51ec40, reinterpret_cast<void*>(&ApplyStub));
    Jump(0x51e0c0, reinterpret_cast<void*>(&StateStub));
    DWORD old;
    VirtualProtect(MenuVtable(), 27 * 4, PAGE_READWRITE, &old);
    MenuVtable()[1] = reinterpret_cast<void*>(&DestroyStub);
    MenuVtable()[2] = reinterpret_cast<void*>(&UpdateStub);
    MenuVtable()[4] = reinterpret_cast<void*>(&BuildStub);
    MenuVtable()[19] = reinterpret_cast<void*>(&Nothing);
    MenuVtable()[6] = reinterpret_cast<void*>(&ActivateStub);
    void* input_before = MenuVtable()[11];
    CHECK(CheckGameVersion());
    InstallMenu();
    CHECK(MenuVtable()[11] != input_before);
    BuildMenu();

    // OPTIONS has a tenth entry and scrolls to it; the game's nine still work.
    CHECK(NativePageIntact() && SelectedRow() == 0 && FirstRow() == 0);
    CHECK(g_played_up == 0 && g_played_down == 1);
    Press(kDown, 8);
    CHECK(SelectedRow() == 8 && FirstRow() == 0 && NativePageIntact());
    Press(kDown);
    CHECK(SelectedRow() == 9 && FirstRow() == 1 && NativePageIntact());
    CHECK(g_played_up == 1 && g_played_down == 0);
    Press(kDown);
    CHECK(SelectedRow() == 9 && NativePageIntact());
    Press(kLeft);
    Press(kRight);
    CHECK(NativePageIntact());
    Press(kUp, 4);
    CHECK(SelectedRow() == 5 && FirstRow() == 1 && NativePageIntact());
    Press(kRight);                                                        // a game value, changed while scrolled
    CHECK(Value(4) == L"Off" && At<BYTE>(g_menu.data(), 0x114 + 5 * 4) == 0);
    Press(kRight);
    CHECK(NativePageIntact());
    Press(kUp, 5);
    CHECK(SelectedRow() == 0 && FirstRow() == 0 && NativePageIntact());
    Press(kDown, 9);
    Press(kInfo);
    CHECK(g_help_name == L"Sudeki-Fix Options" && g_help_info.size() > 20 && At<int>(g_menu.data(), 0x4c) == 4);
    At<int>(g_menu.data(), 0x4c) = 3;
    CHECK(NativePageIntact());

    // Confirming it opens the settings page.
    const int applied = g_applied;
    Press(kAccept);
    CHECK(At<int>(g_menu.data(), 0x4c) == 3 && g_applied == applied && SelectedRow() == 0 && Entries() == 27);
    CHECK(RowName(0) == L"Window Mode (restart)" && RowName(23) == L"Custom Keys" && RowName(24) == L"Custom Controller Buttons" && RowName(5) == L"Shadow Resolution");
    CHECK(Value(0) == L"Borderless" && Value(1) == L"Desktop" && Value(2) == L"4x" && Value(3) == L"Off" && Value(4) == L"16x");
    CHECK(Value(5) == L"4096" && Value(6) == L"100%" && Value(8) == L"60");
    for (int i = 0; i < 9; ++i) CHECK(!SliderShown(i) && TextShown(i));
    CHECK(g_played_up == 0 && g_played_down == 1 && Highlight() == 0);
    CHECK(Global<int>(game::kSoundMute) == 1);
    Press(kRight);
    CHECK(Value(0) == L"Windowed");
    Press(kRight);
    CHECK(Value(0) == L"Fullscreen");
    Press(kUp);
    CHECK(SelectedRow() == 0);
    Press(kDown, 3);
    Press(kRight, 4);
    CHECK(Value(3) == L"200%");
    Press(kDown, 2);
    Press(kRight);
    CHECK(Value(5) == L"Original");
    Press(kLeft);
    CHECK(Value(5) == L"4096");
    Press(kDown);
    Press(kRight, 3);
    CHECK(RowName(6) == L"Brightness" && Value(6) == L"130%" && g_cfg.brightness == 130);  // seen at once
    Press(kDown, 2);
    Press(kLeft);
    CHECK(Value(8) == L"30" && Highlight() == 8);
    Press(kInfo);
    CHECK(g_help_name == L"Frame Rate Limit" && SelectedRow() == 8);
    At<int>(g_menu.data(), 0x4c) = 3;
    Press(kRestore);
    CHECK(Value(8) == L"60" && Value(6) == L"100%" && g_cfg.brightness == 100 && Value(3) == L"Off" && Value(0) == L"Borderless" && At<int>(g_menu.data(), 0x4c) == 3);
    Press(kRight);
    CHECK(Value(8) == L"90");
    Press(kUp, 2);
    Press(kRight, 5);
    CHECK(Value(6) == L"150%");
    Press(kDown, 3);
    Press(kRight, 3);
    CHECK(Value(8) == L"75");
    Press(kDown);
    Press(kRight, 2);
    CHECK(Value(8) == L"1.50x");
    Press(kLeft, 3);
    CHECK(Value(8) == L"0.75x");
    CHECK(RowName(11) == L"Camera Collision" && RowName(12) == L"3rd Person Look Up/Down" && RowName(13) == L"3rd Person Turn Speed" && RowName(14) == L"3rd Person Up/Down Speed" && RowName(15) == L"Invert 3rd Person Up/Down");
    CHECK(RowName(16) == L"1st Person Turn Speed" && RowName(17) == L"1st Person Up/Down Speed" && RowName(18) == L"1st Person Smooth Aim");
    Press(kDown);
    CHECK(Value(8) == L"On");
    Press(kRight);
    CHECK(Value(8) == L"Off");
    Press(kDown);
    CHECK(Value(8) == L"On");
    Press(kRight);
    CHECK(Value(8) == L"Off");
    Press(kDown);
    CHECK(Value(8) == L"100%");
    Press(kLeft);
    CHECK(Value(8) == L"75%");
    Press(kDown);
    CHECK(Value(8) == L"100%");
    Press(kRight, 2);
    CHECK(Value(8) == L"150%");
    Press(kDown);
    CHECK(Value(8) == L"Off");
    Press(kRight);
    CHECK(Value(8) == L"On");
    Press(kDown);
    CHECK(Value(8) == L"100%");
    Press(kLeft, 6);
    CHECK(Value(8) == L"40%");
    Press(kDown);
    CHECK(Value(8) == L"100%");
    Press(kRight, 4);  // around the end
    CHECK(Value(8) == L"10%");
    Press(kDown);
    CHECK(Value(8) == L"Off");
    Press(kRight);
    CHECK(Value(8) == L"On");
    Press(kDown);
    CHECK(FirstRow() == 11 && Value(8) == L"Centred");
    Press(kRight);
    CHECK(Value(8) == L"Stretched");
    Press(kDown);
    CHECK(Value(8) == L"100%");
    Press(kLeft);
    CHECK(Value(8) == L"90%");
    Press(kDown);
    CHECK(FirstRow() == 13 && Value(8) == L"Medium");
    Press(kRight);
    CHECK(Value(8) == L"Large");
    Press(kRight);
    CHECK(Value(8) == L"Off");

    // Going back returns to OPTIONS, not out of it, and keeps the change.
    Press(kBack);
    CHECK(At<int>(g_menu.data(), 0x4c) == 3 && SelectedRow() == 9 && NativePageIntact());
    CHECK(ReadConfig(ini).fps_limit == 90 && g_cfg.fps_limit == 90);
    CHECK(ReadConfig(ini).fov == 75 && g_cfg.fov == 75 && ReadConfig(ini).camera_distance == 75 && g_cfg.camera_distance == 75);
    CHECK(ReadConfig(ini).camera_collision == 0 && g_cfg.camera_collision == 0 && ReadConfig(ini).vertical_look == 0 && g_cfg.vertical_look == 0);
    CHECK(ReadConfig(ini).vertical_speed == 150 && g_cfg.vertical_speed == 150);
    CHECK(ReadConfig(ini).horizontal_speed == 75 && g_cfg.horizontal_speed == 75);
    CHECK(ReadConfig(ini).aim_horizontal == 40 && g_cfg.aim_horizontal == 40 && ReadConfig(ini).aim_vertical == 10 && g_cfg.aim_vertical == 10);
    CHECK(ReadConfig(ini).aim_smooth == 1 && g_cfg.aim_smooth == 1);
    CHECK(ReadConfig(ini).vertical_invert == 1 && g_cfg.vertical_invert == 1);
    CHECK(ReadConfig(ini).brightness == 150 && g_cfg.brightness == 150);
    CHECK(ReadConfig(ini).subtitles == 0 && g_cfg.subtitles == 0);
    CHECK(ReadConfig(ini).ui_proportions == 0 && g_cfg.ui_proportions == 0 && ReadConfig(ini).ui_size == 90 && g_cfg.ui_size == 90);
    Press(kBack);
    CHECK(At<int>(g_menu.data(), 0x4c) == 13);

    // Reopened with the last entry still selected: drawn scrolled.
    At<int>(g_menu.data(), 0x4c) = 2;
    reinterpret_cast<void(__stdcall*)(void*)>(GameAddr(game::kOptionsRefresh))(g_menu.data());
    Update();
    CHECK(NativePageIntact() && FirstRow() == 1);
    At<int>(g_menu.data(), 0x4c) = 3;
    Update();

    // The key page is one scrolling list, opened from the settings page.
    Press(kAccept);
    Press(kDown, 23);
    Press(kRight);
    CHECK(Entries() == 27 && Value(8) == L"Custom");  // G=H is in the file
    Press(kAccept);
    CHECK(Entries() == 27 && SelectedRow() == 0 && RowName(0) == L"Move Forward" && RowName(26) == L"Quick Skill 5");
    CHECK(Value(0) == L"W" && Value(5) == L"SPACE" && Value(6) == L"MOUSE1");
    CHECK(g_played_up == 0 && g_played_down == 1);
    Press(kAccept);
    CHECK(Value(0) == L"Press a key");
    Press(kDown);
    CHECK(SelectedRow() == 0);
    const int kW = 0x11, kI = 0x17, kEsc = 0x01, kEnter = 0x1C, kP = 0x19;
    CHECK(NoneDown(Frame({kEnter})) && Value(0) == L"Press a key");        // still held from opening the capture
    Frame({});
    CHECK(NoneDown(Frame({kEnter})) && Value(0) == L"Press a key");        // reserved key
    Frame({});
    CHECK(NoneDown(Frame({kI})) && Value(0) == L"Press a key");
    CHECK(NoneDown(Frame({kI})));
    Frame({});
    CHECK(Value(0) == L"I");
    Press(kRight);
    Frame({});
    CHECK(NoneDown(Frame({kEsc})));                                        // Esc keeps the key
    Frame({});
    CHECK(Value(0) == L"I");
    Press(kAccept);
    Press(kBack);                                                          // a controller's B cancels
    CHECK(Value(0) == L"I" && Entries() == 27);
    Frame({});
    Press(kInfo);
    CHECK(g_help_name == L"Move Forward" && SelectedRow() == 0);
    At<int>(g_menu.data(), 0x4c) = 3;
    Press(kDown, 40);
    CHECK(SelectedRow() == 26 && FirstRow() == 18 && Highlight() == 8 && Value(8) == L"9" && Value(0) == L"1");
    CHECK(g_played_up == 1 && g_played_down == 0);
    Press(kUp, 10);
    CHECK(SelectedRow() == 16 && FirstRow() == 16 && Highlight() == 0 && Value(0) == L"P");
    Press(kAccept);
    Frame({});
    Frame({0x24});
    Frame({});
    CHECK(Value(0) == L"J");
    Press(kBack);
    CHECK(Entries() == 27 && SelectedRow() == 23 && Value(8) == L"Custom");
    Press(kAccept2);                                                       // any confirm on this row opens the keys
    CHECK(Entries() == 27);
    Press(kBack2);
    // The controller page.
    Press(kDown);
    CHECK(SelectedRow() == 24 && Value(8) == L"Default");
    Press(kRight);
    CHECK(Entries() == 27);
    Press(kAccept);
    CHECK(Entries() == 16 && SelectedRow() == 0 && RowName(0) == L"Normal Attack / Action" && RowName(15) == L"Quit Screen" && RowName(4) == L"First-Person View (hold)");
    CHECK(Value(0) == L"A" && Value(4) == L"LT" && Value(8) == L"D-Pad Up");
    Press(kAccept);
    CHECK(Value(0) == L"Press a button" && g_pad_capture);
    Press(kDown);
    CHECK(SelectedRow() == 0);
    Update();
    CHECK(Value(0) == L"Press a button");
    g_pad_press = padmap::kRT;
    Update();
    CHECK(Value(0) == L"RT" && Value(5) == L"A");
    Press(kAccept);
    Press(kBack);  // Esc of the keyboard
    CHECK(!g_pad_capture && Value(0) == L"RT" && Entries() == 16);
    Press(kBack);
    CHECK(Entries() == 27 && SelectedRow() == 24 && Value(8) == L"Custom" && Value(7) == L"Custom");
    Press(kBack);
    CHECK(g_pad_map.target[padmap::kRT] == padmap::kA && g_pad_map.target[padmap::kA] == padmap::kRT);
    Press(kAccept);
    Press(kDown, 24);
    Press(kAccept);
    Press(kRestore);
    CHECK(Value(0) == L"A");
    Press(kBack);
    Press(kBack);
    CHECK(g_pad_map.Empty());
    CHECK(SelectedRow() == 9 && NativePageIntact());
    CHECK(Frame({kI})[kW] == 0x80 && Frame({kI})[kI] == 0 && Frame({kW})[kI] == 0x80);
    CHECK(Frame({0x24})[kP] == 0x80 && Frame({0x22})[0x23] == 0x80);      // G=H from the file survived
    Frame({});
    CHECK(g_keyboard_notes > 0);
    // Several buffered events in one read arrive in order, remapped.
    CHECK((Events({{kI, 0x80}, {0x1E, 0x80}, {0x20, 0x80}, {kI, 0}}) == std::vector<DWORD>{0x11, 0x1E, 0x20, 0x11}));

    LoadConfig();
    CHECK(CurrentKeyMap().target[kI] == kW && CurrentKeyMap().target[kW] == kI && CurrentKeyMap().target[0x22] == 0x23);
    auto contents = [&] {
        std::string file;
        if (FILE* f = _wfopen(ini.c_str(), L"rb")) {
            char buf[4096];
            file.assign(buf, fread(buf, 1, sizeof(buf), f));
            fclose(f);
        }
        return file;
    };
    for (const char* comment : {"; first comment", "; mode comment", "; keys comment"}) CHECK(contents().find(comment) != std::string::npos);

    // Restoring the keys turns the remapping off.
    Press(kAccept);
    Press(kDown, 23);
    Press(kAccept);
    Press(kRestore);
    CHECK(Value(0) == L"W");
    Press(kBack);
    CHECK(Value(8) == L"Default");
    Press(kBack);
    CHECK(CurrentKeyMap().Empty() && Frame({kW})[kW] == 0x80 && contents().find("G=H") == std::string::npos);
    Frame({});

    // Closing the menu any other way puts the game's page back.
    Press(kAccept);
    Press(kDown, 23);
    Press(kAccept);
    Press(kDown, 12);
    reinterpret_cast<void(__fastcall*)(void*, void*, int)>(MenuVtable()[6])(g_menu.data(), nullptr, 0);
    CHECK(NativePageIntact() && SelectedRow() == 9);
    Press(kAccept);
    reinterpret_cast<void(__fastcall*)(void*, void*)>(MenuVtable()[19])(g_menu.data(), nullptr);
    CHECK(NativePageIntact());
    Reopen();
    CHECK(NativePageIntact() && FirstRow() == 0);
    Press(kAccept);                                                        // the game's own rows: save and leave
    CHECK(At<int>(g_menu.data(), 0x4c) == 10);

    // Options added by a plugin get a page of their own.
    {
        const std::wstring mod_ini = g_fix_dir + L"mod_test.ini";
        WritePrivateProfileStringW(L"Settings", L"Size", L"2", mod_ini.c_str());
        static int changed_value = -1, changed_calls = 0;
        PluginOption show;
        show.ini = mod_ini;
        show.key = L"Show";
        show.name = L"Clock";
        show.info = L"Shows a clock.";
        show.default_value = 1;
        show.labels = {L"Off", L"On"};
        show.changed = [](int v, void*) { changed_value = v, ++changed_calls; };
        PluginOption size = show;
        size.key = L"Size";
        size.name = L"Clock Size";
        size.min = 1;
        size.max = 9;
        size.step = 2;
        size.labels.clear();
        size.changed = nullptr;
        PluginOptions() = {show, size};
        Reopen();
        At<int>(g_menu.data(), 0x4c) = 3;
        Press(kDown, 9);
        Press(kAccept);
        CHECK(Entries() == 28 && RowName(27) == L"Mod Options");
        Press(kDown, 27);
        CHECK(SelectedRow() == 27 && Value(8) == L"Open");
        Press(kRight);
        CHECK(Entries() == 28);
        Press(kAccept);
        CHECK(Entries() == 2 && RowName(0) == L"Clock" && RowName(1) == L"Clock Size" && Value(0) == L"On" && Value(1) == L"1");
        Press(kInfo);
        CHECK(g_help_name == L"Clock" && g_help_info == L"Shows a clock.");
        At<int>(g_menu.data(), 0x4c) = 3;
        Press(kRight);
        CHECK(Value(0) == L"Off");
        Press(kDown);
        Press(kRight, 2);
        CHECK(Value(1) == L"5");
        Press(kLeft, 3);
        CHECK(Value(1) == L"9");                                           // wraps around
        Press(kBack);
        CHECK(Entries() == 28 && SelectedRow() == 27);
        Press(kBack);
        CHECK(SelectedRow() == 9 && NativePageIntact());
        CHECK(GetPrivateProfileIntW(L"Settings", L"Show", -1, mod_ini.c_str()) == 0 && GetPrivateProfileIntW(L"Settings", L"Size", -1, mod_ini.c_str()) == 9);
        CHECK(changed_calls == 1 && changed_value == 0);
        Press(kAccept);
        Press(kDown, 27);
        Press(kAccept);
        Press(kRestore);
        CHECK(Value(0) == L"On" && Value(1) == L"1");
        Press(kBack);
        Press(kBack);
        CHECK(GetPrivateProfileIntW(L"Settings", L"Show", -1, mod_ini.c_str()) == 1 && changed_calls == 2 && changed_value == 1);
        PluginOptions().clear();
        DeleteFileW(mod_ini.c_str());
    }

    CheckMouseLook();

    if (g_failed) {
        printf("%d of %d checks failed\n", g_failed, g_checks);
        return 1;
    }
    printf("PASS menu (%d checks)\n", g_checks);
    DeleteFileW(ini.c_str());
    RemoveDirectoryW(g_fix_dir.c_str());
    return 0;
}
