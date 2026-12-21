// Offline checks of the archive code (src/baf.hpp) and of byte patterns
// (src/pattern.hpp).
//   baf_test.exe [<game folder>]
// With the game folder, the original Fonts.baf and controller.baf are rebuilt
// from their entries and must come out byte for byte the same; entries are
// put into Fonts.baf the way the mod loader does; SOLData.baf's index is read.
#define _CRT_SECURE_NO_WARNINGS
#include <cstdio>
#include <string>

#include "../src/baf.hpp"
#include "../src/pattern.hpp"

using namespace sfx;

static int g_checks, g_failed;
#define CHECK(x)                                                   \
    do {                                                           \
        ++g_checks;                                                \
        if (!(x)) {                                                \
            ++g_failed;                                            \
            printf("FAIL line %d: %s\n", __LINE__, #x);            \
        }                                                          \
    } while (0)

static bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>* out) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    _fseeki64(f, 0, SEEK_END);
    const long long size = _ftelli64(f);
    _fseeki64(f, 0, SEEK_SET);
    out->resize(static_cast<size_t>(size));
    const bool ok = fread(out->data(), 1, out->size(), f) == out->size();
    fclose(f);
    return ok;
}

static std::vector<uint8_t> Data(const std::vector<uint8_t>& file, const baf::Archive& a, uint32_t hash) {
    for (const baf::Record& r : a.records) {
        if (r.hash == hash) return std::vector<uint8_t>(file.begin() + r.offset, file.begin() + r.offset + r.size);
    }
    return {};
}

static std::vector<baf::Entry> Entries(const std::vector<uint8_t>& file, const baf::Archive& a) {
    std::vector<baf::Entry> out;
    for (const baf::Record& r : a.records) out.push_back({r.hash, std::vector<uint8_t>(file.begin() + r.offset, file.begin() + r.offset + r.size)});
    return out;
}

static void Synthetic() {
    CHECK(baf::NameHash("VERDANA_16.PDO") == 0x8C6966DC);
    CHECK(baf::NameHash("Strings.1.dat") == 0xFD092E42);
    CHECK(baf::NameHash("UIStringDataENG.mao") == 0x9FBD7DD2);
    uint32_t h = 0;
    CHECK(baf::EntryHash(L"strings.1.DAT", &h) && h == 0xFD092E42);
    CHECK(baf::EntryHash(L"#80b93434", &h) && h == 0x80B93434);
    CHECK(baf::EntryHash(L"#80B93434.dat", &h) && h == 0x80B93434);
    CHECK(!baf::EntryHash(L"#80B9343", &h) && !baf::EntryHash(L"#80B93434x", &h) && !baf::EntryHash(L"\u4e2d.dat", &h));

    baf::Archive meta;
    meta.flag = 1;
    meta.check = 0xDEADBEEF;
    std::vector<baf::Entry> entries = {{baf::NameHash("A.TXT"), {'a', 'b', 'c'}}, {0x12345601, std::vector<uint8_t>(0x900, 'x')}, {0x12345701, {}}};
    std::vector<uint8_t> raw = baf::Build(meta, entries);
    CHECK(raw.size() % baf::kAlign == 0 && raw.back() == 0x69);
    baf::Archive a;
    CHECK(baf::Parse(raw, &a) && a.records.size() == 3 && a.check == 0xDEADBEEF);
    CHECK(Data(raw, a, baf::NameHash("a.txt")) == entries[0].data && Data(raw, a, 0x12345601) == entries[1].data);
    CHECK(baf::Build(a, Entries(raw, a)) == raw);

    // Overlay: replace one, add one; the untouched one stays where it was.
    const baf::Entry changed{0x12345601, {'n', 'e', 'w'}}, added{baf::NameHash("NEW.BIN"), std::vector<uint8_t>(0x1001, 7)};
    uint32_t start = 0;
    std::vector<uint8_t> rest;
    baf::Archive b = a;
    CHECK(baf::Overlay(&b, {&changed, &added}, &start, &rest));
    std::vector<uint8_t> merged(raw.begin(), raw.begin() + start);
    merged.insert(merged.end(), rest.begin(), rest.end());
    baf::Archive c;
    CHECK(baf::Parse(merged, &c) && c.records.size() == 4);
    CHECK(Data(merged, c, 0x12345601) == changed.data && Data(merged, c, added.hash) == added.data);
    CHECK(Data(merged, c, entries[0].hash) == entries[0].data);
    CHECK(merged.size() % baf::kAlign == 0 && merged.back() == 0x69);

    Pattern p;
    CHECK(ParsePattern("8B 0D ?? ?? ? 85 c9", &p) && p.bytes.size() == 7 && p.any[2] && p.any[3] && p.any[4] && !p.any[5] && p.bytes[6] == 0xC9);
    CHECK(!ParsePattern("?? ??", &p) && !ParsePattern("8G", &p) && !ParsePattern("8", &p));
    const uint8_t mem[] = {0x90, 0x8B, 0x0D, 1, 2, 3, 0x85, 0xC9, 0x8B, 0x0D, 4, 5, 6, 0x85, 0xC9};
    CHECK(ParsePattern("8B 0D ?? ?? ?? 85 C9", &p));
    const uint8_t* first = FindPattern(p, mem, mem + sizeof(mem));
    CHECK(first == mem + 1);
    CHECK(FindPattern(p, first + 1, mem + sizeof(mem)) == mem + 8);
    CHECK(FindPattern(p, mem + 9, mem + sizeof(mem)) == nullptr);
}

