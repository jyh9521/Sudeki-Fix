// 队友技能 / Companion Skills
//
// 原版的队友只会移动和普通攻击，技能只能由玩家放（见 docs/COMPANIONSKILLS.md）。
// 本插件让不受玩家控制的队友在战斗中自己选用已学会的技能，照常消耗 SP。技能走
// 游戏自己的流程；会影响玩家的部分（慢动作、镜头、锁住手柄、隐藏界面）只对队友
// 放的技能跳过。
// In the original, companions only move and use basic attacks; skills are up
// to the player (see docs/COMPANIONSKILLS.md). With this plugin the characters
// the player does not control pick skills they have learned, at the usual SP
// cost. The game's own code carries the skill out; what would get in the
// player's way (slow motion, camera, locked controls, hidden HUD) is skipped
// for the skills of companions only.
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>

#include "sudekifix_api.h"

namespace {

const SudekiFixApi* g_api;
enum { kOff, kConservative, kActive };
int g_level = kActive;

template <typename T>
T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }
void* Va(unsigned va) { return g_api->game_address(va - 0x400000); }
template <typename T>
T Fn(unsigned va) { return reinterpret_cast<T>(Va(va)); }
void* Global(unsigned va) { return *static_cast<void**>(Va(va)); }

// 角色 / character
enum { kName = 0x38, kNode = 0x44, kStats = 0x4c, kTurning = 0x8c, kArbiter = 0x90, kUnit = 0x94, kStatus = 0xa8, kAbilities = 0xd4, kSkill = 0xd8, kModel = 0x130 };
enum { kOwner = 0x10, kPosition = 0x18 };
enum { kHp = 0x2c, kMaxHp = 0x30, kSp = 0x34, kMaxSp = 0x38, kRadius = 0x60 };
enum { kFlags = 0x50, kInvulnerable = 0x54 };
enum { kSpawning = 0x400, kDying = 0x4000, kDead = 0x8000, kConcussed = 0x10000 };
// CSkill 和技能信息 / CSkill and the data of a skill
enum { kSkills = 0x3c, kInUse = 0x6c, kThread = 0x74, kNumber = 0xc, kCost = 0x94 };
// CAiUnit
enum { kUnitType = 0x148, kOverrides = 0x16a };
enum { kGeneral = 1, kLeader = 2, kBoss = 3 };
enum { kRetreat = 8 };
// 状态，每项 +0x4c 表示是否生效 / status effects; +0x4c of each says whether it is on
enum { kPoisoned = 0x40, kSlowed = 0x44, kHaste = 0x50, kBoost = 0x54, kRegen = 0x58, kProtect = 0x5c, kWeakened = 0x70, kCursed = 0x74 };

// 游戏的弱引用：角色消失时 entity 变成 0 / the game's weak reference: entity becomes 0 when the character goes away
struct Handle { void* entity; void* links[2]; };

void Assign(Handle* handle, void* entity) {
    void* fn = Va(0x401750);
    __asm {
        mov eax, handle
        mov edx, entity
        call fn
    }
}

// ------------------------------------------------------------ 技能表 / the skills

enum Kind { kNever, kAround, kLine, kSingle, kHeal, kRevive, kGiveRegen, kGiveProtect, kGiveHaste, kGiveBoost, kGiveAll, kSummon };
struct Skill {
    Kind kind;
    float reach, width;  // 米；宽度是离中线的距离 / metres; the width is the distance from the middle
    float value;         // 每个敌人的分量 / worth per enemy
};
// 按脚本编号；范围来自 .area 文件 / by the number of the script; the reach comes from the .area files
// shadow：影子世界的对应角色，技能脚本和 .area 文件都用同一份 / the counterpart in the shadow world, with the same scripts and .area file
struct { const char *name, *shadow; Skill skills[6]; } const kCharacters[] = {
    {"PC_Tal", "PC_Kazel", {{kGiveProtect}, {kNever}, {kLine, 9, 1.0f, 1.3f}, {kLine, 3.8f, 1.9f, 1.0f}, {kSingle, 12, 0, 1.2f}, {kAround, 2.8f, 0, 0.8f}}},
    {"PC_Ailish", "PC_Alexine", {{kAround, 5.7f, 0, 1.2f}, {kLine, 14, 0.4f, 1.0f}, {kRevive}, {kGiveHaste}, {kAround, 2.8f, 0, 0.9f}, {kHeal}}},
    {"PC_Buki", "PC_Nico", {{kNever}, {kLine, 2.7f, 0.9f, 1.1f}, {kLine, 9, 1.0f, 1.3f}, {kGiveRegen}, {kNever}, {kSummon}}},
    {"PC_Elco", nullptr, {{kLine, 6.8f, 0.9f, 1.1f}, {kLine, 14, 0.4f, 1.2f}, {kLine, 5.7f, 1.2f, 0.9f}, {kGiveBoost}, {kGiveAll}, {kSingle, 14, 0, 1.6f}}},
};
const char* const kKindNames[] = {"-", "around", "line", "single", "heal", "revive", "regen", "protect", "haste", "boost", "all", "summon"};

const Skill* SkillsOf(void* entity) {
    void* name = At<void*>(entity, kName);
    const char* text = name ? At<const char*>(name, 4) : nullptr;
    if (!text) return nullptr;
    for (const auto& c : kCharacters) {
        if (!_stricmp(text, c.name) || (c.shadow && !_stricmp(text, c.shadow))) return c.skills;
    }
    return nullptr;
}
const char* NameOf(void* entity) { return At<const char*>(At<void*>(entity, kName), 4); }

// ------------------------------------------------------------ 队伍和敌人 / the party and the enemies

struct Rules { float reserve, cooldown, gap, worth, hurt; };
const Rules kRules[] = {{}, {0.4f, 20, 8, 2, 0.35f}, {0.1f, 9, 3, 0.8f, 0.5f}};

struct Enemy { Handle who; int type; unsigned seen; } g_enemies[64];

