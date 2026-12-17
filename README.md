# Auto Loadout (Monster Hunter: World)

A Stracker's Loader plugin for Monster Hunter: World (Iceborne). Applies a chosen item loadout when you
arrive back in town after a quest or expedition, and any item loadout from its own keyboard or controller
bind. It works in Astera, Seliana, the Gathering Hub, the Research Base and your rooms, and never during a
quest.

It is the World counterpart of [Auto Loadout for Monster Hunter Rise](https://github.com/OneAutumnMango/AutoLoadout).

## What "apply" does

The same as the item box's own Apply: everything in your item pouch and ammo pouch goes back to the box, then
each loadout slot is filled from the box, as far as stock allows. A chat message says what happened, and
notes when something was out of stock. Slot positions follow the loadout. Nothing is changed if the item box
has no room.

## Install

Requires [Stracker's Loader](https://www.nexusmods.com/monsterhunterworld/mods/1982) (any version that loads
plugins from `nativePC/plugins`). Steam version of build 15.23 only: the plugin checks the executable and does
nothing otherwise (see `AutoLoadoutMHWorld.log`).

- **Vortex:** download `AutoLoadoutMHWorld-<version>.zip` from the [latest release](../../releases/latest) and
  use "Install From File".
- **By hand:** put `AutoLoadoutMHWorld.dll` in `Monster Hunter World/nativePC/plugins`.

It is a plain Stracker plugin: it does not need SharpPluginLoader, and it does not conflict with MHW Seamless
Co-op (which refuses to run next to SharpPluginLoader).

## Settings

On first run the plugin writes `nativePC/plugins/AutoLoadoutMHWorld.ini`. The file is re-read while the game
runs, so edits apply within a couple of seconds.

```ini
[General]
; apply by itself on returning to town (1 = on, 0 = off)
Auto=1
; which loadout: the number shown in the item box
Loadout=1
; wait after arriving, so the area has loaded
DelaySeconds=4
; chat message when something is applied
Messages=1

[Keyboard]
; F5, Ctrl+F5, Shift+Alt+K, Numpad1 ...
Loadout1=F5
Loadout2=Ctrl+F5

[Controller]
; A B X Y LB RB LT RT Back Start LS RS Up Down Left Right
Loadout1=LB+Y
```

Binds are off until you set them. Loadout numbers follow the order the game shows. Comments must be on their
own line, starting with `;`. Seamless Co-op uses F1-F4, F7, F8, F10 and F11, so avoid those keys.

## Uninstall

Remove `AutoLoadoutMHWorld.dll` from `nativePC/plugins` (or uninstall it in Vortex). The plugin only changes
your pouch and item box while it runs, never your game files. `AutoLoadoutMHWorld.ini` and
`AutoLoadoutMHWorld.log` are the only other files it makes in that folder, and are safe to delete.

## Compatibility

- **MHW Seamless Co-op:** works alongside it. Seamless Co-op refuses to start next to SharpPluginLoader,
  which is why this plugin does not use it.
- Other Stracker's Loader plugins: no conflicts known. It only hooks the game's per-frame update.
- Multiplayer: it does exactly what applying a loadout at the item box does, to your own pouch, and only while
  you are in a village or hub. It does nothing during a quest.
- Game version: Steam, Iceborne build 15.23 (the final one). Other builds or the Microsoft Store version are
  not supported.

## Troubleshooting

Read `nativePC/plugins/AutoLoadoutMHWorld.log`, which is rewritten each launch.

| Log says | Meaning |
|---|---|
| nothing, or no log file | Stracker's Loader is not loading plugins, or the DLL is not in `nativePC/plugins` |
| `this is not the Steam build 15.23 executable` | unsupported game version; the plugin does nothing |
| `hooked the main update; ready` | loaded correctly |
| `item loadout N is empty` | that loadout number does not exist; check `Loadout=` and your binds |
| `the item box is full` | nothing was changed; make room in the box |
| `applied ... (short of stock)` | worked, but some items were not in the box |
| `cannot read ... bind` | a key or button name in the INI was not understood |

Nothing happens on returning from a quest? Check `Auto=1`, and that the log shows `back in town`.

## Known limits

- Tested after expeditions, on the keyboard bind, and with Seamless Co-op running. Returning from a normal
  quest uses the same detection but was not separately tested.
- Ammo and coating loadouts follow the same rules as items but were only checked on a loadout whose ammo was
  already in the pouch. The item box stack limit is assumed to be 9999.
- Materials and special tools are not touched.

## Build and test

Needs Visual Studio 2022 with the "Desktop development with C++" workload.

```powershell
.\tests\run.ps1      # unit tests of the loadout logic
.\build.ps1 -Version 1.0.0   # build\AutoLoadoutMHWorld.dll and build\AutoLoadoutMHWorld-1.0.0.zip
```

How the game's data was found is written up in [docs/NOTES.md](docs/NOTES.md).

## Release

Push a tag such as `1.0.0` (three whole numbers, no `v`). The workflow runs the tests, builds the DLL and
publishes `AutoLoadoutMHWorld-<version>.zip` (for Vortex) and `AutoLoadoutMHWorld.dll`.

## Credits

Built with AI assistance (Claude). Uses [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause,
`third_party/minhook`). Game structure research leaned on the open-source
[SharpPluginLoader](https://github.com/Fexty12573/SharpPluginLoader) (MIT) and the community
[MonsterHunterWorldModding wiki](https://github.com/Ezekial711/MonsterHunterWorldModding/wiki).

## License

MIT, see [LICENSE](LICENSE). MinHook keeps its own license in `third_party/minhook/LICENSE.txt`.
