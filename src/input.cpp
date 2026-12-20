// Key remapping. SUDEKI.exe reads the keyboard and mouse only through
// DirectInput 8 with the standard c_dfDIKeyboard / c_dfDIMouse formats (no
// GetAsyncKeyState, no window key messages), and this DLL is the dinput8.dll
// it loads. So the remap is applied where the game reads input: immediate
// state (GetDeviceState) and buffered events (GetDeviceData). The game's own
// action table is untouched; it simply sees the remapped keys.
//
// [KeyMap] in SudekiFix.ini: <physical key> = <key the game sees>.
// A mouse button can stand in for a key and the other way round.
#include "core.hpp"

#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>

#include <algorithm>
#include <map>
#include <mutex>
#include <vector>

#include "input.hpp"
#include "padicons.hpp"
#include "quicksave.hpp"

namespace sfx {
namespace {

namespace km = keymap;

constexpr GUID kSysKeyboard = {0x6F1D2B61, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
constexpr GUID kSysMouse = {0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
constexpr DWORD kMouseButtonOfs = 12;  // FIELD_OFFSET(DIMOUSESTATE, rgbButtons)

enum class Kind { Other, Keyboard, Mouse };

using CreateDevice_t = HRESULT(STDMETHODCALLTYPE*)(IDirectInput8A*, REFGUID, IDirectInputDevice8A**, LPUNKNOWN);
using GetDeviceState_t = HRESULT(STDMETHODCALLTYPE*)(IDirectInputDevice8A*, DWORD, LPVOID);
using GetDeviceData_t = HRESULT(STDMETHODCALLTYPE*)(IDirectInputDevice8A*, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);

struct DeviceVtable {
    GetDeviceState_t get_state = nullptr;
    GetDeviceData_t get_data = nullptr;
};

struct Event {
    DWORD ofs, data, time, seq;
    UINT_PTR app;
};

km::Map g_map;
std::vector<int16_t> g_held(km::kCodes, int16_t{-1});  // what each held key was sent as
std::mutex g_mutex;
CreateDevice_t o_CreateDevice;
std::map<void*, Kind> g_kinds;            // device -> kind
std::map<void**, DeviceVtable> g_vtables; // a device class vtable -> originals
uint8_t g_keys_raw[256];
uint8_t g_buttons_raw[km::kMouseButtons];
std::vector<Event> g_pending[2];          // events moved to [0] keyboard, [1] mouse

// Key capture for the options menu. While it runs the game sees no presses;
// the captured key stays hidden until it is released.
enum class Capture { Off, WaitRelease, WaitKey, Drain };
Capture g_capture = Capture::Off;
int g_captured = km::kNone;

bool Active() { return !g_map.Empty() || g_capture != Capture::Off; }
// Held keys are not enough: a key released while another window had the focus
// can stay down in the game's view.
void NotePress(int code) {
    auto held = [](int vk) { return GetAsyncKeyState(vk) < 0; };
    if (km::IsGameKey(code) && !held(VK_CONTROL) && !held(VK_MENU) && !held(VK_LWIN) && !held(VK_RWIN)) NoteKeyboardInput();
}

// A quick save or load key, as the game would see it, went down.
void NoteAction(int game_key) {
    if (GetAsyncKeyState(VK_MENU) < 0) return;
    if (game_key == km::kQuickSave) RequestQuick(Quick::Save);
    if (game_key == km::kQuickLoad) RequestQuick(Quick::Load);
}

int TargetOf(int code) { return g_map.target[code]; }

// Keys that drive the menu itself; moving them could lock the user out.
bool Reserved(int code) {
    switch (code) {
        case 0x1C: case 0x3D: case 0x3E: case 0xC8: case 0xCB: case 0xCD: case 0xD0: case 0xDB: case 0xDC: return true;
        default: return false;
    }
}

// F4 belongs to the window while Alt is held; in the game it restores defaults.
bool IsAltF4(int code) { return code == 0x3E && GetAsyncKeyState(VK_MENU) < 0; }

void StepCapture() {
    if (g_capture == Capture::Off) return;
    int down = km::kNone;
    for (int i = 0; i < km::kCodes && down == km::kNone; ++i) {
        if ((i < km::kMouseBase ? g_keys_raw[i] : g_buttons_raw[i - km::kMouseBase]) & 0x80) down = i;
    }
    if (g_capture == Capture::WaitKey) {
        if (down == km::kNone || Reserved(down)) return;
        g_captured = down == 0x01 ? km::kNone : down;  // Esc cancels
        g_capture = Capture::Drain;
    } else if (down == km::kNone) {
        g_capture = g_capture == Capture::WaitRelease ? Capture::WaitKey : Capture::Off;
    }
}

Kind KindOf(void* dev) {
    auto it = g_kinds.find(dev);
    return it == g_kinds.end() ? Kind::Other : it->second;
}

// Only called from hooks installed after the vtable's entry was added.
const DeviceVtable& VtableOf(void* dev) { return g_vtables.find(*reinterpret_cast<void***>(dev))->second; }

HRESULT STDMETHODCALLTYPE HookGetDeviceState(IDirectInputDevice8A* dev, DWORD size, LPVOID data) {
    HRESULT hr = VtableOf(dev).get_state(dev, size, data);
    if (FAILED(hr) || !data) return hr;
    std::lock_guard<std::mutex> lock(g_mutex);
    Kind kind = KindOf(dev);
    auto bytes = static_cast<uint8_t*>(data);
    if (kind == Kind::Keyboard && size >= 256) {
        if (IsAltF4(0x3E)) bytes[0x3E] = 0;
        for (int i = 0; i < 256; ++i) {
            if (!(bytes[i] & 0x80) || (g_keys_raw[i] & 0x80)) continue;
            NotePress(i);
            if (g_capture == Capture::Off) NoteAction(TargetOf(i));
        }
        memcpy(g_keys_raw, bytes, 256);
        const bool hidden = g_capture != Capture::Off;
        StepCapture();
        if (hidden) memset(bytes, 0, 256);
        else if (Active()) g_map.Apply(g_keys_raw, g_buttons_raw, bytes, nullptr);
    } else if (kind == Kind::Mouse && size > kMouseButtonOfs) {
        DWORD n = std::min<DWORD>(km::kMouseButtons, size - kMouseButtonOfs);
        for (DWORD i = 0; i < n; ++i) {
            if ((bytes[kMouseButtonOfs + i] & 0x80) && !(g_buttons_raw[i] & 0x80) && g_capture == Capture::Off) NoteAction(TargetOf(km::kMouseBase + static_cast<int>(i)));
        }
        memcpy(g_buttons_raw, bytes + kMouseButtonOfs, n);
        const bool hidden = g_capture != Capture::Off;
        StepCapture();
        uint8_t out[km::kMouseButtons] = {};
        if (hidden || Active()) {
            if (!hidden) g_map.Apply(g_keys_raw, g_buttons_raw, nullptr, out);
            memcpy(bytes + kMouseButtonOfs, out, n);
        }
    }
    return hr;
}

// Physical code of a buffered event, or -1 for axes and unknown objects.
int CodeOf(Kind kind, DWORD ofs) {
    if (kind == Kind::Keyboard) return ofs < 256 ? static_cast<int>(ofs) : -1;
    if (kind == Kind::Mouse && ofs >= kMouseButtonOfs && ofs < kMouseButtonOfs + km::kMouseButtons) {
        return km::kMouseBase + static_cast<int>(ofs - kMouseButtonOfs);
    }
    return -1;
}

DWORD OfsOf(int code) { return km::IsMouse(code) ? kMouseButtonOfs + (code - km::kMouseBase) : static_cast<DWORD>(code); }

void Store(BYTE* slot, DWORD stride, const Event& e) {
    DIDEVICEOBJECTDATA d{};
    d.dwOfs = e.ofs;
    d.dwData = e.data;
    d.dwTimeStamp = e.time;
    d.dwSequence = e.seq;
    d.uAppData = e.app;
    memcpy(slot, &d, std::min<DWORD>(stride, sizeof(d)));
}

Event Load(const BYTE* slot, DWORD stride) {
    DIDEVICEOBJECTDATA d{};
    memcpy(&d, slot, std::min<DWORD>(stride, sizeof(d)));
    return Event{d.dwOfs, d.dwData, d.dwTimeStamp, d.dwSequence, d.uAppData};
}

HRESULT STDMETHODCALLTYPE HookGetDeviceData(IDirectInputDevice8A* dev, DWORD stride, LPDIDEVICEOBJECTDATA out,
                                            LPDWORD inout, DWORD flags) {
    const DeviceVtable& vt = VtableOf(dev);
    Kind kind = KindOf(dev);
    if (kind == Kind::Other || !out || !inout || stride < 16) return vt.get_data(dev, stride, out, inout, flags);

    std::lock_guard<std::mutex> lock(g_mutex);
    auto base = reinterpret_cast<BYTE*>(out);
    const DWORD capacity = *inout;
    std::vector<Event>& mine = g_pending[kind == Kind::Mouse ? 1 : 0];
    DWORD n = 0;
    while (n < capacity && n < mine.size()) {
        Store(base + n * stride, stride, mine[n]);
        ++n;
    }
    if (!(flags & DIGDD_PEEK)) mine.erase(mine.begin(), mine.begin() + n);

    DWORD got = capacity - n;
    HRESULT hr = vt.get_data(dev, stride, reinterpret_cast<LPDIDEVICEOBJECTDATA>(base + n * stride), &got, flags);
    if (FAILED(hr)) {
        *inout = n;
        return n ? DI_OK : hr;
    }
    const DWORD first = n;  // n moves as events are kept
    for (DWORD i = 0; i < got; ++i) {
        Event e = Load(base + (first + i) * stride, stride);
        int src = CodeOf(kind, e.ofs);
        if (src >= 0) {
            uint8_t pressed = (e.data & 0x80) ? 0x80 : 0;
            if (pressed && IsAltF4(src)) continue;
            if (src < km::kMouseBase) g_keys_raw[src] = pressed;
            else g_buttons_raw[src - km::kMouseBase] = pressed;
            if (pressed) NotePress(src);
            const bool hidden = g_capture != Capture::Off;
            if (!(flags & DIGDD_PEEK)) StepCapture();
            if (hidden && pressed) continue;  // releases still go through, so no key sticks
            // A release goes where its press went, even if the map changed since.
            int t = pressed ? TargetOf(src) : g_held[src] >= 0 ? g_held[src] : TargetOf(src);
            if (!(flags & DIGDD_PEEK)) g_held[src] = static_cast<int16_t>(pressed ? t : -1);
            if (pressed) NoteAction(t);
            if (t == km::kNone) continue;  // key disabled
            e.ofs = OfsOf(t);
            bool other_device = km::IsMouse(t) != (kind == Kind::Mouse);
            if (other_device) {
                if (!(flags & DIGDD_PEEK)) g_pending[km::IsMouse(t) ? 1 : 0].push_back(e);
                continue;
            }
        }
        Store(base + n * stride, stride, e);
        ++n;
    }
    *inout = n;
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateDevice(IDirectInput8A* di, REFGUID guid, IDirectInputDevice8A** dev, LPUNKNOWN outer) {
    HRESULT hr = o_CreateDevice(di, guid, dev, outer);
    if (FAILED(hr) || !dev || !*dev) return hr;
    Kind kind = IsEqualGUID(guid, kSysKeyboard) ? Kind::Keyboard : IsEqualGUID(guid, kSysMouse) ? Kind::Mouse : Kind::Other;
    if (kind == Kind::Other) return hr;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_kinds[*dev] = kind;
    void** vtable = *reinterpret_cast<void***>(*dev);
    if (!g_vtables.count(vtable)) {
        DeviceVtable vt;
        vt.get_state = reinterpret_cast<GetDeviceState_t>(HookVtable(*dev, 9, reinterpret_cast<void*>(&HookGetDeviceState)));
        vt.get_data = reinterpret_cast<GetDeviceData_t>(HookVtable(*dev, 10, reinterpret_cast<void*>(&HookGetDeviceData)));
        g_vtables[vtable] = vt;
    }
    Log("input: %s device hooked", kind == Kind::Keyboard ? "keyboard" : "mouse");
    return hr;
}

}  // namespace

void LoadKeyMap(const std::wstring& ini) {
    g_map.Reset();
    std::vector<wchar_t> buf(32768);
    DWORD len = GetPrivateProfileSectionW(L"KeyMap", buf.data(), static_cast<DWORD>(buf.size()), ini.c_str());
    for (const wchar_t* p = buf.data(); p < buf.data() + len && *p; p += wcslen(p) + 1) {
        std::string line = Narrow(p);
        size_t eq = line.find('=');
        if (line.empty() || line[0] == ';' || eq == std::string::npos) continue;
        int from = km::Parse(line.substr(0, eq));
        int to = km::Parse(line.substr(eq + 1));
        if (from < 0 || to == -2) {
            Log("keymap: ignored \"%s\" (unknown key name)", line.c_str());
            continue;
        }
        g_map.Set(from, to);
        Log("keymap: %s -> %s", km::Name(from).c_str(), km::Name(to).c_str());
    }
}

km::Map CurrentKeyMap() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_map;
}

void UseKeyMap(const km::Map& map) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_map = map;
}

// Replaces the mappings in [KeyMap] and leaves its comments alone.
bool WriteKeyMap(const std::wstring& ini, const km::Map& map) {
    std::vector<wchar_t> buf(32768);
    DWORD len = GetPrivateProfileSectionW(L"KeyMap", buf.data(), static_cast<DWORD>(buf.size()), ini.c_str());
    bool ok = true;
    for (const wchar_t* p = buf.data(); p < buf.data() + len && *p; p += wcslen(p) + 1) {
        const wchar_t* eq = wcschr(p, L'=');
        if (*p == L';' || !eq) continue;
        ok = WritePrivateProfileStringW(L"KeyMap", std::wstring(p, eq).c_str(), nullptr, ini.c_str()) && ok;
    }
    for (int i = 0; i < km::kCodes; ++i) {
        if (map.target[i] == i) continue;
        ok = WritePrivateProfileStringW(L"KeyMap", Widen(km::Name(i).c_str()).c_str(),
                                        Widen(km::Name(map.target[i]).c_str()).c_str(), ini.c_str()) && ok;
    }
    return ok;
}

void BeginCapture() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_captured = km::kNone;
    g_capture = Capture::WaitRelease;
}

void CancelCapture() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_captured = km::kNone;
    if (g_capture != Capture::Off) g_capture = Capture::Drain;
}

bool CaptureDone(int* code) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_capture != Capture::Off) return false;
    *code = g_captured;
    return true;
}

void HookDirectInput(void* di) {
    if (!di) return;
    void* previous = HookVtable(di, 3, reinterpret_cast<void*>(&HookCreateDevice));
    if (previous != reinterpret_cast<void*>(&HookCreateDevice)) o_CreateDevice = reinterpret_cast<CreateDevice_t>(previous);
    Log("input: DirectInput hooked, %d key mappings", g_map.Count());
}

}  // namespace sfx
