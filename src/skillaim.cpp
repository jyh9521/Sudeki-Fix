// Aiming skills with the right stick.
//
// Some skills show a cone, a line or a circle on the ground for a while, and
// the left stick turns the character until the skill is let loose. Here the
// right stick does that too: while such a skill waits, the game's own update
// of the controls is given the right stick's direction in place of the left
// stick's, so the direction, the speed of turning and everything after it
// stay the game's. The value passed on is tiny, because its size is only the
// walking speed: the character turns on the spot.
//
// Only an entry of the class's virtual table is replaced, no game code.
#include "skillaim.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "game.hpp"
#include "padicons.hpp"

namespace sfx {
namespace {

template <typename T>
T& At(void* object, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(object) + offset); }
template <typename T>
T& Global(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }

constexpr float kTouched = 0.24f;  // the game's dead zone, for each axis
constexpr float kSteers = 0.5f;    // a stick springing back must not turn the character round
constexpr float kPush = 0.01f;     // the game ignores 0.001 and less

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

using UpdateFn = void(__thiscall*)(void*, void*);
UpdateFn o_Update;
void __fastcall My_PadUpdate(void* pad, void*, void* state) {
    float x = 0, y = 0;
    if (g_cfg.skill_aim_right_stick) RightStick(&x, &y);
    const float length = std::sqrt(x * x + y * y);
    if (length < kSteers || !Aiming(pad)) return o_Update(pad, state);
    StickEvent* events[] = {&At<StickEvent>(pad, game::kPadStickX), &At<StickEvent>(pad, game::kPadStickY)};
    const int actions[] = {game::kActionStickX, game::kActionStickY};
    const float values[] = {x / length * kPush, y / length * kPush};
    const int player = At<int>(pad, game::kPadPlayer);
    StickEvent kept[2], given[2];
    for (int i = 0; i < 2; ++i) {
        kept[i] = *events[i];
        events[i]->action = actions[i];
        events[i]->pressed = 1;
        events[i]->value = values[i];
        if (player != -1) events[i]->player = static_cast<short>(player);
        given[i] = *events[i];
    }
    o_Update(pad, state);
    // The left stick's own values, unless it reported new ones meanwhile.
    for (int i = 0; i < 2; ++i) {
        if (!memcmp(events[i], &given[i], sizeof(StickEvent))) *events[i] = kept[i];
    }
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
