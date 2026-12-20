// Offline check of the movie subtitles (src/subtitles.cpp, src/screentext.cpp).
//   build\subtitles_test.exe <path to SUDEKI.exe> [picture.raw]
// Run it in the repository, so that it also finds the files that ship.
// Opens a movie with the game's Bink library, without sound or window, and
// draws on a real Direct3D device that is never shown.
#include <cstdio>
#include <cstring>

#include "../src/game.hpp"
#include "../src/screentext.hpp"
#include "../src/srt.hpp"
#include "../src/subtitles.hpp"

namespace sfx {
static std::vector<std::wstring> g_mods;
std::vector<std::wstring> ModDirs() { return g_mods; }
void LoadKeyMap(const std::wstring&) {}
std::wstring MenuTextFor(const std::wstring&) { return L"Segoe UI"; }
}
using namespace sfx;

static int g_failed = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

static int Letters(const std::wstring& s, void*) { return static_cast<int>(s.size()); }

static void Put(const std::wstring& path, const char* text) {
    if (FILE* f = nullptr; !_wfopen_s(&f, path.c_str(), L"wb")) {
        fputs(text, f);
        fclose(f);
    }
}

static void CheckParser() {
    const auto list = ParseSrt(
        "\xEF\xBB\xBF" "1\r\n00:00:01,500 --> 00:00:03,000\r\nFirst line  \r\nsecond line\r\n\r\n"
        "2\r\n00:01:00.000 --> 00:01:02.250\r\nLast\r\n\r\n"
        "3\r\n00:00:02,000 --> 00:00:04,000\r\nOverlap\r\n\r\n"
        "4\r\n00:00:09,000 --> 00:00:08,000\r\nBackwards\r\n\r\nnoise\r\n5\r\n00:00:05,000 --> 00:00:06,000\r\n\r\n");
    CHECK(list.size() == 3 && list[0].from == 1500 && list[0].to == 3000 && list[0].text == "First line\nsecond line");
    CHECK(list[0].id == "1" && list[1].id == "3" && list[2].id == "2");
    CHECK(list[1].text == "Overlap" && list[2].from == 60000 && list[2].to == 62250);
    CHECK(SubtitleAt(list, 1499).empty() && SubtitleAt(list, 1500) == "First line\nsecond line" && SubtitleAt(list, 2500) == "First line\nsecond line\nOverlap");
    CHECK(SubtitleAt(list, 3000) == "Overlap" && SubtitleAt(list, 5000).empty());
    CHECK(ParseSrt("").empty() && ParseSrt("1\n00:00:01,000 --> 00:00:02,000\nNo end").size() == 1);
}

static void CheckWrap() {
    CHECK(WrapText(L"short", 20, &Letters, nullptr) == L"short");
    CHECK(WrapText(L"two\nlines", 20, &Letters, nullptr) == L"two\nlines");
    CHECK(WrapText(L"one two three four five six", 20, &Letters, nullptr) == L"one two three\nfour five six");
    CHECK(WrapText(L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 20, &Letters, nullptr) == L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    const std::wstring zh = WrapText(L"\u4E00\u4E8C\u4E09\uFF0C\u56DB\u4E94\u516D\u4E03", 5, &Letters, nullptr);
    CHECK(zh == L"\u4E00\u4E8C\u4E09\uFF0C\n\u56DB\u4E94\u516D\u4E03");
    for (int width = 4; width < 40; ++width) {
        const std::wstring out = WrapText(L"The quick brown fox jumps over the lazy dog and goes home", width, &Letters, nullptr);
        size_t at = 0;
        std::wstring joined;
        for (size_t end; at <= out.size(); at = end + 1) {
            end = std::min(out.find(L'\n', at), out.size());
            CHECK(static_cast<int>(end - at) <= width || width < 5);
            joined += (joined.empty() ? L"" : L" ") + out.substr(at, end - at);
        }
        CHECK(joined == L"The quick brown fox jumps over the lazy dog and goes home");
    }
}

struct Picture {
    int white = 0, top = 0, bottom = 0, left = 0, right = 0;
};

static Picture Look(IDirect3DDevice9* dev, const wchar_t* file = nullptr) {
    Picture p;
    IDirect3DSurface9 *back = nullptr, *copy = nullptr;
    dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
    dev->CreateOffscreenPlainSurface(1280, 720, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr);
    dev->GetRenderTargetData(back, copy);
    D3DLOCKED_RECT lock{};
    if (SUCCEEDED(copy->LockRect(&lock, nullptr, D3DLOCK_READONLY))) {
        FILE* f = nullptr;
        if (file) _wfopen_s(&f, file, L"wb");
        for (int y = 0; y < 720; ++y) {
            auto row = reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(lock.pBits) + y * lock.Pitch);
            if (f) fwrite(row, 4, 1280, f);
            for (int x = 0; x < 1280; ++x) {
                if ((row[x] & 0xFFFFFF) != 0xFFFFFF) continue;
                if (!p.white++) p.top = y, p.left = p.right = x;
                p.bottom = y;
                p.left = std::min(p.left, x);
                p.right = std::max(p.right, x);
            }
        }
        if (f) fclose(f);
        copy->UnlockRect();
    }
    copy->Release();
    back->Release();
    return p;
}