enum Phase { kIdle, kPreparing, kCasting };
struct Mate {
    void* skill;       // CSkill；0：空位 / null: free
    unsigned seen;
    Phase phase;
    float time;        // 本阶段的秒数 / seconds in this phase
    float wait;        // 还要等多久才能再放 / until the next skill
    float healed;      // 离上次治疗 / since the last healing
    int slot, last;
    bool turned;
    Handle target;
    void* thread;      // 技能脚本的线程句柄 / handle of the script's thread
    Handle who;        // 角色 / the character
    int extra;         // 技能脚本自己加的停用次数 / overrides the script itself has added
    float led;         // 放技能时成为玩家的角色多久了 / how long it has been the player's while casting
    ULONGLONG clock;   // 上次更新的时刻（毫秒）/ when it was last updated, in ms
    const struct Wait* waiting;  // 脚本正在等什么 / what the script is waiting for
    float waited, still;         // 等了多久；其中动画没在播的时间 / for how long, and how long no animation has played
    bool hurry;        // 这次技能已经等不到过一次 / a wait of this skill has already failed
} g_mates[4];
unsigned g_updates;    // 只在游戏运行时增加 / only counts while the game runs
float g_gap;           // 全队共用的间隔 / shared by all companions
bool g_starting;       // 正在 Use 里 / inside Use

void* Lead() { void* pad = Global(0x808da4); return pad ? At<void*>(pad, 0x248) : nullptr; }
void* Member(int i) { void* party = Global(0x808d94); return party ? At<void*>(party, 0x90 + i * 0xc) : nullptr; }
bool InCombat() { void* party = Global(0x808d94); return party && At<BYTE>(party, 0xd4); }
bool Flagged(void* entity, unsigned flags) { void* arbiter = At<void*>(entity, kArbiter); return !arbiter || (At<unsigned>(arbiter, kFlags) & flags); }
bool Alive(void* entity) { return entity && At<void*>(entity, kStats) && !Flagged(entity, kDying | kDead | kConcussed); }
bool Has(void* entity, int effect) {
    void* status = At<void*>(entity, kStatus);
    void* state = status ? At<void*>(status, effect) : nullptr;
    return state && At<BYTE>(state, 0x4c);
}
float Health(void* entity) {
    void* stats = At<void*>(entity, kStats);
    return At<float>(stats, kMaxHp) > 0 ? At<float>(stats, kHp) / At<float>(stats, kMaxHp) : 1;
}
bool Target(void* entity) {
    if (!entity || !At<void*>(entity, kNode) || !At<void*>(entity, kStats) || Flagged(entity, kSpawning | kDying | kDead | kConcussed)) return false;
    return At<signed char>(At<void*>(entity, kArbiter), kInvulnerable) <= 0 && At<float>(At<void*>(entity, kStats), kHp) > 0;
}
int Tactic(void* unit) { return Fn<int(__thiscall*)(void*)>(0x4ebfb0)(unit); }

// 当前朝 aim 放出时能打中多少 / what the skill would hit when used towards aim
float Worth(void* self, const Skill& skill, void* aim, int* count) {
    const float* from = &At<float>(At<void*>(self, kNode), kPosition);
    const float* to = &At<float>(At<void*>(aim, kNode), kPosition);
    float way[2] = {to[0] - from[0], to[2] - from[2]};
    const float length = std::sqrt(way[0] * way[0] + way[1] * way[1]);
    if (length < 0.05f && skill.kind != kAround) return 0;
    way[0] /= std::max(length, 0.05f), way[1] /= std::max(length, 0.05f);
    float worth = 0;
    *count = 0;
    for (const Enemy& e : g_enemies) {
        void* enemy = e.who.entity;
        if (!enemy || g_updates - e.seen > 400 || !Target(enemy) || (skill.kind == kSingle && enemy != aim)) continue;
        const float* at = &At<float>(At<void*>(enemy, kNode), kPosition);
        const float dx = at[0] - from[0], dz = at[2] - from[2];
        const float size = std::clamp(At<float>(At<void*>(enemy, kStats), kRadius), 0.0f, 3.0f);
        if (!(std::fabs(at[1] - from[1]) < 2.5f)) continue;
        if (skill.kind == kLine) {
            const float along = dx * way[0] + dz * way[1], aside = std::fabs(dx * way[1] - dz * way[0]);
            if (along < 0 || along - size > skill.reach || aside - size > skill.width) continue;
        } else if (!(std::sqrt(dx * dx + dz * dz) - size <= skill.reach)) {
            continue;
        }
        ++*count;
        worth += e.type == kBoss ? 3.0f : e.type == kLeader ? 2.0f : Health(enemy) < 0.2f ? 0.5f : 1.0f;
    }
    return worth * skill.value;
}

// 附近的敌人有多强 / how serious the fight nearby is
float Danger(void* self) {
    const float* from = &At<float>(At<void*>(self, kNode), kPosition);
    float sum = 0;
    for (const Enemy& e : g_enemies) {
        if (!e.who.entity || g_updates - e.seen > 400 || !Target(e.who.entity)) continue;
        const float* at = &At<float>(At<void*>(e.who.entity, kNode), kPosition);
        const float dx = at[0] - from[0], dy = at[1] - from[1], dz = at[2] - from[2];
        if (dx * dx + dy * dy + dz * dz < 25 * 25) sum += e.type == kBoss ? 4.0f : e.type == kLeader ? 2.0f : 1.0f;
    }
    return sum;
}

bool Learned(void* entity, void* info) {
    void* abilities = At<void*>(entity, kAbilities);
    void* fn = Va(0x4da2a0);
    BYTE yes = 0;
    if (!abilities) return false;
    __asm {
        push esi
        push ebx
        mov eax, info
        mov esi, abilities
        call fn
        mov yes, al
        pop ebx
        pop esi
    }
    return yes != 0;
}

// 0：可以放 / 0: the skill can be used
int CanUse(void* skill, int slot) {
    void* fn = Va(0x4b4bc0);
    int why = 0;
    __asm {
        push esi
        push edi
        push ebx
        mov eax, skill
        mov edx, slot
        call fn
        mov why, eax
        pop ebx
        pop edi
        pop esi
    }
    return why;
}

void Face(void* self, void* target) {
    void* turning = At<void*>(self, kTurning);
    const float* from = &At<float>(At<void*>(self, kNode), kPosition);
    const float* to = &At<float>(At<void*>(target, kNode), kPosition);
    float way[3] = {to[0] - from[0], 0, to[2] - from[2]};
    const float length = std::sqrt(way[0] * way[0] + way[2] * way[2]);
    if (!turning || !(length > 0.05f)) return;
    way[0] /= length, way[2] /= length;
    void* fn = Va(0x4b6e50);
    __asm {
        push edi
        push esi
        push ebx
        push 1
        mov edi, turning
        lea eax, way
        call fn
        pop ebx
        pop esi
        pop edi
    }
}

