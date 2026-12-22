// 连招辅助 / Combo Assist
//
// 原版的连招判定（CComboManager，见 docs/COMBOS.md）：每一击的动画里有一个
// “开始接受按键”的事件，再过几帧才是“接下一击”的事件，闪光跟着后者。在前者
// 之前按键会用掉这一击唯一的一次按键机会，还给整套连招记上“乱按”，第三击于是
// 变成失败招式。本插件把稍早的按键留到游戏开始接受按键时再交给游戏自己的函数，
// 不改任何招式数据。
// The original rules (CComboManager, see docs/COMBOS.md): the animation of a
// hit has an event from which a press is accepted, and a few frames later one
// where the next hit starts; the prompt flashes with the second. A press
// before the first uses up the only press of that hit and marks the combo as
// mashed, which turns the third hit into the failed one. This plugin keeps a
// slightly early press until the game accepts it, then hands it to the
// game's own function. No combo data is changed.
#include <windows.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>

#include "sudekifix_api.h"

namespace {

const SudekiFixApi* g_api;
int g_early = 150, g_recovery = 150, g_prompt = 1, g_mash = 180, g_log_lines = 0;

template <typename T>
T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }
void* Va(unsigned va) { return g_api->game_address(va - 0x400000); }

// CComboManager
enum { kEntity = 0x10, kListener = 0x3c, kStep = 0x64, kCurrent = 0xa8, kFlags = 0xb1 };
enum { kMashed = 0x02, kWindow = 0x08, kScripted = 0x10, kCanPress = 0x20 };
// 角色 / character
enum { kArbiter = 0x90, kCombos = 0xb8 };
// 屏幕上的连招提示 / combo prompt on the screen
enum { kHudMode = 0x48, kHudFirst = 0x1f4, kHudFlash = 0x202, kHudActive = 0x203 };

void* g_press;       // 0x4dac00: esi = arbiter, (move, 1), ret 8, al
void* g_can_attack;  // 0x4db740: eax = arbiter, al
void* g_input;       // 0x4db0e0
void* g_prompt_draw; // 0x4af110: eax = HUD
void(__fastcall* g_chain)(void*, void*, int);   // 0x4d0a10
void(__fastcall* g_window)(void*, void*, int);  // 0x4d0a80

struct Early { void* mgr; int move, step; void* combo; double time; } g_held;  // mgr == null: none
struct Late { void* arbiter; int move; double time; } g_kept;                  // arbiter == null: none
double g_last_press = -1e9;
bool g_replaying;
int g_seen_step;
double g_step_time;

double Clock() {
    static LARGE_INTEGER f;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart * 1000.0 / f.QuadPart;
}
double (*g_now)() = &Clock;

void Note(const char* fmt, ...) {
    if (g_log_lines <= 0) return;
    --g_log_lines;
    char text[200];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    g_api->log("combo: %s", text);
}

bool GamePress(void* arbiter, int move) {
    void* fn = g_press;
    bool ok;
    __asm {
        push esi
        mov esi, arbiter
        push 1
        push move
        call fn
        pop esi
        mov ok, al
    }
    return ok;
}

bool CanAttack(void* arbiter) {
    void* fn = g_can_attack;
    bool ok;
    __asm {
        mov eax, arbiter
        call fn
        mov ok, al
    }
    return ok;
}

// 玩家正在操作的角色 / the character the player controls
void* Leader() {
    void* party = *static_cast<void**>(Va(0x808d94));
    return party ? At<void*>(party, 0x90) : nullptr;
}
void* LeaderCombos() {
    void* entity = Leader();
    return entity ? At<void*>(entity, kCombos) : nullptr;
}

double SinceStep() { return g_now() - g_step_time; }

// 这一击还在等按键 / this hit still waits for its press
bool Waiting(void* mgr) {
    const int step = At<int>(mgr, kStep);
    return step >= 1 && step <= 2 && (At<BYTE>(mgr, kFlags) & (kCanPress | kScripted)) == kCanPress;
}

