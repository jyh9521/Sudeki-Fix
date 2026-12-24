// Characters that fall out of the level.
//
// While somebody climbs, the game turns their collision and gravity off. When
// they get off a wall it turns the ground and gravity on again as soon as the
// animation has ended, wherever the feet are then. A character whose feet are
// farther below a floor than about half its height is no longer pushed up: it
// falls through and never stops, and the screen turns black. The game's own
// correction comes later. It puts the feet on the lower end of the wall at
// best, never on the upper one, and gives up beyond 3 m.
//
// Three steps, each for what the one before does not catch:
//  1. getting off a wall with the feet well below the floor there: put there;
//  2. below the foot of the wall after climbing: back to where the climb ended
//     or, the second time, to where it began;
//  3. any fall of the player's character that does not end: back to the last
//     firm ground.
// The log tells how each climb went.
#include "recovery.hpp"

#include <cmath>

#include "game.hpp"
#include "mainloop.hpp"

namespace sfx {
namespace {

template <typename T>
T& At(void* object, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(object) + offset); }
template <typename T>
T& Global(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }

struct Vec { float x, y, z; };

constexpr float kCell = 0.431f;         // height and width of a cell of a wall
constexpr float kSunk = 0.6f;           // below the floor by this much: the game may not push it up
constexpr float kBelowWall = 2.0f;      // below the foot of the wall
constexpr float kDeepFall = 20.0f;      // without having climbed
constexpr float kFallSpeed = 6.0f;      // per second at least; the game lets everything fall at 9.8
constexpr DWORD kSettled = 500;         // ms on the ground that end the watch after a climb
constexpr DWORD kWatch = 20000;         // ms, the longest watch
constexpr DWORD kGroundEvery = 1000;    // ms between two remembered places
constexpr DWORD kAgain = 8000;          // ms: falls again so soon, take an older place
constexpr int kGrounds = 4;
constexpr int kMostLines = 400;

struct Character {
    void* entity;
    void* node;
    void* movement;
    void* collision;
    Vec& place() { return At<Vec>(node, game::kEntityPlace); }
    bool grounded() { return At<void*>(movement, game::kMoveGround) != nullptr; }
    bool weight() { return (At<BYTE>(movement, game::kMoveWeight) & 2) != 0; }
    DWORD& collides() { return At<DWORD>(collision, game::kCollisionFlags); }
};

struct Climb {
    void* entity = nullptr;    // who; null: nothing to watch
    bool wall = false;         // or a ladder
    bool on = false;           // still at it
    bool has_exit = false, lifted = false, sent_to_exit = false;
    int state = 0;
    float bottom = 0, floor = 0;  // of the wall, and where it is left
    Vec start{}, exit{};
    DWORD ended = 0, ground = 0;  // times; ground 0: in the air
} g_climb;

void* g_who;                  // the character the places below belong to
Vec g_grounds[kGrounds];      // the newest first
int g_ground_count;
DWORD g_ground_time, g_sent_time;
int g_sent_place;
float g_fall_top;             // where and when the fall began
DWORD g_fall_time;
int g_lines;
bool g_on;

template <typename... Args>
void Tell(const char* format, Args... args) {
    if (g_lines >= kMostLines) return;
    ++g_lines;
    Log(format, args...);
}

bool Leader(Character& c) {
    void* group = Global<void*>(game::kPlayers);
    c.entity = group && At<int>(group, 0xcc) > 0 ? At<void*>(group, 0x90) : nullptr;
    if (!c.entity) return false;
    c.node = At<void*>(c.entity, game::kEntityNode);
    c.movement = At<void*>(c.entity, game::kEntityMovement);
    c.collision = At<void*>(c.entity, game::kEntityCollision);
    return c.node && c.movement && c.collision;
}

// As the game places a climbing character (0x4d6283), then with weight and
// collision as after a climb (0x4d5294).
void Send(Character& c, Vec to) {
    reinterpret_cast<void(__fastcall*)(void*, const Vec*)>(GameAddr(game::kNodeSetPlace))(c.node, &to);
    reinterpret_cast<void(__stdcall*)(void*)>(GameAddr(game::kNodeUpdate))(c.node);
    c.collides() |= 7;
    At<BYTE>(c.movement, game::kMoveWeight) |= 2;
    At<float>(c.movement, game::kMoveStepY) = 0;
    g_fall_top = to.y;
    g_fall_time = GetTickCount();
}

void Forget() {
    g_who = nullptr;
    g_ground_count = 0;
    g_climb = Climb{};
}

bool LeavesAt(void* frame, int column, int row) {
    const int width = At<BYTE>(frame, game::kClimbWidth), height = At<BYTE>(frame, game::kClimbHeight);
    const BYTE* cells = At<BYTE*>(frame, game::kClimbMounts);
    if (!cells || column < 0 || column >= width || row < 0 || row >= height) return false;
    const int cell = row * width + column;
    return (cells[cell >> 3] >> (cell & 7) & 1) != 0;
}

// The floor at the place where a wall is left, by the rules of 0x4d59d0. Walls
// have ledges in the middle too: there only the way down is certain.
bool FindFloor(void* frame, float& floor) {
    const int height = At<BYTE>(frame, game::kClimbHeight), column = At<signed char>(frame, game::kClimbColumn);
    const int row = At<signed char>(frame, game::kClimbRow), low = row < 0 ? 0 : row;
    const int head = row + 5 < height ? row + 5 : height - 1;
    const bool down = LeavesAt(frame, column, low) || LeavesAt(frame, column, low + 1);
    const int above = LeavesAt(frame, column, head) ? head : LeavesAt(frame, column, head - 1) ? head - 1 : -1;
    if (down == (above >= 0)) return false;
    if (!down && above < height - 2) return false;
    floor = down ? low * kCell : (above + 1) * kCell;
    return true;
}

// Getting off a wall: where the game wants the character in the end, on the
// floor there.
void FindExit(void* frame, Character& c) {
    if (!FindFloor(frame, g_climb.floor)) return;
    g_climb.floor += g_climb.bottom;
    Vec to{};
    reinterpret_cast<Vec*(__stdcall*)(void*, Vec*, int)>(GameAddr(game::kClimbExit))(frame, &to, 1);
    if (!std::isfinite(to.x) || !std::isfinite(to.z)) return;
    if (std::fabs(to.x - c.place().x) + std::fabs(to.z - c.place().z) > 5) return;
    g_climb.exit = {to.x, g_climb.floor + 0.1f, to.z};
    g_climb.has_exit = true;
}

void WatchClimb(void* frame, int state, Character& c, DWORD now) {
    Climb& climb = g_climb;
    const Vec at = c.place();
    if (!climb.on || climb.entity != c.entity) {
        climb = Climb{};
        climb.entity = c.entity;
        climb.on = true;
        climb.start = at;
        climb.start.y += 0.05f;
    }
    void* wall = At<void*>(At<void*>(frame, game::kClimbEntity), game::kEntityNode);
    if (!wall) return;
    const int height = At<BYTE>(frame, game::kClimbHeight), row = At<signed char>(frame, game::kClimbRow);
    climb.wall = (At<BYTE>(frame, game::kClimbKind) & 0x40) != 0;
    climb.bottom = At<Vec>(wall, game::kEntityPlace).y;
    if (state != climb.state) {
        if (state < game::kClimbStays || state > game::kClimbDown) {  // not every step on the wall
            Tell("climbing: state %d at %.2f %.2f %.2f, wall %.2f to %.2f, column %d, row %d of %d", state, at.x, at.y, at.z, climb.bottom,
                 climb.bottom + height * kCell, At<signed char>(frame, game::kClimbColumn), row, height);
        }
        climb.state = state;
    }
    climb.ended = now;
    if (!climb.wall || state != game::kClimbLeft) return;
    FindExit(frame, c);
    if (!climb.has_exit || climb.lifted || at.y > climb.floor - kSunk) return;
    climb.lifted = true;
    Tell("climbing: feet %.2f below the floor when getting off, lifted", climb.floor - at.y);
    const Vec to = climb.exit;
    reinterpret_cast<void(__fastcall*)(void*, const Vec*)>(GameAddr(game::kNodeSetPlace))(c.node, &to);
    reinterpret_cast<void(__stdcall*)(void*)>(GameAddr(game::kNodeUpdate))(c.node);
    At<float>(c.movement, game::kMoveStepY) = 0;
}

void WatchAfterClimb(Character& c, DWORD now) {
    Climb& climb = g_climb;
    if (climb.entity != c.entity) {  // somebody else is played now
        climb = Climb{};
        return;
    }
    const Vec at = c.place();
    if (climb.on) {
        climb.on = false;
        climb.ground = 0;
        Tell("climbing: ended at %.2f %.2f %.2f, state %d, collision %x", at.x, at.y, at.z, climb.state, c.collides());
        // The game's end of a climb always turns these on.
        if (climb.state > game::kClimbAligns && !(c.collides() & 7)) {
            Tell("climbing: broken off, collision and weight restored");
            Send(c, climb.start);
            return;
        }
    }
    if (at.y < climb.bottom - kBelowWall && at.y < climb.start.y - kBelowWall && !c.grounded()) {
        const bool exit = climb.has_exit && !climb.sent_to_exit;
        climb.sent_to_exit = true;
        climb.ground = 0;
        climb.ended = now;
        Tell("climbing: fell out of the level at %.2f %.2f %.2f, back to the %s of the climb", at.x, at.y, at.z, exit ? "end" : "start");
        Send(c, exit ? climb.exit : climb.start);
        return;
    }
    if (!c.grounded()) climb.ground = 0;
    else if (!climb.ground) climb.ground = now ? now : 1;
    if ((climb.ground && now - climb.ground > kSettled) || now - climb.ended > kWatch) climb = Climb{};
}

void WatchFalls(Character& c, DWORD now) {
    const Vec at = c.place();
    if (g_who != c.entity) {
        g_who = c.entity;
        g_ground_count = 0;
        g_ground_time = now - kGroundEvery;
        g_sent_time = now - kAgain;
        g_fall_top = at.y;
        g_fall_time = now;
    }
    const bool solid = (c.collides() & 3) == 3;
    if (c.grounded() || !c.weight() || !solid || at.y > g_fall_top) {
        g_fall_top = at.y;
        g_fall_time = now;
        if (c.grounded() && c.weight() && solid && now - g_ground_time >= kGroundEvery) {
            g_ground_time = now;
            for (int i = kGrounds - 1; i > 0; --i) g_grounds[i] = g_grounds[i - 1];
            g_grounds[0] = {at.x, at.y + 0.05f, at.z};
            if (g_ground_count < kGrounds) ++g_ground_count;
        }
        return;
    }
    const float fallen = g_fall_top - at.y;
    if (fallen < kDeepFall || fallen * 1000 < kFallSpeed * (now - g_fall_time) || !g_ground_count || !PlayerInControl()) return;
    // The newest place may be where the hole is.
    g_sent_place = now - g_sent_time < kAgain ? g_sent_place + 1 : 0;
    if (g_sent_place >= g_ground_count) g_sent_place = g_ground_count - 1;
    g_sent_time = g_ground_time = now;
    const Vec to = g_grounds[g_sent_place];
    Tell("fell out of the level at %.2f %.2f %.2f, back to %.2f %.2f %.2f", at.x, at.y, at.z, to.x, to.y, to.z);
    Send(c, to);
}

}  // namespace

void UpdateRecovery() {
    if (!g_on) return;
    void* world = Global<void*>(game::kWorld);
    Character c{};
    if (!world || !At<void*>(world, 0xc) || !Leader(c)) {
        Forget();  // loading: another level's places are of no use
        return;
    }
    const DWORD now = GetTickCount();
    void* frame = Global<void*>(game::kClimbFrame);
    const int state = frame ? At<int>(frame, game::kClimbState) : 0;
    if (state >= game::kClimbAligns && state <= game::kClimbLeft) {
        WatchClimb(frame, state, c, now);
        g_fall_top = c.place().y;
        g_fall_time = now;
        return;
    }
    if (g_climb.entity) WatchAfterClimb(c, now);
    WatchFalls(c, now);
}

void InstallRecovery() {
    g_on = g_cfg.fall_recovery && CheckRecoveryCode();
    if (g_on) Log("falls out of the level are caught");
}

}  // namespace sfx
