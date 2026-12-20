// Subtitles for movies and voices. The game plays movies\<name>.bik with the
// Bink library; the subtitles are read from <name>.srt when a movie is opened
// and follow its frame counter, so they stay in step whatever the speed.
//
// Voices are cues of a sound bank, which the game looks up by name and then
// plays. voices.srt has the ones the game shows no text for, with the name of
// the cue where other files have a number; times count from its start.
//
// Files are looked up in the subtitles folder of each mod, the last mod
// first, and then in SudekiFix\subtitles, which has the English ones.
#include "subtitles.hpp"

#include <algorithm>
#include <map>

#include "game.hpp"
#include "screentext.hpp"
#include "srt.hpp"

namespace sfx {
namespace {

// Start of Bink's public movie record.
struct Movie {
    uint32_t width, height, frames;
    uint32_t frame;  // the current one, from 1
    uint32_t last_frame;
    uint32_t rate, rate_div;  // frames per second as a fraction
};

using BinkOpen_t = Movie*(__stdcall*)(const char*, uint32_t);
using BinkClose_t = void(__stdcall*)(Movie*);
BinkOpen_t o_BinkOpen;
BinkClose_t o_BinkClose;

Movie* g_movie;
std::vector<Subtitle> g_lines;
ScreenText g_text;

std::string ReadAll(const std::wstring& path) {
    std::string data;
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb")) return data;
    char buf[4096];
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) data.append(buf, n);
    fclose(f);
    return data;
}

std::wstring FromUtf8(const std::string& s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
    return w;
}

// The folders subtitles are looked up in; later ones win.
std::vector<std::wstring> Dirs() {
    std::vector<std::wstring> dirs = {g_fix_dir};
    if (g_cfg.mods) {
        for (const std::wstring& dir : ModDirs()) dirs.push_back(dir);
    }
    return dirs;
}

std::vector<Subtitle> Find(const std::string& name) {
    const std::vector<std::wstring> dirs = Dirs();
    for (auto dir = dirs.rbegin(); dir != dirs.rend(); ++dir) {
        const std::wstring path = *dir + L"subtitles\\" + Widen(name.c_str()) + L".srt";
        std::vector<Subtitle> lines = ParseSrt(ReadAll(path));
        if (lines.empty()) continue;
        Log("subtitles: %s, %u lines", Narrow(path).c_str(), static_cast<unsigned>(lines.size()));
        return lines;
    }
    Log("subtitles: none for %s", name.c_str());
    return {};
}

// The movies on the way to the title. The game goes on when one does not
// open, as it does for the publisher's logo, which this version lacks.
bool SkipMovie(const std::wstring& name) {
    static bool started;
    if (!g_cfg.skip_intro || started) return false;
    for (const wchar_t* logo : {L"climaxlogo", L"publisher", L"twimtbp"}) {
        if (name == logo) return true;
    }
    started = true;  // later on, the opening movie plays
    return name == L"fma01_poem";
}

Movie* __stdcall My_BinkOpen(const char* path, uint32_t flags) {
    std::string name = path ? path : "";
    name = name.substr(name.find_last_of("\\/") + 1);
    if (path && SkipMovie(Lower(Widen(name.substr(0, name.find_last_of('.')).c_str())))) {
        Log("intro: %s skipped", name.c_str());
        return nullptr;
    }
    Movie* movie = o_BinkOpen(path, flags);
    if (!movie || !path) return movie;
    g_movie = movie;
    g_lines = Find(name.substr(0, name.find_last_of('.')));
    return movie;
}

void __stdcall My_BinkClose(Movie* movie) {
    if (movie == g_movie) {
        g_movie = nullptr;
        g_lines.clear();
    }
    o_BinkClose(movie);
}

// IXACTSoundBank of the sound library linked into the game.
struct PlayParams {
    uint32_t flags, cue;
};
using FindCue_t = HRESULT(__stdcall*)(void* bank, const char* name, uint32_t* cue);
using PlayCue_t = HRESULT(__stdcall*)(void* bank, const PlayParams* params, void** playing);
using StopCue_t = HRESULT(__stdcall*)(void* bank, uint32_t cue, uint32_t flags, void* playing);
FindCue_t o_FindCue;
PlayCue_t o_PlayCue;
StopCue_t o_StopCue;

using Voices = std::map<std::string, std::vector<Subtitle>>;
Voices g_voices;
bool g_voices_read;

struct Voice {
    const std::vector<Subtitle>* lines = nullptr;
    void* playing = nullptr;
    ULONGLONG start = 0;
};
Voice g_voice;  // the last one that has subtitles

// The cue looked up last.
void* g_found_bank;
uint32_t g_found_cue;
const std::vector<Subtitle>* g_found_lines;

// A cue in a mod's file replaces all of its English lines.
void ReadVoices() {
    g_voices_read = true;
    for (const std::wstring& dir : Dirs()) {
        Voices voices;
        for (Subtitle& line : ParseSrt(ReadAll(dir + L"subtitles\\voices.srt"))) voices[line.id].push_back(std::move(line));
        if (!voices.empty()) Log("subtitles: %s, %u voices", Narrow(dir).c_str(), static_cast<unsigned>(voices.size()));
        for (auto& v : voices) g_voices[v.first] = std::move(v.second);
    }
}

HRESULT __stdcall My_FindCue(void* bank, const char* name, uint32_t* cue) {
    const HRESULT hr = o_FindCue(bank, name, cue);
    g_found_lines = nullptr;
    if (hr != S_OK || !name || !cue) return hr;
    if (!g_voices_read) ReadVoices();
    const auto voice = g_voices.find(name);
    if (voice != g_voices.end()) {
        g_found_bank = bank;
        g_found_cue = *cue;
        g_found_lines = &voice->second;
    }
    return hr;
}

HRESULT __stdcall My_PlayCue(void* bank, const PlayParams* params, void** playing) {
    const HRESULT hr = o_PlayCue(bank, params, playing);
    if (hr == S_OK && g_found_lines && params && params->cue == g_found_cue && bank == g_found_bank) {
        g_voice.lines = g_found_lines;
        g_voice.playing = playing ? *playing : nullptr;
        g_voice.start = GetTickCount64();
    }
    g_found_lines = nullptr;
    return hr;
}

HRESULT __stdcall My_StopCue(void* bank, uint32_t cue, uint32_t flags, void* playing) {
    if (playing && playing == g_voice.playing) g_voice = {};
    return o_StopCue(bank, cue, flags, playing);
}

}  // namespace

