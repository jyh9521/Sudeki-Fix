// Subtitle files in SubRip format, free of Windows types so the offline tests
// can exercise it. Text is UTF-8, with or without a byte order mark.
#pragma once
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace sfx {

struct Subtitle {
    int from, to;      // milliseconds
    std::string text;  // lines separated by \n
    std::string id;    // the line above the times, usually a number
};

// "00:01:02,345" at the start of the text.
inline bool ParseSrtTime(const char* text, int* ms) {
    int h, m, s, f, n = 0;
    if (sscanf_s(text, " %d:%d:%d%*[,.]%n", &h, &m, &s, &n) != 3 || !n || sscanf_s(text + n, "%3d", &f) != 1) return false;
    *ms = ((h * 60 + m) * 60 + s) * 1000 + f;
    return true;
}

// Entries that cannot be read are left out. They come back in order of time.
inline std::vector<Subtitle> ParseSrt(const std::string& file) {
    std::vector<std::string> lines;
    size_t at = file.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    while (at < file.size()) {
        size_t end = file.find('\n', at);
        if (end == std::string::npos) end = file.size();
        std::string line = file.substr(at, end - at);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
        lines.push_back(line);
        at = end + 1;
    }
    std::vector<Subtitle> out;
    for (size_t i = 0; i < lines.size(); ++i) {
        const size_t arrow = lines[i].find("-->");
        Subtitle s;
        if (arrow == std::string::npos || !ParseSrtTime(lines[i].c_str(), &s.from) || !ParseSrtTime(lines[i].c_str() + arrow + 3, &s.to) || s.to <= s.from) continue;
        if (i) s.id = lines[i - 1];
        while (i + 1 < lines.size() && !lines[i + 1].empty()) s.text += (s.text.empty() ? "" : "\n") + lines[++i];
        if (!s.text.empty()) out.push_back(s);
    }
    std::stable_sort(out.begin(), out.end(), [](const Subtitle& a, const Subtitle& b) { return a.from < b.from; });
    return out;
}

// What to show at a time; entries that overlap are stacked.
inline std::string SubtitleAt(const std::vector<Subtitle>& list, int ms) {
    std::string text;
    for (const Subtitle& s : list) {
        if (ms >= s.from && ms < s.to) text += (text.empty() ? "" : "\n") + s.text;
    }
    return text;
}

}  // namespace sfx
