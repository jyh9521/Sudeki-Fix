// Offline check of the Combo Assist mod (mods/ComboAssist).
//   build\combo_test.exe <path to SUDEKI.exe>
// Maps the game's image as data and drives its own combo code: buttons go
// in through the patched call, animation events through the class's table.
// The character, the combo list (the melee entries of Tal's file) and the
// animations are made up; time is simulated.
#include "../mods/ComboAssist/combo_assist.cpp"

#include <map>
#include <string>
#include <vector>

static int g_failed, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

static BYTE* g_image;
static double g_time;
static double TestClock() { return g_time; }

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
static int g_options;
static BOOL __cdecl TestOption(const SudekiFixApi*, const SudekiFixOption* o) {
    CHECK(o->name && o->info && o->labels && o->changed && o->user && (o->max - o->min) % o->step == 0);
    ++g_options;
    return TRUE;
}

static int g_draws;
static BYTE g_party[0x100], g_hud[0x300];
static void __cdecl Drawn() {  // like the original: no flash while nothing was entered
    ++g_draws;
    if (At<int>(g_hud, 0x1f4) == 7) g_hud[0x202] = 0;
}
static __declspec(naked) void DrawStub() { __asm { pushad } __asm { call Drawn } __asm { popad } __asm { ret } }
static __declspec(naked) void NothingStub() { __asm { ret } }
static int __fastcall State(void*) { return 1; }

static LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    printf("FAIL crash %08lX at game address %08X, access %08lX, after %d checks\n%s", e->ExceptionRecord->ExceptionCode,
           (unsigned)(e->ContextRecord->Eip - (DWORD)g_image + 0x400000), (unsigned long)e->ExceptionRecord->ExceptionInformation[1], g_checks, g_log.c_str());
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 1);
    return 0;
}

static void Jump(unsigned va, void* to) {
    BYTE code[5] = {0xE9};
    At<int>(code, 1) = static_cast<int>(static_cast<BYTE*>(to) - static_cast<BYTE*>(Va(va)) - 5);
    TestWrite(Va(va), code, 5);
}

enum { kWeak = 1, kStrong = 2 };
struct Combo { BYTE data[0x80]; std::string name; };
static std::vector<Combo*> g_list;
static std::vector<void*> g_pointers;
static void AddCombo(const char* name, int anim, const char* moves, bool mash) {
    Combo* c = new Combo{{}, name};
    const int n = static_cast<int>(strlen(moves));
    for (int i = 0; i < n; ++i) At<WORD>(c->data, 0x48 + i * 2) = static_cast<WORD>(moves[i] == 'A' ? kWeak : kStrong);
    At<DWORD>(c->data, 0x54) = anim | n << 18;
    At<BYTE>(c->data, 0x66) = mash ? 2 : 0;
    g_list.push_back(c);
    g_pointers.push_back(c->data);
}
static std::string NameOf(void* combo) {
    for (Combo* c : g_list) if (c->data == combo) return c->name;
    return "";
}

