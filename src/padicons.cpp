// Controller hot-plugging and button icons that follow the device in use.
//
// The game ships two sets of button pictures: SOLData.baf holds the keyboard
// ones and controller.baf the controller ones under the same names. It looks
// for a controller once, at start, and keeps that choice (and whether it reads
// a controller at all) for the whole session. Here the game always loads the
// keyboard set; the controller set is read from the player's controller.baf
// and bound in its place while a controller is in use.
#include "padicons.hpp"

#include <intrin.h>
#include <xinput.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>

#include "game.hpp"
#include "quicksave.hpp"

namespace sfx {
namespace {

// ------------------------------------------------------------- .baf archives
// Data blocks, then an index of 256 buckets (u32 count, then u32 offset, size,
// hash per entry), then a 12-byte header 0x80c bytes before the end.
class Archive {
public:
    explicit Archive(const std::wstring& path) {
        if (_wfopen_s(&file_, path.c_str(), L"rb") || !file_) return;
        uint32_t header[3];
        if (fseek(file_, -0x80C, SEEK_END)) return;
        const long end = ftell(file_);
        if (fread(header, 1, sizeof(header), file_) != sizeof(header) || memcmp(header, "baf", 3)) return;
        const uint32_t size = header[1];
        if (end < 0 || size > static_cast<uint32_t>(end) || size % 4) return;
        std::vector<uint32_t> index(size / 4);
        fseek(file_, end - static_cast<long>(size), SEEK_SET);
        if (fread(index.data(), 1, size, file_) != size) return;
        size_t at = 0;
        for (int bucket = 0; bucket < 256 && at < index.size(); ++bucket) {
            for (uint32_t n = index[at++]; n && at + 3 <= index.size(); --n, at += 3) entries[index[at + 2]] = {index[at], index[at + 1]};
        }
    }
    ~Archive() { if (file_) fclose(file_); }
    Archive(const Archive&) = delete;
    Archive& operator=(const Archive&) = delete;

    std::vector<BYTE> Read(uint32_t hash) const {
        auto it = entries.find(hash);
        if (it == entries.end() || it->second.size > 0x1000000) return {};
        std::vector<BYTE> data(it->second.size);
        fseek(file_, static_cast<long>(it->second.offset), SEEK_SET);
        if (fread(data.data(), 1, data.size(), file_) != data.size()) data.clear();
        return data;
    }

