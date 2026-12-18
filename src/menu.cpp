// SudekiFix pages inside the game's own OPTIONS menu.
//
// The menu (class UILayerOptionsMenu) has exactly nine rows, each tied to one
// of nine stored values, so rows cannot simply be appended. Instead the same
// nine rows are reused as further pages: moving down from the last row opens
// the next page. A page switch replaces the row names and help texts through
// the game's own string routine and points every row at a text of ours; list,
// highlight, help window, fades and sounds stay the game's. The nine stored
// values of the game are never touched.
//
// Only entries of the class's virtual table are replaced, no game code.
#include <algorithm>

#include "game.hpp"
#include "input.hpp"
#include "menu_text.hpp"

namespace sfx {
namespace {

namespace km = keymap;

constexpr int kRows = 9;
constexpr int kPages = 5;  // 0: the game's own rows, 1: settings, 2-4: keys

// ---------------------------------------------------- layout of the menu
// Offsets in UILayerOptionsMenu
constexpr size_t kState = 0x4c;         // 3: browsing the list
constexpr size_t kBuilt = 0x48;
constexpr size_t kPanel = 0x58;         // null after teardown
constexpr size_t kLastRow = 0x54;       // row whose preview sound was started
constexpr size_t kData = 0xa4;
constexpr size_t kRowType = 0xcc;       // per row: 0 slider / 1 text, first text
constexpr size_t kRowValue = 0x114;     // per row: float or bool
// Offsets in its data block: texts are 0x64 bytes apart
constexpr size_t kTextSize = 0x64;
constexpr size_t kFirstName = 10, kFirstInfo = 19, kFirstValueText = 0x1d;
constexpr size_t kList = 0x13f8;
// Offsets in the list box
constexpr size_t kListRow = 0x88;
constexpr size_t kListUp = 0xc0, kListDown = 0xc4, kListUpAnims = 0xec, kListDownAnims = 0xf4;

constexpr int kPress = 5;  // input event kind
constexpr int kStateBrowse = 3;
enum Button { kAccept = 0, kBack = 1, kAccept2 = 2, kBack2 = 3, kUp = 6, kDown = 7, kLeft = 8, kRight = 9, kInfo = 10, kRestore = 11 };

template <typename T>
T& Field(void* base, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(base) + offset); }

BYTE* Data(void* menu) { return Field<BYTE*>(menu, kData); }
BYTE* List(void* menu) { return Data(menu) + kList; }
int Row(void* menu) { return Field<int>(List(menu), kListRow); }

// ------------------------------------------------------ calls into the game
void FillList(void* menu) { reinterpret_cast<void(__stdcall*)(void*)>(GameAddr(game::kOptionsFillList))(menu); }
void SelectRow(void* menu, int row) {
    reinterpret_cast<void(__fastcall*)(void*, void*, int)>(GameAddr(game::kListSelect))(List(menu), nullptr, row);
}

void AssignText(void* string, const wchar_t* text) {
    const uintptr_t fn = GameAddr(game::kWideAssign);
    __asm {
        mov edi, string
        push text
        call fn
    }
}

void PlayUiSound(uintptr_t name_va) {
    const uintptr_t fn = GameAddr(game::kPlaySound);
    const uintptr_t name = GameAddr(name_va);
    void* manager = *reinterpret_cast<void**>(GameAddr(game::kSoundManager));
    if (!manager) return;
    DWORD handle[4] = {};
    __asm {
        push manager
        mov eax, name
        lea esi, handle
        call fn
    }
}

// ------------------------------------------------------------------- texts
std::vector<std::wstring> g_lang_files;

std::wstring Text(const std::wstring& id) {
    for (auto it = g_lang_files.rbegin(); it != g_lang_files.rend(); ++it) {
        wchar_t buf[256];
        if (GetPrivateProfileStringW(L"Menu", id.c_str(), L"", buf, 256, it->c_str())) return buf;
    }
    for (const auto& t : kMenuText) {
        if (id == t.id) return t.text;
    }
    return id;
}

// ------------------------------------------------------------------ settings
struct Size {
    int width, height;
};
std::vector<Size> g_sizes;

void CollectSizes() {
    g_sizes = {{0, 0}};
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &dm); ++i) {
        if (dm.dmPelsWidth >= 800 && dm.dmPelsHeight >= 600) {
            g_sizes.push_back({static_cast<int>(dm.dmPelsWidth), static_cast<int>(dm.dmPelsHeight)});
        }
    }
    auto less = [](const Size& a, const Size& b) { return a.width != b.width ? a.width < b.width : a.height < b.height; };
    auto same = [](const Size& a, const Size& b) { return a.width == b.width && a.height == b.height; };
    std::sort(g_sizes.begin(), g_sizes.end(), less);
    g_sizes.erase(std::unique(g_sizes.begin(), g_sizes.end(), same), g_sizes.end());
}

