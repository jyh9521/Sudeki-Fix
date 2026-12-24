// 技能瞄准 / Skill Aim
//
// 有些技能会在地上显示扇形、直线或圆形范围，等两秒让玩家选方向再放出（见
// docs/SKILLAIM.md）。原版只能用左摇杆边走边转。本插件把两件事分开：左摇杆
// 只移动，右摇杆只转动角色和技能范围；还可以改成按攻击键才放出。
// Some skills show a cone, a line or a circle on the ground and wait two
// seconds for a direction (see docs/SKILLAIM.md). In the original only the
// left stick aims, walking the character about. This plugin separates the
// two: the left stick only moves, the right stick only turns the character
// and the area. A skill can also wait for the attack button.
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
enum { kOriginal, kPoint, kHold };
constexpr int kTurnSpeed = 50;  // 默认的转向速度，百分比 / the default aiming speed in percent
int g_aim = kPoint, g_manual = 1, g_hint = 1, g_limit = 30, g_turn_speed = kTurnSpeed;
bool g_chinese;

template <typename T>
T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }
void* Va(unsigned va) { return g_api->game_address(va - 0x400000); }

// CGamePadControlComponent
enum { kListener = 0x2c, kStickX = 0x50, kStickY = 0x68, kMode = 0x80, kControls = 0x1d0, kTimeLeft = 0x1d8, kPadEntity = 0x248 };
enum { kActionStickX = 0x29, kActionStickY = 0x28, kEventPressed = 8, kEventValue = 0xc };
enum { kActionWeak = 0x2c, kActionSweep = 0x2e };  // 轻、重、横扫 / weak, strong, sweep
// 角色 / character
enum { kOwner = 0x10, kName = 0x38, kNode = 0x44, kTurning = 0x8c, kArbiter = 0x90, kTargeter = 0xac, kSkill = 0xd8 };
enum { kFacing = 0x50, kTargetDirection = 0x48 };
// 镜头的输入 / the camera's input
enum { kYaw = 0x64, kZoom = 0x68, kPitch = 0x6c };

constexpr float kDeadZone = 0.24f;  // 与游戏相同 / the game's own
constexpr float kPi = 3.14159265f;
constexpr float kPointSpeed = 540 * kPi / 180, kHoldSpeed = 270 * kPi / 180;  // 每秒，乘以转向速度 / per second, times the turning speed

void* g_face;       // 0x4b6e50: edi = turning, eax = direction, stack: 1 at once; ret 4
void* g_set_speed;  // 0x4db070: ecx = arbiter, stack: speed, 1.0; ret 8
void* g_shape;      // 0x4289d0: esi = x, edi = y
void* g_displace;   // 0x4c3500: ecx = movement, stack: vector; ret 4
void(__stdcall* g_to_world)(void* pad, float* out, const float* in);  // 0x4291a0
void(__thiscall* g_update)(void*, void*);                            // 0x427cf0
void(__thiscall* g_event)(void*, void*);                             // 0x4277b0

// 正在等待方向的技能 / the skill that waits for a direction
struct Wait {
    void* entity;      // null: none
    float full;        // 原版的等待时间 / the original waiting time
    float waited;
    bool pad;          // 用过摇杆 / a stick was used
    bool turned, moved;
    bool released;
    float way[3];      // 移动方向 / where the character walks
    ULONGLONG seen;
    // 只写日志用 / for the log only
    float most_left, most_right, angle;
    bool controller, first_person, held, area;
} g_wait;
bool g_separate;       // 本帧左摇杆不转向 / the left stick does not turn in this update
float g_left[2];
bool g_hold_camera;
bool g_attack;         // 刚按下攻击键 / an attack button went down

