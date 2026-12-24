// Offline check of the Companion Skills mod (mods/CompanionSkills).
//   build\companion_test.exe <path to SUDEKI.exe> [alone | last]
// Runs next to the other mods of this repository, loaded in the order of their
// names; "last" loads this one behind them, "alone" leaves them out.
// Maps the game's image and drives its own code where it can stand alone: the
// update of the skill component (0x4b47a0), whether a skill can be used
// (0x4b4bc0), the tactic (0x4ebfb0), weak references (0x401750), whether the
// turn is done (0x4fb870), stopping a script (0x425f40) and the stack of a
// script (0x5c6390). Using and ending a skill are stand-ins that change what
// the real functions change for the player; characters are made up.
#include "../mods/CompanionSkills/companion_skills.cpp"

#include <cstdarg>
#include <cstdio>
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
static void __cdecl TestDraw(const SudekiFixApi*, int, IDirect3DDevice9*, const wchar_t*, const SudekiFixTextStyle*) {}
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
    CHECK(o->name && o->info && o->labels && o->changed && o->min == 0 && o->max == 2 && o->step == 1 && o->default_value == kActive);
    ++g_options;
    return TRUE;
}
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

// ------------------------------------------------------------ characters
struct Text { int users; const char* text; };
static BYTE g_pad[0x400], g_party[0x200], g_meetings[0x100], g_fade[0x100], g_rumble[0x100], g_tuning[0x1000], g_screen[0x200], g_hud[0x200], g_scripts[0x100], g_machine[0x10100];
struct Being {
    BYTE entity[0x200] = {}, node[0x200] = {}, stats[0x100] = {}, arbiter[0x100] = {}, turning[0x100] = {}, unit[0x200] = {}, status[0x100] = {}, skill[0x100] = {},
         abilities[0x40] = {}, model[0x200] = {}, goals[0x20] = {}, effects[11][0x60] = {}, infos[6][0xb0] = {}, tactics[0x10] = {}, tactic[4][0x20] = {};
    void* tactic_list[4] = {};
    Text name = {1, nullptr};
    int thread[2] = {};
    Being(const char* n, int type, float x, float z) {
        name.text = n;
        void* parts[][2] = {{&entity[kNode], node}, {&entity[kStats], stats}, {&entity[kArbiter], arbiter}, {&entity[kTurning], turning}, {&entity[kUnit], unit},
                            {&entity[kStatus], status}, {&entity[kSkill], skill}, {&entity[kAbilities], abilities}, {&entity[kModel], model}};
        for (auto& p : parts) *static_cast<void**>(p[0]) = p[1], At<void*>(p[1], kOwner) = entity;
        At<void*>(entity, kName) = &name;
        At<int>(unit, kUnitType) = type;
        At<void*>(unit, 0x16c) = goals, At<void*>(unit, 0x170) = goals;
        for (int i = 0; i < 4; ++i) tactic_list[i] = tactic[i];
        const BYTE states[] = {1, 2, kRetreat, 12};
        for (int i = 0; i < 4; ++i) tactic[i][0x19] = states[i];
        At<void*>(tactics, 4) = tactic_list, tactics[9] = 4;
        At<void*>(unit, 0x3c) = tactics;
        for (int i = 0; i < 11; ++i) At<void*>(status, 0x40 + i * 4) = effects[i];
        At<void*>(status, kWeakened) = effects[9], At<void*>(status, kCursed) = effects[10];
        At<float>(stats, kHp) = At<float>(stats, kMaxHp) = 100;
        At<float>(stats, kRadius) = 0.5f;
        At<unsigned>(arbiter, kFlags) = 2, arbiter[0x58] = 2, arbiter[0x60] = 2;  // the weapon is out
        for (int i = 0; i < 4; ++i) At<float>(node, 0xc0 + i * 20) = 1;
        At<float>(node, 0x58) = -1;
        Place(x, z);
    }
    void Learn(std::initializer_list<int> costs) {
        int i = 0;
        for (int c : costs) {
            At<int>(infos[i], kNumber) = i, At<int>(infos[i], kCost) = c;
            At<void*>(skill, kSkills + i * 4) = c ? infos[i] : nullptr;  // 0: this skill is not there
            ++i;
        }
    }
    void Place(float x, float z) { At<float>(node, kPosition) = x, At<float>(node, kPosition + 8) = z; }
    float& Sp() { return At<float>(stats, kSp); }
    float& Hp() { return At<float>(stats, kHp); }
    short& Overrides() { return At<short>(unit, kOverrides); }
    bool Busy() { return skill[kInUse] != 0; }
    void Effect(int which, bool on) { At<BYTE>(At<void*>(status, which), 0x4c) = on; }
};