// The files that ship with the patch: every movie of the game has one, and every
// entry can be read in the time it is shown.
static void CheckShipped(const std::wstring& game) {
    const std::wstring dir = L"dist_template\\SudekiFix\\subtitles\\";
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW((dir + L"*.srt").c_str(), &found);
    CHECK(search != INVALID_HANDLE_VALUE);
    if (search == INVALID_HANDLE_VALUE) return;
    int files = 0;
    do {
        const std::wstring name = found.cFileName;
        const bool voices = name == L"voices.srt";
        std::string data;
        if (FILE* f = nullptr; !_wfopen_s(&f, (dir + name).c_str(), L"rb")) {
            char buffer[4096];
            while (const size_t n = fread(buffer, 1, sizeof(buffer), f)) data.append(buffer, n);
            fclose(f);
        }
        size_t arrows = 0;
        for (size_t at = data.find("-->"); at != std::string::npos; at = data.find("-->", at + 1)) ++arrows;
        const auto list = ParseSrt(data);
        bool good = !list.empty() && list.size() == arrows;
        for (size_t i = 0; i < list.size(); ++i) {
            const Subtitle& s = list[i];
            good = good && s.to - s.from >= 500 && s.to - s.from < 16000 && s.text.size() * 1000 / (s.to - s.from) < 32;
            if (!voices) good = good && s.id == std::to_string(i + 1) && (!i || list[i - 1].to <= s.from);
        }
        if (!voices) good = good && GetFileAttributesW((game + L"movies\\" + name.substr(0, name.size() - 4) + L".bik").c_str()) != INVALID_FILE_ATTRIBUTES;
        if (!good) printf("bad file %ls\n", name.c_str());
        CHECK(good);
        ++files;
    } while (FindNextFileW(search, &found));
    FindClose(search);
    CHECK(files == 12);
}

