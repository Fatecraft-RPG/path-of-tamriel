# How it is built

## Parts

| Folder | What it is |
| --- | --- |
| `core/` | The rules: items, crafting, loot, filters, skills, settings, saves. Plain C++20 that knows nothing about Skyrim, so it can be tested in a second and also runs in the browser preview. |
| `plugin/` | The SKSE plugin. It connects the rules to Skyrim: items, loot, stats, hits, keys, saves and screens. |
| `data/` | What the player installs: content files, settings, text and the Prisma UI screens. |
| `tools/EspBuilder/` | Makes `PathOfTamriel.esp` and checks that every Skyrim form the content names exists. |
| `tools/preview/` | The same screens and rules in a web browser. |
| `tests/` | Tests for the rules and for the screens. |

The screens never decide anything. They ask the rules what is possible, what it costs and why something is refused, and show the answer.

`PathOfTamriel.esp` holds 306 mostly blank records. The plugin fills them in when the game starts, so new skills, stats and materials need no new plugin file. **Record ids are part of every save. Never change one.**

## Libraries

- CommonLibSSE-NG (alandtse's version), for SKSE. Built for game versions 1.6.1170 and 1.7.104.
- Prisma UI, for the screens.
- Mutagen, for the plugin file.
- nlohmann/json, for the content files.

## Testing in the game

`tools/selftest.ps1` starts Skyrim with `POT_SELFTEST=1`. The mod then starts a new game in a test room and tries items, crafting, modifiers, loot, a skill, the screens and saving by itself. It writes PASS or FAIL for each to `PathOfTamriel.log`, saves pictures of the screens, and closes the game. How things look and feel still needs a person.

## Choices I made

The blueprint left these open or didn't mention them. All of them are settings or content unless noted.

**Items**

- A currency works on gear of its own tier or better.
- Skyrim doesn't have every kind of gear in every material. Missing tiers borrow the nearest item and make it as strong as its tier.
- Light armour, robes, bows and jewellery have their own ladders in `classification.jsonc`.
- Drops have no sockets. Sockets come from crafting.
- Tempering and reforging cost scrap of the item's own tier.

**Crafting**

- Changing gear needs a forge, grindstone, workbench or enchanting table. Combining, inscribing and breaking down work anywhere.
- Combining four becomes three at skill 75. Alchemy counts for currency, and Enchanting for fragments.

**Loot**

- Containers get their loot the first time you look at them. Merchant chests, homes and owned containers never do.
- Skyrim's random enchanted gear becomes Magic or Rare gear. Named and quest items are left as they are.
- Skyrim's soul gems go to your stash as blank soul gems. Filled ones lose their soul.

**Skills**

- A two-handed weapon carries both hand skills, and its supports work on both.
- Owning a support is enough to use it once in each loadout. The best grade you own counts.
- Powers-key and middle-mouse skills have no supports. This one is in the code. See [open questions](open-questions.md).

## Next

1. Chloe checks [the skill list](skill-list.md) and answers [the open questions](open-questions.md).
2. The first test in the game, with the self-test and [the checklist](test-checklist.md). Everything after this depends on it.
3. The first set of skills, starting with the ones that use Skyrim's own spells.
4. Hits on everything in a swing, dash, parry and casting animations.
5. Flasks, the Tab compass, enemy health bars and the constellation tree.
