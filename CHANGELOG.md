# Changelog

## 1.0.1

- Fixed extra stacks appearing in the item box when a stack was near or above 999. The box stack limit is
  now 9999 instead of 999.

## 1.0.0

First release.

- Applies an item loadout automatically when you arrive back in Astera, Seliana, the Gathering Hub or the
  Research Base after a quest or expedition (`Auto`, `Loadout`, `DelaySeconds` in the INI).
- Applies any item loadout on a keyboard or controller bind, in town only.
- Works like the item box's own Apply: the pouch goes back to the box, each loadout slot is refilled in
  place, and missing stock leaves the slot empty. A chat message reports the result.
- Native Stracker's Loader plugin; does not need SharpPluginLoader, so it runs next to MHW Seamless Co-op.
- Steam Iceborne build 15.23 only. The plugin checks the executable and does nothing on anything else.