// A character with the parts the combo code looks at.
struct Body {
    BYTE entity[0x200] = {}, arbiter[0x100] = {}, anim[0x100] = {}, mgr[0x100] = {}, stats[0x100] = {}, motion[0x100] = {};
    void* state_table[8];
    void* state = state_table;
    // the simulated animation
    std::string attack, record;
    int anim_id = 0;
    double start = 0;
    bool window = false, chain = false;
    Body() {
        for (void*& f : state_table) f = reinterpret_cast<void*>(&State);
        At<void*>(entity, 0x2c) = state_table;
        At<void*>(entity, 0x44) = motion;
        At<void*>(entity, 0x80) = stats;
        At<float>(stats, 0x80) = 100;
        At<void*>(entity, 0x90) = arbiter;
        At<void*>(entity, 0xa4) = anim;
        At<void*>(entity, 0xb8) = mgr;
        At<void*>(arbiter, 0x10) = entity;
        At<DWORD>(arbiter, 0x50) = 2;
        At<DWORD>(arbiter, 0x58) = 0x10;  // fights hand to hand
        At<BYTE>(arbiter, 0x60) = 2;
        At<void*>(anim, 0x10) = entity;
        At<void*>(mgr, 0) = nullptr;
        At<void*>(mgr, 0x10) = entity;
        At<void*>(mgr, 0x3c) = Va(0x6d4c3c);
        At<DWORD>(mgr, 0x58) = static_cast<DWORD>(g_pointers.size());
        At<void*>(mgr, 0x60) = g_pointers.data();
        At<BYTE>(mgr, 0xb0) = 0xff;
        At<BYTE>(mgr, 0xb1) = 0x20;
    }
    BYTE& Flags() { return mgr[0xb1]; }
    int Step() { return At<int>(mgr, 0x64); }
    void Event(int slot) {
        void** table = At<void**>(mgr, 0x3c);
        reinterpret_cast<void(__fastcall*)(void*, void*, int)>(table[slot])(mgr + 0x3c, nullptr, 1);
    }
    void Started(int id) {
        void* self = mgr;
        void* fn = Va(0x4d0ba0);
        __asm { push esi } __asm { mov esi, self } __asm { push id } __asm { call fn } __asm { pop esi }
    }
    void Ended(int id) {
        void* self = mgr;
        void* fn = Va(0x4d0b10);
        __asm { mov eax, self } __asm { push id } __asm { call fn }
    }
    // Buttons of one frame, through the game's call instruction.
    void Input(int weak, int strong) {
        BYTE* at = static_cast<BYTE*>(Va(0x42891f));
        void* fn = at + 5 + At<int>(at, 1);
        void* self = arbiter;
        __asm {
            push 0
            push 0
            push 0
            push strong
            push weak
            xor eax, eax
            mov ecx, self
            call fn
        }
    }
    // The state the animation system is in after a frame.
    void Animate(double read, double next, double length) {
        void* current = At<void*>(mgr, 0xa8);
        if (!anim_id) {
            if (!current) return;
        } else {
            const double at = g_time - start;
            if (!window && at >= read) window = true, Event(4);
            if (!chain && at >= next) chain = true, Event(3);
            const bool queued = At<void*>(mgr, 0xac) != nullptr;
            if (!(chain && queued) && at < length) return;
            Ended(anim_id);
            anim_id = 0;
            current = At<void*>(mgr, 0xa8);
            if (!current) return;
        }
        record += (record.empty() ? "" : " ") + NameOf(current);
        anim_id = At<DWORD>(current, 0x54) & 0x1ff;
        start = g_time;
        window = chain = false;
        Started(anim_id);
    }
};