    struct Entry { uint32_t offset, size; };
    std::map<uint32_t, Entry> entries;

private:
    FILE* file_ = nullptr;
};

// A texture file is raw pixels; its last dword is an Xbox format word.
bool Decode(const std::vector<BYTE>& data, PadArt* art) {
    if (data.size() < 4) return false;
    uint32_t word;
    memcpy(&word, data.data() + data.size() - 4, 4);
    const UINT w = 1u << (word >> 20 & 15), h = 1u << (word >> 24 & 15);
    const uint32_t format = word >> 8 & 255;
    const size_t n = static_cast<size_t>(w) * h;
    art->width = w;
    art->height = h;
    if (format == 0x0B) {  // 8-bit with a BGRA palette after the pixels
        if (data.size() < n + 1024) return false;
        art->format = D3DFMT_A8R8G8B8;
        art->pixels.resize(n * 4);
        for (size_t i = 0; i < n; ++i) memcpy(&art->pixels[i * 4], &data[n + data[i] * 4u], 4);
        return true;
    }
    if ((format != 0x0C && format != 0x0F) || w < 4 || h < 4) return false;
    art->format = format == 0x0C ? D3DFMT_DXT1 : D3DFMT_DXT5;
    const size_t size = format == 0x0C ? n / 2 : n;
    if (data.size() < size) return false;
    art->pixels.assign(data.begin(), data.begin() + size);
    return true;
}

// The archives' hash of a file name (0x43a4a0).
uint32_t NameHash(const std::string& name) {
    uint32_t h = 0;
    for (size_t i = 0; i < name.size(); ++i) {
        const uint32_t c = static_cast<BYTE>(name[i] >= 'a' && name[i] <= 'z' ? name[i] - 32 : name[i]);
        h = i & 1 ? h * c : h + c;
    }
    return h;
}

// ------------------------------------------------------------- the controller
using GetState_t = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
using GetCapabilities_t = DWORD(WINAPI*)(DWORD, DWORD, XINPUT_CAPABILITIES*);
using SetState_t = DWORD(WINAPI*)(DWORD, XINPUT_VIBRATION*);
GetState_t o_GetState;
GetCapabilities_t o_GetCapabilities;
SetState_t o_SetState;

std::vector<PadArt> g_art;
std::atomic<bool> g_in_use{false};
int g_slot = -1;             // XInput slot of the controller, -1: none
ULONGLONG g_next_probe;
DWORD g_real_packet, g_packet;

bool Touched(const XINPUT_GAMEPAD& p) {
    auto moved = [](SHORT v) { return v > 12000 || v < -12000; };
    return p.wButtons || p.bLeftTrigger > 60 || p.bRightTrigger > 60 || moved(p.sThumbLX) || moved(p.sThumbLY) ||
           moved(p.sThumbRX) || moved(p.sThumbRY);
}

// Reads the first connected controller. Asking about an empty slot is slow,
// so without a controller this looks only every two seconds.
bool ReadPad(XINPUT_STATE* state) {
    if (g_slot >= 0) {
        if (o_GetState(static_cast<DWORD>(g_slot), state) == ERROR_SUCCESS) return true;
        Log("controller: slot %d disconnected", g_slot);
        g_slot = -1;
        g_in_use = false;
        ++g_packet;
    } else if (GetTickCount64() < g_next_probe) {
        return false;
    }
    g_next_probe = GetTickCount64() + 2000;
    for (DWORD slot = 0; slot < XUSER_MAX_COUNT; ++slot) {
        if (o_GetState(slot, state) != ERROR_SUCCESS) continue;
        Log("controller: connected in slot %lu", slot);
        g_slot = static_cast<int>(slot);
        g_in_use = true;
        ++g_packet;
        return true;
    }
    return false;
}

// Back with a shoulder button saves (RB) or loads (LB). Back alone opens the
// quit screen the moment it goes down, so it is passed on when released.
void StepCombo(XINPUT_GAMEPAD* pad) {
    static bool held, used;
    static int replay;  // reads for which Back still shows as pressed
    const bool back = (pad->wButtons & XINPUT_GAMEPAD_BACK) != 0;
    const WORD shoulders = pad->wButtons & (XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER);
    static bool masked;  // shoulder buttons of a combination, until let go
    if (back && !held) used = false;
    if (back && shoulders && !used) {
        used = masked = true;
        RequestQuick(shoulders & XINPUT_GAMEPAD_RIGHT_SHOULDER ? Quick::Save : Quick::Load);
    }
    if (!back && held && !used) replay = 3;
    if (back != held) ++g_packet;
    held = back;
    if (!shoulders) masked = false;
    if (back || masked) pad->wButtons &= ~(XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER);
    pad->wButtons &= ~XINPUT_GAMEPAD_BACK;
    if (replay > 0) {
        pad->wButtons |= XINPUT_GAMEPAD_BACK;
        if (!--replay) ++g_packet;
    }
}

// ------------------------------------------------------------- button mapping
padmap::Map g_map;
padmap::Mapper g_mapper;
enum class Capture { Off, WaitRelease, WaitPress, Drain };
Capture g_capture = Capture::Off;
int g_captured = padmap::kNone;

void StepCapture(uint32_t pressed) {
    if (g_capture == Capture::WaitPress) {
        if (!pressed) return;
        for (int i = 0; i < padmap::kButtons; ++i) {
            if (pressed >> i & 1) g_captured = i;
        }
        g_capture = Capture::Drain;
    } else if (!pressed) {
        g_capture = g_capture == Capture::WaitRelease ? Capture::WaitPress : Capture::Off;
    }
}

void MapButtons(XINPUT_GAMEPAD* pad) {
    const uint32_t pressed = padmap::Pressed(pad->wButtons, pad->bLeftTrigger, pad->bRightTrigger);
    static uint32_t last;
    const bool hidden = g_capture != Capture::Off;
    if (hidden) StepCapture(pressed);
    const uint32_t mapped = g_mapper.Step(pressed, g_map, !g_map.Empty() && PlayerInControl());
    const uint32_t shown = hidden ? 0 : mapped;
    if (shown != last) ++g_packet;
    last = shown;
    if (!g_map.Empty()) {  // no half pressed trigger under another function
        if (g_map.target[padmap::kLT] != padmap::kLT && pad->bLeftTrigger <= padmap::kTriggerThreshold) pad->bLeftTrigger = 0;
        if (g_map.target[padmap::kRT] != padmap::kRT && pad->bRightTrigger <= padmap::kTriggerThreshold) pad->bRightTrigger = 0;
    }
    if (shown == pressed) return;  // the triggers keep their travel
    pad->wButtons = 0;
    for (int i = 0; i < padmap::kButtons; ++i) {
        if (shown >> i & 1) pad->wButtons |= padmap::kBits[i];
    }
    pad->bLeftTrigger = shown >> padmap::kLT & 1 ? 255 : 0;
    pad->bRightTrigger = shown >> padmap::kRT & 1 ? 255 : 0;
}

// The game drops its controller device for good when the first read fails, so
// a missing controller reads as one nobody touches.
DWORD WINAPI My_XInputGetState(DWORD, XINPUT_STATE* state) {
    const bool choosing_icons = reinterpret_cast<uintptr_t>(_ReturnAddress()) == GameAddr(game::kPadIconCheck);
    XINPUT_STATE now{};
    if (ReadPad(&now)) {
        if (now.dwPacketNumber != g_real_packet) {
            g_real_packet = now.dwPacketNumber;
            ++g_packet;
        }
        if (Touched(now.Gamepad)) g_in_use = true;
    } else {
        now = {};
    }
    if (!choosing_icons) {
        MapButtons(&now.Gamepad);
        StepCombo(&now.Gamepad);
    }
    now.dwPacketNumber = g_packet;
    if (state) *state = now;
    // "Not connected" makes the game load the keyboard icons.
    if (choosing_icons) return g_art.empty() && g_slot >= 0 ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
    return ERROR_SUCCESS;
}

DWORD WINAPI My_XInputGetCapabilities(DWORD, DWORD flags, XINPUT_CAPABILITIES* caps) {
    if (g_slot >= 0) return o_GetCapabilities(static_cast<DWORD>(g_slot), flags, caps);
    if (caps) *caps = {};
    return ERROR_DEVICE_NOT_CONNECTED;
}

DWORD WINAPI My_XInputSetState(DWORD, XINPUT_VIBRATION* vibration) {
    return g_slot >= 0 ? o_SetState(static_cast<DWORD>(g_slot), vibration) : ERROR_DEVICE_NOT_CONNECTED;
}

// ------------------------------------------------------------------ textures
// The game's texture records, kept in 32 hash chains (walked in 0x5d84e0).
struct Texture {
    union {
        uint32_t hash;
        const char* name;  // without extension, when kByName is set
    };
    IDirect3DBaseTexture9* d3d;
    BYTE unused1[0x18];
    uint32_t flags;
    BYTE unused2[0x0C];
    Texture* next;
};
static_assert(offsetof(Texture, flags) == 0x20 && offsetof(Texture, next) == 0x30, "Texture must match the game's record");
constexpr uint32_t kByName = 0x200;
constexpr int kChains = 32;

using SetTexture_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD, IDirect3DBaseTexture9*);
SetTexture_t o_SetTexture;
struct Swap {
    IDirect3DBaseTexture9* keyboard;
    size_t art;
};
std::vector<Swap> g_swaps;                       // icon textures alive this frame
std::vector<IDirect3DTexture9*> g_pad_textures;  // per g_art entry, made on first use
size_t g_most_swaps;

IDirect3DTexture9* CreatePadTexture(IDirect3DDevice9* dev, const PadArt& art) {
    IDirect3DTexture9* texture = nullptr;
    if (FAILED(dev->CreateTexture(art.width, art.height, 1, 0, art.format, D3DPOOL_MANAGED, &texture, nullptr))) return nullptr;
    D3DLOCKED_RECT rect{};
    if (FAILED(texture->LockRect(0, &rect, nullptr, 0))) {
        texture->Release();
        return nullptr;
    }
    const bool blocks = art.format != D3DFMT_A8R8G8B8;
    const UINT rows = blocks ? art.height / 4 : art.height;
    const size_t line = art.pixels.size() / rows;
    for (UINT y = 0; y < rows; ++y) memcpy(static_cast<BYTE*>(rect.pBits) + y * rect.Pitch, &art.pixels[y * line], line);
    texture->UnlockRect(0);
    return texture;
}

HRESULT STDMETHODCALLTYPE My_SetTexture(IDirect3DDevice9* dev, DWORD stage, IDirect3DBaseTexture9* texture) {
    if (texture && g_in_use) {
        for (const Swap& s : g_swaps) {
            if (s.keyboard != texture) continue;
            IDirect3DTexture9*& pad = g_pad_textures[s.art];
            if (!pad) pad = CreatePadTexture(dev, g_art[s.art]);
            if (pad) texture = pad;
            break;
        }
    }
    return o_SetTexture(dev, stage, texture);
}

// The bar at the bottom of the quit screen has the Enter and Esc keys painted
// into it, and controller.baf has no version of it. Make one: take the keys
// out and put the A and B pictures in their place.
bool MakeQuitBar(const Archive& keyboard, const std::vector<PadArt>& arts, PadArt* bar) {
    bar->hash = NameHash("SUI_PAUSE_INFOBAR.SQX");
    if (!Decode(keyboard.Read(bar->hash), bar) || bar->format != D3DFMT_A8R8G8B8 || bar->width != 512 || bar->height != 64) return false;
    auto pixel = [](std::vector<BYTE>& pixels, UINT width, int x, int y) { return &pixels[(static_cast<size_t>(y) * width + x) * 4]; };
    for (int y = 26; y < 58; ++y) {
        // Enter covers the round left end of the slot; the right end mirrors it.
        for (int x = 11; x < 40; ++x) memcpy(pixel(bar->pixels, 512, x, y), pixel(bar->pixels, 512, 510 - x, y), 4);
        for (int x = 420; x < 450; ++x) memcpy(pixel(bar->pixels, 512, x, y), pixel(bar->pixels, 512, 460, y), 4);
    }
    const struct { const char* name; int x; } buttons[] = {{"SUI_BUTTON_A.SQX", 8}, {"SUI_BUTTON_B.SQX", 418}};
    for (const auto& b : buttons) {
        const uint32_t hash = NameHash(b.name);
        auto icon = std::find_if(arts.begin(), arts.end(), [&](const PadArt& a) { return a.hash == hash; });
        if (icon == arts.end() || icon->format != D3DFMT_A8R8G8B8 || icon->width != 32 || icon->height != 32) return false;
        for (int y = 0; y < 32; ++y) {
            for (int x = 0; x < 32; ++x) {
                const BYTE* over = &icon->pixels[(y * 32 + x) * 4];
                BYTE* under = pixel(bar->pixels, 512, b.x + x, 25 + y);
                const int a = over[3], rest = under[3] * (255 - a) / 255, total = a + rest;
                if (!a) continue;
                for (int c = 0; c < 3; ++c) under[c] = static_cast<BYTE>((over[c] * a + under[c] * rest) / total);
                under[3] = static_cast<BYTE>(total);
            }
        }
    }
    return true;
}

}  // namespace

