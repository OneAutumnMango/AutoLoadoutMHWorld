#include "loadout.h"

#include <cstring>
#include <vector>

namespace al {
namespace {

// Offsets inside cUserData (see docs/NOTES.md for how each was established).
constexpr size_t kSetsBase = 0x738, kSetStride = 0x768;
constexpr size_t kSetName = 0x8, kSetNameLen = 16, kSetItems = 0x28, kSetAmmo = 0x1A8;
constexpr size_t kOrderMap = 0x37FF8; // display position -> set index, one byte each
constexpr size_t kUsedMask = 0x38070; // one bit per set index
constexpr size_t kPouchItems = 0x38080, kPouchAmmo = 0x38200;
constexpr size_t kBoxBase = 0x38A08;
constexpr size_t kItemSize = 0x10, kItemId = 0x8, kItemCount = 0xC; // vtable, id, count

struct Slot {
    int32_t id = 0;
    int32_t count = 0;
};

Slot read_slot(const uint8_t* base, size_t array_offset, int index) {
    Slot s;
    const uint8_t* p = base + array_offset + kItemSize * static_cast<size_t>(index);
    std::memcpy(&s.id, p + kItemId, 4);
    std::memcpy(&s.count, p + kItemCount, 4);
    if (s.id <= 0 || s.count <= 0) s = Slot{};
    return s;
}

void write_slot(uint8_t* base, size_t array_offset, int index, const Slot& s) {
    uint8_t* p = base + array_offset + kItemSize * static_cast<size_t>(index);
    std::memcpy(p + kItemId, &s.id, 4); // the vtable pointer in front of it is left alone
    std::memcpy(p + kItemCount, &s.count, 4);
}

// Put `s` back in box slots [first,end): top up an existing stack, else use an empty slot.
bool box_give(std::vector<Slot>& box, int first, int end, Slot s) {
    int32_t left = s.count;
    for (int i = first; i < end && left > 0; ++i) {
        if (box[i].id == s.id && box[i].count < kBoxMaxStack) {
            int32_t add = kBoxMaxStack - box[i].count;
            if (add > left) add = left;
            box[i].count += add;
            left -= add;
        }
    }
    for (int i = first; i < end && left > 0; ++i) {
        if (box[i].id == 0) {
            int32_t add = left < kBoxMaxStack ? left : kBoxMaxStack;
            box[i] = Slot{s.id, add};
            left -= add;
        }
    }
    return left == 0;
}

// Take up to `want` of item `id` out of box slots [first,end); returns how many were taken.
int32_t box_take(std::vector<Slot>& box, int first, int end, int32_t id, int32_t want) {
    int32_t got = 0;
    for (int i = first; i < end && got < want; ++i) {
        if (box[i].id != id) continue;
        int32_t n = box[i].count < want - got ? box[i].count : want - got;
        box[i].count -= n;
        got += n;
        if (box[i].count == 0) box[i] = Slot{};
    }
    return got;
}

bool in_range(int set) { return set >= 0 && set < kItemSetCount; }

bool set_used(const uint8_t* ud, int set) {
    uint32_t word;
    std::memcpy(&word, ud + kUsedMask + 4 * static_cast<size_t>(set >> 5), 4);
    return (word >> (set & 31)) & 1u;
}

} // namespace

int set_index_for_number(const uint8_t* ud, int number) {
    if (number < 1 || number > kItemSetCount) return -1;
    int set = ud[kOrderMap + static_cast<size_t>(number - 1)];
    return in_range(set) ? set : -1;
}

bool loadout_exists(const uint8_t* ud, int number) {
    int set = set_index_for_number(ud, number);
    return set >= 0 && set_used(ud, set);
}

std::string loadout_name(const uint8_t* ud, int number) {
    int set = set_index_for_number(ud, number);
    if (set < 0) return {};
    const char* p = reinterpret_cast<const char*>(ud + kSetsBase + kSetStride * static_cast<size_t>(set) + kSetName);
    size_t n = 0;
    while (n < kSetNameLen && p[n]) ++n;
    return std::string(p, n);
}

ApplyResult apply_loadout(uint8_t* ud, int number) {
    ApplyResult r;
    int set = set_index_for_number(ud, number);
    if (set < 0 || !set_used(ud, set)) {
        r.error = "item loadout " + std::to_string(number) + " is empty";
        return r;
    }
    r.name = loadout_name(ud, number);
    const size_t set_off = kSetsBase + kSetStride * static_cast<size_t>(set);

    std::vector<Slot> box(kBoxSlots);
    for (int i = 0; i < kBoxSlots; ++i) box[i] = read_slot(ud, kBoxBase, i);

    Slot items[kPouchSlots], ammo[kSetAmmoSlots];
    for (int i = 0; i < kPouchSlots; ++i) items[i] = read_slot(ud, kPouchItems, i);
    for (int i = 0; i < kSetAmmoSlots; ++i) ammo[i] = read_slot(ud, kPouchAmmo, i);

    // 1. Everything carried goes back to the box.
    for (int i = 0; i < kPouchSlots; ++i) {
        if (items[i].id && !box_give(box, kBoxItemFirst, kBoxItemEnd, items[i])) {
            r.error = "the item box is full";
            return r;
        }
        items[i] = Slot{};
    }
    for (int i = 0; i < kSetAmmoSlots; ++i) {
        if (ammo[i].id && !box_give(box, kBoxAmmoFirst, kBoxAmmoEnd, ammo[i])) {
            r.error = "the item box is full";
            return r;
        }
        ammo[i] = Slot{};
    }

    // 2. Each loadout slot is filled from the box, as far as stock allows.
    for (int i = 0; i < kPouchSlots; ++i) {
        Slot want = read_slot(ud, set_off + kSetItems, i);
        if (!want.id) continue;
        int32_t got = box_take(box, kBoxItemFirst, kBoxItemEnd, want.id, want.count);
        if (got < want.count) r.short_of_stock = true;
        if (got > 0) items[i] = Slot{want.id, got};
    }
    for (int i = 0; i < kSetAmmoSlots; ++i) {
        Slot want = read_slot(ud, set_off + kSetAmmo, i);
        if (!want.id) continue;
        int32_t got = box_take(box, kBoxAmmoFirst, kBoxAmmoEnd, want.id, want.count);
        if (got < want.count) r.short_of_stock = true;
        if (got > 0) ammo[i] = Slot{want.id, got};
    }

    // 3. Commit. Only slots that differ are written.
    for (int i = 0; i < kBoxSlots; ++i) {
        Slot now = read_slot(ud, kBoxBase, i);
        if (now.id != box[i].id || now.count != box[i].count) write_slot(ud, kBoxBase, i, box[i]);
    }
    for (int i = 0; i < kPouchSlots; ++i) write_slot(ud, kPouchItems, i, items[i]);
    for (int i = 0; i < kSetAmmoSlots; ++i) write_slot(ud, kPouchAmmo, i, ammo[i]);

    r.ok = true;
    return r;
}

} // namespace al
