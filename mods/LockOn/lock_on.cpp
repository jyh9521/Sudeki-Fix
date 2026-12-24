// 锁定敌人 / Lock On
//
// 战斗中按第一人称键（手柄 LT）锁定一个敌人：角色一直面向它，左摇杆绕着它走，
// 镜头跟到角色身后，右摇杆左右拨换目标。第一人称的 Ailish、Alexine 和 Elco 是按住锁定，
// 视角平滑地跟着敌人，右摇杆仍可微调。锁定的敌人身上画出准星（marker.hpp）。
// 原版自带锁定目标的代码和标记，只是战斗中没有按键能用到（见 docs/LOCKON.md）。
// In combat the first person button (LT on a controller) locks on to an enemy:
// the character keeps facing it, the left stick circles it, the camera stays
// behind the character and the right stick picks another target. In first
// person (Ailish, Alexine, Elco) the button is held: the view follows the enemy softly
// and the right stick still adjusts the aim. A marker is drawn on the enemy
// (marker.hpp). The game has code and a marker for a locked target, but no
// button reaches them in combat (see docs/LOCKON.md).
#define NOMINMAX
#include <windows.h>
#include <Xinput.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>

#include "marker.hpp"
#include "sudekifix_api.h"

namespace {

const SudekiFixApi* g_api;
int g_enabled = 1, g_follow = 2;  // g_follow: 0 = 镜头不跟 / the camera does not follow, 1..3 = 慢、中、快 / slow to fast
int g_marker = 1, g_first = 2;    // g_first: 第一人称，同上，0 = 不锁定 / in first person, likewise, 0 = no lock

template <typename T>
T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }
void* Va(unsigned va) { return g_api->game_address(va - 0x400000); }
void* Object(unsigned va) { return *static_cast<void**>(Va(va)); }

// CGamePadControlComponent
enum { kMode = 0x80, kBlock = 0xa4, kLook = 0xe4, kLookToggle = 0x10c, kStickX = 0x1a0, kStickY = 0x1a4, kLookX = 0x1b0, kKeyTurn = 0x1bc,
       kControls = 0x1d0, kTimeLeft = 0x1d8, kWalkWay = 0x230, kMoveMode = 0x23c, kPadEntity = 0x248 };
constexpr unsigned kLookAllowed = 4;  // kControls：战斗中游戏清掉它 / the game clears it in combat
// 角色 / character
enum { kOwner = 0x10, kName = 0x38, kNode = 0x44, kBody = 0x4c, kMovement = 0x80, kTurning = 0x8c, kArbiter = 0x90, kTargeter = 0xac, kSkill = 0xd8 };
enum { kPosition = 0x18, kFacing = 0x50 };                        // 节点 / node
enum { kStates = 0x50, kWeapon = 0x58, kLocks = 0x60 };           // CCharacterArbiter
enum { kTarget = 0x54, kKinds = 0x7c, kFlags = 0x84 };  // CTargeter
enum { kMembers = 0x90, kMemberSize = 0xc, kMemberCount = 4, kInCombat = 0xd4 };  // CGroupPlayers
enum { kTall = 0x48, kWide = 0x60, kMiddle = 0x68, kEyes = 0x6c };  // 碰撞体：高、半径、中心和眼睛的高度 / collision: height, radius, height of the centre and the eyes
enum { kWay = 0x3c, kSkip = 0x4b };                       // 转向：相对朝向的方向 / turning: a direction relative to where it faces
enum { kPitch = 0x54, kPitchLow = 0x74, kPitchHigh = 0x78, kInputYaw = 0x64, kInputPitch = 0x6c };  // 第一人称镜头 / first-person camera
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
// 选目标和放开的距离。游戏给近战角色的是 0，见 OnInReach
// How far targets are picked and kept. The game has 0 for the melee characters, see OnInReach.
constexpr float kReach = 20, kLetGo = 22;
// 第一人称：远程武器；准心附近才锁定 / in first person: ranged weapons, and only what is near the crosshair
constexpr float kReachFirst = 35, kLetGoFirst = 40;
constexpr float kNearCrosshair = 45 * kDegree, kNextCrosshair = 60 * kDegree;
constexpr float kAdjust = 9 * kDegree;            // 微调的范围 / how far the aim can be adjusted
constexpr float kTap = 0.25f;                     // 比这短的一按会保持锁定 / a shorter press keeps the lock
constexpr float kHardFlick = 0.85f;               // 第一人称换目标要用力拨 / in first person a flick has to be a strong one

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
    // 第一人称 / first person
    bool first;
    bool kept;          // 短按：松开后仍锁定，再按才取消 / a short press: locked until the next press
    void* aimed;        // 下面的角度属于谁 / whom the angles below belong to
    bool known[2];
    float was[2];       // 上一帧目标的方向：左右、上下 / where the target was in the last frame: yaw, pitch
    float adjust[2];    // 玩家的微调 / what the player adds
    bool flicked;       // 换目标的那一下不算微调 / the push that switched is no adjustment
    float centred;      // 摇杆离开中间多久了 / how long ago the stick left the centre
} g_lock;
bool g_down;
bool g_hunting;           // 第一人称：键还按着，继续找目标 / in first person: still held, still looking for a target
ULONGLONG g_hunted;
float g_held;             // 键按下多久了 / how long the button has been down
// 每帧由 OnWalk 更新，转身和镜头各用一次 / set by OnWalk in every frame; turning and camera use it once each
struct Aim {
    void* entity;       // null: 不在第一人称战斗中 / not in first-person combat
    float yaw_seconds, pitch_seconds;
    bool stick;         // 用右摇杆瞄准 / aiming with the right stick
    float pitch, slow;
} g_aim;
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

