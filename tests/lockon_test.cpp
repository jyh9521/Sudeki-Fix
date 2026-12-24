// Offline check of the Lock On mod (mods/LockOn).
//   build\lockon_test.exe <path to SUDEKI.exe> [alone | last]
// Runs next to the other mods of this repository, loaded in the order of their
// names; "last" loads this one behind them, "alone" leaves them out.
// Maps the game's image and drives its own code: the update of the controls
// (0x427cf0), the walking code (0x428b00, 0x4dae80), the list of enemies
// (0x434c20), the target (0x4b9610, 0x4b9680, 0x4b9ab0, 0x4b9d20), the
// movement of the walking animation (0x4c3650, 0x4c3500) and the turning of
// the camera (0x47ccd0, 0x556f70); in first person the turning (0x4b7000,
// 0x4b7890) and the camera's pitch (0x5a0260); for the marker the matrices of
// the camera (0x5d3a20, 0x5d3de0). Characters, animation and events are made up.
// "picture <file.bmp>" as further arguments saves what the marker looks like.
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
static SudekiFixFrameCallback g_frame;
static void __cdecl OtherFrame(SudekiFixFrameCallback f, void*) { g_frame = f; }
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

// ---------------------------------------------------------- first person
static void __stdcall NoDirection(void*, void*, void* data) { --At<int>(data, 4); }
static void __stdcall NoView(void*, void* data, float) { --At<int>(data, 4); }

static void* __fastcall NoHandle(void*, void*, void** out) { return out[0] = out[1] = out[2] = nullptr, out; }
static void* __fastcall SomePlace(void*) { static float place[4]; return place; }

// The game's imports from Direct3D's helper library, by name.
static bool UseD3dx(HMODULE d3dx) {
    BYTE* base = g_image;
    const auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    int found = 0;
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress); d->Name; ++d) {
        if (_strnicmp(reinterpret_cast<char*>(base + d->Name), "d3dx9", 5)) continue;
        const auto* names = reinterpret_cast<DWORD*>(base + d->OriginalFirstThunk);
        for (int i = 0; names[i]; ++i) {
            void* fn = reinterpret_cast<void*>(GetProcAddress(d3dx, reinterpret_cast<char*>(base + names[i] + 2)));
            if (fn) TestWrite(base + d->FirstThunk + i * 4, &fn, 4), ++found;
        }
    }
    return found > 10;
}

static void Matrices(void* camera) {
    void* project = Va(0x5d3a20);
    void* view = Va(0x5d3de0);
    __asm {
        pushad
        mov edi, camera
        call project
        popad
        pushad
        mov eax, camera
        call view
        popad
    }
}