// 会显示范围并等待的技能，按脚本名里的编号（见 docs/SKILLAIM.md）。影子世界的 Kazel、
// Alexine、Nico 的技能脚本只是转到 Tal、Ailish、Buki 的同号脚本，所以完全相同。包括圆形的
// （Ailish 0、4，Tal 5：朝向无所谓，但要走到合适的位置）和先用直线选中一个敌人的（Elco 5，Tal 4）
// The skills that show an area and wait, by the number in the script's name
// (docs/SKILLAIM.md). Among them are the circles (Ailish 0 and 4, Tal 5: the
// facing does not matter, but the place does) and those whose line marks one
// enemy first (Elco 5, Tal 4). The skills of Kazel, Alexine and Nico in the
// shadow world only call the script of Tal, Ailish and Buki with the same number.
constexpr unsigned kAilish = 1u << 0 | 1u << 1 | 1u << 4, kBuki = 1u << 1 | 1u << 2;
constexpr unsigned kElco = 1u << 0 | 1u << 1 | 1u << 2 | 1u << 5, kTal = 1u << 2 | 1u << 3 | 1u << 4 | 1u << 5;
struct { const char* character; unsigned skills; } const kAimed[] = {
    {"PC_Ailish", kAilish}, {"PC_Alexine", kAilish}, {"PC_Buki", kBuki}, {"PC_Nico", kBuki},
    {"PC_Elco", kElco}, {"PC_Tal", kTal}, {"PC_Kazel", kTal},
};

bool AimedSkill(void* entity) {
    void* skill = At<void*>(entity, kSkill);
    if (!skill || !At<BYTE>(skill, 0x6c)) return false;  // 正在使用 / in use
    const int index = At<int>(skill, 0x70);
    if (index < 0 || index >= 12) return false;
    void* info = At<void*>(skill, 0x3c + index * 4);
    void* name = At<void*>(entity, kName);
    const char* character = name ? At<const char*>(name, 4) : nullptr;
    if (!info || !character) return false;
    const unsigned number = At<unsigned>(info, 0xc);
    for (const auto& a : kAimed) {
        if (!_stricmp(character, a.character)) return number < 32 && (a.skills >> number & 1);
    }
    return false;
}

bool Waiting(void* pad) {
    if (!pad || !(At<float>(pad, kTimeLeft) > 0) || At<int>(pad, kMode) != 1) return false;
    void* entity = At<void*>(pad, kPadEntity);
    return entity && At<void*>(entity, kArbiter) && AimedSkill(entity);
}

// 第一人称和横移时右摇杆本来就转动角色 / in first person and while strafing the right stick turns the character already
bool ThirdPerson(void* entity) {
    void* view = *static_cast<void**>(Va(0x808da8));
    return view && !(At<BYTE>(view, 0xa0) & 1) && !(At<unsigned>(At<void*>(entity, kArbiter), 0x50) & 0x400000);
}

// SudekiFix 选好的那个手柄 / the controller SudekiFix has chosen
bool Sticks(float* left, float* right) {
    XINPUT_STATE s = {};
    const auto get = *static_cast<DWORD(WINAPI**)(DWORD, XINPUT_STATE*)>(Va(0x69a268));
    const bool connected = get(0, &s) == ERROR_SUCCESS;
    if (!connected) s = {};
    left[0] = s.Gamepad.sThumbLX / 32768.0f, left[1] = s.Gamepad.sThumbLY / 32768.0f;
    right[0] = s.Gamepad.sThumbRX / 32768.0f, right[1] = s.Gamepad.sThumbRY / 32768.0f;
    return connected;
}
float Push(const float* stick) { return std::max(std::fabs(stick[0]), std::fabs(stick[1])); }
bool Pushed(const float* stick) { return Push(stick) > kDeadZone; }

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

void SetSpeed(void* arbiter, float speed) {
    void* fn = g_set_speed;
    __asm {
        push 0x3f800000
        push speed
        mov ecx, arbiter
        call fn
    }
}

// 从上往下看顺时针为正 / clockwise from above when above 0
void Turn(void* entity, float angle) {
    void* turning = At<void*>(entity, kTurning);
    float* facing = &At<float>(At<void*>(entity, kNode), kFacing);
    const float c = std::cos(angle), s = std::sin(angle);
    const float length = std::sqrt(facing[0] * facing[0] + facing[2] * facing[2]);
    const float wanted[3] = {(facing[0] * c - facing[2] * s) / length, 0, (facing[2] * c + facing[0] * s) / length};
    void* fn = g_face;
    __asm {
        push edi
        push 1
        mov edi, turning
        lea eax, wanted
        call fn
        pop edi
    }
    if (void* targeter = At<void*>(entity, kTargeter)) std::copy(facing, facing + 3, &At<float>(targeter, kTargetDirection));
}

