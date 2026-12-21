// Sudeki .baf archives (reader in SUDEKI.exe at 0x5bde70).
//
// * Entry data, each block starting on a 0x800 boundary, zero padded.
// * Index: 256 buckets in order, each "u32 count" followed by count records
//   (u32 offset, u32 size, u32 hash). The bucket is hash & 0xff; records in a
//   bucket are sorted by hash (the game searches them by halves).
// * Header at file size - 0x80c: 'baf' + u8 version, u32 index size,
//   u32 entry count; the index ends right before it. Three u32 follow
//   (aligned end, a flag, another value) and filler bytes up to the end; the
//   game does not read them, they are kept as they were.
//
// Plain C++ without Windows calls, so the offline tests use it as it is.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace sfx {
namespace baf {

constexpr uint32_t kAlign = 0x800;
constexpr uint32_t kTail = 0x80c;  // header to the end of the file

inline uint32_t AlignUp(uint64_t v) { return static_cast<uint32_t>((v + kAlign - 1) / kAlign * kAlign); }

// Hash of an entry name (0x43a4a0): over the upper-case name, add the odd
// letters and multiply by the even ones (counting from 1).
inline uint32_t NameHash(const std::string& name) {
    uint32_t h = 0;
    for (size_t i = 0; i < name.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(name[i]);
        if (c >= 'a' && c <= 'z') c = static_cast<unsigned char>(c - 'a' + 'A');
        h = (i & 1) ? h * c : h + c;
    }
    return h;
}

// File name of an override: "#80b93434" or "#80b93434.dat" is the hash
// itself, any other name is hashed. Names outside ASCII cannot be hashed.
inline bool EntryHash(const std::wstring& file, uint32_t* hash) {
    if (!file.empty() && file[0] == L'#') {
        uint32_t h = 0;
        size_t i = 1;
        for (; i < file.size() && i <= 8; ++i) {
            const wchar_t c = file[i];
            const int d = c >= L'0' && c <= L'9' ? c - L'0' : c >= L'a' && c <= L'f' ? c - L'a' + 10 : c >= L'A' && c <= L'F' ? c - L'A' + 10 : -1;
            if (d < 0) break;
            h = h << 4 | static_cast<uint32_t>(d);
        }
        if (i == 9 && (i == file.size() || file[i] == L'.')) {
            *hash = h;
            return true;
        }
        return false;
    }
    std::string name;
    for (wchar_t c : file) {
        if (c < 0x20 || c > 0x7e) return false;
        name += static_cast<char>(c);
    }
    *hash = NameHash(name);
    return !name.empty();
}

struct Record {
    uint32_t offset, size, hash;
};

struct Archive {
    uint8_t version = 4;
    uint32_t flag = 1, check = 0;
    uint8_t filler = 0x69;
    std::vector<Record> records;  // in data order
    uint32_t index_start = 0;     // file offset of the index
};

inline uint32_t Get32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24; }
inline void Put32(std::vector<uint8_t>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

// Reads the header: `tail` holds the last kTail bytes of a file of `size`
// bytes. Gives where the index starts and how long it is.
inline bool ReadHeader(const uint8_t* tail, uint64_t size, Archive* a, uint32_t* index_size, uint32_t* count) {
    if (size < kTail || size > 0xFFFFFFFFull || memcmp(tail, "baf", 3) != 0) return false;
    a->version = tail[3];
    *index_size = Get32(tail + 4);
    *count = Get32(tail + 8);
    a->flag = Get32(tail + 16);
    a->check = Get32(tail + 20);
    a->filler = tail[kTail - 1];
    if (*index_size > size - kTail) return false;
    a->index_start = static_cast<uint32_t>(size - kTail - *index_size);
    return true;
}

// Reads the index (index_size bytes); records end up in data order.
inline bool ReadIndex(const uint8_t* index, uint32_t index_size, uint32_t count, Archive* a) {
    a->records.clear();
    uint32_t o = 0;
    for (int bucket = 0; bucket < 256; ++bucket) {
        if (o + 4 > index_size) return false;
        const uint32_t n = Get32(index + o);
        o += 4;
        if (n > (index_size - o) / 12) return false;
        for (uint32_t i = 0; i < n; ++i, o += 12) {
            const Record r{Get32(index + o), Get32(index + o + 4), Get32(index + o + 8)};
            if ((r.hash & 0xff) != static_cast<uint32_t>(bucket) || static_cast<uint64_t>(r.offset) + r.size > a->index_start) return false;
            a->records.push_back(r);
        }
    }
    if (o != index_size || a->records.size() != count) return false;
    std::stable_sort(a->records.begin(), a->records.end(), [](const Record& x, const Record& y) { return x.offset < y.offset; });
    return true;
}

inline bool Parse(const std::vector<uint8_t>& file, Archive* a) {
    uint32_t isz, count;
    if (file.size() < kTail || !ReadHeader(file.data() + file.size() - kTail, file.size(), a, &isz, &count)) return false;
    return ReadIndex(file.data() + a->index_start, isz, count, a);
}

// Everything from the end of the data (aligned) to the end of the file, as
// the original packer writes it: one spare block, the index, the header.
inline std::vector<uint8_t> BuildTail(const Archive& a, const std::vector<Record>& records, uint32_t data_end) {
    std::vector<std::vector<Record>> buckets(256);
    for (const Record& r : records) buckets[r.hash & 0xff].push_back(r);
    std::vector<uint8_t> index;
    for (auto& b : buckets) {
        std::stable_sort(b.begin(), b.end(), [](const Record& x, const Record& y) { return x.hash < y.hash; });
        Put32(index, static_cast<uint32_t>(b.size()));
        for (const Record& r : b) {
            Put32(index, r.offset);
            Put32(index, r.size);
            Put32(index, r.hash);
        }
    }
    uint64_t end = static_cast<uint64_t>(data_end) + index.size() + 12;
    end = AlignUp(end) + kAlign;
    std::vector<uint8_t> out(static_cast<size_t>(end - 12 - index.size() - data_end), 0);
    out.insert(out.end(), index.begin(), index.end());
    out.push_back('b');
    out.push_back('a');
    out.push_back('f');
    out.push_back(a.version);
    Put32(out, static_cast<uint32_t>(index.size()));
    Put32(out, static_cast<uint32_t>(records.size()));
    Put32(out, static_cast<uint32_t>(end));
    Put32(out, a.flag);
    Put32(out, a.check);
    out.resize(static_cast<size_t>(end + kAlign - data_end), a.filler);
    return out;
}

struct Entry {
    uint32_t hash;
    std::vector<uint8_t> data;
};

// A whole archive from its entries, in the given order.
inline std::vector<uint8_t> Build(const Archive& meta, const std::vector<Entry>& entries) {
    std::vector<uint8_t> out;
    std::vector<Record> records;
    for (const Entry& e : entries) {
        records.push_back({static_cast<uint32_t>(out.size()), static_cast<uint32_t>(e.data.size()), e.hash});
        out.insert(out.end(), e.data.begin(), e.data.end());
        out.resize(AlignUp(out.size()), 0);
    }
    const std::vector<uint8_t> tail = BuildTail(meta, records, static_cast<uint32_t>(out.size()));
    out.insert(out.end(), tail.begin(), tail.end());
    return out;
}

// Puts entries into an existing archive without moving the others: the new
// data goes after the last entry, followed by a new index. `start` is where
// `out` replaces the rest of the original file. An entry with a hash the
// archive already has replaces it; a new hash adds an entry.
inline bool Overlay(Archive* a, const std::vector<const Entry*>& entries, uint32_t* start, std::vector<uint8_t>* out) {
    uint64_t end = 0;
    for (const Record& r : a->records) end = std::max<uint64_t>(end, static_cast<uint64_t>(r.offset) + r.size);
    *start = AlignUp(end);
    out->clear();
    for (const Entry* e : entries) {
        const uint64_t at = static_cast<uint64_t>(*start) + out->size();
        if (at + e->data.size() + 2 * kAlign + 12ull * (a->records.size() + 1) + 1024 > 0xFFFFFFFFull) return false;
        const Record r{static_cast<uint32_t>(at), static_cast<uint32_t>(e->data.size()), e->hash};
        auto it = std::find_if(a->records.begin(), a->records.end(), [&](const Record& x) { return x.hash == e->hash; });
        if (it != a->records.end()) *it = r;
        else a->records.push_back(r);
        out->insert(out->end(), e->data.begin(), e->data.end());
        out->resize(AlignUp(out->size()), 0);
    }
    const std::vector<uint8_t> tail = BuildTail(*a, a->records, static_cast<uint32_t>(*start + out->size()));
    out->insert(out->end(), tail.begin(), tail.end());
    return true;
}

}  // namespace baf
}  // namespace sfx