static IDirect3DDevice9* Device(int width, int height) {
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    HWND wnd = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, width, height, nullptr, nullptr, nullptr, nullptr);
    D3DPRESENT_PARAMETERS pp = {};
    pp.BackBufferWidth = width, pp.BackBufferHeight = height, pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD, pp.Windowed = TRUE, pp.hDeviceWindow = wnd;
    pp.EnableAutoDepthStencil = TRUE, pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    IDirect3DDevice9* dev = nullptr;
    if (d3d) d3d->CreateDevice(0, D3DDEVTYPE_HAL, wnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev);
    if (dev) return dev;
    // While the screen is locked only this kind can be made.
    IDirect3D9Ex* extended = nullptr;
    IDirect3DDevice9Ex* made = nullptr;
    if (SUCCEEDED(Direct3DCreate9Ex(D3D_SDK_VERSION, &extended))) extended->CreateDeviceEx(0, D3DDEVTYPE_HAL, wnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, nullptr, &made);
    return made;
}
static std::vector<DWORD> Pixels(IDirect3DDevice9* dev, int width, int height) {
    std::vector<DWORD> out(static_cast<size_t>(width) * height);
    IDirect3DSurface9 *back = nullptr, *copy = nullptr;
    dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
    dev->CreateOffscreenPlainSurface(width, height, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr);
    D3DLOCKED_RECT lock;
    if (SUCCEEDED(dev->GetRenderTargetData(back, copy)) && SUCCEEDED(copy->LockRect(&lock, nullptr, D3DLOCK_READONLY))) {
        for (int y = 0; y < height; ++y) memcpy(&out[static_cast<size_t>(y) * width], static_cast<BYTE*>(lock.pBits) + y * lock.Pitch, width * 4);
        copy->UnlockRect();
    }
    copy->Release(), back->Release();
    for (DWORD& c : out) c &= 0xFFFFFF;
    return out;
}
static void Save(const wchar_t* path, const std::vector<DWORD>& p, int width, int height) {
    BITMAPFILEHEADER file = {0x4D42, static_cast<DWORD>(54 + p.size() * 4), 0, 0, 54};
    BITMAPINFOHEADER info = {40, width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"wb") || !f) return;
    fwrite(&file, 14, 1, f), fwrite(&info, 40, 1, f), fwrite(p.data(), 4, p.size(), f);
    fclose(f);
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
    g_other_api.add_frame_callback = [](SudekiFixFrameCallback, void*) {};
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

    if (!alone) CHECK(LoadOther(L"combo_assist.dll") && LoadOther(L"companion_skills.dll"));
    if (last) CHECK(LoadOther(L"skill_aim.dll") && LoadOther(L"walk_speed.dll"));
    CHECK(SudekiFixModInit(&api) && g_options == 4 && Logged("lock on 1.5: ready"));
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
    BYTE buttons_code[5];
    memcpy(buttons_code, Va(0x4286c0), 5);
    Jump(0x4286c0, &Ret4Stub);
    Jump(0x408690, &DeliverStub);
    Jump(0x4dbc20, &FalseStub);
    BYTE enter_code[5];
    memcpy(enter_code, Va(0x4dba40), 5);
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
    At<int>(info, 0xc) = 3, At<int>(hero.skill, 0x70) = 2;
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
    bool spinning = false;  // another animation than walking
    auto frame = [&] {
        for (int i = 0; i < 3; ++i) At<float>(hero.move, 0x34 + i * 4) = 0;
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
        float step[3] = {0, 0, spinning ? 0 : speed * 3 * dt};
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
    for (const char* name : {"PC_Ailish", "PC_Elco", "PC_ALEXINE", "NPC_Other"}) {
        reset();
        hero.name.text = name;
        button(0x3c);
        CHECK(!g_lock.entity);
    }
    for (const char* name : {"PC_KAZEL", "PC_NICO", "PC_Buki"}) {
        reset();
        hero.name.text = name;
        button(0x3c);
        run(1);
        CHECK(target() == a.entity && off(a, hero.Facing()) < 1);
    }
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

    // Blade Dance of Tal (2 m a second) and Buki's counterpart (3 m a second):
    // their scripts let the left stick move the spinning character, with the
    // two functions called here. Locked on or not makes no difference.
    auto direct = [&](int mode, float metres) {
        void* self_pad = pad;
        reinterpret_cast<void(__thiscall*)(void*, int)>(Va(0x429330))(self_pad, mode);
        reinterpret_cast<void(__thiscall*)(void*, float)>(Va(0x429350))(self_pad, metres);
    };
    for (const char* name : {"PC_Tal", "PC_Buki", "PC_KAZEL", "PC_NICO"}) {
        const float metres = strcmp(name, "PC_Tal") && strcmp(name, "PC_KAZEL") ? 3.0f : 2.0f;
        hero.name.text = name;
        for (int fps : {30, 60, 144}) for (bool locked : {false, true}) for (int way = 0; way < 4; ++way) {
            dt = 1.0f / fps;
            reset();
            if (locked) button(0x3c);
            CHECK((target() == a.entity) == locked);
            hero.skill[0x6c] = 1, spinning = true, direct(1, metres);
            const float stick[2] = {way == 0 ? 1.0f : way == 1 ? -1.0f : 0.0f, way == 2 ? 1.0f : way == 3 ? -1.0f : 0.0f};
            left(stick[0], stick[1]);
            const float facing[] = {hero.Facing()[0], hero.Facing()[2]};
            float moved = 0, worst = 0;
            for (int i = 0; i < fps; ++i) {
                float want[3];
                const float f[] = {ahead[0], ahead[2]};
                const float x = hero.X(), z = hero.Z();
                frame();
                want[0] = stick[0] * -f[1] + stick[1] * f[0], want[2] = stick[0] * f[0] + stick[1] * f[1];
                const float dx = hero.X() - x, dz = hero.Z() - z;
                moved += std::hypot(dx, dz);
                worst = std::max(worst, std::hypot(dx - want[0] * metres * dt, dz - want[2] * metres * dt));
            }
            CHECK(std::fabs(moved - metres) < 0.01f && worst < 0.002f);
            CHECK(hero.Facing()[0] == facing[0] && hero.Facing()[2] == facing[1]);
            CHECK((target() == a.entity) == locked);
            // Afterwards it circles the enemy again.
            hero.skill[0x6c] = 0, spinning = false, direct(0, metres);
            left(0, 0), run(0.7f);
            CHECK(!locked || off(a, hero.Facing()) < 2);
        }
    }
    dt = 1.0f / 60;
    hero.name.text = "PC_Tal";
    // Any other skill: the character is not turned to the locked enemy while it lasts.
    reset();
    button(0x3c);
    hero.skill[0x6c] = 1, spinning = true;
    hero.Face(1, 0), At<float>(hero.turning, 0x3c) = 1, At<float>(hero.turning, 0x44) = 0;
    run(0.5f);
    CHECK(hero.Facing()[0] > 0.999f && target() == a.entity);
    hero.skill[0x6c] = 0, spinning = false, run(0.5f);
    CHECK(off(a, hero.Facing()) < 1);

    // Blocking around a combo, with the game's own handling of the buttons
    // (0x4286c0, 0x4db0e0, 0x4daca0): the same with and without the mods. Tal's
    // and Buki's finishers cannot be interrupted, their first two hits can. The
    // game tries to block only when the button changes, so a press during a
    // finisher is lost for as long as it is held.
    {
        static BYTE block[0x40], combos[0x100], move[0x80], cameras[0x40], camera_list[0x80];
        void* const old_manager = *static_cast<void**>(Va(0x809d7c));
        At<void*>(cameras, 0x20) = camera_list;
        *static_cast<void**>(Va(0x809d7c)) = cameras;
        TestWrite(Va(0x4286c0), buttons_code, 5);
        At<void*>(hero.entity, 0xb4) = block, At<void*>(hero.entity, 0xb8) = combos;
        At<void*>(combos, 0x10) = hero.entity;
        hero.arbiter[kWeapon] = 0x12;
        int& blocking = At<int>(block, 0x18);
        auto hold = [&](bool on) { g_queue.push_back({0x31, 0, on, on ? 1.0f : 0.0f, 0, 0, 0}); };
        auto attack = [&](bool on, bool finisher) {
            states = on ? 2 | 0x1000 : 2;
            At<void*>(combos, 0xa8) = on ? move : nullptr, combos[0xb1] = 0x20;
            move[0x66] = finisher ? 0 : 3;
        };
        for (bool locked : {false, true}) {
            auto begin = [&] {
                hold(false), attack(false, false), run(0.1f);
                reset(), run(0.1f);
                if (locked) button(0x3c);
                blocking = 0;
                CHECK(At<int>(pad, kBlock) == 0 && (target() == a.entity) == locked);
            };
            begin();
            hold(true), frame();
            CHECK(blocking == 1);
            hold(false), run(0.1f);
            CHECK(blocking == 7);
            // Hits 1 and 2
            begin();
            attack(true, false), run(0.1f), hold(true);
            At<void*>(hero.entity, 0x94) = nullptr, frame(), At<void*>(hero.entity, 0x94) = hero.animation;  // no animation to stop
            CHECK(blocking == 1);
            // The finisher: not during it, not afterwards while held, but with a new press.
            begin();
            attack(true, true), run(0.2f), hold(true), run(0.4f);
            CHECK(blocking == 0);
            attack(false, false), run(0.5f);
            CHECK(blocking == 0);
            hold(false), run(0.1f), blocking = 0;
            hold(true), frame();
            CHECK(blocking == 1);
            // After a skill at once
            begin();
            hero.skill[0x6c] = 1, run(0.3f), hero.skill[0x6c] = 0, frame();
            hold(true), frame();
            CHECK(blocking == 1);
        }
        hold(false), attack(false, false), run(0.1f), reset();
        At<void*>(hero.entity, 0xb4) = At<void*>(hero.entity, 0xb8) = nullptr;
        hero.arbiter[kWeapon] = 0x10;
        *static_cast<void**>(Va(0x809d7c)) = old_manager;
        Jump(0x4286c0, &Ret4Stub);
    }

    // ------------------------------------------------------ first person
    g_log_lines = 200;
    HMODULE d3dx = LoadLibraryW(L"d3dx9_30.dll");
    if (!d3dx) {
        printf("SKIP first person and marker: no d3dx9_30.dll\n");
    } else {
        CHECK(UseD3dx(d3dx));
        Jump(0x5a0a10, &NoDirection);
        Jump(0x5a6170, &NoView);
        static BYTE manager[0x100], manager_camera[0x100], first_camera[0x200], first_node[0x200], first_data[0x200], clips[0x200], clip_info[0x10], record[0x20], set[0x48];
        static float values[207];
        static void* object_table[0x20];
        static BYTE object[0x20];
        void* first_self[4] = {Va(kFirstCamera)};
        *static_cast<void**>(Va(0x809d7c)) = manager;
        At<void*>(manager, 0x20) = manager_camera;
        At<void*>(hero.entity, 0x130) = clips, At<void*>(clips, 0xf8) = clip_info;
        object_table[4] = &SomePlace, object_table[12] = &NoHandle;
        At<void*>(object, 0) = object_table, At<int>(object, 4) = 1000000;
        At<void*>(first_camera, 0xb8) = object, At<void*>(first_camera, 0x34) = first_node, At<void*>(first_camera, 0x38) = record;
        At<void*>(record, 8) = set, At<int>(record, 0x10) = 400000;
        for (int i = 0; i < 207; ++i) At<DWORD>(set, 8 + i / 32 * 4) |= 1u << (i % 32), values[i] = 1;
        values[0x94] = 2;
        At<float*>(set, 0x44) = values;
        for (Being* e : {&hero, &a, &b, &c}) At<float>(e->body, kTall) = 1.8f, At<float>(e->body, kMiddle) = 0.9f, At<float>(e->body, kEyes) = 1.7f;
        hero.name.text = "PC_AILISH";
        // The game's own check (0x4dba40) lets only ranged weapons into first
        // person in combat, so whatever it accepts has to be able to lock on.
        static BYTE model[0x100], other_mode[0x100];
        At<void*>(hero.entity, 0x58) = model;
        *static_cast<void**>(Va(0x808da0)) = other_mode;
        TestWrite(Va(0x4dba40), enter_code, sizeof(enter_code));
        int accepted = 0;
        for (int weapon = 0; weapon < 0x40; ++weapon) {
            hero.arbiter[kWeapon] = static_cast<BYTE>(weapon), states = 2;
            void* arbiter = hero.arbiter;
            void* fn = Va(0x4dba40);
            BYTE enters;
            __asm {
                push edi
                push 0
                mov edi, arbiter
                call fn
                mov enters, al
                pop edi
            }
            states = 2 | kStrafing;
            CHECK(!enters || FitsFirst(hero.entity));
            accepted += enters;
        }
        CHECK(accepted == 1);
        Jump(0x4dba40, &False4Stub);
        hero.arbiter[kWeapon] = 0x22;
        BYTE& automatic = *static_cast<BYTE*>(Va(0x7c2f2e));
        automatic = 1;
        float& pitch = At<float>(first_data, kPitch);
        auto place = [&](Being& e, float degrees, float far_away, float up) {  // to the right of the start's facing, -z
            e.Place(hero.X() + std::sin(degrees * kDegree) * far_away, hero.Z() - std::cos(degrees * kDegree) * far_away);
            At<float>(e.node, kPosition + 4) = up;
        };
        auto yaw_off = [&](Being& e) { return Angle(hero.Facing()[0], hero.Facing()[2], e.X() - hero.X(), e.Z() - hero.Z()) / kDegree; };
        auto pitch_off = [&](Being& e) {
            const float up = At<float>(e.node, kPosition + 4) + 0.9f - 1.7f * 0.93f;
            return (std::atan2(up, distance(e)) - pitch) / kDegree;
        };
        auto look = [&](float x, float y) {
            g_pad.sThumbRX = static_cast<SHORT>(x * 32767), g_pad.sThumbRY = static_cast<SHORT>(y * 32767);
            At<float>(pad, kLookX) = x, At<float>(pad, kLookX + 4) = y;
            At<float>(first_camera, kInputYaw) = x, At<float>(first_camera, kInputPitch) = y;
        };
        auto first_frame = [&] {
            At<float>(state, 0xc) = dt;
            const float x = At<float>(pad, kLookX), y = At<float>(pad, kLookX + 4);
            reinterpret_cast<void(__thiscall*)(void*, void*)>((*reinterpret_cast<void***>(pad))[1])(pad, state);
            At<float>(pad, kLookX) = x, At<float>(pad, kLookX + 4) = y;
            UpdateTargeter(hero.targeter);
            reinterpret_cast<void(__thiscall*)(void*, void*)>(static_cast<void**>(Va(0x6d48d4))[15])(hero.turning, state);
            At<int>(first_data, 4) = 2;
            At<float>(first_data, kPitchLow) = -45 * kDegree, At<float>(first_data, kPitchHigh) = 45 * kDegree;
            const float before[] = {At<float>(first_camera, kInputYaw), At<float>(first_camera, kInputPitch)};
            reinterpret_cast<CameraFn>(At<void**>(first_self, 0)[3])(first_self, first_camera, first_data, dt);
            CHECK(automatic == 1 && before[0] == At<float>(first_camera, kInputYaw) && before[1] == At<float>(first_camera, kInputPitch));
        };
        auto first_run = [&](float seconds) { for (int i = 0, n = static_cast<int>(seconds / dt + 0.5f); i < n; ++i) first_frame(); };
        auto hold = [&](bool on, int action = 0x3c) { g_queue.push_back({action, 0, on, on ? 1.0f : 0.0f, 0, 0, 0}); };
        auto first_reset = [&] {
            g_pad = {}, g_queue.clear();
            left(0, 0), look(0, 0), hold(false), hold(false, 0x3d);
            for (Being* e : {&a, &b, &c}) At<DWORD>(e->arbiter, kStates) = 0;
            combat(false), time_left = -1, hero.skill[0x6c] = 0, view[0xa0] = 0;
            states = 2 | kStrafing;
            first_frame();
            CHECK(!g_lock.entity && !target() && !g_hunting);
            hero.Place(0, 0), hero.Face(0, -1);
            At<float>(hero.turning, 0x3c) = At<float>(hero.turning, 0x44) = 0, hero.turning[kSkip] = 0;
            pitch = 0;
            place(a, 0, 10, 0), place(b, 80, 10, 0), place(c, -80, 10, 0);
            combat(true);
        };

        // The game's own turning: the stick to the right turns to the right.
        first_reset();
        place(a, 180, 30, 0), place(b, 180, 30, 0), place(c, 180, 30, 0);
        look(1, 0), first_run(0.2f);
        CHECK(hero.Facing()[0] > 0.1f && !g_lock.entity);
        const float plain = hero.Facing()[0];
        look(0, 0), first_frame();
        const float still = hero.Facing()[0];
        first_run(0.2f);
        CHECK(std::fabs(hero.Facing()[0] - still) < 1e-4f);

        // Held: the view comes to the enemy, up and down too, softly and as fast at any frame rate.
        for (int button_action : {0x3c, 0x3d}) {
            for (int how_fast : {1, 2, 3}) {
                g_first = how_fast;
                float quarter = 0;
                for (int fps : {30, 60, 144, 240}) {
                    dt = 1.0f / fps;
                    first_reset();
                    place(a, 25, 12, 3);
                    g_log.clear();
                    hold(true, button_action);
                    first_frame();
                    CHECK(target() == a.entity && Logged("PC_AILISH aims at A"));
                    const float after = std::fabs(yaw_off(a));
                    CHECK(after > 10 && after < 25);          // no jump
                    first_run(0.1f - dt);
                    const float now = std::fabs(yaw_off(a));
                    if (fps == 30) quarter = now;
                    CHECK(std::fabs(now - quarter) < 1.5f);
                    first_run(2);
                    CHECK(std::fabs(yaw_off(a)) < 0.3f && std::fabs(pitch_off(a)) < 0.3f && pitch > 0.1f);
                    CHECK(target() == a.entity);
                    // Released: free again, and nothing moves on.
                    hold(false, button_action), first_frame();
                    CHECK(!g_lock.entity && !target() && Logged("released, button"));
                    const float facing = hero.Facing()[0];
                    automatic = 1;
                    place(a, -20, 12, 0), At<DWORD>(a.arbiter, kStates) = 0x8000, first_run(0.5f);
                    CHECK(std::fabs(hero.Facing()[0] - facing) < 1e-3f);
                }
            }
        }
        g_first = 2;
        // Everybody who fights in first person, also in the shadow world.
        dt = 1.0f / 60;
        for (const char* name : {"PC_ALEXINE", "PC_ELCO", "PC_AILISH"}) {
            hero.name.text = name;
            first_reset();
            place(a, 25, 12, 3);
            hold(true), first_run(2);
            CHECK(target() == a.entity && std::fabs(yaw_off(a)) < 0.3f && std::fabs(pitch_off(a)) < 0.3f);
            hold(false), first_frame();
            CHECK(!g_lock.entity && !target());
        }
        // A short press keeps the lock until the next press.
        for (int button_action : {0x3c, 0x3d}) {
            first_reset();
            place(a, 25, 12, 0);
            hold(true, button_action), first_run(0.1f), hold(false, button_action), first_run(2);
            CHECK(target() == a.entity && std::fabs(yaw_off(a)) < 0.3f);
            g_log.clear();
            hold(true, button_action), first_run(1);
            CHECK(!g_lock.entity && !target() && Logged("released, button"));
            hold(false, button_action), first_run(0.1f);
            CHECK(!g_lock.entity);
            hold(true, button_action), first_run(0.1f);
            CHECK(target() == a.entity);
        }
        // Why a press does nothing is in the log.
        first_reset();
        place(a, 120, 12, 0), place(b, 180, 12, 0), place(c, -120, 12, 0);
        g_log.clear();
        hold(true), first_run(0.3f);
        CHECK(!g_lock.entity && Logged("no enemy near the crosshair"));
        first_reset();
        g_first = 0;
        g_log.clear();
        hold(true), first_run(0.3f);
        CHECK(!g_lock.entity && Logged("cannot lock on now: turned off in first person"));
        g_first = 2;
        // The enemy runs across, 6 m a second 8 m away: it stays in the crosshair.
        for (int fps : {30, 60, 240}) {
            dt = 1.0f / fps;
            first_reset();
            place(a, 0, 8, 0);
            hold(true), first_run(0.5f);
            float worst = 0;
            for (int i = 0; i < fps * 2; ++i) {
                a.Place(a.X() + 6 * dt * (i < fps ? 1 : -1), a.Z());
                first_frame();
                worst = std::max(worst, std::fabs(yaw_off(a)));
            }
            CHECK(target() == a.entity && worst < 3.0f);
        }
        dt = 1.0f / 60;
        // The character circles by itself with the left stick: still on it.
        first_reset();
        hold(true), first_run(0.5f);
        for (int i = 0; i < 120; ++i) hero.Place(hero.X() + 5 * dt, hero.Z()), first_frame();
        CHECK(std::fabs(yaw_off(a)) < 3);

        // Fine adjustment: stays where the player puts it, within limits; not a flick.
        first_reset();
        hold(true), first_run(0.5f);
        for (float x = 0; x < 0.5f; x += 0.05f) look(x, 0), first_frame();
        first_run(0.1f), look(0, 0), first_run(1);
        const float adjusted = std::fabs(yaw_off(a));
        CHECK(target() == a.entity && adjusted > 1 && adjusted < 9.1f);
        look(0, 0.6f), first_run(0.2f), look(0, 0), first_run(1);
        CHECK(target() == a.entity && std::fabs(pitch_off(a)) > 0.5f && std::fabs(pitch_off(a)) < 9.1f && std::fabs(std::fabs(yaw_off(a)) - adjusted) < 0.2f);
        for (float x = 0; x < 1; x += 0.05f) look(x, 0), first_frame();
        first_run(3);
        CHECK(target() == a.entity && std::fabs(yaw_off(a)) < 9.5f);  // pushed all the time: held back
        look(0, 0), first_run(1);
        CHECK(std::fabs(yaw_off(a)) < 9.1f);

        // A strong push at once: the next one on that side.
        first_reset();
        place(b, 30, 10, 0), place(c, -30, 10, 0);
        hold(true), first_run(0.5f);
        CHECK(target() == a.entity);
        look(1, 0), first_run(0.1f);
        CHECK(target() == b.entity);
        look(0, 0), first_run(1);
        CHECK(target() == b.entity && std::fabs(yaw_off(b)) < 0.3f);
        look(-1, 0), first_run(0.05f), look(0, 0), first_run(0.5f);
        CHECK(target() == a.entity);
        look(-1, 0), first_run(0.05f), look(0, 0), first_run(0.5f);
        CHECK(target() == c.entity);

        // Held with nobody near the crosshair: nothing, until it comes near one.
        first_reset();
        place(a, 70, 10, 0), At<DWORD>(b.arbiter, kStates) = 0x8000;
        hold(true), first_run(0.3f);
        CHECK(!g_lock.entity);
        look(1, 0);
        for (int i = 0; i < 300 && !g_lock.entity; ++i) first_frame(), Sleep(1);
        CHECK(target() == a.entity);
        // It dies: the next one near, otherwise free while still held.
        look(0, 0), first_run(1);
        place(b, 80, 10, 0), At<DWORD>(b.arbiter, kStates) = 0;
        At<DWORD>(a.arbiter, kStates) = 0x8000, first_run(1);
        CHECK(target() == b.entity && std::fabs(yaw_off(b)) < 1);
        At<DWORD>(b.arbiter, kStates) = 0x8000, first_run(0.2f);
        CHECK(!g_lock.entity && !target());

        // Ranged: far away too, but not without end.
        first_reset();
        place(a, 5, 33, 0);
        hold(true), first_run(0.5f);
        CHECK(target() == a.entity);
        place(a, 5, 39, 0), first_run(0.2f);
        CHECK(target() == a.entity);
        place(a, 5, 41, 0), first_run(0.05f);
        CHECK(!g_lock.entity);

        // Not locked: slower over an enemy, both ways; elsewhere and with a mouse as in the original.
        auto turned = [&](float x, float y, bool stick) {
            hero.Face(0, -1), pitch = std::atan2(0.9f - 1.7f * 0.93f, 10.0f);
            g_aim.pitch = pitch;
            look(x, y);
            if (!stick) g_pad = {};
            first_frame();
            const float up = pitch - std::atan2(0.9f - 1.7f * 0.93f, 10.0f), side = hero.Facing()[0];
            look(0, 0);
            return x != 0 ? side : up;
        };
        automatic = 1;
        first_reset();
        const float over = turned(0.6f, 0, true), over_up = turned(0, 0.6f, true), mouse = turned(0.6f, 0, false);
        place(a, 180, 10, 0);
        const float away = turned(0.6f, 0, true), away_up = turned(0, 0.6f, true);
        CHECK(over > 0 && std::fabs(over / away - 0.5f) < 0.02f && std::fabs(mouse / away - 1) < 0.001f);
        CHECK(over_up != 0 && std::fabs(over_up / away_up - 0.5f) < 0.02f);
        CHECK(plain > 0);

        // Off, outside of combat, and while a skill waits
        first_reset();
        g_first = 0;
        hold(true), first_run(0.3f);
        CHECK(!g_lock.entity && std::fabs(turned(0.6f, 0, true) / away - 1) < 0.001f);
        g_first = 2;
        first_reset();
        combat(false);
        hold(true), first_run(0.3f);
        CHECK(!g_lock.entity);
        first_reset();
        hold(true), first_run(0.5f);
        time_left = 2, hero.skill[0x6c] = 1, pad[0x1d0] &= ~2;
        place(a, 20, 10, 0), first_run(0.3f);
        CHECK(target() == a.entity && std::fabs(yaw_off(a)) > 19);
        time_left = -1, hero.skill[0x6c] = 0, pad[0x1d0] |= 2, first_run(2);
        CHECK(std::fabs(yaw_off(a)) < 0.5f);
        // Out of first person
        states = 2, first_frame();
        CHECK(!g_lock.entity && !target());

        // ---------------------------------------------------------- marker
        static BYTE scene[0x100], world_view[0x100], camera[0x300];
        *static_cast<void**>(Va(0x808d58)) = scene;
        At<void*>(scene, 0x40) = world_view;
        DWORD writable;
        VirtualProtect(Va(0x74e000), 0x1000, PAGE_READWRITE, &writable);
        VirtualProtect(Va(0x804000), 0x1000, PAGE_READWRITE, &writable);
        const int width = 1280, height = 720;
        *static_cast<int*>(Va(0x74ec9c)) = width, *static_cast<int*>(Va(0x74eca0)) = height;
        // The whole screen is drawn to.
        for (unsigned at : {0x8041f8, 0x8041fc, 0x804828, 0x80482c}) *static_cast<float*>(Va(at)) = 0;
        *static_cast<float*>(Va(0x804200)) = *static_cast<float*>(Va(0x804830)) = static_cast<float>(width);
        *static_cast<float*>(Va(0x804204)) = *static_cast<float*>(Va(0x804834)) = static_cast<float>(height);
        first_reset();
        states = 2, hero.name.text = "PC_Tal", hero.arbiter[kWeapon] = 0x10;
        At<float>(camera, 0xd0) = 60 * kDegree, At<float>(camera, 0xd4) = 0.1f, At<float>(camera, 0xd8) = 1000;
        const float eye[3] = {1.5f, 2.6f, 5}, aim_at[3] = {0, 0.9f, -6}, up[3] = {0, 1, 0};
        float look_at[16], inverse[16];
        reinterpret_cast<float*(WINAPI*)(float*, const float*, const float*, const float*)>(GetProcAddress(d3dx, "D3DXMatrixLookAtLH"))(look_at, eye, aim_at, up);
        reinterpret_cast<float*(WINAPI*)(float*, float*, const float*)>(GetProcAddress(d3dx, "D3DXMatrixInverse"))(inverse, nullptr, look_at);
        std::copy(inverse, inverse + 16, &At<float>(camera, 0x90));
        Matrices(camera);
        View seen;
        CHECK(!WorldView(&seen));
        At<void*>(world_view, 0x7c) = camera;
        CHECK(WorldView(&seen));
        for (int i = 0; i < 12; ++i) CHECK(std::fabs(seen.view[i] - look_at[i]) < 1e-5f);
        // The same place on the screen as with Direct3D's own function.
        const auto project = reinterpret_cast<float*(WINAPI*)(float*, const float*, const D3DVIEWPORT9*, const float*, const float*, const float*)>(GetProcAddress(d3dx, "D3DXVec3Project"));
        const float same[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        const D3DVIEWPORT9 port = {0, 0, static_cast<DWORD>(width), static_cast<DWORD>(height), 0, 1};
        for (float x : {-3.0f, 0.0f, 4.0f}) for (float y : {0.0f, 2.0f}) for (float z : {0.0f, -9.0f}) {
            const float p[3] = {x, y, z};
            float want[3], sx, sy;
            project(want, p, &port, seen.projection, seen.view, same);
            CHECK(Project(seen, p, &sx, &sy) > 0 && std::fabs(sx * width - want[0]) < 0.05f && std::fabs(sy * height - want[1]) < 0.05f);
        }
        const float behind[3] = {0, 1, 20};
        float bx, by;
        CHECK(Project(seen, behind, &bx, &by) == 0);

        a.Place(0, -5), b.Place(3.5f, -7), c.Place(-50, -40);
        CHECK(g_frame == &OnFrame);
        IDirect3DDevice9* dev = Device(width, height);
        if (!dev) {
            printf("SKIP drawing the marker: no Direct3D device\n");
        } else {
            auto draw = [&](ULONGLONG shown_for) {
                dev->Clear(0, nullptr, D3DCLEAR_TARGET, 0x4A5A48, 1, 0);
                g_lock.seen = GetTickCount64();
                g_shown = {Locked(hero.entity), GetTickCount64() - shown_for, true};
                g_frame(dev, nullptr);
                return Pixels(dev, width, height);
            };
            auto painted = [&](const std::vector<DWORD>& p, float* cx, float* cy) {
                double x = 0, y = 0;
                int n = 0;
                for (int i = 0; i < width * height; ++i) if (p[i] != 0x4A5A48) x += i % width, y += i / width, ++n;
                *cx = n ? static_cast<float>(x / n) : 0, *cy = n ? static_cast<float>(y / n) : 0;
                return n;
            };
            float x, y, want_x, want_y;
            CHECK(painted(draw(1000), &x, &y) == 0);         // not locked
            button(0x3c);
            CHECK(target() == a.entity);
            D3DRENDERSTATETYPE watched[] = {D3DRS_ZENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_CULLMODE, D3DRS_FOGENABLE};
            DWORD was[4], is;
            for (int i = 0; i < 4; ++i) dev->GetRenderState(watched[i], &was[i]);
            for (Being* e : {&a, &b}) {
                if (e == &b) right(1), run(0.1f), right(0), run(0.1f);
                CHECK(target() == e->entity);
                const float middle[3] = {e->X(), 0.9f, e->Z()};
                Project(seen, middle, &want_x, &want_y);
                for (ULONGLONG time : {60, 300, 1700}) {
                    const std::vector<DWORD> p = draw(time);
                    const int n = painted(p, &x, &y);
                    CHECK(n > 300 && n < 9000 && std::fabs(x - want_x * width) < 1.5f && std::fabs(y - want_y * height) < 1.5f);
                    CHECK(p[static_cast<int>(want_y * height) * width + static_cast<int>(want_x * width)] == 0x4A5A48);  // the enemy itself stays visible
                }
            }
            for (int i = 0; i < 4; ++i) {
                dev->GetRenderState(watched[i], &is);
                CHECK(is == was[i]);
            }
            for (int i = 0; i + 1 < argc; ++i) {
                if (wcscmp(argv[i], L"picture")) continue;
                std::vector<DWORD> sheet(static_cast<size_t>(width) * height, 0x4A5A48);
                const ULONGLONG times[] = {20, 90, 160, 400, 1200, 2400};
                for (int k = 0; k < 6; ++k) {
                    const std::vector<DWORD> p = draw(times[k]);
                    const int left_edge = std::clamp(static_cast<int>(want_x * width) - 100, 0, width - 200), top = std::clamp(static_cast<int>(want_y * height) - 100, 0, height - 200);
                    for (int row = 0; row < 200; ++row) std::copy_n(&p[(top + row) * width + left_edge], 200, &sheet[(20 + row) * width + 20 + k * 205]);
                }
                Save(argv[i + 1], sheet, width, height);
            }
            // Gone in menus and scenes, when turned off, and with the lock.
            g_lock.seen = GetTickCount64() - 400;
            dev->Clear(0, nullptr, D3DCLEAR_TARGET, 0x4A5A48, 1, 0);
            g_frame(dev, nullptr);
            CHECK(painted(Pixels(dev, width, height), &x, &y) == 0);
            g_marker = 0;
            CHECK(painted(draw(1000), &x, &y) == 0);
            g_marker = 1;
            CHECK(painted(draw(1000), &x, &y) > 0);
            button(0x3c);
            CHECK(!g_lock.entity && painted(draw(1000), &x, &y) == 0);
            At<void*>(world_view, 0x7c) = nullptr;
            button(0x3c);
            CHECK(target() && painted(draw(1000), &x, &y) == 0);
        }
    }

    if (g_failed) { printf("%d of %d checks failed\n", g_failed, g_checks); return 1; }
    printf("PASS lock on, %s (%d checks)\n", alone ? "alone" : last ? "behind the other mods" : "next to the other mods", g_checks);
    return 0;
}
