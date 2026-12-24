// Offline check of src/recovery.cpp: the game's own movement and collision
// code and its search for the place to get off a wall, on made-up levels.
//   build\recovery_test.exe <path to SUDEKI.exe>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../src/game.hpp"
#include "../src/mainloop.hpp"
#include "../src/recovery.hpp"

static bool g_control = true;
namespace sfx {
void LoadKeyMap(const std::wstring&) {}
bool PlayerInControl() { return g_control; }
}
using namespace sfx;

static int g_failed = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

template <typename T>
static T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }

struct V { float x, y, z; };
struct Triangle { int type; V a, b, c; };  // type 1: ground, 2: wall
static std::vector<Triangle> g_level;
static BYTE g_contacts[16][0x80], g_level_body[0x200];
static void* g_contact_list[17];

// Stands in for the search for what is near: everything is.
static int __stdcall Near(void*, float*, float, void*, void* out) {
    int n = 0;
    for (const Triangle& t : g_level) {
        BYTE* c = g_contacts[n];
        memset(c, 0, sizeof(g_contacts[0]));
        At<int>(c, 0x20) = t.type;
        At<int>(c, 0x24) = At<int>(c, 0x28) = -1;
        At<void*>(c, 0x30) = g_level_body;
        At<V>(c, 0x34) = t.a;
        At<V>(c, 0x40) = t.b;
        At<V>(c, 0x4c) = t.c;
        g_contact_list[n++] = c;
    }
    At<void*>(out, 4) = g_contact_list;
    At<int>(out, 0x10) = n;
    return n;
}
static void __stdcall Nothing1(int) {}
static void __stdcall Nothing4(int, int, int, int) {}
static int __fastcall Kind(void*) { return 5; }

static void Write(uintptr_t va, const void* bytes, size_t size) {
    void* code = reinterpret_cast<void*>(GameAddr(va));
    DWORD old;
    VirtualProtect(code, size, PAGE_EXECUTE_READWRITE, &old);
    memcpy(code, bytes, size);
    FlushInstructionCache(GetCurrentProcess(), code, size);
}
static void Jump(uintptr_t va, void* to) {
    BYTE code[5] = {0xE9};
    At<int>(code, 1) = static_cast<int>(reinterpret_cast<uintptr_t>(to) - GameAddr(va) - 5);
    Write(va, code, 5);
}
static bool FillImports(HMODULE image) {
    HMODULE d3dx = LoadLibraryW(L"d3dx9_30.dll");
    if (!d3dx) return false;
    for (const char* name : {"D3DXPlaneFromPointNormal", "D3DXMatrixMultiply", "D3DXVec3Normalize", "D3DXVec3TransformCoord", "D3DXVec3TransformNormal",
                             "D3DXPlaneFromPoints", "D3DXPlaneIntersectLine", "D3DXVec3Transform", "D3DXMatrixScaling", "D3DXMatrixInverse", "D3DXMatrixTranspose"}) {
        HookImport(image, "d3dx9_30.dll", name, reinterpret_cast<void*>(GetProcAddress(d3dx, name)));
    }
    return true;
}

static void Quad(int type, V a, V b, V c, V d, V out) {
    auto add = [&](V p, V q, V r) {
        const V u{r.x - p.x, r.y - p.y, r.z - p.z}, v{q.x - p.x, q.y - p.y, q.z - p.z};
        const V n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        const bool faces = n.x * out.x + n.y * out.y + n.z * out.z >= 0;
        g_level.push_back(faces ? Triangle{type, p, q, r} : Triangle{type, p, r, q});
    };
    add(a, b, c);
    add(a, c, d);
}

alignas(16) static BYTE g_controller[0x200], g_entity[0x400], g_node[0x200], g_body[0x200], g_world[0x200], g_shape[0x100];
static BYTE g_animation[0x200], g_animation_state[0x10], g_leader[0x200], g_leader_state[0x20], g_size[0x80], g_party[0x200], g_running_world[0x100];
static BYTE g_frame[0x100], g_wall[0x100], g_mounts[64];
alignas(16) static BYTE g_wall_node[0x200];
static void* g_kinds[32];
static DWORD g_now = 100000;
static DWORD WINAPI Clock() { return g_now; }

static void Matrix(void* p, size_t ofs) { for (int i = 0; i < 4; ++i) At<float>(p, ofs + i * 0x14) = 1; }
static V& Place() { return At<V>(g_node, 0x18); }
static DWORD& Collides() { return At<DWORD>(g_shape, 0x2c); }

