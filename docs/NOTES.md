# Research notes: Monster Hunter: World item loadouts

Everything the plugin relies on, and how each fact was established. Game: Steam, Iceborne, build id
15539686, executable revision 15.23, image base 0x140000000 (no ASLR).

## Route
MHW has no scripting framework like REFramework. Mods are native DLLs loaded by Stracker's Loader
(`nativePC/plugins`) or C# plugins for SharpPluginLoader (SPL). SPL was tried first and rejected:
**MHW Seamless Co-op refuses to start when SPL is present** (its DLL contains the string "SharpPluginLoader"
next to "an incompatible mod was detected"). So this is a native plugin with a MinHook hook on the main update.

## Getting at the code
`MonsterHunterWorld.exe` is packed on disk (`.text` entropy 8.0, SteamStub `.bind`). Static analysis was done
on a dump of the running process (read-only `ReadProcessMemory` of the 0x55D2000-byte image once the game was
at the title screen). Function addresses come from SPL's `Assets/Common/AddressRecords.json` byte patterns,
re-resolved against the dump, and from `.pdata` for function bounds.

## Addresses (build 15.23)
| What | Address | How |
|---|---|---|
| `sMain::update` (per frame hook) | 0x141AF2B60 | SPL pattern `Main:Update` |
| `GetSelectSave` (current `cUserData`) | 0x141B8DBB0 | `movsxd rax,[rcx+0xA0]; imul rax,rax,0x26CC00; add rax,[rcx+0xA8]` |
| `sUserData*` global | 0x145013950 | `mov rcx,[rip+x]` before 5452 of the 8641 calls to `GetSelectSave` |
| `sizeof(cUserData)` | 0x26CC00 | the `imul` above |
| `sMhArea*` global | 0x1451C42B8 | live scan: pointee+0xD328 holds the stage id (301 in Astera) |
| `sChat*` global | 0x14500CE70 | loaded before 79 of 97 calls to `DisplayMessage` |
| `DisplayMessage(sChat*, const char*, float, int, bool)` | 0x141A540D0 | SPL pattern `Gui:DisplayMessage` |

`sUserData+0xA0` = save slot (0-2), `+0xA8` = base of the three `cUserData`.
Stage ids (SPL `Area.cs`): 301 Astera, 302 Gathering Hub, 303 Research Base, 305 Seliana, 306 Seliana hub,
501-506 rooms; 101-109 are the hunting grounds.

## `cUserData` layout used
| Offset | Content |
|---|---|
| 0x738 + n*0x768 | item loadout n (120). +0x8 name (16 bytes), +0x28 24 item slots, +0x1A8 16 ammo slots |
| 0x37FF8 + i | display position i -> loadout index (byte) |
| 0x38070 | bitmask of loadouts in use (the game's `isUsing`) |
| 0x38080 / 0x38200 / 0x38380 / 0x38500 | item pouch (24), ammo pouch (24), material pouch (24), special tools (5) |
| 0x38A08 | item box: 2150 slots. Slots 0-199 items, 200-399 ammo, 400+ materials |

An item slot is 16 bytes: vtable pointer, `int32 id`, `int32 count`. Offsets for sets, pouch and mapping come
from SPL's `UserData.cs`/`ItemSet.cs`; the box was found by scanning a live copy of `cUserData` for runs of
slots with the pouch's vtable (0x142F206B0).

## What the game's own "apply loadout" does
Established by snapshotting `cUserData` from the live process before and after applying loadout 1 in the
item box (`tests/test_loadout.cpp` replays this):
- everything in the pouch is added back to the box (same stack first, else an empty slot);
- loadout slot i fills pouch slot i, taking from the box up to the stock;
- a stack taken to 0 clears its box slot (id and count 0);
- a loadout item with no stock leaves its pouch slot empty.

The game's own function was not located (the UI code in 0x141D39xxx only draws the list), so the plugin
reproduces the effect on the buffer instead. Unverified: ammo behaviour with differing counts, and the box
stack cap (9999 is assumed; the first release assumed 999, which split stacks of 999+ on every restock).

## Safety
Reads/writes are inside `__try`, only happen in town stages, and `apply_loadout` is all-or-nothing on a copy.
The plugin refuses to hook unless the bytes at `sMain::update` and `GetSelectSave` match this build.
