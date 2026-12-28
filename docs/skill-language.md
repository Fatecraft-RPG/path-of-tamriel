# Writing your own skills and supports

A skill or support is a few lines of text in a content file. It says what happens at which moment, in small steps. No plugin file and no programming tools are needed. Put yours in an add-on: a `.jsonc` file in `Data/SKSE/Plugins/PathOfTamriel/addons/`.

## A whole skill

```json
{
	"skills": {
		"boot-to-the-face": {
			"name": "Boot to the Face", "trigger": "swing", "weapons": ["sword"], "tags": ["attack", "melee"],
			"requirement": "OneHanded", "resource": "stamina", "cost": 8, "costGrowth": 2, "damage": 100, "damageGrowth": 4,
			"values": { "push": 20 },
			"description": "Hits push {push} feet a second harder than manners allow.",
			"hit": [ { "do": "launch", "away": "v.push", "up": 8, "if": "!target.giant" } ]
		}
	}
}
```

In the game, **Settings, Problems, Load the files again** tries a change without restarting. Mistakes are listed there too, with the skill and the step.

## What a skill has

| Field | Meaning |
| --- | --- |
| `trigger` | What sets it off. `cast`: the button. `hold`: as long as the button is held. `swing`, `shot`, `block`: it rides on your weapon's own swing, shot or block. `always`: it works by itself once switched on. |
| `weapons` | What must be in the hand: `sword`, `greatsword`, `axe`, `battleaxe`, `blunt`, `warhammer`, `dagger`, `bow`, `crossbow`, `staff`, `shield`, `unarmed`. Leave it out if anything will do. |
| `tags` | What supports look for, and which icon it gets. |
| `requirement` | The Skyrim skill that decides which tome level you may use. `OneHanded\|TwoHanded` takes the better one. |
| `resource`, `cost`, `costGrowth` | `stamina`, `magicka` or `health`, the cost at level 1, and percent more per level. |
| `damage`, `damageGrowth` | Damage at level 1 and percent more per level. For swings and shots it is percent of the weapon's damage. |
| `cooldown`, `area`, `projectiles` | Seconds, feet, and how many. Supports can change all three. |
| `reserve` | For always-on skills: percent of the resource held back. |
| `spend` | What it uses up, such as `{ "glory": 50 }`. |
| `slot` | `"power"` if it only fits the powers key. |
| `values` | Its own numbers. Formulas read them as `v.<name>`, and the description as `{name}`. In a support, a value can be a list with one number per soul gem. |
| `form` | A Skyrim spell to cast at the target, as `Skyrim.esm\|0x012FD0`. Then it needs no steps at all. |

## Moments

Each moment holds a list of steps. A support can have the same moments, and its steps run after the skill's.

| Moment | When |
| --- | --- |
| `use`, `release` | You cast it. You let go of the button of a held skill. |
| `swing` | An attack starts. |
| `hit`, `kill` | It hit an enemy. It killed one. |
| `land` | An arrow or bolt hit something that isn't an enemy. |
| `block`, `bash` | You stopped a blow. You bashed someone. |
| `hurt` | A blow got through to you. The target is whoever dealt it. |
| `landing` | You came down from a jump or fall. `fall` says how many feet. |
| `eat`, `sneak`, `jump` | You ate something, crouched or jumped. |
| `slain` | An enemy died by your hand, whatever did it. |
| `death` | A blow would have killed you. |
| `second`, `moment` | Every second. Four times a second. |

## Steps the rules do

**Bold** fields are required.

| Step | Fields | What it does |
| --- | --- | --- |
| `all` | **`steps`** | Does all of these steps. |
| `pick` | **`options`** | Does one of its options, chosen at random. |
| `let` | **`value`**, **`name`** | Stores a number for the steps after it, as let.<name>. |
| `mark` | `add`, **`seconds`**, `stacks`, **`name`** | Puts a mark on an actor. Formulas see how many as target.<name>. |
| `unmark` | **`name`** | Takes a mark off. |
| `gauge` | **`add`**, **`name`** | Fills a gauge, or spends it with a negative number. |
| `boon` | **`amount`**, **`seconds`**, `stacks`, **`stat`** | Raises one of your stats for a while. |
| `barrier` | **`amount`**, **`seconds`** | Takes this much damage for you. |

