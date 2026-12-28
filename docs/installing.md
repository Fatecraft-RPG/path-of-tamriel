# Installing

**This is a test build. So far only its own self-test has run in the game. Use a new save, and don't put it in a playthrough you care about.**

## You need

1. **Skyrim Special Edition or Anniversary Edition from Steam**, version 1.6.1170 or 1.7.104. Other versions haven't been considered.
2. **SKSE64** for your game version. For 1.7.104 that is build 2.3.1.
3. **Address Library for SKSE Plugins**. For 1.7.104, take the All in One file, version 13 or newer.
4. **Prisma UI** 1.5.0 or newer, which draws the screens.
5. **Media Keys Fix SKSE**, which Prisma UI needs. For 1.7.104, take 1.0.2 or newer.
6. **Microsoft Visual C++ Redistributable 2015–2022 (x64)**. Most gaming PCs already have it.

The Dawnguard, Dragonborn and Hearthfire files that come with the game are used too.

## Steps

1. Install the list above.
2. Install `PathOfTamriel-0.2.3.zip` with Mod Organizer 2 or Vortex, like any other mod.
3. Make sure `PathOfTamriel.esp` is active. It is a light plugin, so it takes no load order slot.
4. Start the game through SKSE and begin a new game.
5. Press **F7**. If the settings screen opens, the mod is running.

## Keys

| Key | Opens or does |
| --- | --- |
| K | Skills |
| N | Stash |
| F7 | Settings |
| F8 | Loot filter |
| V | Switch loadout |
| Z | Powers-key skill |
| Middle mouse | Middle-mouse skill |
| R | Take everything the quick loot list shows |

Forges and enchanting tables open the crafting screen. All keys can be changed under Settings, Controls.

## If something goes wrong

The log is in `Documents/My Games/Skyrim Special Edition/SKSE/PathOfTamriel.log`. Settings, Problems lists mistakes in the content files. When reporting a problem, turn on Settings, Testing, Detailed log first, make it happen again, and send the log.

**Windows may record a crash when Skyrim closes.** That is Prisma UI 1.5.1 cleaning up its screens after the game has ended. Your saves are written long before that.

## Removing it

Go back to a save from before the mod. Removing it from a running save loses the stash, modifiers and loadouts.
