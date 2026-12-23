// Aiming in first person: speed, frame rate and response.
//
// In combat the character turns left and right by a fixed angle each frame,
// whatever the frame rate (0x428f0d), so at 144 frames per second it is more
// than twice as fast as at 60. The angle is 0.03 times the arc sine of stick
// times sensitivity, continued step by step above 1, so it grows abruptly
// where that product gets near 1. Up and down goes with the square of the
// stick, and is dropped while it is less than half of left and right
// (0x5a03a7). So a slanted movement makes the crosshair jump in steps.
//
// Here the angle follows the time, a controller has its own speeds, and with
// AimSmooth both directions follow one even curve. Everything is applied to
// what the game has worked out or reads, for the length of its own update.
#include "aim.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "game.hpp"

namespace sfx {
namespace {

template <typename T>
T& At(void* object, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(object) + offset); }
template <typename T>
T& Global(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }

constexpr float kQuarter = 1.57079633f;
constexpr float kTurn = 0.03f;             // radians per frame, the game's
constexpr float kFrame = 1.0f / 60;
constexpr float kAutoAimBelow = 0.5f;      // radians per second, the game's

float Percent(int value) { return std::min(std::max(value, 10), 300) / 100.0f; }

// The game's option, called mouse sensitivity there, also applies to controllers.
float Sensitivity() { return 0.3f + 1.2f * Global<float>(game::kSensitivity); }

// The game's curve for left and right, and the way back.
float Curve(float v) {
    float turns = 0;
    while (v > 1) v -= 1, turns += kQuarter;
    return turns + std::asin(std::max(v, 0.0f));
}
float CurveInput(float angle) {
    const float turns = std::floor(angle / kQuarter);
    return turns + std::sin(angle - turns * kQuarter);
}

// How far the stick is pushed, 0 to 1. Used as a factor, it makes the speed
// grow with the square of the way in every direction and keeps the direction.
float Push(float x, float y) { return std::min(std::sqrt(x * x + y * y), 1.0f); }

using TurnFn = void(__thiscall*)(void*, void*);
void __fastcall My_TurnUpdate(void* self, void*, void* time) {
    const auto update = reinterpret_cast<TurnFn>(GameAddr(game::kTurnUpdateCode));
    void* pad = Global<void*>(game::kPadControl);
    void* player = pad ? At<void*>(pad, game::kPadCharacter) : nullptr;
    void* state = player ? At<void*>(player, game::kCharacterArbiter) : nullptr;
    float* way = &At<float>(self, game::kTurnDirection);
    // In first person this is where to turn, as seen by the character: a small
    // angle from straight ahead. Elsewhere it is a direction in the world.
    if (!state || At<void*>(player, game::kCharacterTurn) != self || !(At<uint32_t>(state, 0x50) & game::kFirstPersonTurning) ||
        way[1] != 0 || way[0] == 0 || way[2] <= 0) {
        update(self, time);
        return;
    }
    const float seconds = At<float>(time, 0xc);
    const float scale = Sensitivity();
    const float angle = std::atan2(way[0], way[2]);
    float turn = std::fabs(angle);
    if (g_mouse_look) {
        // The movement of one frame: independent of the frame rate already.
        if (g_cfg.aim_smooth) turn = kTurn * kQuarter * CurveInput(turn / kTurn);
    } else if (turn <= kTurn * Curve(scale) * 1.01f) {
        if (g_cfg.aim_smooth) {
            const float x = std::min(CurveInput(turn / kTurn) / scale, 1.0f);
            turn = kTurn * Curve(scale) * x * Push(x, At<float>(pad, game::kPadStickPitch));
        }
        turn *= Percent(g_cfg.aim_horizontal);
        // Times are whole milliseconds, so 60 frames per second are 16 and 17.
        if (seconds < 0.0155f) turn *= std::max(seconds, 0.0f) / kFrame;
    }
    if (turn != std::fabs(angle)) {
        way[0] = std::copysign(std::sin(turn), angle);
        way[2] = std::cos(turn);
    }
    update(self, time);
}

// The speed for looking up and down, radians per second.
float PitchScale(void* camera) {
    void* record = At<void*>(camera, game::kCameraRecord);
    void* set = record ? At<void*>(record, 8) : nullptr;
    if (!set) return 0;
    const uintptr_t get = GameAddr(game::kCameraValue);
    float value;
    __asm {
        mov eax, 0x94
        mov ecx, set
        call get
        fstp value
    }
    return value;
}

using UpdateFn = void(__thiscall*)(void*, void*, void*, float);

// Combat: only up and down, left and right is the character's.
void __fastcall My_CombatUpdate(void* self, void*, void* camera, void* data, float seconds) {
    const auto update = reinterpret_cast<UpdateFn>(GameAddr(game::kFirstPersonUpdateCode[0]));
    const float speed = Percent(g_cfg.aim_vertical);
    if (!camera || (!g_cfg.aim_smooth && (g_mouse_look || speed == 1))) {
        update(self, camera, data, seconds);
        return;
    }
    float& yaw = At<float>(camera, game::kCameraInputYaw);
    float& pitch = At<float>(camera, game::kCameraInputPitch);
    const float yaw_before = yaw, pitch_before = pitch;
    const float scale = Sensitivity(), limit = PitchScale(camera);
    const float amount = std::fabs(pitch);
    // The game squares the input, so what goes in is the root of what is wanted.
    bool manual;
    if (!g_cfg.aim_smooth) {
        manual = amount > 0.5f * std::fabs(yaw) && amount * amount * limit >= kAutoAimBelow;
        pitch *= std::sqrt(speed);
        yaw *= std::sqrt(speed);  // the two are compared
    } else {
        manual = amount > 0;
        float wanted;
        if (g_mouse_look) {  // as far as the same movement to the side
            wanted = limit > 0 && seconds > 0 ? std::sqrt(kTurn * kQuarter * amount / (limit * seconds)) : 0;
        } else {
            const float x = yaw / scale, y = std::min(amount / scale, 1.0f);
            wanted = scale * std::sqrt(y * Push(x, y) * speed);
        }
        pitch = std::copysign(wanted, pitch_before);
        yaw = 0;
    }
    // Below a certain speed the game's vertical auto-aim takes over from the
    // player. It has to stay out of a movement that is only slower now.
    BYTE& auto_aim = Global<BYTE>(game::kAutoAimPitch);
    const BYTE auto_aim_before = auto_aim;
    if (manual) auto_aim = 0;
    update(self, camera, data, seconds);
    auto_aim = auto_aim_before;
    yaw = yaw_before;  // only changes are reported, so the values have to stay
    pitch = pitch_before;
}

// Outside combat: both directions, in proportion to stick and time.
void __fastcall My_ExploreUpdate(void* self, void*, void* camera, void* data, float seconds) {
    const auto update = reinterpret_cast<UpdateFn>(GameAddr(game::kFirstPersonUpdateCode[1]));
    if (!camera || g_mouse_look) {
        update(self, camera, data, seconds);
        return;
    }
    float& yaw = At<float>(camera, game::kCameraInputYaw);
    float& pitch = At<float>(camera, game::kCameraInputPitch);
    const float yaw_before = yaw, pitch_before = pitch;
    const float scale = Sensitivity();
    const float push = g_cfg.aim_smooth ? Push(yaw / scale, pitch / scale) : 1.0f;
    yaw *= Percent(g_cfg.aim_horizontal) * push;
    pitch *= Percent(g_cfg.aim_vertical) * push;
    update(self, camera, data, seconds);
    yaw = yaw_before;
    pitch = pitch_before;
}

bool Hook(uintptr_t table, int index, uintptr_t code, void* replacement) {
    void* object = reinterpret_cast<void*>(GameAddr(table));
    if (reinterpret_cast<uintptr_t>(static_cast<void**>(object)[index]) != GameAddr(code)) return false;
    HookVtable(&object, index, replacement);
    return true;
}

}  // namespace

void InstallAim() {
    if (!CheckAimCode()) return;
    const bool turn = Hook(game::kTurnTable, game::kTurnUpdate, game::kTurnUpdateCode, reinterpret_cast<void*>(&My_TurnUpdate));
    const bool combat = Hook(game::kFirstPersonCameras[0], 3, game::kFirstPersonUpdateCode[0], reinterpret_cast<void*>(&My_CombatUpdate));
    const bool explore = Hook(game::kFirstPersonCameras[1], 3, game::kFirstPersonUpdateCode[1], reinterpret_cast<void*>(&My_ExploreUpdate));
    Log("aim: first person hooked (%d%d%d), speed %d%%/%d%%, smooth %s", turn, combat, explore, g_cfg.aim_horizontal, g_cfg.aim_vertical, g_cfg.aim_smooth ? "on" : "off");
}

}  // namespace sfx