// ------------------------------------------------------------ stand-ins
static std::vector<int> g_used;
static Being* g_beings[8];
static int g_ended, g_faced;
static void* g_target;
static Being* Of(void* part, size_t ofs) {
    for (Being* b : g_beings) if (b && (ofs ? At<void*>(b->entity, ofs) : b->entity) == part) return b;
    return nullptr;
}
static BYTE __fastcall UseStub(void* skill, void*, int slot) {  // 0x4b4810
    Being* b = Of(skill, kSkill);
    CHECK(b && CanUse(skill, slot) == 0 && g_starting && b->Overrides() == 1);
    At<unsigned>(g_pad, 0x1d0) &= ~2u, ++At<int>(g_meetings, 0x30), ++At<int>(g_hud, 0x54);
    At<float>(g_fade, 0x70) = 5, At<float>(g_fade, 0x74) = 6;
    At<unsigned>(g_tuning, 0xa18) |= 8;
    CHECK(g_hud[0x41] == 1 && g_rumble[0x54] == 0);
    b->Sp() -= At<int>(b->infos[slot], kCost);
    b->skill[kInUse] = 1, At<int>(skill, 0x70) = slot;
    b->thread[0] = 0x1234, b->thread[1] = 1;
    At<void*>(skill, kThread) = b->thread;
    g_used.push_back(At<int>(b->infos[slot], kNumber));
    return 1;
}
static void __cdecl End(void*) {  // 0x4b4e80: eax = CSkill
    At<unsigned>(g_pad, 0x1d0) |= 2, --At<int>(g_meetings, 0x30), --At<int>(g_hud, 0x54);
    At<float>(g_fade, 0x70) = 7, At<float>(g_fade, 0x74) = 8;
    ++g_ended;
}
static __declspec(naked) void EndStub() { __asm { pushad } __asm { push eax } __asm { call End } __asm { add esp, 4 } __asm { popad } __asm { ret } }
// The controls: +0x84 of the pad is 1 when the player moves the character, 0 when they are off.
static int& Controls() { return At<int>(g_pad, 0x84); }
static void __stdcall Count(void* unit, int on) {  // 0x4ec350
    Being* b = Of(unit, kUnit);
    b->Overrides() = static_cast<short>(std::max(b->Overrides() + (on ? 1 : -1), 0));
    if (b->entity != At<void*>(g_pad, 0x248)) return;
    if (on && b->Overrides() == 1) Controls() = 0;
    if (!on && !b->Overrides() && !b->Busy()) Controls() = 1;
}
static BYTE __stdcall Switched(void*, void* from, void* to) {  // 0x4237b0, with what 0x4ef700 does to the controls
    if (from == to) return 0;
    At<void*>(g_pad, 0x248) = to;
    const bool before = Of(from, 0)->Overrides() > 0, now = Of(to, 0)->Overrides() > 0;
    if (before != now) Controls() = now ? 0 : 1;
    return 1;
}
// What the switch button does: the game's call at this address, or its own function.
static void Press(unsigned at, bool game = false) {
    void* fn = static_cast<BYTE*>(Va(at)) + 5 + At<int>(Va(at), 1);
    if (game) fn = Va(at == 0x428464 ? 0x423f60 : 0x424060);
    __asm {
        push esi
        push edi
        push ebx
        lea esi, g_party
        mov edi, esi
        call fn
        pop ebx
        pop edi
        pop esi
    }
}
static BYTE __cdecl QueueFace(Handle* who, Handle* target) {  // 0x4f7890
    At<int>(Of(who->entity, 0)->goals, 8) = 1;
    ++g_faced, g_target = target->entity;
    return 1;
}
static void __cdecl Turn(void* turning, const float* way) {
    Being* b = Of(turning, kTurning);
    for (int i = 0; i < 3; ++i) At<float>(b->node, 0x50 + i * 4) = way[i];
}
static __declspec(naked) void TurnStub() {  // 0x4b6e50: edi = turning, eax = direction
    __asm { pushad } __asm { push eax } __asm { push edi } __asm { call Turn } __asm { add esp, 8 } __asm { popad } __asm { ret 4 }
}
static int g_stopped, g_unlocked;
static void __cdecl Stop(int thread) {
    CHECK(thread == 0x1234);
    ++g_stopped;
    for (Being* b : g_beings) if (b && b->thread[0] == thread) b->thread[0] = 0;
}
static __declspec(naked) void StopStub() { __asm { pushad } __asm { push esi } __asm { call Stop } __asm { add esp, 4 } __asm { popad } __asm { ret } }  // 0x5c3ac0
static void __stdcall Unlock(int how) { CHECK(how == 2); ++g_unlocked; }  // 0x4e45d0
static __declspec(naked) void TrueStub() { __asm { mov eax, 1 } __asm { ret } }
static __declspec(naked) void Ret4Stub() { __asm { ret 4 } }
static void __fastcall UnitStub(void*, void*, void*) {}

