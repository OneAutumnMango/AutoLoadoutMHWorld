// Tests for the loadout logic. Run: tests\run.ps1
//   test_loadout.exe                       synthetic cases
//   test_loadout.exe <before.bin> <after.bin> [number]
//       replays "apply loadout <number>" on a cUserData captured before the game applied it itself
//       and checks pouch + box against what the game produced (developer check, files are private).
#include "../src/loadout.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

using namespace al;

static int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::printf("FAIL line %d: %s\n", __LINE__, #cond);                  \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

static const size_t kSets = 0x738, kStride = 0x768, kMap = 0x37FF8, kMask = 0x38070;
static const size_t kPouch = 0x38080, kAmmoPouch = 0x38200, kBox = 0x38A08;

struct Buf {
    std::vector<uint8_t> d = std::vector<uint8_t>(kUserDataSize, 0);
    Buf() { for (int i = 0; i < 24; ++i) d[kMap + i] = static_cast<uint8_t>(i); }
    static void put(uint8_t* p, int id, int count) { std::memcpy(p + 8, &id, 4); std::memcpy(p + 12, &count, 4); }
    void set_slot(size_t base, int i, int id, int count) { put(&d[base + 16 * i], id, count); }
    void pouch(int i, int id, int count) { set_slot(kPouch, i, id, count); }
    void ammo_pouch(int i, int id, int count) { set_slot(kAmmoPouch, i, id, count); }
    void box(int i, int id, int count) { set_slot(kBox, i, id, count); }
    void loadout_item(int set, int slot, int id, int count) { set_slot(kSets + kStride * set + 0x28, slot, id, count); }
    void loadout_ammo(int set, int slot, int id, int count) { set_slot(kSets + kStride * set + 0x1A8, slot, id, count); }
    void use(int set, const char* name) {
        uint32_t w; std::memcpy(&w, &d[kMask + 4 * (set >> 5)], 4); w |= 1u << (set & 31);
        std::memcpy(&d[kMask + 4 * (set >> 5)], &w, 4);
        std::strncpy(reinterpret_cast<char*>(&d[kSets + kStride * set + 8]), name, 15);
    }
    void get(size_t base, int i, int& id, int& count) const {
        std::memcpy(&id, &d[base + 16 * i + 8], 4); std::memcpy(&count, &d[base + 16 * i + 12], 4);
    }
};

static void test_basic_swap() {
    Buf b; b.use(0, "Hunt");
    b.pouch(0, 1, 8); b.pouch(3, 38, 2);          // carrying 8 potions and 2 of item 38
    b.box(0, 1, 31); b.box(1, 5, 30);             // box stock
    b.loadout_item(0, 0, 1, 10); b.loadout_item(0, 2, 5, 10);
    ApplyResult r = apply_loadout(b.d.data(), 1);
    CHECK(r.ok); CHECK(!r.short_of_stock); CHECK(r.name == "Hunt");
    int id, c;
    b.get(kPouch, 0, id, c); CHECK(id == 1 && c == 10);
    b.get(kPouch, 2, id, c); CHECK(id == 5 && c == 10);   // slot positions follow the loadout
    b.get(kPouch, 3, id, c); CHECK(id == 0 && c == 0);    // not in the loadout: returned
    b.get(kBox, 0, id, c);   CHECK(id == 1 && c == 29);   // 31 + 8 - 10
    b.get(kBox, 1, id, c);   CHECK(id == 5 && c == 20);
    b.get(kBox, 2, id, c);   CHECK(id == 38 && c == 2);   // returned into a new box slot
}

static void test_shortage_and_emptied_slot() {
    Buf b; b.use(0, "");
    b.box(0, 81, 1); b.box(1, 7, 3);
    b.loadout_item(0, 4, 81, 1); b.loadout_item(0, 5, 7, 10); b.loadout_item(0, 6, 4, 1);
    ApplyResult r = apply_loadout(b.d.data(), 1);
    CHECK(r.ok); CHECK(r.short_of_stock);
    int id, c;
    b.get(kPouch, 4, id, c); CHECK(id == 81 && c == 1);
    b.get(kPouch, 5, id, c); CHECK(id == 7 && c == 3);    // only 3 in stock
    b.get(kPouch, 6, id, c); CHECK(id == 0 && c == 0);    // none in stock: slot stays empty
    b.get(kBox, 0, id, c);   CHECK(id == 0 && c == 0);    // a used-up stack frees its box slot
    b.get(kBox, 1, id, c);   CHECK(id == 0 && c == 0);
}

static void test_ammo_uses_ammo_region() {
    Buf b; b.use(0, "Bow");
    b.ammo_pouch(0, 138, 50);
    b.box(200, 138, 300); b.box(0, 138, 4);               // same id in the item region must not be touched
    b.loadout_ammo(0, 0, 138, 99);
    ApplyResult r = apply_loadout(b.d.data(), 1);
    CHECK(r.ok);
    int id, c;
    b.get(kAmmoPouch, 0, id, c); CHECK(id == 138 && c == 99);
    b.get(kBox, 200, id, c);     CHECK(id == 138 && c == 251);
    b.get(kBox, 0, id, c);       CHECK(id == 138 && c == 4);
}

static void test_empty_loadout_changes_nothing() {
    Buf b; b.pouch(0, 1, 5); b.box(0, 1, 5);
    std::vector<uint8_t> before = b.d;
    ApplyResult r = apply_loadout(b.d.data(), 1);
    CHECK(!r.ok); CHECK(b.d == before);
    r = apply_loadout(b.d.data(), 999);
    CHECK(!r.ok); CHECK(b.d == before);
}

static void test_full_box_is_all_or_nothing() {
    Buf b; b.use(0, "x");
    for (int i = 0; i < 200; ++i) b.box(i, 1000 + i, 1);  // item region completely full
    b.pouch(0, 1, 5);                                      // nothing to stack onto, nowhere to go
    b.loadout_item(0, 0, 1000, 1);
    std::vector<uint8_t> before = b.d;
    ApplyResult r = apply_loadout(b.d.data(), 1);
    CHECK(!r.ok); CHECK(b.d == before);
}

static void test_stack_cap() {
    Buf b; b.use(0, "x");
    b.box(0, 1, 9995); b.pouch(0, 1, 10);
    b.loadout_item(0, 5, 2, 1);                            // loadout wants nothing of item 1
    ApplyResult r = apply_loadout(b.d.data(), 1);
    CHECK(r.ok);
    int id, c;
    b.get(kBox, 0, id, c); CHECK(id == 1 && c == 9999);
    b.get(kBox, 1, id, c); CHECK(id == 1 && c == 6);       // overflow goes to a second stack
}

// Regression: stacks of 999+ used to be treated as full, splitting off a second stack on every restock.
static void test_stack_above_999_stays_one_stack() {
    Buf b; b.use(0, "x");
    b.box(0, 1, 1005); b.pouch(0, 1, 3);
    b.loadout_item(0, 0, 1, 3);                            // loadout takes the 3 back out
    ApplyResult r = apply_loadout(b.d.data(), 1);
    CHECK(r.ok);
    int id, c;
    b.get(kBox, 0, id, c); CHECK(id == 1 && c == 1005);                           // 1005 + 3 returned - 3 taken
    b.get(kBox, 1, id, c); CHECK(id == 0 && c == 0);       // no extra stack
    b.get(kPouch, 0, id, c); CHECK(id == 1 && c == 3);
}

static void test_display_order_map() {
    Buf b; b.use(7, "seventh");
    b.d[kMap + 0] = 7;                                     // first shown loadout is stored as set 7
    CHECK(loadout_exists(b.d.data(), 1));
    CHECK(loadout_name(b.d.data(), 1) == "seventh");
    CHECK(!loadout_exists(b.d.data(), 2));
}

static bool read_file(const char* path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

static int oracle(const char* before, const char* after, int number) {
    std::vector<uint8_t> a, b;
    if (!read_file(before, a) || !read_file(after, b) || a.size() != kUserDataSize || b.size() != kUserDataSize) {
        std::printf("cannot read captures\n");
        return 2;
    }
    ApplyResult r = apply_loadout(a.data(), number);
    std::printf("apply: ok=%d short=%d name='%s' err='%s'\n", r.ok, r.short_of_stock, r.name.c_str(), r.error.c_str());
    int diffs = 0;
    auto cmp = [&](const char* what, size_t base, int n) {
        for (int i = 0; i < n; ++i) {
            int ia, ca, ib, cb;
            std::memcpy(&ia, &a[base + 16 * i + 8], 4); std::memcpy(&ca, &a[base + 16 * i + 12], 4);
            std::memcpy(&ib, &b[base + 16 * i + 8], 4); std::memcpy(&cb, &b[base + 16 * i + 12], 4);
            if (ia != ib || ca != cb) { std::printf("  %s[%d]: mine (%d,%d) game (%d,%d)\n", what, i, ia, ca, ib, cb); ++diffs; }
        }
    };
    cmp("pouch", kPouch, 24); cmp("ammo pouch", kAmmoPouch, 16); cmp("box", kBox, kBoxSlots);
    std::printf("%d differing slots\n", diffs);
    return diffs ? 1 : 0;
}

int main(int argc, char** argv) {
    if (argc >= 3) return oracle(argv[1], argv[2], argc >= 4 ? std::atoi(argv[3]) : 1);
    test_basic_swap(); test_shortage_and_emptied_slot(); test_ammo_uses_ammo_region();
    test_empty_loadout_changes_nothing(); test_full_box_is_all_or_nothing(); test_stack_cap(); test_stack_above_999_stays_one_stack();
    test_display_order_map();
    std::printf(failures ? "%d FAILED\n" : "all tests passed\n", failures);
    return failures ? 1 : 0;
}
