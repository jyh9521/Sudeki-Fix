// Offline check of the cameras (src/camera.cpp) and of aiming skills with the
// right stick (src/skillaim.cpp).
//   build\camera_test.exe <path to SUDEKI.exe>
// Maps the game's image as data. The sets are made up; their values are read
// back with the game's own routine, and a stand-in camera takes its set
// through the game's own code.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

#include "../src/camera.hpp"
#include "../src/game.hpp"
#include "../src/skillaim.hpp"

namespace sfx {
static bool g_in_control;
bool PlayerInControl() { return g_in_control; }
void LoadKeyMap(const std::wstring&) {}
static float g_right[2];
void RightStick(float* x, float* y) { *x = g_right[0], *y = g_right[1]; }
}
using namespace sfx;

static int g_failed = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

template <typename T>
static T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }

struct CameraSet {
    BYTE record[0x14] = {}, set[0x48] = {};
    std::vector<float> values;
    CameraSet(CameraSet* next, CameraSet* parent, const std::map<int, float>& v) {
        At<void*>(record, 0) = next ? next->record : nullptr;
        At<void*>(record, 8) = set;
        At<int>(record, 0x10) = 5;  // one user, read from the file
        At<void*>(set, 4) = parent ? parent->record : nullptr;
        for (auto& e : v) {
            At<uint32_t>(set, 8 + e.first / 32 * 4) |= 1u << (e.first % 32);
            values.push_back(e.second);
        }
        At<float*>(set, 0x44) = values.data();
    }
};

static LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    printf("FAIL crash %08lX at game address %08X, access %08lX, after %d checks\n", e->ExceptionRecord->ExceptionCode,
           (unsigned)(e->ContextRecord->Eip - g_image_base + game::kImageBase),
           static_cast<unsigned long>(e->ExceptionRecord->ExceptionInformation[1]), g_checks);
    const DWORD* sp = reinterpret_cast<const DWORD*>(e->ContextRecord->Esp);
    for (int i = 0; i < 24; ++i) printf(" %08X", (unsigned)(sp[i] - g_image_base + game::kImageBase));
    printf("\n");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 1);
    return 0;
}

static void Jump(uintptr_t va, void* to) {
    BYTE* code = reinterpret_cast<BYTE*>(GameAddr(va));
    DWORD old;
    VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &old);
    code[0] = 0xE9;
    At<int>(code, 1) = static_cast<int>(static_cast<BYTE*>(to) - code - 5);
    FlushInstructionCache(GetCurrentProcess(), code, 5);
}

static float Read(void* set, int key) {
    const uintptr_t fn = GameAddr(0x518580);
    float value;
    __asm {
        mov eax, key
        mov ecx, set
        call fn
        fstp value
    }
    return value;
}
static float Get(CameraSet& c, int key) { return Read(c.set, key); }
// The place a spring of the game pulls something to in half a second.
static bool g_fixed;
static float g_step_time;
static void __fastcall Step(void*, void*, void* state) { g_step_time = At<float>(state, 0xc); }
static float Follow(int fps) {
    BYTE camera[0xe0] = {}, data[0x500] = {}, target[0x20] = {};
    At<float>(data, 0x4f0) = 75;   // spring
    At<float>(data, 0x4f4) = -20;  // damping
    float place = 0;
    for (int i = 0; i < fps / 2; ++i) {
        void* state[8] = {camera, data, nullptr, nullptr, nullptr, nullptr, target, nullptr};
        At<float>(state, 8) = At<float>(state, 0xc) = 1.0f / fps;
        if (g_fixed) {
            void** table = reinterpret_cast<void**>(GameAddr(game::kFollowCameras[i % 4]));
            reinterpret_cast<void(__thiscall*)(void*, void*)>(table[game::kFollowCameraStep])(&table, state);
            At<float>(state, 0xc) = g_step_time;
        }
        place += reinterpret_cast<float(__thiscall*)(void*, float, float)>(GameAddr(0x558110))(state, place, 10);
    }
    return place;
}
static bool Near(double a, double b) { return std::fabs(a - b) < 0.01; }

// Stand-ins for the game's update of a follow camera and for its sweep.
static void* g_node;
static float g_wanted[3], g_seen[3];
static float g_zoom_seen, g_yaw_seen, g_view_seen[12];
static void __fastcall FakeUpdate(void*, void*, void* camera, void* data, float) {
    float* place = &At<float>(g_node, 0xc0);
    g_zoom_seen = At<float>(camera, 0x68);
    g_yaw_seen = At<float>(camera, 0x64);
    memcpy(g_view_seen, &At<float>(g_node, 0x90), sizeof(g_view_seen));
    for (int i = 0; i < 3; ++i) g_seen[i] = place[i], place[i] = g_wanted[i];
    --At<uint32_t>(data, 4);
}
// The game builds the matrix of a camera from its view direction (0x5d5e70).
static float* WINAPI Normalize(float* out, const float* v) {
    const float length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int i = 0; i < 3; ++i) out[i] = v[i] / length;
    return out;
}
static void LookAlong(void* node, const float* forward, const float* above) {
    const uintptr_t fn = GameAddr(0x5d5e70);
    __asm {
        push esi
        push edi
        push ebx
        push 1
        mov eax, forward
        mov esi, above
        mov edi, node
        call fn
        pop ebx
        pop edi
        pop esi
    }
}
static bool g_hit;
static float g_part;
static float g_from[3], g_to[3];
static int g_sweeps;
static bool __stdcall FakeSweep(const float* to, const float* from, float* part) {
    for (int i = 0; i < 3; ++i) g_to[i] = to[i], g_from[i] = from[i];
    ++g_sweeps;
    *part = g_hit ? g_part : 1;
    return g_hit;
}

