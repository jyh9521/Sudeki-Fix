// Offline check of the Walk Speed mod (mods/WalkSpeed).
//   build\walk_test.exe <path to SUDEKI.exe>
// Maps the game's image as data and uses its own functions for the playing
// rate of a model, the wanted speed and the first-person movement. The
// characters and the state of the game are made up.
#include "../mods/WalkSpeed/walk_speed.cpp"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <string>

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
static void __cdecl TestLog(const char* fmt, ...) {
    char text[300];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    g_log += std::string(text) + "\n";
}
static std::map<std::string, int> g_ini;
static int __cdecl TestInt(const SudekiFixApi*, const char* key, int fallback) { return g_ini.count(key) ? g_ini[key] : fallback; }
static BOOL __cdecl TestSet(const SudekiFixApi*, const char*, int) { return TRUE; }
static SudekiFixOption g_option;
static BOOL __cdecl TestOption(const SudekiFixApi*, const SudekiFixOption* o) {
    CHECK(o->name && o->info && o->labels && o->changed && (o->max - o->min) / o->step == 10);
    g_option = *o;
    return TRUE;
}
static SudekiFixFrameCallback g_frame;
static void __cdecl TestFrame(SudekiFixFrameCallback cb, void*) { g_frame = cb; }

static LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    printf("FAIL crash %08lX at game address %08X, after %d checks\n%s", e->ExceptionRecord->ExceptionCode,
           (unsigned)(e->ContextRecord->Eip - (DWORD)g_image + 0x400000), g_checks, g_log.c_str());
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 1);
    return 0;
}

static int g_applied;
static void __fastcall Apply(void*) { ++g_applied; }  // passes the rate on to the animation

static float g_way[3];
static void* g_way_of;
static void __cdecl Moved(void* movement, float* way) { memcpy(g_way, way, sizeof(g_way)), g_way_of = movement; }
static __declspec(naked) void MovedStub() {
    __asm {
        push eax
        push dword ptr [esp + 8]
        call Moved
        add esp, 8
        ret 4
    }
}