std::vector<PadArt> LoadPadArt(const std::wstring& game_dir) {
    const Archive pad(game_dir + L"controller.baf"), keyboard(game_dir + L"SOLData.baf");
    std::vector<PadArt> arts;
    for (const auto& entry : pad.entries) {
        const std::vector<BYTE> data = pad.Read(entry.first);
        if (data.empty() || !keyboard.entries.count(entry.first) || data == keyboard.Read(entry.first)) continue;
        PadArt art;
        art.hash = entry.first;
        if (Decode(data, &art)) arts.push_back(std::move(art));
    }
    PadArt bar;
    if (MakeQuitBar(keyboard, arts, &bar)) arts.push_back(std::move(bar));
    std::sort(arts.begin(), arts.end(), [](const PadArt& a, const PadArt& b) { return a.hash < b.hash; });
    return arts;
}

padmap::Map CurrentPadMap() { return g_map; }
void UsePadMap(const padmap::Map& map) { g_map = map; }

void LoadPadMap(const std::wstring& ini) {
    g_map.Reset();
    for (int i = 0; i < padmap::kButtons; ++i) {
        wchar_t value[32];
        GetPrivateProfileStringW(L"PadMap", Widen(padmap::kNames[i]).c_str(), L"", value, 32, ini.c_str());
        if (!*value) continue;
        const int to = padmap::Parse(Narrow(value));
        if (to == -2) {
            Log("controller: unknown button \"%s\" for %s", Narrow(value).c_str(), padmap::kNames[i]);
            continue;
        }
        g_map.target[i] = static_cast<int8_t>(to);
        Log("controller: %s -> %s", padmap::kNames[i], padmap::Name(to).c_str());
    }
}

