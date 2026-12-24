// Offline check of the Skill Aim mod (mods/SkillAim).
//   build\skillaim_test.exe <path to SUDEKI.exe> [alone]
// Runs next to the other mods of this repository unless "alone" is given.
// Maps the game's image and drives its own code: the update of the controls
// (0x427cf0 with its queue, timer and stick handling), the walking code, the
// turn target and the movement of the walking animation (0x4c3650, 0x4c3500).
// The character, the camera and the events are made up.
#include "../mods/SkillAim/skill_aim.cpp"

#include <map>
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
// The other mods as they are shipped, from the folder of this program.
static bool LoadOther(const wchar_t* name) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    *(wcsrchr(path, L'\\') + 1) = 0;
    wcscat_s(path, name);
    HMODULE dll = LoadLibraryW(path);
    const auto init = dll ? reinterpret_cast<BOOL(__cdecl*)(const SudekiFixApi*)>(GetProcAddress(dll, "SudekiFixModInit")) : nullptr;
    return init && init(&g_other_api);
}
static std::map<std::string, int> g_ini;
static int __cdecl TestInt(const SudekiFixApi*, const char* key, int fallback) { return g_ini.count(key) ? g_ini[key] : fallback; }
static BOOL __cdecl TestSet(const SudekiFixApi*, const char*, int) { return TRUE; }
static int g_options;
static BOOL __cdecl TestOption(const SudekiFixApi*, const SudekiFixOption* o) {
    CHECK(o->name && o->info && (o->labels || o->max > 2) && o->changed && o->user && (o->max - o->min) % o->step == 0);
    ++g_options;
    return TRUE;
}
static SudekiFixFrameCallback g_frame;
static void __cdecl TestFrame(SudekiFixFrameCallback cb, void*) { g_frame = cb; }
static std::wstring g_text;
static void __cdecl TestDraw(const SudekiFixApi*, int, IDirect3DDevice9*, const wchar_t* text, const SudekiFixTextStyle*) { g_text = text ? text : L""; }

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
static XINPUT_GAMEPAD g_pad;
static DWORD WINAPI PadState(DWORD, XINPUT_STATE* s) { s->Gamepad = g_pad; return ERROR_SUCCESS; }

static BYTE g_entity[0x200], g_node[0x200], g_move[0x200];
// Turns the node (0x5114d0): esi = node, ecx = direction. Its matrix follows.
static void __cdecl Face(void* node, const float* d) {
    float* m = &At<float>(node, 0xc0);
    const float rows[3][3] = {{-d[2], 0, d[0]}, {0, 1, 0}, {d[0], d[1], d[2]}};
    for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) m[r * 4 + c] = rows[r][c];
    for (int i = 0; i < 3; ++i) At<float>(node, 0x50 + i * 4) = d[i];
}
static __declspec(naked) void FaceStub() {
    __asm { pushad } __asm { push ecx } __asm { push esi } __asm { call Face } __asm { add esp, 8 } __asm { popad } __asm { ret }
}
static __declspec(naked) void MatrixStub() { __asm { ret 4 } }                    // 0x510d40: the matrix is up to date
static __declspec(naked) void ButtonsStub() { __asm { ret 4 } }                   // 0x4286c0
static __declspec(naked) void NothingStub() { __asm { ret } }
static __declspec(naked) void FalseStub() { __asm { xor eax, eax } __asm { ret } }
static __declspec(naked) void False4Stub() { __asm { xor eax, eax } __asm { ret 4 } }
static int __cdecl Fine(double) { return 1; }