// The neighbour of a value in a sorted list, wrapping around. A value that is
// not listed (typed into the ini) moves to the closest entry on that side.
int Step(const std::vector<int>& list, int value, int dir) {
    if (dir > 0) {
        for (int v : list) if (v > value) return v;
        return list.front();
    }
    for (auto it = list.rbegin(); it != list.rend(); ++it) if (*it < value) return *it;
    return list.back();
}

std::wstring OnOff(int v) { return Text(v ? L"Value.On" : L"Value.Off"); }
std::wstring Times(int v) { return v > 1 ? std::to_wstring(v) + L"x" : Text(L"Value.Off"); }

struct Setting {
    const wchar_t* id;
    std::wstring (*show)(const Config&);
    void (*change)(Config&, int dir);
};

const Setting kSettings[kRows] = {
    {L"WindowMode",
     [](const Config& c) { return Text(c.mode == 0 ? L"Value.Fullscreen" : c.mode == 2 ? L"Value.Windowed" : L"Value.Borderless"); },
     [](Config& c, int d) { c.mode = (c.mode + d + 3) % 3; }},
    {L"Resolution",
     [](const Config& c) { return c.width ? std::to_wstring(c.width) + L"x" + std::to_wstring(c.height) : Text(L"Value.Desktop"); },
     [](Config& c, int d) {
         const int n = static_cast<int>(g_sizes.size());
         int at = 0;
         while (at < n && (g_sizes[at].width != c.width || g_sizes[at].height != c.height)) ++at;
         at = at == n ? 0 : (at + d + n) % n;
         c.width = g_sizes[at].width;
         c.height = g_sizes[at].height;
     }},
    {L"AntiAliasing", [](const Config& c) { return Times(c.anti_aliasing); },
     [](Config& c, int d) { c.anti_aliasing = Step({0, 2, 4, 8}, c.anti_aliasing, d); }},
    {L"Anisotropy", [](const Config& c) { return Times(c.anisotropy); },
     [](Config& c, int d) { c.anisotropy = Step({0, 2, 4, 8, 16}, c.anisotropy, d); }},
    {L"VSync", [](const Config& c) { return OnOff(c.vsync); }, [](Config& c, int) { c.vsync = !c.vsync; }},
    {L"FPSLimit", [](const Config& c) { return c.fps_limit > 0 ? std::to_wstring(c.fps_limit) : Text(L"Value.Off"); },
     [](Config& c, int d) { c.fps_limit = Step({0, 30, 60, 120, 144}, c.fps_limit, d); }},
    {L"VoiceFix", [](const Config& c) { return OnOff(c.relax_audio_cap); }, [](Config& c, int) { c.relax_audio_cap = !c.relax_audio_cap; }},
    {L"KeyMap", [](const Config& c) { return OnOff(c.key_map); }, [](Config& c, int) { c.key_map = !c.key_map; }},
    {L"Mods", [](const Config& c) { return OnOff(c.mods); }, [](Config& c, int) { c.mods = !c.mods; }},
};

