// 移动速度 / Walk Speed
//
// 原版的走路和跑步没有“速度”数值：角色每帧移动多少取自动画本身（见
// docs/WALKSPEED.md）。本插件在非战斗状态下加快队伍走路时的动画，位移随之
// 变大，脚步不会打滑；停下、进入战斗或做别的动作时立即恢复原速。第一人称
// 的位移不来自动画，在游戏算出它的地方按同样的倍率放大。
// Walking has no speed value in the original: how far a character moves in a
// frame comes from the animation (see docs/WALKSPEED.md). Out of combat this
// plugin plays the party's animations faster while they walk, so they cover
// more ground and the feet do not slide. Standing still, fighting and all
// other actions keep the original speed. In first person the movement does
// not come from an animation; there it is scaled where the game computes it.
#include <windows.h>

#include <algorithm>
#include <cstring>

#include "sudekifix_api.h"

namespace {

const SudekiFixApi* g_api;
int g_speed = 150;  // percent
int g_log_lines = 20;
int g_state = -1;   // last state written to the log

template <typename T>
T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }
void* Va(unsigned va) { return g_api->game_address(va - 0x400000); }
void* Object(unsigned va) { return *static_cast<void**>(Va(va)); }

enum { kModel = 0x58, kMovement = 0x80, kArbiter = 0x90 };      // 角色 / character
enum { kStates = 0x50, kLocks = 0x60 };                         // CCharacterArbiter
enum { kWantedSpeed = 0x24, kSpeed = 0x28, kOwner = 0x10 };     // CMovementController
enum { kRate = 0x44 };                                          // CSimpleGameModelInterface
enum { kMembers = 0x90, kMemberSize = 0xc, kMemberCount = 4, kInCombat = 0xd4 };  // CGroupPlayers

// 攻击、格挡、翻滚、受击、倒地、用技能或物品、推拉攀爬、脚本动作等
// attacking, blocking, rolling, being hit, down, using a skill or an item,
// pushing or climbing, scripted, ...
constexpr DWORD kBusy = 0x799f7fc;

void* g_set_rate;  // 0x4e05a0: ecx = model, eax = channel, stack: float
void* g_move;      // 0x4c3650: eax = vector, stack: movement controller

void* Member(int i) { return At<void*>(Object(0x808d94), kMembers + i * kMemberSize); }

bool InCombat() {
    void* clusters = Object(0x809d78);  // CClusterManager
    return At<BYTE>(Object(0x808d94), kInCombat) || (clusters && At<BYTE>(clusters, 0x34));
}

// 玩家正在关卡里操作角色，不在战斗 / the player walks around in a level, no fight
bool Exploring() {
    void* world = Object(0x808d10);
    void* pad = Object(0x808da4);
    void* ui = Object(0x808d1c);
    if (!Object(0x808d94) || !world || !At<void*>(world, 0xc) || !pad || !ui) return false;
    if (At<int>(pad, 0x80) != 1 || !At<void*>(pad, 0x248)) return false;
    if (At<BYTE>(ui, 0x60) || At<int>(ui, 0x1ac) > 0) return false;  // conversation
    return !InCombat();
}

bool Free(void* entity) {
    void* arbiter = At<void*>(entity, kArbiter);
    return arbiter && !(At<DWORD>(arbiter, kStates) & kBusy) && !(At<BYTE>(arbiter, kLocks) & 1);
}

bool Walking(void* entity) {
    void* movement = At<void*>(entity, kMovement);
    return movement && Free(entity) && (At<float>(movement, kWantedSpeed) > 0 || At<float>(movement, kSpeed) > 0);
}

void SetRate(void* model, float rate) {
    void* fn = g_set_rate;
    __asm {
        mov ecx, model
        xor eax, eax
        push rate
        call fn
    }
}

void __cdecl OnFrame(IDirect3DDevice9*, void*) {
    // 载入期间不碰角色 / characters are left alone while a level loads
    void* world = Object(0x808d10);
    if (!Object(0x808d94) || !world || !At<void*>(world, 0xc)) return;
    const bool exploring = Exploring();
    const float fast = g_speed / 100.0f;
    for (int i = 0; i < kMemberCount; ++i) {
        void* entity = Member(i);
        void* model = entity ? At<void*>(entity, kModel) : nullptr;
        if (!model) continue;
        // 这个倍率游戏自己不用，只在换模型时设回 1（攻击、技能和脚本用另外两个）
        // The game leaves this factor at 1; attacks, skills and scripts use
        // the two others.
        const float rate = exploring && Walking(entity) ? fast : 1.0f;
        if (At<float>(model, kRate) != rate) SetRate(model, rate);
    }
    if (g_state != static_cast<int>(exploring) && g_log_lines > 0) {
        g_state = exploring;
        --g_log_lines;
        g_api->log("walk: %s", exploring ? "exploring, faster" : "combat, conversation or cutscene, original speed");
    }
}