void Aim(void* pad, void* entity, const float* right, float seconds) {
    void* node = At<void*>(entity, kNode);
    if (!Pushed(right) || !node || !At<void*>(entity, kTurning)) return;
    const float* f = &At<float>(node, kFacing);
    if (!(f[0] * f[0] + f[2] * f[2] > 1e-4f)) return;
    float angle;
    const float speed = g_turn_speed / 100.0f;
    if (g_aim == kPoint) {
        float way[3];
        if (ToWorld(pad, right[0], right[1], way) <= 0) return;
        angle = std::atan2(way[2] * f[0] - way[0] * f[2], way[0] * f[0] + way[2] * f[2]);
        angle = std::clamp(angle, -kPointSpeed * speed * seconds, kPointSpeed * speed * seconds);
    } else {
        const float push = std::min((std::fabs(right[0]) - kDeadZone) / (1 - kDeadZone), 1.0f);
        if (push <= 0) return;
        angle = kHoldSpeed * speed * push * (1 + push) / 2 * seconds;  // 轻推更细 / finer when pushed a little
        if (right[0] < 0) angle = -angle;
    }
    g_wait.turned = true;
    g_wait.angle += std::fabs(angle);
    Turn(entity, angle);
}

// 玩家的摇杆和按键都经过这里（0x4277b0）/ the player's sticks and buttons come through here
void __fastcall OnEvent(void* listener, void*, void* event) {
    void* pad = static_cast<BYTE*>(listener) - kListener;
    const int action = At<int>(event, 0);
    // 选方向期间游戏自己不理会按键（+0x1d0 位 1 清零）/ the game itself ignores the buttons meanwhile (+0x1d0, bit 1 is off)
    if (action >= kActionWeak && action <= kActionSweep && At<int>(event, kEventPressed)) g_attack = true;
    if (!g_separate || (action != kActionStickX && action != kActionStickY) ||
        event == &At<BYTE>(pad, kStickX) || event == &At<BYTE>(pad, kStickY)) return g_event(listener, event);
    // 记下新的值，但让游戏以为左摇杆没动 / keeps the new value, the game sees the left stick at rest
    BYTE copy[0x18];
    memcpy(copy, event, sizeof(copy));
    g_left[action == kActionStickX ? 0 : 1] = At<float>(copy, kEventValue);
    At<float>(copy, kEventValue) = 0;
    g_event(listener, copy);
}

// 地面上的范围特效。模型动画只播一次（75 或 85 帧，每秒 24 帧），播完特效就被删除
// （0x5319b0），原版两秒就放出，等不到那时候。等待更久时让动画停在中段；不再等待就
// 接着播，由脚本或游戏照常收掉。
// The area shown on the ground. Its animation plays once (75 or 85 frames, 24 a
// second) and then the effect is removed (0x5319b0); the original never waits that
// long. A longer wait holds the animation in its middle. After the wait it goes on,
// and the script or the game removes the effect as always.
enum { kEffects = 0x10, kEffectCount = 0x80, kEffectHandle = 0x3e1, kEffectModel = 0x280 };
constexpr float kHoldArea = 0.6f;  // 淡出在最后一成多 / the fade is in the last eighth
struct { void* entity; void* caster; unsigned handle; } g_area;
bool g_marks;        // 标记的地址核对过 / the mark's addresses are as expected
void* g_play_area;  // 0x430810: eax = kind, ecx, stack: caster; ret 4

void __cdecl OnArea(void** caster, unsigned handle) {
    void* effects = *static_cast<void**>(Va(0x808d48));
    g_area = {};
    if (!caster || !effects || handle >= kEffectCount) return;
    g_area.entity = At<void*>(effects, kEffects + handle * 8);
    g_area.caster = *caster;
    g_area.handle = handle;
}

__declspec(naked) void AreaStub() {
    __asm {
        push dword ptr [esp + 4]
        call g_play_area
        push eax
        push eax
        push dword ptr [esp + 12]
        call OnArea
        add esp, 8
        pop eax
        ret 4
    }
}