// 选一个技能；没有合适的返回 -1 / picks a skill, -1 when none fits
int Choose(Mate& mate, void* self, void** target) {
    const Rules& rules = kRules[g_level];
    const Skill* table = SkillsOf(self);
    void* stats = At<void*>(self, kStats);
    const float sp = At<float>(stats, kSp), most = At<float>(stats, kMaxSp);
    const bool retreat = Tactic(At<void*>(self, kUnit)) == kRetreat;  // 战术选了撤退 / told to retreat
    const float danger = Danger(self);
    if (!(danger > 0)) return -1;

    int members = 0, hurt = 0, down = 0, ill = 0, plain[4] = {};
    float lowest = 1;
    const int kGood[] = {kProtect, kHaste, kBoost, kRegen};
    for (int i = 0; i < 4; ++i) {
        void* m = Member(i);
        if (!m || !At<void*>(m, kStats)) continue;
        if (!Alive(m)) { down += Flagged(m, kConcussed); continue; }
        ++members;
        const float health = Health(m);
        lowest = std::min(lowest, health);
        hurt += health < rules.hurt;
        ill += Has(m, kPoisoned) || Has(m, kSlowed) || Has(m, kWeakened) || Has(m, kCursed);
        for (int k = 0; k < 4; ++k) plain[k] += !Has(m, kGood[k]);
    }
    const bool serious = danger >= (g_level == kActive ? 3 : 4);

    int best = -1;
    float best_score = 0;
    for (int slot = 0; slot < 6; ++slot) {
        void* info = At<void*>(mate.skill, kSkills + slot * 4);
        const unsigned number = info ? At<unsigned>(info, kNumber) : 6;
        if (number >= 6 || table[number].kind == kNever) continue;
        const Skill& skill = table[number];
        const float cost = static_cast<float>(At<int>(info, kCost));
        if (sp < cost || !Learned(self, info)) continue;
        // SP 满了就不必留 / nothing to save up for when SP are full
        const bool spare = sp - cost >= rules.reserve * most || sp >= 0.95f * most;
        float score = 0;
        void* aim = nullptr;
        switch (skill.kind) {
        case kRevive: score = mate.healed < 6 ? 0.0f : down ? 20.0f : hurt >= 2 || lowest < rules.hurt * 0.6f ? 9.0f : 0.0f; break;
        case kHeal: score = hurt && mate.healed >= 6 ? 10.0f : 0.0f; break;
        case kGiveRegen: score = lowest < rules.hurt + 0.2f && plain[3] * 2 > members ? 6.0f : 0.0f; break;
        case kGiveProtect: score = spare && serious && plain[0] * 2 > members ? 2.5f : 0.0f; break;
        case kGiveHaste: score = spare && serious && plain[1] * 2 > members ? 2.2f : 0.0f; break;
        case kGiveBoost: score = spare && serious && plain[2] * 2 > members ? 2.4f : 0.0f; break;
        case kGiveAll: score = !spare ? 0.0f : ill ? 5.0f : serious && plain[0] == members && plain[2] == members ? 2.6f : 0.0f; break;
        case kSummon: score = spare && serious && g_level == kActive ? 1.5f : 0.0f; break;
        default:
            if (retreat || !spare) break;
            for (const Enemy& e : g_enemies) {
                if (!e.who.entity || g_updates - e.seen > 400 || !Target(e.who.entity)) continue;
                int count;
                const float worth = Worth(self, skill, e.who.entity, &count);
                if (worth >= rules.worth && worth > score) score = worth, aim = e.who.entity;
            }
        }
        if (score > 0 && score < 5 && slot == mate.last) score *= 0.6f;  // 换着用 / for a change
        if (score > best_score) best = slot, best_score = score, *target = aim;
    }
    return best;
}

// ------------------------------------------------------------ 放技能 / using a skill

void Override(void* self, bool on) {
    void* unit = At<void*>(self, kUnit);
    Handle me = {self};
    if (unit) Fn<void(__cdecl*)(Handle*)>(on ? 0x4f60d0 : 0x4f6100)(&me);
}

// Use 和结束时的处理会改动属于玩家的状态，执行后放回去
// What Use and the end of a skill change on the player's side is put back afterwards.
struct Keep {
    void *pad = Global(0x808da4), *meetings = Global(0x809d78), *fade = Global(0x809d80), *rumble = Global(0x808d8c), *state = Global(0x808dd0), *ui = Global(0x808d1c);
    unsigned controls, skill;
    int paused, hidden;
    float fades[2];
    BYTE fixed, rumbles;
    bool Ready() {
        if (ui) ui = At<void*>(ui, 0x174);
        return pad && meetings && fade && state && ui;
    }
    void Begin() {
        controls = At<unsigned>(pad, 0x1d0) & 2;     // 玩家的按键 / the player's buttons
        paused = At<int>(meetings, 0x30);            // 遇敌暂停 / no new encounters
        fades[0] = At<float>(fade, 0x70), fades[1] = At<float>(fade, 0x74);
        skill = At<unsigned>(state, 0xa18) & 8;      // 有技能在用 / a skill is in use
        hidden = At<int>(ui, 0x54);                  // 隐藏界面的次数 / HUD hidden
        fixed = At<BYTE>(ui, 0x41), At<BYTE>(ui, 0x41) = 1;  // 0x49e560 此时不做事 / makes 0x49e560 do nothing
        if (rumble) rumbles = At<BYTE>(rumble, 0x54), At<BYTE>(rumble, 0x54) = 0;
    }
    void End() {
        At<unsigned>(pad, 0x1d0) = (At<unsigned>(pad, 0x1d0) & ~2u) | controls;
        At<int>(meetings, 0x30) = paused;
        At<float>(fade, 0x70) = fades[0], At<float>(fade, 0x74) = fades[1];
        At<unsigned>(state, 0xa18) = (At<unsigned>(state, 0xa18) & ~8u) | skill;
        At<int>(ui, 0x54) = hidden, At<BYTE>(ui, 0x41) = fixed;
        if (rumble) At<BYTE>(rumble, 0x54) = rumbles;
    }
};

