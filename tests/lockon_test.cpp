// Offline check of the Lock On mod (mods/LockOn).
//   build\lockon_test.exe <path to SUDEKI.exe> [alone | last]
// Runs next to the other mods of this repository, loaded in the order of their
// names; "last" loads this one behind them, "alone" leaves them out.
// Maps the game's image and drives its own code: the update of the controls
// (0x427cf0), the walking code (0x428b00, 0x4dae80), the list of enemies
// (0x434c20), the target (0x4b9610, 0x4b9680, 0x4b9ab0, 0x4b9d20), the
// movement of the walking animation (0x4c3650, 0x4c3500) and the turning of
// the camera (0x47ccd0, 0x556f70). Characters, animation and events are made up.
#include "../mods/LockOn/lock_on.cpp"

#include <string>
#include <vector>

static int g_failed, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

static BYTE* g_image;
static void* __cdecl TestAddress(unsigned rva) { return g_image + rva; }
static BOOL __cdecl TestWrite(void* at, const void* bytes, unsigned size) {
    DWORD old;
    if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    memcpy(at, bytes, size);
    FlushInstructionCache(GetCurrentProcess(), at, size);
    return TRUE;
}
static std::string g_log;
static void __cdecl TestLog(const char* format, ...) {
    char line[512];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(line, _TRUNCATE, format, args);
    va_end(args);
    g_log += line, g_log += '\n';
}
static bool Logged(const char* text) { return g_log.find(text) != std::string::npos; }
static void __cdecl OtherFrame(SudekiFixFrameCallback, void*) {}
static BOOL __cdecl OtherOption(const SudekiFixApi*, const SudekiFixOption*) { return TRUE; }
static SudekiFixApi g_other_api;
static bool LoadOther(const wchar_t* name) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    *(wcsrchr(path, L'\\') + 1) = 0;
    wcscat_s(path, name);
    HMODULE dll = LoadLibraryW(path);
    const auto init = dll ? reinterpret_cast<BOOL(__cdecl*)(const SudekiFixApi*)>(GetProcAddress(dll, "SudekiFixModInit")) : nullptr;
    return init && init(&g_other_api);
}
static int __cdecl TestInt(const SudekiFixApi*, const char*, int fallback) { return fallback; }
static BOOL __cdecl TestSet(const SudekiFixApi*, const char*, int) { return TRUE; }
static int g_options;
static BOOL __cdecl TestOption(const SudekiFixApi*, const SudekiFixOption* o) {
    CHECK(o->name && o->info && o->labels && o->changed && o->user && (o->max - o->min) % o->step == 0);
    ++g_options;
    return TRUE;
}
static void __cdecl TestDraw(const SudekiFixApi*, int, IDirect3DDevice9*, const wchar_t*, const SudekiFixTextStyle*) {}

static LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    printf("FAIL crash %08lX at game address %08X, access %08lX, after %d checks\n", e->ExceptionRecord->ExceptionCode,
           (unsigned)(e->ContextRecord->Eip - (DWORD)g_image + 0x400000), (unsigned long)e->ExceptionRecord->ExceptionInformation[1], g_checks);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 1);
    return 0;
}
static void Jump(unsigned va, void* to) {
    BYTE code[5] = {0xE9};
    At<int>(code, 1) = static_cast<int>(static_cast<BYTE*>(to) - static_cast<BYTE*>(Va(va)) - 5);
    TestWrite(Va(va), code, 5);
}
static void Put(unsigned va, const void* value) { TestWrite(Va(va), &value, 4); }