// ------------------------------------------------------------ scripts
static int g_passed;
static void* g_picked;
static DWORD g_top;
static int __fastcall Original(void* thread) {
    ++g_passed;
    g_picked = *static_cast<void**>(Va(0x7c3b44));
    if (At<int>(thread, kItems) > 1) g_top = At<DWORD*>(thread, kTop)[1];
    return 7;
}
static DWORD g_answer;
static int __fastcall Answer(void* thread) { *At<DWORD*>(thread, kTop) = g_answer; return 0; }  // a function of the game that was asked something
static int g_deleted;
static void* __fastcall Delete(void* self, void*, int) { ++g_deleted; return self; }
static void __fastcall Destroy(void*) {}
static void* g_counted_table[] = {&Delete, &Destroy};
struct Counted { void* table = g_counted_table; int users = 1; };
struct Script {
    BYTE thread[0x80] = {};
    unsigned code[8] = {};
    explicit Script(std::initializer_list<DWORD> stack, int room = 8) {
        DWORD* cells = static_cast<DWORD*>(Fn<void*(__cdecl*)(size_t)>(0x402da0)(room * 4));
        At<void*>(thread, 0x1c) = cells, At<int>(thread, kRoom) = room;
        At<DWORD*>(thread, kTop) = cells + room;
        for (DWORD v : stack) *--At<DWORD*>(thread, kTop) = v, ++At<int>(thread, kItems);
        At<void*>(g_machine, 0x14) = code;
    }
    int Run(unsigned slot, const char* name) {
        code[0] = Hash(name), At<unsigned>(thread, kPc) = 0;
        return At<Op>(Va(slot), 0)(thread);
    }
    int Items() { return At<int>(thread, kItems); }
    float Result() { return At<float>(At<void*>(thread, kTop), 0); }
    unsigned Pc() { return At<unsigned>(thread, kPc); }
};
static void* __cdecl TestAlloc(size_t n) { return malloc(n); }
static void __cdecl TestFree(void* p) { free(p); }
static void* __cdecl TestCopy(void* to, const void* from, size_t n) { return memcpy(to, from, n); }