void Forget(Mate& mate) {
    if (mate.thread && At<int>(mate.thread, 4) > 0) --At<int>(mate.thread, 4);
    mate.thread = nullptr;
    Assign(&mate.target, nullptr);
    mate.phase = kIdle;
    mate.time = mate.led = 0;
    mate.extra = 0;
    mate.waiting = nullptr, mate.hurry = false;
}
// 停用自动控制的次数一定要还回去：切到次数不为 0 的角色时，游戏会停掉手柄（0x4ef700）。
// The override always has to be given back: when the player switches to a
// character that has one, the game turns the controls off (0x4ef700).
void Leave(Mate& mate, void* self, float wait) {
    for (; mate.extra > 0; --mate.extra) Override(self, false);  // 被中止的脚本没来得及还的 / what a stopped script did not give back
    Override(self, false);
    Forget(mate);
    mate.wait = wait;
}

bool Use(Mate& mate, void* self) {
    Keep keep;
    if (!keep.Ready()) return false;
    void* stats = At<void*>(self, kStats);
    void* info = At<void*>(mate.skill, kSkills + mate.slot * 4);
    const float before = At<float>(stats, kSp);
    keep.Begin();
    g_starting = true;
    const bool used = Fn<BYTE(__thiscall*)(void*, int)>(0x4b4810)(mate.skill, mate.slot) != 0;
    g_starting = false;
    keep.End();
    if (!used) return false;
    mate.thread = At<void*>(mate.skill, kThread);
    if (mate.thread) ++At<int>(mate.thread, 4);
    mate.phase = kCasting, mate.time = mate.led = 0, mate.last = mate.slot;
    const Kind kind = SkillsOf(self)[At<unsigned>(info, kNumber)].kind;
    if (kind == kHeal || kind == kRevive) mate.healed = 0;
    g_gap = kRules[g_level].gap;
    g_api->log("companion skills: %s uses skill %u (%s), SP %.0f -> %.0f", NameOf(self), At<unsigned>(info, kNumber), kKindNames[kind], before, At<float>(stats, kSp));
    return true;
}

// 技能脚本反复询问、直到得到 done 才往下走的几件事。原版不设期限：动画被打断或没播出来，
// 脚本就永远等下去。超过 limit 秒就替它回答，后面的效果和收尾照常执行。
// What the scripts ask over and over until the answer is `done`. The original
// has no limit: when the animation is interrupted or never plays, the script
// waits forever. After `limit` seconds it gets that answer, so that the effect
// of the skill and its clean-up still take place.
struct Wait { const char* name; DWORD done; float limit; const char* text; unsigned hash; } g_waits[] = {
    {"AiCompletedGoal|P", 1, 3, "turning to the target"},
    {"TsaIsLocked", 1, 3, "the animation lock"},
    {"HasArbEventOccured|NN", 1, 8, "the event of the animation"},
    {"TsaIsPlaying", 0, 8, "the end of the animation"},
    {"TsaIsActive", 0, 3, "the animation unlock"},
};
const float kStill = 2;  // 等事件时动画没在播 / no animation while waiting for its event
enum { kGoalState = 0x130, kLockState = 0x131, kBlend = 0xf8, kPlaying = 3 };  // CNewGameModelAnimation

void LogModel(Mate& mate, void* self) {
    void* model = At<void*>(self, kModel);
    const BYTE* blend = model ? At<const BYTE*>(model, kBlend) : nullptr;
    g_api->log("companion skills:   waiting for %s, %.1f s (%.1f s without animation), %.1f s into the skill; lock %d, wanted %02X, playing %02X -> %02X, flags %02X, state %08X",
               mate.waiting ? mate.waiting->text : "nothing", mate.waited, mate.still, mate.time, model ? At<BYTE>(model, kLockState) : -1, model ? At<BYTE>(model, kGoalState) : 0,
               blend ? blend[2] : 0, blend ? blend[10] : 0, blend ? blend[3] : 0, At<unsigned>(At<void*>(self, kArbiter), kFlags));
}

// 脚本刚问完一次，答案在栈顶 / the script has just asked; the answer is on top of its stack
void Answered(Mate& mate, unsigned name, DWORD& answer) {
    const Wait* wait = nullptr;
    for (const Wait& w : g_waits) if (w.hash == name) wait = &w;
    if (!wait) return;
    if ((answer & 0xff) == wait->done) { mate.waiting = nullptr; return; }
    if (mate.waiting != wait) mate.waiting = wait, mate.waited = mate.still = 0;
    const bool event = wait->done && wait->limit == 8;
    if (mate.waited < (mate.hurry ? 1 : wait->limit) && !(event && mate.still >= kStill)) return;
    g_api->log("companion skills: %s: a wait of the skill did not end, going on", NameOf(mate.who.entity));
    LogModel(mate, mate.who.entity);
    answer = wait->done;
    mate.waiting = nullptr, mate.hurry = true;
}

// 离上次更新的实际秒数；游戏时间可能走得慢，期限不能只靠它。暂停时不算。
// Real seconds since the last update: the game's time can run slower, so the
// limits do not depend on it alone. Pauses do not count.
float Elapsed(Mate& mate, float seconds) {
    const ULONGLONG now = GetTickCount64(), before = mate.clock;
    void* speed = Global(0x808da0);
    mate.clock = now;
    if (speed && At<BYTE>(speed, 0x28)) return 0;
    return std::max(seconds, std::min((now - before) / 1000.0f, 0.25f));
}

