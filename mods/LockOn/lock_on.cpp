// 锁定敌人 / Lock On
//
// 战斗中按第一人称键（手柄 LT）锁定一个敌人：角色一直面向它，左摇杆绕着它走，
// 镜头跟到角色身后，右摇杆左右拨换目标。只用于近战角色 Tal 和 Buki。
// 原版自带锁定目标的代码和标记，只是战斗中没有按键能用到（见 docs/LOCKON.md）。
// In combat the first person button (LT on a controller) locks on to an enemy:
// the character keeps facing it, the left stick circles it, the camera stays
// behind the character and the right stick picks another target. Only for the
// melee characters, Tal and Buki. The game has code and a marker for a locked
// target, but no button reaches them in combat (see docs/LOCKON.md).
#define NOMINMAX
#include <windows.h>
#include <Xinput.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>

#include "sudekifix_api.h"

namespace {

const SudekiFixApi* g_api;
int g_enabled = 1, g_follow = 2;  // g_follow: 0 = 镜头不跟 / the camera does not follow, 1..3 = 慢、中、快 / slow to fast

template <typename T>
T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }
void* Va(unsigned va) { return g_api->game_address(va - 0x400000); }
void* Object(unsigned va) { return *static_cast<void**>(Va(va)); }

// CGamePadControlComponent
enum { kMode = 0x80, kBlock = 0xa4, kLook = 0xe4, kLookToggle = 0x10c, kStickX = 0x1a0, kStickY = 0x1a4, kKeyTurn = 0x1bc,
       kControls = 0x1d0, kTimeLeft = 0x1d8, kWalkWay = 0x230, kPadEntity = 0x248 };
constexpr unsigned kLookAllowed = 4;  // kControls：战斗中游戏清掉它 / the game clears it in combat
// 角色 / character
enum { kOwner = 0x10, kName = 0x38, kNode = 0x44, kMovement = 0x80, kTurning = 0x8c, kArbiter = 0x90, kTargeter = 0xac };
enum { kPosition = 0x18, kFacing = 0x50 };                        // 节点 / node
enum { kStates = 0x50, kWeapon = 0x58, kLocks = 0x60 };           // CCharacterArbiter
enum { kTarget = 0x54, kKinds = 0x7c, kFlags = 0x84 };  // CTargeter
enum { kMembers = 0x90, kMemberSize = 0xc, kMemberCount = 4, kInCombat = 0xd4 };  // CGroupPlayers
// 镜头和它的数据 / the camera and its data
enum { kCameraNode = 0x34, kYaw = 0x64, kNodeForward = 0xb0, kNodePlace = 0xc0 };
enum { kDataTarget = 0x70, kNear = 0x48c, kFar = 0x490, kSpeedNear = 0x4a0, kSpeedFar = 0x4a4, kUserScale = 0x4b8 };

constexpr DWORD kDead = 0x8000 | 0x4000 | 0x400;  // 游戏不会瞄准的状态 / what the game does not target
constexpr DWORD kScripted = 0x100000;             // 推拉等 / pushing and the like
constexpr DWORD kStrafing = 0x400000;             // 第一人称 / first person
// 攻击、格挡、翻滚、受击等，与移动速度模组相同
// attacking, blocking, rolling, being hit, ...; as in Walk Speed
constexpr DWORD kBusy = 0x799f7fc;

constexpr float kPi = 3.14159265f, kDegree = kPi / 180;
constexpr float kFlick = 0.6f, kCentre = 0.3f, kDeadZone = 0.24f;
constexpr float kMouseFlick = 35 * kDegree;       // 原本会让镜头转过的角度 / what would have turned the camera this far
constexpr float kSlack = 5 * kDegree;             // 镜头不必正对目标 / the camera need not point at the target exactly
constexpr float kMostTurn = 240 * kDegree;        // 每秒 / per second
constexpr int kMost = 15;
// 选目标和放开的距离。游戏给 Tal 和 Buki 的是 0，见 OnInReach
// How far targets are picked and kept. The game has 0 for Tal and Buki, see OnInReach.
constexpr float kReach = 20, kLetGo = 22;

struct Ptr { void* object; void* previous; void* next; };  // 会自动清空的指针 / cleared when the object goes
void* g_make_ptr;     // 0x412e90: ecx
void* g_drop_ptr;     // 0x4015e0: ecx
int(__stdcall* g_list)(void* world, const float* at, float radius, int most, Ptr* out, DWORD kinds);  // 0x434c20
void* g_set_target;   // 0x4b9d20: edi = targeter, stack: entity; ret 4
void* g_lock_target;  // 0x4b9610: eax = targeter
void* g_unlock;       // 0x4b9680: edx = targeter
void* g_face;         // 0x4b6e50: edi = turning, eax = direction, stack: 1 at once; ret 4
void* g_shape;        // 0x4289d0: esi = x, edi = y
void(__stdcall* g_to_world)(void* pad, float* out, const float* in);  // 0x4291a0
void(__stdcall* g_go)(void* arbiter, const float* facing, float speed, float scale, int mode);  // 0x4dae80
void(__stdcall* g_walk)(void* pad, float seconds);                                             // 0x428b00
void* g_displace;     // 0x4c3506，0x4c3500 的头 6 字节之后 / behind the first 6 bytes of 0x4c3500
void* g_from_walking; // 0x4c381b