// 把留着的按键交给游戏 / hand the held press to the game
void Release(const char* why) {
    const Early held = g_held;
    g_held.mgr = nullptr;
    if (!held.mgr || held.mgr != LeaderCombos() || !Waiting(held.mgr) || At<int>(held.mgr, kStep) != held.step ||
        At<void*>(held.mgr, kCurrent) != held.combo) return;
    void* arbiter = At<void*>(At<void*>(held.mgr, kEntity), kArbiter);
    if (!arbiter) return;
    const bool ok = GamePress(arbiter, held.move);
    Note("hit %d: held press sent after %.0f ms, %s%s", held.step, g_now() - held.time, why, ok ? "" : ", refused");
}

void SyncPrompt() {
    if (!g_prompt) return;
    void* hud = *static_cast<void**>(Va(0x7c2fc4));
    if (!hud || At<int>(hud, kHudMode) != 3 || !At<BYTE>(hud, kHudActive)) return;
    void* mgr = LeaderCombos();
    const BYTE want = mgr && !g_held.mgr && Waiting(mgr) && (At<BYTE>(mgr, kFlags) & kWindow) && At<int>(hud, kHudFirst) != 7;
    if (At<BYTE>(hud, kHudFlash) == want) return;
    At<BYTE>(hud, kHudFlash) = want;
    void* fn = g_prompt_draw;
    __asm {
        mov eax, hud
        call fn
    }
}

// 游戏把一次攻击键交给连招系统（0x4db222）/ the game passes on an attack press
bool __cdecl OnPress(void* arbiter, int move) {
    void* entity = At<void*>(arbiter, kEntity);
    void* mgr = entity ? At<void*>(entity, kCombos) : nullptr;
    if (!mgr || entity != Leader()) return GamePress(arbiter, move);

    const double now = g_now(), interval = now - g_last_press;
    const bool replay = g_replaying;
    g_replaying = false;
    if (!replay) g_last_press = now;

    // 同一击里等待时又按了一下就是乱按 / a second press while one is held is mashing
    if (g_held.mgr) Release("mashed");

    const BYTE flags = At<BYTE>(mgr, kFlags);
    const int step = At<int>(mgr, kStep);
    if (g_early > 0 && interval >= g_mash && Waiting(mgr) && !(flags & (kWindow | kMashed)) && CanAttack(arbiter)) {
        g_held = {mgr, move, step, At<void*>(mgr, kCurrent), now};
        Note("hit %d: early press at %.0f ms, held", step, SinceStep());
        return true;
    }
    const bool ok = GamePress(arbiter, move);
    if (step >= 1) {
        Note("hit %d: press at %.0f ms, %s", step, SinceStep(),
             !ok ? "refused" : step <= 2 && !(flags & kWindow) ? "too early" : "accepted");
    }
    if (ok) {
        g_kept.arbiter = nullptr;
    } else if (!replay && g_recovery > 0 && (step == 0 || step >= 3)) {
        g_kept = {arbiter, move, now};
    }
    return ok;
}

// 每帧读完玩家按键之后（0x42891f）。args：轻、重、横扫……，1 = 刚按下，2 = 按住，3 = 松开
// Each frame after the player's buttons were read. args: weak, strong,
// sweep, ...; 1 = just pressed, 2 = down, 3 = released.
void __cdecl OnInput(void* arbiter, int* args) {
    void* entity = At<void*>(arbiter, kEntity);
    void* mgr = entity ? At<void*>(entity, kCombos) : nullptr;
    g_replaying = false;
    if (!mgr || entity != Leader()) return;
    const double now = g_now();
    const int step = At<int>(mgr, kStep);
    if (step != g_seen_step) g_seen_step = step, g_step_time = now;

    if (g_held.mgr && (g_held.mgr != mgr || now - g_held.time > g_early)) Release("too early");
    SyncPrompt();

    if (!g_kept.arbiter) return;
    if (g_kept.arbiter != arbiter || now - g_kept.time > g_recovery || args[0] == 1 || args[1] == 1 || args[2] == 1) {
        g_kept.arbiter = nullptr;
        return;
    }
    if (step || At<void*>(mgr, kCurrent) || !(At<BYTE>(mgr, kFlags) & kCanPress) || !CanAttack(arbiter)) return;
    int& button = args[g_kept.move - 1];
    if (button == 3) return;  // 先让游戏看到松开 / let the game see the release first
    button = 1;
    g_replaying = true;
    Note("kept press used after %.0f ms", now - g_kept.time);
}