// The game's default key of each action (launcherdata\DefaultOptions.xml).
struct KeyRow {
    const wchar_t* id;
    int game_key;
};
constexpr KeyRow kKeyRows[kPages - 2][kRows] = {
    {{L"Key.Forward", 0x11}, {L"Key.Back", 0x1F}, {L"Key.Left", 0x1E}, {L"Key.Right", 0x20}, {L"Key.Walk", 0x2A},
     {L"Key.Block", 0x39}, {L"Key.Primary", km::kMouseBase}, {L"Key.Secondary", km::kMouseBase + 1}, {L"Key.Sweep", 0x13}},
    {{L"Key.FirstPerson", 0x2F}, {L"Key.FirstPersonHold", 0x21}, {L"Key.ResetCamera", 0x12}, {L"Key.PrevCharacter", 0x3B},
     {L"Key.NextCharacter", 0x3C}, {L"Key.QuickMenu", 0x10}, {L"Key.MainMenu", 0x32}, {L"Key.NextWeapon", 0x19}, {L"Key.PrevWeapon", 0x18}},
    {{L"Key.QuickShot1", 0x02}, {L"Key.QuickShot2", 0x03}, {L"Key.QuickShot3", 0x04}, {L"Key.QuickShot4", 0x05},
     {L"Key.QuickSkill1", 0x06}, {L"Key.QuickSkill2", 0x07}, {L"Key.QuickSkill3", 0x08}, {L"Key.QuickSkill4", 0x09}, {L"Key.QuickSkill5", 0x0A}},
};

// ------------------------------------------------------------------- pages
struct Vtable {
    void*(__fastcall* destroy)(void*, void*, int);
    void(__fastcall* update)(void*, void*, float);
    void(__fastcall* build)(void*, void*);
    void(__fastcall* activate)(void*, void*, int);
    int(__fastcall* input)(void*, void*, int, int, int);
    void(__fastcall* drop_widgets)(void*, void*);
} o;

int g_page;
bool g_editing;            // g_edit and g_keys hold this visit's changes
Config g_edit, g_saved;
km::Map g_keys, g_saved_keys;
int g_capture_row = -1;
ULONGLONG g_capture_until;
std::wstring g_original[2 * kRows];
int g_original_types[2 * kRows];

// A text as the game stores it: the flag bit marks text held in place.
struct GameText {
    uint32_t length;
    wchar_t chars[(kTextSize - 4) / sizeof(wchar_t)];
};
static_assert(sizeof(GameText) == kTextSize, "GameText must match the game's text slots");
BYTE g_value_buffer[(kRows + 1) * kTextSize];

std::wstring ReadText(const BYTE* slot) {
    const bool inplace = (*reinterpret_cast<const uint32_t*>(slot) & 0x80000000u) != 0;
    const wchar_t* p = inplace ? reinterpret_cast<const wchar_t*>(slot + 4) : *reinterpret_cast<const wchar_t* const*>(slot + 4);
    return p ? p : L"";
}

std::wstring RowName(int page, int row) { return Text(page == 1 ? kSettings[row].id : kKeyRows[page - 2][row].id); }
std::wstring RowInfo(int page, int row) { return Text(page == 1 ? std::wstring(kSettings[row].id) + L".Info" : L"Key.Info"); }

std::wstring RowValue(int page, int row) {
    if (page == 1) return kSettings[row].show(g_edit);
    if (row == g_capture_row) return Text(L"Value.PressKey");
    const int key = g_keys.PhysicalFor(kKeyRows[page - 2][row].game_key);
    return key == km::kNone ? Text(L"Value.NoKey") : Widen(km::Name(key).c_str());
}

// The refresh routine shows text number (first + value + 0x1d) of the data
// block for a text row. Choosing "first" so that this lands on our buffer
// makes it show our text; the buffer is aligned to the block's text grid.
void PointRowsAtValues(void* menu) {
    BYTE* data = Data(menu);
    uintptr_t at = reinterpret_cast<uintptr_t>(g_value_buffer);
    const uintptr_t grid = reinterpret_cast<uintptr_t>(data) % kTextSize;
    at += (grid + kTextSize - at % kTextSize) % kTextSize;
    for (int row = 0; row < kRows; ++row, at += kTextSize) {
        auto* text = reinterpret_cast<GameText*>(at);
        const std::wstring value = RowValue(g_page, row);
        wcsncpy_s(text->chars, value.c_str(), _TRUNCATE);
        text->length = 0x80000000u | static_cast<uint32_t>(wcslen(text->chars));
        const int index = static_cast<int>(static_cast<intptr_t>(at - reinterpret_cast<uintptr_t>(data)) / static_cast<intptr_t>(kTextSize));
        Field<int>(menu, kRowType + row * 8) = 1;
        Field<int>(menu, kRowType + row * 8 + 4) =
            index - static_cast<int>(kFirstValueText) - Field<BYTE>(menu, kRowValue + row * 4);
    }
}