struct Lock {
    void* entity;       // null: 没有锁定 / not locked
    void* target;       // 只用来比较 / only compared, never followed
    ULONGLONG seen, relocked;
    int relocks;
    bool flick_ready;
    float mouse;
    bool walking;       // 本帧用左摇杆移动 / moved with the left stick in this update
    float way[2];       // 朝目标、向右 / towards the target, to the right
} g_lock;
bool g_down;
int g_log_lines = 200;

template <typename... T>
void LogSome(const char* format, T... values) {
    if (g_log_lines > 0) --g_log_lines, g_api->log(format, values...);
}

const char* Name(void* entity) {
    void* name = entity ? At<void*>(entity, kName) : nullptr;
    const char* text = name ? At<const char*>(name, 4) : nullptr;
    return text ? text : "?";
}

// 从上往下看，a 顺时针转到 b 的角度 / clockwise from a to b, seen from above
float Angle(float ax, float az, float bx, float bz) { return std::atan2(bz * ax - bx * az, ax * bx + az * bz); }
void Rotate(float& x, float& z, float angle) {
    const float c = std::cos(angle), s = std::sin(angle), old = x;
    x = x * c - z * s;
    z = z * c + old * s;
}

bool InCombat() {
    void* players = Object(0x808d94);
    void* clusters = Object(0x809d78);
    return (players && At<BYTE>(players, kInCombat)) || (clusters && At<BYTE>(clusters, 0x34));
}
bool InParty(void* entity) {
    void* players = Object(0x808d94);
    for (int i = 0; players && i < kMemberCount; ++i) {
        if (entity && At<void*>(players, kMembers + i * kMemberSize) == entity) return true;
    }
    return false;
}

// 近战角色，第三人称 / a melee character in third person
bool Fits(void* entity) {
    if (!entity || !At<void*>(entity, kNode) || !At<void*>(entity, kTurning) || !At<void*>(entity, kTargeter)) return false;
    void* arbiter = At<void*>(entity, kArbiter);
    void* view = Object(0x808da8);
    if (!arbiter || !view || (At<BYTE>(view, 0xa0) & 1)) return false;
    if ((At<DWORD>(arbiter, kStates) & (kStrafing | kDead)) || (At<BYTE>(arbiter, kWeapon) & 0xf0) == 0x20) return false;
    const char* name = Name(entity);
    return !_stricmp(name, "PC_Tal") || !_stricmp(name, "PC_Buki");
}

bool Sticks(float* left, float* right) {
    XINPUT_STATE s = {};
    const auto get = *static_cast<DWORD(WINAPI**)(DWORD, XINPUT_STATE*)>(Va(0x69a268));
    const bool connected = get && get(0, &s) == ERROR_SUCCESS;
    if (!connected) s = {};
    left[0] = s.Gamepad.sThumbLX / 32768.0f, left[1] = s.Gamepad.sThumbLY / 32768.0f;
    right[0] = s.Gamepad.sThumbRX / 32768.0f, right[1] = s.Gamepad.sThumbRY / 32768.0f;
    return connected;
}

// 摇杆方向换成世界方向，与游戏走路时相同；返回推动的幅度
// The direction in the world, like the game does it for walking; returns how far the stick is pushed.
float ToWorld(void* pad, float x, float y, float* way) {
    float in[3] = {x, 0, y};
    float* px = &in[0];
    float* py = &in[2];
    void* fn = g_shape;
    __asm {
        push esi
        push edi
        mov esi, px
        mov edi, py
        call fn
        pop edi
        pop esi
    }
    g_to_world(pad, way, in);
    way[1] = 0;
    const float length = std::sqrt(way[0] * way[0] + way[2] * way[2]);
    if (!(length > 1e-4f)) return 0;
    way[0] /= length, way[2] /= length;
    return std::min(std::sqrt(in[0] * in[0] + in[2] * in[2]), 1.0f);
}

