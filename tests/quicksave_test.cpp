// Offline check of quick save and quick load (src/quicksave.cpp).
//   build\quicksave_test.exe <path to SUDEKI.exe>
// Maps the game's image as data. The game's save, load and list routines are
// stand-ins working on a temporary folder; the conditions for saving run on
// the game's own code.
#include <climits>
#include <cstdio>
#include <cstring>

#include "../src/game.hpp"
#include "../src/quicksave.hpp"

namespace sfx {
void LoadKeyMap(const std::wstring&) {}
void UpdateCamera() {}
static std::wstring g_last_text;
std::wstring MenuTextFor(const std::wstring& id) { return id == L"Font" ? id : g_last_text = id; }
}
using namespace sfx;

static int g_failed = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

template <typename T>
static T& Game(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }
template <typename T>
static T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }
static void Writable(uintptr_t va, size_t n) {
    DWORD old;
    VirtualProtect(reinterpret_cast<void*>(GameAddr(va)), n, PAGE_EXECUTE_READWRITE, &old);
}
static void Jump(uintptr_t va, void* to) {
    Writable(va, 5);
    Game<BYTE>(va) = 0xE9;
    Game<int>(va + 1) = static_cast<int>(reinterpret_cast<uintptr_t>(to) - GameAddr(va) - 5);
}

// ------------------------------------------------------------------ stand-ins
static std::wstring g_saves;
static std::string g_saves_narrow;
static BYTE g_entries[8 * game::kSaveEntrySize];
static float g_saved_at[3];
static int g_save_error, g_saves_made, g_loaded = -1;

static void Put(const std::wstring& path, const char* text) {
    if (FILE* f = nullptr; !_wfopen_s(&f, path.c_str(), L"wb")) {
        fputs(text, f);
        fclose(f);
    }
}
static bool Exists(const wchar_t* name) { return GetFileAttributesW((g_saves + name).c_str()) != INVALID_FILE_ATTRIBUTES; }
static void MakeSlot(const std::wstring& name, const char* text) {
    CreateDirectoryW((g_saves + name).c_str(), nullptr);
    Put(g_saves + name + L"\\sudeki.fish", text);
    Put(g_saves + name + L"\\fluffy.bunny", "header");
}
// Like the game: the first free number.
static int __stdcall SaveStub(const wchar_t*) {
    ++g_saves_made;
    memcpy(g_saved_at, &Game<float>(game::kSpawnPosition), 12);
    wchar_t name[32];
    int n = 0;
    do swprintf_s(name, L"SAVESLOT%04d", n++); while (Exists(name));
    MakeSlot(name, std::string(static_cast<size_t>(g_saves_made), 'x').c_str());
    return g_save_error;
}
static void __cdecl ClearStub() { Game<int>(game::kSaveList) = 0; }
static void __cdecl ListStub(int index) {
    WIN32_FIND_DATAW d;
    WORD n = 0;
    memset(g_entries, 0, sizeof(g_entries));
    HANDLE find = FindFirstFileW((g_saves + L"SAVESLOT*").c_str(), &d);
    if (find != INVALID_HANDLE_VALUE) {
        do sprintf_s(reinterpret_cast<char*>(g_entries + n++ * game::kSaveEntrySize), 32, "%ls\\", d.cFileName); while (FindNextFileW(find, &d));
        FindClose(find);
    }
    Game<BYTE*>(game::kSaveList + 4) = g_entries;
    Game<WORD>(game::kSaveList + 12) = n;
    Game<int>(game::kSaveList) = 5;
    CHECK(index >= n);
}
static void __stdcall LoadStub(BYTE* page) {
    CHECK(At<int>(page, 0x460) != 3 && page[0x29] == 0);
    g_loaded = At<int>(page, 0xb8);
}
static const char* __fastcall PathStub(void*, void*, int id) { return id == 7 ? g_saves_narrow.c_str() : nullptr; }
static BOOL WINAPI PeekStub(LPMSG, HWND, UINT, UINT, UINT) { return 0x55; }

// One turn of the game's main loop, up to its first PeekMessageA.
#pragma warning(disable : 4740)  // jumps out of inline assembly
static int Frame() {
    void* peek = Game<void*>(0x69a1fc);
    const uintptr_t caller = GameAddr(0x68dbef);
    int result;
    __asm {
        push edi
        push after
        push 1
        push 0
        push 0
        push 0
        push 0
        mov edi, peek
        jmp call_it
    after:
        mov result, eax
        pop edi
        jmp done
    call_it:
        jmp caller
    done:
    }
    return result;
}
static void Frames(int n) { while (n--) Frame(); }

static BYTE g_ui[0x200], g_hud[0x200], g_quit[0x200], g_speed[0x40], g_world[0x100], g_players[0x200], g_leader[0x100], g_body[0x100],
    g_dialog[0x100], g_list[0x100], g_paths[0x20], g_state[0x100];

