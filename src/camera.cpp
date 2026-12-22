// Field of view and camera distance.
//
// Everything the game's cameras do comes from camera.cfg: named sets of up to
// 207 values, each set naming a parent for the values it leaves out. The sets
// stay in memory, so the angles and distances in them are scaled there. While
// one camera turns into another the game blends their sets into a temporary
// one, each frame anew from those two; it is scaled already and left alone.
// Cutscenes bring their own lens and are not affected. A camera copies its set when it is switched to it, so after a
// change the active cameras are given their sets once more, with the routine
// the game uses for that.
#include "camera.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>

#include "game.hpp"
#include "mainloop.hpp"

namespace sfx {
namespace {

template <typename T>
T& At(void* object, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(object) + offset); }
template <typename T>
T& Global(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }

struct Set;
// What the game passes around: a counted reference to a set.
struct Record {
    Record* next;
    uint32_t unused;
    Set* set;
    uint32_t unused2;
    uint32_t users;  // times 4; the low bits are flags, 2: temporary
};
struct Set {
    uint32_t unused;
    Record* parent;
    uint32_t present[7];  // one bit per value
    char name[32];
    float* values;        // only those present
};
static_assert(offsetof(Set, name) == 0x24 && offsetof(Set, values) == 0x44 && offsetof(Record, users) == 0x10, "must match the game's records");

// Numbers of the values (names at 0x6c3760).
constexpr int kViewAngles[] = {0x04, 0xa8, 0xa9};
struct Distances {
    int min, max, abs_max, normal;
    int target_height, min_height_distance, height_at_min, height_at_max;
};
constexpr Distances kDistances[] = {
    {0x07, 0x08, 0x0a, 0x0b, 0x1b, 0x1c, 0x1d, 0x1e},  // exploration
    {0x39, 0x3a, 0x3c, 0x3d, 0x4c, 0x4d, 0x4e, 0x4f},  // combat
    {0x6e, 0x6f, 0x71, 0x72, 0x7f, 0x80, 0x81, 0x82},  // boss fights
};

// The value in this set, null when it is left to the parent (0x518850).
float* Own(Set* set, int key) {
    if (!(set->present[key / 32] >> (key % 32) & 1)) return nullptr;
    int at = 0;
    for (int i = 0; i < key; ++i) at += set->present[i / 32] >> (i % 32) & 1;
    return set->values + at;
}

struct Value {
    float original, written;
};
std::map<float*, Value> g_values;
float* g_mark;  // one of the values written last
float g_mark_value;

// A value that is not the one written here was read from the file again.
float Original(float* value) {
    Value& v = g_values.emplace(value, Value{*value, *value}).first->second;
    if (*value != v.written) v = {*value, *value};
    return v.original;
}

void Write(float* value, float scaled) {
    g_values[value].written = *value = scaled;
    g_mark = value;
    g_mark_value = scaled;
}

float Inherited(Set* set, int key, float fallback) {
    for (int depth = 0; set && depth < 32; ++depth) {
        if (float* v = Own(set, key)) return Original(v);
        set = set->parent ? set->parent->set : nullptr;
    }
    return fallback;
}

constexpr double kHalfDegree = 3.14159265358979 / 360;

// The setting is the angle of the normal camera, 60 degrees in the game. The
// others keep their proportion to it.
float ScaleAngle(float angle, int fov) {
    if (fov <= 0 || angle <= 0 || angle >= 180) return angle;
    return static_cast<float>(std::atan(std::tan(angle * kHalfDegree) / std::tan(60 * kHalfDegree) * std::tan(fov * kHalfDegree)) / kHalfDegree);
}

void ScaleSet(Set* set, int fov, float distance) {
    for (int key : kViewAngles) {
        if (float* v = Own(set, key)) Write(v, ScaleAngle(Original(v), fov));
    }
    for (const Distances& d : kDistances) {
        for (int key : {d.min, d.max, d.abs_max, d.normal, d.min_height_distance}) {
            if (float* v = Own(set, key)) Write(v, Original(v) * distance);
        }
        // Heights grow from the point looked at, which keeps the slope.
        const float target = Inherited(set, d.target_height, 1.5f);
        for (int key : {d.height_at_min, d.height_at_max}) {
            if (float* v = Own(set, key)) Write(v, target + (Original(v) - target) * distance);
        }
    }
}

// The springs that make the camera keep its height, distance and angle move it
// by force * time * time each frame, so it follows half as fast at 120 frames
// per second as at 60 and is left behind, through floors and walls. One of the
// two times has to stay at that of 60 frames per second.
void __fastcall My_FollowCameraStep(void* self, void*, void* state) {
    constexpr float kFrame = 1.0f / 60;
    float& time = At<float>(state, game::kStateSpringTime);
    if (time > 0 && time < kFrame) time = std::sqrt(time * kFrame);
    reinterpret_cast<void(__thiscall*)(void*, void*)>(GameAddr(game::kFollowCameraStepCode))(self, state);
}

// The game only steers its cameras round what hides the character, slowly,
// and lets them go through the ground and rocks meanwhile, most of all on
// slopes. Each frame, once a follow camera has placed its node, the game's
// own camera sweep (a ball of the camera's Radius, 0.2, against the level)
// is cast from the character's chest to that place and back; where it hits, the node
// is moved forward along that line. The view keeps its direction. Next frame
// the camera starts from the place it chose itself, so its springs and its
// own steering work as in the original.
constexpr float kChest = 1.2f;       // above the character's feet
constexpr float kNearest = 0.3f;     // closer is inside the character; then nothing is changed
constexpr float kNearestBack = 0.75f;  // the same from the camera's side, out of the character's body
constexpr float kBackSpeed = 4.0f;   // meters per second the camera returns at once free

void* g_update_code[std::size(game::kFollowCameras)];

struct Kept {
    void* node = nullptr;
    float chosen[3];  // where the camera wanted to be
    float shown[3];   // where it was drawn
    float distance;   // of the drawn place from the chest
};
Kept g_kept;

bool Sweep(void* camera, const float* from, const float* to, float* part) {
    const uintptr_t sweep = GameAddr(game::kCameraSweep);
    bool hit;
    __asm {
        push part
        push from
        push to
        mov eax, camera
        call sweep
        mov hit, al
    }
    return hit;
}

void Release(void* counted) {
    if (!counted || --At<uint32_t>(counted, 4) != 0) return;
    const uintptr_t release = GameAddr(game::kReleaseCounted);
    __asm {
        mov edx, counted
        call release
    }
}

void KeepOut(void* camera, void* data, float seconds) {
    void* node = At<void*>(camera, game::kCameraNode);
    float* place = &At<float>(node, game::kNodePosition);
    const float* feet = &At<float>(data, game::kDataTarget);
    const float chest[3] = {feet[0], feet[1] + kChest, feet[2]};
    const float way[3] = {place[0] - chest[0], place[1] - chest[1], place[2] - chest[2]};
    const float length = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    const bool same = g_kept.node == node;
    g_kept.node = nullptr;
    // The character's matrix (last value 1) has to be there. Too close is
    // first person, too far is not following the character.
    if (At<float>(data, game::kDataTarget + 0xc) != 1.0f || !(length > 1.0f && length < 60.0f)) return;
    float part = 1;
    float free = length;
    if (Sweep(camera, chest, place, &part) && part >= 0 && part < 1 && part * length >= kNearest) free = part * length;
    // A floor only stops what comes down on it: when the character drops
    // below a ledge the sweep from the chest goes up through it. Cast from
    // the camera's place too, and keep the hit nearer the chest.
    part = 1;
    if (Sweep(camera, place, chest, &part) && part >= 0 && part < 1 && (1 - part) * length >= kNearestBack) {
        free = std::min(free, (1 - part) * length);
    }
    float shown = free;
    if (same && seconds > 0) shown = std::min(free, g_kept.distance + kBackSpeed * std::min(seconds, 0.1f));
    if (shown >= length - 0.001f) return;
    g_kept.node = node;
    g_kept.distance = shown;
    for (int i = 0; i < 3; ++i) {
        g_kept.chosen[i] = place[i];
        place[i] = g_kept.shown[i] = chest[i] + way[i] * (shown / length);
    }
    ++At<uint16_t>(node, game::kNodeChanges);
}

using UpdateFn = void(__thiscall*)(void*, void*, void*, float);
void __fastcall My_FollowCameraUpdate(void* self, void*, void* camera, void* data, float seconds) {
    UpdateFn update = nullptr;
    for (size_t i = 0; i < std::size(game::kFollowCameras); ++i) {
        if (*static_cast<void**>(self) == reinterpret_cast<void*>(GameAddr(game::kFollowCameras[i]))) update = reinterpret_cast<UpdateFn>(g_update_code[i]);
    }
    if (!update) update = reinterpret_cast<UpdateFn>(GameAddr(game::kFollowCameraUpdateCode[0]));  // never: only these tables are hooked
    void* node = camera ? At<void*>(camera, game::kCameraNode) : nullptr;
    // The camera goes on from where it wanted to be, not from where it was drawn.
    if (node && g_kept.node == node) {
        float* place = &At<float>(node, game::kNodePosition);
        if (place[0] == g_kept.shown[0] && place[1] == g_kept.shown[1] && place[2] == g_kept.shown[2]) {
            for (int i = 0; i < 3; ++i) place[i] = g_kept.chosen[i];
        } else {
            g_kept.node = nullptr;
        }
    }
    if (data) ++At<uint32_t>(data, 4);  // the call gives up the reference passed to it
    update(self, camera, data, seconds);
    if (node && data && g_cfg.camera_collision && At<void*>(camera, game::kCameraNode) == node) {
        KeepOut(camera, data, seconds);
    } else if (g_kept.node == node) {
        g_kept.node = nullptr;
    }
    Release(data);
}

bool g_ready;
void* g_block;  // the file the sets were in when they were scaled
int g_fov, g_distance = 100;
bool g_apply;

// Gives the cameras in use their sets again.
void Apply() {
    void* manager = Global<void*>(game::kCameraManager);
    if (!manager) return;
    const uintptr_t use_set = GameAddr(game::kCameraUseSet);
    for (int i = 0; i < 10; ++i) {
        void* camera = At<void*>(manager, 0x24 + i * 4);
        Record* record = camera ? At<Record*>(camera, 0x38) : nullptr;
        if (!record || !record->set || !At<void*>(camera, 0x34)) continue;
        record->users += 4;  // the reference passed on
        __asm {
            push record
            mov eax, camera
            call use_set
        }
    }
}

}  // namespace

