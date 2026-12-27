# Path of Tamriel

A Skyrim Anniversary Edition overhaul that turns the game into an action RPG: tiered loot, deep crafting, tomes, supports and loadouts, with our own Nordic look.

**Status: 0.1.0, a first build for testing. It has not run inside Skyrim yet.** The rules and the screens are tested outside the game. The part that connects them to Skyrim compiles, but nobody has started it in the game. Follow [the test checklist](docs/test-checklist.md) on a new save.

## What's in it

- **Crafting:** twelve currencies, rune fragments, tempering, reforging, augments, sockets and one final risky craft, across ten material tiers.
- **Loot:** Normal, Magic and Rare gear with modifiers, a quick loot list, and a loot filter you can edit in the game and share as a file.
- **Skills:** tomes, sixteen supports in soul gems, and loadouts that live on your weapons. Only five of Skyrim's own spells are in so far. The rest wait for [the skill list](docs/skill-list.md) to be checked.
- **Settings:** more than 100 settings, presets, and an editor for the content itself, all in the game.

## What's not in it yet

| Part | Still missing |
| --- | --- |
| Skills | Every new skill, casting animations, always-on skills, shouts and followers as skills |
| Loot | Ash piles and particles, new powers for named artifacts, belts, a second ring and charms, a grid you can rearrange by hand |
| Combat | Hits on everything in a swing, dash, parry, rage, frenzy, endurance, glory, flasks, ward and magic shield |
| Screens | The Tab compass, enemy health bars, damage numbers, full gamepad control |
| The rest of the blueprint | The constellation tree, ascendancies, the hub, maps, territories and bosses |

The loot filter already stores particle styles, but nothing in the world shows them yet.

## Documents

- [Installing](docs/installing.md)
- [Changing settings and content](docs/configuring.md)
- [Test checklist for the game](docs/test-checklist.md)
- [How it is built, and the choices made](docs/technical-plan.md)
- [Skill list, waiting for a check](docs/skill-list.md)
- [Open questions](docs/open-questions.md)

## Building

On Ubuntu 24.04, with the .NET 8 SDK installed:

```bash
sudo tools/setup-linux-toolchain.sh
```

```bash
cmake -S . -B build-plugin -G Ninja -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/toolchain-linux-clangcl.cmake -DCMAKE_BUILD_TYPE=Release -DPOT_BUILD_PLUGIN=ON -DPOT_BUILD_TESTS=OFF
```

```bash
cmake --build build-plugin --target PathOfTamriel
```

```bash
tools/package.sh build-plugin/plugin/PathOfTamriel.dll
```

The zip lands in `dist/`. The rules engine's tests need only a normal C++20 compiler:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && build/pot_tests
```

To try the screens in a browser with the real rules, install emscripten, run `tools/preview/build.sh` and open `dist/preview/index.html`.

## Licence

GPL-3.0-or-later, because CommonLibSSE requires it. The fonts use the SIL Open Font Licence, and their licence texts sit beside them. Skyrim belongs to Bethesda, and none of its files are included here.
