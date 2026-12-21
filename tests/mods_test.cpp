// Offline check of the mod loader: whole files and single archive entries
// from several mods, through the real CreateFileA hook (this program's own
// imports are hooked the way the game's are). Uses a made-up game folder in
// %TEMP%; the game is not needed.
#include <cstdio>
#include <string>

#include "../src/baf.hpp"
#include "../src/core.hpp"

#include <shellapi.h>

using namespace sfx;

// the menu and the controller code are not part of this test
namespace sfx {
std::wstring MenuTextFor(const std::wstring& id) { return id; }
void NoteKeyboardInput() {}
}  // namespace sfx

static int g_checks, g_failed;
#define CHECK(x)                                                   \
    do {                                                           \
        ++g_checks;                                                \
        if (!(x)) {                                                \
            ++g_failed;                                            \
            printf("FAIL line %d: %s\n", __LINE__, #x);            \
        }                                                          \
    } while (0)

static void Put(const std::wstring& path, const std::vector<uint8_t>& data) {
    for (size_t p = path.find(L'\\', 3); p != std::wstring::npos; p = path.find(L'\\', p + 1)) CreateDirectoryW(path.substr(0, p).c_str(), nullptr);
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD put = 0;
    WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &put, nullptr);
    CloseHandle(h);
}
static void Put(const std::wstring& path, const char* text) { Put(path, std::vector<uint8_t>(text, text + strlen(text))); }

// Read the way the game does: CreateFileA on the game's path.
static std::vector<uint8_t> GameRead(const std::wstring& path) {
    HANDLE h = CreateFileA(Narrow(path).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    std::vector<uint8_t> out;
    if (h == INVALID_HANDLE_VALUE) return out;
    out.resize(GetFileSize(h, nullptr));
    DWORD got = 0;
    if (!out.empty()) ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &got, nullptr);
    CloseHandle(h);
    return out;
}

static std::vector<uint8_t> Entry(const std::vector<uint8_t>& file, uint32_t hash) {
    baf::Archive a;
    if (!baf::Parse(file, &a)) return {'?'};
    for (const baf::Record& r : a.records) {
        if (r.hash == hash) return std::vector<uint8_t>(file.begin() + r.offset, file.begin() + r.offset + r.size);
    }
    return {};
}
static std::vector<uint8_t> Bytes(const char* s) { return std::vector<uint8_t>(s, s + strlen(s)); }