void Think(Mate& mate, void* self, float seconds) {
    void* unit = At<void*>(self, kUnit);
    mate.time += seconds;
    mate.healed += seconds;
    mate.wait = std::max(mate.wait - seconds, 0.0f);
    if (mate.phase == kCasting) {
        void* model = At<void*>(self, kModel);
        mate.waited += seconds;
        mate.still = model && At<BYTE>(model, kLockState) == kPlaying ? 0 : mate.still + seconds;
        // 切换键会跳过正在放技能的队友（见 Switch），但前一个角色倒下时游戏仍可能换到它，
        // 这时手柄要等技能结束才恢复。
        // The switch buttons pass over a companion that is using a skill (see
        // Switch). The game can still change to it, as when the character
        // before went down; the controls then come back when the skill ends.
        if (self == Lead()) {
            if (mate.led == 0) g_api->log("companion skills: %s became the player's character while using a skill", NameOf(self));
            mate.led += seconds;
        }
        // 正常的技能不超过十几秒；脚本卡住时中止 / no skill takes this long: the script is stuck
        if (mate.time < 20 && mate.led < 8) return;
        g_api->log("companion skills: %s: the skill did not end, stopped", NameOf(self));
        LogModel(mate, self);
        if (mate.thread) {
            ++At<int>(mate.thread, 4);  // 0x425f40 用掉一个引用 / 0x425f40 uses up one reference
            Fn<void(__thiscall*)(void*, void*)>(0x425f40)(Global(0x808d9c), mate.thread);
        }
        if (model) Fn<BYTE(__thiscall*)(void*)>(0x40f290)(model);
        mate.time = mate.led = 0;
        return;
    }
    const bool free = g_level && self != Lead() && unit && InCombat() && Alive(self) && At<void*>(self, kNode) && *static_cast<BYTE*>(Va(0x74a8b0));
    const short overrides = unit ? At<short>(unit, kOverrides) : 0;
    if (mate.phase == kIdle) {
        if (!free || overrides || mate.wait > 0 || g_gap > 0) return;
        for (const Mate& m : g_mates) if (m.skill && m.phase != kIdle) return;  // 一次一个 / one at a time
        void* target = nullptr;
        mate.slot = Choose(mate, self, &target);
        mate.wait = 0.5f;
        if (mate.slot < 0 || (CanUse(mate.skill, mate.slot) & ~3)) return;  // 1 到 3 只是眼下不行 / 1 to 3: just not now
        Assign(&mate.target, target);
        mate.phase = kPreparing, mate.time = 0, mate.turned = false;
        Override(self, true);  // 停下手里的动作 / stops what it was doing
        return;
    }
    // 准备：站住，转向目标 / stands still and turns to the target
    const Skill& skill = SkillsOf(self)[At<unsigned>(At<void*>(mate.skill, kSkills + mate.slot * 4), kNumber)];
    const bool attack = skill.kind >= kAround && skill.kind <= kSingle;
    if (!free || overrides > 1 || mate.time > 2 || (attack && !Target(mate.target.entity))) return Leave(mate, self, 1);
    Handle me = {self};
    if (attack && !mate.turned) {
        mate.turned = true;
        Fn<BYTE(__cdecl*)(Handle*, Handle*)>(0x4f7890)(&me, &mate.target);
        return;
    }
    if (attack && mate.time < 0.6f && !Fn<BYTE(__cdecl*)(Handle*)>(0x4fb870)(&me)) return;
    if (CanUse(mate.skill, mate.slot)) return;
    if (attack) {
        int count;
        if (Worth(self, skill, mate.target.entity, &count) < kRules[g_level].worth) return Leave(mate, self, 1);
        Face(self, mate.target.entity);
    }
    if (!Use(mate, self)) Leave(mate, self, 2);
}

// 每个角色的技能组件每帧更新（0x4b47a0）/ the skill component of each character, every frame
void(__thiscall* g_skill_update)(void*, void*);
void __fastcall OnSkillUpdate(void* self, void*, void* state) {
    void* skill = static_cast<BYTE*>(self) - 0x18;
    void* entity = At<void*>(skill, kOwner);
    bool member = false;
    for (int i = 0; i < 4; ++i) member |= entity && Member(i) == entity;
    if (!member || !SkillsOf(entity) || !At<void*>(entity, kStats)) return g_skill_update(self, state);

    ++g_updates;
    Mate* mate = nullptr;
    for (Mate& m : g_mates) {
        if (m.skill && m.skill != skill && g_updates - m.seen > 1200) {  // 已离开场景或队伍 / left with its scene, or left the party
            if (m.phase != kIdle && m.who.entity) {
                if (At<BYTE>(m.skill, kInUse)) continue;  // 等技能结束 / until the skill has ended
                Override(m.who.entity, false);
            }
            Forget(m), Assign(&m.who, nullptr), m.skill = nullptr;
        }
        if (m.skill == skill) mate = &m;
    }
    for (Mate& m : g_mates) {
        if (mate || m.skill) continue;
        mate = &m;
        m.skill = skill;
        Assign(&m.who, entity);
        m.wait = 2, m.healed = 100, m.last = -1;
    }
    if (!mate) return g_skill_update(self, state);
    mate->seen = g_updates;
    const float real = Elapsed(*mate, std::clamp(At<float>(state, 0xc), 0.0f, 0.1f));
    const float seconds = std::clamp(At<float>(state, 0xc), 0.0f, 0.1f);
    if (entity == Lead() || !Lead()) g_gap = std::max(g_gap - seconds, 0.0f);

    if (mate->phase == kCasting) {
        if (!At<BYTE>(skill, kInUse) || At<void*>(skill, kThread) != mate->thread) {  // 不是那次技能了 / not that skill any more
            Leave(*mate, entity, kRules[g_level ? g_level : kActive].cooldown);
        } else {
            Keep keep;
            const bool ready = keep.Ready();
            if (ready) keep.Begin();
            g_skill_update(self, state);
            if (ready) keep.End();
            if (!At<BYTE>(skill, kInUse)) return Leave(*mate, entity, kRules[g_level ? g_level : kActive].cooldown);
            return Think(*mate, entity, real);
        }
    }
    g_skill_update(self, state);
    if (seconds > 0 && !At<BYTE>(skill, kInUse)) Think(*mate, entity, seconds);
}

// 玩家按切换键（0x428464、0x428480 处的调用，esi = 队伍）。正在放技能的队友像倒下的
// 队友一样跳过，因为切过去后手柄要到技能结束才有反应；没有别人可换就不换。
// The player's switch buttons (the calls at 0x428464 and 0x428480, esi = the
// party). A companion that is using a skill is passed over like one that is
// down, since its controls would stay off until the skill ends. With nobody
// else to change to, nothing happens.
BYTE* g_passed_over;  // 临时改过标志的 CCharacterArbiter / whose flags were changed for the call
bool __cdecl BeforeSwitch() {
    void* casting = nullptr;
    for (Mate& m : g_mates) {
        if (!m.skill || !m.who.entity) continue;
        if (m.phase == kPreparing) Leave(m, m.who.entity, 1);  // 还没放，先还回去 / not used yet: given back first
        if (m.phase == kCasting && At<BYTE>(m.skill, kInUse)) casting = m.who.entity;
    }
    g_passed_over = nullptr;
    if (!casting || casting == Lead() || !At<void*>(casting, kArbiter)) return true;
    bool others = false;
    for (int i = 0; i < 4; ++i) {
        void* m = Member(i);
        others |= m && m != Lead() && m != casting && !Flagged(m, kDying | kDead | kConcussed);
    }
    if (!others) return false;
    BYTE* arbiter = At<BYTE*>(casting, kArbiter);
    if (!(At<unsigned>(arbiter, kFlags) & kConcussed)) At<unsigned>(arbiter, kFlags) |= kConcussed, g_passed_over = arbiter;
    return true;
}
void __cdecl AfterSwitch() {
    if (g_passed_over) At<unsigned>(g_passed_over, kFlags) &= ~static_cast<unsigned>(kConcussed);
    g_passed_over = nullptr;
}
void *g_switch_back, *g_switch_on;  // 0x423f60, 0x424060
#define SWITCH_HOOK(name, original) \
    __declspec(naked) void name() { \
        __asm { pushad } \
        __asm { call BeforeSwitch } \
        __asm { test al, al } \
        __asm { popad } \
        __asm { jz done } \
        __asm { call original } \
        __asm { pushad } \
        __asm { call AfterSwitch } \
        __asm { popad } \
        __asm { done: ret } \
    }