void SetTarget(void* targeter, void* entity) {
    void* fn = g_set_target;
    __asm {
        push edi
        mov edi, targeter
        push entity
        call fn
        pop edi
    }
}
void LockTarget(void* targeter) {
    void* fn = g_lock_target;
    __asm {
        mov eax, targeter
        call fn
    }
}
void Unlock(void* targeter) {
    void* fn = g_unlock;
    __asm {
        mov edx, targeter
        call fn
    }
}
void Face(void* entity, const float* way) {
    void* turning = At<void*>(entity, kTurning);
    void* fn = g_face;
    __asm {
        push edi
        push 0
        mov edi, turning
        mov eax, way
        call fn
        pop edi
    }
}

// 锁定中的目标 / the target while locked
void* Locked(void* entity) {
    void* targeter = At<void*>(entity, kTargeter);
    if (!targeter || !(At<BYTE>(targeter, kFlags) & 1)) return nullptr;
    void* target = At<void*>(targeter, kTarget);
    return target && At<void*>(target, kNode) ? target : nullptr;
}

// 从 a 指向 b 的水平单位向量；返回距离 / level, length 1; returns the distance
float Way(void* a, void* b, float* x, float* z) {
    const float* p = &At<float>(At<void*>(a, kNode), kPosition);
    const float* q = &At<float>(At<void*>(b, kNode), kPosition);
    *x = q[0] - p[0], *z = q[2] - p[2];
    const float length = std::sqrt(*x * *x + *z * *z);
    if (length > 1e-3f) *x /= length, *z /= length;
    return length;
}

struct Enemy {
    void* entity;
    float x, z, distance, score;
};
// 附近能瞄准的敌人，由游戏自己列出 / enemies around that can be targeted, listed by the game itself
int Enemies(void* entity, float radius, Enemy* out) {
    void* world = Object(0x808dd4);
    void* targeter = At<void*>(entity, kTargeter);
    if (!world) return 0;
    Ptr found[kMost];
    for (Ptr& p : found) {
        Ptr* at = &p;
        void* fn = g_make_ptr;
        __asm {
            mov ecx, at
            call fn
        }
    }
    const int count = g_list(world, &At<float>(At<void*>(entity, kNode), kPosition), radius, kMost, found, At<DWORD>(targeter, kKinds));
    int n = 0;
    for (int i = 0; i < count && i < kMost; ++i) {
        void* e = found[i].object;
        if (!e || e == entity || !At<void*>(e, kNode)) continue;
        void* arbiter = At<void*>(e, kArbiter);
        if (!arbiter || (At<DWORD>(arbiter, kStates) & kDead)) continue;
        out[n].entity = e;
        out[n].distance = Way(entity, e, &out[n].x, &out[n].z);
        out[n].score = 0;
        ++n;
    }
    for (Ptr& p : found) {
        Ptr* at = &p;
        void* fn = g_drop_ptr;
        __asm {
            mov ecx, at
            call fn
        }
    }
    return n;
}

bool Take(void* entity, void* enemy) {
    void* targeter = At<void*>(entity, kTargeter);
    SetTarget(targeter, enemy);
    if (At<void*>(targeter, kTarget) != enemy) return false;  // 游戏不允许 / the game refuses it
    LockTarget(targeter);
    if (Locked(entity) != enemy) return false;
    g_lock.target = enemy;
    return true;
}

// 近的、朝着 ahead 方向的优先 / near ones and those ahead come first
void* Acquire(void* entity, float radius, const float* ahead) {
    Enemy list[kMost];
    const int n = Enemies(entity, radius, list);
    for (int i = 0; i < n; ++i) list[i].score = list[i].distance * (1 + std::fabs(Angle(ahead[0], ahead[2], list[i].x, list[i].z)) / (90 * kDegree));
    std::sort(list, list + n, [](const Enemy& a, const Enemy& b) { return a.score < b.score; });
    for (int i = 0; i < n; ++i) {
        if (Take(entity, list[i].entity)) return list[i].entity;
    }
    return nullptr;
}

void Release(const char* why) {
    if (!g_lock.entity) return;
    // 角色可能已经不在了 / the character may be gone
    if (InParty(g_lock.entity)) {
        void* targeter = At<void*>(g_lock.entity, kTargeter);
        if (targeter && (At<BYTE>(targeter, kFlags) & 1)) Unlock(targeter);
    }
    LogSome("lock on: released, %s", why);
    g_lock = {};
}

void Switch(void* entity, bool right) {
    void* current = Locked(entity);
    if (!current) return;
    float x, z;
    Way(entity, current, &x, &z);
    Enemy list[kMost];
    const int n = Enemies(entity, kReach, list);
    for (int i = 0; i < n; ++i) {
        list[i].score = Angle(x, z, list[i].x, list[i].z) * (right ? 1 : -1);
    }
    std::sort(list, list + n, [](const Enemy& a, const Enemy& b) { return a.score < b.score; });
    for (int i = 0; i < n; ++i) {
        if (list[i].entity == current || list[i].score < 0) continue;
        if (Take(entity, list[i].entity)) {
            LogSome("lock on: %s switched to %s, %.1f m", Name(entity), Name(list[i].entity), list[i].distance);
            return;
        }
    }
    // 游戏拒绝时会清掉目标 / a refusal clears the target
    if (Locked(entity) != current) {
        Unlock(At<void*>(entity, kTargeter));
        Take(entity, current);
    }
}

