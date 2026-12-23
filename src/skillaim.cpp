// Aiming skills with the right stick.
//
// Some skills show a cone, a line or a circle on the ground for a while, and
// the left stick walks and turns the character until the skill is let loose.
// Here the right stick, held to the left or right, keeps turning the
// character on the spot meanwhile. The game's own update of the controls is
// run as if the left stick was let go, so the character stands still; then it
// is turned with the game's own routine, in the way the game itself turns it
// while it strafes.
//
// Only an entry of the class's virtual table is replaced, no game code.
#include "skillaim.hpp"

#include <algorithm>
#include <cmath>

#include "game.hpp"
#include "padicons.hpp"

namespace sfx {
namespace {

template <typename T>
T& At(void* object, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(object) + offset); }
template <typename T>
T& Global(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }

constexpr float kTouched = 0.24f;  // the game's dead zone, for each axis
constexpr float kTurnSpeed = 270 * 3.14159265f / 180;  // per second, fully pushed; aiming lasts about two seconds

// The skills whose scripts wait for a direction, by the number in the
// script's name. The others also run that timer, but have nothing to aim.
struct Aimed {
    const char* character;
    unsigned skills;  // one bit per number
};
constexpr Aimed kAimed[] = {
    {"PC_Ailish", 1u << 0 | 1u << 1 | 1u << 4},
    {"PC_Buki", 1u << 1 | 1u << 2},
    {"PC_Elco", 1u << 0 | 1u << 1 | 1u << 2},
    {"PC_Tal", 1u << 2 | 1u << 3 | 1u << 5},
};

// The last left stick value of one axis, as the game keeps and repeats it.
struct StickEvent {
    int action;
    uint32_t unused;
    int pressed;
    float value;
    uint32_t unused2;
    short player;
    short unused3;
};
static_assert(sizeof(StickEvent) == 0x18 && offsetof(StickEvent, value) == 0xc && offsetof(StickEvent, player) == 0x14, "must match the game's event");

bool g_ready;
bool g_held;

bool AimedSkill(void* entity) {
    void* skill = At<void*>(entity, game::kEntitySkill);
    if (!skill || !At<BYTE>(skill, game::kSkillActive)) return false;
    const int index = At<int>(skill, game::kSkillIndex);
    if (index < 0 || index >= game::kSkillSlots) return false;
    void* info = At<void*>(skill, game::kSkillInfo + index * 4);
    void* name = At<void*>(entity, game::kEntityName);
    const char* character = name ? At<const char*>(name, 4) : nullptr;
    if (!info || !character) return false;
    const unsigned number = At<unsigned>(info, game::kSkillInfoNumber);
    for (const Aimed& a : kAimed) {
        if (!_stricmp(character, a.character)) return number < 32 && (a.skills >> number & 1);
    }
    return false;
}

bool Aiming(void* pad) {
    if (!pad || !(At<float>(pad, game::kPadTargetTime) > 0) || At<int>(pad, game::kPadMode) != 1) return false;
    void* camera_state = Global<void*>(game::kFirstPerson);
    if (!camera_state || (At<BYTE>(camera_state, 0xa0) & 1)) return false;  // there the right stick turns the character already
    void* entity = At<void*>(pad, game::kPadEntity);
    void* arbiter = entity ? At<void*>(entity, game::kEntityArbiter) : nullptr;
    if (!arbiter || (At<uint32_t>(arbiter, 0x50) & game::kArbiterStrafes)) return false;  // and there
    return AimedSkill(entity);
}

// Turns the character by an angle, clockwise from above when it is above 0.
void Turn(void* entity, float angle) {
    void* turning = At<void*>(entity, game::kEntityTurning);
    void* node = At<void*>(entity, game::kEntityNode);
    void* targeter = At<void*>(entity, game::kEntityTargeter);
    if (!turning || !node) return;
    const float* facing = &At<float>(node, game::kNodeFacing);
    const float length = std::sqrt(facing[0] * facing[0] + facing[2] * facing[2]);
    if (length < 0.01f) return;
    const float c = std::cos(angle) / length, s = std::sin(angle) / length;
    // The game's world is right-handed: facing -z, right is +x.
    const float wanted[3] = {facing[0] * c - facing[2] * s, 0, facing[2] * c + facing[0] * s};
    const uintptr_t face = GameAddr(game::kFace);
    __asm {
        push 1
        mov edi, turning
        lea eax, wanted
        call face
    }
    if (targeter) std::copy(facing, facing + 3, &At<float>(targeter, game::kTargeterDirection));
}

using UpdateFn = void(__thiscall*)(void*, void*);
UpdateFn o_Update;
void __fastcall My_PadUpdate(void* pad, void*, void* state) {
    float x = 0, y = 0;
    if (g_cfg.skill_aim_right_stick) RightStick(&x, &y);
    const float pushed = std::min((std::fabs(x) - kTouched) / (1 - kTouched), 1.0f);
    if (pushed <= 0 || !Aiming(pad)) return o_Update(pad, state);
    StickEvent* events[] = {&At<StickEvent>(pad, game::kPadStickX), &At<StickEvent>(pad, game::kPadStickY)};
    float kept[2];
    for (int i = 0; i < 2; ++i) {
        kept[i] = events[i]->value;
        events[i]->value = 0;
    }
    o_Update(pad, state);
    // The left stick's own values, unless it reported new ones meanwhile.
    for (int i = 0; i < 2; ++i) {
        if (events[i]->value == 0) events[i]->value = kept[i];
    }
    if (!Aiming(pad)) return;
    const float seconds = std::min(std::max(At<float>(state, 0xc), 0.0f), 0.1f);
    const float speed = kTurnSpeed * pushed * (1 + pushed) / 2;  // finer when pushed a little
    Turn(At<void*>(pad, game::kPadEntity), x > 0 ? speed * seconds : -speed * seconds);
}

}  // namespace

bool SkillAimHoldsCamera() {
    if (!g_ready) return false;
    float x = 0, y = 0;
    RightStick(&x, &y);
    if (std::max(std::fabs(x), std::fabs(y)) < kTouched) g_held = false;
    else if (g_cfg.skill_aim_right_stick && Aiming(Global<void*>(game::kPadControl))) g_held = true;
    return g_held;
}

void InstallSkillAim() {
    if (!CheckSkillAimCode()) return;
    void* object = reinterpret_cast<void*>(GameAddr(game::kPadControlTable));
    if (reinterpret_cast<uintptr_t>(static_cast<void**>(object)[1]) != GameAddr(game::kPadControlUpdate)) {
        Log("skills: aiming with the right stick not available");
        return;
    }
    o_Update = reinterpret_cast<UpdateFn>(HookVtable(&object, 1, reinterpret_cast<void*>(&My_PadUpdate)));
    g_ready = true;
    Log("skills: aiming with the right stick %s", g_cfg.skill_aim_right_stick ? "on" : "off");
}

}  // namespace sfx