int wmain(int argc, wchar_t** argv) {
    CheckParser();
    CheckWrap();
    HMODULE image = argc < 2 ? nullptr : LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) {
        printf("SKIP subtitles: pass the path of SUDEKI.exe\n");
        return 2;
    }
    std::wstring game = argv[1];
    game.resize(game.find_last_of(L"\\/") + 1);
    CheckShipped(game);
    HMODULE bink = LoadLibraryW((game + L"binkw32.dll").c_str());
    CHECK(bink != nullptr);
    if (!bink) return 1;
    g_cfg.log = 0;
    g_image_base = reinterpret_cast<uintptr_t>(image);
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    g_fix_dir = std::wstring(temp) + L"sudekifix_subtitles_test\\";
    const std::wstring mod = g_fix_dir + L"mod\\";
    for (const std::wstring& dir : {g_fix_dir, g_fix_dir + L"subtitles", mod, mod + L"subtitles"}) CreateDirectoryW(dir.c_str(), nullptr);
    Put(g_fix_dir + L"subtitles\\FMA03.srt", "1\n00:00:00,100 --> 00:00:00,300\nEnglish\n");

    // The game's import table as the loader would fill it.
    auto import = [&](const char* name) { return reinterpret_cast<void*>(GetProcAddress(bink, name)); };
    HookImport(image, "binkw32.dll", "_BinkOpen@8", import("_BinkOpen@8"));
    HookImport(image, "binkw32.dll", "_BinkClose@4", import("_BinkClose@4"));
    InstallSubtitles(image);
    auto open = reinterpret_cast<uint32_t*(__stdcall*)(const char*, uint32_t)>(HookImport(image, "binkw32.dll", "_BinkOpen@8", nullptr));
    auto close = reinterpret_cast<void(__stdcall*)(void*)>(HookImport(image, "binkw32.dll", "_BinkClose@4", nullptr));
    auto next = reinterpret_cast<void(__stdcall*)(void*)>(import("_BinkNextFrame@4"));
    auto decode = reinterpret_cast<int(__stdcall*)(void*)>(import("_BinkDoFrame@4"));
    CHECK(open && close && next && decode && reinterpret_cast<void*>(open) != import("_BinkOpen@8"));

    HWND wnd = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 1280, 720, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.BackBufferWidth = 1280;
    pp.BackBufferHeight = 720;
    IDirect3DDevice9* dev = nullptr;
    if (!d3d || FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, wnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev))) {
        printf("SKIP subtitles: no Direct3D device\n");
        return 2;
    }
    auto draw = [&](const wchar_t* file = nullptr) {
        dev->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF406080, 1, 0);
        DrawSubtitles(dev);
        return Look(dev, file);
    };
    CHECK(draw().white == 0);

    // The way to the title: no logo, no opening movie. Later it plays.
    const std::string movies = Narrow(game) + "movies\\";
    CHECK(open((movies + "Publisher.bik").c_str(), 0x4000) == nullptr && open((movies + "ClimaxLogo.bik").c_str(), 0x4000) == nullptr);
    CHECK(open((movies + "fma01_poem.bik").c_str(), 0x4000) == nullptr);
    uint32_t* poem = open((movies + "fma01_poem.bik").c_str(), 0x4000);
    CHECK(poem != nullptr);
    if (poem) close(poem);

    const std::string movie = Narrow(game) + "movies\\FMA03.bik";
    uint32_t* bik = open(movie.c_str(), 0x4000);
    CHECK(bik != nullptr);
    if (!bik) return 1;
    CHECK(bik[0] == 1280 && bik[1] == 720 && bik[3] == 1 && bik[5] == 30 && bik[6] == 1);
    int first = 0, last = 0, size_normal = 0;
    for (int i = 1; i <= 15; ++i) {
        CHECK(static_cast<int>(bik[3]) == i);
        const Picture p = draw();
        if (p.white) {
            if (!first) first = i;
            last = i;
            size_normal = p.bottom - p.top;
            CHECK(p.top > 600 && p.bottom < 690 && std::abs(p.left + p.right - 1280) < 8);
        }
        decode(bik);
        next(bik);
    }
    CHECK(first == 4 && last == 9);  // 0.1 s to 0.3 s at 30 frames per second
    close(bik);
    CHECK(draw().white == 0);

    // Voices: the game's own lookup by name on a made-up sound bank.
    void** table = reinterpret_cast<void**>(GameAddr(game::kSoundBankTable));
    auto find = reinterpret_cast<HRESULT(__stdcall*)(void*, const char*, uint32_t*)>(table[1]);
    auto play = reinterpret_cast<HRESULT(__stdcall*)(void*, const void*, void**)>(table[5]);
    auto stop = reinterpret_cast<HRESULT(__stdcall*)(void*, uint32_t, uint32_t, void*)>(table[6]);
    auto patch = [](uintptr_t va, const void* fn) {
        BYTE* code = reinterpret_cast<BYTE*>(GameAddr(va));
        DWORD old;
        VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &old);
        code[0] = 0xE9;
        *reinterpret_cast<int*>(code + 1) = static_cast<int>(static_cast<const BYTE*>(fn) - code - 5);
        FlushInstructionCache(GetCurrentProcess(), code, 5);
    };
    static HRESULT s_result = S_OK;
    static int s_playing, s_stopped;
    struct Fake {
        static HRESULT __stdcall Play(void*, const void*, void** out) { return *out = &s_playing, s_result; }
        static HRESULT __stdcall Stop(void*, uint32_t, uint32_t, void*) { return ++s_stopped, S_OK; }
    };
    patch(0x681610, reinterpret_cast<const void*>(&Fake::Play));
    patch(0x680c30, reinterpret_cast<const void*>(&Fake::Stop));
    DWORD old;
    VirtualProtect(reinterpret_cast<void*>(GameAddr(0x680000)), 0x2000, PAGE_EXECUTE_READWRITE, &old);
    char names[] = "Other\0TSA_One\0TSA_Two";
    uint32_t cues[3][6] = {{0}, {6}, {14}};
    uint32_t bank[15] = {reinterpret_cast<uint32_t>(table)};
    bank[0x1c / 4] = 3;
    bank[0x30 / 4] = reinterpret_cast<uint32_t>(names);
    bank[0x38 / 4] = reinterpret_cast<uint32_t>(cues);
    Put(g_fix_dir + L"subtitles\\voices.srt", "TSA_One\n00:00:00,000 --> 00:00:09,000\nOne\n\nTSA_Two\n00:00:00,000 --> 00:00:00,200\nTwo\n\nTSA_Two\n00:00:00,200 --> 00:00:00,300\nagain\n");
    Put(mod + L"subtitles\\voices.srt", "TSA_One\n00:00:00,000 --> 00:00:09,000\nTranslated\nin two lines\n");
    g_mods = {mod};
    auto say = [&](const char* name) {
        uint32_t cue = 99;
        void* playing = nullptr;
        if (find(bank, name, &cue) != S_OK) return -1;
        const uint32_t params[3] = {0, cue, 0};
        play(bank, params, &playing);
        return static_cast<int>(cue);
    };
    CHECK(say("Nobody") == -1 && draw().white == 0);
    CHECK(say("Other") == 0 && draw().white == 0);
    CHECK(say("TSA_One") == 1);
    const Picture one = draw();
    CHECK(one.white && one.bottom - one.top > size_normal * 3 / 2);       // the mod's two lines
    CHECK(say("Other") == 0 && draw().white == one.white);                // other sounds change nothing
    stop(bank, 1, 0, &s_stopped);
    CHECK(draw().white == one.white);
    stop(bank, 1, 0, &s_playing);
    CHECK(s_stopped == 2 && draw().white == 0);
    CHECK(say("TSA_Two") == 2);
    const Picture english = draw();
    CHECK(english.white && english.bottom - english.top < size_normal * 3 / 2);
    Sleep(350);
    CHECK(draw().white == 0 && draw().white == 0);
    s_result = E_FAIL;
    CHECK(say("TSA_One") == 1 && draw().white == 0);
    s_result = S_OK;
    for (const std::wstring& f : {g_fix_dir + L"subtitles\\voices.srt", mod + L"subtitles\\voices.srt"}) DeleteFileW(f.c_str());

    // A mod's file goes first; the size is a setting; long lines are broken.
    Put(mod + L"subtitles\\FMA03.srt", "1\n00:00:00,000 --> 00:00:09,000\nA much longer line of text than the one before, so long that it has to be broken into two lines of about equal length on the screen\n");
    g_mods = {mod};
    bik = open(movie.c_str(), 0x4000);
    const Picture two = draw(argc > 2 ? argv[2] : nullptr);
    CHECK(two.white > 1000 && two.bottom - two.top > size_normal * 2 && two.left > 100 && two.right < 1180);
    g_cfg.subtitles = 3;
    const Picture large = draw();
    CHECK(large.bottom - large.top > two.bottom - two.top && large.bottom < 690);
    g_cfg.subtitles = 0;
    CHECK(draw().white == 0);
    close(bik);

    for (const std::wstring& f : {mod + L"subtitles\\FMA03.srt", g_fix_dir + L"subtitles\\FMA03.srt"}) DeleteFileW(f.c_str());
    for (const std::wstring& dir : {mod + L"subtitles", mod, g_fix_dir + L"subtitles", g_fix_dir}) RemoveDirectoryW(dir.c_str());
    if (g_failed) {
        printf("%d of %d checks failed\n", g_failed, g_checks);
        return 1;
    }
    printf("PASS subtitles (%d checks)\n", g_checks);
    return 0;
}