// ------------------------------------------------------------ stand-ins
static float* WINAPI Normalize(float* out, const float* v) {
    const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int i = 0; i < 3; ++i) out[i] = n > 0 ? v[i] / n : 0;
    return out;
}
static float* WINAPI TransformCoord(float* out, const float* v, const float* m) {
    const float x = v[0], y = v[1], z = v[2];
    for (int i = 0; i < 3; ++i) out[i] = x * m[i] + y * m[4 + i] + z * m[8 + i] + m[12 + i];
    return out;
}
// As documented for D3DXMatrixRotationAxis; only the vertical axis is needed.
static float* WINAPI RotationAxis(float* m, const float* axis, float angle) {
    CHECK(axis[0] == 0 && axis[1] == 1 && axis[2] == 0);
    const float c = std::cos(angle), s = std::sin(angle);
    const float rows[16] = {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, 0, 1};
    std::copy(rows, rows + 16, m);
    return m;
}
static XINPUT_GAMEPAD g_pad;
static DWORD WINAPI PadState(DWORD, XINPUT_STATE* s) { s->Gamepad = g_pad; return ERROR_SUCCESS; }
static __declspec(naked) void Ret4Stub() { __asm { ret 4 } }
static __declspec(naked) void NothingStub() { __asm { ret } }
static __declspec(naked) void FalseStub() { __asm { xor eax, eax } __asm { ret } }
static __declspec(naked) void False4Stub() { __asm { xor eax, eax } __asm { ret 4 } }
static int __cdecl Fine(double) { return 1; }

struct Event { int action, unused, pressed; float value; int unused2; short player, unused3; };
static std::vector<Event> g_queue;
static void __cdecl Deliver(void* listener) {
    std::vector<Event> queue;
    queue.swap(g_queue);
    for (Event& e : queue) reinterpret_cast<void(__thiscall*)(void*, void*)>((*static_cast<void***>(listener))[0])(listener, &e);
}
static __declspec(naked) void DeliverStub() {  // 0x408690: edi = listener
    __asm { pushad } __asm { push edi } __asm { call Deliver } __asm { add esp, 4 } __asm { popad } __asm { ret }
}

// ------------------------------------------------------------ characters
struct Name4 { int users; const char* text; };
static int __fastcall Kind(void*) { return 3; }
static void* g_kind_table[8] = {nullptr, nullptr, nullptr, nullptr, &Kind};
struct Being {
    BYTE entity[0x200] = {}, node[0x200] = {}, arbiter[0x400] = {}, body[0x100] = {}, item[0x200] = {}, move[0x200] = {}, turning[0x100] = {},
         targeter[0x400] = {}, animation[0x200] = {}, clip[0x20] = {}, skill[0x100] = {};
    Name4 name = {1, "MON_Test"};
    Being() {
        At<void*>(entity, 0x2c) = g_kind_table;
        At<void*>(entity, kName) = &name, At<void*>(entity, kNode) = node, At<void*>(entity, 0x4c) = body, At<void*>(entity, 0x60) = body;
        At<void*>(entity, kMovement) = move, At<void*>(entity, kTurning) = turning, At<void*>(entity, kArbiter) = arbiter;
        At<void*>(entity, 0x94) = animation, At<void*>(entity, kTargeter) = targeter, At<void*>(entity, 0xd8) = skill;
        At<void*>(animation, 0x3c) = clip;
        for (BYTE* part : {node, turning, arbiter, move, targeter}) At<void*>(part, kOwner) = entity;
        At<float>(body, 0x60) = 0.5f;
        item[0xf4] = 1;
        At<float>(item, 0xc) = 0.5f;
        At<void*>(item, 0x100) = node + 4;
        for (int i = 0; i < 3; ++i) At<float>(node, 0x70 + i * 4) = 1;
        for (int i = 0; i < 4; ++i) At<float>(node, 0xc0 + i * 20) = 1;
        At<WORD>(targeter, 0x62) = 0;  // "Lockon auto break radius" of PC_TAL and PC_BUKI in SOLData.baf
        At<DWORD>(targeter, kKinds) = 0x2000008;
        targeter[kFlags] = 2;
        move[0xbe] = 8;
        Face(0, -1);
    }
    float& X() { return At<float>(node, kPosition); }
    float& Z() { return At<float>(node, kPosition + 8); }
    float* Facing() { return &At<float>(node, kFacing); }
    void Place(float x, float z) { X() = At<float>(node, 0xf0) = x, Z() = At<float>(node, 0xf8) = z; }
    void Face(float x, float z) {
        float* m = &At<float>(node, 0xc0);
        const float rows[3][3] = {{-z, 0, x}, {0, 1, 0}, {x, 0, z}};
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) m[r * 4 + c] = rows[r][c];
        for (int i = 0; i < 3; ++i) Facing()[i] = rows[2][i];
    }
};