SWITCH_HOOK(SwitchBack, g_switch_back)
SWITCH_HOOK(SwitchOn, g_switch_on)
#undef SWITCH_HOOK

// 每个 AI 单位每帧更新（0x4ede00）；记下敌人 / each unit, every frame: remembers the enemies
void(__thiscall* g_unit_update)(void*, void*);
void __fastcall OnUnitUpdate(void* self, void*, void* state) {
    void* unit = static_cast<BYTE*>(self) - 0x18;
    void* entity = At<void*>(unit, kOwner);
    const int type = At<int>(unit, kUnitType);
    if (g_level && entity && type >= kGeneral && type <= kBoss) {
        Enemy* place = nullptr;
        for (Enemy& e : g_enemies) {
            if (e.who.entity == entity) { place = &e; break; }
            if (!place && (!e.who.entity || g_updates - e.seen > 1200)) place = &e;
        }
        if (place) {
            if (place->who.entity != entity) Assign(&place->who, entity);
            place->type = type, place->seen = g_updates;
        }
    }
    g_unit_update(self, state);
}

// ------------------------------------------------------------ 技能脚本 / the scripts of the skills

// 队友的技能脚本里跳过这些调用。'|' 后面是参数类型，P 是有引用计数的指针。
// Calls that are skipped in the script of a companion's skill. The letters
// after '|' are the arguments; P is a pointer with a reference count.
struct Skipped { const char* name; float result; unsigned hash; } g_skipped[] = {
    {"SetSpeedEffect|N"}, {"DisableGamepad"}, {"EnableGamepad"}, {"SetControlFilterNone"}, {"SetControlFilterAll"},
    // 选方向的等待 / the wait for a direction
    {"StartNonTargetedSkill|P"}, {"StartNonTargetedSkill|PB"}, {"StartConeTargetedSkill|P"}, {"StartLineTargetedSkill|P"}, {"StartCircleTargetedSkill|P"},
    {"EnableSkillTargettingMode|B"}, {"ShouldSkillTargettingModeBeActive"}, {"StartSkillTargetting|N"}, {"EndSkillTargetting"},
    {"PlayLineSkillTargettingEffect|P", -1}, {"SetTurnRate3rdPerson|PN"},
    // 镜头和画面 / camera and picture
    {"IsSpecialAttackCamEnabled"}, {"IsCameraPlaying"}, {"IsCameraPlaying|R"}, {"SetRenderCamera|S"}, {"SetMotionBlur|N"}, {"AddLightColourEffect|NNN"}, {"RemoveLightEffect|N"},
    {"FadeBattleScores|NNN"}, {"FadeInBattleScores"}, {"StatDisplayEnable|B"},
    // 玩家的移动、震动、提示音 / the player's movement, rumble, voice cues
    {"SetMovementMode|N"}, {"SetDirectMoveSpeed|N"}, {"StopRumble"}, {"Speech_StopPlayerHelp"}, {"PlaySpotCue|S"},
};
unsigned g_lock, g_tagged, g_release;

unsigned Hash(const char* text) {
    unsigned h = 0x811c9dc5;
    for (; *text; ++text) h = (h ^ static_cast<unsigned>(*text >= 'A' && *text <= 'Z' ? *text + 32 : *text)) * 0x1000193;
    return h;
}

// 脚本线程 / a script's thread
enum { kPc = 0xc, kStack = 0x1c, kTop = 0x20, kRoom = 0x24, kItems = 0x28 };
DWORD Pop(void* thread) {
    DWORD*& top = At<DWORD*>(thread, kTop);
    --At<int>(thread, kItems);
    return *top++;
}
void Release(void* object) {
    if (!object || --At<int>(object, 4)) return;
    void** table = At<void**>(object, 0);
    reinterpret_cast<void(__thiscall*)(void*)>(table[1])(object);
    reinterpret_cast<void(__thiscall*)(void*, int)>(At<void**>(object, 0)[0])(object, 1);
}
void Push(void* thread, float value) {
    if (At<int>(thread, kItems) == At<int>(thread, kRoom)) {
        void* fn = Va(0x5c6390);
        void* stack = &At<BYTE>(thread, kStack);
        const int room = At<int>(thread, kRoom) * 2;
        __asm {
            push esi
            push edi
            push ebx
            mov esi, stack
            mov eax, room
            call fn
            pop ebx
            pop edi
            pop esi
        }
    }
    ++At<int>(thread, kItems);
    *--At<float*>(thread, kTop) = value;
}

Mate* CasterOf(void* thread) {
    for (Mate& m : g_mates) {
        if (m.skill && m.phase == kCasting && m.thread && At<void*>(m.thread, 0) == thread) return &m;
    }
    return nullptr;
}
bool Ours(void* thread) { return g_starting || CasterOf(thread); }
unsigned NameAt(void* thread) { return At<unsigned>(At<void*>(Global(0x7c310c), 0x14), At<unsigned>(thread, kPc)); }

bool Skip(void* thread, unsigned name, bool method) {
    for (const Skipped& s : g_skipped) {
        if (s.hash != name) continue;
        At<unsigned>(thread, kPc) += 4;
        if (method) Release(reinterpret_cast<void*>(Pop(thread)));
        const char* types = strchr(s.name, '|');
        for (size_t i = types ? strlen(types) - 1 : 0; i > 0; --i) {  // 最后一个参数在最上面 / the last one is on top
            const DWORD value = Pop(thread);
            if (types[i] == 'P') Release(reinterpret_cast<void*>(value));
        }
        Push(thread, s.result);
        return true;
    }
    return false;
}

using Op = int(__thiscall*)(void*);
Op g_call, g_method, g_start;