// The list's own arrows only know about the rows of one page.
void UpdateArrows(void* menu) {
    BYTE* list = List(menu);
    auto show = [](void* element, DWORD anim) {
        if (!element || !anim) return;
        void* player = Field<void*>(element, 0x34);
        if (!player) return;
        Field<BYTE>(element, 0x2e) = 1;
        auto play = reinterpret_cast<void(__fastcall*)(void*, void*, int, DWORD)>((*static_cast<void***>(player))[12]);
        play(player, nullptr, -1, anim);
    };
    show(Field<void*>(list, kListUp), Field<DWORD>(list, kListUpAnims + (g_page > 0) * 4));
    show(Field<void*>(list, kListDown), Field<DWORD>(list, kListDownAnims + (g_page < kPages - 1) * 4));
}

void Refresh(void* menu) {
    auto refresh = reinterpret_cast<void(__stdcall*)(void*)>(GameAddr(game::kOptionsRefresh));
    if (g_page == 0) {
        refresh(menu);
        return;
    }
    PointRowsAtValues(menu);
    // Rows 0 and 1 start a volume preview in the game's own page; suppress it.
    Field<int>(menu, kLastRow) = Row(menu);
    int& mute = *reinterpret_cast<int*>(GameAddr(game::kSoundMute));
    const int before = mute;
    mute = 1;
    refresh(menu);
    mute = before;
}

void ShowPage(void* menu, int page, int row) {
    BYTE* texts = Data(menu) + kFirstName * kTextSize;
    if (g_page == 0 && page > 0) {
        for (int i = 0; i < 2 * kRows; ++i) {
            g_original[i] = ReadText(texts + i * kTextSize);
            g_original_types[i] = Field<int>(menu, kRowType + i * 4);
        }
    }
    for (int i = 0; i < 2 * kRows; ++i) {
        const std::wstring text = page == 0 ? g_original[i] : i < kRows ? RowName(page, i) : RowInfo(page, i - kRows);
        AssignText(texts + i * kTextSize, text.c_str());
        if (page == 0) Field<int>(menu, kRowType + i * 4) = g_original_types[i];
    }
    g_page = page;
    FillList(menu);
    SelectRow(menu, row);
    Refresh(menu);
    UpdateArrows(menu);
}

void BeginEditing() {
    if (g_editing) return;
    g_editing = true;
    g_saved = g_edit = ReadConfig(IniPath());
    g_saved_keys = g_keys = CurrentKeyMap();
}

void Save() {
    if (!g_editing) return;
    g_editing = false;
    bool ok = WriteConfig(IniPath(), g_edit);
    if (g_keys.target != g_saved_keys.target) ok = WriteKeyMap(IniPath(), g_keys) && ok;
    Log("options menu: settings %s", ok ? "saved" : "could not be written to SudekiFix.ini");
    // These can change while the game runs; the rest is read at the start.
    g_cfg.fps_limit = g_edit.fps_limit;
    g_cfg.anisotropy = g_edit.anisotropy;
    UseKeyMap(g_keys, g_edit.key_map != 0);
}

void LeavePages(void* menu) {
    if (g_capture_row >= 0) {
        CancelCapture();
        g_capture_row = -1;
    }
    // Not row 0 or 1: selecting those would start a volume preview.
    if (g_page > 0) ShowPage(menu, 0, kRows - 1);
}