// 特效的动画对象；播放时间和总长（帧） / the animation of an effect, its time and its length in frames
struct Clip { void* object; BYTE* track; float length; };
bool FindClip(void* effect, Clip* out) {
    void* object = At<void*>(effect, kEffectModel);
    if (object) object = At<void*>(object, 0x44);
    if (object) object = At<void*>(object, 0xb4);
    if (object) object = At<void*>(object, 0x10);
    if (!object || At<void*>(object, 0) != Va(0x6df8ec) || !At<void*>(object, 0x98)) return false;  // cAnimObjectRenderer
    BYTE* track = At<BYTE*>(At<void*>(object, 0x98), 0);
    BYTE* clips = At<BYTE*>(At<void*>(object, 8), 0x20);
    if (!track || !clips) return false;
    *out = {object, track, At<float>(At<void*>(clips, At<WORD>(track, 0) * 0x1c), 4)};
    return out->length > 0;
}
void SetTime(const Clip& clip, float time) {
    static_cast<void(__thiscall***)(void*, int, int, float, int)>(clip.object)[0][0x10c / 4](clip.object, 0, 0, time, 0);
}

// 直线选中的敌人身上的标记（编号在 0x73d38c，-1 表示没有）只有 50 帧，约 2.1 秒。它每 30 帧
// 闪一轮，等待更久时退回一轮接着闪；不然标记消失后编号还留着，游戏会收掉别的特效。
// The mark on the enemy the line has found (its handle is at 0x73d38c, -1: none)
// lasts 50 frames, 2.1 s. It pulses every 30 frames, so a longer wait goes back by
// one pulse. Otherwise the mark would vanish and leave its handle behind, with
// which the game would remove another effect.
void HoldMark() {
    void* effects = *static_cast<void**>(Va(0x808d48));
    const unsigned handle = *static_cast<unsigned*>(Va(0x73d38c));
    if (!g_marks || !*static_cast<BYTE*>(Va(0x7c2fcd)) || !effects || handle >= kEffectCount) return;
    void* effect = At<void*>(effects, kEffects + handle * 8);
    Clip clip;
    if (!effect || At<BYTE>(effect, kEffectHandle) != handle || !FindClip(effect, &clip) || !(At<WORD>(clip.track, 2) & 1)) return;
    const float time = At<float>(clip.track, 8);
    if (time > clip.length * 0.8f) SetTime(clip, time - clip.length * 0.6f);
}

void HoldArea(void* caster) {
    void* effects = *static_cast<void**>(Va(0x808d48));
    if (!g_area.entity || g_area.caster != caster || !effects) return;
    // 已经收掉，位置可能给了别的特效 / removed, its place may belong to another effect
    if (At<void*>(effects, kEffects + g_area.handle * 8) != g_area.entity || At<BYTE>(g_area.entity, kEffectHandle) != g_area.handle) {
        g_area = {};
        return;
    }
    Clip clip;
    if (!FindClip(g_area.entity, &clip)) return;
    g_wait.area = true;
    if (At<float>(clip.track, 8) > clip.length * kHoldArea) SetTime(clip, clip.length * kHoldArea);
}

const char* Character(void* entity) {
    void* name = entity ? At<void*>(entity, kName) : nullptr;
    const char* text = name ? At<const char*>(name, 4) : nullptr;
    return text ? text : "?";
}

// 每次选方向只写开始和结束两行 / two lines for each skill, at its start and its end
void LogStart(void* entity, float seconds) {
    void* skill = At<void*>(entity, kSkill);
    void* info = At<void*>(skill, 0x3c + At<int>(skill, 0x70) * 4);
    g_api->log("skill aim: %s skill %u waits for a direction, %.1f s in the original (right stick %d, speed %d%%, release by button %d)",
               Character(entity), At<unsigned>(info, 0xc), seconds, g_aim, g_turn_speed, g_manual);
}
void LogEnd(void* pad) {
    if (!g_wait.entity) return;
    const char* how = g_wait.released ? "attack button" : g_wait.held && g_wait.waited >= g_limit ? "time limit" :
                      At<float>(pad, kTimeLeft) > 0 ? "left the skill" : "ended by the game";
    g_api->log("skill aim: over after %.1f s, %s; controller %s, left stick up to %.2f, right stick up to %.2f, turned %.0f degrees%s%s%s",
               g_wait.waited, how, g_wait.controller ? "read" : "not read", g_wait.most_left, g_wait.most_right, g_wait.angle * 180 / kPi,
               g_wait.moved ? ", moved" : "", g_wait.first_person ? ", first person or strafing" : "",
               g_wait.held && !g_wait.area ? ", target area not found" : "");
    g_wait.entity = nullptr;
}
// 倒计时在走，但不归本模组管 / the timer runs, but not for a skill with a target area
void LogOther(void* pad) {
    static bool other;
    const bool now = pad && At<float>(pad, kTimeLeft) > 0;
    if (now && !other) {
        void* entity = At<void*>(pad, kPadEntity);
        void* skill = entity ? At<void*>(entity, kSkill) : nullptr;
        g_api->log("skill aim: a skill without a target area, left alone: %s, mode %d, in use %d, slot %d", Character(entity),
                   At<int>(pad, kMode), skill ? At<BYTE>(skill, 0x6c) : -1, skill ? At<int>(skill, 0x70) : -1);
    }
    other = now;
}