static void Character(V at) {
    for (BYTE* p : {g_controller, g_node, g_body, g_world}) memset(p, 0, 0x200);
    memset(g_entity, 0, sizeof(g_entity));
    memset(g_shape, 0, sizeof(g_shape));
    for (void*& k : g_kinds) k = reinterpret_cast<void*>(&Kind);
    BYTE* c = g_controller;
    At<uintptr_t>(c, 0) = GameAddr(0x6c8644);
    At<void*>(c, 0x10) = g_entity;
    At<float>(c, 0x24) = At<float>(c, 0x28) = At<float>(c, 0x2c) = At<float>(c, 0x30) = 1;
    At<float>(c, 0x4c) = 9.8f;
    At<float>(c, 0xa4) = -1;
    c[0xbe] = 0x28;
    c[0xbf] = 2;
    At<void*>(g_entity, 0x2c) = g_kinds;
    At<void*>(g_entity, 0x44) = g_node;
    At<void*>(g_entity, 0x4c) = g_size;
    At<float>(g_size, 0x60) = 0.4f;
    At<void*>(g_entity, 0x60) = g_shape;
    At<void*>(g_entity, 0x80) = g_controller;
    At<void*>(g_entity, 0x94) = g_leader;
    At<void*>(g_entity, 0x130) = g_animation;
    At<void*>(g_animation, 0xf8) = g_animation_state;
    g_animation_state[2] = 1;
    At<short>(g_leader, 0x16a) = 1;
    At<void*>(g_leader, 0x3c) = g_leader_state;
    g_leader_state[0xb] = 1;
    Collides() = 0xf;
    At<void*>(g_shape, 0x10) = g_entity;
    At<V>(g_shape, 0x78) = {0.4f, 0.9f, 0.4f};
    At<void*>(g_node, 0x10) = g_entity;
    Place() = at;
    Matrix(g_node, 0x30);
    Matrix(g_body, 0xa0);
    At<V>(g_node, 0x70) = {1, 1, 1};
    At<void*>(g_node, 0x8c) = g_body;
    g_node[0xb8] = 1;
    g_body[0x1c] = 1;
    At<float>(g_body, 0x24) = At<float>(g_body, 0x2c) = 0.9f;
    At<void*>(g_body, 0x100) = g_node + 4;
    At<void*>(g_party, 0x90) = g_entity;
    At<int>(g_party, 0xcc) = 1;
    At<void*>(g_running_world, 0xc) = g_running_world;
}

// A frame of the game, then the start of the next.
static void Frame(float fps = 60, bool patch = true) {
    float state[8] = {};
    state[2] = state[3] = 1 / fps;
    void* s = state;
    const uintptr_t update = GameAddr(0x4c3200), collide = GameAddr(0x432320);
    __asm {
        push s
        lea eax, g_controller
        call update
    }
    void** table = At<void**>(g_controller, 0);
    reinterpret_cast<void(__thiscall*)(void*)>(table[16])(g_controller);
    __asm {
        lea eax, g_body
        push eax
        lea eax, g_world
        push eax
        call collide
    }
    static float rest = 0;
    rest += 1000 / fps;
    g_now += static_cast<DWORD>(rest);
    rest -= std::floor(rest);
    if (patch) UpdateRecovery();
}
static void Frames(int n, float fps = 60, bool patch = true) { while (n-- > 0) Frame(fps, patch); }

static LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    printf("FAIL crash %08lX at game address %08X\n", e->ExceptionRecord->ExceptionCode, (unsigned)(e->ContextRecord->Eip - g_image_base + game::kImageBase));
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 1);
    return 0;
}

// The first wall of the shadow world: 3 by 17 cells, 7.33 high, at z 0. The
// lower floor is before it, the upper one behind it; the level ends beyond.
constexpr int kWidth = 3, kHeight = 17;
constexpr float kTop = kHeight * 0.431f;
static void Level() {
    g_level.clear();
    Quad(1, {-9, 0, 0}, {9, 0, 0}, {9, 0, 9}, {-9, 0, 9}, {0, 1, 0});
    Quad(1, {-9, kTop, -9}, {9, kTop, -9}, {9, kTop, 0}, {-9, kTop, 0}, {0, 1, 0});
    memset(g_frame, 0, sizeof(g_frame));
    memset(g_wall_node, 0, sizeof(g_wall_node));
    memset(g_mounts, 0, sizeof(g_mounts));
    Matrix(g_wall_node, 0x30);
    At<void*>(g_frame, 0x10) = g_wall;
    At<void*>(g_wall, 0x44) = g_wall_node;
    At<void*>(g_frame, 0x64) = g_mounts;
    g_frame[0x70] = kWidth;
    g_frame[0x71] = kHeight;
    g_frame[0x72] = 1;
    g_frame[0x74] = 0x61;
}
static void Mount(int row) { for (int c = row * kWidth; c < (row + 1) * kWidth; ++c) g_mounts[c >> 3] |= 1 << (c & 7); }
static void*& Current() { return *reinterpret_cast<void**>(GameAddr(game::kClimbFrame)); }