// 动画事件：开始接受按键 / animation event: presses are accepted from here
void __fastcall OnWindow(void* listener, void* edx, int value) {
    void* mgr = static_cast<BYTE*>(listener) - kListener;
    const bool held = g_held.mgr == mgr;
    if (held && g_now() - g_held.time > g_early) Release("too early");
    g_window(listener, edx, value);
    if (held) Release("in time");
    if (mgr != LeaderCombos()) return;
    Note("hit %d: window opens at %.0f ms", At<int>(mgr, kStep), SinceStep());
    SyncPrompt();
}

// 动画事件：接下一击，原版在这里闪光 / animation event: the next hit starts; the original flashes here
void __fastcall OnChain(void* listener, void* edx, int value) {
    void* mgr = static_cast<BYTE*>(listener) - kListener;
    if (g_held.mgr == mgr) Release("no window");
    void* hud = *static_cast<void**>(Va(0x7c2fc4));
    const bool leader = mgr == LeaderCombos();
    if (g_prompt && hud && !leader) {  // 同伴的攻击不动提示 / a companion's hit leaves the prompt alone
        const BYTE flash = At<BYTE>(hud, kHudFlash);
        g_chain(listener, edx, flash);
        return;
    }
    g_chain(listener, edx, value);
    if (!leader) return;
    Note("hit %d: chain point at %.0f ms", At<int>(mgr, kStep), SinceStep());
    SyncPrompt();
}

__declspec(naked) void PressStub() {
    __asm {
        mov eax, [esp + 4]
        push eax
        push esi
        call OnPress
        add esp, 8
        ret 8
    }
}

__declspec(naked) void InputStub() {
    __asm {
        push eax
        push ecx
        lea edx, [esp + 12]
        push edx
        push ecx
        call OnInput
        add esp, 8
        pop ecx
        pop eax
        jmp g_input
    }
}

bool IsCall(unsigned at, unsigned target) {
    BYTE* p = static_cast<BYTE*>(Va(at));
    return p[0] == 0xE8 && p + 5 + At<int>(p, 1) == Va(target);
}

bool Install() {
    void* const chain_slot = Va(0x6d4c48);
    void* const window_slot = Va(0x6d4c4c);
    static const BYTE kPressCode[] = {0x83, 0xEC, 0x0C, 0x56, 0x8B, 0xF0, 0x8B, 0x56, 0x10};  // 0x4d0730
    static const BYTE kPromptCode[] = {0x83, 0xEC, 0x08, 0x56, 0x57, 0x8B, 0xF8};             // 0x4af110
    if (!IsCall(0x42891f, 0x4db0e0) || !IsCall(0x4db222, 0x4dac00) || !IsCall(0x4dac03, 0x4db740) || !IsCall(0x4dac23, 0x4d0730) ||
        At<void*>(chain_slot, 0) != Va(0x4d0a10) || At<void*>(window_slot, 0) != Va(0x4d0a80) ||
        memcmp(Va(0x4d0730), kPressCode, sizeof(kPressCode)) || memcmp(Va(0x4af110), kPromptCode, sizeof(kPromptCode))) return false;

    g_press = Va(0x4dac00);
    g_can_attack = Va(0x4db740);
    g_input = Va(0x4db0e0);
    g_prompt_draw = Va(0x4af110);
    g_chain = reinterpret_cast<decltype(g_chain)>(Va(0x4d0a10));
    g_window = reinterpret_cast<decltype(g_window)>(Va(0x4d0a80));

    const struct { void* at; int value, old; } patches[] = {
        {chain_slot, reinterpret_cast<int>(&OnChain), At<int>(chain_slot, 0)},
        {window_slot, reinterpret_cast<int>(&OnWindow), At<int>(window_slot, 0)},
        {static_cast<BYTE*>(Va(0x4db222)) + 1, reinterpret_cast<int>(&PressStub) - reinterpret_cast<int>(Va(0x4db227)), At<int>(Va(0x4db223), 0)},
        {static_cast<BYTE*>(Va(0x42891f)) + 1, reinterpret_cast<int>(&InputStub) - reinterpret_cast<int>(Va(0x428924)), At<int>(Va(0x428920), 0)},
    };
    for (int i = 0; i < 4; ++i) {
        if (g_api->write_memory(patches[i].at, &patches[i].value, 4)) continue;
        while (i--) g_api->write_memory(patches[i].at, &patches[i].old, 4);
        return false;
    }
    return true;
}