void __fastcall OnUpdate(void* pad, void*, void* state) {
    if (!(g_aim || g_manual) || !Waiting(pad)) {
        LogEnd(pad);
        if (g_aim || g_manual) LogOther(pad);
        return g_update(pad, state);
    }
    void* entity = At<void*>(pad, kPadEntity);
    float& left_time = At<float>(pad, kTimeLeft);
    const float seconds = std::clamp(At<float>(state, 0xc), 0.0f, 0.1f);
    if (g_wait.entity != entity) {
        LogEnd(pad);
        LogStart(entity, left_time);
        g_wait = {};
        g_wait.entity = entity;
        g_wait.full = left_time;
        g_attack = false;
    }
    g_wait.waited += seconds;
    g_wait.seen = GetTickCount64();

    if (g_manual && !g_wait.released) {
        if (g_attack && g_wait.waited > 0.2f) {  // 不是选技能的那一下 / not the press that picked the skill
            g_wait.released = true;
            left_time = 1e-5f;  // 由游戏自己结束等待 / the game itself ends the wait
        } else if (g_wait.waited < g_limit) {
            left_time = g_wait.full + At<float>(state, 0xc);
            g_wait.held = true;
        }
        if (!g_wait.released) HoldArea(entity), HoldMark();
    }

    g_attack = false;

    float left[2], right[2];
    g_wait.controller |= Sticks(left, right);
    g_wait.most_left = std::max(g_wait.most_left, Push(left)), g_wait.most_right = std::max(g_wait.most_right, Push(right));
    const bool third = g_aim && ThirdPerson(entity) && (At<BYTE>(pad, kControls) & 1);  // 位 0：允许移动 / bit 0: may walk
    g_wait.first_person |= !ThirdPerson(entity);
    if (third) {
        g_wait.pad |= Pushed(left) || Pushed(right);
    }
    if (!third || !g_wait.pad) {  // 键盘移动与原版相同 / the keyboard moves as in the original
        g_wait.moved = g_wait.turned = false;
        return g_update(pad, state);
    }
    float* values[] = {&At<float>(pad, kStickX + kEventValue), &At<float>(pad, kStickY + kEventValue)};
    for (int i = 0; i < 2; ++i) g_left[i] = *values[i], *values[i] = 0;
    g_separate = true;
    g_update(pad, state);
    g_separate = false;
    for (int i = 0; i < 2; ++i) *values[i] = g_left[i];
    if (At<void*>(pad, kPadEntity) != entity || At<int>(pad, kMode) != 1 || !At<void*>(entity, kArbiter)) return;

    if (Pushed(right)) g_hold_camera = true;
    Aim(pad, entity, right, seconds);
    void* arbiter = At<void*>(entity, kArbiter);
    float way[3], speed = 0;
    if (std::max(std::fabs(g_left[0]), std::fabs(g_left[1])) > 0.001f && !(At<BYTE>(arbiter, 0x60) & 1)) speed = ToWorld(pad, g_left[0], g_left[1], way);
    if (speed > 0) {
        std::copy(way, way + 3, g_wait.way);
        g_wait.moved = true;
    }
    SetSpeed(arbiter, speed);
}

// 走路动画每帧的位移（0x4c3816），原版总是朝角色面向的方向
// The way the walking animation moves the character in a frame; in the original always where it faces.
void __cdecl OnDisplace(void* movement, float* v) {
    if (!g_wait.entity || At<void*>(movement, kOwner) != g_wait.entity || !(g_wait.moved || g_wait.turned) ||
        !Waiting(*static_cast<void**>(Va(0x808da4)))) return;
    const float* f = &At<float>(At<void*>(g_wait.entity, kNode), kFacing);
    const float length = g_wait.moved && v[0] * f[0] + v[2] * f[2] > 0 ? std::sqrt(v[0] * v[0] + v[2] * v[2]) : 0;
    v[0] = g_wait.way[0] * length;
    v[2] = g_wait.way[2] * length;
}