bool HandlePress(void* menu, int button) {  // true: done, the game need not see it
    const int row = Row(menu);
    if (g_capture_row >= 0) return true;
    switch (button) {
        case kAccept: case kAccept2:
            Save();
            LeavePages(menu);
            return false;
        case kBack: case kBack2:
            g_editing = false;
            LeavePages(menu);
            return false;
        case kDown:
            if (row == kRows - 1 && g_page < kPages - 1) {
                BeginEditing();
                ShowPage(menu, g_page + 1, 0);
                PlayUiSound(game::kSndDown);
                return true;
            }
            break;
        case kUp:
            if (row == 0 && g_page > 0) {
                ShowPage(menu, g_page - 1, kRows - 1);
                PlayUiSound(game::kSndUp);
                return true;
            }
            break;
        default: break;
    }
    if (g_page == 0) return false;
    switch (button) {
        case kUp: case kDown: {
            const int next = row + (button == kUp ? -1 : 1);
            if (next < 0 || next >= kRows) {
                PlayUiSound(game::kSndFail);
                return true;
            }
            SelectRow(menu, next);
            Refresh(menu);
            UpdateArrows(menu);
            PlayUiSound(button == kUp ? game::kSndUp : game::kSndDown);
            return true;
        }
        case kLeft: case kRight:
            if (g_page == 1) {
                kSettings[row].change(g_edit, button == kLeft ? -1 : 1);
            } else {
                g_capture_row = row;
                g_capture_until = GetTickCount64() + 10000;
                BeginCapture();
            }
            Refresh(menu);
            PlayUiSound(game::kSndTick);
            return true;
        case kRestore:
            if (g_page == 1) {
                const Config defaults;
                g_edit = defaults;
                g_edit.log = g_saved.log;
            } else {
                g_keys.Reset();
            }
            Refresh(menu);
            PlayUiSound(game::kSndTick);
            return true;
        default: return false;  // the help window works on our texts
    }
}

// ------------------------------------------------------------------- hooks
int __fastcall OnInput(void* menu, void*, int kind, int button, int extra) {
    if (kind == kPress && Field<int>(menu, kState) == kStateBrowse && HandlePress(menu, button)) {
        return o.input(menu, nullptr, kind, 4, extra);  // unused button: only resets the idle timer
    }
    const int result = o.input(menu, nullptr, kind, button, extra);
    if (kind == kPress && Field<int>(menu, kState) == kStateBrowse) UpdateArrows(menu);
    return result;
}

void __fastcall OnUpdate(void* menu, void*, float dt) {
    if (g_capture_row >= 0) {
        int key = km::kNone;
        if (CaptureDone(&key)) {
            if (key != km::kNone) {
                g_keys.Bind(kKeyRows[g_page - 2][g_capture_row].game_key, key);
                g_edit.key_map = 1;
            }
            g_capture_row = -1;
            Refresh(menu);
            PlayUiSound(game::kSndTick);
        } else if (GetTickCount64() > g_capture_until) {
            CancelCapture();
            g_capture_row = -1;
            Refresh(menu);
        }
    }
    o.update(menu, nullptr, dt);
}

void __fastcall OnBuild(void* menu, void*) {
    const bool first = !Field<BYTE>(menu, kBuilt);
    o.build(menu, nullptr);
    if (first) UpdateArrows(menu);
}

void __fastcall OnActivate(void* menu, void*, int on) {
    if (g_page > 0 && Field<BYTE>(menu, kBuilt) && Field<void*>(menu, kPanel)) LeavePages(menu);
    g_editing = false;
    o.activate(menu, nullptr, on);
}

// The game may free its widgets without closing the menu first.
void __fastcall OnDropWidgets(void* menu, void*) {
    if (Field<void*>(menu, kPanel)) LeavePages(menu);
    g_editing = false;
    o.drop_widgets(menu, nullptr);
}

void* __fastcall OnDestroy(void* menu, void*, int flags) {
    if (g_capture_row >= 0) CancelCapture();
    g_capture_row = -1;
    g_page = 0;
    g_editing = false;
    return o.destroy(menu, nullptr, flags);
}

template <typename Fn>
void Replace(int slot, Fn& original, Fn replacement) {
    void* vtable = reinterpret_cast<void*>(GameAddr(game::kOptionsVtable));
    original = reinterpret_cast<Fn>(HookVtable(&vtable, slot, reinterpret_cast<void*>(replacement)));
}

}  // namespace

void InstallMenu() {
    if (!CheckMenuCode()) return;
    CollectSizes();
    for (const std::wstring& dir : ModDirs()) {
        const std::wstring file = dir + L"sudekifix_lang.ini";
        if (GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES) g_lang_files.push_back(file);
    }
    Replace(1, o.destroy, &OnDestroy);
    Replace(2, o.update, &OnUpdate);
    Replace(4, o.build, &OnBuild);
    Replace(6, o.activate, &OnActivate);
    Replace(11, o.input, &OnInput);
    Replace(19, o.drop_widgets, &OnDropWidgets);
    Log("options menu: settings pages added (%u resolutions, %u translations)", (unsigned)g_sizes.size(),
        (unsigned)g_lang_files.size());
}

}  // namespace sfx