bool WritePadMap(const std::wstring& ini, const padmap::Map& map) {
    bool ok = true;
    for (int i = 0; i < padmap::kButtons; ++i) {
        const std::wstring key = Widen(padmap::kNames[i]);
        const std::wstring value = Widen(padmap::Name(map.target[i]).c_str());
        wchar_t old[32];
        GetPrivateProfileStringW(L"PadMap", key.c_str(), L"", old, 32, ini.c_str());
        if (map.target[i] == i && !*old) continue;
        ok = WritePrivateProfileStringW(L"PadMap", key.c_str(), map.target[i] == i ? nullptr : value.c_str(), ini.c_str()) && ok;
    }
    return ok;
}

void BeginPadCapture() {
    g_captured = padmap::kNone;
    g_capture = Capture::WaitRelease;
}
void CancelPadCapture() {
    g_captured = padmap::kNone;
    if (g_capture != Capture::Off) g_capture = Capture::Drain;
}
bool PadCaptureDone(int* button) {
    if (g_capture != Capture::Off) return false;
    *button = g_captured;
    return true;
}

void InstallPad(HMODULE game) {
    LoadPadMap(IniPath());
    if (!CheckPadCode()) return;
    g_art = LoadPadArt(g_game_dir);
    g_pad_textures.resize(g_art.size());
    o_GetState = reinterpret_cast<GetState_t>(HookImport(game, "XINPUT1_2.dll", "XInputGetState", reinterpret_cast<void*>(&My_XInputGetState)));
    o_GetCapabilities = reinterpret_cast<GetCapabilities_t>(HookImport(game, "XINPUT1_2.dll", "XInputGetCapabilities", reinterpret_cast<void*>(&My_XInputGetCapabilities)));
    o_SetState = reinterpret_cast<SetState_t>(HookImport(game, "XINPUT1_2.dll", "XInputSetState", reinterpret_cast<void*>(&My_XInputSetState)));
    Log("controller: hooked, %u icons", static_cast<unsigned>(g_art.size()));
}