__declspec(naked) void DisplaceStub() {
    __asm {
        push ecx
        push dword ptr [esp + 8]
        push ecx
        call OnDisplace
        add esp, 8
        pop ecx
        jmp g_displace
    }
}

// 用右摇杆瞄准时镜头不动，直到摇杆回中 / the camera rests while the right stick aims, until it is let go
const unsigned kCameras[] = {0x6d9854, 0x6d98e4, 0x6d9984, 0x6d9d44};
using CameraFn = void(__thiscall*)(void*, void*, void*, float);
CameraFn g_camera[4];
void __fastcall OnCamera(void* self, void*, void* camera, void* data, float seconds) {
    CameraFn update = g_camera[0];
    for (int i = 0; i < 4; ++i) {
        if (At<void*>(self, 0) == Va(kCameras[i])) update = g_camera[i];
    }
    if (g_hold_camera) {
        float left[2], right[2];
        Sticks(left, right);
        g_hold_camera = Pushed(right);
    }
    if (!g_hold_camera || !camera) return update(self, camera, data, seconds);
    float* input[] = {&At<float>(camera, kYaw), &At<float>(camera, kZoom), &At<float>(camera, kPitch)};
    float kept[3];
    for (int i = 0; i < 3; ++i) kept[i] = *input[i], *input[i] = 0;
    update(self, camera, data, seconds);
    for (int i = 0; i < 3; ++i) *input[i] = kept[i];  // 游戏只报告变化 / only changes are reported
}

void __cdecl OnFrame(IDirect3DDevice9* device, void*) {
    static bool shown;
    const bool show = g_hint && g_manual && g_wait.entity && !g_wait.released && GetTickCount64() - g_wait.seen < 200;
    if (!show && !shown) return;
    shown = show;
    SudekiFixTextStyle style = {sizeof(style)};
    style.size = 1 / 30.0f;
    style.top = 0.14f;
    style.width = 0.8f;
    style.alpha = 230;
    g_api->draw_text(g_api, 0, device, !show ? nullptr : g_chinese ? L"按攻击键释放技能" : L"Press attack to use the skill", &style);
}

