// SudekiFix pages inside the game's own OPTIONS menu.
//
// The menu (class UILayerOptionsMenu) has nine rows, each tied to one of nine
// stored values. Its list box can hold more entries and scrolls, so OPTIONS
// gets a tenth entry that opens a settings page; from there rows open the
// pages for keys and controller buttons. Pages swap the entries of the list box. The game's refresh routine
// only draws nine fixed rows, so it is run on what those rows should show at
// the moment; the game's own values are put back right after. List, highlight,
// help window, fades and sounds stay the game's.
//
// Only entries of the class's virtual table are replaced, no game code.
#include <algorithm>
#include <iterator>

#include "game.hpp"
#include "input.hpp"
#include "menu_text.hpp"
#include "modapi.hpp"
#include "padicons.hpp"

namespace sfx {
namespace {

namespace km = keymap;

constexpr int kRows = 9;   // rows on screen, and the game's own entries
enum Page { kOptions, kSettingsPage, kKeysPage, kPadPage, kModPage };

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
constexpr size_t kListFirst = 0x7c;     // entry on the top row
constexpr size_t kListRow = 0x88;       // selected entry
constexpr size_t kListVisible = 0x98;

constexpr int kPress = 5;  // input event kind
constexpr int kStateBrowse = 3;
enum Button { kAccept = 0, kBack = 1, kAccept2 = 2, kBack2 = 3, kUp = 6, kDown = 7, kLeft = 8, kRight = 9, kInfo = 10, kRestore = 11 };

template <typename T>
T& Field(void* base, size_t offset) { return *reinterpret_cast<T*>(static_cast<BYTE*>(base) + offset); }

BYTE* Data(void* menu) { return Field<BYTE*>(menu, kData); }
BYTE* List(void* menu) { return Data(menu) + kList; }
int Row(void* menu) { return Field<int>(List(menu), kListRow); }
int First(void* menu) { return Field<int>(List(menu), kListFirst); }

// A text as the game stores it: the flag bit marks text held in place.
struct GameText {
    uint32_t length;
    wchar_t chars[(kTextSize - 4) / sizeof(wchar_t)];
};
static_assert(sizeof(GameText) == kTextSize, "GameText must match the game's text slots");

void SetText(GameText* text, const std::wstring& value) {
    wcsncpy_s(text->chars, value.c_str(), _TRUNCATE);
    text->length = 0x80000000u | static_cast<uint32_t>(wcslen(text->chars));
}

// ------------------------------------------------------ calls into the game
void FillList(void* menu) { reinterpret_cast<void(__stdcall*)(void*)>(GameAddr(game::kOptionsFillList))(menu); }
void SelectRow(void* menu, int row) {
    reinterpret_cast<void(__fastcall*)(void*, void*, int)>(GameAddr(game::kListSelect))(List(menu), nullptr, row);
}

void AddEntry(void* menu, int index, const std::wstring& name) {
    GameText text{};
    SetText(&text, name);
    const DWORD colour = *reinterpret_cast<DWORD*>(GameAddr(game::kListColour));
    reinterpret_cast<void(__stdcall*)(void*, int, void*, int, DWORD)>(GameAddr(game::kListAdd))(List(menu), index, &text, -1, colour);
}

void ClearList(void* menu) {
    const uintptr_t fn = GameAddr(game::kListClear);
    void* list = List(menu);
    __asm {
        mov esi, list
        call fn
    }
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

const Setting kSettings[] = {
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
    {L"SuperSampling", [](const Config& c) { return c.super_sampling > 100 ? std::to_wstring(c.super_sampling) + L"%" : Text(L"Value.Off"); },
     [](Config& c, int d) { c.super_sampling = Step({100, 125, 150, 175, 200}, c.super_sampling, d); }},
    {L"Anisotropy", [](const Config& c) { return Times(c.anisotropy); },
     [](Config& c, int d) { c.anisotropy = Step({0, 2, 4, 8, 16}, c.anisotropy, d); }},
    {L"Shadows", [](const Config& c) { return c.shadow_size > 0 ? std::to_wstring(c.shadow_size) : Text(L"Value.Original"); },
     [](Config& c, int d) { c.shadow_size = Step({0, 1024, 2048, 4096}, c.shadow_size, d); }},
    {L"Brightness", [](const Config& c) { return std::to_wstring(c.brightness) + L"%"; },
     [](Config& c, int d) { c.brightness = Step({60, 70, 80, 90, 100, 110, 120, 130, 140, 150, 160, 180, 200, 220, 250}, c.brightness, d); }},
    {L"VSync", [](const Config& c) { return OnOff(c.vsync); }, [](Config& c, int) { c.vsync = !c.vsync; }},
    {L"FPSLimit", [](const Config& c) { return c.fps_limit > 0 ? std::to_wstring(c.fps_limit) : Text(L"Value.Off"); },
     [](Config& c, int d) { c.fps_limit = Step({0, 30, 60, 90, 120, 144, 165, 240}, c.fps_limit, d); }},
    {L"FOV", [](const Config& c) { return c.fov > 0 ? std::to_wstring(c.fov) : Text(L"Value.Original"); },
     [](Config& c, int d) { c.fov = Step({0, 65, 70, 75, 80, 85, 90, 100, 110}, c.fov, d); }},
    {L"CameraDistance",
     [](const Config& c) {
         if (c.camera_distance == 100) return Text(L"Value.Original");
         wchar_t text[16];
         swprintf_s(text, L"%.2fx", c.camera_distance / 100.0);
         return std::wstring(text);
     },
     [](Config& c, int d) { c.camera_distance = Step({75, 100, 125, 150, 175, 200, 250}, c.camera_distance, d); }},
    {L"Collision", [](const Config& c) { return OnOff(c.camera_collision); }, [](Config& c, int) { c.camera_collision = !c.camera_collision; }},
    {L"VerticalLook", [](const Config& c) { return OnOff(c.vertical_look); }, [](Config& c, int) { c.vertical_look = !c.vertical_look; }},
    {L"HorizontalSpeed", [](const Config& c) { return std::to_wstring(c.horizontal_speed) + L"%"; },
     [](Config& c, int d) { c.horizontal_speed = Step({25, 50, 75, 100, 125, 150, 175, 200, 250, 300, 400}, c.horizontal_speed, d); }},
    {L"VerticalSpeed", [](const Config& c) { return std::to_wstring(c.vertical_speed) + L"%"; },
     [](Config& c, int d) { c.vertical_speed = Step({25, 50, 75, 100, 125, 150, 175, 200, 250, 300, 400}, c.vertical_speed, d); }},
    {L"VerticalInvert", [](const Config& c) { return OnOff(c.vertical_invert); }, [](Config& c, int) { c.vertical_invert = !c.vertical_invert; }},
    {L"AimHorizontal", [](const Config& c) { return std::to_wstring(c.aim_horizontal) + L"%"; },
     [](Config& c, int d) { c.aim_horizontal = Step({10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 125, 150, 200}, c.aim_horizontal, d); }},
    {L"AimVertical", [](const Config& c) { return std::to_wstring(c.aim_vertical) + L"%"; },
     [](Config& c, int d) { c.aim_vertical = Step({10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 125, 150, 200}, c.aim_vertical, d); }},
    {L"AimSmooth", [](const Config& c) { return OnOff(c.aim_smooth); }, [](Config& c, int) { c.aim_smooth = !c.aim_smooth; }},
    {L"UIProportions", [](const Config& c) { return Text(c.ui_proportions ? L"Value.Centred" : L"Value.Stretched"); },
     [](Config& c, int) { c.ui_proportions = !c.ui_proportions; }},
    {L"UISize", [](const Config& c) { return std::to_wstring(c.ui_size) + L"%"; },
     [](Config& c, int d) { c.ui_size = Step({50, 60, 70, 80, 90, 100}, c.ui_size, d); }},
    {L"Subtitles",
     [](const Config& c) { return Text(c.subtitles <= 0 ? L"Value.Off" : c.subtitles == 1 ? L"Value.Small" : c.subtitles == 2 ? L"Value.Medium" : L"Value.Large"); },
     [](Config& c, int d) { c.subtitles = Step({0, 1, 2, 3}, c.subtitles, d); }},
    {L"VoiceFix", [](const Config& c) { return OnOff(c.relax_audio_cap); }, [](Config& c, int) { c.relax_audio_cap = !c.relax_audio_cap; }},
    {L"Keys", nullptr, nullptr},  // these two open a page
    {L"Buttons", nullptr, nullptr},
    {L"SkipIntro", [](const Config& c) { return OnOff(c.skip_intro); }, [](Config& c, int) { c.skip_intro = !c.skip_intro; }},
    {L"Mods", [](const Config& c) { return OnOff(c.mods); }, [](Config& c, int) { c.mods = !c.mods; }},
};

constexpr int kKeysRow = 23, kButtonsRow = 24;
// After the settings, only when plugins added options: opens their page.
constexpr int kModRow = static_cast<int>(std::size(kSettings));

// The game's default key of each action (launcherdata\DefaultOptions.xml).
struct KeyRow {
    const wchar_t* id;
    int game_key;
};
constexpr KeyRow kKeyRows[] = {
    {L"Key.Forward", 0x11}, {L"Key.Back", 0x1F}, {L"Key.Left", 0x1E}, {L"Key.Right", 0x20}, {L"Key.Walk", 0x2A},
    {L"Key.Block", 0x39}, {L"Key.Primary", km::kMouseBase}, {L"Key.Secondary", km::kMouseBase + 1}, {L"Key.Sweep", 0x13},
    {L"Key.FirstPerson", 0x2F}, {L"Key.FirstPersonHold", 0x21}, {L"Key.ResetCamera", 0x12}, {L"Key.PrevCharacter", 0x3B},
    {L"Key.NextCharacter", 0x3C}, {L"Key.QuickMenu", 0x10}, {L"Key.MainMenu", 0x32}, {L"Key.NextWeapon", 0x19}, {L"Key.PrevWeapon", 0x18},
    {L"Key.QuickShot1", 0x02}, {L"Key.QuickShot2", 0x03}, {L"Key.QuickShot3", 0x04}, {L"Key.QuickShot4", 0x05},
    {L"Key.QuickSkill1", 0x06}, {L"Key.QuickSkill2", 0x07}, {L"Key.QuickSkill3", 0x08}, {L"Key.QuickSkill4", 0x09}, {L"Key.QuickSkill5", 0x0A},
};

// The game's controller buttons and what they do (fixed in SUDEKI.exe).
struct ButtonRow {
    const wchar_t* id;
    int button;
};
constexpr ButtonRow kButtonRows[] = {
    {L"Button.Attack", padmap::kA}, {L"Button.Strong", padmap::kX}, {L"Button.Sweep", padmap::kB}, {L"Button.QuickMenu", padmap::kY},
    {L"Button.FirstPerson", padmap::kLT}, {L"Button.Block", padmap::kRT}, {L"Button.PrevCharacter", padmap::kLB}, {L"Button.NextCharacter", padmap::kRB},
    {L"Button.Item1", padmap::kUp}, {L"Button.Item2", padmap::kRight}, {L"Button.Item3", padmap::kDown}, {L"Button.Item4", padmap::kLeft},
    {L"Button.LeftStick", padmap::kLS}, {L"Button.RightStick", padmap::kRS}, {L"Button.MainMenu", padmap::kStart}, {L"Button.Quit", padmap::kBack},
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
int g_state;               // the menu's state at the last update
bool g_editing;            // g_edit and g_keys hold this visit's changes
Config g_edit, g_saved;
km::Map g_keys, g_saved_keys;
padmap::Map g_buttons, g_saved_buttons;
std::vector<int> g_mod_values, g_saved_mod_values;
int g_capture_row = -1;
ULONGLONG g_capture_until;
BYTE g_value_buffer[(kRows + 1) * kTextSize];

std::wstring ReadText(const BYTE* slot) {
    const bool inplace = (*reinterpret_cast<const uint32_t*>(slot) & 0x80000000u) != 0;
    const wchar_t* p = inplace ? reinterpret_cast<const wchar_t*>(slot + 4) : *reinterpret_cast<const wchar_t* const*>(slot + 4);
    return p ? p : L"";
}

int RowCount(int page) {
    switch (page) {
        case kOptions: return kRows + 1;
        case kSettingsPage: return kModRow + (PluginOptions().empty() ? 0 : 1);
        case kKeysPage: return static_cast<int>(std::size(kKeyRows));
        case kModPage: return static_cast<int>(PluginOptions().size());
        default: return static_cast<int>(std::size(kButtonRows));
    }
}

// Is this entry one of ours (and not one of the game's nine)?
bool Ours(int row) { return g_page != kOptions || row >= kRows; }

std::wstring RowName(int page, int row) {
    if (page == kModPage) return PluginOptions()[row].name;
    if (page == kSettingsPage && row == kModRow) return Text(L"ModOptions");
    return Text(page == kOptions ? L"Options" : page == kSettingsPage ? kSettings[row].id : page == kKeysPage ? kKeyRows[row].id : kButtonRows[row].id);
}
std::wstring RowInfo(int page, int row) {
    if (page == kKeysPage) return Text(L"Key.Info");
    if (page == kPadPage) return Text(L"Button.Info");
    if (page == kModPage) return PluginOptions()[row].info;
    if (page == kSettingsPage && row == kModRow) return Text(L"ModOptions.Info");
    return Text((page == kOptions ? L"Options" : std::wstring(kSettings[row].id)) + L".Info");
}

std::wstring PluginValue(int row) {
    const PluginOption& opt = PluginOptions()[row];
    const int v = g_mod_values[row];
    const size_t at = static_cast<size_t>((v - opt.min) / opt.step);
    return at < opt.labels.size() ? opt.labels[at] : std::to_wstring(v);
}

// How a controller button is called on the page.
std::wstring ButtonName(int button) {
    static constexpr const wchar_t* kArrows[] = {L"Value.DpadUp", L"Value.DpadDown", L"Value.DpadLeft", L"Value.DpadRight"};
    if (button >= padmap::kUp && button <= padmap::kRight) return Text(kArrows[button - padmap::kUp]);
    if (button == padmap::kBack) return L"Back";
    if (button == padmap::kStart) return L"Start";
    return Widen(padmap::Name(button).c_str());
}

std::wstring RowValue(int page, int row) {
    if (page == kOptions) return Text(L"Value.Open");
    if (page == kModPage) return PluginValue(row);
    if (page == kSettingsPage) {
        if (row == kModRow) return Text(L"Value.Open");
        if (row == kKeysRow) return Text(g_keys.Empty() ? L"Value.Default" : L"Value.Custom");
        if (row == kButtonsRow) return Text(g_buttons.Empty() ? L"Value.Default" : L"Value.Custom");
        return kSettings[row].show(g_edit);
    }
    if (row == g_capture_row) return Text(page == kPadPage ? L"Value.PressButton" : L"Value.PressKey");
    if (page == kPadPage) {
        const int button = g_buttons.PhysicalFor(kButtonRows[row].button);
        return button == padmap::kNone ? Text(L"Value.NoKey") : ButtonName(button);
    }
    const int key = g_keys.PhysicalFor(kKeyRows[row].game_key);
    return key == km::kNone ? Text(L"Value.NoKey") : Widen(km::Name(key).c_str());
}

// Needed whenever the rows on screen are not exactly the game's nine.
bool NeedsRefresh(void* menu) {
    return Field<BYTE>(menu, kBuilt) && Field<void*>(menu, kPanel) && (g_page != kOptions || First(menu) > 0);
}

// Runs the game's refresh routine on the entries now on screen. A text row
// shows text number (first + value + 0x1d) of the data block. Choosing "first"
// so that this lands on our buffer makes it show our text; the buffer is
// aligned to the block's text grid.
void Refresh(void* menu) {
    auto refresh = reinterpret_cast<void(__stdcall*)(void*)>(GameAddr(game::kOptionsRefresh));
    if (!NeedsRefresh(menu)) {
        refresh(menu);
        return;
    }
    int types[2 * kRows];
    DWORD values[kRows];
    memcpy(types, &Field<int>(menu, kRowType), sizeof(types));
    memcpy(values, &Field<DWORD>(menu, kRowValue), sizeof(values));

    BYTE* data = Data(menu);
    uintptr_t at = reinterpret_cast<uintptr_t>(g_value_buffer);
    const uintptr_t grid = reinterpret_cast<uintptr_t>(data) % kTextSize;
    at += (grid + kTextSize - at % kTextSize) % kTextSize;
    const int first = First(menu), selected = Row(menu);
    for (int i = 0; i < kRows; ++i, at += kTextSize) {
        const int row = first + i;
        int* type = &Field<int>(menu, kRowType + i * 8);
        DWORD* value = &Field<DWORD>(menu, kRowValue + i * 4);
        if (!Ours(row)) {
            type[0] = types[row * 2];
            type[1] = types[row * 2 + 1];
            *value = values[row];
            continue;
        }
        SetText(reinterpret_cast<GameText*>(at), row < RowCount(g_page) ? RowValue(g_page, row) : std::wstring());
        const int index = static_cast<int>(static_cast<intptr_t>(at - reinterpret_cast<uintptr_t>(data)) / static_cast<intptr_t>(kTextSize));
        type[0] = 1;
        type[1] = index - static_cast<int>(kFirstValueText);
        *value = 0;
    }
    // The routine also starts the volume previews of the game's rows 0 and 1;
    // the real selection has had its turn already.
    Field<int>(List(menu), kListRow) = Field<int>(menu, kLastRow) = selected - first;
    int& mute = *reinterpret_cast<int*>(GameAddr(game::kSoundMute));
    const int before = mute;
    mute = 1;
    refresh(menu);
    mute = before;
    Field<int>(List(menu), kListRow) = Field<int>(menu, kLastRow) = selected;
    memcpy(&Field<int>(menu, kRowType), types, sizeof(types));
    memcpy(&Field<DWORD>(menu, kRowValue), values, sizeof(values));
}

void Select(void* menu, int row) {
    SelectRow(menu, row);
    Refresh(menu);
}

void ShowPage(void* menu, int page, int row) {
    g_page = page;
    if (page == kOptions) {
        FillList(menu);
        AddEntry(menu, kRows, RowName(page, kRows));
    } else {
        ClearList(menu);
        for (int i = 0; i < RowCount(page); ++i) AddEntry(menu, i, RowName(page, i));
    }
    Select(menu, row);
}

void BeginEditing() {
    if (g_editing) return;
    g_editing = true;
    g_saved = g_edit = ReadConfig(IniPath());
    g_saved_keys = g_keys = CurrentKeyMap();
    g_saved_buttons = g_buttons = CurrentPadMap();
    g_mod_values.clear();
    for (const PluginOption& opt : PluginOptions()) g_mod_values.push_back(ReadPluginOption(opt));
    g_saved_mod_values = g_mod_values;
}

void Save() {
    if (!g_editing) return;
    g_editing = false;
    bool ok = WriteConfig(IniPath(), g_edit);
    if (g_keys.target != g_saved_keys.target) ok = WriteKeyMap(IniPath(), g_keys) && ok;
    if (g_buttons.target != g_saved_buttons.target) ok = WritePadMap(IniPath(), g_buttons) && ok;
    Log("options menu: settings %s", ok ? "saved" : "could not be written to SudekiFix.ini");
    for (size_t i = 0; i < g_mod_values.size() && i < PluginOptions().size(); ++i) {
        if (g_mod_values[i] == g_saved_mod_values[i]) continue;
        const PluginOption& opt = PluginOptions()[i];
        if (!WritePluginOption(opt, g_mod_values[i])) Log("options menu: cannot write %s", Narrow(opt.ini).c_str());
        if (opt.changed) opt.changed(g_mod_values[i], opt.user);
    }
    // These can change while the game runs; the rest is read at the start.
    g_cfg.fps_limit = g_edit.fps_limit;
    g_cfg.anisotropy = g_edit.anisotropy;
    g_cfg.shadow_size = g_edit.shadow_size;
    g_cfg.fov = g_edit.fov;
    g_cfg.camera_distance = g_edit.camera_distance;
    g_cfg.camera_collision = g_edit.camera_collision;
    g_cfg.vertical_look = g_edit.vertical_look;
    g_cfg.vertical_speed = g_edit.vertical_speed;
    g_cfg.vertical_invert = g_edit.vertical_invert;
    g_cfg.horizontal_speed = g_edit.horizontal_speed;
    g_cfg.aim_horizontal = g_edit.aim_horizontal;
    g_cfg.aim_vertical = g_edit.aim_vertical;
    g_cfg.aim_smooth = g_edit.aim_smooth;
    g_cfg.ui_proportions = g_edit.ui_proportions;
    g_cfg.ui_size = g_edit.ui_size;
    g_cfg.subtitles = g_edit.subtitles;
    UseKeyMap(g_keys);
    UsePadMap(g_buttons);
}

void StopCapture() {
    if (g_capture_row < 0) return;
    g_page == kPadPage ? CancelPadCapture() : CancelCapture();
    g_capture_row = -1;
}

// Changes are kept however the pages are left.
void LeavePages(void* menu) {
    StopCapture();
    Save();
    if (g_page != kOptions) ShowPage(menu, kOptions, kRows);
}

// Lets the game open its help window on one of our entries: the window reads
// the name and help text stored for the selected row.
void ShowHelp(void* menu, int kind, int extra) {
    const int row = Row(menu);
    BYTE* name = Data(menu) + kFirstName * kTextSize;
    BYTE* info = Data(menu) + kFirstInfo * kTextSize;
    const std::wstring old_name = ReadText(name), old_info = ReadText(info);
    AssignText(name, RowName(g_page, row).c_str());
    AssignText(info, RowInfo(g_page, row).c_str());
    Field<int>(List(menu), kListRow) = 0;
    o.input(menu, nullptr, kind, kInfo, extra);
    Field<int>(List(menu), kListRow) = row;
    AssignText(name, old_name.c_str());
    AssignText(info, old_info.c_str());
}

bool HandlePress(void* menu, int button) {  // true: done, the game need not see it
    const int row = Row(menu);
    const bool accept = button == kAccept || button == kAccept2;
    const bool back = button == kBack || button == kBack2;
    if (g_capture_row >= 0) {  // the device waited for is hidden, so this is another one
        if (back) {
            StopCapture();
            Refresh(menu);
            PlayUiSound(game::kSndLeave);
        }
        return true;
    }
    if (!Ours(row)) return false;

    if (g_page == kOptions) {
        if (accept) {
            BeginEditing();
            ShowPage(menu, kSettingsPage, 0);
            PlayUiSound(game::kSndEnter);
            return true;
        }
        if (button != kLeft && button != kRight) return false;
        PlayUiSound(game::kSndFail);  // the game would change a value that does not exist
        return true;
    }

    if (button == kUp || button == kDown) {
        const int next = row + (button == kUp ? -1 : 1);
        if (next < 0 || next >= RowCount(g_page)) {
            PlayUiSound(game::kSndFail);
        } else {
            Select(menu, next);
            PlayUiSound(button == kUp ? game::kSndUp : game::kSndDown);
        }
        return true;
    }
    const bool change = button == kLeft || button == kRight;
    if (g_page == kModPage) {
        const PluginOption& opt = PluginOptions()[row];
        if (change) {
            int& v = g_mod_values[row];
            v += button == kLeft ? -opt.step : opt.step;
            if (v > opt.max) v = opt.min;
            if (v < opt.min) v = opt.min + (opt.max - opt.min) / opt.step * opt.step;
            Refresh(menu);
            PlayUiSound(game::kSndTick);
        } else if (accept || back) {
            ShowPage(menu, kSettingsPage, kModRow);
            PlayUiSound(game::kSndLeave);
        } else if (button == kRestore) {
            for (size_t i = 0; i < g_mod_values.size(); ++i) g_mod_values[i] = PluginOptions()[i].default_value;
            Refresh(menu);
            PlayUiSound(game::kSndTick);
        } else {
            return false;
        }
        return true;
    }
    if (g_page == kSettingsPage) {
        const bool opens = row == kKeysRow || row == kButtonsRow || row == kModRow;
        if (opens && accept) {
            ShowPage(menu, row == kKeysRow ? kKeysPage : row == kButtonsRow ? kPadPage : kModPage, 0);
            PlayUiSound(game::kSndEnter);
        } else if (accept || back) {
            LeavePages(menu);
            PlayUiSound(game::kSndLeave);
        } else if (change && opens) {
            PlayUiSound(game::kSndFail);
        } else if (change) {
            kSettings[row].change(g_edit, button == kLeft ? -1 : 1);
            g_cfg.brightness = g_edit.brightness;  // seen while choosing
            Refresh(menu);
            PlayUiSound(game::kSndTick);
        } else if (button == kRestore) {
            g_edit = Config();
            g_edit.log = g_saved.log;
            g_cfg.brightness = g_edit.brightness;
            Refresh(menu);
            PlayUiSound(game::kSndTick);
        } else {
            return false;
        }
        return true;
    }
    if (accept || change) {
        g_capture_row = row;
        g_capture_until = GetTickCount64() + 10000;
        g_page == kPadPage ? BeginPadCapture() : BeginCapture();
        Refresh(menu);
        PlayUiSound(game::kSndTick);
    } else if (back) {
        ShowPage(menu, kSettingsPage, g_page == kPadPage ? kButtonsRow : kKeysRow);
        PlayUiSound(game::kSndLeave);
    } else if (button == kRestore) {
        g_page == kPadPage ? g_buttons.Reset() : g_keys.Reset();
        Refresh(menu);
        PlayUiSound(game::kSndTick);
    } else {
        return false;
    }
    return true;
}

// ------------------------------------------------------------------- hooks
int __fastcall OnInput(void* menu, void*, int kind, int button, int extra) {
    const bool browsing = kind == kPress && Field<int>(menu, kState) == kStateBrowse;
    if (browsing && HandlePress(menu, button)) {
        return o.input(menu, nullptr, kind, 4, extra);  // unused button: only resets the idle timer
    }
    if (browsing && button == kInfo && Ours(Row(menu))) {
        ShowHelp(menu, kind, extra);
        return 0;
    }
    const int result = o.input(menu, nullptr, kind, button, extra);
    if (kind == kPress && NeedsRefresh(menu)) Refresh(menu);  // the game drew its rows unscrolled
    return result;
}

void __fastcall OnUpdate(void* menu, void*, float dt) {
    if (g_capture_row >= 0) {
        const bool pad = g_page == kPadPage;
        int key = km::kNone;
        const bool done = pad ? PadCaptureDone(&key) : CaptureDone(&key);
        if (done || GetTickCount64() > g_capture_until) {
            if (done && pad && key != padmap::kNone) g_buttons.Bind(kButtonRows[g_capture_row].button, key);
            if (done && !pad && key != km::kNone) g_keys.Bind(kKeyRows[g_capture_row].game_key, key);
            if (!done) pad ? CancelPadCapture() : CancelCapture();
            g_capture_row = -1;
            Refresh(menu);
            if (done) PlayUiSound(game::kSndTick);
        }
    }
    o.update(menu, nullptr, dt);
    const int state = Field<int>(menu, kState);
    if (state != g_state && state != 0 && NeedsRefresh(menu)) Refresh(menu);  // the game redraws its rows on opening
    g_state = state;
}

void __fastcall OnBuild(void* menu, void*) {
    const bool first = !Field<BYTE>(menu, kBuilt);
    o.build(menu, nullptr);
    if (!first) return;
    int& visible = Field<int>(List(menu), kListVisible);
    if (visible > kRows) visible = kRows;
    AddEntry(menu, kRows, RowName(kOptions, kRows));
    SelectRow(menu, 0);
}

void __fastcall OnActivate(void* menu, void*, int on) {
    if (Field<BYTE>(menu, kBuilt) && Field<void*>(menu, kPanel)) LeavePages(menu);
    o.activate(menu, nullptr, on);
}

// The game may free its widgets without closing the menu first.
void __fastcall OnDropWidgets(void* menu, void*) {
    if (Field<void*>(menu, kPanel)) LeavePages(menu);
    o.drop_widgets(menu, nullptr);
}

void* __fastcall OnDestroy(void* menu, void*, int flags) {
    StopCapture();
    Save();
    g_page = kOptions;
    return o.destroy(menu, nullptr, flags);
}

template <typename Fn>
void Replace(int slot, Fn& original, Fn replacement) {
    void* vtable = reinterpret_cast<void*>(GameAddr(game::kOptionsVtable));
    original = reinterpret_cast<Fn>(HookVtable(&vtable, slot, reinterpret_cast<void*>(replacement)));
}

}  // namespace

std::wstring MenuTextFor(const std::wstring& id) { return Text(id); }

void InstallMenu() {
    for (const std::wstring& dir : ModDirs()) {
        const std::wstring file = dir + L"sudekifix_lang.ini";
        if (GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES) g_lang_files.push_back(file);
    }
    if (!CheckMenuCode()) return;
    CollectSizes();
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