void UpdateCamera() {
    if (!g_ready) return;
    Record* head = Global<Record*>(game::kCameraSets);
    if (!head) return;
    const int fov = g_cfg.fov <= 0 ? 0 : g_cfg.fov < 40 ? 40 : g_cfg.fov > 120 ? 120 : g_cfg.fov;
    const int distance = g_cfg.camera_distance < 50 ? 50 : g_cfg.camera_distance > 300 ? 300 : g_cfg.camera_distance;
    const bool changed = fov != g_fov || distance != g_distance;
    void* block = Global<void*>(game::kCameraFile);
    if (changed || ((fov || distance != 100) && (block != g_block || (g_mark && *g_mark != g_mark_value)))) {
        g_block = block;
        g_fov = fov;
        g_distance = distance;
        g_apply = true;
        int n = 0;
        for (Record* r = head; r; r = r->next) {
            if (r->users & 2) continue;
            ScaleSet(r->set, fov, distance / 100.0f);
            ++n;
        }
        Log("camera: %d settings, view angle %d, distance %d%%", n, fov ? fov : 60, distance);
    }
    if (g_apply && PlayerInControl()) {
        g_apply = false;
        Apply();
    }
}

void InstallCamera() {
    g_ready = CheckCameraCode();
    if (CheckCameraSpringCode()) {
        for (uintptr_t table : game::kFollowCameras) {
            void* object = reinterpret_cast<void*>(GameAddr(table));
            void** slot = static_cast<void**>(object) + game::kFollowCameraStep;
            if (reinterpret_cast<uintptr_t>(*slot) != GameAddr(game::kFollowCameraStepCode)) continue;
            HookVtable(&object, game::kFollowCameraStep, reinterpret_cast<void*>(&My_FollowCameraStep));
        }
    }
    if (CheckCameraCollisionCode()) {
        int hooked = 0;
        for (size_t i = 0; i < std::size(game::kFollowCameras); ++i) {
            void* object = reinterpret_cast<void*>(GameAddr(game::kFollowCameras[i]));
            void** slot = static_cast<void**>(object) + game::kFollowCameraUpdate;
            if (reinterpret_cast<uintptr_t>(*slot) != GameAddr(game::kFollowCameraUpdateCode[i])) continue;
            g_update_code[i] = *slot;
            HookVtable(&object, game::kFollowCameraUpdate, reinterpret_cast<void*>(&My_FollowCameraUpdate));
            ++hooked;
        }
        Log("camera: %d follow cameras kept out of walls and floors (%s)", hooked, g_cfg.camera_collision ? "on" : "off");
    }
}

}  // namespace sfx
