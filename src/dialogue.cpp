// Conversations, one press at a time.
//
// In the original a press while a line is being written speeds up the text,
// cuts the voice and sets a flag that does the same to every line after it,
// so one press runs through the rest of the conversation. Here the first
// press shows the whole line and keeps it; the next one goes on to the next
// line. A line nobody presses a button on still goes on by itself.
//
// A kept line is one the game takes for unfinished: one letter more than it
// has, half of it written, in a mode that never writes. Whoever waits for the
// line, conversation or script, then waits for the player. Meanwhile the
// dialogue is in the state the game has for "press to continue", with its
// prompt and scrolling.
#include "dialogue.hpp"

#include <algorithm>

#include "game.hpp"

namespace sfx {
namespace {

template <typename T>
T& At(void* object, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(object) + offset); }
template <typename T>
T& Global(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }

// UILayerDialog
constexpr size_t kActive = 0x2c;      // 2: on screen
constexpr size_t kState = 0x4c;
constexpr size_t kLabelCount = 0x74;
constexpr size_t kLabels = 0x7c;      // newest first
constexpr size_t kArrows = 0x544;     // the two scroll arrows
constexpr size_t kFlags = 0x6b8;
constexpr size_t kWaitFlags = 0x6b9;
enum State { kWriting = 2, kWritingAnswer = 4, kPressToClose = 5, kPressToAnswer = 6, kPressToGoOn = 7 };
constexpr BYTE kPressed = 4, kPressedBits = 0xc;       // button down: later presses do not count
constexpr BYTE kQuestionFollows = 0x20, kEndFollows = 0x40;
constexpr BYTE kScriptWaits = 2;                       // in kWaitFlags

// A text of the dialogue
constexpr size_t kMode = 8;
constexpr size_t kOffset = 0x1c, kOffsetWanted = 0x20;
constexpr size_t kWritten = 0x30;     // float
constexpr size_t kLetters = 0x34;     // int
constexpr int kFast = 2, kKept = 3;   // the game only writes in modes 0 to 2

// CSpeech
constexpr size_t kSpeechState = 0xc8;  // 2: nothing spoken
constexpr size_t kSpeechTime = 0xcc, kSpeechLength = 0xd0;

// Input events of a layer
constexpr int kDown = 5;

using Input_t = bool(__thiscall*)(void*, int, int, int);
using Update_t = void(__thiscall*)(void*, float);
Input_t o_Input;
Update_t o_Update;
void* g_passed;  // the line the player went on from, until something follows it
bool g_prompt;   // the state "press to continue" is for a kept line

void* Newest(void* dialog) { return At<int>(dialog, kLabelCount) > 0 ? *At<void**>(dialog, kLabels) : nullptr; }
bool Kept(void* text) { return text && At<int>(text, kMode) == kKept; }
bool BeingWritten(void* text) { return text && !Kept(text) && At<float>(text, kWritten) < static_cast<float>(At<int>(text, kLetters)); }

void Keep(void* text) {
    const int letters = At<int>(text, kLetters)++;
    At<float>(text, kWritten) = static_cast<float>(letters) + 0.5f;
    At<int>(text, kMode) = kKept;
}

void Finish(void* text) {
    if (Kept(text)) --At<int>(text, kLetters);
    At<float>(text, kWritten) = static_cast<float>(At<int>(text, kLetters));
    At<int>(text, kMode) = kFast;
}

void EndScrolling(void* dialog) {
    for (int i = 0; i < At<int>(dialog, kLabelCount); ++i) {
        void* text = At<void**>(dialog, kLabels)[i];
        At<float>(text, kOffset) = At<float>(text, kOffsetWanted);
    }
}

void GoOn(void* text) {
    if (void* speech = Global<void*>(game::kSpeech); speech && At<int>(speech, kSpeechState) != 2) {
        reinterpret_cast<void(__thiscall*)(void*)>(GameAddr(game::kSpeechStop))(speech);
    }
    g_passed = text;
}

// A press the player made earlier, or one that only leaves a state.
void Press(void* dialog) {
    const BYTE held = At<BYTE>(dialog, kFlags) & kPressedBits;
    At<BYTE>(dialog, kFlags) &= ~kPressedBits;
    o_Input(dialog, kDown, 0, 0);
    At<BYTE>(dialog, kFlags) = static_cast<BYTE>((At<BYTE>(dialog, kFlags) & ~kPressedBits) | held);
}

void ShowPrompt(void* dialog) {
    for (int i = 0; i < 2; ++i) {
        void* arrow = At<void*>(dialog, kArrows + i * 4);
        At<int>(arrow, 0x1c) = 0;
        reinterpret_cast<void(__thiscall*)(void*)>((*static_cast<void***>(arrow))[5])(arrow);
    }
    At<int>(dialog, kState) = kPressToGoOn;
}

bool __fastcall My_Input(void* dialog, void*, int event, int button, int param) {
    const int state = At<int>(dialog, kState);
    BYTE& flags = At<BYTE>(dialog, kFlags);
    const bool press = event == kDown && (button == 0 || button == 2) && !(flags & kPressed);
    void* text = Newest(dialog);
    if (!press || (state != kWriting && state != kWritingAnswer && state != kPressToGoOn)) return o_Input(dialog, event, button, param);
    if (state == kPressToGoOn) {
        if (Kept(text)) Finish(text);
        GoOn(text);
        return o_Input(dialog, event, button, param);
    }
    flags |= kPressedBits;
    if (At<bool>(Global<void*>(game::kUi), 0x60)) return false;  // the original ignores it too
    if (BeingWritten(text)) {
        // Where the game waits for a press after the line anyway, it does so itself.
        const bool waits = (flags & (kQuestionFollows | kEndFollows)) || (At<BYTE>(dialog, kWaitFlags) & kScriptWaits);
        if (waits || state == kWritingAnswer) Finish(text);
        else Keep(text);
        EndScrolling(dialog);
    } else if (text && state == kWriting) {
        if (Kept(text)) Finish(text);
        GoOn(text);
    }
    return false;
}

void __fastcall My_Update(void* dialog, void*, float seconds) {
    o_Update(dialog, seconds);
    if (At<int>(dialog, kActive) != 2) return;
    void* text = Newest(dialog);
    const int state = At<int>(dialog, kState);
    if (Kept(text)) {
        if (state == kWriting) {  // the update has moved a long text into view
            EndScrolling(dialog);
            ShowPrompt(dialog);
        }
        // The line is not over for the speech either: its end gives control
        // back to the player.
        void* speech = Global<void*>(game::kSpeech);
        if (speech && At<int>(speech, kSpeechState) != 2) {
            const float last = std::max(0.0f, At<float>(speech, kSpeechLength) - std::max(0.25f, 2 * seconds));
            At<float>(speech, kSpeechTime) = std::min(At<float>(speech, kSpeechTime), last);
        }
        g_passed = nullptr;
        g_prompt = true;
        return;
    }
    if (state != kPressToGoOn) g_prompt = false;
    // The line was taken away, or another came, while it was kept.
    if (g_prompt) {
        g_prompt = false;
        for (int i = 0; i < At<int>(dialog, kLabelCount); ++i) {
            if (void* old = At<void**>(dialog, kLabels)[i]; Kept(old)) Finish(old);
        }
        Press(dialog);
        return;
    }
    if (!g_passed) return;
    if (text != g_passed) {
        g_passed = nullptr;
    } else if (state == kPressToClose || state == kPressToAnswer || state == kPressToGoOn) {
        g_passed = nullptr;  // the player has already pressed for this line
        Press(dialog);
    }
}

}  // namespace

void InstallDialogue() {
    if (!CheckDialogueCode()) return;
    void* table = reinterpret_cast<void*>(GameAddr(game::kDialogVtable));
    o_Input = reinterpret_cast<Input_t>(HookVtable(&table, 11, reinterpret_cast<void*>(&My_Input)));
    o_Update = reinterpret_cast<Update_t>(HookVtable(&table, 2, reinterpret_cast<void*>(&My_Update)));
    Log("dialogue: one press finishes a line, the next goes on");
}

}  // namespace sfx