// The direction the left stick points to in the world (0x4e8cc0).
static void StickDirection(void* camera, const float* stick, float* world) {
    const uintptr_t fn = GameAddr(0x4e8cc0);
    __asm {
        push world
        mov edx, stick
        mov eax, camera
        call fn
    }
}

// The part of the game's update of the controls that matters for aiming
// (0x427cf0): it repeats the two events of the left stick through its own
// handler and then walks and turns with them, both by the game's own code.
static void __fastcall FakePadUpdate(void* pad, void*, void* state) {
    auto handle = reinterpret_cast<void(__thiscall*)(void*, void*)>(GameAddr(0x4277b0));
    handle(static_cast<BYTE*>(pad) + 0x2c, static_cast<BYTE*>(pad) + 0x50);
    handle(static_cast<BYTE*>(pad) + 0x2c, static_cast<BYTE*>(pad) + 0x68);
    reinterpret_cast<void(__stdcall*)(void*, float)>(GameAddr(0x428b00))(pad, At<float>(state, 0xc));
}
static float g_faced[3], g_walk;
static int g_turns;
static void __stdcall FakeTurn(void*, const float* direction, float speed, float, int) {
    for (int i = 0; i < 3; ++i) g_faced[i] = direction[i];
    g_walk = speed;
    ++g_turns;
}
// Stands in for the routine that turns a node (0x5114d0): esi = node, ecx = direction.
static __declspec(naked) void FakeFace() {
    __asm {
        push eax
        mov eax, [ecx]
        mov [esi + 0x50], eax
        mov eax, [ecx + 4]
        mov [esi + 0x54], eax
        mov eax, [ecx + 8]
        mov [esi + 0x58], eax
        pop eax
        ret
    }
}
static float* WINAPI TransformCoord(float* out, const float* v, const float* m) {
    const float x = v[0], y = v[1], z = v[2];
    for (int i = 0; i < 3; ++i) out[i] = x * m[i] + y * m[4 + i] + z * m[8 + i] + m[12 + i];
    return out;
}

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP camera: pass the path of SUDEKI.exe\n");
        return 2;
    }
    SetUnhandledExceptionFilter(&OnCrash);
    g_cfg.log = 0;
    g_image_base = reinterpret_cast<uintptr_t>(image);
    DWORD old;
    VirtualProtect(reinterpret_cast<void*>(GameAddr(0x7c2000)), 0x2000, PAGE_READWRITE, &old);

    std::map<int, float> all;
    for (int i = 0; i < 0xc8; ++i) all[i] = 1000.0f + i;
    for (const auto& e : std::map<int, float>{{2, 0.5f}, {3, 50.0f}, {4, 60.0f}, {7, 3.0f}, {8, 9.0f}, {9, 1.0f}, {0xa, 12.0f}, {0xb, 6.0f}, {0x1b, 1.5f}, {0x1c, 2.0f}, {0x1d, 2.5f}, {0x1e, 3.5f}}) all[e.first] = e.second;
    CameraSet base(nullptr, nullptr, all);
    for (int i = 0xc8; i < 0xcf; ++i) At<uint32_t>(base.set, 8 + i / 32 * 4) |= 1u << (i % 32);  // seven vectors
    base.values.resize(base.values.size() + 7 * 3);
    At<float*>(base.set, 0x44) = base.values.data();
    CameraSet wide(&base, &base, {{4, 110.0f}, {0x1e, 5.5f}, {0x3d, 8.0f}});

    const float at30 = Follow(30), at60 = Follow(60), at240 = Follow(240);
    InstallCamera(image);
    VirtualProtect(reinterpret_cast<void*>(GameAddr(game::kFollowCameraStepCode)), 16, PAGE_EXECUTE_READWRITE, &old);
    BYTE* code = reinterpret_cast<BYTE*>(GameAddr(game::kFollowCameraStepCode));
    code[0] = 0xE9;
    At<int>(code, 1) = static_cast<int>(reinterpret_cast<BYTE*>(&Step) - code - 5);
    FlushInstructionCache(GetCurrentProcess(), code, 16);
    g_fixed = true;
    const float fixed30 = Follow(30), fixed60 = Follow(60), fixed144 = Follow(144), fixed240 = Follow(240);
    printf("camera after half a second: 60 fps %.2f, 240 fps %.2f; fixed 60 fps %.2f, 144 fps %.2f, 240 fps %.2f of 10\n", at60, at240, fixed60, fixed144, fixed240);
    CHECK(at240 < at60 * 0.5f && Near(fixed30, at30) && Near(fixed60, at60));
    CHECK(std::fabs(fixed144 - at60) < 0.1f && std::fabs(fixed240 - at60) < 0.1f);

    UpdateCamera();  // nothing loaded yet
    At<void*>(reinterpret_cast<void*>(GameAddr(game::kCameraSets)), 0) = wide.record;
    UpdateCamera();
    CHECK(Get(base, 4) == 60 && Get(wide, 4) == 110 && Get(wide, 0xb) == 6);  // the defaults change nothing

    g_cfg.fov = 90;
    g_cfg.camera_distance = 150;
    UpdateCamera();
    CHECK(Near(Get(base, 4), 90));
    CHECK(Near(Get(wide, 4), 2 * std::atan(std::tan(55 * 3.14159265 / 180) * std::sqrt(3.0)) * 180 / 3.14159265));
    CHECK(Near(Get(base, 7), 4.5) && Near(Get(base, 8), 13.5) && Near(Get(base, 0xa), 18) && Near(Get(base, 0xb), 9) && Near(Get(base, 0x1c), 3));
    CHECK(Near(Get(base, 0x1d), 3) && Near(Get(base, 0x1e), 4.5) && Near(Get(wide, 0x1e), 7.5) && Near(Get(wide, 0x3d), 12));
    CHECK(Get(base, 9) == 1 && Get(base, 0x1b) == 1.5f && Get(base, 2) == 0.5f && Get(base, 3) == 50 && Get(base, 0xc) == 1012 && Get(base, 0xc7) == 1199);

    // A camera in use gets its set again, once the player is in control.
    BYTE manager[0x60] = {}, camera[0x80] = {}, transform[0xe0] = {};
    At<void*>(manager, 0x24 + 4) = camera;
    At<void*>(camera, 0x34) = transform;
    At<void*>(camera, 0x38) = base.record;
    At<void*>(reinterpret_cast<void*>(GameAddr(game::kCameraManager)), 0) = manager;
    UpdateCamera();
    CHECK(At<float>(transform, 0xd0) == 0);
    g_in_control = true;
    UpdateCamera();
    CHECK(Near(At<float>(transform, 0xd0), 3.14159265 / 2) && At<float>(transform, 0xd4) == 0.5f && At<float>(transform, 0xd8) == 50);
    CHECK(At<int>(base.record, 0x10) == 5 && At<void*>(camera, 0x38) == base.record);
    At<float>(transform, 0xd0) = 0;
    UpdateCamera();
    CHECK(At<float>(transform, 0xd0) == 0);

    // Between two cameras the game blends their sets. Its own code makes the
    // temporary set and fills it each frame; nothing may be scaled twice.
    Jump(0x6484fa, reinterpret_cast<void*>(&malloc));
    Jump(0x64884e, reinterpret_cast<void*>(&malloc));
    Jump(0x64844f, reinterpret_cast<void*>(&free));
    Jump(0x648916, reinterpret_cast<void*>(&free));
    Jump(0x64ae0e, reinterpret_cast<void*>(&_stricmp));
    VirtualProtect(reinterpret_cast<void*>(GameAddr(0x80c000)), 0x1000, PAGE_READWRITE, &old);
    auto blend = reinterpret_cast<void**(__cdecl*)(void**, void*, void*, float)>(GameAddr(0x519150));
    auto step = reinterpret_cast<void(__cdecl*)(float)>(GameAddr(0x5196c0));
    void*& head = At<void*>(reinterpret_cast<void*>(GameAddr(game::kCameraSets)), 0);
    At<void*>(reinterpret_cast<void*>(GameAddr(0x7c3014)), 0) = base.record;
    strcpy_s(reinterpret_cast<char*>(base.set) + 0x24, 0x20, "default");
    strcpy_s(reinterpret_cast<char*>(wide.set) + 0x24, 0x20, "wide");
    const float from = Get(base, 4), to = Get(wide, 4);
    At<int>(base.record, 0x10) += 400;  // the references passed on
    At<int>(wide.record, 0x10) += 400;
    void* mixed = nullptr;
    for (int round = 0; round < 3; ++round) {  // memory of the first is used again
        blend(&mixed, base.record, wide.record, 1.0f);
        CHECK(mixed && head == mixed && (At<int>(mixed, 0x10) & 2));
        if (!mixed) return 1;
        auto value = [&](int key) { return Read(At<void*>(mixed, 8), key); };
        UpdateCamera();
        CHECK(At<float>(transform, 0xd0) == 0);  // cameras are left alone
        for (int i = 1; i <= 4; ++i) {
            step(0.2f);
            UpdateCamera();
            CHECK(Near(value(4), from + (to - from) * 0.2f * i));
            CHECK(Near(value(0x3d), Get(base, 0x3d) + (12 - Get(base, 0x3d)) * 0.2f * i));
        }
        step(0.3f);  // done: it now shares the set it led to
        UpdateCamera();
        CHECK(Near(value(4), to) && Near(Get(wide, 4), to) && Near(Get(base, 4), from));
    }

    // The file is read again.
    At<void*>(reinterpret_cast<void*>(GameAddr(game::kCameraFile)), 0) = &all;
    { int i = 0; for (auto& e : all) base.values[i++] = e.second; }
    UpdateCamera();
    CHECK(Near(Get(base, 4), 90) && Near(Get(base, 7), 4.5) && Near(Get(wide, 4), to));
    { int i = 0; for (auto& e : all) base.values[i++] = e.second; }
    wide.values = {110.0f, 5.5f, 8.0f};  // at the same place
    UpdateCamera();
    CHECK(Near(Get(base, 4), 90) && Near(Get(base, 7), 4.5) && Near(Get(wide, 4), to) && Near(Get(wide, 0x3d), 12));

    // Back to the original, exactly.
    g_cfg.fov = 0;
    g_cfg.camera_distance = 100;
    UpdateCamera();
    CHECK(Near(At<float>(transform, 0xd0), 3.14159265 / 3));
    bool same = true;
    for (auto& e : all) same = same && Get(base, e.first) == e.second;
    CHECK(same && Get(wide, 4) == 110 && Get(wide, 0x1e) == 5.5f);

    // Kept out of walls and floors. The game's update of a follow camera is a
    // stand-in that puts the camera where it wants to be; the game's own sweep
    // is used first (no level: nothing is hit), then a stand-in.
    {
        BYTE data[0x100] = {};
        At<uint32_t>(data, 4) = 100;
        float* feet = &At<float>(data, 0x70);
        feet[0] = 10, feet[1] = 0, feet[2] = 10;
        At<float>(data, 0x7c) = 1;
        float* place = &At<float>(transform, 0xc0);
        const float chest[3] = {10, 1.2f, 10};
        g_wanted[0] = 10, g_wanted[1] = 3.2f, g_wanted[2] = 14;  // 4.47 from the chest
        g_node = transform;
        Jump(game::kFollowCameraUpdateCode[0], reinterpret_cast<void*>(&FakeUpdate));
        void** table = reinterpret_cast<void**>(GameAddr(game::kFollowCameras[0]));
        auto game_update = reinterpret_cast<void(__thiscall*)(void*, void*, void*, float)>(table[game::kFollowCameraUpdate]);
        // Like the game: a reference is added for the call, which gives it up.
        auto update = [&](void* self, void* cam, BYTE* d, float s) { ++At<uint32_t>(d, 4); game_update(self, cam, d, s); };
        CHECK(table[game::kFollowCameraUpdate] != reinterpret_cast<void*>(GameAddr(game::kFollowCameraUpdateCode[0])));
        auto at = [&](const float* p, double x, double y, double z) { return Near(p[0], x) && Near(p[1], y) && Near(p[2], z); };
        auto changes = [&] { return At<uint16_t>(transform, 0x2c); };

        // The game's sweep without its startup code: its statics count as
        // made, and there is no physics world.
        VirtualProtect(reinterpret_cast<void*>(GameAddr(0x80f000)), 0x1000, PAGE_READWRITE, &old);
        At<uint32_t>(reinterpret_cast<void*>(GameAddr(0x80f788)), 0) = 3;
        update(&table, camera, data, 1.0f / 60);
        CHECK(at(place, 10, 3.2, 14) && At<uint32_t>(data, 4) == 100);

        Jump(game::kCameraSweep, reinterpret_cast<void*>(&FakeSweep));
        g_hit = true, g_part = 0.5f;
        const uint16_t before = changes();
        update(&table, camera, data, 1.0f / 60);
        CHECK(at(place, 10, 2.2, 12) && changes() == before + 1);
        CHECK(at(g_from, 10, 1.2, 10) && at(g_to, 10, 3.2, 14) && g_sweeps == 1);
        update(&table, camera, data, 1.0f / 60);  // the camera goes on from where it wanted to be
        CHECK(at(g_seen, 10, 3.2, 14) && at(place, 10, 2.2, 12));

        g_hit = false;  // free: back at 4 meters per second
        update(&table, camera, data, 0.1f);
        const float back = (2.2360680f + 0.4f) / 4.4721360f;
        CHECK(at(place, chest[0], chest[1] + 2 * back, chest[2] + 4 * back));
        for (int i = 0; i < 10; ++i) update(&table, camera, data, 0.1f);
        CHECK(at(place, 10, 3.2, 14) && place[1] == 3.2f);
        g_wanted[1] = 5.2f, g_wanted[2] = 18;  // nothing in the way: the game's own speed
        update(&table, camera, data, 1.0f / 60);
        CHECK(at(place, 10, 5.2, 18));
        g_wanted[1] = 3.2f, g_wanted[2] = 14;
        update(&table, camera, data, 1.0f / 60);

        g_hit = true, g_part = 0.05f;  // inside the character: left alone
        update(&table, camera, data, 1.0f / 60);
        CHECK(place[1] == 3.2f && place[2] == 14);
        g_wanted[1] = 1.7f, g_wanted[2] = 10;  // first person
        g_part = 0.5f;
        update(&table, camera, data, 1.0f / 60);
        CHECK(place[1] == 1.7f);
        g_wanted[1] = 3.2f, g_wanted[2] = 14;
        g_cfg.camera_collision = 0;
        update(&table, camera, data, 1.0f / 60);
        CHECK(place[1] == 3.2f);
        g_cfg.camera_collision = 1;
        At<float>(data, 0x7c) = 0;  // no character yet
        update(&table, camera, data, 1.0f / 60);
        CHECK(place[1] == 3.2f && At<uint32_t>(data, 4) == 100);
        At<float>(data, 0x7c) = 1;

        // Looking up and down, first through the game's own input handler:
        // stick up or mouse forwards is a negative value, and its own option
        // for inverting turns it round.
        BYTE input_state[0x60] = {}, cam[0x200] = {};
        At<void*>(reinterpret_cast<void*>(GameAddr(0x808d8c)), 0) = input_state;
        memcpy(cam, camera, sizeof(camera));
        At<void*>(cam, 0x38) = nullptr;
        cam[0x107] = 1;
        auto send = [&](float value) {
            BYTE event[0x18] = {};
            At<int>(event, 0) = 0x6a;
            At<float>(event, 0xc) = value;
            reinterpret_cast<void(__thiscall*)(void*, void*)>(GameAddr(0x4e85f0))(cam, event);
        };
        send(-0.5f);
        const float up = At<float>(cam, 0x6c);
        CHECK(up > 0 && At<float>(cam, 0x68) != 0);
        At<BYTE>(reinterpret_cast<void*>(GameAddr(0x7c2fe3)), 0) = 1;
        send(-0.5f);
        CHECK(Near(At<float>(cam, 0x6c), -up));
        BYTE& game_invert = At<BYTE>(reinterpret_cast<void*>(GameAddr(0x7c2fe3)), 0);
        game_invert = 0;

        auto tilt = [&](float input, float zoom, int frames, float s) {
            At<float>(cam, 0x68) = zoom, At<float>(cam, 0x6c) = input;
            for (int i = 0; i < frames; ++i) update(&table, cam, data, s);
        };
        float* view = &At<float>(transform, 0x90);
        void** normalize = reinterpret_cast<void**>(GameAddr(0x69a2b0));
        VirtualProtect(normalize, 4, PAGE_READWRITE, &old);
        *normalize = reinterpret_cast<void*>(&Normalize);
        const float looking[3] = {0, -0.4472136f, -0.8944272f}, above[3] = {0, 1, 0};
        LookAlong(transform, looking, above);
        float level_view[12];
        memcpy(level_view, view, sizeof(level_view));
        printf("matrix by the game: right %.2f %.2f %.2f, up %.2f %.2f %.2f, forward %.2f %.2f %.2f\n", view[0], view[1], view[2], view[4], view[5], view[6], view[8], view[9], view[10]);
        CHECK(Near(view[8], looking[0]) && Near(view[9], looking[1]) && Near(view[10], looking[2]) && view[5] > 0);
        CHECK(Near(view[0], 1));  // right-handed world: looking along -z, right is +x
        auto reset = [&] { memcpy(view, level_view, sizeof(level_view)); memcpy(place, g_wanted, sizeof(g_wanted)); };
        auto dot = [&](int a, int b) { return view[a * 4] * view[b * 4] + view[a * 4 + 1] * view[b * 4 + 1] + view[a * 4 + 2] * view[b * 4 + 2]; };
        auto height = [&] { return std::atan2(place[1] - chest[1], std::hypot(place[0] - chest[0], place[2] - chest[2])) * 180.0 / 3.14159265; };
        auto same_view = [&](const float* v) { bool ok = true; for (int i = 0; i < 12; ++i) ok = ok && std::fabs(v[i] - level_view[i]) < 0.0001f; return ok; };
        const double start = std::atan2(2.0, 4.0) * 180 / 3.14159265;  // 26.57
        g_hit = false;
        reset();
        tilt(0, 0.7f, 60, 1.0f / 60);
        CHECK(at(place, 10, 3.2, 14) && same_view(view) && g_zoom_seen == 0 && At<float>(cam, 0x68) == 0.7f);
        tilt(-1, 0.7f, 20, 1.0f / 60);  // stick down: seen from higher up, 90 degrees per second
        CHECK(std::fabs(height() - (start + 30)) < 0.05 && same_view(g_view_seen) && at(g_seen, 10, 3.2, 14));
        CHECK(Near(dot(0, 0), 1) && Near(dot(1, 1), 1) && Near(dot(2, 2), 1) && Near(dot(0, 1), 0) && Near(dot(1, 2), 0) && Near(view[1], 0));
        CHECK(Near(std::asin(-view[9]) * 180 / 3.14159265, start + 30) && Near(std::hypot(place[1] - chest[1], place[2] - chest[2]), 4.4721));
        tilt(0, 0, 60, 1.0f / 60);  // stays
        CHECK(std::fabs(height() - (start + 30)) < 0.05);

        // The left stick keeps its directions, through the game's own code.
        auto stick = [&](float x, float z) {
            const float v[3] = {x, 0, z};
            float out[3] = {};
            StickDirection(cam, v, out);
            return std::pair<float, float>(out[0], out[2]);
        };
        auto d = stick(0, 1);
        CHECK(Near(d.first, 0) && Near(d.second, -1));
        d = stick(0.6f, 0.6f);
        CHECK(Near(d.first, 0.6) && Near(d.second, -0.6));
        d = stick(1, 0);
        CHECK(Near(d.first, 1) && Near(d.second, 0));

        tilt(-1, 0, 200, 1.0f / 60);
        CHECK(std::fabs(height() - 70) < 0.05);
        tilt(1, 0, 10, 1.0f / 60);  // leaves the limit at once
        CHECK(std::fabs(height() - 55) < 0.05);
        tilt(1, 0, 400, 1.0f / 240);
        CHECK(std::fabs(height() + 25) < 0.05);
        g_hit = true, g_part = 0.5f;  // the ground is in the way: along the tilted line
        tilt(0, 0, 1, 1.0f / 60);
        CHECK(std::fabs(height() + 25) < 0.05 && Near(std::hypot(place[1] - chest[1], place[2] - chest[2]), 2.23607));
        tilt(0, 0, 1, 1.0f / 60);
        CHECK(at(g_seen, 10, 3.2, 14) && same_view(g_view_seen));
        g_cfg.camera_collision = 0;  // nothing stops it, so it stays above the feet
        tilt(0, 0, 1, 1.0f / 60);
        CHECK(Near(place[1], 0.3));
        g_cfg.camera_collision = 1;
        g_hit = false;

        // Another camera in between: taken up again softly, not in one jump.
        tilt(-1, 0, 120, 1.0f / 60);
        reset();
        tilt(0, 0, 1, 1.0f / 60);
        CHECK(std::fabs(height() - start) < 0.05);
        double last = height(), step_max = 0;
        for (int i = 0; i < 30; ++i) { tilt(0, 0, 1, 1.0f / 60); step_max = std::max(step_max, height() - last); last = height(); }
        CHECK(std::fabs(height() - 70) < 0.05 && step_max < 3);

        At<float>(cam, 0x78) = 1;  // camera behind the character
        tilt(0, 0, 1, 1.0f / 60);
        At<float>(cam, 0x78) = 0;
        tilt(0, 0, 120, 1.0f / 60);
        CHECK(at(place, 10, 3.2, 14) && same_view(view));

        tilt(-1, 0, 20, 1.0f / 60);
        g_wanted[1] = 1.7f, g_wanted[2] = 10;  // first person: untouched, also by the stick
        reset();
        tilt(1, 0, 5, 1.0f / 60);
        CHECK(place[1] == 1.7f && place[2] == 10 && same_view(view));
        g_wanted[1] = 3.2f, g_wanted[2] = 14;

        // Stick up looks up whatever the game's option for first person says;
        // only the patch's own setting turns it round.
        for (int option = 0; option < 2; ++option) {
            for (int invert = 0; invert < 2; ++invert) {
                game_invert = static_cast<BYTE>(option);
                g_cfg.vertical_invert = invert;
                At<float>(cam, 0x78) = 1;
                reset();
                tilt(0, 0, 1, 1.0f / 60);
                At<float>(cam, 0x78) = 0;
                tilt(0, 0, 120, 1.0f / 60);
                send(-1);  // stick up, through the game's own handler
                for (int i = 0; i < 10; ++i) update(&table, cam, data, 1.0f / 60);
                CHECK(invert ? height() > start + 3 && view[9] < looking[1] - 0.03f : height() < start - 3 && view[9] > looking[1] + 0.03f);
                send(0);
            }
        }
        game_invert = 0;
        g_cfg.vertical_invert = 0;

        g_cfg.vertical_look = 0;  // as in the original
        reset();
        tilt(-1, 0.7f, 30, 1.0f / 60);
        CHECK(at(place, 10, 3.2, 14) && same_view(view) && g_zoom_seen == 0.7f && At<float>(cam, 0x68) == 0.7f);
        CHECK(At<uint32_t>(data, 4) == 100);
        g_cfg.vertical_look = 1;

        // Aiming skills with the right stick.
        Jump(game::kPadControlUpdate, reinterpret_cast<void*>(&FakePadUpdate));
        BYTE* first = reinterpret_cast<BYTE*>(GameAddr(game::kPadControlUpdate));
        const BYTE jump[5] = {first[0], first[1], first[2], first[3], first[4]};
        const BYTE original[5] = {0x55, 0x8b, 0xec, 0x83, 0xe4};
        memcpy(first, original, 5);  // for the check of the game's code
        InstallSkillAim();
        memcpy(first, jump, 5);
        FlushInstructionCache(GetCurrentProcess(), first, 5);
        void** pad_table = reinterpret_cast<void**>(GameAddr(game::kPadControlTable));
        CHECK(pad_table[1] != first);
        Jump(0x4dae80, reinterpret_cast<void*>(&FakeTurn));
        Jump(0x5114d0, reinterpret_cast<void*>(&FakeFace));
        void** transform_coord = reinterpret_cast<void**>(GameAddr(0x69a2b4));
        VirtualProtect(transform_coord, 4, PAGE_READWRITE, &old);
        *transform_coord = reinterpret_cast<void*>(&TransformCoord);
        VirtualProtect(reinterpret_cast<void*>(GameAddr(0x808000)), 0x2000, PAGE_READWRITE, &old);

        static BYTE pad[0x400], entity[0x200], arbiter[0x400], targeter[0x400], turning[0x100], body[0x100], walking[0x200], skill[0x100], info[0x20], first_person[0x100];
        struct { int users; const char* text; } name = {1, "PC_Tal"};
        At<void*>(reinterpret_cast<void*>(GameAddr(game::kPadControl)), 0) = pad;
        At<void*>(reinterpret_cast<void*>(GameAddr(game::kFirstPerson)), 0) = first_person;
        At<int>(pad, 0x4c) = 0;
        At<int>(pad, 0x50) = 0x29, At<int>(pad, 0x68) = 0x28;
        At<int>(pad, 0x80) = 1;
        At<int>(pad, 0x88) = 3;                                       // the third controller
        At<short>(pad, 0x64) = At<short>(pad, 0x7c) = 3;
        At<float>(pad, 0x1b8) = 1;
        At<uint32_t>(pad, 0x1d0) = 0xf;
        pad[0x1ca] = 1;                                               // directions from the matrix below
        for (int i = 0; i < 4; ++i) At<float>(pad, 0x1f0 + i * 20) = 1;
        At<float>(pad, 0x1f0 + 0x28) = -1;                            // looking along -z, right is +x
        At<void*>(pad, 0x248) = entity;
        At<void*>(entity, 0x38) = &name;
        At<void*>(entity, 0x90) = arbiter;
        At<void*>(arbiter, 0x10) = entity;
        At<void*>(entity, 0xac) = targeter;
        At<void*>(entity, 0x8c) = turning;
        At<void*>(turning, 0x10) = entity;
        At<void*>(entity, 0x44) = body;
        At<void*>(entity, 0x80) = walking;
        walking[0xbe] = 8;
        At<void*>(entity, 0xd8) = skill;
        At<void*>(skill, 0x3c + 2 * 4) = info;
        At<int>(info, 0xc) = 5;
        skill[0x6c] = 1;
        At<int>(skill, 0x70) = 2;
        BYTE frame[0x20] = {};
        At<float>(frame, 0xc) = 1.0f / 60;
        float& time_left = At<float>(pad, 0x1d8);
        auto left = [&](float x, float y) {
            At<float>(pad, 0x5c) = x, At<float>(pad, 0x74) = y;
            At<int>(pad, 0x58) = x != 0, At<int>(pad, 0x70) = y != 0;
        };
        auto frame_turns = [&](float x, float y) {                    // one frame with the right stick there
            g_right[0] = x, g_right[1] = y;
            g_turns = 0, g_walk = -1;
            At<float>(walking, 0x24) = 1;
            BYTE before[0x30];
            memcpy(before, pad + 0x50, sizeof(before));
            reinterpret_cast<void(__thiscall*)(void*, void*)>(pad_table[1])(pad, frame);
            CHECK(!memcmp(before, pad + 0x50, sizeof(before)));       // the left stick's own values are back
            return g_turns == 1;
        };
        auto faces = [&](double x, double z) { return Near(g_faced[0], x) && Near(g_faced[1], 0) && Near(g_faced[2], z); };

        left(1, 0);                                                   // the game alone: right is +x, at full speed
        CHECK(frame_turns(0, 0) && faces(1, 0) && Near(g_walk, 1));
        left(0, 1);
        CHECK(frame_turns(0, 0) && faces(0, -1));
        CHECK(frame_turns(1, 0) && faces(0, -1) && Near(g_walk, 1));  // not aiming: the right stick changes nothing
        time_left = 5;
        CHECK(frame_turns(0, 0) && faces(0, -1) && Near(g_walk, 1));  // aiming with the left stick as before
        // The right stick: stands still and turns, whatever the left stick does.
        float* facing = &At<float>(body, 0x50);
        auto face = [&](float x, float z) { facing[0] = x, facing[1] = 0, facing[2] = z; };
        auto stands = [&](float x, float y) { return !frame_turns(x, y) && At<float>(walking, 0x24) == 0; };
        auto degrees = [&] { return std::atan2(facing[0], -facing[2]) * 180 / 3.14159265; };  // clockwise from -z
        for (int i = 0; i < 2; ++i) {
            face(0, -1);
            CHECK(stands(1, 0) && Near(degrees(), 4.5));              // 270 degrees per second, to the right
            CHECK(Near(At<float>(targeter, 0x48), facing[0]) && Near(At<float>(targeter, 0x50), facing[2]) && Near(At<float>(turning, 0x3c), facing[0]) && Near(At<float>(turning, 0x44), facing[2]));
            face(0, -1);
            CHECK(stands(-1, 0.2f) && Near(degrees(), -4.5));
            face(0, -1);
            CHECK(stands(0.62f, 0) && Near(degrees(), 1.6875));       // half way: finer
            CHECK(stands(0.62f, 0) && Near(degrees(), 3.375));
            left(0, 0);
        }
        face(0, -1);
        CHECK(stands(0, 0) && stands(0.2f, 0) && stands(0, 1) && Near(degrees(), 0));  // let go, or not sideways
        for (int fps : {30, 60, 240}) {                               // all the way round in 1.33 seconds
            At<float>(frame, 0xc) = 1.0f / fps;
            face(0, -1);
            double turned = 0, was = 0;
            for (int i = 0; i < fps * 4 / 3; ++i) {
                stands(1, 0);
                double part = degrees() - was;
                if (part < -180) part += 360;
                turned += part, was = degrees();
            }
            CHECK(std::fabs(turned - 270.0 * (fps * 4 / 3) / fps) < 0.1 && turned > 350);
        }
        At<float>(frame, 0xc) = 1.0f / 60;
        auto turns = [&] { face(0, -1); return stands(1, 0) && degrees() > 1; };
        auto never = [&] { face(0, -1); return !frame_turns(1, 0) && degrees() == 0 && !SkillAimHoldsCamera(); };
        time_left = -1;
        CHECK(SkillAimHoldsCamera() == false && never());
        time_left = 5;
        g_cfg.skill_aim_right_stick = 0;
        CHECK(never());
        g_cfg.skill_aim_right_stick = 1;
        first_person[0xa0] = 1;
        CHECK(never());
        first_person[0xa0] = 0;
        At<int>(arbiter, 0x50) = 0x400000;
        CHECK(never());
        At<int>(arbiter, 0x50) = 0;
        skill[0x6c] = 0;
        CHECK(never());
        skill[0x6c] = 1;
        const std::map<std::string, std::vector<int>> aimed = {{"PC_Tal", {2, 3, 5}}, {"PC_Buki", {1, 2}}, {"PC_Elco", {0, 1, 2}}, {"PC_Ailish", {0, 1, 4}}, {"NPC_Other", {}}};
        for (const auto& c : aimed) {
            name.text = c.first.c_str();
            for (int i = 0; i < 7; ++i) {
                At<int>(info, 0xc) = i;
                const bool wanted = std::find(c.second.begin(), c.second.end(), i) != c.second.end();
                frame_turns(0, 0);
                SkillAimHoldsCamera();                                // forgets the last one
                CHECK(wanted ? turns() && SkillAimHoldsCamera() : never());
            }
        }
        name.text = "PC_Tal";
        At<int>(info, 0xc) = 5;

        // The camera stays out of it until the stick is let go.
        for (int look = 0; look < 2; ++look) {
            g_cfg.vertical_look = look;
            g_right[0] = g_right[1] = 0;
            At<float>(cam, 0x78) = 1;
            reset();
            tilt(0, 0, 1, 1.0f / 60);
            At<float>(cam, 0x78) = 0;
            tilt(0, 0, 120, 1.0f / 60);
            time_left = 5;
            At<float>(cam, 0x64) = 0.9f;
            g_right[0] = 0.9f, g_right[1] = -0.4f;
            tilt(-0.4f, 0.5f, 20, 1.0f / 60);
            CHECK(g_yaw_seen == 0 && g_zoom_seen == 0 && same_view(view) && at(place, 10, 3.2, 14));
            CHECK(At<float>(cam, 0x64) == 0.9f && At<float>(cam, 0x68) == 0.5f && At<float>(cam, 0x6c) == -0.4f);
            time_left = -1;                                           // the skill is let loose with the stick still pushed
            tilt(-0.4f, 0.5f, 20, 1.0f / 60);
            CHECK(g_yaw_seen == 0 && same_view(view));
            g_right[0] = g_right[1] = 0;
            At<float>(cam, 0x64) = 0;
            tilt(0, 0, 1, 1.0f / 60);
            At<float>(cam, 0x64) = 0.9f;                              // and then turns the camera again
            g_right[0] = 0.9f;
            tilt(0, 0.5f, 1, 1.0f / 60);
            CHECK(g_yaw_seen == 0.9f && g_zoom_seen == (look ? 0 : 0.5f));
            time_left = 5;                                            // the mouse still turns it while aiming
            g_right[0] = 0;
            tilt(0, 0.5f, 1, 1.0f / 60);
            CHECK(g_yaw_seen == 0.9f);
        }
        g_cfg.vertical_look = 1;
        CHECK(At<uint32_t>(data, 4) == 100);
    }

    if (g_failed) {
        printf("%d of %d checks failed\n", g_failed, g_checks);
        return 1;
    }
    printf("PASS camera (%d checks)\n", g_checks);
    return 0;
}
