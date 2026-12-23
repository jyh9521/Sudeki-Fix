// Offline check of aiming in first person (src/aim.cpp).
//   build\aim_test.exe <path to SUDEKI.exe>
// Maps the game's image as data. The angles come from the game's own code for
// the stick (0x428b00) and for the two cameras (0x5a0260, 0x5a5290); the
// character, the camera and what is not about turning are made up.
#include <cmath>
#include <cstdio>
#include <vector>

#include "../src/aim.hpp"
#include "../src/game.hpp"

namespace sfx {
void LoadKeyMap(const std::wstring&) {}
}
using namespace sfx;

static int g_failed = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

template <typename T>
static T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }
template <typename T>
static T& Global(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }

static LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    printf("FAIL crash %08lX at game address %08X, access %08lX, after %d checks\n", e->ExceptionRecord->ExceptionCode,
           (unsigned)(e->ContextRecord->Eip - g_image_base + game::kImageBase),
           static_cast<unsigned long>(e->ExceptionRecord->ExceptionInformation[1]), g_checks);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 1);
    return 0;
}

static void Writable(uintptr_t va, size_t size) {
    DWORD old;
    VirtualProtect(reinterpret_cast<void*>(GameAddr(va)), size, PAGE_READWRITE, &old);
}
static void Jump(uintptr_t va, void* to) {
    BYTE* code = reinterpret_cast<BYTE*>(GameAddr(va));
    DWORD old;
    VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &old);
    code[0] = 0xE9;
    At<int>(code, 1) = static_cast<int>(static_cast<BYTE*>(to) - code - 5);
    FlushInstructionCache(GetCurrentProcess(), code, 5);
}
static bool Near(double a, double b) { return std::fabs(a - b) <= 1e-4 + 1e-3 * std::fabs(b); }

// ------------------------------------------------------------- stand-ins
static float g_turned;       // the angle the character got
static int g_turns;
static float g_way[3];
static void __fastcall FakeTurn(void* self, void*, void*) {
    ++g_turns;
    for (int i = 0; i < 3; ++i) g_way[i] = At<float>(self, 0x3c + i * 4), At<float>(self, 0x3c + i * 4) = 0;
    g_turned = g_way[0] == 0 && g_way[2] == 0 ? 0 : std::atan2(g_way[0], g_way[2]);
}
static void __fastcall FakeStand(void*, void*, float, float) {}
static BYTE g_auto_seen;
static float g_yaw_seen;
// Both give up the reference passed to them, like the originals.
static void __stdcall FakeDirection(void*, void* camera, void* data) {
    --At<uint32_t>(data, 4);
    g_auto_seen = Global<BYTE>(game::kAutoAimPitch);
    g_yaw_seen = At<float>(camera, 0x64);
}
static void __stdcall FakeView(void*, void* data, float) { --At<uint32_t>(data, 4); }
static float* WINAPI Normalize(float* out, const float* v) {
    const float length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int i = 0; i < 3; ++i) out[i] = length > 0 ? v[i] / length : 0;
    return out;
}
static float g_place[4];
static void* __fastcall EntityHandle(void*, void*, void** out) { return out[0] = out[1] = out[2] = nullptr, out; }
static void* __fastcall EntityPlace(void*) { return g_place; }

// --------------------------------------------------------------- the game
static BYTE g_pad[0x400], g_character[0x200], g_arbiter[0x100], g_turning[0x100], g_camera[0x200], g_node[0x100];
static BYTE g_data[0x200], g_flags[0xb00], g_entity[0x20];
static void* g_entity_table[0x20];
static BYTE g_record[0x20], g_set[0x48];
static float g_values[207];

static void Sense(float option) { Global<float>(game::kSensitivity) = option; }
static float Scale() { return 0.3f + 1.2f * Global<float>(game::kSensitivity); }