static std::string ReadLog() {
    std::vector<uint8_t> b;
    HANDLE h = CreateFileW((g_fix_dir + L"SudekiFix.log").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    b.resize(GetFileSize(h, nullptr));
    DWORD got = 0;
    ReadFile(h, b.data(), static_cast<DWORD>(b.size()), &got, nullptr);
    CloseHandle(h);
    return std::string(b.begin(), b.end());
}

// Second start: nothing changed, so the copy is used as it is (the caller
// checks that it was not written again; the log is still open there).
static int Again() {
    InstallVfs();
    const std::vector<uint8_t> fonts = GameRead(g_game_dir + L"Fonts.baf");
    CHECK(Entry(fonts, baf::NameHash("TEXT.DAT")) == Bytes("text from B"));
    return g_failed ? 1 : 0;
}

int main(int argc, char**) {
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    g_game_dir = std::wstring(temp) + L"sudekifix_mods_test\\";
    g_fix_dir = g_game_dir + L"SudekiFix\\";
    if (argc > 1) return Again();
    // a fresh folder every run
    SHFILEOPSTRUCTW op{};
    std::wstring from = g_game_dir.substr(0, g_game_dir.size() - 1) + L'\0';
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_NO_UI;
    SHFileOperationW(&op);

    const uint32_t kText = baf::NameHash("TEXT.DAT"), kFont = baf::NameHash("FONT.PDO"), kKeep = baf::NameHash("KEEP.BIN");
    baf::Archive meta;
    Put(g_game_dir + L"Fonts.baf", baf::Build(meta, {{kText, Bytes("old text")}, {kFont, Bytes("old font")}, {kKeep, Bytes("keep")}}));
    Put(g_game_dir + L"data\\loose.txt", "game loose");
    const std::wstring mods = g_fix_dir + L"mods\\";
    // A: low priority, changes TEXT.DAT
    Put(mods + L"A\\Fonts.baf\\Text.dat", "text from A");
    // B: higher priority, changes TEXT.DAT too (conflict, B wins), FONT.PDO by its hash,
    //    and puts an entry of SOLData.baf (goes into Fonts.baf)
    Put(mods + L"B\\mod.ini", "[Mod]\r\nPriority=5\r\n");
    Put(mods + L"B\\Fonts.baf\\TEXT.DAT", "text from B");
    wchar_t hashname[32];
    swprintf_s(hashname, L"#%08x.pdo", kFont);
    Put(mods + L"B\\Fonts.baf\\" + hashname, "font from B");
    Put(mods + L"B\\SOLData.baf\\Level.gex", "level from B");
    Put(mods + L"B\\SOLData.baf\\sub\\ignored.bin", "x");
    // C: a whole file as before
    Put(mods + L"C\\data\\loose.txt", "loose from C");
    // D: a plugin built the way released plugins are (zhcn.dll): it needs api_version 1
    Put(mods + L"D\\mod.ini", "[Mod]\r\nPlugin=v1_plugin.dll\r\n[Settings]\r\nValue=7\r\n");
    {
        wchar_t self[MAX_PATH];
        GetModuleFileNameW(nullptr, self, MAX_PATH);
        std::wstring dll = self;
        dll = dll.substr(0, dll.rfind(L'\\') + 1) + L"v1_plugin.dll";
        CHECK(CopyFileW(dll.c_str(), (mods + L"D\\v1_plugin.dll").c_str(), FALSE));
    }

    InstallVfs();
    CHECK(GameRead(g_game_dir + L"data\\loose.txt") == Bytes("loose from C"));
    const std::vector<uint8_t> fonts = GameRead(g_game_dir + L"Fonts.baf");
    CHECK(Entry(fonts, kText) == Bytes("text from B"));
    CHECK(Entry(fonts, kFont) == Bytes("font from B"));
    CHECK(Entry(fonts, kKeep) == Bytes("keep"));
    CHECK(Entry(fonts, baf::NameHash("LEVEL.GEX")) == Bytes("level from B"));
    CHECK(GetFileAttributesW((g_fix_dir + L"cache\\Fonts.baf").c_str()) != INVALID_FILE_ATTRIBUTES);
    CHECK(GetFileAttributesW((g_fix_dir + L"cache\\SOLData.baf").c_str()) == INVALID_FILE_ATTRIBUTES);
    // the original is untouched
    HANDLE h = CreateFileW((g_game_dir + L"Fonts.baf").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    std::vector<uint8_t> original(GetFileSize(h, nullptr));
    DWORD got = 0;
    ReadFile(h, original.data(), static_cast<DWORD>(original.size()), &got, nullptr);
    CloseHandle(h);
    CHECK(Entry(original, kText) == Bytes("old text"));
    // asking again uses the built copy
    CHECK(GameRead(g_game_dir + L"FONTS.BAF") == fonts);
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    CHECK(GetFileAttributesExA(Narrow(g_game_dir + L"Fonts.baf").c_str(), GetFileExInfoStandard, &attr) && attr.nFileSizeLow == fonts.size());

    LoadModPlugins();
    const std::string log = ReadLog();
    CHECK(log.find("v1 plugin: started, setting 7") != std::string::npos && log.find("mod D: plugin initialised") != std::string::npos);
    CHECK(log.find("WARNING: entry") != std::string::npos && log.find("(A\\Text.dat, B\\TEXT.DAT); using B") != std::string::npos);
    CHECK(log.find("sub ignored") != std::string::npos || log.find("ignored; entries are files") != std::string::npos);
    CHECK(log.find("cached copy built") != std::string::npos);
    CHECK(log.find("(put into Fonts.baf") != std::string::npos);
    WIN32_FILE_ATTRIBUTE_DATA before{}, after{};
    GetFileAttributesExW((g_fix_dir + L"cache\\Fonts.baf").c_str(), GetFileExInfoStandard, &before);
    Sleep(50);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(self) + L"\" again";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    DWORD code = 99;
    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 60000);
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    CHECK(code == 0);
    GetFileAttributesExW((g_fix_dir + L"cache\\Fonts.baf").c_str(), GetFileExInfoStandard, &after);
    CHECK(CompareFileTime(&before.ftLastWriteTime, &after.ftLastWriteTime) == 0);
    if (g_failed) {
        printf("%s\n%d of %d checks failed\n", log.c_str(), g_failed, g_checks);
        return 1;
    }
    printf("PASS mods (%d checks)\n", g_checks);
    return 0;
}