static void RoundTrip(const std::wstring& path) {
    std::vector<uint8_t> file;
    if (!ReadFileBytes(path, &file)) {
        printf("missing %ls\n", path.c_str());
        ++g_failed;
        return;
    }
    baf::Archive a;
    CHECK(baf::Parse(file, &a));
    const std::vector<uint8_t> rebuilt = baf::Build(a, Entries(file, a));
    CHECK(rebuilt == file);
    printf("  %ls: %u entries, rebuilt %s\n", path.c_str(), (unsigned)a.records.size(), rebuilt == file ? "byte for byte" : "DIFFERENT");
}

int main(int argc, char** argv) {
    Synthetic();
    if (argc > 1) {
        std::wstring game;
        for (const char* p = argv[1]; *p; ++p) game += static_cast<wchar_t>(static_cast<unsigned char>(*p));
        if (!game.empty() && game.back() != L'\\' && game.back() != L'/') game += L'\\';
        // the unmodified copies: an older test install kept them aside
        std::wstring fonts = game + L"_sudeki_cn_backup\\Fonts.baf";
        if (FILE* f = _wfopen(fonts.c_str(), L"rb")) fclose(f);
        else fonts = game + L"Fonts.baf";
        RoundTrip(fonts);
        RoundTrip(game + L"controller.baf");

        // As the mod loader does it: Strings.1.dat replaced, a new entry added.
        std::vector<uint8_t> file;
        baf::Archive a;
        if (ReadFileBytes(fonts, &file) && baf::Parse(file, &a)) {
            const uint32_t strings = baf::NameHash("Strings.1.dat");
            const std::vector<uint8_t> before = Data(file, a, baf::NameHash("VERDANA_16.PDO"));
            const baf::Entry s{strings, {1, 2, 3, 4}}, n{baf::NameHash("SUDEKIFIX.TEST"), {5}};
            uint32_t start = 0;
            std::vector<uint8_t> rest;
            CHECK(baf::Overlay(&a, {&s, &n}, &start, &rest) && start <= file.size());
            file.resize(start);
            file.insert(file.end(), rest.begin(), rest.end());
            baf::Archive b;
            CHECK(baf::Parse(file, &b) && Data(file, b, strings) == s.data && Data(file, b, n.hash) == n.data);
            CHECK(!before.empty() && Data(file, b, baf::NameHash("VERDANA_16.PDO")) == before);
        }

        // SOLData.baf is too big to load: read its header and index only.
        if (FILE* f = _wfopen((game + L"SOLData.baf").c_str(), L"rb")) {
            _fseeki64(f, 0, SEEK_END);
            const long long size = _ftelli64(f);
            std::vector<uint8_t> tail(baf::kTail);
            _fseeki64(f, size - baf::kTail, SEEK_SET);
            fread(tail.data(), 1, tail.size(), f);
            baf::Archive s;
            uint32_t isz = 0, count = 0;
            CHECK(baf::ReadHeader(tail.data(), size, &s, &isz, &count));
            std::vector<uint8_t> index(isz);
            _fseeki64(f, s.index_start, SEEK_SET);
            fread(index.data(), 1, index.size(), f);
            fclose(f);
            CHECK(baf::ReadIndex(index.data(), isz, count, &s) && s.records.size() > 1000);
            printf("  SOLData.baf: %u entries in the index\n", (unsigned)s.records.size());
        }
    }
    if (g_failed) {
        printf("%d of %d checks failed\n", g_failed, g_checks);
        return 1;
    }
    printf("PASS baf (%d checks)\n", g_checks);
    return 0;
}