// As 0x4d4ea0 and the states after it leave things.
static void Climb(V at, int row, float yaw_back) {
    Current() = g_frame;
    Collides() &= ~7u;
    g_controller[0xbf] &= ~2;
    for (int state : {1, 3, 4, 7, 9, 7}) {
        At<int>(g_frame, 0x68) = state;
        Frames(5);
    }
    At<float>(g_node, 0x30) = At<float>(g_node, 0x58) = yaw_back;
    Place() = at;
    g_node[0xb8] = 1;
    ++At<WORD>(g_node, 0xba);
    g_frame[0x73] = static_cast<BYTE>(row);
}
static void Leave() {  // 0x4d54b6, then 0x4d5e9e
    At<int>(g_frame, 0x68) = 0xb;
    Collides() = (Collides() & ~5u) | 2;
    Frames(5);
    At<int>(g_frame, 0x68) = 0xd;
    g_controller[0xbf] |= 2;
}
static void Finish() {  // 0x4d5230
    At<int>(g_frame, 0x68) = 0;
    Current() = nullptr;
    Collides() |= 7;
    g_controller[0xbf] |= 2;
}

// Gets off with the feet this much below the floor; where it ends.
static V GetOff(bool up, float below, bool patch, float fps = 60, int row = -100) {
    Level();
    Mount(0);
    Mount(kHeight - 1);
    Character({0, 0, 1});
    Frames(90, fps, patch);
    Climb({0, (up ? kTop : 0) - below, up ? -1.0f : 1.0f}, row > -100 ? row : up ? kHeight - 5 : 0, -1);
    Leave();
    Frames(20, fps, patch);
    Finish();
    Frames(300, fps, patch);
    return Place();
}

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP recovery: pass the path of SUDEKI.exe\n");
        return 2;
    }
    SetUnhandledExceptionFilter(&OnCrash);
    g_cfg.log = 0;
    g_image_base = reinterpret_cast<uintptr_t>(image);
    if (!FillImports(image)) {
        printf("SKIP recovery: d3dx9_30.dll is missing\n");
        return 2;
    }
    Jump(0x5c90a0, reinterpret_cast<void*>(&Near));
    Jump(0x432a80, reinterpret_cast<void*>(&Nothing4));  // triggers
    Jump(0x40d6f0, reinterpret_cast<void*>(&Nothing1));  // listeners of the node
    const BYTE root[] = {0xd9, 0xfa, 0xc3};              // fsqrt; the runtime's own needs its start-up
    Write(0x68fd60, root, sizeof(root));
    HookImport(GetModuleHandleW(nullptr), "KERNEL32.dll", "GetTickCount", reinterpret_cast<void*>(&Clock));
    void* party = g_party;
    void* world = g_running_world;
    Write(game::kPlayers, &party, 4);
    Write(game::kWorld, &world, 4);
    void* none = nullptr;
    Write(game::kClimbFrame, &none, 4);

    // Off: as the original. Near the floor the feet are pushed up; deeper the fall never ends.
    g_cfg.fall_recovery = 0;
    InstallRecovery();
    for (bool up : {false, true}) {
        const float floor = up ? kTop : 0;
        CHECK(std::fabs(GetOff(up, 0.4f, true).y - floor) < 0.05f);
        const V lost = GetOff(up, 1.2f, true);
        printf("original, %s end, feet 1.2 below the floor: %.1f after 5 s\n", up ? "upper" : "lower", lost.y);
        CHECK(lost.y < (up ? kTop : 0) - 40);
    }

    g_cfg.fall_recovery = 1;
    CHECK(CheckRecoveryCode());
    InstallRecovery();
    for (float fps : {30.0f, 60.0f, 144.0f}) {
        for (bool up : {false, true}) {
            const float floor = up ? kTop : 0;
            for (float below : {-0.1f, 0.0f, 0.2f, 0.4f, 0.55f, 0.7f, 0.9f, 1.2f, 2.0f, 2.6f, 5.0f}) {
                const V end = GetOff(up, below, true, fps);
                if (std::fabs(end.y - floor) >= 0.05f) printf("%s end, %.2f below, %.0f fps: %.2f %.2f %.2f\n", up ? "upper" : "lower", below, fps, end.x, end.y, end.z);
                CHECK(std::fabs(end.y - floor) < 0.05f);
                CHECK(up ? end.z < 0 : end.z > 0);
            }
            // What the game manages itself is left alone.
            for (float below : {0.0f, 0.2f, 0.4f}) {
                const V with = GetOff(up, below, true, fps), without = GetOff(up, below, false, fps);
                CHECK(with.x == without.x && with.y == without.y && with.z == without.z);
            }
        }
        // Got on from above: the lowest row is -1, the one at the upper end is 11.
        CHECK(std::fabs(GetOff(false, 1.2f, true, fps, -1).y) < 0.05f);
        CHECK(std::fabs(GetOff(true, 1.2f, true, fps, kHeight - 6).y - kTop) < 0.05f);
    }

    // A ledge in the middle, left on the way down: not taken for the upper end.
    Level();
    Mount(0);
    Mount(6);
    Mount(7);
    Quad(1, {-9, 6 * 0.431f, 0}, {9, 6 * 0.431f, 0}, {9, 6 * 0.431f, 2}, {-9, 6 * 0.431f, 2}, {0, 1, 0});
    Character({0, 0, 1});
    Frames(90);
    Climb({0, 6 * 0.431f - 0.1f, 1}, 6, -1);
    Leave();
    Frames(20);
    Finish();
    Frames(120);
    CHECK(std::fabs(Place().y - 6 * 0.431f) < 0.05f);

    // No floor where it gets off: to the end of the climb first, then to the start.
    Level();
    Mount(0);
    Character({3, 0, 1.5f});
    Frames(90);
    g_level.clear();
    Quad(1, {2, 0, 0}, {9, 0, 0}, {9, 0, 9}, {2, 0, 9}, {0, 1, 0});
    Climb({0, 0, 1}, 0, -1);
    Leave();
    Frames(20);
    Finish();
    Frames(300);
    CHECK(std::fabs(Place().y) < 0.05f && std::fabs(Place().x - 3) < 0.05f);

    // Broken off in the middle: no collision and no weight in the original.
    Level();
    Mount(0);
    Character({1, 0, 1});
    Frames(90);
    Climb({1, 3, 0.2f}, 7, -1);
    Frames(3);
    Current() = nullptr;
    Frames(60);
    CHECK((Collides() & 7) == 7 && (g_controller[0xbf] & 2) && std::fabs(Place().y) < 0.05f);

    // Through a hole without having climbed.
    Level();
    Character({1, 0, 2});
    Frames(90);
    g_level.clear();
    Frames(110);  // 18 m
    CHECK(Place().y < -15);
    g_control = false;  // a cutscene or a menu
    Frames(60);
    CHECK(Place().y < -22);
    g_control = true;
    Level();
    Frames(60);
    CHECK(std::fabs(Place().y) < 0.05f && std::fabs(Place().x - 1) < 0.05f);
    // The last place is over the hole itself: the one before it.
    Character({-5, 0, 2});
    UpdateRecovery();
    Frames(90);
    Place().x = 5;
    g_node[0xb8] = 1;
    ++At<WORD>(g_node, 0xba);
    Frames(62);
    g_level.clear();
    Quad(1, {-9, 0, 0}, {0, 0, 0}, {0, 0, 9}, {-9, 0, 9}, {0, 1, 0});
    Frames(600);
    CHECK(std::fabs(Place().y) < 0.05f && Place().x < 0);
    // A fall that ends is no concern of ours.
    Level();
    Character({0, 15, 2});
    Frames(200);
    CHECK(std::fabs(Place().y) < 0.05f);
    // Without weight (scripts, lifts) nothing happens.
    g_controller[0xbf] &= ~2;
    Place().y = -30;
    g_node[0xb8] = 1;
    ++At<WORD>(g_node, 0xba);
    Frames(60);
    CHECK(Place().y == -30);
    // Loading: nobody there.
    At<int>(g_party, 0xcc) = 0;
    UpdateRecovery();
    printf("%s recovery: %d checks, %d failed\n", g_failed ? "FAIL" : "PASS", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
