// Small drawings, all made for this mod. 48 by 48, drawn with the text colour.
'use strict';
const ICONS = {
	// Gear
	sword: '<path class="f" d="M24 3l4 5v23h-8V8z"/><path d="M24 3l4 5v23h-8V8zM24 9v20M14 31h20M24 32v8"/><circle cx="24" cy="43" r="2.5"/>',
	greatsword: '<path class="f" d="M24 1l5 6v25H19V7z"/><path d="M24 1l5 6v25H19V7zM24 8v22M11 29l3 4h20l3-4M24 33v10"/><circle cx="24" cy="45" r="2"/>',
	dagger: '<path class="f" d="M24 9l5 7-2 15h-6l-2-15z"/><path d="M24 9l5 7-2 15h-6l-2-15zM24 15v13M16 31h16M24 31v8"/><circle cx="24" cy="41" r="2"/>',
	axe: '<path class="f" d="M26 7c8 0 13 5 14 13-5-3-9-3-14-1z"/><path d="M26 7c8 0 13 5 14 13-5-3-9-3-14-1zM24 4v40M21 44h6M24 7l-6 3v6l6 3"/>',
	battleaxe: '<path class="f" d="M26 6c9 0 14 6 15 15-5-3-10-3-15-1zM22 6C13 6 8 12 7 21c5-3 10-3 15-1z"/><path d="M26 6c9 0 14 6 15 15-5-3-10-3-15-1zM22 6C13 6 8 12 7 21c5-3 10-3 15-1zM24 2v44"/>',
	mace: '<path class="f" d="M24 4l8 5v9l-8 5-8-5V9z"/><path d="M24 4l8 5v9l-8 5-8-5V9zM24 4v19M16 9l-4-2M32 9l4-2M16 18l-4 3M32 18l4 3M24 23v21M21 44h6"/>',
	warhammer: '<path class="f" d="M10 6h24l5 6-5 7H10z"/><path d="M10 6h24l5 6-5 7H10zM16 6v13M24 19v26M21 45h6"/>',
	bow: '<path class="f" d="M15 4c15 4 20 13 20 20s-5 16-20 20c9-7 13-13 13-20S24 11 15 4z"/><path d="M15 4c15 4 20 13 20 20s-5 16-20 20c9-7 13-13 13-20S24 11 15 4zM15 4v40M9 24h31M36 20l5 4-5 4"/>',
	crossbow: '<path class="f" d="M7 17C13 9 35 9 41 17c-8-3-26-3-34 0z"/><path d="M7 17C13 9 35 9 41 17c-8-3-26-3-34 0zM7 17l17 9 17-9M24 5v38M20 32h8M21 43h6"/>',
	staff: '<path class="f" d="M24 4l6 7-6 8-6-8z"/><path d="M24 4l6 7-6 8-6-8zM15 9c-3 8 2 14 9 14s12-6 9-14M24 23v22M21 30h6"/>',
	shield: '<path class="f" d="M24 5c5 3 10 4 15 4 0 17-4 27-15 34C13 36 9 26 9 9c5 0 10-1 15-4z"/><path d="M24 5c5 3 10 4 15 4 0 17-4 27-15 34C13 36 9 26 9 9c5 0 10-1 15-4zM24 5v38M10 20h28"/><circle cx="24" cy="20" r="5"/>',
	helmet: '<path class="f" d="M24 7c10 0 15 7 15 17v15l-9 3V29H18v13l-9-3V24C9 14 14 7 24 7z"/><path d="M24 7c10 0 15 7 15 17v15l-9 3V29H18v13l-9-3V24C9 14 14 7 24 7zM24 7v22M9 23h30M12 12L5 5M36 12l7-7"/>',
	body: '<path class="f" d="M16 6l8 5 8-5 10 7-4 11-4-1v20H14V23l-4 1-4-11z"/><path d="M16 6l8 5 8-5 10 7-4 11-4-1v20H14V23l-4 1-4-11zM24 11v32M14 32h20"/>',
	robe: '<path class="f" d="M17 6l7 6 7-6 8 9-4 9-3-2 5 21H11l5-21-3 2-4-9z"/><path d="M17 6l7 6 7-6 8 9-4 9-3-2 5 21H11l5-21-3 2-4-9zM24 12l-3 31M24 12l3 31M15 27h18"/>',
	gloves: '<path class="f" d="M15 5h18l-2 14 4 7v9l-6 8H19l-6-8v-9l4-7z"/><path d="M15 5h18l-2 14 4 7v9l-6 8H19l-6-8v-9l4-7zM17 19h14M20 27v9M24 27v11M28 27v9"/>',
	boots: '<path class="f" d="M14 5h13v22l13 8v7H14z"/><path d="M14 5h13v22l13 8v7H14zM14 12h13M14 19h13M14 37h26"/>',
	hood: '<path class="f" d="M24 5c12 5 15 16 15 37H29c4-13 1-21-5-21s-9 8-5 21H9C9 21 12 10 24 5z"/><path d="M24 5c12 5 15 16 15 37H29c4-13 1-21-5-21s-9 8-5 21H9C9 21 12 10 24 5z"/>',
	ring: '<path class="f" d="M24 5l7 6-7 7-7-7z"/><circle cx="24" cy="30" r="13"/><circle cx="24" cy="30" r="8"/><path d="M24 5l7 6-7 7-7-7z"/>',
	amulet: '<path class="f" d="M24 25l8 8-8 11-8-11z"/><path d="M24 25l8 8-8 11-8-11zM24 25v19M16 33h16M24 25C10 23 9 10 12 4M24 25c14-2 15-15 12-21"/>',
	circlet: '<path class="f" d="M24 14l5 7-5 8-5-8z"/><path d="M24 14l5 7-5 8-5-8zM19 21c-7 0-12-2-15-5 1 9 8 15 20 17 12-2 19-8 20-17-3 3-8 5-15 5"/>',
	// Skills
	fire: '<path class="f" d="M25 4c1 9 12 14 12 26 0 8-6 14-13 14S11 38 11 30c0-7 5-10 7-16 3 3 4 6 4 9 4-5 5-11 3-19z"/><path d="M25 4c1 9 12 14 12 26 0 8-6 14-13 14S11 38 11 30c0-7 5-10 7-16 3 3 4 6 4 9 4-5 5-11 3-19zM24 44c-4-3-5-8 0-14 5 6 4 11 0 14"/>',
	frost: '<path d="M24 4v40M7 14l34 20M41 14L7 34M19 7l5 5 5-5M19 41l5-5 5 5M7 21l7-2-2-7M41 21l-7-2 2-7M7 27l7 2-2 7M41 27l-7 2 2 7"/>',
	shock: '<path class="f" d="M29 3L10 27h12l-4 18 20-26H26z"/><path d="M29 3L10 27h12l-4 18 20-26H26z"/>',
	poison: '<path class="f" d="M24 4c7 11 12 17 12 26 0 8-5 14-12 14s-12-6-12-14c0-9 5-15 12-26z"/><path d="M24 4c7 11 12 17 12 26 0 8-5 14-12 14s-12-6-12-14c0-9 5-15 12-26zM18 30c0 4 2 7 6 7"/>',
	heal: '<path class="f" d="M24 14a10 10 0 110 20 10 10 0 010-20z"/><circle cx="24" cy="24" r="10"/><path d="M24 3v7M24 38v7M3 24h7M38 24h7M9 9l5 5M34 34l5 5M39 9l-5 5M14 34l-5 5M24 19v10M19 24h10"/>',
	attack: '<path class="f" d="M8 5l24 24-4 4L4 9z"/><path d="M8 5l24 24-4 4L4 9zM24 37l13-13M31 31l11 11M40 5L22 23M44 9L26 27M18 28L6 40"/>',
	support: '<path class="f" d="M24 4l13 11-4 21-9 8-9-8-4-21z"/><path d="M24 4l13 11-4 21-9 8-9-8-4-21zM11 15l13 6 13-6M24 21v23"/>',
	tome: '<path class="f" d="M11 6h26v36H11z"/><path d="M11 6h26v36H11zM16 6v36M37 36H16M24 14l5 6-5 7-5-7z"/>',
	scrap: '<path class="f" d="M5 30l9-9 10 6-6 12zM22 13l14-6 7 9-13 9z"/><path d="M5 30l9-9 10 6-6 12zM22 13l14-6 7 9-13 9zM29 35l9-5 5 8-8 5z"/>',
	shard: '<path class="f" d="M17 4l16 5 4 25-14 10-12-11z"/><path d="M17 4l16 5 4 25-14 10-12-11zM20 14v20M20 19l8 5-8 5"/>',
	hammer: '<path class="f" d="M7 9l13-5 17 17-9 9L11 13z"/><path d="M7 9l13-5 17 17-9 9L11 13zM24 26L8 42M28 30L11 46"/>',
	anvil: '<path class="f" d="M12 14h30c0 7-6 10-12 11v7l6 9H12l6-9v-7C10 24 5 20 4 14z"/><path d="M12 14h30c0 7-6 10-12 11v7l6 9H12l6-9v-7C10 24 5 20 4 14zM18 14v11"/>',
	coin: '<circle class="f" cx="24" cy="24" r="17"/><circle cx="24" cy="24" r="17"/><path d="M24 13l8 11-8 11-8-11z"/>',
	// Currencies, by id
	breath: '<path d="M5 18h24c6 0 8-4 7-8s-7-5-9-1M5 25h33c6 0 7 5 5 9s-8 3-8-1M5 32h18c5 0 6 4 5 7s-6 3-7 0"/>',
	touch: '<path class="f" d="M24 18a6 6 0 110 12 6 6 0 010-12z"/><path d="M24 18c-7-6-5-14 0-14s7 8 0 14zM30 24c6-7 14-5 14 0s-8 7-14 0zM24 30c7 6 5 14 0 14s-7-8 0-14zM18 24c-6 7-14 5-14 0s8-7 14 0z"/><circle cx="24" cy="24" r="6"/>',
	favour: '<path class="f" d="M24 14c9-1 14-6 16-11 1 14-4 22-16 24C12 25 7 17 8 3c2 5 7 10 16 11z"/><path d="M24 14c9-1 14-6 16-11 1 14-4 22-16 24C12 25 7 17 8 3c2 5 7 10 16 11zM24 9v36M19 36h10"/>',
	formula: '<path class="f" d="M24 6l19 33H5z"/><path d="M24 6l19 33H5z"/><circle cx="24" cy="28" r="8"/><path d="M24 20v16M17 32l14-8M17 24l14 8"/>',
	blessing: '<path class="f" d="M13 5h22L24 24zM13 43h22L24 24z"/><path d="M11 5h26M11 43h26M13 5c0 10 5 14 11 19-6 5-11 9-11 19M35 5c0 10-5 14-11 19 6 5 11 9 11 19M19 37h10M24 24v8"/>',
	rest: '<path class="f" d="M12 44V20a12 12 0 0124 0v24z"/><path d="M12 44V20a12 12 0 0124 0v24M6 44h36M24 16v16M18 21h12"/>',
	bond: '<circle cx="17" cy="26" r="12"/><circle cx="31" cy="26" r="12"/><path class="f" d="M24 16.500a12 12 0 010 19 12 12 0 010-19z"/><path d="M24 4v6M18 6l3 5M30 6l-3 5"/>',
	whim: '<path class="f" d="M24 7v36C13 41 8 33 9 14c6 0 11-2 15-7z"/><path d="M24 7c4 5 9 7 15 7 1 19-4 27-15 29C13 41 8 33 9 14c6 0 11-2 15-7zM24 7v36M14 22l6 3M28 21c2-2 5-2 7 0M15 33c3 1 6 1 9-1 3-3 6-3 8-1"/>',
	bargain: '<path d="M6 17h30l-8-8M42 31H12l8 8"/><circle class="f" cx="24" cy="24" r="4"/><circle cx="24" cy="24" r="4"/>',
	hunger: '<path class="f" d="M5 22C12 6 36 6 43 22l-6 3-5-5-4 6-4-6-4 6-4-6-5 5zM8 32l5-4 4 5 4-5 3 5 3-5 4 5 4-5 5 4c-7 12-25 12-32 0z"/><path d="M5 22C12 6 36 6 43 22l-6 3-5-5-4 6-4-6-4 6-4-6-5 5zM8 32l5-4 4 5 4-5 3 5 3-5 4 5 4-5 5 4c-7 12-25 12-32 0z"/>',
	luck: '<path class="f" d="M31 5A20 20 0 1043 33 17 17 0 0131 5z"/><path d="M31 5A20 20 0 1043 33 17 17 0 0131 5zM38 8l1.500 4 4 1.500-4 1.500L38 19l-1.500-4-4-1.500 4-1.500z"/>',
	brand: '<path class="f" d="M24 13l3 7 8-3-3 8 7 3-7 3 3 8-8-3-3 7-3-7-8 3 3-8-7-3 7-3-3-8 8 3z"/><path d="M24 13l3 7 8-3-3 8 7 3-7 3 3 8-8-3-3 7-3-7-8 3 3-8-7-3 7-3-3-8 8 3zM24 2v7M5 9l5 5M43 9l-5 5"/>',
	currency: '<path class="f" d="M24 5l16 10v18L24 43 8 33V15z"/><path d="M24 5l16 10v18L24 43 8 33V15zM18 15v18M18 19l11-5M18 27l11-5"/>',
	// Shell
	crafting: '<path class="f" d="M12 17h30c0 7-6 9-12 10v6l6 8H12l6-8v-6C10 26 5 23 4 17z"/><path d="M12 17h30c0 7-6 9-12 10v6l6 8H12l6-8v-6C10 26 5 23 4 17zM21 9l4-5M29 10l6-5M15 10l-3-5"/>',
	skills: '<path class="f" d="M24 12C18 7 10 7 5 9v30c5-2 13-2 19 3z"/><path d="M24 12C18 7 10 7 5 9v30c5-2 13-2 19 3 6-5 14-5 19-3V9c-5-2-13-2-19 3zM24 12v30M31 17l6 7-6 7"/>',
	stash: '<path class="f" d="M6 21C6 12 12 8 17 8h14c5 0 11 4 11 13z"/><path d="M6 21C6 12 12 8 17 8h14c5 0 11 4 11 13zM6 21v20h36V21M20 21v7h8v-7M14 9v32M34 9v32"/>',
	filter: '<path class="f" d="M5 8h38L29 25v14l-10 5V25z"/><path d="M5 8h38L29 25v14l-10 5V25z"/>',
	settings: '<circle cx="24" cy="24" r="6"/><path class="f" d="M20 4h8l1 6 5 2 5-3 5 6-3 5 1 5 5 3-3 7-6-1-4 4v6h-8l-2-6"/><path d="M20 4h8l1.500 6 4.500 2 5.500-3 5 6.500-3.500 5V25l5 4-3.500 7-6-1-4.500 3-1.500 6h-8l-2-6-4.500-3-6 1-3.500-7 5-4v-4.500L4 15.500 9 9l5.500 3 4.500-2z"/>',
	lock: '<path class="f" d="M10 21h28v22H10z"/><path d="M10 21h28v22H10zM16 21v-6a8 8 0 0116 0v6M24 29v7"/>',
	up: '<path d="M12 29l12-12 12 12"/>', left: '<path d="M29 12L17 24l12 12"/>', down: '<path d="M12 19l12 12 12-12"/>', check: '<path d="M10 25l10 10 19-22"/>', cross: '<path d="M13 13l22 22M35 13L13 35"/>',
	beam: '<path class="f" d="M20 3h8l3 42H17z"/>', sparks: '<path d="M24 6v10M24 32v10M6 24h10M32 24h10M12 12l6 6M30 30l6 6M36 12l-6 6M18 30l-6 6"/>', glow: '<circle class="f" cx="24" cy="24" r="16"/><circle cx="24" cy="24" r="6"/>',
	smoke: '<path d="M12 42c-6-10 8-12 4-21-3-6 2-12 7-15M26 42c-6-10 8-12 4-21-3-6 2-12 7-15"/>',
};
const CLASS_ICONS = ['greatsword', 'battleaxe', 'warhammer', 'dagger', 'crossbow', 'circlet', 'hood', 'robe', 'sword', 'axe', 'mace', 'bow', 'staff', 'shield', 'ring', 'amulet', 'helmet', 'body', 'gloves', 'boots'];
/// The drawing for an item: by its class if there is one, otherwise by its tags, so add-on classes get one too.
function itemIcon(cls, tags) {
	if (ICONS[cls]) return cls;
	if (tags.includes('robe')) return tags.includes('helmet') ? 'hood' : tags.includes('body') ? 'robe' : CLASS_ICONS.find(i => i !== 'robe' && tags.includes(i)) || 'currency';
	return CLASS_ICONS.find(i => tags.includes(i)) || (tags.includes('two-handed') ? 'greatsword' : 'currency');
}
const skillIcon = tags => tags.includes('always-on') ? 'support' : ['fire', 'frost', 'shock', 'poison'].find(e => tags.includes(e)) || (tags.includes('healing') || tags.includes('heal') ? 'heal' : tags.includes('attack') ? 'attack' : tags.includes('spell') ? 'heal' : 'attack');
