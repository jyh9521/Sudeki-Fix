// Offline check of the controller handling (src/padicons.cpp).
//   build\pad_test.exe <path to SUDEKI.exe>
// Maps the game's image as data, stands in for XInput and Direct3D, and reads
// the button pictures from the .baf archives next to SUDEKI.exe.
#include <cstdio>
#include <cstring>
#include <map>

#include "../src/game.hpp"
#include "../src/padicons.hpp"
#include "../src/quicksave.hpp"

#include <xinput.h>

namespace sfx {
void LoadKeyMap(const std::wstring&) {}  // the test does not link input.cpp
static int g_saves, g_loads;
static bool g_in_control = true;
bool PlayerInControl() { return g_in_control; }
void RequestQuick(Quick what) { ++(what == Quick::Save ? g_saves : g_loads); }
}
using namespace sfx;

static int g_failed = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

// ------------------------------------------------------------- stand-in XInput
static int g_slot = -1, g_reads, g_vibrated = -1;
static XINPUT_STATE g_state;
static DWORD WINAPI FakeGetState(DWORD slot, XINPUT_STATE* out) {
    ++g_reads;
    if (static_cast<int>(slot) != g_slot) return ERROR_DEVICE_NOT_CONNECTED;
    *out = g_state;
    return ERROR_SUCCESS;
}
static DWORD WINAPI FakeGetCapabilities(DWORD slot, DWORD, XINPUT_CAPABILITIES*) { return static_cast<int>(slot) == g_slot ? 0 : ERROR_DEVICE_NOT_CONNECTED; }
static DWORD WINAPI FakeSetState(DWORD slot, XINPUT_VIBRATION*) { g_vibrated = static_cast<int>(slot); return 0; }

static void** Import(uintptr_t va) { return reinterpret_cast<void**>(GameAddr(va)); }
static void Poke(void* at, const void* bytes, size_t n) {
    DWORD old;
    VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy(at, bytes, n);
}
static DWORD Read(XINPUT_STATE* s) { return reinterpret_cast<DWORD(WINAPI*)(DWORD, XINPUT_STATE*)>(*Import(0x69a268))(0, s); }

#pragma warning(disable : 4740)  // jumps out of inline assembly
// Runs the game's own call at 0x68d3ba, with a "ret" put after it.
static DWORD IconCheck() {
    XINPUT_STATE s;
    XINPUT_STATE* p = &s;
    const uintptr_t at = GameAddr(0x68d3ba);
    DWORD result;
    __asm {
        push done
        push p
        push 0
        jmp at
    done:
        mov result, eax
    }
    return result;
}

// ------------------------------------------------------------ stand-in Direct3D
struct FakeTexture {
    void** vtable;
    UINT pitch, rows;
    std::vector<BYTE> bits;
};
static void* g_texture_vt[32];
static void* g_device_vt[128];
static void** g_device = g_device_vt;
static std::vector<FakeTexture*> g_created;
static void* g_bound;
static HRESULT STDMETHODCALLTYPE FakeLock(FakeTexture* t, UINT, D3DLOCKED_RECT* r, const RECT*, DWORD) {
    r->Pitch = static_cast<INT>(t->pitch);
    r->pBits = t->bits.data();
    return D3D_OK;
}
static HRESULT STDMETHODCALLTYPE FakeUnlock(FakeTexture*, UINT) { return D3D_OK; }
static HRESULT STDMETHODCALLTYPE FakeCreate(void*, UINT w, UINT h, UINT, DWORD, D3DFORMAT f, D3DPOOL pool, FakeTexture** out, HANDLE*) {
    CHECK(pool == D3DPOOL_MANAGED);
    auto* t = new FakeTexture{g_texture_vt, f == D3DFMT_A8R8G8B8 ? w * 4 + 16 : f == D3DFMT_DXT1 ? w * 2 : w * 4, f == D3DFMT_A8R8G8B8 ? h : h / 4, {}};
    t->bits.resize(t->pitch * t->rows);
    g_created.push_back(*out = t);
    return D3D_OK;
}
static HRESULT STDMETHODCALLTYPE FakeSetTexture(void*, DWORD, void* t) { g_bound = t; return D3D_OK; }
static void* Bind(void* texture) {
    reinterpret_cast<HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*)>(g_device_vt[65])(&g_device, 0, texture);
    return g_bound;
}

