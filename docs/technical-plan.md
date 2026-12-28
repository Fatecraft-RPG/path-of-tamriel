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

`PathOfTamriel.esp` holds 429 mostly blank records. The plugin fills them in when the game starts, so new skills, stats and materials need no new plugin file. **Record ids are part of every save. Never change one.**

## Libraries

- CommonLibSSE-NG (alandtse's version), for SKSE. Built for game versions 1.6.1170 and 1.7.104.
- Prisma UI, for the screens.
- Mutagen, for the plugin file.
- nlohmann/json, for the content files.

## Testing in the game

`tools/selftest.ps1` starts Skyrim with `POT_SELFTEST` set. The mod then starts a new game in a test room and tries items, crafting, modifiers, loot, skills, the screens, saving and crafting stations by itself. It presses real buttons through Skyrim's own input. It writes PASS or FAIL for each to `PathOfTamriel.log`, saves pictures with `-Pictures`, and closes the game. How things look and feel still needs a person.

- **`-Part 1`** (the default) tests everything but the skills.
- **`-Part 1/4`** to **`4/4`** use each skill and support on real enemies, a quarter at a time. One passes only if every step it has did something. If a step waits for something rare, a second try counts every condition as met. The first of them also checks what formulas can ask about an actor.
- **`-Part only:pincushion,winch`** tests just these.
- If the game breaks, the log says in which function.

What the game has taught us so far:

- Skyrim reports one spell hit several times, all alike. The mod counts when the spell's main effect lands.
- An explosion's push is reported as a punch. The mod ignores it.
- What Skyrim notes about a blow is only there while the blow happens.
- Fire keeps burning for a moment, which adds about 10% to a firebolt and 20% to a fireball.
- Tasks and events run on several threads, so everything that touches the mod holds one lock.
- Hiding the crafting menu leaves the player at the station. The mod has to end the visit itself.
- The first visit to a station brings up Skyrim's own help, which pauses the game under our screen. The mod puts it away.
- What a key means depends on the menus that are open, so a simulated press has to ask the newest one.
- Skyrim's hit event names no projectile for arrows. What it calls the source does.
- Setting the player's speed does nothing, so a dash carries the player a little further every frame.
- A line of sight also stops at bodies and loose things, so the mod looks on behind them.
- Bodies that have come to rest don't move until they are woken.
- Anything dropped from inside a ceiling is thrown across the room. How big an actor is can only be asked once it is loaded.
- The first time health, magicka or stamina runs low, Skyrim stops the game for a help box until somebody clicks. Chloe saw it stop a self-test.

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
- Powers-key and middle-mouse skills have no supports. This one is in the code. See [Chloe's answers](open-questions.md).
- An empty hand holds a skill of its own, kept in the loadout. It has no sockets, so it takes no supports. The blueprint doesn't cover this.
- Skills are written in small steps in the content files, not in code. See [the skill language](skill-language.md).
- The new skills lean on what Skyrim already does oddly: flying giants, buckets on heads, forty cheese wheels, standing on a rock.

## Next

1. Every skill and support proven in the game, with the self-test and [the checklist](test-checklist.md).
2. Quarterstaffs, spears and talismans, with [their skills](planned-skills.md).
3. Dodge, parry and casting animations.
4. Flasks, the Tab compass, enemy health bars and the constellation tree.