// One frame of turning left or right in combat, in radians.
static float Turn(float x, float y, float seconds) {
    At<float>(g_pad, 0x1b0) = x;
    At<float>(g_pad, 0x1b4) = y;
    reinterpret_cast<void(__stdcall*)(void*, float)>(GameAddr(0x428b00))(g_pad, seconds);
    BYTE time[0x20] = {};
    At<float>(time, 0xc) = seconds;
    void** table = reinterpret_cast<void**>(GameAddr(game::kTurnTable));
    g_turned = 99;
    reinterpret_cast<void(__thiscall*)(void*, void*)>(table[game::kTurnUpdate])(g_turning, time);
    return g_turned;
}
// One frame of a first-person camera with the stick at x, y; the angle it moved up or down.
static float g_sideways;
static float Look(int which, float x, float y, float seconds) {
    memset(g_data, 0, sizeof(g_data));
    At<uint32_t>(g_data, 4) = 2;
    At<float>(g_data, 0x74) = -10;
    At<float>(g_data, 0x78) = 10;
    const float yaw = x * Scale(), pitch = y * Scale();
    At<float>(g_camera, 0x64) = yaw;
    At<float>(g_camera, 0x6c) = pitch;
    memset(g_node, 0, sizeof(g_node));
    void** table = reinterpret_cast<void**>(GameAddr(game::kFirstPersonCameras[which]));
    reinterpret_cast<void(__thiscall*)(void*, void*, void*, float)>(table[3])(&table, g_camera, g_data, seconds);
    CHECK(At<float>(g_camera, 0x64) == yaw && At<float>(g_camera, 0x6c) == pitch);  // the input is as it was
    CHECK(At<uint32_t>(g_data, 4) == 1);
    g_sideways = At<float>(g_data, 0x58);
    return At<float>(g_data, 0x54);
}

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP aim: pass the path of SUDEKI.exe\n");
        return 2;
    }
    SetUnhandledExceptionFilter(&OnCrash);
    g_cfg = Config();
    g_cfg.log = 0;
    g_image_base = reinterpret_cast<uintptr_t>(image);
    for (uintptr_t va : {0x739000, 0x7c2000, 0x808000, 0x80f000}) Writable(va, 0x1000);
    Writable(0x69a2b0, 4);
    Global<void*>(0x69a2b0) = reinterpret_cast<void*>(&Normalize);

    // The game alone first, then the same with the patch and its defaults.
    Global<void*>(game::kPadControl) = g_pad;
    Global<void*>(0x808dd0) = g_flags;
    At<void*>(g_pad, 0x248) = g_character;
    At<void*>(g_character, 0x90) = g_arbiter;
    At<void*>(g_character, 0x8c) = g_turning;
    At<uint32_t>(g_arbiter, 0x50) = 0x400000;
    At<BYTE>(g_arbiter, 0x60) = 1;  // nothing to do for the left stick
    g_entity_table[4] = reinterpret_cast<void*>(&EntityPlace);
    g_entity_table[12] = reinterpret_cast<void*>(&EntityHandle);
    At<void*>(g_entity, 0) = g_entity_table;
    At<int>(g_entity, 4) = 1000000;
    At<void*>(g_camera, 0xb8) = g_entity;
    At<void*>(g_camera, 0x34) = g_node;
    At<void*>(g_camera, 0x38) = g_record;
    At<void*>(g_record, 8) = g_set;
    At<int>(g_record, 0x10) = 400000;
    for (int i = 0; i < 207; ++i) At<uint32_t>(g_set, 8 + i / 32 * 4) |= 1u << (i % 32), g_values[i] = 1;
    g_values[0x94] = g_values[0x95] = 2;
    g_values[0x96] = -45;
    g_values[0x97] = 50;
    At<float*>(g_set, 0x44) = g_values;
    Jump(0x4db070, reinterpret_cast<void*>(&FakeStand));

    struct Way { float x, y; };
    const std::vector<Way> ways = {{0.1f, 0}, {-0.4f, 0.1f}, {0.65f, -0.5f}, {0.7f, 0.3f}, {-1, -1}, {1, 0.2f}, {0.05f, 0.6f}};
    std::vector<float> before;
    auto all = [&](float seconds) {
        std::vector<float> r;
        for (float option : {0.0f, 0.4f, 1.0f}) {
            Sense(option);
            for (const Way& w : ways) {
                At<float>(g_turning, 0x3c) = 0;
                At<float>(g_pad, 0x1b0) = w.x, At<float>(g_pad, 0x1b4) = w.y;
                r.push_back(Turn(w.x, w.y, seconds));
                r.push_back(Look(0, w.x, w.y, seconds));
                r.push_back(Look(1, w.x, w.y, seconds));
                r.push_back(g_sideways);
            }
        }
        return r;
    };
    // The game's checks have to pass before its functions are replaced.
    const BYTE* turn_code = reinterpret_cast<BYTE*>(GameAddr(game::kTurnUpdateCode));
    const std::vector<BYTE> turn_bytes(turn_code, turn_code + 5);
    auto stand_ins = [] {
        Jump(game::kTurnUpdateCode, reinterpret_cast<void*>(&FakeTurn));
        Jump(0x5a0a10, reinterpret_cast<void*>(&FakeDirection));
        Jump(0x5a6170, reinterpret_cast<void*>(&FakeView));
    };
    stand_ins();
    before = all(0.0166f);
    memcpy(const_cast<BYTE*>(turn_code), turn_bytes.data(), 5);
    InstallAim();
    CHECK(reinterpret_cast<void**>(GameAddr(game::kTurnTable))[game::kTurnUpdate] != turn_code);
    for (int i = 0; i < 2; ++i) CHECK(reinterpret_cast<void**>(GameAddr(game::kFirstPersonCameras[i]))[3] != reinterpret_cast<void*>(GameAddr(game::kFirstPersonUpdateCode[i])));
    stand_ins();
    CHECK(all(0.0166f) == before);  // to the last bit
    int moving = 0;
    for (float v : before) moving += v != 0;
    CHECK(moving > 60);

    // The game's angles: the same in every frame, however short.
    Sense(0.4f);
    CHECK(Near(Turn(1, 0, 0.0166f), -0.03 * std::asin(0.78)));
    g_mouse_look = true;
    CHECK(Near(Turn(1, 0, 0.0166f), Turn(1, 0, 0.004f)));  // right for a mouse
    g_mouse_look = false;
    // A controller: as far per second as at 60.
    for (int fps : {75, 144, 240}) CHECK(Near(Turn(1, 0, 1.0f / fps) * fps, -0.03 * std::asin(0.78) * 60));
    for (int fps : {30, 60}) CHECK(Near(Turn(1, 0, 1.0f / fps), -0.03 * std::asin(0.78)));
    CHECK(Turn(1, 0, 0) == 0);

    // Speeds, each for its direction, in and outside of combat.
    for (float option : {0.0f, 0.4f, 1.0f}) {
        Sense(option);
        for (int percent : {10, 40, 200}) {
            for (const Way& w : ways) {
                g_cfg.aim_horizontal = g_cfg.aim_vertical = 100;
                const float turn = Turn(w.x, w.y, 0.0166f), combat = Look(0, w.x, w.y, 0.0166f), up = Look(1, w.x, w.y, 0.0166f), side = g_sideways;
                g_cfg.aim_horizontal = percent;
                CHECK(Near(Turn(w.x, w.y, 0.0166f), turn * percent / 100));
                CHECK(Near(Look(0, w.x, w.y, 0.0166f), combat));
                CHECK(Near(Look(1, w.x, w.y, 0.0166f), up) && Near(g_sideways, side * percent / 100));
                g_cfg.aim_horizontal = 100;
                g_cfg.aim_vertical = percent;
                CHECK(Near(Turn(w.x, w.y, 0.0166f), turn));
                CHECK(Near(Look(0, w.x, w.y, 0.0166f), combat * percent / 100));
                CHECK(Near(Look(1, w.x, w.y, 0.0166f), up * percent / 100) && Near(g_sideways, side));
                g_mouse_look = true;  // a mouse has the game's option
                g_cfg.aim_horizontal = percent;
                CHECK(Near(Turn(w.x, w.y, 0.0166f), turn) && Near(Look(0, w.x, w.y, 0.0166f), combat));
                CHECK(Near(Look(1, w.x, w.y, 0.0166f), up) && Near(g_sideways, side));
                g_mouse_look = false;
            }
        }
    }
    g_cfg.aim_horizontal = g_cfg.aim_vertical = 100;

    // The original: up and down is dropped in a slanted movement, and left
    // and right jumps in the middle of the stick at a high sensitivity.
    Sense(1);
    CHECK(Look(0, 0.8f, 0.3f, 0.0166f) == 0 && std::fabs(Look(0, 0.5f, 0.3f, 0.0166f)) > 0.005f);
    auto steepest = [&] {
        float most = 0;
        for (int i = 1; i <= 100; ++i) most = std::max(most, std::fabs(Turn(i / 100.0f, 0, 0.0166f)) - std::fabs(Turn((i - 1) / 100.0f, 0, 0.0166f)));
        return most * 100 / std::fabs(Turn(1, 0, 0.0166f));
    };
    CHECK(steepest() > 5);
    g_cfg.aim_smooth = 1;
    CHECK(steepest() < 2.1f);
    for (float option : {0.0f, 0.4f, 1.0f}) {
        Sense(option);
        g_cfg.aim_smooth = 0;
        const float turn = Turn(1, 0, 0.0166f), up = Look(0, 0, 1, 0.0166f), explore = Look(1, 0, 1, 0.0166f);
        g_cfg.aim_smooth = 1;
        // Pushed fully it is as fast as before, half way a quarter of that.
        CHECK(Near(Turn(1, 0, 0.0166f), turn) && Near(Look(0, 0, 1, 0.0166f), up) && Near(Look(1, 0, 1, 0.0166f), explore));
        CHECK(Near(Turn(0.5f, 0, 0.0166f), turn / 4) && Near(Look(0, 0, 0.5f, 0.0166f), up / 4) && Near(Look(1, 0, 0.5f, 0.0166f), explore / 4));
        CHECK(Near(Turn(-0.5f, 0, 0.0166f), -turn / 4) && Near(Look(0, 0, -0.5f, 0.0166f), -up / 4));
        // At a slant neither direction is dropped or bent.
        for (const Way& w : ways) {
            const float push = std::min(std::sqrt(w.x * w.x + w.y * w.y), 1.0f);
            CHECK(Near(Turn(w.x, w.y, 0.0166f), turn * w.x * push) && Near(Look(0, w.x, w.y, 0.0166f), up * w.y * push));
        }
        // A mouse goes as far up as to the side, in proportion to its movement.
        g_mouse_look = true;
        const float right = std::fabs(Turn(0.4f, 0, 0.0166f));
        CHECK(right > 0 && Near(std::fabs(Turn(1.6f, 0, 0.0166f)), right * 4));
        CHECK(Near(std::fabs(Look(0, 0, 0.4f, 0.0166f)), right) && Near(std::fabs(Look(0, 3, 1.6f, 0.004f)), right * 4));
        CHECK(Look(0, 0, -0.4f, 0.0166f) * Look(0, 0, 0.4f, 0.0166f) < 0);
        g_mouse_look = false;
    }
    CHECK(Turn(0, 1, 0.0166f) == 0 && Look(0, 1, 0, 0.0166f) == 0);

    // The game's vertical auto-aim: out of the way of the player, back after.
    Sense(0.4f);
    BYTE& auto_aim = Global<BYTE>(game::kAutoAimPitch);
    auto_aim = 1;
    Look(0, 0, 0.3f, 0.0166f);
    CHECK(g_auto_seen == 0 && auto_aim == 1);
    Look(0, 1, 0, 0.0166f);
    CHECK(g_auto_seen == 1 && auto_aim == 1);
    g_cfg.aim_smooth = 0;
    g_cfg.aim_vertical = 20;
    Look(0, 0, 1, 0.0166f);
    CHECK(g_auto_seen == 0 && auto_aim == 1);
    Look(0, 0, 0.3f, 0.0166f);  // here the original follows the enemy too
    CHECK(g_auto_seen == 1 && auto_aim == 1);
    auto_aim = 0;

    // Directions of anyone else, and of the player outside first person, stay.
    g_cfg.aim_horizontal = 10;
    auto update = [&](void* self, float x, float y, float z) {
        BYTE time[0x20] = {};
        At<float>(time, 0xc) = 0.004f;
        At<float>(self, 0x3c) = x, At<float>(self, 0x40) = y, At<float>(self, 0x44) = z;
        reinterpret_cast<void(__thiscall*)(void*, void*)>(reinterpret_cast<void**>(GameAddr(game::kTurnTable))[game::kTurnUpdate])(self, time);
        return g_way[0] == x && g_way[1] == y && g_way[2] == z;
    };
    BYTE other[0x100] = {};
    CHECK(update(other, 0.02f, 0, 0.9998f) && !update(g_turning, 0.02f, 0, 0.9998f));
    CHECK(update(g_turning, 0.6f, 0, 0.8f) && update(g_turning, 0.02f, 0, -0.9998f) && update(g_turning, 0, 0, 1) && update(g_turning, 0.01f, 0.1f, 0.99f));
    At<uint32_t>(g_arbiter, 0x50) = 0;
    CHECK(update(g_turning, 0.02f, 0, 0.9998f));
    At<uint32_t>(g_arbiter, 0x50) = 0x400000;
    At<void*>(g_pad, 0x248) = nullptr;
    CHECK(update(g_turning, 0.02f, 0, 0.9998f));
    Global<void*>(game::kPadControl) = nullptr;
    CHECK(update(g_turning, 0.02f, 0, 0.9998f));

    printf("%s aim: %d checks, %d failed\n", g_failed ? "FAIL" : "PASS", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