// 目标死亡时换下一个，走远时放开 / the next one when the target dies, nothing when it is too far
bool Keep(void* entity) {
    if (void* target = Locked(entity)) {
        void* arbiter = At<void*>(target, kArbiter);
        float x, z;
        if (Way(entity, target, &x, &z) > kLetGo) return Release("target too far away"), false;
        if (arbiter && !(At<DWORD>(arbiter, kStates) & kDead)) {
            g_lock.target = target;
            return true;
        }
        Unlock(At<void*>(entity, kTargeter));
    }
    Enemy list[kMost];
    const int n = Enemies(entity, kLetGo + 5, list);
    bool alive = false;
    float distance = 0;
    for (int i = 0; i < n; ++i) {
        if (list[i].entity == g_lock.target) alive = true, distance = list[i].distance;
    }
    if (alive) {
        if (distance > kLetGo) return Release("target too far away"), false;
        // 被游戏放开（例如脚本）；不要和它争 / let go by the game, such as by a script; no fighting over it
        const ULONGLONG now = GetTickCount64();
        if (now - g_lock.relocked > 2000) g_lock.relocks = 0;
        g_lock.relocked = now;
        if (++g_lock.relocks > 5 || !Take(entity, g_lock.target)) return Release("by the game"), false;
        return true;
    }
    void* next = Acquire(entity, kReach, &At<float>(At<void*>(entity, kNode), kFacing));
    if (!next) return Release("no enemy left"), false;
    LogSome("lock on: target gone, next is %s", Name(next));
    return true;
}

// 代替 0x4b9ab0 里对 0x4b95b0 的两处调用：锁定的目标还在距离以内吗。游戏数据里 Tal 和
// Buki 的“Lockon auto break radius”是 0，照它判断每帧都会放开。
// In place of the two calls of 0x4b95b0 in 0x4b9ab0: is the locked target still
// near enough? In the game's data "Lockon auto break radius" is 0 for Tal and
// Buki, so every lock would end in the next frame.
int(__stdcall* g_in_reach)(void* targeter, void* entity, float range, float angle);
int __stdcall OnInReach(void* targeter, void* entity, float range, float angle) {
    if (g_lock.entity && At<void*>(targeter, kOwner) == g_lock.entity) range = kLetGo + 5, angle = -1;  // Keep 决定何时放开 / Keep decides when to let go
    return g_in_reach(targeter, entity, range, angle);
}

bool Held(void* pad, int button) { return At<int>(pad, button) == 1 || At<int>(pad, button) == 2; }