bool PadInUse() { return g_in_use; }
void NoteKeyboardInput() { g_in_use = false; }

void UpdatePadIcons(IDirect3DDevice9* dev) {
    if (g_art.empty()) return;
    if (!o_SetTexture) o_SetTexture = reinterpret_cast<SetTexture_t>(HookVtable(dev, 65, reinterpret_cast<void*>(&My_SetTexture)));
    auto lock = reinterpret_cast<CRITICAL_SECTION*>(GameAddr(game::kTextureLock));
    auto chains = reinterpret_cast<Texture**>(GameAddr(game::kTextureChains));
    g_swaps.clear();
    EnterCriticalSection(lock);
    for (int i = 0; i < kChains; ++i) {
        for (const Texture* t = chains[i]; t; t = t->next) {
            if (!t->d3d) continue;
            uint32_t hash = t->hash;
            if (t->flags & kByName) {
                if (!t->name || _strnicmp(t->name, "SUI_", 4)) continue;
                hash = NameHash(std::string(t->name) + ".SQX");
            }
            auto it = std::lower_bound(g_art.begin(), g_art.end(), hash, [](const PadArt& a, uint32_t h) { return a.hash < h; });
            if (it != g_art.end() && it->hash == hash) g_swaps.push_back({t->d3d, static_cast<size_t>(it - g_art.begin())});
        }
    }
    LeaveCriticalSection(lock);
    if (g_swaps.size() > g_most_swaps) {
        g_most_swaps = g_swaps.size();
        Log("controller: %u icon textures found", static_cast<unsigned>(g_most_swaps));
    }
}

}  // namespace sfx