struct Body {
    BYTE entity[0x200] = {}, arbiter[0x100] = {}, movement[0x100] = {}, model[0x100] = {}, node[0x100] = {}, stats[0x100] = {}, first[0x200] = {};
    void* table[40] = {};
    Body() {
        for (void*& f : table) f = reinterpret_cast<void*>(&Apply);
        At<void*>(entity, 0x44) = node;
        At<void*>(entity, 0x58) = model;
        At<void*>(entity, 0x80) = movement;
        At<void*>(entity, 0x90) = arbiter;
        At<void*>(entity, 0x134) = first;
        At<void*>(arbiter, 0x10) = entity;
        At<DWORD>(arbiter, 0x50) = 1;
        At<void*>(movement, 0x10) = entity;
        At<BYTE>(movement, 0xbe) = 8;
        At<void*>(model, 0) = table;
        At<void*>(model, 0x10) = entity;
        for (int i = 0; i < 4; ++i) At<float>(model, 0x44 + i * 4) = 1;
        first[0x141] = 100, first[0x142] = 80, first[0x143] = 90;
        At<float>(first, 0x144) = 1;
    }
    void Stick(float speed) {  // the game's SetSpeed
        reinterpret_cast<void(__thiscall*)(void*, float, float)>(Va(0x4db070))(arbiter, speed, 1);
        At<float>(movement, 0x28) = At<float>(movement, 0x24);
    }
    float Rate() { return At<float>(model, 0x50); }  // product the animation plays at
    void FirstPerson(float x, float z, float speed) {  // the game's 0x4dc530
        const float way[3] = {x, 0, z};
        void* fn = Va(0x4dc530);
        void* self = arbiter;
        __asm {
            lea eax, way
            mov ecx, self
            push speed
            call fn
        }
    }
};
static bool Near(float a, float b) { return std::fabs(a - b) < 0.0001f; }

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP walk: pass the path of SUDEKI.exe\n");
        return 2;
    }
    SetUnhandledExceptionFilter(&OnCrash);
    g_image = reinterpret_cast<BYTE*>(image);
    static SudekiFixApi api = {};
    api.api_version = 1;
    api.struct_size = sizeof(api);
    api.game_dir = L"C:\\nowhere\\";
    api.log = &TestLog;
    api.get_int = &TestInt;
    api.set_int = &TestSet;
    api.add_option = &TestOption;
    api.add_frame_callback = &TestFrame;
    api.write_memory = &TestWrite;
    api.game_address = &TestAddress;
    g_api = &api;
    DWORD old;
    VirtualProtect(Va(0x808000), 0x2000, PAGE_READWRITE, &old);

    static BYTE group[0x200], world[0x40], pad[0x300], ui[0x300], clusters[0x80];
    Body tal, buki, npc;
    const auto set = [](unsigned va, void* p) { *static_cast<void**>(Va(va)) = p; };

    // ---- other code: nothing is changed
    const BYTE nop = 0x90, call = 0xE8;
    TestWrite(Va(0x4dc5ff), &nop, 1);
    CHECK(!SudekiFixModInit(&api) && !g_frame && !g_option.key);
    TestWrite(Va(0x4dc5ff), &call, 1);
    SudekiFixApi v1 = api;
    v1.struct_size = offsetof(SudekiFixApi, game_base);
    CHECK(!SudekiFixModInit(&v1));

    // ---- what the original does in first person
    BYTE jump[5] = {0xE9}, kept[5];
    memcpy(kept, Va(0x4c3650), 5);
    At<int>(jump, 1) = static_cast<int>(reinterpret_cast<BYTE*>(&MovedStub) - static_cast<BYTE*>(Va(0x4c3650)) - 5);
    TestWrite(Va(0x4c3650), jump, 5);
    tal.FirstPerson(0.6f, 0.8f, 1);
    float original[3];
    memcpy(original, g_way, sizeof(original));
    CHECK(g_way_of == tal.movement && std::fabs(original[0]) > 0.1f && std::fabs(original[2]) > 0.1f);
    TestWrite(Va(0x4c3650), kept, 5);

    // ---- installed
    g_ini["Speed"] = 999;
    CHECK(SudekiFixModInit(&api) && g_speed == 200 && g_frame);
    const int target = static_cast<int>(static_cast<BYTE*>(Va(0x4c3650)) - static_cast<BYTE*>(Va(0x4dc604)));
    TestWrite(Va(0x4dc600), &target, 4);
    g_ini.clear();
    CHECK(SudekiFixModInit(&api) && g_speed == 150);
    TestWrite(Va(0x4c3650), jump, 5);
    const auto frame = [] { g_frame(nullptr, nullptr); };

    // nothing is loaded yet, then half of it
    frame();
    set(0x808d94, group);
    frame();
    set(0x808d10, world);
    frame();
    At<void*>(world, 0xc) = world;
    frame();
    set(0x808da4, pad), set(0x808d1c, ui);
    frame();
    set(0x809d78, clusters);
    At<void*>(group, 0x90) = tal.entity;
    At<void*>(group, 0xa8) = buki.entity;  // a gap between the two
    At<void*>(pad, 0x248) = tal.entity;
    At<int>(pad, 0x80) = 1;

    frame();
    CHECK(tal.Rate() == 1 && !g_applied);  // standing
    tal.Stick(1);
    frame();
    CHECK(Near(tal.Rate(), 1.5f) && buki.Rate() == 1 && npc.Rate() == 1 && g_applied == 1);
    frame();
    CHECK(g_applied == 1);  // set once
    buki.Stick(0.4f), npc.Stick(1);
    frame();
    CHECK(Near(buki.Rate(), 1.5f) && npc.Rate() == 1);
    tal.Stick(0);
    frame();
    CHECK(tal.Rate() == 1 && Near(buki.Rate(), 1.5f));
    tal.Stick(1);

    // the option takes effect at once, 100 is the original
    for (int percent = 100; percent <= 200; percent += 10) {
        g_option.changed(percent, g_option.user);
        frame();
        CHECK(Near(tal.Rate(), percent / 100.0f));
    }
    g_option.changed(150, g_option.user);

    // whatever is not exploring has the original speed
    struct { void* object; size_t offset; BYTE on, off; } const states[] = {
        {group, 0xd4, 1, 0}, {clusters, 0x34, 1, 0}, {ui, 0x60, 1, 0}, {ui, 0x1ac, 1, 0}, {pad, 0x80, 3, 1}, {tal.arbiter, 0x60, 1, 0}};
    for (auto& s : states) {
        frame();
        CHECK(Near(tal.Rate(), 1.5f));
        At<BYTE>(s.object, s.offset) = s.on;
        frame();
        CHECK(tal.Rate() == 1);
        tal.FirstPerson(0.6f, 0.8f, 1);
        CHECK(!memcmp(g_way, original, sizeof(g_way)));
        At<BYTE>(s.object, s.offset) = s.off;
    }
    // actions, by the bits the game's own questions read (0x408790 to 0x408aa0)
    for (int bit = 0; bit < 28; ++bit) {
        const bool walks = bit == 0 || bit == 1 || bit == 11 || bit == 17 || bit == 18 || bit == 21 || bit == 22 || bit == 27;
        if (bit == 11 || bit == 18) continue;  // meaning unknown
        At<DWORD>(tal.arbiter, 0x50) = 1u << bit;
        frame();
        CHECK(Near(tal.Rate(), walks ? 1.5f : 1.0f));
    }
    At<DWORD>(tal.arbiter, 0x50) = 1;

    // the factors of scripts and attacks stay as they are
    At<float>(tal.model, 0x48) = 0.5f;
    At<float>(tal.model, 0x44) = 1;
    frame();
    CHECK(Near(tal.Rate(), 0.75f) && At<float>(tal.model, 0x48) == 0.5f && At<float>(tal.model, 0x4c) == 1);
    At<float>(tal.model, 0x48) = 1;

    // first person: the same direction, longer; only for the party
    At<DWORD>(tal.arbiter, 0x50) = 0x400001;
    tal.FirstPerson(0.6f, 0.8f, 1);
    CHECK(g_way_of == tal.movement && Near(g_way[0], original[0] * 1.5f) && Near(g_way[2], original[2] * 1.5f));
    npc.FirstPerson(0.6f, 0.8f, 1);
    CHECK(g_way_of == npc.movement && !memcmp(g_way, original, sizeof(g_way)));
    g_option.changed(100, g_option.user);
    tal.FirstPerson(0.6f, 0.8f, 1);
    CHECK(!memcmp(g_way, original, sizeof(g_way)));

    // the log does not grow without end
    for (int i = 0; i < 100; ++i) group[0xd4] = i & 1, frame();
    CHECK(g_log.size() < 3000);

    // the level is left
    At<void*>(world, 0xc) = nullptr;
    frame();
    set(0x808d94, nullptr);
    frame();

    printf("%s walk: %d checks, %d failed\n", g_failed ? "FAIL" : "PASS", g_checks, g_failed);
    if (g_failed) printf("%s", g_log.c_str());
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_failed ? 1 : 0);
}