// 代替 0x4285c4 处对 0x428b00 的调用：玩家操作角色时每帧一次
// In place of the call of 0x428b00 at 0x4285c4: once a frame while the player controls the character.
void __stdcall OnWalk(void* pad, float seconds) {
    g_lock.walking = false;
    void* entity = At<void*>(pad, kPadEntity);
    const bool down = Held(pad, kLook) || Held(pad, kLookToggle);
    const bool pressed = down && !g_down && !(At<DWORD>(pad, kControls) & kLookAllowed);
    g_down = down;
    const bool choosing = At<float>(pad, kTimeLeft) > 0;  // 正在选技能方向 / a skill waits for its direction
    const bool possible = g_enabled && Fits(entity) && InCombat();

    if (g_lock.entity) {
        if (g_lock.entity != entity) Release("another character");
        else if (!possible) Release(g_enabled ? "combat over or not possible now" : "turned off");
        else if (pressed && !choosing) Release("button");
        else Keep(entity);
    } else if (pressed && possible && !choosing) {
        float ahead[3];
        if (ToWorld(pad, 0, 1, ahead) <= 0) std::copy_n(&At<float>(At<void*>(entity, kNode), kFacing), 3, ahead);
        g_lock = {};
        if (void* target = Acquire(entity, kReach, ahead)) {
            g_lock.entity = entity;
            float x, z;
            const float distance = Way(entity, target, &x, &z);
            LogSome("lock on: %s locked on to %s, %.1f m", Name(entity), Name(target), distance);
        } else {
            LogSome("lock on: %s, no enemy within reach", Name(entity));
        }
    }
    if (!g_lock.entity) return g_walk(pad, seconds);
    g_lock.seen = GetTickCount64();

    // 选技能方向时摇杆归原版或技能瞄准模组 / then the sticks belong to the game or to Skill Aim
    if (choosing) {
        g_lock.flick_ready = false;
        g_lock.mouse = 0;
        return g_walk(pad, seconds);
    }
    float left[2], right[2];
    Sticks(left, right);
    if (g_follow) {
        const float push = std::fabs(right[0]);
        if (push < kCentre) g_lock.flick_ready = true;
        if (push > kDeadZone) g_lock.mouse = 0;
        if (push > kFlick && g_lock.flick_ready) {
            g_lock.flick_ready = false;
            Switch(entity, right[0] > 0);
        } else if (std::fabs(g_lock.mouse) > kMouseFlick) {
            Switch(entity, g_lock.mouse > 0);
            g_lock.mouse = 0;
        }
        g_lock.mouse *= std::exp(-4 * std::clamp(seconds, 0.0f, 0.1f));
    }

    void* target = Locked(entity);
    void* arbiter = At<void*>(entity, kArbiter);
    if (!target || (At<DWORD>(arbiter, kStates) & kScripted) || (At<BYTE>(arbiter, kLocks) & 1)) return g_walk(pad, seconds);
    float to[3] = {};
    const float distance = Way(entity, target, &to[0], &to[2]);
    const float turn = At<float>(pad, kKeyTurn);
    const float x = turn != 0 ? turn : At<float>(pad, kStickX), y = At<float>(pad, kStickY);
    const bool pushed = std::fabs(x) > 0.001f || std::fabs(y) > 0.001f;
    // 按住格挡推摇杆是翻滚，方向由游戏决定 / blocking and a direction is a roll, left to the game
    if (!(distance > 0.05f) || (pushed && Held(pad, kBlock))) return g_walk(pad, seconds);

    // 游戏以为没有推摇杆，角色就不会转开 / the game sees the stick at rest and does not turn the character away
    const float kept[] = {At<float>(pad, kStickX), At<float>(pad, kStickY)};
    At<float>(pad, kStickX) = At<float>(pad, kStickY) = At<float>(pad, kKeyTurn) = 0;
    g_walk(pad, seconds);
    At<float>(pad, kStickX) = kept[0], At<float>(pad, kStickY) = kept[1];

    float way[3], ahead[3];
    const float push = pushed ? ToWorld(pad, x, y, way) : 0;
    if (!(push > 0)) return Face(entity, to);
    // 镜头大致在身后时，“前”就是目标，不受镜头滞后影响；否则仍按画面方向
    // With the camera roughly behind the character "forwards" is the target,
    // however far the camera lags; otherwise directions stay those on screen.
    if (ToWorld(pad, 0, 1, ahead) > 0) {
        const float off = Angle(ahead[0], ahead[2], to[0], to[2]);
        const float part = std::clamp((100 * kDegree - std::fabs(off)) / (60 * kDegree), 0.0f, 1.0f);
        Rotate(way[0], way[2], off * part * part * (3 - 2 * part));
    }
    g_lock.way[0] = way[0] * to[0] + way[2] * to[2];
    g_lock.way[1] = way[2] * to[0] - way[0] * to[2];
    g_lock.walking = true;
    std::copy(way, way + 3, &At<float>(pad, kWalkWay));
    g_go(arbiter, to, push, 1.0f, 0);
}

// 走路动画每帧的位移，原版总是朝角色面向的方向
// The way the walking animation moves the character in a frame; in the original always where it faces.
void __cdecl OnDisplace(void* movement, float* v, void* from) {
    if (!g_lock.walking || from != g_from_walking || At<void*>(movement, kOwner) != g_lock.entity) return;
    void* arbiter = At<void*>(g_lock.entity, kArbiter);
    void* target = Locked(g_lock.entity);
    if (!arbiter || !target || (At<DWORD>(arbiter, kStates) & kBusy)) return;  // 攻击等动作照原样 / attacks and the like stay as they are
    const float* f = &At<float>(At<void*>(g_lock.entity, kNode), kFacing);
    if (!(v[0] * f[0] + v[2] * f[2] > 0)) return;
    const float step = std::sqrt(v[0] * v[0] + v[2] * v[2]);
    float x, z;
    const float distance = Way(g_lock.entity, target, &x, &z);
    if (!(distance > 0.05f)) return;
    // 向右的部分沿圆弧走，绕圈时距离不变 / the part to the right follows the circle and keeps the distance
    const float arc = std::clamp(g_lock.way[1] * step / std::max(distance, 0.5f), -0.5f, 0.5f);
    const float side = std::sin(arc) * std::max(distance, 0.5f);
    const float ahead = g_lock.way[0] * step + (1 - std::cos(arc)) * std::max(distance, 0.5f);
    v[0] = x * ahead - z * side;
    v[2] = z * ahead + x * side;
}