// 核对不符时写明地址，便于看出是哪个模组或版本冲突 / names the address, so that a conflict can be told from the log
bool Expect(bool ok, unsigned at) {
    if (ok) return true;
    const BYTE* p = static_cast<BYTE*>(Va(at));
    g_api->log("skill aim: unexpected game code at %08X: %02X %02X %02X %02X %02X %02X", at, p[0], p[1], p[2], p[3], p[4], p[5]);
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
    void* const update_slot = Va(0x6c9f60);
    void* const event_slot = Va(0x6c9f84);
    // 只核对用到的代码。0x42891f（攻击输入）归连招辅助改，不要在这里核对
    // Only code that is used here. 0x42891f (attack input) is changed by Combo Assist and must not be checked.
    bool ok = Expect(At<void*>(update_slot, 0) == Va(0x427cf0), 0x6c9f60);  // SudekiFix 0.14.0, 0.14.1
    ok &= Expect(At<void*>(event_slot, 0) == Va(0x4277b0), 0x6c9f84);
    ok &= IsCall(0x4c3816, 0x4c3500);
    ok &= IsCall(0x4e1a98, 0x4c3650);
    ok &= IsCall(0x428c1f, 0x4289d0);
    ok &= IsCall(0x428c60, 0x4291a0);
    ok &= IsCall(0x428bc2, 0x4db070);
    ok &= IsCall(0x428031, 0x4b6e50);
    ok &= Is(0x427f8b, {0xd8, 0x93, 0xd8, 0x01, 0, 0});              // 剩余时间 / time left
    ok &= Is(0x42800a, {0x8b, 0xba, 0x8c, 0, 0, 0});                 // 转向 / turning
    ok &= Is(0x428114, {0x8b, 0x17, 0x8b, 0x12, 0x8d, 0x43, 0x50});  // 左摇杆 / left stick
    ok &= Is(0x428124, {0x8d, 0x4b, 0x68});
    ok &= Is(0x4b6e50, {0x83, 0xec, 0x1c, 0x80, 0x7f, 0x4a, 0x06, 0x56});
    ok &= Is(0x4b6efd, {0x80, 0x7c, 0x24, 0x24, 0});
    ok &= Is(0x42906d, {0x8b, 0x83, 0xac, 0, 0, 0});                 // 目标方向 / target direction
    ok &= Is(0x429097, {0x89, 0x48, 0x48});
    ok &= Is(0x4278d9, {0x8b, 0x8f, 0xa4, 0x01, 0, 0});              // 按键 / buttons
    ok &= Is(0x4279ff, {0x8d, 0x48, 0xd4});
    ok &= Is(0x427a19, {0x8d, 0x77, 0x60});
    ok &= Is(0x5c6dd0, {0xff, 0x15});                                // XInputGetState
    ok &= Expect(At<void*>(Va(0x5c6dd0), 2) == Va(0x69a268), 0x5c6dd0);
    if (!ok) return false;

    g_face = Va(0x4b6e50);
    g_set_speed = Va(0x4db070);
    g_shape = Va(0x4289d0);
    g_displace = Va(0x4c3500);
    g_to_world = reinterpret_cast<decltype(g_to_world)>(Va(0x4291a0));
    g_update = reinterpret_cast<decltype(g_update)>(Va(0x427cf0));
    g_event = reinterpret_cast<decltype(g_event)>(Va(0x4277b0));

    struct { void* at; int value, old; } patches[7] = {
        {update_slot, reinterpret_cast<int>(&OnUpdate)},
        {event_slot, reinterpret_cast<int>(&OnEvent)},
        {static_cast<BYTE*>(Va(0x4c3816)) + 1, reinterpret_cast<int>(&DisplaceStub) - reinterpret_cast<int>(Va(0x4c381b))},
    };
    for (int i = 0; i < 4; ++i) {  // SudekiFix 可能已经接在前面 / SudekiFix may be there already
        void* slot = static_cast<void**>(Va(kCameras[i])) + 3;
        g_camera[i] = At<CameraFn>(slot, 0);
        patches[3 + i] = {slot, reinterpret_cast<int>(&OnCamera)};
    }
    for (auto& p : patches) p.old = At<int>(p.at, 0);
    for (int i = 0; i < 7; ++i) {
        if (g_api->write_memory(patches[i].at, &patches[i].value, 4)) continue;
        while (i--) g_api->write_memory(patches[i].at, &patches[i].old, 4);
        return false;
    }
    return true;
}

