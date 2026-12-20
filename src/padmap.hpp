// Controller remapping core, free of Windows types so the offline tests can
// exercise it. The triggers count as buttons; the sticks are left alone.
#pragma once
#include <array>
#include <cstdint>
#include <string>

#include "keymap.hpp"

namespace sfx::padmap {

enum Button { kA, kB, kX, kY, kLB, kRB, kLT, kRT, kUp, kDown, kLeft, kRight, kLS, kRS, kBack, kStart, kButtons };
constexpr int kNone = -1;

inline constexpr const char* kNames[kButtons] = {"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT", "LS", "RS", "BACK", "START"};
// XINPUT_GAMEPAD_* bits; the triggers have none.
inline constexpr uint16_t kBits[kButtons] = {0x1000, 0x2000, 0x4000, 0x8000, 0x100, 0x200, 0, 0, 1, 2, 4, 8, 0x40, 0x80, 0x20, 0x10};
constexpr uint8_t kTriggerThreshold = 60;

// Returns a button, kNone for "NONE", or -2 when the name is unknown.
inline int Parse(const std::string& raw) {
    const std::string s = keymap::Upper(keymap::Trim(raw));
    if (s == "NONE" || s == "OFF") return kNone;
    for (int i = 0; i < kButtons; ++i) {
        if (s == kNames[i]) return i;
    }
    return -2;
}
inline std::string Name(int button) { return button == kNone ? "NONE" : kNames[button]; }

// Pressed buttons as a bit mask, bit n for button n.
inline uint32_t Pressed(uint16_t bits, uint8_t left_trigger, uint8_t right_trigger) {
    uint32_t mask = 0;
    for (int i = 0; i < kButtons; ++i) {
        if (bits & kBits[i]) mask |= 1u << i;
    }
    if (left_trigger > kTriggerThreshold) mask |= 1u << kLT;
    if (right_trigger > kTriggerThreshold) mask |= 1u << kRT;
    return mask;
}

// target[physical] = button the game sees; identity unless remapped.
struct Map {
    std::array<int8_t, kButtons> target{};

    Map() { Reset(); }
    void Reset() {
        for (int i = 0; i < kButtons; ++i) target[i] = static_cast<int8_t>(i);
    }
    bool Empty() const {
        for (int i = 0; i < kButtons; ++i) {
            if (target[i] != i) return false;
        }
        return true;
    }
    // The physical button that acts as a game button, or kNone.
    int PhysicalFor(int game) const {
        if (target[game] == game) return game;
        for (int i = 0; i < kButtons; ++i) {
            if (target[i] == game) return i;
        }
        return kNone;
    }
    // The button's previous function moves to the one given up.
    void Bind(int game, int physical) {
        const int before = PhysicalFor(game);
        if (before == physical) return;
        const int displaced = target[physical];
        target[physical] = static_cast<int8_t>(game);
        if (before != kNone) target[before] = static_cast<int8_t>(displaced);
    }
};

// Applies a map press by press: a button keeps the function it had when it
// went down until it is let go, also when the map stops applying meanwhile.
class Mapper {
public:
    uint32_t Step(uint32_t pressed, const Map& map, bool active) {
        uint32_t out = 0;
        for (int i = 0; i < kButtons; ++i) {
            if (!(pressed >> i & 1)) continue;
            if (!(held_ >> i & 1)) as_[i] = active ? map.target[i] : static_cast<int8_t>(i);
            if (as_[i] != kNone) out |= 1u << as_[i];
        }
        held_ = pressed;
        return out;
    }

private:
    uint32_t held_ = 0;
    std::array<int8_t, kButtons> as_{};
};

}  // namespace sfx::padmap
