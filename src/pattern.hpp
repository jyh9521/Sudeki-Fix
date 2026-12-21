// Byte patterns such as "8B 0D ?? ?? ?? ?? 85 C9" for the plugin API.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace sfx {

struct Pattern {
    std::vector<uint8_t> bytes;
    std::vector<bool> any;  // true: matches every byte
};

// Hex bytes separated by spaces; "?" or "??" matches any byte. False on
// anything else, and on a pattern without a single fixed byte.
inline bool ParsePattern(const char* text, Pattern* p) {
    p->bytes.clear();
    p->any.clear();
    if (!text) return false;
    bool fixed = false;
    for (const char* s = text; *s;) {
        if (*s == ' ' || *s == '\t' || *s == ',') {
            ++s;
            continue;
        }
        if (*s == '?') {
            ++s;
            if (*s == '?') ++s;
            p->bytes.push_back(0);
            p->any.push_back(true);
            continue;
        }
        auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
        const int hi = digit(s[0]);
        const int lo = hi < 0 ? -1 : digit(s[1]);
        if (lo < 0) return false;
        p->bytes.push_back(static_cast<uint8_t>(hi << 4 | lo));
        p->any.push_back(false);
        fixed = true;
        s += 2;
    }
    return fixed;
}

// First match in [begin, end), or nullptr.
inline const uint8_t* FindPattern(const Pattern& p, const uint8_t* begin, const uint8_t* end) {
    const size_t n = p.bytes.size();
    if (!n || end < begin || static_cast<size_t>(end - begin) < n) return nullptr;
    for (const uint8_t* at = begin; at + n <= end; ++at) {
        size_t i = 0;
        while (i < n && (p.any[i] || at[i] == p.bytes[i])) ++i;
        if (i == n) return at;
    }
    return nullptr;
}

}  // namespace sfx