// 第一人称（或横移）的位移 / the movement in first person, or while strafing
void __cdecl OnMove(void* movement, float* way) {
    if (g_speed == 100 || !Exploring()) return;
    void* entity = At<void*>(movement, kOwner);
    for (int i = 0; i < kMemberCount; ++i) {
        if (!entity || Member(i) != entity) continue;
        if (Free(entity)) way[0] *= g_speed / 100.0f, way[2] *= g_speed / 100.0f;
        return;
    }
}

__declspec(naked) void MoveStub() {
    __asm {
        push eax
        push ecx
        push edx
        push eax
        push dword ptr [esp + 20]
        call OnMove
        add esp, 8
        pop edx
        pop ecx
        pop eax
        jmp g_move
    }
}

bool Install() {
    static const BYTE kRateCode[] = {0xD9, 0x44, 0x24, 0x04, 0xD9, 0x5C, 0x81, 0x44, 0xD9, 0x41, 0x44, 0xD8, 0x49, 0x48};  // 0x4e05a0
    static const BYTE kCombatCode[] = {0x8A, 0x81, 0xD4, 0x00, 0x00, 0x00, 0xC3};                                          // 0x404fa0
    static const BYTE kClusterCode[] = {0x8A, 0x41, 0x34, 0xC3};                                                           // 0x403140
    static const BYTE kSpeedCode[] = {0x8B, 0x41, 0x10, 0x56, 0x8B, 0xB0, 0x80, 0x00, 0x00, 0x00};                         // 0x4db070
    BYTE* call = static_cast<BYTE*>(Va(0x4dc5ff));
    if (memcmp(Va(0x4e05a0), kRateCode, sizeof(kRateCode)) || memcmp(Va(0x404fa0), kCombatCode, sizeof(kCombatCode)) ||
        memcmp(Va(0x403140), kClusterCode, sizeof(kClusterCode)) || memcmp(Va(0x4db070), kSpeedCode, sizeof(kSpeedCode)) ||
        call[0] != 0xE8 || call + 5 + At<int>(call, 1) != Va(0x4c3650)) return false;
    g_set_rate = Va(0x4e05a0);
    g_move = Va(0x4c3650);
    const int to = static_cast<int>(reinterpret_cast<BYTE*>(&MoveStub) - (call + 5));
    return g_api->write_memory(call + 1, &to, 4) != FALSE;
}

void __cdecl OnOption(int value, void*) { g_speed = value; }

// 汉化模组带中文字体；字间空格供游戏换行 / the Chinese mod brings the font; the game wraps at spaces
bool Chinese() {
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    if (_snwprintf_s(dir, _TRUNCATE, L"%lsSudekiFix\\mods\\zh-CN\\", g_api->game_dir) < 0) return false;
    if (_snwprintf_s(path, _TRUNCATE, L"%lssudekifix_lang.ini", dir) < 0 || GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return false;
    return _snwprintf_s(path, _TRUNCATE, L"%lsmod.ini", dir) >= 0 && GetPrivateProfileIntW(L"Mod", L"Enabled", 1, path);
}

void AddOption() {
    const bool zh = Chinese();
    static const wchar_t* const kLabels[2][11] = {
        {L"Original", L"110%", L"120%", L"130%", L"140%", L"150%", L"160%", L"170%", L"180%", L"190%", L"200%"},
        {L"原 版", L"110%", L"120%", L"130%", L"140%", L"150%", L"160%", L"170%", L"180%", L"190%", L"200%"}};
    SudekiFixOption o = {sizeof(o)};
    o.key = "Speed";
    o.name = zh ? L"非 战 斗 移 动 速 度" : L"Walk Speed Out of Combat";
    o.info = zh ? L"不 在 战 斗 中 时 队 伍 走 路 和 跑 步 的 速 度， 战 斗 中 保 持 原 版。 立 即 生 效。"
                : L"How fast the party walks and runs outside of combat. Combat keeps the original speed. Takes effect at once.";
    o.min = 100;
    o.max = 200;
    o.step = 10;
    o.default_value = 150;
    o.labels = kLabels[zh];
    o.changed = &OnOption;
    g_api->add_option(g_api, &o);
}

}  // namespace

extern "C" __declspec(dllexport) BOOL __cdecl SudekiFixModInit(const SudekiFixApi* api) {
    if (api->api_version != SUDEKIFIX_API_VERSION || !SUDEKIFIX_HAS(api, set_int)) {
        api->log("walk: SudekiFix 0.10.1 or later is needed");
        return FALSE;
    }
    g_api = api;
    g_speed = std::clamp(api->get_int(api, "Speed", 150), 100, 200);
    if (!Install()) {
        api->log("walk: unknown game code, nothing changed");
        return FALSE;
    }
    AddOption();
    api->add_frame_callback(&OnFrame, nullptr);
    api->log("walk: speed out of combat %d%%", g_speed);
    return TRUE;
}