// 近战角色，第三人称；影子世界的 Kazel、Nico 用的是 Tal、Buki 的数据
// A melee character in third person. Kazel and Nico of the shadow world have the data of Tal and Buki.
const char* const kMelee[] = {"PC_Tal", "PC_Buki", "PC_Kazel", "PC_Nico"};
bool Fits(void* entity) {
    if (!entity || !At<void*>(entity, kNode) || !At<void*>(entity, kTurning) || !At<void*>(entity, kTargeter)) return false;
    void* arbiter = At<void*>(entity, kArbiter);
    void* view = Object(0x808da8);
    if (!arbiter || !view || (At<BYTE>(view, 0xa0) & 1)) return false;
    if ((At<DWORD>(arbiter, kStates) & (kStrafing | kDead)) || (At<BYTE>(arbiter, kWeapon) & 0xf0) == 0x20) return false;
    const char* name = Name(entity);
    return std::any_of(std::begin(kMelee), std::end(kMelee), [&](const char* n) { return !_stricmp(name, n); });
}

// 第一人称的角色，战斗中 / a character in first person, in combat
bool FitsFirst(void* entity) {
    if (!entity || !At<void*>(entity, kNode) || !At<void*>(entity, kTurning) || !At<void*>(entity, kTargeter)) return false;
    void* arbiter = At<void*>(entity, kArbiter);
    // 不看武器种类：游戏只让远程武器（0x20）进入战斗中的第一人称（0x4dba40）
    // The kind of weapon does not matter: only ranged ones (0x20) get into first person in combat (0x4dba40).
    if (!arbiter) return false;
    return (At<DWORD>(arbiter, kStates) & (kStrafing | kDead)) == kStrafing;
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

// 近的、朝着 ahead 方向的优先；第一人称只看 cone 以内，离准心近的优先
// Near ones and those ahead come first; in first person those near the crosshair, within the cone.
void* Acquire(void* entity, float radius, const float* ahead, float cone = 0) {
    Enemy list[kMost];
    int n = Enemies(entity, radius, list);
    for (int i = 0; i < n; ++i) list[i].score = list[i].distance * (1 + std::fabs(Angle(ahead[0], ahead[2], list[i].x, list[i].z)) / (90 * kDegree));
    if (cone > 0) {
        int kept = 0;
        for (int i = 0; i < n; ++i) {
            const float off = std::fabs(Angle(ahead[0], ahead[2], list[i].x, list[i].z));
            if (off > cone) continue;
            list[kept] = list[i];
            list[kept++].score = off + list[i].distance * 0.3f * kDegree;
        }
        n = kept;
    }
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
    const int n = Enemies(entity, g_lock.first ? kReachFirst : kReach, list);
    for (int i = 0; i < n; ++i) {
        list[i].score = Angle(x, z, list[i].x, list[i].z) * (right ? 1 : -1);
    }
    std::sort(list, list + n, [](const Enemy& a, const Enemy& b) { return a.score < b.score; });
    for (int i = 0; i < n; ++i) {
        if (list[i].entity == current || list[i].score < 0 || (g_lock.first && list[i].score > kNextCrosshair)) continue;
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
    const float let_go = g_lock.first ? kLetGoFirst : kLetGo;
    if (void* target = Locked(entity)) {
        void* arbiter = At<void*>(target, kArbiter);
        float x, z;
        if (Way(entity, target, &x, &z) > let_go) return Release("target too far away"), false;
        if (arbiter && !(At<DWORD>(arbiter, kStates) & kDead)) {
            g_lock.target = target;
            return true;
        }
        Unlock(At<void*>(entity, kTargeter));
    }
    Enemy list[kMost];
    const int n = Enemies(entity, let_go + 5, list);
    bool alive = false;
    float distance = 0;
    for (int i = 0; i < n; ++i) {
        if (list[i].entity == g_lock.target) alive = true, distance = list[i].distance;
    }
    if (alive) {
        if (distance > let_go) return Release("target too far away"), false;
        // 被游戏放开（例如脚本）；不要和它争 / let go by the game, such as by a script; no fighting over it
        const ULONGLONG now = GetTickCount64();
        if (now - g_lock.relocked > 2000) g_lock.relocks = 0;
        g_lock.relocked = now;
        if (++g_lock.relocks > 5 || !Take(entity, g_lock.target)) return g_hunting = false, Release("by the game"), false;
        return true;
    }
    void* next = Acquire(entity, g_lock.first ? kReachFirst : kReach, &At<float>(At<void*>(entity, kNode), kFacing), g_lock.first ? kNextCrosshair : 0);
    if (!next) return Release("no enemy left"), false;
    LogSome("lock on: target gone, next is %s", Name(next));
    return true;
}

// 代替 0x4b9ab0 里对 0x4b95b0 的两处调用：锁定的目标还在距离以内吗。游戏数据里近战
// 角色的“Lockon auto break radius”是 0，照它判断每帧都会放开。
// In place of the two calls of 0x4b95b0 in 0x4b9ab0: is the locked target still
// near enough? In the game's data "Lockon auto break radius" is 0 for the
// melee characters, so every lock would end in the next frame.
int(__stdcall* g_in_reach)(void* targeter, void* entity, float range, float angle);
int __stdcall OnInReach(void* targeter, void* entity, float range, float angle) {
    if (g_lock.entity && At<void*>(targeter, kOwner) == g_lock.entity) range = (g_lock.first ? kLetGoFirst : kLetGo) + 5, angle = -1;  // Keep 决定何时放开 / Keep decides when to let go
    return g_in_reach(targeter, entity, range, angle);
}

// 正在放技能，包括剑刃之舞那样由技能脚本让左摇杆直接移动角色的（+0x23c）
// A skill is in use, or its script lets the left stick move the character directly (+0x23c), as in Blade Dance.
bool InSkill(void* pad, void* entity) {
    void* skill = At<void*>(entity, kSkill);
    return At<int>(pad, kMoveMode) != 0 || (skill && At<BYTE>(skill, 0x6c));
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
    g_held = pressed ? 0 : g_held + std::clamp(seconds, 0.0f, 0.1f);
    const bool choosing = At<float>(pad, kTimeLeft) > 0;  // 正在选技能方向 / a skill waits for its direction
    const bool first = FitsFirst(entity);
    const bool possible = g_enabled && (first ? g_first > 0 && !(At<DWORD>(pad, kControls) & kLookAllowed) : Fits(entity)) && InCombat();
    if (pressed && first && possible && !g_lock.entity) g_hunting = true, g_hunted = 0;
    if (pressed && !possible && InCombat()) {
        void* arbiter = entity ? At<void*>(entity, kArbiter) : nullptr;
        LogSome("lock on: %s cannot lock on now: %s (state %08X, weapon %02X)", Name(entity),
                !g_enabled ? "turned off" : first && !g_first ? "turned off in first person" : "not in a fighting view",
                static_cast<unsigned>(arbiter ? At<DWORD>(arbiter, kStates) : 0), arbiter ? At<BYTE>(arbiter, kWeapon) : 0);
    }
    if (!down || !first || !possible) g_hunting = false;
    g_aim.entity = first && possible ? entity : nullptr;
    g_aim.yaw_seconds = g_aim.pitch_seconds = choosing ? 0 : std::clamp(seconds, 0.0f, 0.1f);

    if (g_lock.entity) {
        if (g_lock.entity != entity) Release("another character");
        else if (!possible) Release(g_enabled ? "combat over or not possible now" : "turned off");
        else if (first != g_lock.first) Release("the view changed");
        else if (first && !down && !g_lock.kept && g_held < kTap) g_lock.kept = true, Keep(entity);
        else if (first && !g_lock.kept ? !down : pressed && !choosing) Release("button");
        else Keep(entity);
    } else if (first) {
        // 按住时一直找，准心移到敌人附近就锁定 / while held: locks on as soon as the crosshair comes near an enemy
        const ULONGLONG now = GetTickCount64();
        if (g_hunting && !choosing && now - g_hunted >= 60) {
            const bool tried = g_hunted != 0;
            g_hunted = now;
            g_lock = {};
            g_lock.first = true;
            if (void* target = Acquire(entity, kReachFirst, &At<float>(At<void*>(entity, kNode), kFacing), kNearCrosshair)) {
                g_lock.entity = entity;
                float x, z;
                const float distance = Way(entity, target, &x, &z);
                LogSome("lock on: %s aims at %s, %.1f m", Name(entity), Name(target), distance);
            } else if (!tried) {
                LogSome("lock on: %s, no enemy near the crosshair", Name(entity));
            }
        }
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
    float left[2], right[2];
    if (first && possible) {
        Sticks(left, right);
        g_aim.stick = std::fabs(right[0]) > kDeadZone || std::fabs(right[1]) > kDeadZone;
    }
    if (!g_lock.entity) return g_walk(pad, seconds);
    g_lock.seen = GetTickCount64();

    // 选技能方向时摇杆归原版或技能瞄准模组 / then the sticks belong to the game or to Skill Aim
    if (choosing) {
        g_lock.flick_ready = false;
        g_lock.mouse = 0;
        return g_walk(pad, seconds);
    }
    if (first) {
        // 从中间很快推到底才是换目标，慢慢推是微调 / from the centre to the edge at once is a flick, slowly is an adjustment
        const float push = std::fabs(right[0]);
        if (push < kCentre) g_lock.flick_ready = true, g_lock.flicked = false, g_lock.centred = 0;
        else g_lock.centred += seconds;
        if (g_lock.centred > 0.12f) g_lock.flick_ready = false;
        if (push > kHardFlick && push > std::fabs(right[1]) && g_lock.flick_ready) {
            g_lock.flick_ready = false;
            g_lock.flicked = true;
            Switch(entity, right[0] > 0);
        } else if (std::fabs(g_lock.mouse) > kMouseFlick) {
            Switch(entity, g_lock.mouse > 0);
            g_lock.mouse = 0;
        }
        g_lock.mouse *= std::exp(-4 * std::clamp(seconds, 0.0f, 0.1f));
        return g_walk(pad, seconds);
    }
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
    // 放技能时左摇杆和朝向归游戏，锁定、镜头和换目标照旧
    // During a skill the left stick and the facing are the game's; the lock, the camera and switching go on.
    if (InSkill(pad, entity)) return g_walk(pad, seconds);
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
    if (!g_follow || !g_lock.entity || g_lock.first || !node || !data || !(seconds > 0) || GetTickCount64() - g_lock.seen > 250 || !pad ||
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

// ------------------------------------------------------ 第一人称 / first person

// 敌人中心相对角色眼睛的方向，上下与游戏自己的自动瞄准相同（0x5a04c8）
// The direction to the enemy's centre; up and down like the game's own vertical auto-aim (0x5a04c8).
float Middle(void* entity) {
    void* body = At<void*>(entity, kBody);
    const float middle = body ? At<float>(body, kMiddle) : 1.0f;
    return middle > 0 && middle < 20 ? middle : 1.0f;
}
void Direction(void* entity, void* target, float* yaw, float* pitch) {
    const float* p = &At<float>(At<void*>(entity, kNode), kPosition);
    const float* q = &At<float>(At<void*>(target, kNode), kPosition);
    float x, z;
    const float distance = std::max(Way(entity, target, &x, &z), 0.3f);
    void* body = At<void*>(entity, kBody);
    const float eyes = body ? At<float>(body, kEyes) * 0.93f : 1.5f;
    *yaw = std::atan2(x, z);
    *pitch = std::atan2(q[1] - p[1] + Middle(target) - eyes, distance);
}

// 玩家自己的转动记为微调，其余平滑地跟到敌人身上；返回这一帧转多少
// What the player turns becomes an adjustment, the rest follows the enemy softly. Returns the turn of this frame.
float Follow(int axis, float now, float goal, float player, float seconds) {
    static const float kQuick[] = {0, 3.5f, 7.0f, 13.0f};
    static const float kAlong[] = {0, 0.6f, 0.85f, 1.0f};
    float& adjust = g_lock.adjust[axis];
    const float before = adjust;
    adjust = std::clamp(adjust + player, -kAdjust, kAdjust);
    player = adjust - before;  // 到了边上就推不动 / no further than the limit
    // 敌人移动时跟着转，不然总是落在后面 / turns along with a moving enemy, or the view would always lag
    const float moved = g_lock.known[axis] ? std::remainder(goal - g_lock.was[axis], 2 * kPi) : 0;
    g_lock.known[axis] = true, g_lock.was[axis] = goal;
    const float most = kMostTurn * seconds;
    float along = std::fabs(moved) < most ? moved * kAlong[g_first] : 0;
    const float rest = std::remainder(goal + adjust - now - player - along, 2 * kPi);
    along += rest * (1 - std::exp(-kQuick[g_first] * seconds));
    return player + std::clamp(along, -most, most);
}

bool Aiming(void* entity) {
    if (!g_lock.entity || !g_lock.first || g_lock.entity != entity) return false;
    void* target = Locked(entity);
    if (!target) return false;
    if (g_lock.aimed != target) {
        g_lock.aimed = target;
        g_lock.known[0] = g_lock.known[1] = false;
        g_lock.adjust[0] = g_lock.adjust[1] = 0;
    }
    return true;
}

// 没锁定时，准心经过敌人会慢下来 / not locked: the crosshair slows down over an enemy
float Slowdown(void* entity, float yaw) {
    Enemy list[kMost];
    const int n = Enemies(entity, kReachFirst, list);
    float slow = 1;
    for (int i = 0; i < n; ++i) {
        float at, up;
        Direction(entity, list[i].entity, &at, &up);
        void* body = At<void*>(list[i].entity, kBody);
        const float wide = std::clamp(body ? At<float>(body, kWide) : 0.5f, 0.4f, 3.0f);
        const float size = std::atan2(wide, std::max(list[i].distance, 1.0f));
        const float x = std::remainder(at - yaw, 2 * kPi), y = up - g_aim.pitch;
        const float off = (std::sqrt(x * x + y * y) - size) / (size + 2 * kDegree);
        slow = std::min(slow, 0.5f + 0.5f * std::clamp(off, 0.0f, 1.0f));
    }
    return slow;
}

// 代替 0x4b7217 处对 0x4b7890 的调用：把角色转过 kWay 的角度。SudekiFix 的速度设置在这之前已经算过
// In place of the call of 0x4b7890 at 0x4b7217, which turns the character by the
// angle in kWay. The speed settings of SudekiFix have been applied before.
void(__stdcall* g_turn)(void* turning);
void __stdcall OnTurn(void* turning) {
    void* entity = At<void*>(turning, kOwner);
    const float seconds = g_aim.yaw_seconds;
    if (!g_aim.entity || entity != g_aim.entity || At<BYTE>(turning, kSkip) || !(seconds > 0)) return g_turn(turning);
    g_aim.yaw_seconds = 0;
    float* way = &At<float>(turning, kWay);
    float player = std::fabs(way[0]) + std::fabs(way[2]) > 0.01f ? std::atan2(way[0], way[2]) : 0;
    const float* facing = &At<float>(At<void*>(entity, kNode), kFacing);
    const float now = std::atan2(facing[0], facing[2]);
    g_aim.slow = 1;
    if (Aiming(entity)) {
        float yaw, pitch;
        Direction(entity, Locked(entity), &yaw, &pitch);
        if (g_lock.flicked) player = 0;
        if (!g_aim.stick) g_lock.mouse -= player;  // 向右是负的 / to the right is negative
        player = Follow(0, now, yaw, player, seconds);
    } else {
        if (g_aim.stick) g_aim.slow = Slowdown(entity, now);
        if (g_aim.slow == 1) return g_turn(turning);
        player *= g_aim.slow;
    }
    way[0] = std::sin(player), way[1] = 0, way[2] = std::cos(player);
    g_turn(turning);
}

constexpr unsigned kFirstCamera = 0x6db5dc;  // 战斗中的第一人称镜头 / the first-person camera in combat
CameraFn g_first_camera;
void __fastcall OnFirstCamera(void* self, void*, void* camera, void* data, float seconds) {
    const float step = std::min(g_aim.pitch_seconds, std::clamp(seconds, 0.0f, 0.1f));
    if (!camera || !data || !g_aim.entity || !(step > 0) || !InParty(g_aim.entity)) return g_first_camera(self, camera, data, seconds);
    g_aim.pitch_seconds = 0;
    float& pitch = At<float>(data, kPitch);
    if (Aiming(g_aim.entity)) {
        float yaw, goal;
        Direction(g_aim.entity, Locked(g_aim.entity), &yaw, &goal);
        const float low = At<float>(data, kPitchLow), high = At<float>(data, kPitchHigh);
        if (low < high) goal = std::clamp(goal, low, high);
        const float before = pitch += Follow(1, pitch, goal, 0, step);
        BYTE& automatic = *static_cast<BYTE*>(Va(0x7c2f2e));  // 游戏自己的上下自动瞄准 / the game's own vertical auto-aim
        const BYTE kept = automatic;
        automatic = 0;
        float& input = At<float>(camera, kInputPitch);
        const float pushed = input;
        if (g_lock.flicked) input = 0;
        g_first_camera(self, camera, data, seconds);
        input = pushed;  // 游戏只报告变化 / only changes are reported
        automatic = kept;
        g_lock.adjust[1] = std::clamp(g_lock.adjust[1] + pitch - before, -kAdjust, kAdjust);
    } else if (g_aim.stick && g_aim.slow < 1) {
        // 游戏把输入平方，两个方向又互相比较 / the game squares the input and compares the two directions
        float& x = At<float>(camera, kInputYaw);
        float& y = At<float>(camera, kInputPitch);
        const float kept[] = {x, y}, scale = std::sqrt(g_aim.slow);
        x *= scale, y *= scale;
        g_first_camera(self, camera, data, seconds);
        x = kept[0], y = kept[1];
    } else {
        g_first_camera(self, camera, data, seconds);
    }
    g_aim.pitch = pitch;
}

// ------------------------------------------------------------ 准星 / marker

// 世界坐标到屏幕，用画世界的那个镜头上次绘制时的矩阵
// From the world to the screen, with the matrices the world was last drawn with.
struct View { const float *view, *projection; };
bool WorldView(View* v) {
    void* scene = Object(0x808d58);
    void* world = scene ? At<void*>(scene, 0x40) : nullptr;
    void* camera = world ? At<void*>(world, 0x7c) : nullptr;
    if (!camera || At<BYTE>(camera, 0xe4)) return false;
    v->view = &At<float>(camera, 0x220);
    v->projection = &At<float>(camera, 0x1e0);
    return v->projection[0] > 0 && v->projection[5] > 0 && v->projection[11] == 1;
}
// x, y: 0..1；返回深度，在后面时为 0 / returns the depth, 0 behind the camera
float Project(const View& v, const float* p, float* x, float* y) {
    float e[3];
    for (int i = 0; i < 3; ++i) e[i] = p[0] * v.view[i] + p[1] * v.view[4 + i] + p[2] * v.view[8 + i] + v.view[12 + i];
    if (!(e[2] > 0.1f)) return 0;
    *x = 0.5f + 0.5f * (e[0] * v.projection[0] / e[2] + v.projection[8]);
    *y = 0.5f - 0.5f * (e[1] * v.projection[5] / e[2] + v.projection[9]);
    return e[2];
}

struct Shown {
    void* target;
    ULONGLONG since;
    bool logged;
} g_shown;

bool BuildMarker(marker::Shape& shape, float width, float height, ULONGLONG now) {
    void* target = g_marker && g_lock.entity && InParty(g_lock.entity) ? Locked(g_lock.entity) : nullptr;
    const ULONGLONG age = now - g_lock.seen;
    if (!target || age > 350) return g_shown.target = nullptr, false;  // 菜单、过场 / menus, scenes
    if (g_shown.target != target) g_shown.target = target, g_shown.since = now;
    View view;
    if (!WorldView(&view)) return false;
    const float* place = &At<float>(At<void*>(target, kNode), kPosition);
    const float at[3] = {place[0], place[1] + Middle(target), place[2]};
    float x, y;
    const float depth = Project(view, at, &x, &y);
    if (!(depth > 0) || x < -0.2f || x > 1.2f || y < -0.2f || y > 1.2f) return false;
    if (!g_shown.logged) {
        g_shown.logged = true;
        g_api->log("lock on: marker at %.2f %.2f, depth %.1f, screen %.0fx%.0f", x, y, depth, width, height);
    }
    void* body = At<void*>(target, kBody);
    const float wide = std::clamp(body ? At<float>(body, kWide) : 0.5f, 0.3f, 4.0f), tall = std::clamp(body ? At<float>(body, kTall) : 1.8f, 0.5f, 8.0f);
    const float per_metre = view.projection[5] * height * 0.5f / depth;
    const float unit = height / 1080;
    // 出现时从外面收拢，之后慢慢转动、轻微起伏 / closes in when it appears, then turns slowly and breathes a little
    const float time = (now - g_shown.since) / 1000.0f;
    const float come = std::clamp(1 - time / 0.22f, 0.0f, 1.0f), closing = come * come;
    float radius = std::clamp(std::max(wide, tall * 0.3f) * per_metre, 26 * unit, 105 * unit);
    const float size = std::clamp(radius * 0.7f, 28 * unit, 46 * unit);
    radius *= 1 + 1.3f * closing + 0.05f * std::sin(time * 5);
    const float angle = 45 * kDegree + time * 35 * kDegree - 80 * kDegree * closing;
    const float alpha = (1 - come * 0.8f) * std::clamp((350.0f - age) / 150, 0.0f, 1.0f);
    marker::Build(shape, x * width, y * height, radius, size, angle, alpha);
    return true;
}

void __cdecl OnFrame(IDirect3DDevice9* device, void*) {
    if (!device || !g_lock.entity || !g_marker) return void(g_shown.target = nullptr);
    IDirect3DSurface9* back = nullptr;
    D3DSURFACE_DESC screen = {};
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) return;
    back->GetDesc(&screen);
    back->Release();
    static marker::Shape shape;
    shape.count = 0;
    if (!BuildMarker(shape, static_cast<float>(screen.Width), static_cast<float>(screen.Height), GetTickCount64())) return;
    static IDirect3DDevice9* made_for;
    static IDirect3DTexture9* texture;  // 游戏一直用同一个设备 / the game keeps the same device
    if (made_for != device) made_for = device, texture = marker::Make(device);
    marker::Draw(device, texture, shape);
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
    // 第一人称和准星 / first person and the marker
    ok &= IsCall(0x4b7217, 0x4b7890);
    ok &= Is(0x4b7890, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf0}) & Is(0x4b7b8b, {0xc2, 0x04, 0});
    ok &= Is(0x4b78c5, {0x80, 0x7e, 0x4b, 0}) & Is(0x4b7921, {0x8d, 0x7e, 0x3c});
    ok &= Is(0x5a0436, {0x80, 0x3d}) & Expect(At<void*>(Va(0x5a0436), 2) == Va(0x7c2f2e), 0x5a0436);  // 上下自动瞄准 / vertical auto-aim
    ok &= Is(0x5a0521, {0xd9, 0x46, 0x68}) & Is(0x5a0c40, {0xd9, 0x40, 0x6c}) & Is(0x5a069b, {0xd8, 0x43, 0x54});
    ok &= Is(0x40a5e9, {0xa1}) & Expect(At<void*>(Va(0x40a5e9), 1) == Va(0x808d58), 0x40a5e9);        // 画世界的镜头 / the camera of the world
    ok &= Is(0x40a5ee, {0x8b, 0x48, 0x40, 0x8b, 0x41, 0x7c});
    ok &= Is(0x5d3d48, {0xd9, 0x9f, 0xe0, 0x01, 0, 0}) & Is(0x5d3de6, {0xd9, 0x98, 0x20, 0x02, 0, 0});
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

    struct Patch { void* at; BYTE bytes[6]; unsigned size; BYTE old[6]; } patches[14] = {};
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
    g_turn = reinterpret_cast<decltype(g_turn)>(Va(0x4b7890));
    patches[12].at = static_cast<BYTE*>(Va(0x4b7217)) + 1, patches[12].size = 4;
    At<int>(patches[12].bytes, 0) = reinterpret_cast<int>(&OnTurn) - reinterpret_cast<int>(Va(0x4b721c));
    patches[13].at = static_cast<void**>(Va(kFirstCamera)) + 3, patches[13].size = 4;
    g_first_camera = At<CameraFn>(patches[13].at, 0);
    At<int>(patches[13].bytes, 0) = reinterpret_cast<int>(&OnFirstCamera);
    for (Patch& p : patches) memcpy(p.old, p.at, p.size);
    for (int i = 0; i < 14; ++i) {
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
    o.info = zh ? L"战 斗 中 按 第 一 人 称 键（ 手 柄 LT） 锁 定 敌 人， 再 按 一 次 取 消。 第 一 人 称 的 角 色 也 可 以 按 住。"
                : L"In combat the first person button (LT) locks on to an enemy, and lets go when pressed again. In first person it can also be held.";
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

    o.key = "FirstPerson";
    o.name = zh ? L"第 一 人 称 锁 定" : L"Lock On in First Person";
    o.info = zh ? L"第 一 人 称 战 斗 中 锁 定 时， 视 角 跟 随 敌 人 的 速 度。 右 摇 杆 可 以 微 调， 用 力 左 右 推 切 换 目 标。"
                : L"How fast the view follows the enemy while locked on in first person. The right stick adjusts the aim; a hard push picks another target.";
    o.user = &g_first;
    g_api->add_option(g_api, &o);

    o.key = "Marker";
    o.name = zh ? L"锁 定 标 记" : L"Lock On Marker";
    o.info = zh ? L"在 锁 定 的 敌 人 身 上 显 示 红 色 标 记。" : L"Shows a red marker on the enemy that is locked on to.";
    o.max = o.default_value = 1;
    o.labels = kOnOff[zh];
    o.user = &g_marker;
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
    g_first = std::clamp(api->get_int(api, "FirstPerson", 2), 0, 3);
    g_marker = api->get_int(api, "Marker", 1) != 0;
    if (!Install()) {
        api->log("lock on: OFF, nothing changed. Another mod or version changed the code named above");
        return FALSE;
    }
    AddOptions();
    api->add_frame_callback(&OnFrame, nullptr);
    api->log("lock on 1.5: ready, %s, camera %d, first person %d, marker %d", g_enabled ? "on" : "off", g_follow, g_first, g_marker);
    return TRUE;
}