## Steps the game does

| Step | Fields | What it does |
| --- | --- | --- |
| `damage` | **`amount`**, `element` | Deals damage: physical, fire, frost, shock or poison. |
| `restore` | **`amount`**, `what` | Gives back health, stamina or magicka, or takes it with a negative number. |
| `launch` | `up`, `away`, `toward`, `landing` | Throws an actor through the air, in feet per second. landing: with fall, the feet it fell. |
| `stagger` | `strength` | Makes an actor stumble, from 0 to 1. |
| `afflict` | **`amount`**, **`seconds`**, **`what`** | Lowers a value of an actor for a while. |
| `sway` | **`seconds`**, **`what`** | Paralyses, scares, calms or enrages an actor. |
| `dash` | **`speed`**, `up`, `seconds`, `way`, `landing` | Throws you forward, back or up. |
| `blink` | `through`, **`to`** | Moves you at once: behind the target, to the spot, ahead, or trading places. |
| `cast` | `amount`, `count`, `spread`, `height`, `area`, `seconds`, **`form`**, `from`, `to` | Casts one of Skyrim's spells from anywhere to anywhere. |
| `shoot` | `count`, `spread`, `height`, `part`, `from`, `to` | Shoots arrows from anywhere to anywhere. part: percent of a normal shot. |
| `staff` | `count`, `spread`, `height`, `from`, `to` | Fires the staff in your hand from anywhere, without using its charge. |
| `burst` | `size`, **`form`** | Shows an explosion that does nothing by itself. |
| `glow` | **`seconds`**, **`form`** | Shows an effect on an actor. |
| `sound` | **`form`** | Plays a sound. |
| `clutter` | **`speed`**, `spare`, `up`, `way`, `struck` | Throws the loose things lying around. struck: for every enemy they hit, with weight. |
| `body` | **`speed`**, `up`, `struck`, `landing`, `none` | Throws the nearest body. none: when there is none. |
| `drop` | `count`, `height`, `spread`, `seconds`, `speed`, **`form`**, `landing` | Makes things fall from above. landing: where each one hits the ground. |
| `summon` | **`seconds`**, `count`, **`form`** | Calls a creature to your side. |
| `forget` | – | Everyone stops fighting and looking for you. |
| `noise` | `loudness` | Enemies go and look there. |
| `disarm` | `speed` | Knocks the weapon out of a hand. |
| `strip` | – | Makes one piece of armour fall off. |
| `gold` | **`amount`**, `paid` | Gives you gold, or takes it. paid: with gold, how much it was. |
| `eat` | `meals`, `eaten` | Eats food you carry. eaten: with food, how many. |
| `remember` | – | Keeps this moment: where you stand and how well you are. |
| `recall` | `none` | Goes back to that moment. none: when there is none. |
| `resize` | **`size`**, **`seconds`** | Makes an actor smaller or bigger. |
| `slowtime` | **`speed`**, **`seconds`** | Slows the world down to this percent. |
| `wear` | **`seconds`**, **`form`** | Puts something on an actor's head. |
| `soul` | `bonus` | Puts the target's soul into a soul gem in your stash. |
| `slay` | – | Kills an actor. |
| `ready` | – | Ends this skill's cooldown. |
| `say` | **`text`** | Shows a line of text. |

## What every step understands

| Field | Meaning |
| --- | --- |
| `if` | Only when this is true. It is looked at after the wait. |
| `chance` | Percent. |
| `after` | Seconds to wait first. |
| `times`, `every` | How often to do it, and the seconds between. |
| `each`, `range`, `most` | Do it to everyone found within `range` feet, at most `most` of them, the nearest first. |
| `on` | `target` or `self`. |
| `at`, `distance` | Where it happens. |

