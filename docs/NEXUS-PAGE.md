# Nexus page draft (copy into the upload form)

**Title:** Auto Loadout - apply your item loadout after every quest

**Category:** Gameplay / Quality of life. **Tags:** loadout, item box, quality of life, Stracker's Loader.

**Short description (summary line):**
Applies your item loadout automatically when you return to town, or on a keyboard or controller bind. Works with Seamless Co-op.

## Description

Tired of opening the item box after every hunt to restock? Auto Loadout does it for you.

- **Automatic:** arrive back in Astera, Seliana, the Gathering Hub or the Research Base after a quest or
  expedition and your chosen item loadout is applied a few seconds later.
- **On a key:** bind any item loadout to a keyboard key or controller combination (for example `LB+Y`).
- **Same as the item box:** your pouch goes back to the box, each loadout slot is refilled in place, and
  anything out of stock is reported in chat.
- **Safe:** it only runs in a village or hub, never during a quest, and does nothing if the item box is full.
- **Works with MHW Seamless Co-op.** It does not use SharpPluginLoader, which Seamless Co-op refuses to run
  alongside.

The World counterpart of my Monster Hunter Rise mod of the same name.

## Settings

Edit `nativePC/plugins/AutoLoadoutMHWorld.ini` (created on first launch). It is re-read while the game runs.

- `Auto` - apply on returning to town (1 or 0)
- `Loadout` - which loadout, as numbered in the item box
- `DelaySeconds` - wait after arriving
- `Messages` - chat message on or off
- `[Keyboard]` / `[Controller]` `Loadout1=`, `Loadout2=` ... - binds, for example `F5`, `Ctrl+F5`, `LB+Y`

Binds are off until you set them. Seamless Co-op uses F1-F4, F7, F8, F10 and F11.

## Requirements

- Monster Hunter: World, Steam version, Iceborne build 15.23
- [Stracker's Loader](https://www.nexusmods.com/monsterhunterworld/mods/1982)

## Install

Vortex: "Install From File" with the main file, then enable and deploy. By hand: extract so that
`AutoLoadoutMHWorld.dll` ends up in `Monster Hunter World/nativePC/plugins`.

## Uninstall

Remove the DLL (and the INI/log if you like).

## Troubleshooting

See `nativePC/plugins/AutoLoadoutMHWorld.log`. `hooked the main update; ready` means it loaded.

## Known limits

Tested after expeditions, on the keyboard bind and alongside Seamless Co-op. Quest returns use the same
detection. Ammo loadouts use the same rules as items but had less testing. Other game builds are not supported.

## Credits and AI disclosure

Built with AI assistance (Claude, via Claude Code), including the reverse engineering of the item box layout.
Uses MinHook by Tsuda Kageyu (BSD-2-Clause). Structure research used the open source SharpPluginLoader by
Fexty12573 and the MonsterHunterWorldModding wiki. Source (MIT):
https://github.com/OneAutumnMango/AutoLoadoutMHWorld

## Changelog

1.0.1 - fixed extra stacks appearing in the item box when a stack was near or above 999 (the box stack limit
is now 9999, not 999).

1.0.0 - first release.

## Suggested images

A screenshot of the chat line "Applied item loadout ..." after returning to town, and the INI file open.