static void Animate(float* step) {
    void* fn = Va(0x4c3650);
    void* move = g_move;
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

struct Event { int action, unused, pressed; float value; int unused2; short player, unused3; };
static std::vector<Event> g_queue;
static void __cdecl Deliver(void* listener) {
    std::vector<Event> queue;
    queue.swap(g_queue);
    for (Event& e : queue) reinterpret_cast<void(__thiscall*)(void*, void*)>((*static_cast<void***>(listener))[0])(listener, &e);
}
static __declspec(naked) void DeliverStub() {                                     // 0x408690: edi = listener
    __asm { pushad } __asm { push edi } __asm { call Deliver } __asm { add esp, 4 } __asm { popad } __asm { ret }
}
static float g_yaw, g_zoom, g_pitch;
static void __fastcall Camera(void*, void*, void* camera, void*, float) { g_yaw = At<float>(camera, kYaw), g_zoom = At<float>(camera, kZoom), g_pitch = At<float>(camera, kPitch); }

// The effect that shows the target area: made up around the game's own animation
// time (0x621d70), its update that removes it at the end (0x5319b0) and the
// table of effects (0x419380).
static BYTE g_effects[0x500], g_effect[0x400], g_model[0x200], g_part[0x200], g_shown[0x40], g_object[0x100], g_data[0x40], g_header[0x20], g_track[0x18], g_layer[0x24], g_clips[0x40], g_clip[0x10];
static int g_kind, g_removed;
static unsigned g_next = 5;
static void __cdecl Play(int) {
    g_effect[0x3e0] = 5, g_effect[0x3e1] = static_cast<BYTE>(g_next);
    At<void*>(g_effects, 0x10 + g_next * 8) = g_effect, g_effects[0x14 + g_next * 8] = 1;
    memset(g_track, 0, sizeof(g_track));
    At<WORD>(g_track, 0) = 1, At<WORD>(g_track, 2) = 1, At<float>(g_track, 4) = 24;
    At<float>(g_clip, 4) = g_kind == 1 || g_kind == 3 ? 85.0f : 75.0f;
}
static __declspec(naked) void PlayStub() {                                        // 0x418e70
    __asm { pushad } __asm { push 0 } __asm { call Play } __asm { add esp, 4 } __asm { popad } __asm { mov eax, g_next } __asm { ret 0x28 }
}
static void __cdecl Remove(void* effect) {                                        // 0x531df0
    const unsigned handle = At<BYTE>(effect, 0x3e1);
    if (handle != 0xff) At<void*>(g_effects, 0x10 + handle * 8) = nullptr, g_effects[0x14 + handle * 8] = 0;
    At<BYTE>(effect, 0x3e0) &= ~1;
    ++g_removed;
}
static __declspec(naked) void RemoveStub() { __asm { pushad } __asm { push [esp + 36] } __asm { call Remove } __asm { add esp, 4 } __asm { popad } __asm { ret 4 } }
static void __cdecl Advance(float seconds) {
    void* fn = Va(0x621d70);
    __asm {
        push edi
        push ebx
        push seconds
        lea edi, g_object
        call fn
        pop ebx
        pop edi
    }
}
static void __fastcall ModelUpdate(void*, void*, void* state) { Advance(At<float>(state, 0xc)); }
static int __fastcall ModelLayers(void*, void*) { return 1; }
static void* g_model_table[0x20];
static void SetUpEffect() {
    *static_cast<void**>(Va(0x808d48)) = g_effects;
    g_model_table[0x3c / 4] = reinterpret_cast<void*>(&ModelLayers), g_model_table[0x40 / 4] = reinterpret_cast<void*>(&ModelUpdate);
    At<int>(g_effect, 8 + 0x330) = 1;
    At<void*>(g_effect, 0x270) = g_model_table;
    At<void*>(g_effect, 0x280) = g_model;
    At<void*>(g_model, 0x44) = g_part;
    At<void*>(g_part, 0xb4) = g_shown;
    At<void*>(g_shown, 0x10) = g_object;
    At<void*>(g_object, 0) = Va(0x6df8ec);
    At<void*>(g_object, 8) = g_data;
    At<void*>(g_object, 0x98) = g_layer;
    At<int>(g_object, 0xa0) = 1;
    At<void*>(g_layer, 0) = g_track;
    At<void*>(g_data, 0x1c) = g_header, At<void*>(g_data, 0x20) = g_clips;
    At<int>(g_header, 0xc) = 1;
    At<void*>(g_clips, 0x1c) = g_clip;
    Jump(0x418e70, &PlayStub);
    Jump(0x531df0, &RemoveStub);
}
static bool Shown() { return g_effect[0x3e0] & 1; }

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) { printf("usage: skillaim_test <SUDEKI.exe>\n"); return 2; }
    SetUnhandledExceptionFilter(&OnCrash);
    g_image = reinterpret_cast<BYTE*>(image);
    SudekiFixApi api = {};
    api.api_version = 1, api.struct_size = sizeof(api);
    api.game_dir = L"Z:\\none\\";
    api.log = &TestLog, api.get_int = &TestInt, api.set_int = &TestSet;
    api.game_address = &TestAddress, api.write_memory = &TestWrite, api.add_option = &TestOption;
    api.add_frame_callback = &TestFrame, api.draw_text = &TestDraw;
    g_api = &api;
    g_other_api = api;
    g_other_api.add_option = &OtherOption, g_other_api.add_frame_callback = &OtherFrame;
    const bool others = argc < 3;
    if (others) CHECK(LoadOther(L"combo_assist.dll") && !IsCall(0x42891f, 0x4db0e0));  // loaded in the order of their names

    // SudekiFix 0.14.0 used the same place: then the mod stays out.
    void** update_slot = static_cast<void**>(Va(0x6c9f60));
    void* const update_code = *update_slot;
    Put(0x6c9f60, &NothingStub);
    CHECK(!SudekiFixModInit(&api) && *static_cast<void**>(Va(0x6c9f84)) == Va(0x4277b0) && g_options == 0);
    CHECK(Logged("game code at 006C9F60") && Logged("skill aim: OFF"));
    Put(0x6c9f60, update_code);
    for (unsigned table : kCameras) Put(table + 12, &Camera);
    CHECK(!Logged("vanish"));
    CHECK(SudekiFixModInit(&api) && g_options == 3 && g_frame && *update_slot == &OnUpdate && Logged("skill aim 1.6: ready"));
    CHECK(g_turn_speed == 50);
    g_turn_speed = 100;
    if (others) CHECK(LoadOther(L"walk_speed.dll"));

    DWORD old;
    VirtualProtect(Va(0x7c0000), 0x4a000, PAGE_READWRITE, &old);
    Put(0x69a2b0, &Normalize), Put(0x69a2b4, &TransformCoord), Put(0x69a268, &PadState);
    Jump(0x5114d0, &FaceStub);
    Jump(0x510d40, &MatrixStub);
    Jump(0x4286c0, &ButtonsStub);
    Jump(0x408690, &DeliverStub);
    Jump(0x4dbc20, &FalseStub);
    Jump(0x4dba40, &False4Stub);
    Jump(0x4dc720, &NothingStub);
    Jump(0x649b39, reinterpret_cast<void*>(&Fine));

    static BYTE pad[0x400], arbiter[0x400], targeter[0x400], turning[0x100], skill[0x100], info[0x20], view[0x100], group[0x100], screen[0x100], tuning[0x1000], camera[0x200], self[0x10], body[0x100];
    struct { int users; const char* text; } name = {1, "PC_Tal"};
    *static_cast<void**>(Va(0x808da4)) = pad;
    *static_cast<void**>(Va(0x808da8)) = view;
    *static_cast<void**>(Va(0x808d8c)) = group;
    *static_cast<void**>(Va(0x808d10)) = screen;
    *static_cast<void**>(Va(0x808dd0)) = tuning;
    At<float>(tuning, 0xa00) = 2;
    At<void*>(pad, 0) = Va(0x6c9f5c);
    At<void*>(pad, 0x2c) = Va(0x6c9f84);
    At<int>(pad, 0x50) = 0x29, At<int>(pad, 0x68) = 0x28;
    At<int>(pad, 0x80) = At<int>(pad, 0x84) = 1;
    At<int>(pad, 0x88) = -1;
    At<float>(pad, 0x1b8) = 1;
    At<float>(pad, 0x1dc) = At<float>(pad, 0x1e0) = -1;
    At<unsigned>(pad, 0x1d0) = 0xf;
    pad[0x1c7] = 1;
    pad[0x1ca] = 1;                                                 // directions from the matrix below
    for (int i = 0; i < 4; ++i) At<float>(pad, 0x1f0 + i * 20) = 1;
    At<float>(pad, 0x1f0 + 0x28) = -1;                              // looking along -z, right is +x
    At<void*>(pad, 0x248) = g_entity;
    At<void*>(g_entity, 0x38) = &name;
    At<void*>(g_entity, 0x44) = g_node;
    At<void*>(g_entity, 0x60) = body;
    At<void*>(g_entity, 0x80) = g_move;
    At<void*>(g_entity, 0x8c) = turning;
    At<void*>(g_entity, 0x90) = arbiter;
    At<void*>(g_entity, 0xac) = targeter;
    At<void*>(g_entity, 0xd8) = skill;
    for (BYTE* part : {turning, arbiter, g_move, targeter}) At<void*>(part, 0x10) = g_entity;
    g_move[0xbe] = 8;
    for (int i = 0; i < 3; ++i) At<float>(g_node, 0x70 + i * 4) = 1;
    At<void*>(skill, 0x3c + 2 * 4) = info;
    At<int>(info, 0xc) = 3;
    skill[0x6c] = 1;
    At<int>(skill, 0x70) = 2;

    float* facing = &At<float>(g_node, 0x50);
    float& time_left = At<float>(pad, 0x1d8);
    float& speed = At<float>(g_move, 0x24);
    BYTE state[0x20] = {};
    float& dt = At<float>(state, 0xc);
    dt = 1.0f / 60;
    auto degrees = [&] { return std::atan2(facing[0], -facing[2]) * 180 / kPi; };   // clockwise from -z
    auto near_ = [](double a, double b) { return std::fabs(a - b) < 0.02; };
    auto frame = [&] { reinterpret_cast<void(__thiscall*)(void*, void*)>(*update_slot)(pad, state); if (!(time_left > 0)) pad[0x1d0] |= 2; };
    // A stick moves: what XInput says and the event the game makes of it.
    auto left = [&](float x, float y) {
        g_pad.sThumbLX = static_cast<SHORT>(x * 32767), g_pad.sThumbLY = static_cast<SHORT>(y * 32767);
        g_queue.push_back({0x29, 0, x != 0, x, 0, 0, 0});
        g_queue.push_back({0x28, 0, y != 0, y, 0, 0, 0});
    };
    auto keys = [&](float x, float y) { left(x, y); g_pad = {}; };
    auto right = [&](float x, float y) { g_pad.sThumbRX = static_cast<SHORT>(x * 32767), g_pad.sThumbRY = static_cast<SHORT>(y * 32767); };
    // One frame of the walking animation, 0.05 forward in the character's own space (forward is -z there).
    float moved[3];
    auto walk = [&](bool on) {
        for (int i = 0; i < 3; ++i) At<float>(g_move, 0x34 + i * 4) = 0;
        float step[3] = {0, 0, on ? 0.05f : 0};
        Animate(step);
        for (int i = 0; i < 3; ++i) moved[i] = At<float>(g_move, 0x34 + i * 4);
    };
    auto moves = [&](double x, double z) { return std::fabs(moved[0] - x) < 1e-4 && std::fabs(moved[1]) < 1e-4 && std::fabs(moved[2] - z) < 1e-4; };
    auto begin = [&](float angle) {                                 // a new skill starts to wait
        left(0, 0), right(0, 0);
        time_left = -1;
        frame();
        const float d[3] = {std::sin(angle * kPi / 180), 0, -std::cos(angle * kPi / 180)};
        Face(g_node, d);
        g_hold_camera = false;
        time_left = 2;                                              // what EnableSkillTargettingMode does (0x429570)
        pad[0x1d0] &= ~2;
    };
    auto until_over = [&](int most) { int n = 0; while (time_left > 0 && n < most) frame(), ++n; return n; };
    for (int i = 0; i < 4; ++i) At<float>(g_node, 0xc0 + i * 20) = 1;

    // The original: the left stick turns the character that walks where it faces, for two seconds.
    g_aim = kOriginal, g_manual = 0;
    begin(0);
    left(1, 0);
    frame();
    CHECK(speed == 1 && near_(At<float>(turning, 0x3c), 1) && near_(At<float>(turning, 0x44), 0));
    walk(true);
    CHECK(moves(0, -0.05));
    CHECK(std::abs(1 + until_over(500) - 120) <= 1 && time_left == 0);
    const std::vector<int> ways = {kPoint, kHold};

    for (int aim : ways) {
        g_aim = aim, g_manual = 0;
        // Not waiting: nothing changes.
        begin(0);
        time_left = -1;
        left(1, 0), right(1, 0);
        frame();
        CHECK(speed == 1 && near_(At<float>(turning, 0x3c), 1) && degrees() == 0);
        walk(true);
        CHECK(moves(0, -0.05));

        // The right stick alone turns on the spot, all the way round.
        begin(0);
        speed = 1;
        double turned = 0, was = 0;
        for (int i = 0; i < 80; ++i) {
            const double a = aim == kPoint ? i * 4.5 * kPi / 180 + 0.0785 : kPi / 2;
            right(static_cast<float>(std::sin(a)), static_cast<float>(std::cos(a)));
            frame();
            CHECK(speed == 0);
            walk(true);                                             // even while the walking animation fades
            CHECK(moves(0, 0));
            double part = degrees() - was;
            if (part < -180) part += 360;
            turned += part, was = degrees();
            CHECK(near_(At<float>(turning, 0x3c), facing[0]) && near_(At<float>(turning, 0x44), facing[2]) && near_(At<float>(targeter, 0x48), facing[0]) && near_(At<float>(targeter, 0x50), facing[2]));
        }
        CHECK(std::fabs(turned - 360) < 1 && time_left > 0);
        right(0, 0);
        was = degrees();
        for (int i = 0; i < 10; ++i) frame();
        CHECK(near_(degrees(), was) && speed == 0);                 // stays there

        // The left stick alone moves without turning; new values arrive in the middle of the update.
        for (const auto& w : std::vector<std::pair<float, float>>{{1.f, 0.f}, {0.f, 1.f}, {-1.f, 0.f}, {0.f, -1.f}}) {
            begin(30);
            for (int i = 0; i < 30; ++i) {
                left(w.first * (1 - i * 0.001f), w.second * (1 - i * 0.001f));
                frame();
                CHECK(near_(degrees(), 30) && std::fabs(speed - (1 - i * 0.001f)) < 0.002);
                walk(true);
                CHECK(moves(w.first * 0.05, -w.second * 0.05));
            }
            CHECK(near_(At<float>(pad, 0x5c) + At<float>(pad, 0x74), (w.first + w.second) * 0.971));  // the game's own values stay
            for (int i = 0; i < 5; ++i) frame();                    // no new event: goes on
            CHECK(speed > 0.9 && near_(degrees(), 30));
            left(0, 0);
            frame();
            CHECK(speed == 0 && near_(degrees(), 30));
        }

        // Both at once: moves to the left, turns to the right.
        begin(0);
        left(-1, 0), right(1, 0);
        for (int i = 0; i < 10; ++i) {
            frame(), walk(true);
            CHECK(moves(-0.05, 0) && speed == 1);
        }
        CHECK(degrees() > 40);
        until_over(500);                                            // let loose: the left stick is the game's again
        CHECK(time_left == 0);
        frame();
        CHECK(near_(At<float>(turning, 0x3c), -1) && speed == 1);
        walk(true);
        CHECK(!moves(-0.05, 0));

        // The keyboard works as in the original.
        begin(0);
        keys(1, 0);
        frame();
        CHECK(speed == 1 && near_(At<float>(turning, 0x3c), 1));
        walk(true);
        CHECK(moves(0, -0.05));

        // Speed does not depend on the frame rate and follows the setting.
        for (int percent : {10, 50, 100, 200}) for (int fps : {30, 60, 144, 240}) {
            g_turn_speed = percent;
            dt = 1.0f / fps;
            begin(0);
            right(aim == kPoint ? 0.02f : 1.0f, aim == kPoint ? -0.99f : 0.0f);
            for (int i = 0; i < fps / 6; ++i) frame();
            const double wanted = (aim == kPoint ? 540 : 270) * percent / 100.0 * (fps / 6) / fps;
            CHECK(std::fabs(degrees() - (wanted > 179 ? 178.8 : wanted)) < 0.4);
        }
        dt = 1.0f / 60;
        g_turn_speed = 100;

        // Where the game turns the character with the right stick itself.
        begin(0);
        view[0xa0] = 1;
        right(1, 0);
        frame();
        CHECK(degrees() == 0 && !g_hold_camera);
        view[0xa0] = 0;
    }
    begin(0);
    g_aim = kHold;
    right(0, 1);
    frame();
    CHECK(degrees() == 0);                                          // only sideways counts
    g_aim = kPoint;

    // Which skills: cones, lines and circles, and the lines that mark an enemy
    // (Tal 4, Elco 5). The others show no area and stay the game's.
    const std::map<std::string, std::vector<int>> aimed = {{"PC_Tal", {2, 3, 4, 5}}, {"PC_Buki", {1, 2}}, {"PC_Elco", {0, 1, 2, 5}}, {"PC_Ailish", {0, 1, 4}},
        {"PC_KAZEL", {2, 3, 4, 5}}, {"PC_NICO", {1, 2}}, {"PC_ALEXINE", {0, 1, 4}}, {"NPC_Other", {}}};
    for (const auto& c : aimed) {
        name.text = c.first.c_str();
        for (int i = 0; i < 7; ++i) {
            At<int>(info, 0xc) = i;
            const bool wanted = std::find(c.second.begin(), c.second.end(), i) != c.second.end();
            begin(0);
            right(1, 0);
            frame();
            CHECK((degrees() > 1) == wanted && g_hold_camera == wanted && !!g_wait.entity == wanted);
            right(0, 0), frame();
            CHECK(!g_hold_camera || wanted);
            g_manual = 1;
            begin(0);
            CHECK((until_over(300) == 300) == wanted);              // the others go off by themselves
            g_manual = 0;
        }
    }
    name.text = "PC_Tal";
    At<int>(info, 0xc) = 3;

    // Release by button, with either setting of the sticks.
    auto press = [&](int action, int down = 1) { g_queue.push_back({action, 0, down, down * 1.0f, 0, 0, 0}); };
    for (int aim = 0; aim < 3; ++aim) {
        g_aim = aim, g_manual = 1;
        for (int button = 0x2c; button <= 0x2e; ++button) {
            begin(0);
            press(button);                                          // the press that picked the skill does not count
            CHECK(until_over(600) == 600 && near_(time_left, 2));
            g_frame(nullptr, nullptr);
            CHECK(g_text == L"Press attack to use the skill");
            press(button, 0);                                       // let go
            frame();
            CHECK(time_left > 1);
            press(button);
            frame(), frame();
            CHECK(At<int>(pad, 0x8c + (button - 0x2c) * 8) == 0);   // the game does not attack with it
            CHECK(time_left == 0 && At<int>(body, 0x5c) == 1000);   // the original end
            frame();
            CHECK(time_left == 0);
            g_frame(nullptr, nullptr);
            CHECK(g_text.empty());
            At<int>(body, 0x5c) = 0;
        }
        begin(0);
        press(0x31);                                                 // blocking does not release
        CHECK(until_over(60) == 60);
        begin(0);
        CHECK(std::abs(until_over(5000) - 32 * 60) < 5);            // 30 seconds at most, then the original two
        // Interrupted, another character, a menu: the original time runs.
        begin(0);
        until_over(300);
        skill[0x6c] = 0;
        CHECK(std::abs(until_over(500) - 120) <= 2);
        skill[0x6c] = 1;
        begin(0);
        until_over(300);
        At<int>(pad, 0x80) = At<int>(pad, 0x84) = 0;
        CHECK(std::abs(until_over(500) - 120) <= 2 && !g_wait.entity);
        At<int>(pad, 0x80) = At<int>(pad, 0x84) = 1;
        begin(0);
        until_over(300);
        time_left = -1;                                             // the script ends it
        frame();
        CHECK(time_left == -1 && !g_wait.entity);
        g_manual = 0;
        begin(0);
        CHECK(std::abs(until_over(500) - 120) <= 1);
    }

    // The area on the ground stays while the skill waits, and is removed as always.
    SetUpEffect();
    void* caster = g_entity;
    const unsigned plays[] = {0x4308a0, 0x4308c0, 0x4308e0, 0x430900};
    auto play = [&] {
        g_removed = 0;
        const unsigned handle = reinterpret_cast<unsigned(__cdecl*)(void*)>(Va(plays[g_kind]))(&caster);
        CHECK(handle == g_next && Shown());
        return handle;
    };
    auto both = [&] {                                               // the controls, then the effects
        frame();
        if (Shown()) reinterpret_cast<void(__thiscall*)(void*, void*)>(Va(0x5319b0))(g_effect + 8, state);
    };
    auto shown_for = [&](int most) { int n = 0; while (Shown() && n < most) both(), ++n; return n; };
    auto release = [&](unsigned handle) { reinterpret_cast<void(__thiscall*)(void*, unsigned)>(Va(0x419380))(g_effects, handle); };
    for (int fps : {30, 60, 240}) for (g_kind = 0; g_kind < 4; ++g_kind) {
        dt = 1.0f / fps;
        const int life = static_cast<int>((g_kind & 1 ? 85 : 75) / 24.0f * fps);
        g_manual = 1;
        g_aim = g_kind % 3;
        begin(0);
        unsigned handle = play();
        const int wait = (g_limit + 1) * fps;                       // also in the original two seconds at the end
        CHECK(shown_for(wait) == wait && time_left > 0 && At<float>(g_track, 8) < 0.65f * At<float>(g_clip, 4));
        press(0x2c);
        begin(0);
        handle = play();
        shown_for(10 * fps);
        press(0x2c);
        frame(), frame();
        CHECK(time_left == 0 && Shown());
        release(handle);                                            // the script
        CHECK(!Shown() && g_removed == 1 && !At<void*>(g_effects, 0x10 + handle * 8) && !g_effects[0x14 + handle * 8]);
        // The original look for its two seconds.
        begin(0);
        handle = play();
        for (int i = 0; i < fps * 3 / 2; ++i) both();
        CHECK(std::fabs(At<float>(g_track, 8) - 36) < 0.1);
        release(handle);
        // Nobody removes it after an interruption: it ends by itself.
        begin(0);
        play();
        shown_for(10 * fps);
        CHECK(Shown());
        skill[0x6c] = 0;
        const int rest = shown_for(10 * fps);
        CHECK(rest > fps && rest < life && g_removed == 1);
        skill[0x6c] = 1;
        // As in the original: automatic, another character's area.
        g_manual = 0;
        begin(0);
        play();
        CHECK(std::abs(shown_for(10 * fps) - life) <= 1 && g_removed == 1);
        g_manual = 1;
        begin(0);
        caster = body;
        play();
        CHECK(std::abs(shown_for(10 * fps) - life) <= 1);
        caster = g_entity;
        // Its place went to another effect: not touched.
        begin(0);
        handle = play();
        both();
        g_effect[0x3e1] = 0x7f;
        CHECK(std::abs(1 + shown_for(10 * fps) - life) <= 1);
        // The model is not there yet.
        begin(0);
        play();
        At<void*>(g_model, 0x44) = nullptr;
        frame();
        At<void*>(g_model, 0x44) = g_part;
        CHECK(shown_for(10 * fps) == 10 * fps);
        g_next = (g_next + 37) % 0x7f;
    }
    // The mark on the enemy a line has found: 50 frames, pulsing every 30.
    CHECK(g_marks);
    g_kind = 0;
    BYTE& marking = *static_cast<BYTE*>(Va(0x7c2fcd));
    int& mark = *static_cast<int*>(Va(0x73d38c));
    for (int fps : {30, 60, 240}) {
        dt = 1.0f / fps;
        const int life = static_cast<int>(50 / 24.0f * fps);
        auto start = [&](int flags = 1) {
            begin(0);
            const unsigned at = play();
            g_area = {};                                            // not the area
            At<float>(g_clip, 4) = 50, At<WORD>(g_track, 2) = static_cast<WORD>(flags);
            marking = 1, mark = at;
            return at;
        };
        g_manual = 1;
        const unsigned handle = start();
        float last = 0;
        bool steps = true;
        for (int i = 0; i < 20 * fps; ++i) {
            both();
            const float time = At<float>(g_track, 8), step = time - last;
            steps &= std::fabs(step - 24.0f / fps) < 0.01f || std::fabs(step + 30 - 24.0f / fps) < 0.01f;
            last = time;
        }
        CHECK(Shown() && steps);
        press(0x2c);
        frame(), frame();
        CHECK(time_left == 0 && Shown());
        release(handle);                                            // the script
        CHECK(!Shown() && g_removed == 1);
        g_manual = 0;                                               // as in the original
        start();
        CHECK(std::abs(shown_for(10 * fps) - life) <= 2);
        g_manual = 1;
        start(), marking = 0;                                       // no enemy is being marked
        CHECK(std::abs(shown_for(10 * fps) - life) <= 2);
        start(), mark = -1;
        CHECK(std::abs(shown_for(10 * fps) - life) <= 2);
        start(), g_effect[0x3e1] = 0x7f;                            // another effect has its place
        CHECK(std::abs(shown_for(10 * fps) - life) <= 2);
    }
    marking = 0, mark = -1;
    dt = 1.0f / 60;
    g_queue.clear();
    begin(0);
    g_area = {};
    g_log.clear();
    until_over(60);
    skill[0x6c] = 0, frame(), skill[0x6c] = 1;
    CHECK(Logged("target area not found"));                         // nothing played
    begin(0);
    play();
    g_log.clear();
    until_over(60);
    skill[0x6c] = 0, frame(), skill[0x6c] = 1;
    CHECK(Logged("left the skill") && !Logged("target area not found"));

    // The camera rests while the right stick aims, until the stick is let go.
    g_aim = kPoint;
    for (unsigned table : kCameras) {
        At<void*>(self, 0) = Va(table);
        auto update = [&] { reinterpret_cast<CameraFn>(static_cast<void**>(Va(table))[3])(self, camera, nullptr, dt); };
        At<float>(camera, kYaw) = 0.9f, At<float>(camera, kZoom) = 0.5f, At<float>(camera, kPitch) = -0.4f;
        begin(0);
        frame(), update();
        CHECK(g_yaw == 0.9f && g_zoom == 0.5f && g_pitch == -0.4f);  // the mouse
        right(0.9f, 0.4f);
        frame(), update();
        CHECK(g_yaw == 0 && g_zoom == 0 && g_pitch == 0 && At<float>(camera, kYaw) == 0.9f && At<float>(camera, kZoom) == 0.5f && At<float>(camera, kPitch) == -0.4f);
        time_left = -1;
        frame(), update();
        CHECK(g_yaw == 0);
        right(0, 0);
        frame(), update();
        CHECK(g_yaw == 0.9f);
        right(0.9f, 0);
        frame(), update();
        CHECK(g_yaw == 0.9f);
    }

    // The log tells what happened to each skill.
    g_aim = kPoint, g_manual = 1;
    begin(0);
    g_log.clear();
    frame();
    CHECK(Logged("PC_Tal skill 3 waits for a direction"));
    right(1, 0);
    for (int i = 0; i < 30; ++i) frame();
    press(0x2c);
    frame(), frame(), frame();
    CHECK(Logged("attack button; controller read, left stick up to 0.00, right stick up to 1.00, turned 90 degrees\n"));
    right(0, 0);
    skill[0x6c] = 0;
    time_left = 2, g_log.clear();
    frame(), frame();
    CHECK(g_log == "skill aim: a skill without a target area, left alone: PC_Tal, mode 1, in use 0, slot 2\n");
    skill[0x6c] = 1;

    if (g_failed) { printf("%d of %d checks failed\n", g_failed, g_checks); return 1; }
    printf("PASS skill aim, %s (%d checks)\n", others ? "next to the other mods" : "alone", g_checks);
    return 0;
}