- **`each`** finds `near` (enemies), `front` (enemies in front of you), `others` (enemies apart from the target), `corpses`, or `marked:<name>` (whoever carries that mark).
- **`at`** knows `self`, `target`, `aim` (where you look), `ahead`, `above` and `behind`.
- **`to`** and **`from`** know `self`, `target`, `spot`, `aim`, `above`, `behind`, `ahead`, `swap`, `away` and `near`, as far as they make sense for the step.
- **`way`** knows `forward`, `back`, `up`, `move` (where you walk), `aim`, `target` and `spot`.
- **`element`** is `physical`, `fire`, `frost`, `shock` or `poison`.
- **`what`** is `health`, `stamina`, `magicka` or `resource` (whichever the skill costs) for `restore`. It is `armour`, `speed`, `damage`, `attackSpeed`, `fireResist`, `frostResist`, `shockResist`, `poisonResist` or `magicResist` for `afflict`, and `paralysis`, `fear`, `calm` or `rage` for `sway`.

## Formulas

Any number can be a formula in quotes: `"damage * min(target.above * v.perFoot, v.most) / 100"`.

- **Signs:** `+ - * /`, `< > <= >= == !=`, `&& || !` and brackets.
- **Functions:** `min(a, b)`, `max(a, b)`, `floor(a)`, `sqrt(a)`, `random(a, b)`, `if(what, then, else)`.
- **The skill's numbers:** `damage`, `area`, `projectiles`, `level`, `cost`, `reserve`, and `v.<name>`.
- **The moment's numbers:** `hit` (damage dealt), `heavy` (a power attack), `left` (the off hand), `taken`, `melee`, `magic` (the blow you took or stopped), `fall`, `slam`, `weight` (what fell or was thrown), `gold`, `food`, `blow` (one hit with what you hold), `i` (which repeat this is) and `found` (how many `each` found).
- **What you stored:** `let.<name>`, and marks as `target.<mark>` or `self.<mark>`.
- **What fights fill:** `rage` (Fury), `glory` (Renown), `frenzy` (Tempo), `endurance` (Grit) and `power` (Insight).

### What you can ask about someone

Write `target.` or `self.` in front. Yes-or-no answers are 1 or 0.

| Name | Answer |
| --- | --- |
| `health`, `stamina`, `magicka` | How much is left. Add `Max` for the most, as in `healthMax`, `staminaMax` and `magickaMax`, or `Part` for percent, as in `healthPart`, `staminaPart` and `magickaPart`. |
| `level`, `armour`, `weight`, `size`, `speed` | Its level, armour rating, the weight of what it wears, 1 for the size of a person, and feet per second. |
| `distance`, `above` | Feet from you, and feet you stand above it. |
| `attacking`, `heavyAttack`, `blocking`, `casting`, `sneaking`, `sprinting`, `combat` | What it is doing. |
| `air`, `water`, `down`, `staggered`, `slowed`, `burning`, `dead` | What state it is in. |
| `human`, `animal`, `undead`, `daedra`, `dragon`, `giant`, `armoured` | What it is. |
| `behind`, `facing` | You stand behind it. It looks at you. |

Only for you, with `self.`:

| Name | Answer |
| --- | --- |
| `burden`, `burdenPart` | The weight you carry, and percent of what you can carry. |
| `gold`, `food`, `arrows` | How many you have. |
| `weapon` | The damage of what you hold. |
| `hidden`, `enemies` | Nobody sees you. How many are fighting you. |
| `fall`, `sprint`, `still`, `drawn` | Feet fallen so far. Seconds of sprinting, of standing still, and since you drew your weapon. |
| `sinceBlock`, `sinceShot`, `sinceHurt` | Seconds since you last did, or were. |

## Two things to know

- **Damage a step deals doesn't set off `hit` again,** so skills can't feed themselves forever.
- **Nothing stays by accident.** Marks, stats, fallen things and changed sizes end with their time, and also when you load a save.
