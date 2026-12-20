// Offline check of conversations (src/dialogue.cpp) and of the conditions for
// "the player is in control" (src/mainloop.cpp).
//   build\dialogue_test.exe <path to SUDEKI.exe>
// Maps the game's image. Input, update, writing of the text, IsTalking and
// Stop are the game's own code, first as they are and then with the patch.
// The voice and the conversation that starts the next line are stand-ins.
#include <cstdio>
#include <cstring>
#include <vector>

#include "../src/camera.hpp"
#include "../src/dialogue.hpp"
#include "../src/game.hpp"
#include "../src/mainloop.hpp"

namespace sfx {
void LoadKeyMap(const std::wstring&) {}
static int g_camera_updates;
void UpdateCamera() { ++g_camera_updates; }
}
using namespace sfx;

static int g_failed = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

template <typename T>
static T& Game(uintptr_t va) { return *reinterpret_cast<T*>(GameAddr(va)); }
template <typename T>
static T& At(void* p, size_t ofs) { return *reinterpret_cast<T*>(static_cast<BYTE*>(p) + ofs); }
static void Writable(uintptr_t va, size_t n) {
    DWORD old;
    VirtualProtect(reinterpret_cast<void*>(GameAddr(va)), n, PAGE_EXECUTE_READWRITE, &old);
}
static void Jump(uintptr_t va, void* to) {
    Writable(va, 5);
    Game<BYTE>(va) = 0xE9;
    Game<int>(va + 1) = static_cast<int>(reinterpret_cast<uintptr_t>(to) - GameAddr(va) - 5);
}

// ------------------------------------------------------------------ stand-ins
static int g_crash_line;
static LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    printf("CRASH at %08X after line %d\n", static_cast<unsigned>(reinterpret_cast<uintptr_t>(e->ExceptionRecord->ExceptionAddress) - g_image_base + game::kImageBase), g_crash_line);
    fflush(stdout);
    ExitProcess(3);
}
static bool g_voice;                 // the sound is playing
static double g_height = 20;         // of the text written so far
static int g_closed, g_answers;
static bool __cdecl PlayingStub() { return g_voice; }
static void __stdcall StopSoundStub(int) { g_voice = false; }
static double __cdecl HeightStub() { return g_height; }
static void __fastcall ArrowTextureStub(int, int, int) {}
static void __fastcall PartStub(void*) {}
static void __fastcall CloseStub(void* dialog) {
    ++g_closed;
    At<int>(dialog, 0x4c) = 1;
}
static void __stdcall AnswersStub(void*) { ++g_answers; }

alignas(8) static BYTE g_dialog[0x700], g_speech[0x500], g_ui[0x200], g_scene[0x200], g_parts[3][0x100], g_sound[0x10];
static std::vector<BYTE*> g_texts;

static void AddText(int letters) {
    BYTE* text = static_cast<BYTE*>(calloc(1, 0xf4));
    At<int>(text, 8) = (g_dialog[0x6b8] & 1) * 2;
    At<int>(text, 0x34) = letters;
    At<float>(text, 0x28) = 20;
    g_texts.insert(g_texts.begin(), text);
    At<int>(g_dialog, 0x74) = static_cast<int>(g_texts.size());
    At<void*>(g_dialog, 0x7c) = g_texts.data();
}
static void ClearTexts() {
    for (BYTE* t : g_texts) free(t);
    g_texts.clear();
    At<int>(g_dialog, 0x74) = 0;
}

static bool Talking() { return reinterpret_cast<bool(__thiscall*)(void*)>(GameAddr(0x4155e0))(g_speech); }

// CSpeech::ActivateLine: refuses while something is spoken; ends the line at
// once after a press in the original.
static bool StartLine(int letters, float seconds) {
    if (Talking()) return false;
    At<int>(g_speech, 0xc8) = 1;
    At<float>(g_speech, 0xcc) = 0;
    At<float>(g_speech, 0xd0) = seconds;
    g_voice = seconds > 0;
    AddText(letters);
    if (g_speech[0x47b]) reinterpret_cast<void(__thiscall*)(void*)>(GameAddr(game::kSpeechStop))(g_speech);
    return true;
}

static int g_line, g_lines;     // of the conversation
static bool g_ended;
static float g_dt = 1 / 60.0f;

