// Item loadout logic for Monster Hunter: World (Iceborne, build 15.23), working on a raw
// cUserData buffer. No game calls: everything here is plain memory arithmetic so it can be tested
// against a captured buffer. Layout notes are in docs/NOTES.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace al {

constexpr size_t kUserDataSize = 0x26CC00; // sizeof(cUserData), from the game's GetSelectSave
constexpr int kItemSetCount = 120;
constexpr int kPouchSlots = 24;
constexpr int kSetAmmoSlots = 16;

// The game's item box is one array of 16-byte slots: items [0,200), ammo [200,400), materials after.
constexpr int kBoxSlots = 2150;
constexpr int kBoxItemFirst = 0, kBoxItemEnd = 200;
constexpr int kBoxAmmoFirst = 200, kBoxAmmoEnd = 400;
constexpr int32_t kBoxMaxStack = 9999;

struct ApplyResult {
    bool ok = false;       // false: nothing was changed (see error)
    bool short_of_stock = false; // some requested items were missing or short in the box
    std::string name;      // loadout name ("" if the player never named it)
    std::string error;
};

// Number shown to the player (1-based, in display order) -> set index, or -1 if out of range.
int set_index_for_number(const uint8_t* userdata, int number);

// True if the loadout with this display number exists (the game calls this isUsing).
bool loadout_exists(const uint8_t* userdata, int number);

std::string loadout_name(const uint8_t* userdata, int number);

// Replace the item pouch and ammo pouch with a loadout, like the item box's "Apply loadout":
// everything currently carried goes back to the box, then each loadout slot is filled from
// the box, up to what is in stock. All-or-nothing: on any failure the buffer is not modified.
ApplyResult apply_loadout(uint8_t* userdata, int number);

} // namespace al