__declspec(naked) void DisplaceStub() {
    __asm {
        push ecx
        push dword ptr [esp + 4]
        push dword ptr [esp + 12]
        push ecx
        call OnDisplace
        add esp, 12
        pop ecx
        push ebp
        mov ebp, esp
        and esp, 0xfffffff8
        jmp g_displace
    }
}

// 跟随镜头：探索、战斗、首领战、攀爬 / the follow cameras: exploration, combat, boss fight, climbing
const unsigned kCameras[] = {0x6d9854, 0x6d98e4, 0x6d9984, 0x6d9d44};
using CameraFn = void(__thiscall*)(void*, void*, void*, float);
CameraFn g_camera[4];
// 第 29 项：由横向输入算出转角；state 的第一项是镜头 / slot 29: the angle from the input; state begins with the camera
using CameraTurnFn = bool(__thiscall*)(void*, void**, void*, float*, float*);
CameraTurnFn g_camera_turn[4];
void* g_fed;  // 正由这里转动的镜头 / the camera that is being turned from here
float g_feed;

int CameraKind(void* self) {
    for (int i = 0; i < 4; ++i) {
        if (At<void*>(self, 0) == Va(kCameras[i])) return i;
    }
    return 0;
}

// SudekiFix 的“左右速度”会放大横向输入，它只该用于玩家，所以到这里再放一次
// SudekiFix scales the input by its own speed setting, meant for the player, so it is set again here.
bool __fastcall OnCameraTurn(void* self, void*, void** state, void* set, float* speed, float* angle) {
    if (g_fed && state[0] == g_fed) At<float>(g_fed, kYaw) = g_feed;
    return g_camera_turn[CameraKind(self)](self, state, set, speed, angle);
}

// 游戏自己的镜头转速：横向输入为 1 时每秒的弧度（0x47ccd0）
// The game's own speed of the camera: radians a second for an input of 1 (0x47ccd0).
float CameraSpeed(void* node, void* data) {
    const float* place = &At<float>(node, kNodePlace);
    const float* at = &At<float>(data, kDataTarget);
    const float distance = std::sqrt((place[0] - at[0]) * (place[0] - at[0]) + (place[2] - at[2]) * (place[2] - at[2]));
    const float nearest = At<float>(data, kNear), span = At<float>(data, kFar) - nearest;
    const float part = span != 0 ? std::clamp((distance - nearest) / span, 0.0f, 1.0f) : 0.0f;
    const float speed = (At<float>(data, kSpeedNear) + (At<float>(data, kSpeedFar) - At<float>(data, kSpeedNear)) * part) * At<float>(data, kUserScale);
    return *static_cast<BYTE*>(Va(0x7c2fe4)) ? -speed : speed;
}

void __fastcall OnCamera(void* self, void*, void* camera, void* data, float seconds) {
    const CameraFn update = g_camera[CameraKind(self)];
    void* pad = Object(0x808da4);
    void* node = camera ? At<void*>(camera, kCameraNode) : nullptr;
    if (!g_follow || !g_lock.entity || !node || !data || !(seconds > 0) || GetTickCount64() - g_lock.seen > 250 || !pad ||
        At<void*>(pad, kPadEntity) != g_lock.entity || At<float>(pad, kTimeLeft) > 0) return update(self, camera, data, seconds);
    void* target = Locked(g_lock.entity);
    const float speed = CameraSpeed(node, data);
    if (!target || !(std::fabs(speed) > 0.01f)) return update(self, camera, data, seconds);

    const float* forward = &At<float>(node, kNodeForward);
    float x, z, yaw = 0;
    const float distance = Way(g_lock.entity, target, &x, &z);
    if (distance > 0.8f) {  // 贴身时方向变化太快 / too close, the direction changes too fast
        const float off = std::atan2(x, z) - std::atan2(forward[0], forward[2]);
        const float angle = std::remainder(off, 2 * kPi);
        const float rest = std::max(std::fabs(angle) - kSlack, 0.0f);
        static const float kQuick[] = {0, 2.5f, 5.0f, 9.0f};
        const float step = std::min(rest * (1 - std::exp(-kQuick[g_follow] * seconds)), kMostTurn * seconds);
        yaw = (angle < 0 ? -step : step) / (speed * seconds);
    }
    float& input = At<float>(camera, kYaw);
    const float kept = input;
    g_lock.mouse += kept * std::fabs(speed) * std::min(seconds, 0.1f);
    input = g_feed = yaw;
    g_fed = camera;
    update(self, camera, data, seconds);
    g_fed = nullptr;
    input = kept;  // 游戏只报告变化 / only changes are reported
}