void __cdecl OnOption(int value, void* user) { *static_cast<int*>(user) = value; }

// 汉化模组带中文字体；字间空格供游戏换行 / the Chinese mod brings the font; the game wraps at spaces
bool Chinese() {
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    if (_snwprintf_s(dir, _TRUNCATE, L"%lsSudekiFix\\mods\\zh-CN\\", g_api->game_dir) < 0) return false;
    if (_snwprintf_s(path, _TRUNCATE, L"%lssudekifix_lang.ini", dir) < 0 || GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return false;
    return _snwprintf_s(path, _TRUNCATE, L"%lsmod.ini", dir) >= 0 && GetPrivateProfileIntW(L"Mod", L"Enabled", 1, path);
}

void AddOptions() {
    const bool zh = Chinese();
    static const wchar_t* const kTimes[2][5] = {{L"Off", L"50 ms", L"100 ms", L"150 ms", L"200 ms"},
                                                {L"关", L"50  毫 秒", L"100  毫 秒", L"150  毫 秒", L"200  毫 秒"}};
    static const wchar_t* const kPrompt[2][2] = {{L"Original", L"Exact"}, {L"原 版", L"准 确"}};
    SudekiFixOption o = {sizeof(o)};
    o.key = "EarlyPress";
    o.name = zh ? L"连 招 提 早 按 键" : L"Early Combo Press";
    o.info = zh ? L"连 招 按 键 可 以 提 早 多 少， 连 续 乱 按 仍 然 会 失 败。"
                : L"How early a combo press may come. Mashing still fails.";
    o.max = 200;
    o.step = 50;
    o.default_value = 150;
    o.labels = kTimes[zh];
    o.changed = &OnOption;
    o.user = &g_early;
    g_api->add_option(g_api, &o);

    o.key = "Recovery";
    o.name = zh ? L"动 作 结 束 前 按 键" : L"Press Before Recovery";
    o.info = zh ? L"动 作 快 结 束 时 按 下 的 攻 击 保 留 多 久， 动 作 结 束 后 立 即 出 招。"
                : L"How long an attack press is kept that comes just before a movement ends.";
    o.user = &g_recovery;
    g_api->add_option(g_api, &o);

    o.key = "Prompt";
    o.name = zh ? L"连 招 闪 光 提 示" : L"Combo Prompt";
    o.info = zh ? L"“准 确” 只 在 按 键 有 效 时 闪 光。" : L"Exact: flashes only while a press counts.";
    o.max = o.step = o.default_value = 1;
    o.labels = kPrompt[zh];
    o.user = &g_prompt;
    g_api->add_option(g_api, &o);
}

}  // namespace

extern "C" __declspec(dllexport) BOOL __cdecl SudekiFixModInit(const SudekiFixApi* api) {
    if (api->api_version != SUDEKIFIX_API_VERSION || !SUDEKIFIX_HAS(api, set_int)) {
        api->log("combo: SudekiFix 0.10.1 or later is needed");
        return FALSE;
    }
    g_api = api;
    g_early = std::clamp(api->get_int(api, "EarlyPress", 150), 0, 200);
    g_recovery = std::clamp(api->get_int(api, "Recovery", 150), 0, 200);
    g_prompt = api->get_int(api, "Prompt", 1) != 0;
    g_mash = std::clamp(api->get_int(api, "MashInterval", 180), 0, 400);
    g_log_lines = api->get_int(api, "Log", 1) ? 200 : 0;
    if (!Install()) {
        api->log("combo: unknown game code, nothing changed");
        return FALSE;
    }
    AddOptions();
    api->log("combo: early press %d ms, recovery %d ms, prompt %d, mash interval %d ms", g_early, g_recovery, g_prompt, g_mash);
    return TRUE;
}