static void Send(int event, int button = 0) {
    void** table = *reinterpret_cast<void***>(g_dialog);
    reinterpret_cast<bool(__thiscall*)(void*, int, int, int)>(table[11])(g_dialog, event, button, 0);
}
static void Tap(int button = 0) { Send(5, button), Send(6, button); }

static void Frame() {
    void** table = *reinterpret_cast<void***>(g_dialog);
    reinterpret_cast<void(__thiscall*)(void*, float)>(table[2])(g_dialog, g_dt);
    for (BYTE* t : g_texts) reinterpret_cast<void(__thiscall*)(void*, float)>(GameAddr(0x5223f0))(t, g_dt);
    if (At<int>(g_speech, 0xc8) != 2) {
        float& time = At<float>(g_speech, 0xcc);
        time += g_dt;
        if (time >= At<float>(g_speech, 0xd0)) g_voice = false, At<int>(g_speech, 0xc8) = 2;
    }
    if (g_line && !Talking()) {
        if (g_line < g_lines) {
            ++g_line;
            CHECK(StartLine(60, 5));
        } else if (!g_ended) {
            g_ended = true;
            reinterpret_cast<void(__cdecl*)()>(GameAddr(0x4a4690))();  // UIDialogEndConversation
        }
    }
}
static void Frames(int n) { while (n--) Frame(); }
static void Seconds(float s) { Frames(static_cast<int>(s / g_dt)); }

static void Begin(int lines) {
    ClearTexts();
    At<int>(g_dialog, 0x4c) = 2;
    g_dialog[0x6b8] = 0x80;
    g_dialog[0x6b9] = 0;
    g_speech[0x47b] = 0;
    At<int>(g_speech, 0xc8) = 2;
    At<int>(g_parts[1], 0x1c) = At<int>(g_parts[2], 0x1c) = 2;
    g_height = 20;
    g_voice = false;
    g_line = 1, g_lines = lines, g_ended = false, g_closed = g_answers = 0;
    CHECK(StartLine(60, 5));
    Frames(10);  // 5 of 60 letters
}
static int Letters() { return static_cast<int>(At<float>(g_texts[0], 0x30)); }  // drawn
static int State() { return At<int>(g_dialog, 0x4c); }

#pragma warning(disable : 4740)
// The game's own call in the main loop.
static int MainLoopPeek() {
    void* peek = Game<void*>(0x69a1fc);
    const uintptr_t caller = GameAddr(0x68dbef);
    int result;
    __asm {
        push edi
        push after
        push 1
        push 0
        push 0
        push 0
        push 0
        mov edi, peek
        jmp call_it
    after:
        mov result, eax
        pop edi
        jmp done
    call_it:
        jmp caller
    done:
    }
    return result;
}

static BOOL WINAPI PeekStub(LPMSG, HWND, UINT, UINT, UINT) { return 0x55; }