// 执行一步，并记下脚本让施放者停用了几次自动控制 / one step; counts the overrides the script puts on its caster
// name：调用的函数，用来发现等不到的事 / name: what is called, to notice waits that never end
int Run(Op op, void* thread, unsigned name) {
    Mate* mate = CasterOf(thread);
    void* unit = mate && mate->who.entity ? At<void*>(mate->who.entity, kUnit) : nullptr;
    if (!unit) return op(thread);
    const int before = At<short>(unit, kOverrides);
    const int result = op(thread);
    if (mate->phase != kCasting || !mate->who.entity) return result;
    mate->extra += At<short>(unit, kOverrides) - before;
    if (!result && name && At<int>(thread, kItems) > 0) Answered(*mate, name, *At<DWORD*>(thread, kTop));
    return result;
}

int __fastcall OnCall(void* thread) {
    const unsigned name = Ours(thread) ? NameAt(thread) : 0;
    if (name) {
        if (Skip(thread, name, false)) return 0;
        // 没有播放过的特效（-1）/ the effect that was not played (-1)
        if (name == g_release && At<float>(At<void*>(thread, kTop), 0) == -1) {
            At<unsigned>(thread, kPc) += 4;
            Pop(thread);
            Push(thread, 0);
            return 0;
        }
    }
    return Run(g_call, thread, name);
}

int __fastcall OnMethod(void* thread) {
    if (!Ours(thread)) return g_method(thread);
    const unsigned name = NameAt(thread);
    if (Skip(thread, name, true)) return 0;
    if (name == g_lock) At<DWORD>(At<void*>(thread, kTop), 4) = 0;  // TsaLock(false)：不隐藏界面 / does not hide the HUD
    if (name == g_tagged) {
        // 单体技能的目标，原本由玩家选 / the target the player would have picked
        const Mate* mate = CasterOf(thread);
        for (const Mate& m : g_mates) if (!mate && g_starting && m.skill && m.phase == kPreparing) mate = &m;
        if (mate) {
            void*& picked = *static_cast<void**>(Va(0x7c3b44));
            void* const before = picked;
            picked = mate->target.entity;
            const int result = g_method(thread);
            picked = before;
            return result;
        }
    }
    return Run(g_method, thread, name);
}

// 另开一个脚本线程：名字、参数个数 / starts another script: its name, the number of arguments
int __fastcall OnStart(void* thread) {
    static const unsigned fade = Hash("FadeInBattleScores");
    if (!Ours(thread) || NameAt(thread) != fade) return g_start(thread);
    At<unsigned>(thread, kPc) += 8;
    return 0;
}

// ------------------------------------------------------------ 安装 / installation

bool Expect(bool ok, unsigned at) {
    if (ok) return true;
    const BYTE* p = static_cast<BYTE*>(Va(at));
    g_api->log("companion skills: unexpected game code at %08X: %02X %02X %02X %02X %02X %02X", at, p[0], p[1], p[2], p[3], p[4], p[5]);
    return false;
}
bool Is(unsigned at, std::initializer_list<int> code) {
    const BYTE* p = static_cast<BYTE*>(Va(at));
    bool ok = true;
    for (int b : code) ok &= b < 0 || *p == b, ++p;
    return Expect(ok, at);
}