void DrawSubtitles(IDirect3DDevice9* dev) {
    std::string text;
    if (!g_movie && g_voice.lines && g_cfg.subtitles > 0) {
        const int at = static_cast<int>(std::min<ULONGLONG>(GetTickCount64() - g_voice.start, 600000));
        text = SubtitleAt(*g_voice.lines, at);
        if (at >= g_voice.lines->back().to) g_voice = {};
    }
    if (g_movie && g_cfg.subtitles > 0 && g_movie->rate && g_movie->frame) {
        text = SubtitleAt(g_lines, static_cast<int>(1000ull * (g_movie->frame - 1) * g_movie->rate_div / g_movie->rate));
    }
    constexpr float kSizes[] = {1.0f / 32, 1.0f / 25, 1.0f / 20};
    ScreenText::Style style;
    style.size = kSizes[std::clamp(g_cfg.subtitles, 1, 3) - 1];
    style.bottom = 0.94f;
    g_text.Draw(dev, FromUtf8(text), style);
}

void InstallSubtitles(HMODULE game) {
    o_BinkOpen = reinterpret_cast<BinkOpen_t>(HookImport(game, "binkw32.dll", "_BinkOpen@8", reinterpret_cast<void*>(&My_BinkOpen)));
    o_BinkClose = reinterpret_cast<BinkClose_t>(HookImport(game, "binkw32.dll", "_BinkClose@4", reinterpret_cast<void*>(&My_BinkClose)));
    Log("subtitles: %s", o_BinkOpen && o_BinkClose ? "ready" : "movie player not found");
    if (!CheckVoiceCode()) return;
    void* table = reinterpret_cast<void*>(GameAddr(game::kSoundBankTable));
    o_FindCue = reinterpret_cast<FindCue_t>(HookVtable(&table, 1, reinterpret_cast<void*>(&My_FindCue)));
    o_PlayCue = reinterpret_cast<PlayCue_t>(HookVtable(&table, 5, reinterpret_cast<void*>(&My_PlayCue)));
    o_StopCue = reinterpret_cast<StopCue_t>(HookVtable(&table, 6, reinterpret_cast<void*>(&My_StopCue)));
}

}  // namespace sfx