struct Press { double time; int button; };
struct Result { std::string attacks; std::vector<std::pair<double, int>> flash; double third = 0; };
static std::vector<Press> Steady(int gap) {
    std::vector<Press> p;
    for (int t = 0; t < 700; t += gap) p.push_back({static_cast<double>(t), 1});
    return p;
}
// Plays presses at a frame rate; hits accept a press from 133 ms and go on
// to the next at 267 ms (frames 4 and 8 of the game's animations).
static Result Play(const std::vector<Press>& presses, double fps = 60, double hurt_until = 0, double until = 3000) {
    g_time += 10000;
    const double zero = g_time;
    memset(g_hud, 0, sizeof(g_hud));
    At<int>(g_hud, 0x48) = 3;
    for (int i = 0; i < 3; ++i) At<int>(g_hud, 0x1f4 + i * 4) = 7;
    Body* b = new Body;
    At<void*>(g_party, 0x90) = b->entity;
    Result r;
    size_t next = 0;
    int down = 0;
    for (int frame = 0; frame / fps * 1000 < until; ++frame) {
        const double t = frame / fps * 1000;
        g_time = zero + t;
        At<DWORD>(b->anim, 0x5c) = t < hurt_until ? 0x2a << 9 : 0;  // hurt or rolling
        int weak = down == kWeak ? 3 : 0, strong = down == kStrong ? 3 : 0;
        down = 0;
        if (next < presses.size() && presses[next].time <= t) {
            down = presses[next++].button;
            (down == kWeak ? weak : strong) = 1;
        }
        b->Input(weak, strong);
        b->Animate(133, 267, b->Step() >= 3 ? 900 : 600);
        if (b->Step() == 3 && !r.third) r.third = t;
        if (r.flash.empty() || r.flash.back().second != g_hud[0x202]) r.flash.push_back({t, g_hud[0x202]});
    }
    r.attacks = b->record;
    CHECK(!g_held.mgr);
    At<void*>(g_party, 0x90) = nullptr;
    delete b;
    return r;
}
static bool FlashAt(const Result& r, double t) {
    int on = 0;
    for (auto& f : r.flash) if (f.first <= t) on = f.second;
    return on != 0;
}

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP combo: pass the path of SUDEKI.exe\n");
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
    api.write_memory = &TestWrite;
    api.game_address = &TestAddress;
    g_api = &api;
    g_now = &TestClock;
    DWORD old;
    VirtualProtect(Va(0x7c2000), 0x2000, PAGE_READWRITE, &old);
    VirtualProtect(Va(0x808000), 0x1000, PAGE_READWRITE, &old);
    *static_cast<void**>(Va(0x808d94)) = g_party;
    *static_cast<void**>(Va(0x7c2fc4)) = g_hud;

    AddCombo("A", 114, "A", true);
    AddCombo("X", 116, "X", true);
    AddCombo("AA", 115, "AA", true);
    AddCombo("XX", 117, "XX", true);
    AddCombo("AX", 117, "AX", true);
    AddCombo("XA", 115, "XA", true);
    AddCombo("AAA", 120, "AAA", false);
    AddCombo("fail", 118, "AAA", true);
    AddCombo("AXA", 124, "AXA", false);
    AddCombo("fail", 118, "AXA", true);
    AddCombo("AAX", 121, "AAX", false);
    AddCombo("fail", 119, "AAX", true);

    BYTE draw[5];
    memcpy(draw, Va(0x4af110), 5);
    Jump(0x4ae7c0, reinterpret_cast<void*>(&NothingStub));  // draws the button names
    Jump(0x4af110, reinterpret_cast<void*>(&DrawStub));

    // hit 2 begins at 267 + a frame, its window opens near 417 ms
    const std::vector<Press> timed = {{0, 1}, {200, 1}, {480, 1}}, early2 = {{0, 1}, {200, 1}, {390, 1}},
                             far_early = {{0, 1}, {200, 1}, {290, 1}}, mixed = {{0, 1}, {200, 2}, {400, 1}},
                             mash = {{0, 1}, {60, 1}, {120, 1}, {180, 1}, {240, 1}, {300, 1}, {360, 1}, {420, 1}, {480, 1}, {540, 1}},
                             late = {{0, 1}, {550, 1}, {1080, 2}};

    // ---- the original
    const Result o_timed = Play(timed), o_mash = Play(mash), o_late = Play(late);
    CHECK(o_timed.attacks == "A AA AAA");
    CHECK(o_late.attacks == "A AA AAX");
    CHECK(Play(early2).attacks == "A AA fail");
    CHECK(Play(mixed).attacks == "A AX fail");
    CHECK(Play({{0, 1}, {100, 1}, {480, 1}}).attacks == "A AA fail");  // early at hit 2 spoils hit 3
    CHECK(o_mash.attacks.rfind("A AA fail", 0) == 0);
    CHECK(Play({{100, 1}}, 60, 200).attacks.empty());  // lost while hurt
    CHECK(!FlashAt(o_timed, 180) && FlashAt(o_timed, 290) && FlashAt(o_timed, 400));  // on while a press spoils the combo
    CHECK(!FlashAt(Play({{0, 1}}), 200) && FlashAt(Play({{0, 1}}), 290));

    std::map<int, std::string> o_steady;
    for (int gap = 50; gap <= 400; gap += 10) o_steady[gap] = Play(Steady(gap), 144, 0, 1000).attacks;

    // ---- installed
    TestWrite(Va(0x4af110), draw, 5);
    BYTE code = 0x90;
    const BYTE push = *static_cast<BYTE*>(Va(0x42891f));
    TestWrite(Va(0x42891f), &code, 1);
    CHECK(!SudekiFixModInit(&api) && !g_options);  // other code: nothing is changed
    TestWrite(Va(0x42891f), &push, 1);
    CHECK(At<void*>(Va(0x6d4c48), 0) == Va(0x4d0a10) && IsCall(0x4db222, 0x4dac00));
    SudekiFixApi v1 = api;
    v1.struct_size = offsetof(SudekiFixApi, game_base);
    CHECK(!SudekiFixModInit(&v1));
    CHECK(SudekiFixModInit(&api));
    CHECK(g_options == 3 && g_early == 150 && g_recovery == 150 && g_prompt == 1 && g_mash == 180);
    Jump(0x4af110, reinterpret_cast<void*>(&DrawStub));

    for (double fps : {30.0, 60.0, 144.0, 240.0}) {
        CHECK(Play(timed, fps).attacks == "A AA AAA");
        CHECK(Play(late, fps).attacks == "A AA AAX");
        CHECK(Play(early2, fps).attacks == "A AA AAA");
        CHECK(Play(mixed, fps).attacks == "A AX AXA");
        CHECK(Play(mash, fps).attacks.rfind("A AA fail", 0) == 0);  // mashing still fails
    }
    CHECK(Play(timed).third == o_timed.third);     // no attack comes sooner
    CHECK(Play(early2).third == o_timed.third);
    CHECK(Play({{0, 1}, {200, 1}, {390, 1}, {405, 1}}).attacks == "A AA fail");  // pressed again while held
    CHECK(Play({{0, 1}, {200, 1}, {330, 1}}).attacks == "A AA fail");            // 130 ms after the last press

    // pressing at a steady rate faster than MashInterval wins nothing
    for (auto& o : o_steady) {
        const std::string now = Play(Steady(o.first), 144, 0, 1000).attacks;
        if (o.first < g_mash) CHECK(now == o.second);
        if (argc > 2) printf("every %d ms: %s | %s\n", o.first, o.second.c_str(), now.c_str());
    }

    // too early for the limit: same as the original, from a slow rhythm
    g_mash = 0;
    g_early = 50;
    CHECK(Play(far_early).attacks == "A AA fail");
    CHECK(Play(early2).attacks == "A AA AAA");
    g_early = 150;
    CHECK(Play(far_early).attacks == "A AA AAA");
    g_mash = 180;

    // the prompt is on exactly while a press counts
    Result one = Play({{0, 1}}), three = Play(timed);
    CHECK(!FlashAt(one, 100) && FlashAt(one, 160) && FlashAt(one, 590) && !FlashAt(one, 700));
    CHECK(!FlashAt(three, 100) && FlashAt(three, 180) && !FlashAt(three, 290) && !FlashAt(three, 400) && FlashAt(three, 450) && !FlashAt(three, 700));

    // a press just before a movement ends
    CHECK(Play({{100, 1}}, 60, 200).attacks == "A");
    CHECK(Play({{100, 2}}, 60, 200).attacks == "X");
    CHECK(Play({{100, 1}}, 60, 400).attacks.empty());  // too long ago
    CHECK(Play({{0, 1}, {200, 1}, {480, 1}, {1400, 1}}).attacks == "A AA AAA A");
    CHECK(Play({{0, 1}, {200, 1}, {480, 1}, {900, 1}}).attacks == "A AA AAA");
    CHECK(Play({{100, 1}, {260, 2}}, 60, 200).attacks == "A AX" || Play({{100, 1}, {260, 2}}, 60, 200).attacks == "A");

    // a companion: the game's own rules, and the prompt is left alone
    {
        Body leader, other;
        At<void*>(g_party, 0x90) = leader.entity;
        At<int>(g_hud, 0x1f4) = 0;
        g_hud[0x202] = 0, g_hud[0x203] = 1;
        CHECK(OnPress(other.arbiter, kWeak));
        other.Animate(133, 267, 600);
        CHECK(other.Step() == 1);
        g_time += 200;
        CHECK(OnPress(other.arbiter, kWeak) && (other.Flags() & kMashed) && !g_held.mgr);
        const int step = other.Step();
        other.Event(3);
        CHECK(g_hud[0x202] == 0 && (other.Flags() & 4) && other.Step() == step);
        // held for one character, then the player changes to another: dropped
        g_time += 1000;
        CHECK(OnPress(leader.arbiter, kWeak));
        leader.Animate(133, 267, 600);
        g_time += 200;
        CHECK(OnPress(leader.arbiter, kWeak) && g_held.mgr == leader.mgr && !(leader.Flags() & kMashed));
        At<void*>(g_party, 0x90) = other.entity;
        int args[5] = {};
        OnInput(other.arbiter, args);
        g_time += 200;
        OnInput(other.arbiter, args);
        CHECK(!g_held.mgr && (leader.Flags() & kCanPress));
        // hit while a press is held: the reset wins
        At<void*>(g_party, 0x90) = leader.entity;
        g_time += 1000;
        CHECK(OnPress(leader.arbiter, kWeak) && g_held.mgr);
        reinterpret_cast<void(__fastcall*)(void*)>(Va(0x4d0840))(leader.mgr);
        Release("test");
        CHECK(!g_held.mgr && leader.Step() == 0 && !At<void*>(leader.mgr, 0xa8) && !At<void*>(leader.mgr, 0xac));
        At<void*>(g_party, 0x90) = nullptr;
    }

    // everything off: the original again
    g_early = g_recovery = g_prompt = 0;
    CHECK(Play(timed).attacks == o_timed.attacks && Play(timed).flash == o_timed.flash);
    CHECK(Play(early2).attacks == "A AA fail");
    CHECK(Play(mash).attacks == o_mash.attacks);
    CHECK(Play({{100, 1}}, 60, 200).attacks.empty());

    printf("%s combo: %d checks, %d failed\n", g_failed ? "FAIL" : "PASS", g_checks, g_failed);
    if (g_failed) printf("%s", g_log.c_str());
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_failed ? 1 : 0);
}