// 核对不符时写明地址，便于看出是哪个模组或版本冲突 / names the address, so that a conflict can be told from the log
bool Expect(bool ok, unsigned at) {
    if (ok) return true;
    const BYTE* p = static_cast<BYTE*>(Va(at));
    g_api->log("lock on: unexpected game code at %08X: %02X %02X %02X %02X %02X %02X", at, p[0], p[1], p[2], p[3], p[4], p[5]);
    return false;
}
bool Is(unsigned at, std::initializer_list<int> code) {
    const BYTE* p = static_cast<BYTE*>(Va(at));
    bool ok = true;
    for (int b : code) ok &= b < 0 || *p == b, ++p;
    return Expect(ok, at);
}
bool IsCall(unsigned at, unsigned target) {
    BYTE* p = static_cast<BYTE*>(Va(at));
    return Expect(p[0] == 0xE8 && p + 5 + At<int>(p, 1) == Va(target), at);
}

bool Install() {
    // 只核对用到的代码，其他模组可以改别处 / only code that is used here; other mods may change the rest
    bool ok = IsCall(0x4285c4, 0x428b00);
    ok &= Is(0x4c3500, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x83, 0xec, 0x1c});
    ok &= Expect(*static_cast<BYTE*>(Va(0x4c3816)) == 0xE8, 0x4c3816);                     // 目标可能已被技能瞄准改过 / Skill Aim may have changed where it goes
    ok &= Is(0x4b9610, {0x51, 0x56, 0x57, 0x8b, 0xf8, 0xf6, 0x87, 0x84, 0, 0, 0, 1});      // 锁定 / lock
    ok &= Is(0x4b9680, {0x51, 0x80, 0xa2, 0x84, 0, 0, 0, 0xfe, 0x8d, 0x42, 0x54});         // 放开 / unlock
    ok &= Is(0x4b9d20, {0x56, 0x8b, 0x74, 0x24, 0x08, 0x3b, 0x77, 0x10});                  // 设目标 / set the target
    ok &= IsCall(0x4b9b44, 0x4b95b0) & IsCall(0x4b9b7b, 0x4b95b0);                         // 锁定的距离 / how far a lock lasts
    ok &= Is(0x434c20, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x83, 0xec, 0x34});            // 附近的对象 / what is around
    ok &= Is(0x434ddf, {0xc2, 0x18, 0});
    ok &= Is(0x412e90, {0x8b, 0xc1, 0x33, 0xc9, 0x89, 0x08});
    ok &= Is(0x4015e0, {0x8b, 0x01, 0x33, 0xd2, 0x3b, 0xc2});
    ok &= Is(0x4dae80, {0x53, 0x8b, 0x5c, 0x24, 0x08, 0x55, 0x8b, 0x6c, 0x24, 0x10});      // 走路和转向 / walk and turn
    ok &= Is(0x4daf76, {0xc2, 0x14, 0});
    ok &= Is(0x4b6e50, {0x83, 0xec, 0x1c, 0x80, 0x7f, 0x4a, 0x06, 0x56});
    ok &= IsCall(0x428c1f, 0x4289d0);
    ok &= IsCall(0x428c60, 0x4291a0);
    ok &= Is(0x42874d, {0x8b, 0x85, 0xe4, 0, 0, 0});                                       // 第一人称键 / first person button
    ok &= Is(0x4286fb, {0x83, 0xbd, 0x0c, 0x01, 0, 0, 0x01});
    ok &= Is(0x428dba, {0x8d, 0x83, 0xa4, 0, 0, 0});                                       // 格挡 / block
    ok &= Is(0x47ccf3, {0xd8, 0x8b, 0xb8, 0x04, 0, 0});                                    // 镜头转速 / speed of the camera
    ok &= Is(0x47cd01, {0xd8, 0x4f, 0x64});
    ok &= Is(0x5c6dd0, {0xff, 0x15});                                                      // XInputGetState
    ok &= Expect(At<void*>(Va(0x5c6dd0), 2) == Va(0x69a268), 0x5c6dd0);
    if (!ok) return false;

    g_make_ptr = Va(0x412e90), g_drop_ptr = Va(0x4015e0);
    g_list = reinterpret_cast<decltype(g_list)>(Va(0x434c20));
    g_set_target = Va(0x4b9d20), g_lock_target = Va(0x4b9610), g_unlock = Va(0x4b9680);
    g_in_reach = reinterpret_cast<decltype(g_in_reach)>(Va(0x4b95b0));
    g_face = Va(0x4b6e50), g_shape = Va(0x4289d0);
    g_to_world = reinterpret_cast<decltype(g_to_world)>(Va(0x4291a0));
    g_go = reinterpret_cast<decltype(g_go)>(Va(0x4dae80));
    g_walk = reinterpret_cast<decltype(g_walk)>(Va(0x428b00));
    g_displace = Va(0x4c3506), g_from_walking = Va(0x4c381b);

    struct Patch { void* at; BYTE bytes[6]; unsigned size; BYTE old[6]; } patches[12] = {};
    patches[0].at = static_cast<BYTE*>(Va(0x4285c4)) + 1, patches[0].size = 4;
    At<int>(patches[0].bytes, 0) = reinterpret_cast<int>(&OnWalk) - reinterpret_cast<int>(Va(0x4285c9));
    // 从函数开头进入，技能瞄准改的是调用它的指令，两者互不影响
    // At the start of the function; Skill Aim changes the call, so both work in any order.
    patches[1].at = Va(0x4c3500), patches[1].size = 6;
    patches[1].bytes[0] = 0xE9, patches[1].bytes[5] = 0x90;
    At<int>(patches[1].bytes, 1) = reinterpret_cast<int>(&DisplaceStub) - reinterpret_cast<int>(Va(0x4c3505));
    for (int i = 0; i < 4; ++i) {  // SudekiFix 和技能瞄准可能已经接在前面 / SudekiFix and Skill Aim may be there already
        void* slot = static_cast<void**>(Va(kCameras[i])) + 3;
        g_camera[i] = At<CameraFn>(slot, 0);
        patches[2 + i].at = slot, patches[2 + i].size = 4;
        At<int>(patches[2 + i].bytes, 0) = reinterpret_cast<int>(&OnCamera);
        slot = static_cast<void**>(Va(kCameras[i])) + 29;
        g_camera_turn[i] = At<CameraTurnFn>(slot, 0);
        patches[6 + i].at = slot, patches[6 + i].size = 4;
        At<int>(patches[6 + i].bytes, 0) = reinterpret_cast<int>(&OnCameraTurn);
    }
    const unsigned reach[] = {0x4b9b44, 0x4b9b7b};
    for (int i = 0; i < 2; ++i) {
        patches[10 + i].at = static_cast<BYTE*>(Va(reach[i])) + 1, patches[10 + i].size = 4;
        At<int>(patches[10 + i].bytes, 0) = reinterpret_cast<int>(&OnInReach) - reinterpret_cast<int>(Va(reach[i] + 5));
    }
    for (Patch& p : patches) memcpy(p.old, p.at, p.size);
    for (int i = 0; i < 12; ++i) {
        if (g_api->write_memory(patches[i].at, patches[i].bytes, patches[i].size)) continue;
        while (i--) g_api->write_memory(patches[i].at, patches[i].old, patches[i].size);
        g_api->log("lock on: the game's code could not be changed");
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
    static const wchar_t* const kOnOff[2][2] = {{L"Off", L"On"}, {L"关 闭", L"开 启"}};
    static const wchar_t* const kFollows[2][4] = {{L"Off", L"Slow", L"Normal", L"Fast"}, {L"关 闭", L"慢", L"中", L"快"}};
    SudekiFixOption o = {sizeof(o)};
    o.key = "LockOn";
    o.name = zh ? L"战 斗 中 锁 定 敌 人" : L"Lock On in Combat";
    o.info = zh ? L"战 斗 中 按 第 一 人 称 键（ 手 柄 LT） 锁 定 敌 人， 再 按 一 次 取 消。 只 用 于 近 战 角 色。"
                : L"In combat the first person button (LT) locks on to an enemy, and lets go when pressed again. Melee characters only.";
    o.max = o.step = o.default_value = 1;
    o.labels = kOnOff[zh];
    o.changed = &OnOption;
    o.user = &g_enabled;
    g_api->add_option(g_api, &o);

    o.key = "Camera";
    o.name = zh ? L"锁 定 时 镜 头 跟 随" : L"Lock On Camera";
    o.info = zh ? L"锁 定 时 镜 头 转 到 角 色 身 后 的 速 度。 开 启 时 右 摇 杆 左 右 切 换 目 标， 关 闭 时 右 摇 杆 转 动 镜 头。"
                : L"How fast the camera turns behind the character while locked on. The right stick then picks targets; when off it moves the camera.";
    o.max = 3;
    o.default_value = 2;
    o.labels = kFollows[zh];
    o.user = &g_follow;
    g_api->add_option(g_api, &o);
}

}  // namespace

extern "C" __declspec(dllexport) BOOL __cdecl SudekiFixModInit(const SudekiFixApi* api) {
    if (api->api_version != SUDEKIFIX_API_VERSION || !SUDEKIFIX_HAS(api, set_int)) {
        api->log("lock on: SudekiFix 0.10.1 or later is needed");
        return FALSE;
    }
    g_api = api;
    g_enabled = api->get_int(api, "LockOn", 1) != 0;
    g_follow = std::clamp(api->get_int(api, "Camera", 2), 0, 3);
    if (!Install()) {
        api->log("lock on: OFF, nothing changed. Another mod or version changed the code named above");
        return FALSE;
    }
    AddOptions();
    api->log("lock on 1.1: ready, %s, camera %d", g_enabled ? "on" : "off", g_follow);
    return TRUE;
}