static void Request(Quick what) {
    Sleep(1050);  // two requests within a second count as one
    g_last_text.clear();
    RequestQuick(what);
}

// The message on a real device; argv[2] receives the picture as raw BGRA.
static void CheckMessage(const wchar_t* picture) {
    HWND wnd = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 1280, 720, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.BackBufferWidth = 1280;
    pp.BackBufferHeight = 720;
    pp.MultiSampleType = D3DMULTISAMPLE_4_SAMPLES;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    IDirect3DDevice9* dev = nullptr;
    if (!d3d || FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, wnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev))) {
        printf("SKIP quicksave: no Direct3D device for the message\n");
        return;
    }
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_CW);
    dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFF406080, 1, 0);
    DrawQuickMessage(dev);
    DWORD blend = 9, cull = 9;
    IDirect3DSurface9 *back = nullptr, *plain = nullptr, *copy = nullptr, *depth = nullptr;
    dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
    dev->GetRenderState(D3DRS_CULLMODE, &cull);
    dev->GetDepthStencilSurface(&depth);
    CHECK(blend == FALSE && cull == D3DCULL_CW && depth);
    dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
    dev->CreateRenderTarget(1280, 720, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &plain, nullptr);
    dev->CreateOffscreenPlainSurface(1280, 720, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr);
    dev->StretchRect(back, nullptr, plain, nullptr, D3DTEXF_NONE);
    dev->GetRenderTargetData(plain, copy);
    D3DLOCKED_RECT lock{};
    CHECK(SUCCEEDED(copy->LockRect(&lock, nullptr, D3DLOCK_READONLY)));
    int white = 0, dark = 0, other = 0;
    for (int y = 0; y < 720 && lock.pBits; ++y) {
        auto row = reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(lock.pBits) + y * lock.Pitch);
        for (int x = 0; x < 1280; ++x) {
            const DWORD c = row[x] & 0xFFFFFF;
            if (c == 0xFFFFFF) ++white;
            else if (c == 0) ++dark;
            if (c != 0x406080 && (y < 70 || y > 140 || x < 440 || x > 840)) ++other;
        }
    }
    CHECK(white > 100 && dark > 100 && other == 0);
    if (FILE* f = nullptr; picture && lock.pBits && !_wfopen_s(&f, picture, L"wb")) {
        for (int y = 0; y < 720; ++y) fwrite(static_cast<const BYTE*>(lock.pBits) + y * lock.Pitch, 1, 1280 * 4, f);
        fclose(f);
    }
}

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP quicksave: pass the path of SUDEKI.exe\n");
        return 2;
    }
    g_cfg.log = 0;
    g_image_base = reinterpret_cast<uintptr_t>(image);
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    g_fix_dir = std::wstring(temp) + L"sudekifix_quicksave_test\\";
    g_saves = g_fix_dir + L"Save\\";
    g_saves_narrow = Narrow(g_saves);
    CreateDirectoryW(g_fix_dir.c_str(), nullptr);
    DeleteFileW((g_fix_dir + L"quicksave.ini").c_str());
    CreateDirectoryW(g_saves.c_str(), nullptr);
    auto wipe = [] {
        for (int i = 0; i < 8; ++i) {
            const std::wstring slot = g_saves + L"SAVESLOT000" + std::to_wstring(i);
            DeleteFileW((slot + L"\\sudeki.fish").c_str());
            DeleteFileW((slot + L"\\fluffy.bunny").c_str());
            RemoveDirectoryW(slot.c_str());
        }
    };
    wipe();
    MakeSlot(L"SAVESLOT0000", "the player's");

    Writable(0x69a1fc, 4);
    Game<void*>(0x69a1fc) = reinterpret_cast<void*>(&PeekStub);
    CHECK(CheckQuickSaveCode());
    InstallQuickSave(image);
    CHECK(Game<void*>(0x69a1fc) != reinterpret_cast<void*>(&PeekStub));
    Writable(0x68dbf1, 1);
    Game<BYTE>(0x68dbf1) = 0xC3;
    Jump(game::kSaveGame, reinterpret_cast<void*>(&SaveStub));
    Jump(game::kLoadSelected, reinterpret_cast<void*>(&LoadStub));
    Jump(game::kLoadGameSave, reinterpret_cast<void*>(&ListStub));
    Jump(game::kSaveListClear, reinterpret_cast<void*>(&ClearStub));

    // Title screen: nothing exists yet.
    CHECK(Frame() == 0x55);
    Request(Quick::Save);
    Frames(3);
    CHECK(g_saves_made == 0 && g_last_text.empty());

    // A game in progress.
    static void* path_vt[5] = {nullptr, nullptr, nullptr, nullptr, reinterpret_cast<void*>(&PathStub)};
    static void** path_strings = path_vt;
    Game<void*>(game::kPathStrings) = &path_strings;
    At<int>(g_paths, 0x18) = 7;
    Game<void*>(game::kPaths) = g_paths;
    Game<void*>(game::kUi) = g_ui;
    Game<void*>(game::kIngameMenus) = g_hud;
    Game<void*>(game::kQuitScreen) = g_quit;
    Game<void*>(game::kGameSpeed) = g_speed;
    Game<void*>(game::kWorld) = g_world;
    Game<void*>(game::kPlayers) = g_players;
    Game<void*>(0x7c2f94) = g_dialog;
    At<void*>(g_world, 0xc) = g_world;
    At<int>(g_hud, 0xb8) = 1;
    At<int>(g_hud, 0x44) = 1;
    At<void*>(g_hud, 0x74) = g_list;
    At<int>(g_quit, 0x1cc) = 1;
    At<int>(g_players, 0xcc) = 1;
    At<void*>(g_players, 0x90) = g_leader;
    At<void*>(g_leader, 0x44) = g_body;
    At<void*>(g_leader, 0x90) = g_state;
    float* at = &At<float>(g_body, 0x18);
    at[0] = 10, at[1] = 20, at[2] = 30;
    float* spawn = &Game<float>(game::kSpawnPosition);
    spawn[0] = 1, spawn[1] = 2, spawn[2] = 3;

    Request(Quick::Load);
    Frames(1);
    CHECK(g_last_text == L"Quick.NoSave" && g_loaded == -1);

    Request(Quick::Save);
    RequestQuick(Quick::Save);
    Frames(10);
    CHECK(g_saves_made == 1 && g_last_text == L"Quick.Saved" && Exists(L"SAVESLOT0001"));
    CHECK(g_saved_at[0] == 10 && g_saved_at[1] == 20 && g_saved_at[2] == 30);
    CHECK(spawn[0] == 1 && spawn[1] == 2 && spawn[2] == 3);

    Request(Quick::Load);
    Frames(3);
    CHECK(g_loaded == 1);

    // The next one replaces it, and nothing else.
    Request(Quick::Save);
    Frames(10);
    CHECK(g_saves_made == 2 && Exists(L"SAVESLOT0000") && !Exists(L"SAVESLOT0001") && Exists(L"SAVESLOT0002"));
    // The player saved over the quick slot: theirs now.
    MakeSlot(L"SAVESLOT0002", "a normal save");
    Request(Quick::Load);
    g_loaded = -1;
    Frames(3);
    CHECK(g_loaded == -1 && g_last_text == L"Quick.NoSave");
    Request(Quick::Save);
    Frames(10);
    CHECK(Exists(L"SAVESLOT0000") && Exists(L"SAVESLOT0001") && Exists(L"SAVESLOT0002"));
    // A failed save leaves the last good one.
    g_save_error = 0x27;
    Request(Quick::Save);
    Frames(10);
    CHECK(g_last_text == L"Quick.Failed" && Exists(L"SAVESLOT0001") && !Exists(L"SAVESLOT0003") && spawn[0] == 1);
    g_save_error = 0;
    Request(Quick::Load);
    Frames(3);
    CHECK(g_loaded == 1);

    // Where saving is refused.
    const int made = g_saves_made;
    auto refused = [&](const wchar_t* why) {
        Request(Quick::Save);
        Frames(10);
        return g_saves_made == made && g_last_text == why;
    };
    At<BYTE>(g_players, 0xd4) = 1;
    CHECK(refused(L"Quick.Combat"));
    At<BYTE>(g_players, 0xd4) = 0;
    g_speed[0x28] = 1;
    CHECK(refused(L"Quick.NotNow"));
    g_speed[0x28] = 0;
    At<int>(g_dialog, 0x4c) = 1;                                           // a conversation, found by the game's own check
    CHECK(refused(L"Quick.NotNow"));
    At<int>(g_dialog, 0x4c) = 0;
    At<int>(g_hud, 0x44) = 0;
    CHECK(refused(L"Quick.NotNow"));
    At<int>(g_hud, 0x44) = 1;
    Request(Quick::Save);
    for (int i = 0; i < 20; ++i) {                                         // falling
        at[1] -= 1;
        Frame();
    }
    CHECK(g_saves_made == made);
    Frames(6);                                                             // landed
    CHECK(g_last_text == L"Quick.Saved");
    CHECK(g_saves_made == made + 1 && g_saved_at[1] == 0);

    CheckMessage(argc > 2 ? argv[2] : nullptr);

    wipe();
    RemoveDirectoryW(g_saves.c_str());
    DeleteFileW((g_fix_dir + L"quicksave.ini").c_str());
    RemoveDirectoryW(g_fix_dir.c_str());
    if (g_failed) {
        printf("%d of %d checks failed\n", g_failed, g_checks);
        return 1;
    }
    printf("PASS quicksave (%d checks)\n", g_checks);
    return 0;
}
