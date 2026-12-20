// Key remapping core, free of Windows and DirectInput types so the offline
// tests can exercise it. Codes 0x00-0xFF are DirectInput keyboard scan codes
// (DIK_*); kMouseBase + n is mouse button n (DIMOUSESTATE has four).
#pragma once
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

namespace sfx::keymap {

constexpr int kMouseBase = 0x100;
constexpr int kMouseButtons = 4;
constexpr int kCodes = kMouseBase + kMouseButtons;
constexpr int kNone = -1;
// Keys the game has no use for; as "game keys" they stand for these actions.
constexpr int kQuickSave = 0x3F;  // F5
constexpr int kQuickLoad = 0x43;  // F9

inline bool IsMouse(int code) { return code >= kMouseBase && code < kCodes; }

struct KeyName {
    const char* name;
    int code;
};

// DIK_* names without the prefix, plus a few aliases. Lookup is case-insensitive;
// the first name of a code is the one shown.
inline constexpr KeyName kNames[] = {
    {"ESC", 0x01}, {"ESCAPE", 0x01}, {"1", 0x02}, {"2", 0x03}, {"3", 0x04}, {"4", 0x05}, {"5", 0x06},
    {"6", 0x07}, {"7", 0x08}, {"8", 0x09}, {"9", 0x0A}, {"0", 0x0B}, {"MINUS", 0x0C}, {"EQUALS", 0x0D},
    {"BACKSPACE", 0x0E}, {"BACK", 0x0E}, {"TAB", 0x0F}, {"Q", 0x10}, {"W", 0x11}, {"E", 0x12},
    {"R", 0x13}, {"T", 0x14}, {"Y", 0x15}, {"U", 0x16}, {"I", 0x17}, {"O", 0x18}, {"P", 0x19},
    {"LBRACKET", 0x1A}, {"RBRACKET", 0x1B}, {"ENTER", 0x1C}, {"RETURN", 0x1C}, {"LCTRL", 0x1D},
    {"LCONTROL", 0x1D}, {"A", 0x1E}, {"S", 0x1F}, {"D", 0x20}, {"F", 0x21}, {"G", 0x22}, {"H", 0x23},
    {"J", 0x24}, {"K", 0x25}, {"L", 0x26}, {"SEMICOLON", 0x27}, {"APOSTROPHE", 0x28}, {"GRAVE", 0x29},
    {"LSHIFT", 0x2A}, {"BACKSLASH", 0x2B}, {"Z", 0x2C}, {"X", 0x2D}, {"C", 0x2E}, {"V", 0x2F},
    {"B", 0x30}, {"N", 0x31}, {"M", 0x32}, {"COMMA", 0x33}, {"PERIOD", 0x34}, {"SLASH", 0x35},
    {"RSHIFT", 0x36}, {"NUMPADSTAR", 0x37}, {"MULTIPLY", 0x37}, {"LALT", 0x38}, {"LMENU", 0x38},
    {"SPACE", 0x39}, {"CAPSLOCK", 0x3A}, {"CAPITAL", 0x3A}, {"F1", 0x3B}, {"F2", 0x3C}, {"F3", 0x3D},
    {"F4", 0x3E}, {"F5", 0x3F}, {"F6", 0x40}, {"F7", 0x41}, {"F8", 0x42}, {"F9", 0x43}, {"F10", 0x44},
    {"NUMLOCK", 0x45}, {"SCROLL", 0x46}, {"NUMPAD7", 0x47}, {"NUMPAD8", 0x48}, {"NUMPAD9", 0x49},
    {"NUMPADMINUS", 0x4A}, {"SUBTRACT", 0x4A}, {"NUMPAD4", 0x4B}, {"NUMPAD5", 0x4C}, {"NUMPAD6", 0x4D},
    {"NUMPADPLUS", 0x4E}, {"ADD", 0x4E}, {"NUMPAD1", 0x4F}, {"NUMPAD2", 0x50}, {"NUMPAD3", 0x51},
    {"NUMPAD0", 0x52}, {"NUMPADPERIOD", 0x53}, {"DECIMAL", 0x53}, {"F11", 0x57}, {"F12", 0x58},
    {"NUMPADENTER", 0x9C}, {"RCTRL", 0x9D}, {"RCONTROL", 0x9D}, {"NUMPADSLASH", 0xB5}, {"DIVIDE", 0xB5},
    {"RALT", 0xB8}, {"RMENU", 0xB8}, {"PAUSE", 0xC5}, {"HOME", 0xC7}, {"UP", 0xC8}, {"PGUP", 0xC9},
    {"PRIOR", 0xC9}, {"PAGEUP", 0xC9}, {"LEFT", 0xCB}, {"RIGHT", 0xCD}, {"END", 0xCF}, {"DOWN", 0xD0},
    {"PGDN", 0xD1}, {"NEXT", 0xD1}, {"PAGEDOWN", 0xD1}, {"INSERT", 0xD2}, {"DELETE", 0xD3},
    {"LWIN", 0xDB}, {"RWIN", 0xDC}, {"APPS", 0xDD},
    {"MOUSE1", kMouseBase + 0}, {"MOUSELEFT", kMouseBase + 0}, {"MOUSE2", kMouseBase + 1},
    {"MOUSERIGHT", kMouseBase + 1}, {"MOUSE3", kMouseBase + 2}, {"MOUSEMIDDLE", kMouseBase + 2},
    {"MOUSE4", kMouseBase + 3},
};

inline std::string Upper(std::string s) {
    for (char& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}

inline std::string Trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// Returns a code, kNone for "NONE", or -2 when the name is unknown.
inline int Parse(const std::string& raw) {
    std::string s = Upper(Trim(raw));
    if (s.rfind("DIK_", 0) == 0) s = s.substr(4);
    if (s == "NONE" || s == "OFF") return kNone;
    for (const auto& k : kNames) {
        if (s == k.name) return k.code;
    }
    if (s.size() > 2 && s[0] == '0' && s[1] == 'X') {
        char* end = nullptr;
        long v = strtol(s.c_str() + 2, &end, 16);
        if (end && !*end && v > 0 && v < 0x100) return static_cast<int>(v);
    }
    return -2;
}

// A name Parse() accepts.
inline std::string Name(int code) {
    for (const auto& k : kNames) {
        if (k.code == code) return k.name;
    }
    if (code == kNone) return "NONE";
    const char* hex = "0123456789ABCDEF";
    return std::string("0x") + hex[(code >> 4) & 15] + hex[code & 15];
}

// target[physical] = code the game sees; identity unless remapped.
// Whether pressing this means the player uses the keyboard for the game. Keys
// of Windows shortcuts (screenshots, switching windows, volume) and mouse
// clicks do not: a controller player presses those too.
inline bool IsGameKey(int code) {
    switch (code) {
        case 0x1D: case 0x9D:                        // Ctrl
        case 0x2A: case 0x36:                        // Shift
        case 0x38: case 0xB8:                        // Alt
        case 0x3A: case 0x45: case 0x46: case 0x54:  // Caps, Num, Scroll Lock, SysRq
        case 0xB7: case 0xC5:                        // Print Screen, Pause
        case 0xDB: case 0xDC: case 0xDD:             // Windows and menu keys
            return false;
        default:
            // 0x90-0xB2, 0xDE-0xED hold the media, volume and power keys; the
            // exceptions are Enter, Comma and Divide of the number pad.
            if (code == 0x9C || code == 0xB3 || code == 0xB5) return true;
            return code > 0 && code < kMouseBase && !(code >= 0x90 && code <= 0xB2) && code < 0xDE;
    }
}

struct Map {
    std::array<int16_t, kCodes> target{};

    Map() { Reset(); }
    void Reset() {
        for (int i = 0; i < kCodes; ++i) target[i] = static_cast<int16_t>(i);
    }
    int Count() const {
        int n = 0;
        for (int i = 0; i < kCodes; ++i) n += target[i] != i;
        return n;
    }
    bool Empty() const { return Count() == 0; }
    void Set(int physical, int game) { target[physical] = static_cast<int16_t>(game); }

    // The physical key that produces a game key, or kNone.
    int PhysicalFor(int game) const {
        if (target[game] == game) return game;
        for (int i = 0; i < kCodes; ++i) {
            if (target[i] == game) return i;
        }
        return kNone;
    }
    // Put a game key on another physical key. What that key did before moves
    // to the key given up, so no game key is ever lost.
    void Bind(int game, int physical) {
        const int before = PhysicalFor(game);
        if (before == physical) return;
        const int displaced = target[physical];
        Set(physical, game);
        if (before != kNone) Set(before, displaced);
    }

    // Build the game's view of the keyboard (256 bytes) and mouse buttons (4)
    // from the physical state of both devices.
    void Apply(const uint8_t* keys_in, const uint8_t* buttons_in, uint8_t* keys_out,
               uint8_t* buttons_out) const {
        if (keys_out) memset(keys_out, 0, 256);
        if (buttons_out) memset(buttons_out, 0, kMouseButtons);
        for (int src = 0; src < kCodes; ++src) {
            uint8_t v = src < kMouseBase ? keys_in[src] : buttons_in[src - kMouseBase];
            if (!(v & 0x80)) continue;
            int t = target[src];
            if (t == kNone) continue;
            if (IsMouse(t)) {
                if (buttons_out) buttons_out[t - kMouseBase] = 0x80;
            } else if (keys_out) {
                keys_out[t] = 0x80;
            }
        }
    }
};

}  // namespace sfx::keymap