bool Install() {
    struct { unsigned slot, code; void* hook; void** old; } const hooks[] = {
        {0x6cbae0, 0x4b47a0, &OnSkillUpdate, reinterpret_cast<void**>(&g_skill_update)},
        {0x6d4974, 0x4ede00, &OnUnitUpdate, reinterpret_cast<void**>(&g_unit_update)},
        {0x723fa0, 0x5c4970, &OnCall, reinterpret_cast<void**>(&g_call)},
        {0x723fa4, 0x5c4b10, &OnMethod, reinterpret_cast<void**>(&g_method)},
        {0x723fa8, 0x5c4d30, &OnStart, reinterpret_cast<void**>(&g_start)},
    };
    bool ok = true;
    for (const auto& h : hooks) ok &= Expect(At<void*>(Va(h.slot), 0) == Va(h.code), h.slot);
    // 玩家切换角色的两处调用 / the two calls that switch the player's character
    struct { unsigned at, code; void* hook; void** old; } const calls[] = {
        {0x428464, 0x423f60, &SwitchBack, &g_switch_back},
        {0x428480, 0x424060, &SwitchOn, &g_switch_on},
    };
    for (const auto& c : calls) {
        const BYTE* p = static_cast<BYTE*>(Va(c.at));
        ok &= Expect(p[0] == 0xe8 && p + 5 + At<int>(const_cast<BYTE*>(p), 1) == Va(c.code), c.at);
    }
    // 只核对用到的代码 / only code that is used here
    ok &= Is(0x401750, {0x8b, 0x08, 0x85, 0xc9, 0x74, 0x35});              // 弱引用 / weak reference
    ok &= Is(0x4b4810, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8});              // Use
    ok &= Is(0x4b483c, {0x83, 0xa0, 0xd0, 0x01, 0, 0, 0xfd});              // 按键 / buttons
    ok &= Is(0x4b4848, {0xff, 0x40, 0x30});
    ok &= Is(0x4b493c, {0xd9, 0x58, 0x70});
    ok &= Is(0x4b4944, {0xff, 0x46, 0x54, 0xe8});                          // 界面 / HUD
    ok &= Is(0x4b4b6d, {0x80, 0x88, 0x18, 0x0a, 0, 0, 0x08});              // 有技能在用 / a skill is in use
    ok &= Is(0x4b4bc0, {0x80, 0x3d});                                      // 能否使用 / can it be used
    ok &= Is(0x4b47aa, {0x80, 0x7e, 0x54, 0x00});
    ok &= Is(0x423783, {0x8b, 0x49, 0x50, 0xf7, 0xc1, 0, 0x80, 0, 0});     // 能否换到这个角色 / can be switched to
    ok &= Is(0x423796, {0xf7, 0xc1, 0, 0, 0x01, 0});
    ok &= Is(0x4ef98e, {0x66, 0x83, 0xb8, 0x6a, 0x01, 0, 0, 0});           // 切换时停掉手柄 / the controls when switching
    ok &= Is(0x4da2a7, {0x53, 0x8b, 0x58, 0x0c});                          // 学会了没有 / learned
    ok &= Is(0x49e584, {0x80, 0x7e, 0x41, 0x00});
    ok &= Is(0x49e5e3, {0x80, 0x7e, 0x41, 0x00});
    ok &= Is(0x422c40, {0x80, 0x79, 0x54, 0x00});                          // 震动 / rumble
    ok &= Is(0x4ebfb0, {0x8b, 0x41, 0x10, 0x8b, 0x40, 0x4c});              // 战术 / tactic
    ok &= Is(0x4f60d0, {0x8b, 0x44, 0x24, 0x04, 0x85, 0xc0});
    ok &= Is(0x4f60e8, {0x6a, 0x01});
    ok &= Is(0x4f6100, {0x8b, 0x44, 0x24, 0x04, 0x85, 0xc0});
    ok &= Is(0x4f6118, {0x6a, 0x00});
    ok &= Is(0x4f7890, {0x8b, 0x44, 0x24, 0x04, 0x83, 0xec, 0x34});        // 转向目标 / turn to the target
    ok &= Is(0x4fb870, {0x8b, 0x44, 0x24, 0x04, 0x85, 0xc0});
    ok &= Is(0x4b6e50, {0x83, 0xec, 0x1c, 0x80, 0x7f, 0x4a, 0x06, 0x56});
    ok &= Is(0x4b9e00, {0x8b, 0x0d});                                      // 技能目标 / target of a skill
    ok &= Expect(At<void*>(Va(0x4b9e00), 2) == Va(0x7c3b44), 0x4b9e00);
    ok &= Is(0x425f40, {0x8b, 0x44, 0x24, 0x04, 0x57});                    // 中止脚本 / stop a script
    ok &= Is(0x40f290, {0x8b, 0xc1, 0x51, 0x6a, 0x02});
    ok &= Is(0x43aef0, {0x8a, 0x81, 0x31, 0x01, 0, 0});                    // 动画锁的状态 / state of the animation lock
    ok &= Is(0x40f2d0, {0x33, 0xc0, 0x80, 0xb9, 0x31, 0x01, 0, 0, 0x03});
    ok &= Is(0x4e23eb, {0x8b, 0x96, 0xf8, 0, 0, 0, 0x8a, 0x86, 0x30, 0x01, 0, 0, 0x38, 0x42, 0x02});
    ok &= Is(0x427480, {0x8a, 0x41, 0x28, 0xc3});                          // 暂停 / paused
    ok &= Is(0x5c6390, {0x57, 0x8b, 0xf8, 0x85, 0xff});                    // 脚本的栈 / the stack of a script
    ok &= Is(0x5c45b0, {0xff, 0x49, 0x28, 0x83, 0x41, 0x20, 0x04});
    ok &= Is(0x401680, {0x80, 0x3a, 0x00, 0x56, 0xbe, 0xc5, 0x9d, 0x1c, 0x81});  // 名字的散列 / hash of a name
    if (!ok) return false;

    for (Skipped& s : g_skipped) s.hash = Hash(s.name);
    for (Wait& w : g_waits) w.hash = Hash(w.name);
    g_lock = Hash("TsaLock|B"), g_tagged = Hash("GetSkillTargettingModeTarget"), g_release = Hash("ReleaseSfx|N");
    for (const auto& h : hooks) *h.old = Va(h.code);
    for (int i = 0; i < 5; ++i) {
        if (g_api->write_memory(Va(hooks[i].slot), &hooks[i].hook, 4)) continue;
        while (i--) g_api->write_memory(Va(hooks[i].slot), hooks[i].old, 4);
        return false;
    }
    for (int i = 0; i < 2; ++i) {
        *calls[i].old = Va(calls[i].code);
        BYTE* p = static_cast<BYTE*>(Va(calls[i].at));
        const int distance = static_cast<int>(static_cast<BYTE*>(calls[i].hook) - p - 5);
        if (g_api->write_memory(p + 1, &distance, 4)) continue;
        while (i--) {
            BYTE* q = static_cast<BYTE*>(Va(calls[i].at));
            const int before = static_cast<int>(static_cast<BYTE*>(Va(calls[i].code)) - q - 5);
            g_api->write_memory(q + 1, &before, 4);
        }
        for (const auto& h : hooks) g_api->write_memory(Va(h.slot), h.old, 4);
        return false;
    }
    return true;
}

void __cdecl OnOption(int value, void*) { g_level = std::clamp(value, 0, 2); }

// 汉化模组带中文字体；字间空格供游戏换行 / the Chinese mod brings the font; the game wraps at spaces
bool Chinese() {
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    if (_snwprintf_s(dir, _TRUNCATE, L"%lsSudekiFix\\mods\\zh-CN\\", g_api->game_dir) < 0) return false;
    if (_snwprintf_s(path, _TRUNCATE, L"%lssudekifix_lang.ini", dir) < 0 || GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return false;
    return _snwprintf_s(path, _TRUNCATE, L"%lsmod.ini", dir) >= 0 && GetPrivateProfileIntW(L"Mod", L"Enabled", 1, path);
}

void AddOptions() {
    const bool zh = Chinese();
    static const wchar_t* const kLevels[2][3] = {{L"Off", L"Conservative", L"Active"}, {L"关", L"保 守", L"积 极"}};
    SudekiFixOption o = {sizeof(o)};
    o.key = "CompanionSkills";
    o.name = zh ? L"队 友 使 用 技 能" : L"Companions Use Skills";
    o.info = zh ? L"战 斗 中 队 友 自 己 放 已 学 会 的 技 能， 照 常 消 耗 SP。 保 守： 多 留 SP， 敌 人 多 或 较 强 时 才 用。"
                : L"In combat companions use skills they have learned, at the usual SP cost. Conservative saves more SP.";
    o.max = 2;
    o.step = 1;
    o.default_value = kActive;
    o.labels = kLevels[zh];
    o.changed = &OnOption;
    g_api->add_option(g_api, &o);
}

}  // namespace

extern "C" __declspec(dllexport) BOOL __cdecl SudekiFixModInit(const SudekiFixApi* api) {
    if (api->api_version != SUDEKIFIX_API_VERSION || !SUDEKIFIX_HAS(api, set_int)) {
        api->log("companion skills: SudekiFix 0.10.1 or later is needed");
        return FALSE;
    }
    g_api = api;
    g_level = std::clamp(api->get_int(api, "CompanionSkills", kActive), 0, 2);
    if (!Install()) {
        api->log("companion skills: OFF, nothing changed. Another mod or game version changed the code named above");
        return FALSE;
    }
    AddOptions();
    api->log("companion skills 1.3: ready, level %d", g_level);
    return TRUE;
}