static unsigned GameHash(const char* text) {
    void* fn = Va(0x401680);
    unsigned hash = 0;
    __asm {
        push esi
        push ebx
        mov edx, text
        call fn
        mov hash, eax
        pop ebx
        pop esi
    }
    return hash;
}

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) { printf("usage: companion_test <SUDEKI.exe> [alone | last]\n"); return 2; }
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

    // Unknown code: nothing is changed.
    const BYTE first = *static_cast<BYTE*>(Va(0x4f7890)), odd = 0x90;
    TestWrite(Va(0x4f7890), &odd, 1);
    CHECK(!SudekiFixModInit(&api) && g_options == 0 && Logged("game code at 004F7890") && Logged("companion skills: OFF"));
    CHECK(At<void*>(Va(0x6cbae0), 0) == Va(0x4b47a0) && At<void*>(Va(0x723fa0), 0) == Va(0x5c4970));
    TestWrite(Va(0x4f7890), &first, 1);
    g_log.clear();

    if (!alone) CHECK(LoadOther(L"combo_assist.dll"));
    if (last) CHECK(LoadOther(L"lock_on.dll") && LoadOther(L"skill_aim.dll") && LoadOther(L"walk_speed.dll"));
    CHECK(SudekiFixModInit(&api) && g_options == 1 && Logged("companion skills 1.3: ready"));
    if (!alone && !last) CHECK(LoadOther(L"lock_on.dll") && LoadOther(L"skill_aim.dll") && LoadOther(L"walk_speed.dll"));
    if (!alone) CHECK(Logged("skill aim 1.") && Logged("lock on 1.") && Logged(": ready, level") && !Logged("unexpected") && !Logged("OFF"));

    // The game's own hash of a name.
    for (const char* text : {"TsaLock|B", "IsSpecialAttackCamEnabled", "PlaySpotCue|S"}) {
        CHECK(GameHash(text) == Hash(text));
    }

    DWORD old;
    VirtualProtect(Va(0x7c0000), 0x4a000, PAGE_READWRITE, &old);
    Jump(0x4b4810, reinterpret_cast<void*>(&UseStub));
    Jump(0x4b4e80, &EndStub);
    Jump(0x4b5450, &Ret4Stub);
    Jump(0x4d0250, &TrueStub);
    Jump(0x4ec350, reinterpret_cast<void*>(&Count));
    Jump(0x4237b0, reinterpret_cast<void*>(&Switched));
    Jump(0x40b440, &TrueStub), Jump(0x40b4c0, &TrueStub);  // the HUD
    Jump(0x4f7890, reinterpret_cast<void*>(&QueueFace));
    Jump(0x4b6e50, &TurnStub);
    Jump(0x5c3ac0, &StopStub);
    Jump(0x4e45d0, reinterpret_cast<void*>(&Unlock));
    Jump(0x402da0, reinterpret_cast<void*>(&TestAlloc));
    Jump(0x402fb0, reinterpret_cast<void*>(&TestFree));
    Jump(0x64e600, reinterpret_cast<void*>(&TestCopy));
    g_unit_update = reinterpret_cast<decltype(g_unit_update)>(&UnitStub);
    *static_cast<BYTE*>(Va(0x7c2fd9)) = 1;  // every skill counts as learned
    *static_cast<void**>(Va(0x808da4)) = g_pad, *static_cast<void**>(Va(0x808d94)) = g_party;
    *static_cast<void**>(Va(0x809d78)) = g_meetings, *static_cast<void**>(Va(0x809d80)) = g_fade;
    *static_cast<void**>(Va(0x808d8c)) = g_rumble, *static_cast<void**>(Va(0x808dd0)) = g_tuning;
    *static_cast<void**>(Va(0x808d1c)) = g_screen, At<void*>(g_screen, 0x174) = g_hud;
    *static_cast<void**>(Va(0x808d9c)) = g_scripts, *static_cast<void**>(Va(0x7c310c)) = g_machine;

    static Being tal("PC_Tal", 5, 0, 0), ailish("pc_ailish", 5, 2, 0), buki("PC_Buki", 5, -2, 0), elco("PC_Elco", 5, 0, 2);
    static Being a("MON_A", kGeneral, 0, -3), b("MON_B", kGeneral, 1, -4), boss("BOSS", kBoss, 200, 200), npc("NPC", 4, 0, -1);
    Being* const all[] = {&tal, &ailish, &buki, &elco, &a, &b, &boss, &npc};
    std::copy(all, all + 8, g_beings);
    tal.Learn({40, 75, 30, 20, 30, 10}), ailish.Learn({60, 30, 75, 45, 80, 40});
    buki.Learn({25, 35, 60, 50, 80, 40}), elco.Learn({40, 55, 30, 35, 50, 80});
    for (int i = 0; i < 4; ++i) {
        all[i]->Sp() = At<float>(all[i]->stats, kMaxSp) = 100;
        At<void*>(g_party, 0x90 + i * 0xc) = all[i]->entity;
    }
    At<void*>(g_pad, 0x248) = tal.entity;
    At<int>(g_party, 0xcc) = 4, Controls() = 1;

    BYTE state[0x20] = {};
    At<float>(state, 0xc) = 1.0f / 60;
    float cast = 2;  // seconds a skill takes
    float used_for[4] = {};
    int together = 0;
    auto reset = [&] {
        At<unsigned>(g_pad, 0x1d0) = 0xf, At<int>(g_meetings, 0x30) = 3, At<int>(g_hud, 0x54) = 1, g_hud[0x41] = 0, g_rumble[0x54] = 1;
        At<float>(g_fade, 0x70) = 1, At<float>(g_fade, 0x74) = 2, At<unsigned>(g_tuning, 0xa18) = 0x40;
    };
    auto untouched = [&] {
        return At<unsigned>(g_pad, 0x1d0) == 0xf && At<int>(g_meetings, 0x30) == 3 && At<int>(g_hud, 0x54) == 1 && !g_hud[0x41] && g_rumble[0x54] == 1 &&
               At<float>(g_fade, 0x70) == 1 && At<float>(g_fade, 0x74) == 2 && At<unsigned>(g_tuning, 0xa18) == 0x40;
    };
    auto frame = [&] {
        for (Being* e : all) reinterpret_cast<void(__thiscall*)(void*, void*)>(At<void*>(Va(0x6d4974), 0))(e->unit + 0x18, state);
        int busy = 0;
        for (int i = 0; i < 4; ++i) {
            Being& p = *all[i];
            At<int>(p.goals, 8) = 0;
            if (p.Busy()) {
                ++busy;
                used_for[i] += 1.0f / 60;
                if (used_for[i] >= cast) p.thread[0] = 0;
            } else {
                used_for[i] = 0;
            }
            reinterpret_cast<void(__thiscall*)(void*, void*)>(At<void*>(Va(0x6cbae0), 0))(p.skill + 0x18, state);
        }
        together = std::max(together, busy);
    };
    auto run = [&](float seconds) { for (int i = 0; i < seconds * 60; ++i) frame(); };
    auto fresh = [&] {  // a new fight
        const int level = g_level;
        g_level = kOff, run(4), g_level = level;
        for (Mate& m : g_mates) m.wait = 0, m.healed = 100, m.last = -1;
        g_gap = 0, g_used.clear(), g_ended = g_faced = g_stopped = g_unlocked = together = 0, g_target = nullptr;
        for (int i = 0; i < 4; ++i) all[i]->Sp() = all[i]->Hp() = 100, At<unsigned>(all[i]->arbiter, kFlags) = 2;
        reset();
    };
    auto only = [&](Being* who) {  // the others have no SP
        for (int i = 0; i < 4; ++i) if (all[i] != who) all[i]->Sp() = 0;
    };
    auto quiet = [&] {
        for (int i = 0; i < 4; ++i) if (all[i]->Overrides() || all[i]->Busy()) return false;
        return untouched();
    };

    // Not in combat, or switched off: nothing happens.
    fresh();
    run(20);
    CHECK(g_used.empty() && quiet());
    g_party[0xd4] = 1;
    g_level = kOff;
    fresh(), run(20);
    CHECK(g_used.empty() && quiet());

    // Active: the companions use skills, one at a time; the player's character does not.
    g_level = kActive;
    fresh(), run(12);
    CHECK(g_used.size() >= 3 && tal.Sp() == 100 && together == 1 && g_faced > 0);
    CHECK(Logged("companion skills: PC_Buki uses skill") && !Logged("PC_Tal uses"));
    g_level = kOff, run(3), g_level = kActive;
    CHECK(g_ended == static_cast<int>(g_used.size()));
    g_party[0xd4] = 0, run(4), g_party[0xd4] = 1;
    CHECK(quiet());

    // While a skill is under way the player's side is as before, and the player may use a skill.
    fresh(), only(&buki);
    for (int i = 0; i < 600 && !buki.Busy(); ++i) { frame(); CHECK(untouched()); }
    CHECK(buki.Busy() && untouched() && buki.Overrides() == 1 && CanUse(tal.skill, 0) != 4);
    CHECK(g_target == a.entity || g_target == b.entity);
    CHECK(At<float>(buki.node, 0x58) < -0.5f && At<float>(buki.node, 0x50) > 0);  // faces the enemies
    // It becomes the player's character meanwhile: control comes back when the skill ends.
    At<void*>(g_pad, 0x248) = buki.entity;
    run(3);
    CHECK(!buki.Busy() && buki.Overrides() == 0 && untouched());
    const size_t before = g_used.size();
    buki.Sp() = 100, run(20);
    CHECK(g_used.size() == before && buki.Sp() == 100);
    At<void*>(g_pad, 0x248) = tal.entity;

    // It becomes the player's character while it is still turning: nothing is used.
    fresh(), only(&buki);
    for (int i = 0; i < 600 && !buki.Overrides(); ++i) frame();
    CHECK(buki.Overrides() == 1 && !buki.Busy());
    At<void*>(g_pad, 0x248) = buki.entity;
    frame();
    CHECK(buki.Overrides() == 0 && g_used.empty());
    At<void*>(g_pad, 0x248) = tal.entity;

    // The player's skill is under way: the companions wait, and the game's mark for it stays.
    fresh();
    At<unsigned>(g_tuning, 0xa18) |= 8;
    run(10);
    CHECK(g_used.empty() && (At<unsigned>(g_tuning, 0xa18) & 8));

    // The target is gone while turning.
    fresh(), only(&buki);
    for (int i = 0; i < 600 && !buki.Overrides(); ++i) frame();
    At<unsigned>(a.arbiter, kFlags) |= kDying, At<unsigned>(b.arbiter, kFlags) |= kDead;
    run(10);
    CHECK(g_used.empty() && quiet());
    At<unsigned>(a.arbiter, kFlags) = At<unsigned>(b.arbiter, kFlags) = 2;

    // Out of reach, higher up, or already done for.
    fresh();
    a.Place(80, 80), b.Place(-80, 80), run(10);
    CHECK(g_used.empty());
    a.Place(0, -3), b.Place(1, -4);
    fresh();
    At<float>(a.node, kPosition + 4) = At<float>(b.node, kPosition + 4) = 9, run(10);
    CHECK(g_used.empty());
    At<float>(a.node, kPosition + 4) = At<float>(b.node, kPosition + 4) = 0;

    // Healing: only when somebody is hurt, also with little SP left; the one who fell comes first.
    fresh(), only(&ailish);
    ailish.Sp() = 40, buki.Hp() = 30, run(3);
    CHECK(g_used == std::vector<int>{5} && ailish.Sp() == 0);
    fresh(), only(&ailish);
    At<unsigned>(buki.arbiter, kFlags) |= kConcussed, run(3);
    CHECK(g_used == std::vector<int>{2});
    fresh(), only(&ailish);
    ailish.Sp() = 40, run(10);
    CHECK(std::count(g_used.begin(), g_used.end(), 5) == 0);

    // Support skills: in a serious fight, not when the party has the effect.
    boss.Place(0, -20);
    fresh(), only(&tal);
    At<void*>(g_pad, 0x248) = buki.entity, a.Place(0, -20), b.Place(0, -21), run(3);
    CHECK(g_used == std::vector<int>{0});
    for (int i = 0; i < 4; ++i) all[i]->Effect(kProtect, true);
    fresh(), only(&tal), run(10);
    CHECK(g_used.empty());
    for (int i = 0; i < 4; ++i) all[i]->Effect(kProtect, false);
    boss.Place(200, 200), a.Place(0, -3), b.Place(1, -4);
    At<void*>(g_pad, 0x248) = tal.entity;

    // Told to retreat: no attacks.
    for (int i = 1; i < 4; ++i) At<float>(all[i]->stats, 0x40) = 2;
    CHECK(Tactic(buki.unit) == kRetreat);
    fresh(), only(&buki), run(10);
    CHECK(g_used.empty());
    for (int i = 1; i < 4; ++i) At<float>(all[i]->stats, 0x40) = 0;

    // The party of the shadow world: Kazel, Alexine and Nico do what Tal, Ailish and Buki do.
    {
        const Skill* light[] = {SkillsOf(tal.entity), SkillsOf(ailish.entity), SkillsOf(buki.entity)};
        Being* const party[] = {&tal, &ailish, &buki};
        const char* const shadow[] = {"PC_KAZEL", "PC_ALEXINE", "PC_NICO"};
        const char* names[3];
        for (int i = 0; i < 3; ++i) names[i] = party[i]->name.text, party[i]->name.text = shadow[i];
        for (int i = 0; i < 3; ++i) CHECK(light[i] && SkillsOf(party[i]->entity) == light[i]);
        for (Being* who : {&ailish, &buki, &tal}) {
            At<void*>(g_pad, 0x248) = who == &tal ? elco.entity : tal.entity;
            fresh(), only(who), g_log.clear(), run(12);
            CHECK(!g_used.empty() && Logged((std::string("companion skills: ") + who->name.text + " uses skill").c_str()));
        }
        At<void*>(g_pad, 0x248) = tal.entity;
        fresh(), only(&ailish);
        ailish.Sp() = 40, buki.Hp() = 30, run(3);
        CHECK(g_used == std::vector<int>{5});
        fresh(), only(&ailish);
        At<unsigned>(buki.arbiter, kFlags) |= kConcussed, run(3);
        CHECK(g_used == std::vector<int>{2});
        fresh(), g_log.clear(), run(20);
        CHECK(tal.Sp() == 100 && !Logged("PC_KAZEL uses") && together == 1);
        for (int i = 0; i < 3; ++i) party[i]->name.text = names[i];
        elco.name.text = "PC_Somebody";
        CHECK(!SkillsOf(elco.entity));
        elco.name.text = "PC_Elco";
        fresh(), run(3);
    }

    // Conservative: fewer skills, at least 40 of 100 SP stay.
    auto spent = [&](int level) {
        g_level = level;
        fresh();
        for (int i = 0; i < 60; ++i) {
            run(1);
            for (int k = 1; k < 4; ++k) if (level == kConservative) CHECK(all[k]->Sp() >= 40);
        }
        return g_used.size();
    };
    const size_t careful = spent(kConservative), eager = spent(kActive);
    printf("skills used in a minute, SP not refilled: %u conservative, %u active\n", (unsigned)careful, (unsigned)eager);
    CHECK(careful > 0 && eager > careful);
    // The time between two skills when SP never run out.
    for (int level : {kConservative, kActive}) {
        g_level = level;
        fresh();
        float since = 1000, least = 1000;
        size_t count = 0;
        for (int i = 0; i < 120 * 60; ++i) {
            buki.Sp() = 100, ailish.Sp() = elco.Sp() = 0;
            frame();
            since += 1.0f / 60;
            if (g_used.size() != count) count = g_used.size(), least = std::min(least, since), since = 0;
        }
        CHECK(count >= 3 && least > kRules[level].cooldown);
    }

    // Switched off in the middle of a skill: it ends properly.
    g_level = kActive;
    fresh(), only(&buki);
    for (int i = 0; i < 600 && !buki.Busy(); ++i) frame();
    g_level = kOff, run(3);
    CHECK(quiet() && g_ended == 1);
    g_level = kActive;

    // A script that never ends is stopped, and the references come out even.
    fresh(), only(&buki);
    cast = 1000, run(40);
    CHECK(g_stopped >= 1 && g_unlocked == g_stopped && g_ended == g_stopped && !buki.Busy() && buki.Overrides() == 0 && buki.thread[1] == 1);
    CHECK(Logged("did not end, stopped") && Logged("waiting for nothing"));
    cast = 2;

    // ------------------------------------------------------------ switching characters
    auto line_up = [&](std::initializer_list<Being*> party) {
        for (int i = 0; i < 4; ++i) Assign(&At<Handle>(g_party, 0x90 + i * 0xc), nullptr);
        int i = 0;
        for (Being* p : party) Assign(&At<Handle>(g_party, 0x90 + i++ * 0xc), p->entity);
        At<int>(g_party, 0xcc) = i;
        At<void*>(g_pad, 0x248) = (*party.begin())->entity, Controls() = 1;
    };
    auto until_cast = [&](Being& who) {
        for (int i = 0; i < 600 && !who.Busy(); ++i) frame();
        return who.Busy() && who.Overrides() == 1;
    };
    auto lead = [&] { return At<void*>(g_pad, 0x248); };
    line_up({&tal, &buki, &ailish, &elco});
    // The game alone: the controls go off with the change to a companion that is using a skill.
    fresh(), only(&buki);
    CHECK(until_cast(buki));
    Press(0x428480, true);
    CHECK(lead() == buki.entity && Controls() == 0);
    run(3);
    CHECK(Controls() == 1 && !buki.Overrides());
    // With the mod it is passed over in both directions, and its flags stay as they were.
    for (unsigned button : {0x428480u, 0x428464u}) {
        line_up(button == 0x428480 ? std::initializer_list<Being*>{&tal, &buki, &ailish, &elco} : std::initializer_list<Being*>{&tal, &elco, &ailish, &buki});
        fresh(), only(&buki);
        CHECK(until_cast(buki));
        const unsigned flags = At<unsigned>(buki.arbiter, kFlags);
        Press(button);
        CHECK(lead() == ailish.entity && Controls() == 1 && buki.Busy() && At<unsigned>(buki.arbiter, kFlags) == flags);
        Press(button);
        CHECK(lead() != buki.entity && lead() != ailish.entity && Controls() == 1);
        run(3);
        CHECK(quiet() && Controls() == 1);
        for (int i = 0; i < 4 && lead() != buki.entity; ++i) Press(button);  // afterwards it can be chosen again
        CHECK(lead() == buki.entity && Controls() == 1);
    }
    // Nobody else to change to: nothing happens until the skill is over.
    line_up({&tal, &buki});
    fresh(), only(&buki);
    CHECK(until_cast(buki));
    Press(0x428480), Press(0x428464);
    CHECK(lead() == tal.entity && Controls() == 1);
    run(3), Press(0x428480);
    CHECK(lead() == buki.entity && Controls() == 1);
    // Still turning: the skill is dropped and the controls stay on.
    line_up({&tal, &buki});
    fresh(), only(&buki);
    for (int i = 0; i < 600 && !buki.Overrides(); ++i) frame();
    CHECK(buki.Overrides() == 1 && !buki.Busy());
    Press(0x428480);
    CHECK(lead() == buki.entity && Controls() == 1 && !buki.Overrides());
    run(3);
    CHECK(g_used.empty() && quiet());
    // The game itself changes to it and the script hangs, with an override of its own left over.
    line_up({&tal, &buki, &ailish, &elco});
    fresh(), only(&buki);
    cast = 1000;
    CHECK(until_cast(buki));
    Mate* caster = nullptr;
    for (Mate& m : g_mates) if (m.skill == buki.skill) caster = &m;
    ++buki.Overrides(), caster->extra = 1;
    Press(0x428480, true);
    CHECK(lead() == buki.entity && Controls() == 0);
    run(9);
    CHECK(Controls() == 1 && !buki.Overrides() && !buki.Busy() && g_stopped == 1 && Logged("became the player's character"));
    cast = 2;
    // The skill is ended by something else, not by the update of the component.
    line_up({&tal, &buki, &ailish, &elco});
    fresh(), only(&buki);
    CHECK(until_cast(buki));
    buki.skill[kInUse] = 0, buki.thread[0] = 0, buki.Sp() = 0;
    run(1);
    CHECK(!buki.Overrides());
    // It leaves the party in the middle of a skill.
    line_up({&tal, &buki, &ailish, &elco});
    fresh(), only(&buki);
    CHECK(until_cast(buki));
    Assign(&At<Handle>(g_party, 0x9c), nullptr);
    run(12);
    CHECK(!buki.Busy() && !buki.Overrides());
    line_up({&tal, &ailish, &buki, &elco});

    // ------------------------------------------------------------ the scripts
    g_call = g_method = g_start = reinterpret_cast<Op>(&Original);
    fresh(), only(&elco);
    a.Place(0, -9), b.Place(80, 0);
    Mate* mate = nullptr;
    for (int i = 0; i < 600 && !elco.Busy(); ++i) frame();
    for (Mate& m : g_mates) if (m.skill == elco.skill) mate = &m;
    CHECK(elco.Busy() && mate && mate->phase == kCasting && mate->target.entity == a.entity);
    {
        Script s({1, 2});
        elco.thread[0] = reinterpret_cast<int>(s.thread);
        CHECK(s.Run(0x723fa0, "SetSpeedEffect|N") == 0 && g_passed == 0 && s.Items() == 2 && s.Result() == 0 && s.Pc() == 4);
        CHECK(s.Run(0x723fa0, "LockAnim|PB") == 7 && g_passed == 1 && s.Pc() == 0);
        CHECK(s.Run(0x723fa8, "FadeInBattleScores") == 0 && s.Pc() == 8 && s.Items() == 2 && g_passed == 1);
        CHECK(s.Run(0x723fa8, "BlazeballTargetTracker|P") == 7 && g_passed == 2);
    }
    {
        Counted who, spare;
        spare.users = 2;
        Script s({9, reinterpret_cast<DWORD>(&who), 0x3f800000});
        elco.thread[0] = reinterpret_cast<int>(s.thread);
        CHECK(s.Run(0x723fa0, "SetTurnRate3rdPerson|PN") == 0 && s.Items() == 2 && g_deleted == 1);
        Script m({9, 0, reinterpret_cast<DWORD>(&spare)});  // argument, then the object
        elco.thread[0] = reinterpret_cast<int>(m.thread);
        CHECK(m.Run(0x723fa4, "EnableSkillTargettingMode|B") == 0 && m.Items() == 2 && spare.users == 1 && g_deleted == 1);
        Script q({9, reinterpret_cast<DWORD>(&spare)});
        elco.thread[0] = reinterpret_cast<int>(q.thread);
        CHECK(q.Run(0x723fa0, "PlayLineSkillTargettingEffect|P") == 0 && q.Items() == 2 && q.Result() == -1 && g_deleted == 2);
        g_passed = 0;
        CHECK(q.Run(0x723fa0, "ReleaseSfx|N") == 0 && q.Items() == 2 && g_passed == 0);
        At<float>(At<void*>(q.thread, kTop), 0) = 3;
        CHECK(q.Run(0x723fa0, "ReleaseSfx|N") == 7 && g_passed == 1);
    }
    {
        Script s({1, 77});  // TsaLock(true)
        elco.thread[0] = reinterpret_cast<int>(s.thread);
        CHECK(s.Run(0x723fa4, "TsaLock|B") == 7 && g_top == 0 && s.Items() == 2);
        *static_cast<void**>(Va(0x7c3b44)) = &old;
        CHECK(s.Run(0x723fa4, "GetSkillTargettingModeTarget") == 7 && g_picked == a.entity && *static_cast<void**>(Va(0x7c3b44)) == &old);
    }
    {
        Script full({1, 2}, 2);  // the stack grows
        elco.thread[0] = reinterpret_cast<int>(full.thread);
        CHECK(full.Run(0x723fa0, "IsSpecialAttackCamEnabled") == 0 && full.Items() == 3 && full.Result() == 0 && At<DWORD*>(full.thread, kTop)[1] == 2);
        // Every other script, the player's skills included, is left alone.
        Script other({1, 77});
        g_passed = 0;
        for (const Skipped& skipped : g_skipped) CHECK(other.Run(0x723fa0, skipped.name) == 7 && other.Run(0x723fa4, skipped.name) == 7 && other.Pc() == 0);
        CHECK(other.Run(0x723fa4, "TsaLock|B") == 7 && g_top == 1 && other.Run(0x723fa8, "FadeInBattleScores") == 7);
        CHECK(other.Run(0x723fa4, "GetSkillTargettingModeTarget") == 7 && g_picked == &old);
    }
    elco.thread[0] = 0, run(1);
    CHECK(quiet());

    // Waits that never end: the script gets the answer after a while and goes on.
    {
        g_call = g_method = reinterpret_cast<Op>(&Answer);
        BYTE blend[0x20] = {};
        At<void*>(elco.model, kBlend) = blend;
        cast = 1000;
        Script s({1, 2});
        // seconds until the answer is the one the script waits for; each frame asks once
        auto ask = [&](unsigned slot, const char* name, DWORD answer, DWORD done, int lock) {
            elco.model[kLockState] = static_cast<BYTE>(lock);
            for (int i = 0; i < 15 * 60; ++i) {
                g_answer = answer;
                CHECK(s.Run(slot, name) == 0 && s.Items() == 2);
                if (*At<DWORD*>(s.thread, kTop) == done) return i / 60.0f;
                CHECK(*At<DWORD*>(s.thread, kTop) == answer);
                frame();
            }
            return 1000.0f;
        };
        auto near_to = [](float is, float expected) { return std::fabs(is - expected) < 0.1f; };
        auto begin = [&] {
            fresh(), only(&elco);
            for (int i = 0; i < 600 && !elco.Busy(); ++i) frame();
            elco.thread[0] = reinterpret_cast<int>(s.thread);
            g_log.clear();
            return elco.Busy();
        };
        const struct { unsigned slot; const char* name; DWORD done; int lock; float limit; } waits[] = {
            {0x723fa0, "AiCompletedGoal|P", 1, 0, 3},     {0x723fa4, "TsaIsLocked", 1, 1, 3}, {0x723fa4, "HasArbEventOccured|NN", 1, 2, 2},
            {0x723fa4, "HasArbEventOccured|NN", 1, 3, 8}, {0x723fa4, "TSAIsPlaying", 0, 3, 8}, {0x723fa4, "TsaIsActive", 0, 4, 3},
        };
        for (const auto& w : waits) {
            CHECK(begin() && near_to(ask(w.slot, w.name, !w.done, w.done, w.lock), w.limit));
            CHECK(Logged("PC_Elco: a wait of the skill did not end") && Logged("lock ") && !g_stopped);
            CHECK(near_to(ask(0x723fa4, "TsaIsLocked", 0, 1, 1), 1));  // the next ones are given less time
            elco.thread[0] = 0, run(1);
            CHECK(quiet() && !g_stopped);
        }
        // Answers in time stay as they are, and each wait starts from zero.
        CHECK(begin());
        for (int round = 0; round < 4; ++round) {
            elco.model[kLockState] = 3;
            for (int i = 0; i < 2 * 60; ++i) { g_answer = 0, s.Run(0x723fa4, "HasArbEventOccured|NN"); CHECK(*At<DWORD*>(s.thread, kTop) == 0); frame(); }
            g_answer = 1, s.Run(0x723fa4, "HasArbEventOccured|NN");
            for (int i = 0; i < 2 * 60; ++i) { g_answer = 0, s.Run(0x723fa4, "TsaIsLocked"); CHECK(*At<DWORD*>(s.thread, kTop) == 0); frame(); }
            g_answer = 1, s.Run(0x723fa4, "TsaIsLocked");
        }
        CHECK(!Logged("did not end") && elco.Busy());
        // Slow game time: the limits go by the clock. While the game is paused they stand still.
        elco.thread[0] = 0, run(1);
        CHECK(begin());
        Mate* slow = nullptr;
        for (Mate& m : g_mates) if (m.skill == elco.skill) slow = &m;
        static BYTE speed[0x40];
        *static_cast<void**>(Va(0x808da0)) = speed;
        auto late = [&](int frames) { for (int i = 0; i < frames; ++i) slow->clock -= 100, frame(); };
        g_answer = 0, s.Run(0x723fa4, "TsaIsLocked");
        speed[0x28] = 1, late(100), g_answer = 0, s.Run(0x723fa4, "TsaIsLocked");
        CHECK(*At<DWORD*>(s.thread, kTop) == 0 && slow->waited == 0);
        speed[0x28] = 0, late(31), g_answer = 0, s.Run(0x723fa4, "TsaIsLocked");
        CHECK(*At<DWORD*>(s.thread, kTop) == 1);
        *static_cast<void**>(Va(0x808da0)) = nullptr;
        // Scripts of the player are not answered for.
        Script other({1, 2});
        for (int i = 0; i < 10 * 60; ++i) { g_answer = 0, other.Run(0x723fa4, "TsaIsLocked"); CHECK(*At<DWORD*>(other.thread, kTop) == 0); frame(); }
        elco.thread[0] = 0, run(1);
        CHECK(quiet());
        cast = 2;
    }

    // The game clears its weak references when a character goes away; so are these linked.
    CHECK(At<void*>(a.entity, 4) != nullptr);
    for (const Enemy& e : g_enemies) CHECK(!e.who.entity || e.type <= kBoss);
    printf("%s: %d checks, %d failed\n", g_failed ? "FAIL" : "PASS", g_checks, g_failed);
    return g_failed != 0;
}
