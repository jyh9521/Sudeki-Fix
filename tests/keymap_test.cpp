// Offline check of the key remapping core (src/keymap.hpp).
//   build\keymap_test.exe
#include <cstdio>

#include "../src/keymap.hpp"

using namespace sfx::keymap;

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

int main() {
    CHECK(Parse("space") == 0x39);
    CHECK(Parse(" DIK_W ") == 0x11);
    CHECK(Parse("Mouse4") == kMouseBase + 3);
    CHECK(Parse("none") == kNone);
    CHECK(Parse("0x1c") == 0x1C);
    CHECK(Parse("banana") == -2);

    Map m;
    uint8_t keys[256] = {}, buttons[kMouseButtons] = {}, ko[256], bo[kMouseButtons];
    m.Apply(keys, buttons, ko, bo);
    CHECK(m.Empty());

    // Swap W and S, disable Q, MOUSE4 acts as F1, E acts as left mouse.
    m.Set(Parse("W"), Parse("S"));
    m.Set(Parse("S"), Parse("W"));
    m.Set(Parse("Q"), kNone);
    m.Set(Parse("MOUSE4"), Parse("F1"));
    m.Set(Parse("E"), Parse("MOUSE1"));
    keys[0x11] = 0x80;          // W held
    keys[0x10] = 0x80;          // Q held
    keys[0x12] = 0x80;          // E held
    keys[0x39] = 0x80;          // SPACE held, not remapped
    buttons[3] = 0x80;          // MOUSE4 held
    m.Apply(keys, buttons, ko, bo);
    CHECK(ko[0x1F] == 0x80);    // game sees S
    CHECK(ko[0x11] == 0);       // not W
    CHECK(ko[0x10] == 0);       // Q disabled
    CHECK(ko[0x39] == 0x80);    // SPACE passes through
    CHECK(ko[0x3B] == 0x80);    // F1 from MOUSE4
    CHECK(bo[3] == 0);
    CHECK(bo[0] == 0x80);       // left button from E
    CHECK(ko[0x12] == 0);

    // Binding from the options menu swaps keys, so no game key is lost.
    Map b;
    b.Bind(Parse("W"), Parse("E"));
    CHECK(b.PhysicalFor(Parse("W")) == Parse("E"));
    CHECK(b.PhysicalFor(Parse("E")) == Parse("W"));
    b.Bind(Parse("SPACE"), Parse("E"));
    CHECK(b.PhysicalFor(Parse("SPACE")) == Parse("E"));
    CHECK(b.PhysicalFor(Parse("W")) == Parse("SPACE"));
    CHECK(b.PhysicalFor(Parse("E")) == Parse("W"));
    b.Bind(Parse("W"), Parse("W"));
    b.Bind(Parse("E"), Parse("E"));
    b.Bind(Parse("SPACE"), Parse("SPACE"));
    CHECK(b.Empty());
    for (int i = 1; i < kCodes; ++i) CHECK(Parse(Name(i).c_str()) == i);

    // Keys that switch the button icons back to the keyboard.
    for (int c : {0x01, 0x1C, 0x11, 0x39, 0x3B, 0xC8, 0xD3, 0x9C, 0x02}) CHECK(IsGameKey(c));
    for (int c : {0x1D, 0x9D, 0x38, 0xB8, 0x2A, 0xB7, 0xDB, 0xAE, 0xB0, 0xEC, kMouseBase}) CHECK(!IsGameKey(c));

    if (g_failed) return 1;
    printf("PASS keymap (%d mappings checked)\n", m.Count());
    return 0;
}