static void Animate(void* move, float* step) {
    void* fn = Va(0x4c3650);
    __asm {
        push esi
        push edi
        push ebx
        mov eax, step
        push move
        call fn
        pop ebx
        pop edi
        pop esi
    }
}
static void UpdateTargeter(void* targeter) {
    void* fn = Va(0x4b9ab0);
    __asm {
        pushad
        mov esi, targeter
        call fn
        popad
    }
}

// The camera: 6 m behind, turned by the game's own code for the player's input.
static float g_camera_at[3];
static Being* g_hero;
static BYTE g_view_node[0x200], g_view[0x200], g_data[0x600];
static float g_seen_yaw;
static float g_percent = 1;  // the speed setting of SudekiFix 0.15.0, which scales the input around the update
static void Look() {
    float* f = &At<float>(g_view_node, kNodeForward);
    f[0] = g_hero->X() - g_camera_at[0], f[1] = 0, f[2] = g_hero->Z() - g_camera_at[2];
    Normalize(f, f);
    g_camera_at[0] = g_hero->X() - f[0] * 6, g_camera_at[2] = g_hero->Z() - f[2] * 6;
    std::copy(g_camera_at, g_camera_at + 3, &At<float>(g_view_node, kNodePlace));
    At<float>(g_data, kDataTarget) = g_hero->X(), At<float>(g_data, kDataTarget + 8) = g_hero->Z();
}
static void __fastcall Camera(void* self, void*, void* camera, void* data, float seconds) {
    const float input = g_seen_yaw = At<float>(camera, kYaw);
    At<float>(camera, kYaw) = input * g_percent;
    BYTE set[0x220] = {};
    void* state[8] = {camera, data};
    At<float>(state, 8) = seconds;
    At<float>(set, 0x14) = 1;
    At<float>(set, 0x30) = g_hero->X(), At<float>(set, 0x38) = g_hero->Z();
    std::copy(g_camera_at, g_camera_at + 3, &At<float>(set, 0x40));
    float rate = 0, angle = 0;
    if (reinterpret_cast<bool(__thiscall*)(void*, void*, void*, float*, float*)>(At<void**>(self, 0)[29])(self, state, set, &rate, &angle)) {
        void* fn = Va(0x556f70);
        void* at = set;
        __asm {
            push esi
            mov esi, at
            push angle
            call fn
            pop esi
        }
        std::copy_n(&At<float>(set, 0x40), 3, g_camera_at);
    }
    At<float>(camera, kYaw) = input;
    Look();
}

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) { printf("usage: lockon_test <SUDEKI.exe> [alone | last]\n"); return 2; }
    SetUnhandledExceptionFilter(&OnCrash);
    g_image = reinterpret_cast<BYTE*>(image);
    SudekiFixApi api = {};
    api.api_version = 1, api.struct_size = sizeof(api);
    api.game_dir = L"Z:\\none\\";
    api.log = &TestLog, api.get_int = &TestInt, api.set_int = &TestSet;
    api.game_address = &TestAddress, api.write_memory = &TestWrite, api.add_option = &TestOption;
    api.add_frame_callback = &OtherFrame, api.draw_text = &TestDraw;
    g_api = &api;
    g_other_api = api;
    g_other_api.add_option = &OtherOption;
    const bool alone = argc > 2 && !wcscmp(argv[2], L"alone"), last = argc > 2 && !wcscmp(argv[2], L"last");
    for (unsigned table : kCameras) Put(table + 12, &Camera);

    // Unknown code: nothing is changed.
    const BYTE first = *static_cast<BYTE*>(Va(0x4b9680)), odd = 0x90;
    TestWrite(Va(0x4b9680), &odd, 1);
    CHECK(!SudekiFixModInit(&api) && g_options == 0 && Logged("game code at 004B9680") && Logged("lock on: OFF"));
    CHECK(*static_cast<BYTE*>(Va(0x4c3500)) == 0x55 && At<void*>(Va(kCameras[1]), 12) == &Camera);
    TestWrite(Va(0x4b9680), &first, 1);
    g_log.clear();

    if (!alone) CHECK(LoadOther(L"combo_assist.dll"));
    if (last) CHECK(LoadOther(L"skill_aim.dll") && LoadOther(L"walk_speed.dll"));
    CHECK(SudekiFixModInit(&api) && g_options == 2 && Logged("lock on 1.1: ready"));
    if (!alone && !last) CHECK(LoadOther(L"skill_aim.dll") && LoadOther(L"walk_speed.dll"));
    if (!alone) CHECK(Logged("skill aim 1.") && Logged(": ready, right stick") && !Logged("unexpected") && !Logged("OFF"));

    // The stand-in turns the way the real function does.
    if (HMODULE d3dx = LoadLibraryW(L"d3dx9_30.dll")) {
        const auto real = reinterpret_cast<decltype(&RotationAxis)>(GetProcAddress(d3dx, "D3DXMatrixRotationAxis"));
        const float up[3] = {0, 1, 0};
        float m[16], n[16];
        real(m, up, 0.7f), RotationAxis(n, up, 0.7f);
        for (int i = 0; i < 16; ++i) CHECK(std::fabs(m[i] - n[i]) < 1e-5f);
    }

    DWORD old;
    VirtualProtect(Va(0x7c0000), 0x4a000, PAGE_READWRITE, &old);
    Put(0x69a2b0, &Normalize), Put(0x69a2b4, &TransformCoord), Put(0x69a2b8, &RotationAxis), Put(0x69a268, &PadState);
    Jump(0x510d40, &Ret4Stub);
    Jump(0x4286c0, &Ret4Stub);
    Jump(0x408690, &DeliverStub);
    Jump(0x4dbc20, &FalseStub);
    Jump(0x4dba40, &False4Stub);
    Jump(0x4dc720, &NothingStub);
    Jump(0x4ba1c0, &NothingStub);  // the target the game picks by itself
    Jump(0x649b39, reinterpret_cast<void*>(&Fine));

    static BYTE pad[0x400], view[0x100], group[0x200], input[0x100], screen[0x100], tuning[0x1000], world[0x100], info[0x20], self[0x10];
    static Being hero, partner, a, b, c;
    g_hero = &hero;
    hero.name.text = "PC_Tal", partner.name.text = "PC_Buki";
    a.name.text = "A", b.name.text = "B", c.name.text = "C";
    void* list[] = {a.item, b.item, c.item};
    At<void*>(world, 0x88) = list, At<int>(world, 0x80) = 3;
    *static_cast<void**>(Va(0x808dd4)) = world;
    *static_cast<void**>(Va(0x808da4)) = pad;
    *static_cast<void**>(Va(0x808da8)) = view;
    *static_cast<void**>(Va(0x808d8c)) = input;
    *static_cast<void**>(Va(0x808d94)) = group;
    *static_cast<void**>(Va(0x808d10)) = screen;
    *static_cast<void**>(Va(0x808dd0)) = tuning;
    At<void*>(group, kMembers) = hero.entity, At<void*>(group, kMembers + kMemberSize) = partner.entity;
    At<void*>(pad, 0) = Va(0x6c9f5c);
    At<void*>(pad, 0x2c) = Va(0x6c9f84);
    At<int>(pad, 0x50) = 0x29, At<int>(pad, 0x68) = 0x28;
    At<int>(pad, 0x80) = At<int>(pad, 0x84) = 1;
    At<int>(pad, 0x88) = -1;
    At<float>(pad, 0x1b8) = 1;
    At<float>(pad, 0x1d8) = At<float>(pad, 0x1dc) = At<float>(pad, 0x1e0) = -1;
    pad[0x1c7] = pad[0x1ca] = 1;
    for (int i = 0; i < 4; ++i) At<float>(pad, 0x1f0 + i * 20) = 1;
    At<void*>(pad, kPadEntity) = hero.entity;
    for (Being* p : {&hero, &partner}) At<DWORD>(p->arbiter, kStates) = 2, p->arbiter[kWeapon] = 0x10, p->arbiter[kLocks] = 2;
    At<void*>(hero.skill, 0x3c + 2 * 4) = info;
    At<int>(info, 0xc) = 5, At<int>(hero.skill, 0x70) = 2;
    // The game's own camera values: 35 and 39 degrees per second times -3.5.
    At<float>(g_data, kNear) = 6, At<float>(g_data, kFar) = 10;
    At<float>(g_data, kSpeedNear) = 35 * kDegree, At<float>(g_data, kSpeedFar) = 39 * kDegree, At<float>(g_data, kUserScale) = -3.5f;
    At<void*>(g_view, kCameraNode) = g_view_node;
    At<void*>(self, 0) = Va(kCameras[1]);

    float dt = 1.0f / 60;
    float& speed = At<float>(hero.move, 0x24);
    float& time_left = At<float>(pad, kTimeLeft);
    DWORD& states = At<DWORD>(hero.arbiter, kStates);
    BYTE state[0x20] = {};
    auto frame = [&] {
        At<float>(state, 0xc) = dt;
        const float* f = &At<float>(g_view_node, kNodeForward);
        float* m = &At<float>(pad, 0x1f0);
        m[0] = -f[2], m[2] = f[0], m[8] = f[0], m[10] = f[2];
        reinterpret_cast<void(__thiscall*)(void*, void*)>((*reinterpret_cast<void***>(pad))[1])(pad, state);
        UpdateTargeter(hero.targeter);
        // The character turns, 540 degrees a second, then walks 3 m a second.
        const float* wanted = &At<float>(hero.turning, 0x3c);
        if (wanted[0] != 0 || wanted[2] != 0) {
            float x = hero.Facing()[0], z = hero.Facing()[2];
            Rotate(x, z, std::clamp(Angle(x, z, wanted[0], wanted[2]), -540 * kDegree * dt, 540 * kDegree * dt));
            hero.Face(x, z);
        }
        for (int i = 0; i < 3; ++i) At<float>(hero.move, 0x34 + i * 4) = 0;
        float step[3] = {0, 0, speed * 3 * dt};
        Animate(hero.move, step);
        hero.Place(hero.X() + At<float>(hero.move, 0x34), hero.Z() + At<float>(hero.move, 0x3c));
        reinterpret_cast<CameraFn>(static_cast<void**>(Va(kCameras[1]))[3])(self, g_view, g_data, dt);
        if (!(time_left > 0)) pad[0x1d0] |= 2;
    };
    auto run = [&](float seconds) { for (int i = 0, n = static_cast<int>(seconds / dt + 0.5f); i < n; ++i) frame(); };
    auto left = [&](float x, float y) {
        g_pad.sThumbLX = static_cast<SHORT>(x * 32767), g_pad.sThumbLY = static_cast<SHORT>(y * 32767);
        g_queue.push_back({0x29, 0, x != 0, x, 0, 0, 0});
        g_queue.push_back({0x28, 0, y != 0, y, 0, 0, 0});
    };
    auto right = [&](float x) { g_pad.sThumbRX = static_cast<SHORT>(x * 32767), At<float>(g_view, kYaw) = x; };
    auto button = [&](int action) {
        g_queue.push_back({action, 0, 1, 1, 0, 0, 0});
        run(0.3f);  // held for a moment
        g_queue.push_back({action, 0, 0, 0, 0, 0, 0});
        run(0.1f);
    };
    auto combat = [&](bool on) { group[kInCombat] = on, pad[0x1d0] = on ? 0x0b : 0x0f; };
    auto target = [&] { return Locked(hero.entity); };
    auto distance = [&](Being& e) { return std::hypot(e.X() - hero.X(), e.Z() - hero.Z()); };
    auto off = [&](Being& e, const float* way) { return std::fabs(Angle(way[0], way[2], e.X() - hero.X(), e.Z() - hero.Z())) / kDegree; };
    const float* ahead = &At<float>(g_view_node, kNodeForward);
    auto reset = [&] {
        g_pad = {}, g_queue.clear();
        left(0, 0), right(0);
        for (Being* e : {&a, &b, &c}) At<DWORD>(e->arbiter, kStates) = 0;
        combat(false), time_left = -1, states = 2, hero.skill[0x6c] = 0, view[0xa0] = 0;
        frame();
        CHECK(!g_lock.entity && !target() && !target());
        hero.Place(0, 0), hero.Face(0, -1);
        At<float>(hero.turning, 0x3c) = 0, At<float>(hero.turning, 0x44) = -1;
        g_camera_at[0] = 0, g_camera_at[2] = 6;
        Look();
        a.Place(0, -5), b.Place(4, -5), c.Place(-5, -4);
        combat(true);
    };

    for (int button_action : {0x3c, 0x3d}) {
        // Outside of combat the button stays the game's.
        reset();
        combat(false);
        button(button_action);
        CHECK(!g_lock.entity && !target());
        // In combat it locks on, once for each press.
        combat(true);
        g_log.clear();
        button(button_action);
        CHECK(target() == a.entity && Logged("PC_Tal locked on to A, 5.0 m"));
        run(1);
        CHECK(target() == a.entity);
        button(button_action);
        CHECK(!g_lock.entity && !target() && !(hero.targeter[kFlags] & 1) && Logged("released, button"));
    }

    // Not locked: the original way of walking, and nothing done to the camera.
    reset();
    left(1, 0), run(0.5f);
    CHECK(hero.X() > 1 && hero.Facing()[0] > 0.9f && g_seen_yaw == 0);
    right(0.9f), frame();
    CHECK(g_seen_yaw == 0.9f);

    // Circling, at several frame rates: the distance stays, the character faces the enemy, the camera is behind it.
    for (int fps : {30, 60, 144, 240}) {
        for (int side : {1, -1}) {
            dt = 1.0f / fps;
            reset();
            button(0x3c);
            left(static_cast<float>(side), 0);
            float turned = 0, before = std::atan2(hero.X() - a.X(), hero.Z() - a.Z());
            float worst_way = 0, worst_face = 0, worst_view = 0;
            for (int i = 0; i < fps * 12; ++i) {
                frame();
                const float now = std::atan2(hero.X() - a.X(), hero.Z() - a.Z());
                turned += std::remainder(now - before, 2 * kPi), before = now;
                worst_way = std::max(worst_way, std::fabs(distance(a) - 5));
                worst_face = std::max(worst_face, off(a, hero.Facing()));
                worst_view = std::max(worst_view, off(a, ahead));
            }
            CHECK(target() == a.entity && worst_way < 0.05f && worst_face < 3 && worst_view < 20);
            CHECK(turned * side > 380 * kDegree && std::fabs(speed - 1) < 0.01f);  // all the way round: to the right is counter-clockwise from above
        }
    }
    dt = 1.0f / 60;
    // Towards the enemy and away from it, always facing it.
    reset();
    button(0x3c);
    left(0, -1), run(1);
    CHECK(std::fabs(distance(a) - 8) < 0.1f && off(a, hero.Facing()) < 1);
    left(0, 1), run(2);
    CHECK(std::fabs(distance(a) - 2) < 0.15f && off(a, hero.Facing()) < 1);
    left(0, 0), run(0.5f);
    CHECK(speed == 0 && std::fabs(distance(a) - 2) < 0.15f);
    CHECK(At<float>(pad, 0x5c) == 0 && At<float>(pad, 0x74) == 0);
    // The enemy walks: the character turns after it on the spot, and so does the camera.
    a.Place(6, 1), run(2);
    CHECK(off(a, hero.Facing()) < 1 && off(a, ahead) < 7);

    // The camera comes round from any side and at any setting; 0 leaves it to the player.
    for (int follow = 0; follow <= 3; ++follow) {
        for (int inverted : {0, 1}) {
            *static_cast<BYTE*>(Va(0x7c2fe4)) = static_cast<BYTE>(inverted);
            g_follow = follow;
            for (float percent : {0.1f, 5.0f, 1.0f}) {
            g_percent = percent;
            reset();
            hero.Face(1, 0), At<float>(hero.turning, 0x3c) = 1, At<float>(hero.turning, 0x44) = 0;
            g_camera_at[0] = -6, g_camera_at[2] = -1;
            Look();
            a.Place(-4, 0.5f), b.Place(50, 50), c.Place(50, 50);
            button(0x3c);
            right(0.9f), frame();
            CHECK((g_seen_yaw == 0.9f) == (follow == 0));
            right(0), run(4);
            CHECK(target() == a.entity && (follow ? off(a, ahead) < 7 : off(a, ahead) > 90));
            CHECK(At<float>(g_view, kYaw) == 0 && !g_fed);
            }
        }
    }
    *static_cast<BYTE*>(Va(0x7c2fe4)) = 0;
    g_follow = 2;

    // Another target with the right stick, once for each push.
    reset();
    button(0x3c);
    CHECK(target() == a.entity);
    right(1), run(0.5f);
    CHECK(target() == b.entity && off(b, hero.Facing()) < 1);
    right(0), frame(), right(-1), run(0.5f);
    CHECK(target() == a.entity);
    right(0), frame(), right(-1), run(0.5f);
    CHECK(target() == c.entity);
    right(0), frame();
    At<float>(g_view, kYaw) = 3, run(0.2f), At<float>(g_view, kYaw) = 0, run(0.5f);  // the mouse
    CHECK(target() == a.entity);
    At<float>(g_view, kYaw) = 0.2f, run(2), At<float>(g_view, kYaw) = 0;              // hardly moved
    CHECK(target() == a.entity);
    // Nobody on that side: stays.
    b.Place(50, 50), c.Place(50, 50);
    right(1), run(0.2f);
    CHECK(target() == a.entity);

    // Death: the next one, then nothing.
    reset();
    button(0x3c);
    At<DWORD>(a.arbiter, kStates) = 0x8000, run(0.1f);
    CHECK(target() == b.entity || target() == c.entity);
    At<DWORD>(b.arbiter, kStates) = 0x4000, run(0.1f);
    CHECK(target() == c.entity);
    g_log.clear();
    At<DWORD>(c.arbiter, kStates) = 0x8000, run(0.1f);
    CHECK(!g_lock.entity && !target() && Logged("no enemy left"));
    // Too far away; and nobody within reach
    reset();
    b.Place(50, 50), c.Place(50, 50);
    button(0x3c);
    g_log.clear();
    a.Place(0, -19), run(1);
    CHECK(target() == a.entity);
    a.Place(hero.X(), hero.Z() - 23), run(0.1f);
    CHECK(!g_lock.entity && !target() && Logged("too far"));
    button(0x3c);
    CHECK(!g_lock.entity && !target() && Logged("no enemy within reach"));
    // Others keep the distance the game has for them.
    reset();
    SetTarget(hero.targeter, a.entity), LockTarget(hero.targeter);
    CHECK(target() == a.entity);
    UpdateTargeter(hero.targeter);
    CHECK(!target());
    // Held for minutes without the game letting go once.
    reset();
    g_log.clear();
    button(0x3c);
    for (int i = 0; i < 60 * 120; ++i) {
        frame();
        CHECK(target() == a.entity && g_lock.relocks == 0);
    }
    CHECK(!Logged("released"));
    // The game lets go: locked again, but no fight over it.
    reset();
    button(0x3c);
    Unlock(hero.targeter), frame();
    CHECK(target() == a.entity);
    for (int i = 0; i < 10; ++i) Unlock(hero.targeter), frame();
    CHECK(!g_lock.entity && !target());

    // Attacks keep their own movement, towards where the character faces.
    reset();
    button(0x3c);
    left(1, 0), run(0.5f);
    for (DWORD busy : {4, 0}) {
        states = 2 | busy;
        g_lock.walking = true;
        float step[3] = {0, 0, 0.1f};
        for (int i = 0; i < 3; ++i) At<float>(hero.move, 0x34 + i * 4) = 0;
        Animate(hero.move, step);
        const float along = (At<float>(hero.move, 0x34) * hero.Facing()[0] + At<float>(hero.move, 0x3c) * hero.Facing()[2]) / 0.1f;
        CHECK(busy ? along > 0.99f : std::fabs(along) < 0.1f);
    }
    // Blocking with a direction is the game's: it sees the stick.
    reset();
    button(0x3c);
    g_queue.push_back({0x31, 0, 1, 1, 0, 0, 0});
    left(1, 0), frame();
    CHECK(!g_lock.walking && At<float>(pad, kWalkWay) > 0.9f);
    g_queue.push_back({0x31, 0, 0, 0, 0, 0, 0});
    run(0.1f);
    CHECK(g_lock.walking && target() == a.entity);

    // Who and when
    for (const char* name : {"PC_Ailish", "PC_Elco"}) {
        reset();
        hero.name.text = name;
        button(0x3c);
        CHECK(!g_lock.entity);
    }
    hero.name.text = "PC_Buki";
    reset();
    button(0x3c);
    CHECK(target() == a.entity);
    combat(false), run(0.1f);
    CHECK(!g_lock.entity && !target());
    hero.name.text = "PC_Tal";
    reset();
    button(0x3c);
    view[0xa0] = 1, frame();                                         // first person
    CHECK(!g_lock.entity && !target());
    reset();
    g_enabled = 0;
    button(0x3c);
    CHECK(!g_lock.entity);
    g_enabled = 1;
    // Another character: the first one does not stay locked.
    reset();
    button(0x3c);
    At<void*>(pad, kPadEntity) = partner.entity, frame();
    CHECK(!g_lock.entity && !target());
    At<void*>(pad, kPadEntity) = hero.entity;
    // A character that no longer exists is not touched.
    reset();
    At<WORD>(hero.targeter, 0x62) = 0x4d00;  // 20: the game itself keeps the target
    button(0x3c);
    At<void*>(group, kMembers) = nullptr, At<void*>(pad, kPadEntity) = partner.entity, frame();
    CHECK(!g_lock.entity && target() == a.entity);
    At<WORD>(hero.targeter, 0x62) = 0;
    At<void*>(group, kMembers) = hero.entity, At<void*>(pad, kPadEntity) = hero.entity;
    Unlock(hero.targeter);

    // While a skill waits for its direction the sticks are the game's or Skill Aim's.
    reset();
    button(0x3c);
    hero.skill[0x6c] = 1, time_left = 2, pad[0x1d0] &= ~2;
    right(1), run(0.5f);
    CHECK(time_left > 0 && target() == a.entity && !g_lock.walking);
    if (!alone) {
        CHECK(hero.Facing()[0] > 0.9f);                              // where the right stick points
        const float x = hero.X(), z = hero.Z();
        left(0, 1), run(0.5f);
        CHECK(std::fabs(hero.X() - x) < 0.01f && hero.Z() < z - 1);
        CHECK(hero.Facing()[0] > 0.9f);
    }
    left(0, 0);
    time_left = -1, hero.skill[0x6c] = 0, run(0.5f);
    CHECK(target() == a.entity);                                     // the stick still pushed is not a flick
    CHECK(off(a, hero.Facing()) < 1);

    if (g_failed) { printf("%d of %d checks failed\n", g_failed, g_checks); return 1; }
    printf("PASS lock on, %s (%d checks)\n", alone ? "alone" : last ? "behind the other mods" : "next to the other mods", g_checks);
    return 0;
}
