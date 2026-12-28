# Path of Tamriel

A Skyrim Anniversary Edition overhaul that turns the game into an action RPG: tiered loot, deep crafting, tomes, supports and loadouts, with our own Nordic look.

**Status: 0.2.4, a build for testing.** Its skills are new and still being tried out inside Skyrim 1.7.104, and nobody has played it yet. Follow [the test checklist](docs/test-checklist.md) on a new save.

## What's in it

- **Crafting:** twelve currencies, rune fragments, tempering, reforging, augments, sockets and one final risky craft, across ten material tiers.
- **Loot:** Normal, Magic and Rare gear with modifiers, a quick loot list, and a loot filter you can edit in the game and share as a file.
- **Skills:** 120 new skills and five of Skyrim's own spells, 50 supports in soul gems, always-on skills, and loadouts that live on your weapons. See [the skill list](docs/skill-list.md).
- **Settings:** more than 100 settings, presets, and an editor for the content itself, all in the game.

## What's not in it yet

| Part | Still missing |
| --- | --- |
| Skills | Quarterstaffs, spears and talismans, casting animations, followers as skills |
| Loot | Ash piles and particles, new powers for named artifacts, belts, a second ring and charms, a grid you can rearrange by hand |
| Combat | A dodge and a parry for everyone, flasks, ward and magic shield |
| Screens | The Tab compass, enemy health bars, damage numbers, full gamepad control |
| The rest of the blueprint | The constellation tree, ascendancies, the hub, maps, territories and bosses |

The loot filter already stores particle styles, but nothing in the world shows them yet.

## Documents

- [Installing](docs/installing.md)
- [Changing settings and content](docs/configuring.md)
- [Test checklist for the game](docs/test-checklist.md)
- [How it is built, and the choices made](docs/technical-plan.md)
- [Skills and supports](docs/skill-list.md), and [the planned ones](docs/planned-skills.md)
- [Writing your own skills](docs/skill-language.md)
- [Questions Chloe has answered](docs/open-questions.md)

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