// 单独安装：这里不符只影响范围显示的时间 / on its own: a conflict here only affects how long the area is shown
void InstallArea() {
    const unsigned calls[] = {0x4308ad, 0x4308d0, 0x4308f0, 0x430910};  // 直线、扇形、轨道、圆形 / line, cone, rail, circle
    bool ok = Is(0x4308a0, {0x8b, 0x44, 0x24, 0x04, 0x8b, 0x0d});
    for (unsigned at : calls) ok &= IsCall(at, 0x430810);
    ok &= Is(0x531a71, {0x8b, 0x83, 0x78, 0x02, 0, 0, 0x8b, 0x40, 0x44});      // 模型 / the model
    ok &= Is(0x531aae, {0xa8, 0x01, 0x74, 0x26, 0xa8, 0x40});                  // 播完 / at the end
    ok &= Is(0x419396, {0x8b, 0x44, 0xfe, 0x10});                              // 特效表 / the effects
    ok &= Is(0x4193ae + 5, {0x80, 0xa5, 0xe0, 0x03, 0, 0, 0xfe});
    ok &= Is(0x621e05, {0x8b, 0x47, 0x08, 0x8b, 0x40, 0x20, 0x8b, 0x14, 0x90, 0xd9, 0x42, 0x04});  // 长度 / length
    ok &= Expect(At<void*>(Va(0x6df8ec), 0x10c) == Va(0x623180), 0x6df9f8);
    g_play_area = Va(0x430810);
    // 选中敌人的标记 / the mark on the enemy
    g_marks = ok && Is(0x4b826c, {0x80, 0x3d}) && Expect(At<void*>(Va(0x4b826c), 2) == Va(0x7c2fcd), 0x4b826c) &&
              Is(0x4b85a1, {0xa3}) && Expect(At<void*>(Va(0x4b85a1), 1) == Va(0x73d38c), 0x4b85a1);
    for (unsigned at : calls) {
        if (!ok) break;
        const int to = reinterpret_cast<int>(&AreaStub) - reinterpret_cast<int>(Va(at + 5));
        ok = g_api->write_memory(static_cast<BYTE*>(Va(at)) + 1, &to, 4);  // 少改一处也无害 / harmless if one is missing
    }
    if (!ok) g_api->log("skill aim: the target area will vanish after about 3 seconds of waiting");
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
    const bool zh = g_chinese;
    static const wchar_t* const kAims[2][3] = {{L"Original", L"Point", L"Hold Left/Right"}, {L"原 版", L"指 向", L"左 右 旋 转"}};
    static const wchar_t* const kManual[2][2] = {{L"Automatic", L"Attack Button"}, {L"自 动", L"按 攻 击 键"}};
    SudekiFixOption o = {sizeof(o)};
    o.key = "RightStick";
    o.name = zh ? L"右 摇 杆 选 技 能 方 向" : L"Aim Skills With Right Stick";
    o.info = zh ? L"选 方 向 时 左 摇 杆 只 移 动， 右 摇 杆 转 动 技 能 范 围。 指 向： 推 向 哪 边 就 朝 哪 边。"
                : L"While a skill waits, the left stick only moves and the right stick turns the target area.";
    o.max = 2;
    o.step = 1;
    o.default_value = kPoint;
    o.labels = kAims[zh];
    o.changed = &OnOption;
    o.user = &g_aim;
    g_api->add_option(g_api, &o);

    o.key = "TurnSpeed";
    o.name = zh ? L"技 能 转 向 速 度" : L"Skill Aiming Speed";
    o.info = zh ? L"右 摇 杆 转 动 技 能 范 围 的 速 度， 指 向 和 左 右 旋 转 都 有 效。 调 低 更 容 易 对 准。"
                : L"How fast the right stick turns the target area, in both ways of aiming. Lower is more precise.";
    o.min = o.step = 10;
    o.max = 200;
    o.default_value = kTurnSpeed;
    o.labels = nullptr;
    o.user = &g_turn_speed;
    g_api->add_option(g_api, &o);

    o.key = "ManualRelease";
    o.name = zh ? L"技 能 释 放 方 式" : L"Skill Release";
    o.info = zh ? L"选 好 方 向 后 按 攻 击 键 释 放， 或 者 像 原 版 一 样 自 动 释 放。"
                : L"Skills with a target area wait for the attack button, or go off by themselves as in the original.";
    o.min = 0;
    o.max = o.step = o.default_value = 1;
    o.labels = kManual[zh];
    o.user = &g_manual;
    g_api->add_option(g_api, &o);
}

}  // namespace

extern "C" __declspec(dllexport) BOOL __cdecl SudekiFixModInit(const SudekiFixApi* api) {
    if (api->api_version != SUDEKIFIX_API_VERSION || !SUDEKIFIX_HAS(api, set_int)) {
        api->log("skill aim: SudekiFix 0.10.1 or later is needed");
        return FALSE;
    }
    g_api = api;
    g_aim = std::clamp(api->get_int(api, "RightStick", kPoint), 0, 2);
    g_manual = api->get_int(api, "ManualRelease", 1) != 0;
    g_limit = std::clamp(api->get_int(api, "WaitLimit", 30), 2, 600);
    g_hint = api->get_int(api, "Hint", 1) != 0;
    g_turn_speed = std::clamp(api->get_int(api, "TurnSpeed", kTurnSpeed), 10, 200);
    if (!Install()) {
        api->log("skill aim: OFF, nothing changed. Another mod or SudekiFix 0.14.0/0.14.1 changed the code named above");
        return FALSE;
    }
    InstallArea();
    g_chinese = Chinese();
    AddOptions();
    api->add_frame_callback(&OnFrame, nullptr);
    api->log("skill aim 1.6: ready, right stick %d, speed %d%%, release by button %d, at most %d s", g_aim, g_turn_speed, g_manual, g_limit);
    return TRUE;
}