struct Record {  // the game's texture record
    const void* key;
    void* d3d;
    BYTE a[0x18];
    uint32_t flags;
    BYTE b[0x0C];
    Record* next;
};

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP pad: pass the path of SUDEKI.exe\n");
        return 2;
    }
    g_cfg.log = 0;
    g_image_base = reinterpret_cast<uintptr_t>(image);
    g_game_dir = argv[1];
    g_game_dir.resize(g_game_dir.find_last_of(L"\\/") + 1);

    const std::vector<PadArt> art = LoadPadArt(g_game_dir);
    CHECK(art.size() == 23);
    const PadArt *button = nullptr, *shoulder = nullptr, *bar = nullptr;
    const uint32_t kButtonB = 0x15b87758, kShoulder = 0x91f9a418;
    for (const PadArt& a : art) {
        CHECK(a.width >= 32 && a.height >= 32 && !a.pixels.empty());
        if (a.hash == kButtonB) button = &a;
        if (a.hash == kShoulder) shoulder = &a;
        if (a.hash == 0x21d152eb) bar = &a;
    }
    CHECK(button && button->format == D3DFMT_A8R8G8B8 && button->pixels.size() == 32 * 32 * 4);
    CHECK(shoulder && shoulder->format == D3DFMT_DXT5 && shoulder->pixels.size() == 32 * 32);
    if (!button || !shoulder) return 1;
    // B is a red button with a white letter: more red than blue overall (BGRA).
    unsigned red = 0, blue = 0;
    for (size_t i = 0; i < button->pixels.size(); i += 4) {
        if (button->pixels[i + 3] < 128) continue;
        blue += button->pixels[i];
        red += button->pixels[i + 2];
    }
    CHECK(red > blue * 5 / 4);
    // The quit screen's bar is made from the keyboard one: B at the right.
    CHECK(bar && bar->width == 512 && bar->height == 64 && bar->pixels.size() == 512 * 64 * 4);
    if (!bar) return 1;
    for (int y = 10; y < 22; ++y) {
        for (int x = 10; x < 22; ++x) {
            if (button->pixels[(y * 32 + x) * 4 + 3] == 255) CHECK(!memcmp(&bar->pixels[((25 + y) * 512 + 418 + x) * 4], &button->pixels[(y * 32 + x) * 4], 4));
        }
    }
    if (argc > 2) {  // raw BGRA, to look at
        FILE* f = nullptr;
        if (!_wfopen_s(&f, argv[2], L"wb")) {
            fwrite(bar->pixels.data(), 1, bar->pixels.size(), f);
            fclose(f);
        }
    }

    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    g_fix_dir = std::wstring(temp) + L"sudekifix_pad_test_";
    const std::wstring ini = IniPath();
    DeleteFileW(ini.c_str());
    void* fakes[3] = {reinterpret_cast<void*>(&FakeGetCapabilities), reinterpret_cast<void*>(&FakeGetState), reinterpret_cast<void*>(&FakeSetState)};
    Poke(Import(0x69a264), fakes, sizeof(fakes));
    InstallPad(image);
    CHECK(*Import(0x69a268) != fakes[1]);
    Poke(reinterpret_cast<void*>(GameAddr(0x68d3c0)), "\xC3", 1);

    // No controller: the game sees an untouched one and loads keyboard icons.
    XINPUT_STATE s;
    CHECK(Read(&s) == ERROR_SUCCESS && !s.Gamepad.wButtons && !PadInUse());
    const DWORD idle_packet = s.dwPacketNumber;
    const int reads = g_reads;
    for (int i = 0; i < 50; ++i) Read(&s);
    CHECK(g_reads == reads && s.dwPacketNumber == idle_packet);            // empty slots are not polled each frame
    CHECK(IconCheck() == ERROR_DEVICE_NOT_CONNECTED);

    // Plugged in later, in another slot.
    g_slot = 2;
    g_state.dwPacketNumber = 7;
    Sleep(2100);
    CHECK(Read(&s) == ERROR_SUCCESS && s.dwPacketNumber != idle_packet && PadInUse());
    CHECK(IconCheck() == ERROR_DEVICE_NOT_CONNECTED);                      // keyboard icons stay the base set
    XINPUT_VIBRATION v{};
    reinterpret_cast<DWORD(WINAPI*)(DWORD, XINPUT_VIBRATION*)>(*Import(0x69a26c))(0, &v);
    CHECK(g_vibrated == 2);
    NoteKeyboardInput();
    g_state.Gamepad.sThumbLX = 3000;                                       // a resting stick
    g_state.dwPacketNumber++;
    DWORD packet = s.dwPacketNumber;
    Read(&s);
    CHECK(!PadInUse() && s.dwPacketNumber != packet && s.Gamepad.sThumbLX == 3000);
    g_state.Gamepad.wButtons = XINPUT_GAMEPAD_A;
    g_state.dwPacketNumber++;
    Read(&s);
    CHECK(PadInUse() && s.Gamepad.wButtons == XINPUT_GAMEPAD_A);

    // Back with RB saves, with LB loads; the game sees neither button.
    auto buttons = [&](WORD b) {
        g_state.Gamepad.wButtons = b;
        g_state.dwPacketNumber++;
        Read(&s);
        return s.Gamepad.wButtons;
    };
    CHECK(buttons(XINPUT_GAMEPAD_BACK) == 0 && buttons(XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_RIGHT_SHOULDER) == 0 && g_saves == 1);
    CHECK(buttons(XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_RIGHT_SHOULDER) == 0 && buttons(XINPUT_GAMEPAD_RIGHT_SHOULDER) == 0 && buttons(0) == 0);
    CHECK(g_saves == 1 && g_loads == 0 && buttons(0) == 0);
    CHECK(buttons(XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_LEFT_SHOULDER) == 0 && g_loads == 1 && buttons(0) == 0);
    CHECK(buttons(XINPUT_GAMEPAD_LEFT_SHOULDER) == XINPUT_GAMEPAD_LEFT_SHOULDER && buttons(0) == 0);
    // Back alone reaches the game when it is let go, as one press.
    CHECK(buttons(XINPUT_GAMEPAD_BACK) == 0 && buttons(0) == XINPUT_GAMEPAD_BACK && buttons(0) == XINPUT_GAMEPAD_BACK);
    CHECK(buttons(0) == XINPUT_GAMEPAD_BACK && buttons(0) == 0 && g_saves == 1 && g_loads == 1);

    // Remapping: A and RT swapped, Y without a function.
    CHECK(CurrentPadMap().Empty());
    WritePrivateProfileStringW(L"PadMap", L"Y", L"none", ini.c_str());
    WritePrivateProfileStringW(L"PadMap", L"LS", L"nonsense", ini.c_str());
    LoadPadMap(ini);
    padmap::Map map = CurrentPadMap();
    CHECK(map.target[padmap::kY] == padmap::kNone && map.target[padmap::kLS] == padmap::kLS);
    map.Bind(padmap::kA, padmap::kRT);
    CHECK(map.PhysicalFor(padmap::kA) == padmap::kRT && map.PhysicalFor(padmap::kRT) == padmap::kA && map.PhysicalFor(padmap::kY) == padmap::kNone);
    CHECK(WritePadMap(ini, map));
    LoadPadMap(ini);
    CHECK(CurrentPadMap().target == map.target);
    CHECK(buttons(XINPUT_GAMEPAD_A) == 0 && s.Gamepad.bRightTrigger == 255);
    CHECK(buttons(XINPUT_GAMEPAD_Y | XINPUT_GAMEPAD_X) == XINPUT_GAMEPAD_X && s.Gamepad.bRightTrigger == 0);
    CHECK(buttons(0) == 0);
    g_state.Gamepad.bRightTrigger = 40;
    CHECK(buttons(0) == 0 && s.Gamepad.bRightTrigger == 0);
    g_state.Gamepad.bRightTrigger = 200;
    CHECK(buttons(0) == XINPUT_GAMEPAD_A && s.Gamepad.bRightTrigger == 0);
    g_in_control = false;                                                  // a menu opened with the button still down
    CHECK(buttons(0) == XINPUT_GAMEPAD_A);
    g_state.Gamepad.bRightTrigger = 0;
    CHECK(buttons(0) == 0 && buttons(XINPUT_GAMEPAD_A) == XINPUT_GAMEPAD_A && buttons(0) == 0 && buttons(XINPUT_GAMEPAD_Y) == XINPUT_GAMEPAD_Y);
    g_in_control = true;
    buttons(0);
    // The functions of Back and RB on other buttons still save.
    map.Reset();
    map.Bind(padmap::kBack, padmap::kLS);
    map.Bind(padmap::kRB, padmap::kB);
    UsePadMap(map);
    CHECK(buttons(XINPUT_GAMEPAD_LEFT_THUMB) == 0 && buttons(XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_B) == 0 && g_saves == 2);
    buttons(0);
    CHECK(buttons(XINPUT_GAMEPAD_BACK) == XINPUT_GAMEPAD_LEFT_THUMB);
    UsePadMap(padmap::Map());
    CHECK(WritePadMap(ini, padmap::Map()));
    LoadPadMap(ini);
    CHECK(CurrentPadMap().Empty());
    buttons(0);

    // Choosing a new button: the game sees nothing until it is let go.
    int chosen = 99;
    buttons(XINPUT_GAMEPAD_A);
    BeginPadCapture();
    CHECK(buttons(XINPUT_GAMEPAD_A) == 0 && !PadCaptureDone(&chosen) && buttons(0) == 0 && !PadCaptureDone(&chosen));
    CHECK(buttons(XINPUT_GAMEPAD_START) == 0 && !PadCaptureDone(&chosen));
    CHECK(buttons(0) == 0 && PadCaptureDone(&chosen) && chosen == padmap::kStart);
    CHECK(buttons(XINPUT_GAMEPAD_START) == XINPUT_GAMEPAD_START);
    BeginPadCapture();
    CancelPadCapture();
    buttons(0);
    CHECK(PadCaptureDone(&chosen) && chosen == padmap::kNone);
    DeleteFileW(ini.c_str());
    buttons(XINPUT_GAMEPAD_A);

    // Icons: by hash, by name, and an unrelated texture.
    for (auto& f : g_texture_vt) f = nullptr;
    g_texture_vt[19] = reinterpret_cast<void*>(&FakeLock);
    g_texture_vt[20] = reinterpret_cast<void*>(&FakeUnlock);
    g_device_vt[23] = reinterpret_cast<void*>(&FakeCreate);
    g_device_vt[65] = reinterpret_cast<void*>(&FakeSetTexture);
    int by_hash, by_name, other;
    Record r1{}, r2{}, r3{}, r4{};
    r1.key = reinterpret_cast<const void*>(static_cast<uintptr_t>(kShoulder));
    r1.d3d = &by_hash;
    r1.next = &r2;
    r2.key = "Sui_Button_B";
    r2.flags = 0x200;
    r2.d3d = &by_name;
    r2.next = &r4;
    r4.key = "SUI_BUTTON_X";                                               // known but not loaded
    r4.flags = 0x200;
    r3.key = reinterpret_cast<const void*>(static_cast<uintptr_t>(0x12345678));
    r3.d3d = &other;
    InitializeCriticalSection(reinterpret_cast<CRITICAL_SECTION*>(GameAddr(game::kTextureLock)));
    auto chains = reinterpret_cast<Record**>(GameAddr(game::kTextureChains));
    chains[3] = &r1;
    chains[31] = &r3;
    UpdatePadIcons(reinterpret_cast<IDirect3DDevice9*>(&g_device));
    CHECK(Bind(&other) == &other && Bind(nullptr) == nullptr && g_created.empty());
    CHECK(Bind(&by_name) != &by_name && g_created.size() == 1 && g_bound == g_created[0]);
    CHECK(g_created[0]->pitch == 144);
    for (UINT y = 0; y < 32; ++y) CHECK(!memcmp(&g_created[0]->bits[y * 144], &button->pixels[y * 128], 128));
    CHECK(Bind(&by_hash) != &by_hash && g_created.size() == 2 && g_created[1]->bits == shoulder->pixels);
    Bind(&by_name);
    CHECK(g_created.size() == 2);
    NoteKeyboardInput();
    CHECK(Bind(&by_name) == &by_name && Bind(&by_hash) == &by_hash);

    // A freed icon's address may be reused by another texture.
    chains[3] = nullptr;
    UpdatePadIcons(reinterpret_cast<IDirect3DDevice9*>(&g_device));
    Read(&s);
    CHECK(PadInUse() && Bind(&by_name) == &by_name);

    // Unplugged with a button held: the game sees it released.
    g_slot = -1;
    packet = s.dwPacketNumber;
    CHECK(Read(&s) == ERROR_SUCCESS && !s.Gamepad.wButtons && s.dwPacketNumber != packet && !PadInUse());

    if (g_failed) {
        printf("%d of %d checks failed\n", g_failed, g_checks);
        return 1;
    }
    printf("PASS pad (%d checks)\n", g_checks);
    return 0;
}
