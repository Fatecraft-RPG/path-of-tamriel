// Writes docs/skill-list.md from the content files, so the list always says what the game does.
//   node tools/skill-list.js
'use strict';
const fs = require('fs'), path = require('path');
const root = path.join(__dirname, '..'), content = path.join(root, 'data/SKSE/Plugins/PathOfTamriel/content');
const read = file => JSON.parse(fs.readFileSync(path.join(content, file), 'utf8').replace(/"(?:[^"\\]|\\.)*"|\/\/[^\n]*/g, m => m[0] === '"' ? m : ''));
const fmt = v => String(Math.round(v * 100) / 100);
const gauges = Object.fromEntries(read('gauges.jsonc').gauges.map(g => [g.id, g.name]));
const skill = { OneHanded: 'One-handed', TwoHanded: 'Two-handed', HeavyArmor: 'Heavy Armor', LightArmor: 'Light Armor' };
const weapon = { axe: 'axe', blunt: 'mace or warhammer', unarmed: 'bare hands' };
const cell = text => text.replace(/\|/g, '\\|').replace(/\n/g, ' ');
const said = s => cell(s.description.replace(/\{(\w+)\}/g, (all, id) => {
	const v = (s.values || {})[id] ?? s[id];
	return v === undefined ? all : Array.isArray(v) ? v[0] === v[v.length - 1] ? fmt(v[0]) : `${fmt(v[0])}–${fmt(v[v.length - 1])}` : fmt(v);
}));

const chapters = {
	'00-basics': 'Skyrim’s own spells', '10-swords': 'Swords and greatswords', '11-axes': 'Axes: bleeding', '12-maces': 'Maces and warhammers: throwing people about', '13-daggers': 'Daggers: stealth and theft',
	'14-bows': 'Bows', '15-crossbows': 'Crossbows', '16-shields': 'Shields', '17-staffs': 'Staffs', '18-fists': 'Bare hands and bad manners', '20-fire': 'Fire', '21-frost': 'Frost', '22-shock': 'Shock', '23-alteration': 'Alteration',
	'24-illusion': 'Illusion', '25-conjuration': 'Conjuration', '26-restoration': 'Restoration', '30-powers': 'Powers', '40-always-on': 'Always on',
};
const lines = [], out = (...text) => lines.push(...text), files = fs.readdirSync(path.join(content, 'skills')).sort();
const all = files.map(f => [f.replace('.jsonc', ''), read('skills/' + f).skills.filter(s => s.enabled !== false && s.status !== 'basic')]);
const supports = read('supports.jsonc').supports.filter(s => s.enabled !== false);
const total = all.reduce((n, [, list]) => n + list.length, 0), plain = supports.filter(s => s.effects && !s.values), tricks = supports.filter(s => !plain.includes(s));
out('# Skills and supports', '',
	`**${total} skills and ${supports.length} supports.** This list is made from the content files by \`node tools/skill-list.js\`, so it says what the game does. Change the files, not this page.`, '',
	'Numbers are for level 1. For supports, they go from a Petty to a Black Soul Gem. Every number can be changed in the game under **Settings, Game content**, and any skill can be switched off there.', '',
	'Weapons, skills and supports that are planned but not built are in [planned-skills.md](planned-skills.md). How to write your own is in [skill-language.md](skill-language.md).', '');
for (const [file, list] of all) {
	if (!list.length) continue;
	out(`## ${chapters[file] || file}`, '', '| Skill | What it does | Grows with | Cost |', '| --- | --- | --- | --- |');
	for (const s of list) {
		const with_ = (s.requirement || '').split('|').filter(Boolean).map(r => skill[r] || r).join(' or ');
		const held = (s.weapons || []).map(w => weapon[w] || w).join(', ');
		const cost = s.trigger === 'always' ? `holds back ${fmt(s.reserve)}% ${s.resource}` : [`${fmt(s.cost || 0)} ${s.resource}`, ...Object.entries(s.spend || {}).map(([g, n]) => `${fmt(n)} ${gauges[g]}`), s.cooldown ? `${fmt(s.cooldown)} s wait` : ''].filter(Boolean).join(', ');
		out(`| **${cell(s.name)}** | ${said(s)}${held ? ` *(${held})*` : ''} | ${with_ || '–'} | ${cost} |`);
	}
	out('');
}
out('## Supports that do something new', '', '| Support | What it does |', '| --- | --- |', ...tricks.map(s => `| **${cell(s.name)}** | ${said(s)} |`), '',
	'## Plain supports', '', 'These only change numbers. They are the ones from the first draft that fit as they were.', '', '| Support | What it does |', '| --- | --- |', ...plain.map(s => `| **${cell(s.name)}** | ${said(s)} |`), '',
	'## What fights fill', '', '| Name | Holds | What it gives |', '| --- | --- | --- |',
	...read('gauges.jsonc').gauges.map(g => `| **${g.name}** | ${g.max} | ${Object.entries(g.each || {}).map(([k, v]) => `${({ guard: "", })[k] ?? "+"}${fmt(v)}% ${({ attackDamage: 'attack damage', attackSpeed: 'attack speed', castSpeed: 'cast speed', guard: 'less damage taken', critChance: 'critical chance' })[k] || k} each`).join(', ') || 'Nothing by itself: some powers spend it'} |`), '');
fs.writeFileSync(path.join(root, 'docs/skill-list.md'), lines.join('\n'));
console.log(`${total} skills, ${supports.length} supports`);
