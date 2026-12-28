Add-ons go here as .json or .jsonc files. Each one can change or add content:

{
	"currencies": { "breath": { "dropWeight": 400 } },
	"modifiers":  { "sharp":  { "weight": 50 } }
}

The outer names are the tables: tiers, classes, stats, modifiers, currencies, augments, soulGems, supports, skills,
gauges, outcomes and sources. The inner names are the ids. An id that doesn't exist yet adds a new entry.
Files load in alphabetical order, and the player's own changes in user/overrides.json always win.
Mistakes are listed in the game under Settings, and in PathOfTamriel.log.
