// Every text the screens show, apart from what the rules engine sends (SKSE/Plugins/PathOfTamriel/strings/en.jsonc).
// {0}, {1} and so on are filled in. To translate the mod, translate these two files.
'use strict';
const TEXT = {
	// Shell
	'nav.crafting': 'Crafting', 'nav.skills': 'Skills', 'nav.stash': 'Stash', 'nav.filter': 'Loot filter', 'nav.settings': 'Settings',
	'close': 'Close', 'save': 'Save', 'cancel': 'Cancel', 'search': 'Search', 'none': 'None', 'back': 'Back',
	'on': 'On', 'off': 'Off', 'gold': 'Gold',
	'vanilla.station': "Skyrim's crafting menu", 'vanilla.magic': "Skyrim's magic menu",
	'broken': 'Something went wrong: {0}',

	// Items
	'rarity.normal': 'Normal', 'rarity.magic': 'Magic', 'rarity.rare': 'Rare', 'rarity.unique': 'Unique',
	'group.all': 'All', 'group.weapon': 'Weapons', 'group.offhand': 'Off-hand', 'group.armour': 'Armour', 'group.jewellery': 'Jewellery',
	'item.level': 'Item level {0}', 'item.prefix': 'Prefix', 'item.suffix': 'Suffix', 'item.prefixes': 'Prefixes', 'item.suffixes': 'Suffixes', 'item.open': 'Open',
	'item.sockets': 'Sockets', 'item.socketEmpty': 'Empty', 'item.noSockets': 'No sockets yet', 'item.locked': 'Locked for good', 'item.inUse': 'In loadout {0}',
	'item.requires': 'Needs {0} {1}', 'item.temper': 'Tempered {0} of {1}', 'item.beyond': 'beyond its tier', 'item.tier': 'Tier {0}',
	'item.plain': 'A plain item with no modifiers.',
	'stat.damage': 'Damage', 'stat.speed': 'Speed', 'stat.armour': 'Armour', 'stat.weight': 'Weight', 'stat.value': 'Value',
	'skill.OneHanded': 'One-handed', 'skill.TwoHanded': 'Two-handed', 'skill.Archery': 'Archery', 'skill.Block': 'Block', 'skill.Smithing': 'Smithing', 'skill.HeavyArmor': 'Heavy armour',
	'skill.LightArmor': 'Light armour', 'skill.Pickpocket': 'Pickpocket', 'skill.Lockpicking': 'Lockpicking', 'skill.Sneak': 'Sneak', 'skill.Alchemy': 'Alchemy', 'skill.Speech': 'Speech',
	'skill.Alteration': 'Alteration', 'skill.Conjuration': 'Conjuration', 'skill.Destruction': 'Destruction', 'skill.Illusion': 'Illusion', 'skill.Restoration': 'Restoration', 'skill.Enchanting': 'Enchanting',

	// Crafting
	'craft.gear': 'Your gear', 'craft.noGear': 'You are not carrying any gear yet.', 'craft.noMatch': 'Nothing matches.', 'craft.choose': 'Choose an item on the left.',
	'craft.divine': 'The Divines', 'craft.divineHelp': 'Safe and predictable', 'craft.daedric': 'The Daedra', 'craft.daedricHelp': 'Powerful gambles', 'craft.other': 'Others',
	'craft.shards': 'Rune fragments', 'craft.augments': 'Augments', 'craft.smithing': 'Smithing',
	'craft.shardsNone': 'You have no fragments that fit this item.', 'craft.shardsHidden': '{0} more kinds don’t fit this item.', 'craft.augmentsNone': 'You have no augments.',
	'craft.augmentsSocket': 'Choose a socket on the item, then an augment. Replacing one destroys the old one.', 'craft.upgrade': 'upgrades', 'craft.adds': 'adds',
	'craft.temper': 'Temper', 'craft.temperHelp': 'Makes the item stronger, a step at a time.', 'craft.reforge': 'Reforge', 'craft.reforgeHelp': 'Raises the item to the next material. Its modifiers keep their tiers.',
	'craft.pickTitle': 'Choose a material', 'craft.pickHelp': 'Click a currency, fragment or augment to see exactly what it would do. Right-click a currency to use it at once.',
	'craft.cost': 'Cost', 'craft.have': '{0} of {1}', 'craft.odds': 'What it could add', 'craft.oddsMany': 'What it could add, for each of {0} modifiers', 'craft.outcomes': 'What could happen',
	'craft.tierSpan': 'Tiers {0} to {1}', 'craft.tierOne': 'Tier {0}', 'craft.use': 'Use {0}', 'craft.add': 'Add {0}', 'craft.upgradeTo': 'Upgrade {0}', 'craft.socketIn': 'Set {0} in socket {1}',
	'craft.whichTier': 'Which tier', 'craft.finalTitle': 'Use the final craft?', 'craft.finalText': 'This changes {0} once, for better or worse, and locks it forever.', 'craft.finalYes': 'Use it',
 'craft.awayFromStation': 'You can look and plan here. To change gear, go to a forge or an enchanting table.', 'craft.trains': 'Trains {0}',
	'craft.gives': 'You get',

	// Skills
	'skills.loadout': 'Loadout {0}', 'skills.active': 'In use', 'skills.activate': 'Use this loadout', 'skills.switchKey': '{0} switches loadouts',
	'slot.main': 'Main hand', 'slot.off': 'Off hand', 'slot.power': 'Powers key', 'slot.middle': 'Middle mouse',
	'skills.noWeapon': 'Empty hand', 'skills.noSkill': 'No skill', 'skills.plain': 'Plain attacks', 'skills.chooseWeapon': 'Choose an item', 'skills.chooseSkill': 'Choose a skill', 'skills.bothHands': 'Held in both hands',
	'skills.level': 'Level {0}', 'skills.notOwned': 'Not inscribed', 'skills.library': 'Skills', 'skills.supports': 'Supports', 'skills.tomes': 'Blank tomes', 'skills.soulGems': 'Soul gems',
	'skills.libraryHelp': 'A blank tome inscribes any skill, up to the tome’s level and your own.', 'skills.supportsHelp': 'A soul gem holds a support. Better soul gems hold stronger ones.',
	'skills.qualified': 'Your {0} allows level {1}.', 'skills.inscribe': 'Inscribe with a level {0} tome', 'skills.noTomes': 'You have no blank tomes.', 'skills.noGems': 'You have no soul gems.',
	'skills.pickSupport': 'Choose a support for socket {0}', 'skills.takeOut': 'Take it out', 'skills.usedOnce': 'Each support works once per loadout.', 'skills.noSupports': 'You have not inscribed any supports yet.',
	'skills.unfit': 'Doesn’t work with this skill', 'skills.minGrade': 'Needs a {0} or better', 'skills.grade': 'In a {0}', 'skills.noSocketsHere': 'Mara’s Bond adds sockets to this item.',
 'skills.loose': 'Skills here take no supports.', 'skills.emptyHand': 'An empty hand can hold spells and bare-hands skills, but takes no supports.', 'skills.always': 'Always on', 'skills.alwaysHelp': 'These work by themselves and hold back part of your magicka or stamina for as long as they are on.', 'skills.noAlways': 'Skills that are always on show up here once you inscribe them.', 'skills.holds': 'Holds back {0}% {1}', 'skills.held': '{0}% {1} held back',
	'skills.heldIn': 'Goes in: {0}', 'skills.anyHand': 'any hand', 'skills.or': '{0} or {1}', 'skills.find': 'Search skills', 'skills.spends': 'Spends {0} {1}',
	'weapon.sword': 'sword', 'weapon.axe': 'axe', 'weapon.blunt': 'mace or warhammer', 'weapon.dagger': 'dagger', 'weapon.greatsword': 'greatsword', 'weapon.battleaxe': 'battleaxe', 'weapon.warhammer': 'warhammer', 'weapon.mace': 'mace',
	'weapon.bow': 'bow', 'weapon.crossbow': 'crossbow', 'weapon.shield': 'shield', 'weapon.staff': 'staff', 'weapon.unarmed': 'bare hands',
	'resource.magicka': 'magicka', 'resource.stamina': 'stamina', 'resource.health': 'health', 'skills.becomes': 'Would be level {0}',
	'num.damage': 'Damage', 'num.cost': 'Cost', 'num.cooldown': 'Cooldown', 'num.interval': 'Cast time', 'num.projectiles': 'Projectiles', 'num.area': 'Area', 'num.critChance': 'Critical chance',  'num.splash': 'Splash', 'num.repeat': 'Repeat chance', 'num.speed': 'Cast speed', 'num.healing': 'Healing', 'num.fireShare': 'Added as fire', 'num.frostShare': 'Added as frost', 'num.shockShare': 'Added as shock', 'num.poisonShare': 'Added as poison',
	'num.healthOnHit': 'Health on hit', 'num.resourceOnHit': 'Resource on hit', 'num.opener': 'Damage to unhurt enemies', 'num.seconds': '{0} s', 'num.percent': '{0}%', 'num.feet': '{0} ft', 'num.duration': 'Duration',

	// Stash
	'stash.currency': 'Currency', 'stash.shards': 'Rune fragments', 'stash.augments': 'Augments', 'stash.books': 'Tomes and gems', 'stash.gear': 'Gear',
	'stash.tiers': 'Tiers', 'stash.combine': 'Combine', 'stash.combineHelp': '{0} make one {1}.', 'stash.combineOne': 'Make 1', 'stash.combineAll': 'Make {0}', 'stash.combineUp': 'Combine everything upwards',
	'stash.combineUpText': 'This combines every lower tier of {0} as far as it goes, one tier after the other.', 'stash.cannot': 'This has no tiers, so it can’t be combined.', 'stash.best': 'The best tier.', 'stash.short': 'You need {0} more.',
	'stash.empty': 'Nothing here yet.', 'stash.scrap': 'Scrap', 'stash.scrapHelp': 'Tempers and reforges gear of the same material.', 'stash.choose': 'Choose something to see its tiers.',
	'stash.salvage': 'Break down {0} items', 'stash.salvageOne': 'Break down 1 item', 'stash.salvageHelp': 'Click items to select them. Breaking them down gives scrap, and sometimes a rune fragment.', 'stash.selectNormal': 'Select Normal', 'stash.selectMagic': 'Select Magic',
	'stash.selectNone': 'Clear', 'stash.salvageTitle': 'Break these down?', 'stash.salvageText': '{0} of these items are Rare or Unique. They will be gone for good.', 'stash.gives': 'You get about', 'stash.got': 'You got {0}', 'stash.craft': 'Craft with it',

	// Loot filter
	'filter.filters': 'Filters', 'filter.rules': 'Rules', 'filter.rulesHelp': 'The first rule that fits an item decides. Rules further up win.', 'filter.addRule': 'Add a rule', 'filter.preview': 'Preview',
	'filter.previewHelp': 'Example loot from an area of level {0}.', 'filter.reroll': 'New example loot', 'filter.level': 'Area level', 'filter.hidden': 'Hidden', 'filter.name': 'Name', 'filter.ruleName': 'Rule name', 'filter.show': 'Show', 'filter.hide': 'Hide',
	'filter.when': 'Fits when all of these are true', 'filter.always': 'No conditions yet, so this rule fits everything.', 'filter.addCondition': 'Add a condition', 'filter.style': 'Look', 'filter.color': 'Colour', 'filter.size': 'Size',
	'filter.particle': 'Particles', 'filter.sound': 'Sound', 'filter.default': 'Everything else', 'filter.defaultHelp': 'What happens to loot that no rule fits.', 'filter.save': 'Save filter', 'filter.unsaved': 'You have unsaved changes.',
	'filter.saved': 'Saved. To share it, send the file {0}.', 'filter.delete': 'Delete', 'filter.deleteTitle': 'Delete this filter?', 'filter.deleteText': '{0} will be gone for good.', 'filter.own': 'Yours', 'filter.copyName': 'My {0}',
	'filter.duplicate': 'Duplicate', 'filter.up': 'Move up', 'filter.down': 'Move down', 'filter.enabled': 'In use', 'filter.leaveTitle': 'Leave without saving?', 'filter.leaveText': 'Your changes to this filter will be lost.', 'filter.leaveYes': 'Leave',
	'filter.newRule': 'New rule', 'filter.matches': 'fits {0}', 'filter.discard': 'Undo changes', 'filter.chooseRule': 'Choose a rule to change it.', 'filter.any': 'Choose at least one.',
	'cond.category': 'Kind', 'cond.rarity': 'Rarity', 'cond.class': 'Item class', 'cond.group': 'Item group', 'cond.id': 'Exactly', 'cond.tierOrBetter': 'Tier or better', 'cond.tierOrWorse': 'Tier or worse', 'cond.tiersBelowYours': 'Tiers below your level',
	'cond.modifiersAtLeast': 'Modifiers, at least', 'cond.modifier': 'Has a modifier', 'cond.modifierTierOrBetter': 'Modifier tier or better', 'cond.socketsAtLeast': 'Sockets, at least', 'cond.countAtLeast': 'Pile size, at least', 'cond.levelAtLeast': 'Item level, at least',
	'kind.gear': 'Gear', 'kind.currency': 'Currency', 'kind.shard': 'Rune fragments', 'kind.scrap': 'Scrap', 'kind.tome': 'Blank tomes', 'kind.soulgem': 'Soul gems', 'kind.augment': 'Augments', 'kind.gold': 'Gold', 'kind.other': 'Other things',
	'kind.weapon': 'Plain weapons', 'kind.armour': 'Plain armour', 'kind.food': 'Food', 'kind.misc': 'Clutter', 'kind.ingredient': 'Ingredients', 'kind.potion': 'Potions', 'kind.book': 'Books', 'kind.key': 'Keys', 'kind.ammo': 'Arrows and bolts', 'kind.scroll': 'Scrolls',
	'size.small': 'Small', 'size.normal': 'Normal', 'size.large': 'Large', 'particle.none': 'None', 'particle.glow': 'Glow', 'particle.sparks': 'Sparks', 'particle.smoke': 'Smoke', 'particle.beam': 'Beam',
	'sound.none': 'None', 'sound.chime': 'Chime', 'sound.bell': 'Bell', 'sound.horn': 'Horn',

	// Settings
	'settings.presets': 'Presets', 'settings.presetsHelp': 'A preset sets the rules of the game. It leaves your keys and screens alone.', 'settings.usePreset': 'Use', 'settings.presetTitle': 'Use the {0} preset?',
	'settings.presetText': 'It replaces every rule you changed. Your keys and screen settings stay.', 'settings.savePreset': 'Save my rules as a preset', 'settings.presetName': 'Preset name', 'settings.savedPreset': 'Preset saved.',
	'settings.reset': 'Reset', 'settings.resetGroup': 'Reset this page', 'settings.resetTitle': 'Reset this page?', 'settings.resetText': 'Every setting on it goes back to its default.', 'settings.advanced': 'Advanced', 'settings.default': 'Default: {0}',
	'settings.press': 'Press a key…', 'settings.clearKey': 'No key', 'settings.restart': 'Works after you restart the game.', 'settings.changed': 'Changed', 'settings.found': '{0} settings found',
	'settings.content': 'Game content', 'settings.contentHelp': 'Change any currency, modifier, augment, skill, support, loot source or tier. Your changes are kept apart from the mod’s files, so updates don’t undo them.',
	'settings.contentBack': 'All tables', 'settings.contentReset': 'Undo my changes', 'settings.contentChanged': '{0} changed', 'settings.worst': 'Lowest', 'settings.best': 'Highest',
	'settings.problems': 'Problems', 'settings.problemsNone': 'The mod’s files loaded without problems.', 'settings.problemsHelp': 'These entries were skipped. Everything else works.', 'settings.reload': 'Load the files again', 'settings.reloaded': 'Files loaded again.',
	'settings.tests': 'Test tools', 'settings.testsHelp': 'For trying things out. What you get here is real, so use a save you don’t mind changing.', 'settings.giveAll': 'Give me 20 of every material',
	'settings.given': 'Added to your stash.', 'settings.makeItem': 'Make an item', 'settings.make': 'Make it', 'settings.made': 'Made {0}.', 'settings.anyClass': 'Any kind', 'settings.anyRarity': 'Any rarity', 'settings.anyTier': 'Any tier',
	'settings.measure': 'Measure drops', 'settings.measureHelp': 'Rolls loot from one source many times and shows the average.', 'settings.kills': 'How many times', 'settings.run': 'Measure', 'settings.per': 'For each {0}', 'settings.of': 'of gear',
	'settings.turnOn': 'Turn on test tools',

	// While playing
	'hud.barrier': 'Barrier',
	'hud.hidden': '{0} hidden by your filter', 'hud.more': '{0} more below', 'hud.takeAll': '{0} takes everything shown', 'hud.owned': 'Taking this is stealing',
};
function t(id, ...values) {
	const text = TEXT[id];
	return text === undefined ? id : text.replace(/\{(\d)\}/g, (_, i) => values[i]);
}
/// A text that may not exist, such as the name of something an add-on brought along.
const tOr = (id, fallback) => TEXT[id] === undefined ? fallback : TEXT[id];