int wmain(int argc, wchar_t** argv) {
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP dialogue: pass the path of SUDEKI.exe\n");
        return 2;
    }
    SetUnhandledExceptionFilter(OnCrash);
    g_cfg.log = 0;
    g_image_base = reinterpret_cast<uintptr_t>(image);

    Jump(0x68e970, reinterpret_cast<void*>(&PlayingStub));
    Jump(0x68ade0, reinterpret_cast<void*>(&StopSoundStub));
    Jump(0x523040, reinterpret_cast<void*>(&HeightStub));
    Jump(0x55c070, reinterpret_cast<void*>(&ArrowTextureStub));
    Jump(0x4a3020, reinterpret_cast<void*>(&AnswersStub));
    Writable(game::kDialogVtable, 80);
    Game<void*>(game::kDialogVtable + 12 * 4) = reinterpret_cast<void*>(&CloseStub);
    static void* part_table[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, reinterpret_cast<void*>(&PartStub)};
    for (int i = 0; i < 3; ++i) {
        At<void*>(g_parts[i], 0) = part_table;
        At<void*>(g_dialog, 0x540 + i * 4) = g_parts[i];
    }
    At<uintptr_t>(g_dialog, 0) = GameAddr(game::kDialogVtable);
    At<void*>(g_dialog, 0x44) = g_scene;
    At<int>(g_dialog, 0x2c) = 2;
    At<float>(g_dialog, 0x58) = At<float>(g_dialog, 0x5c) = 1;
    At<void*>(g_speech, 0x3e0) = g_sound;
    for (uintptr_t va : {game::kDialog, game::kSpeech, game::kUi, uintptr_t{0x736cf0}}) Writable(va, 4);
    Game<void*>(game::kDialog) = g_dialog;
    Game<void*>(game::kSpeech) = g_speech;
    Game<void*>(game::kUi) = g_ui;

    // The original: one press and the rest of the conversation runs through.
    g_crash_line = __LINE__;
    Begin(4);
    CHECK(Letters() == 5 && g_line == 1);
    Tap();
    Seconds(1);
    CHECK(g_line == 4 && Letters() == 60 && g_ended && State() == 5);

    CHECK(CheckDialogueCode());
    InstallDialogue();
    CHECK(Game<uintptr_t>(0x6cb2e0) != GameAddr(0x4a3250) && Game<uintptr_t>(0x6cb2bc) != GameAddr(0x4a2ca0));

    for (int button : {0, 2}) {
        // One press: the whole line at once, the voice goes on, and it stays.
        g_crash_line = __LINE__;
        Begin(4);
        Tap(button);
        Frame();
        CHECK(g_line == 1 && Letters() == 60 && g_voice && State() == 7);
        CHECK(At<int>(g_parts[1], 0x1c) == 0 && At<int>(g_parts[2], 0x1c) == 0);  // scrolling, as when the game waits
        Seconds(30);
        CHECK(g_line == 1 && Letters() == 60 && Talking() && State() == 7 && g_texts.size() == 1);
        CHECK(At<int>(g_speech, 0xc8) == 1 && At<float>(g_speech, 0xcc) < 5);
        // The next press: the next line, written at the normal speed.
        Tap(button);
        Frames(3);
        CHECK(g_line == 2 && g_texts.size() == 2 && Letters() < 5 && g_voice && State() == 2);
        CHECK(At<int>(g_parts[1], 0x1c) == 2 && At<int>(g_texts[1], 0x34) == 60 && At<float>(g_texts[1], 0x30) == 60);
        Frames(10);
        CHECK(g_line == 2 && Letters() < 10 && !g_speech[0x47b] && !(g_dialog[0x6b8] & 1));
    }

    // A button held down is one press.
    g_crash_line = __LINE__;
    Send(5);
    for (int i = 0; i < 120; ++i) Send(5), Frame();
    CHECK(g_line == 2 && Letters() == 60 && State() == 7);
    Send(6);
    Tap();
    Frames(3);
    CHECK(g_line == 3 && State() == 2);

    // Nobody presses: the line ends with the voice.
    g_crash_line = __LINE__;
    Seconds(3);
    CHECK(g_line == 3 && Letters() == 60);
    Seconds(2.1f);
    CHECK(g_line == 4);
    // Written to the end but still spoken: a press goes on.
    Begin(2);
    Seconds(2.5f);
    CHECK(g_line == 1 && Letters() == 60 && g_voice);
    Tap();
    Frames(3);
    CHECK(g_line == 2 && g_voice && Letters() < 5);

    // The last line: show, then close. No third press.
    g_crash_line = __LINE__;
    Tap();
    Seconds(10);
    CHECK(!g_ended && g_closed == 0 && Letters() == 60);
    Tap();
    Frames(4);
    CHECK(g_ended && g_closed == 1);
    // Without a press the game waits for one at the end, as before.
    Begin(1);
    Seconds(8);
    CHECK(g_ended && g_closed == 0 && State() == 5);
    Tap();
    CHECK(g_closed == 1);

    // Lines a script waits behind (UIDialogSetUserInputWait): the game's own
    // prompt, one press to show and one to go on.
    g_crash_line = __LINE__;
    auto script_waits = [] { return reinterpret_cast<bool(__cdecl*)()>(GameAddr(0x4a4870))(); };
    auto set_wait = [] { reinterpret_cast<void(__cdecl*)()>(GameAddr(0x4a4850))(); };
    Begin(1);
    g_line = 0;
    set_wait();
    CHECK(script_waits());
    Tap();
    Frames(5);
    CHECK(State() == 7 && Letters() == 60 && At<int>(g_texts[0], 0x34) == 60 && script_waits());
    Tap();
    Frames(5);
    CHECK(!script_waits() && !Talking() && State() == 2);
    // The script only asks for the wait once the line is over.
    Begin(1);
    g_line = 0;
    Tap();
    Seconds(1);
    Tap();
    Frames(2);
    CHECK(!Talking());
    set_wait();
    Frames(3);
    CHECK(!script_waits() && State() == 2);

    // A question: show, then the answers.
    g_crash_line = __LINE__;
    Begin(1);
    g_line = 0;
    g_dialog[0x6b8] |= 0x20;
    Tap();
    Frames(5);
    CHECK(State() == 2 && Letters() == 60 && g_voice && g_answers == 0);
    Tap();
    Frames(5);
    CHECK(State() == 3 && g_answers == 1);
    // The answer the player gave is written; a press only finishes it.
    At<int>(g_dialog, 0x4c) = 4;
    AddText(30);
    Frame();
    Tap();
    Frames(3);
    CHECK(Letters() == 30 && At<int>(g_texts[0], 0x34) == 30 && State() == 2 && !Talking());

    // More text than fits moves up and stays.
    g_crash_line = __LINE__;
    Begin(2);
    g_height = 500;
    Tap();
    Frames(5);
    CHECK(State() == 7 && At<float>(g_texts[0], 0x20) < 0 && At<float>(g_texts[0], 0x1c) == At<float>(g_texts[0], 0x20));

    // Cleared, or given another text, while the line is kept.
    ClearTexts();
    Frames(2);
    CHECK(State() == 2);
    Begin(2);
    g_line = 0;
    Tap();
    Frames(2);
    AddText(40);
    Frames(2);
    CHECK(State() == 2 && At<int>(g_texts[1], 0x34) == 60 && Letters() < 5);

    // Slow frames and high frame rates.
    g_crash_line = __LINE__;
    for (float dt : {0.1f, 1 / 240.0f}) {
        g_dt = dt;
        Begin(2);
        Tap();
        Seconds(20);
        CHECK(g_line == 1 && At<int>(g_speech, 0xc8) == 1 && State() == 7);
        Tap();
        Frames(2);
        CHECK(g_line == 2);
    }

    // ------------------------------------------------------------ main loop
    g_crash_line = __LINE__;
    Writable(0x69a1fc, 4);
    Game<void*>(0x69a1fc) = reinterpret_cast<void*>(&PeekStub);
    CHECK(CheckMainLoopCode());
    InstallMainLoop(image);
    CHECK(Game<void*>(0x69a1fc) != reinterpret_cast<void*>(&PeekStub));
    CHECK(!PlayerInControl());  // title screen
    static BYTE hud[0x200], quit[0x200], speed[0x80], world[0x40], players[0x100], leader[0x100], body[0x40], list[0x200], state[0x100];
    for (uintptr_t va : {game::kIngameMenus, game::kQuitScreen, game::kGameSpeed, game::kWorld, game::kPlayers}) Writable(va, 4);
    Game<void*>(game::kIngameMenus) = hud;
    Game<void*>(game::kQuitScreen) = quit;
    Game<void*>(game::kGameSpeed) = speed;
    Game<void*>(game::kWorld) = world;
    Game<void*>(game::kPlayers) = players;
    At<void*>(world, 0xc) = world;
    At<int>(hud, 0xb8) = 1;
    At<int>(hud, 0x44) = 1;
    At<void*>(hud, 0x74) = list;
    At<int>(quit, 0x1cc) = 1;
    At<int>(players, 0xcc) = 1;
    At<void*>(players, 0x90) = leader;
    At<void*>(leader, 0x44) = body;
    At<void*>(leader, 0x90) = state;
    At<int>(g_dialog, 0x4c) = 0;
    CHECK(PlayerInControl());
    speed[0x28] = 1;
    CHECK(!PlayerInControl());
    speed[0x28] = 0;
    At<int>(g_dialog, 0x4c) = 7;  // a conversation, found by the game's own check
    CHECK(!PlayerInControl());
    At<int>(g_dialog, 0x4c) = 0;
    At<int>(hud, 0x44) = 0;
    CHECK(!PlayerInControl());
    At<int>(hud, 0x44) = 1;
    CHECK(PlayerInControl());
    MSG message;
    reinterpret_cast<decltype(&PeekMessageA)>(Game<void*>(0x69a1fc))(&message, nullptr, 0, 0, 0);
    CHECK(g_camera_updates == 0);  // only for the call in the main loop
    Writable(0x68dbf1, 1);
    Game<BYTE>(0x68dbf1) = 0xC3;
    CHECK(MainLoopPeek() == 0x55 && g_camera_updates == 1);

    if (g_failed) {
        printf("%d of %d checks failed\n", g_failed, g_checks);
        return 1;
    }
    printf("PASS dialogue (%d checks)\n", g_checks);
    return 0;
}
