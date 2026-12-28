# Changing settings and content

Nothing about balance is fixed in the code. There are four ways to change the mod, from easiest to deepest.

## 1. Settings (F7)

There are more than 100 settings, and each one can be put back to its default. Changes work at once and are saved in `user/settings.json`.

**Presets** change many settings together. Standard, Relaxed, Scarce and Crafter come with the mod, and you can save your own. They never touch your keys, screen or filter choices.

## 2. Game content (F7, Game content)

This edits the content itself: names, how common things are, values for every tier, what each support does, drop chances, and whether something is in the game at all. Your changes are saved in `user/overrides.json`, so updating the mod never loses them.

## 3. The loot filter (F8)

Rules run from top to bottom, and the first one that fits decides. The first time you change a filter that came with the mod, it makes your own copy in `user/filters`. To share a filter, send that file.

## 4. Files

All files are in `Data/SKSE/Plugins/PathOfTamriel`. They are JSON, and comments are allowed.

| File | Holds |
| --- | --- |
| `settings.jsonc` | Every setting, with its default, limits and help text |
| `content/tiers.jsonc` | The ten materials and their levels |
| `content/modifiers.jsonc` | Modifiers, their values per tier and where they can appear |
| `content/currencies.jsonc` | Currencies and what they do |
| `content/skills/` | Skills, one file for each weapon or kind of magic |
| `content/augments.jsonc`, `supports.jsonc` | Augments, and supports with soul gems |
| `content/gauges.jsonc` | What fights fill: Fury, Renown, Tempo, Grit and Insight |
| `content/loot.jsonc` | What enemies and containers drop |
| `content/final-craft.jsonc` | What the final craft can do |
| `content/classification.jsonc` | How Skyrim's gear is sorted into kinds and materials |
| `content/item-classes.jsonc`, `stats.jsonc`, `names.jsonc` | Kinds of gear, stats, and words for Rare names |
| `content/editable.jsonc` | Which fields the in-game editor shows |
| `strings/en.jsonc` | Text used by the rules |
| `presets/`, `filters/` | Presets and loot filters |

**Don't edit those files directly,** because an update would overwrite them. Put changes in an add-on: a file in `addons/` that names only what changes.

```json
{
	"currencies": { "breath": { "dropWeight": 400 } },
	"modifiers":  { "sharp":  { "weight": 50, "name": "Honed" } },
	"supports":   { "red-thirst": { "enabled": false } }
}
```

An id that doesn't exist yet adds something new. [Writing your own skills](skill-language.md) shows how to make a skill or support. It needs no plugin file.

The order is: the mod's own files, then add-ons in alphabetical order, then your own changes. Mistakes never stop the game. The mod skips them and lists them under Settings, Problems.

With Mod Organizer 2, the `user` folder normally ends up in Overwrite. Move it into a small mod of your own to keep it safe.

## When changes take effect

Settings and content edits work at once. Files you change outside the game load when it starts, or when you press **Load the files again** under Settings, Problems.
